/*
 * gptwrite — GPT patcher for the caihong Windows v2 carve model.
 *
 * v2 model (user ruling 2026-12-24, docs/stage3-image-pipeline-blueprint.md):
 *   shrink userdata, then append new entries named "esp" and "windows"
 *   (names deliberately reuse the stock names; the legacy sda17/sda15
 *   entries are renamed to *-legacy by the flash scripts BEFORE apply, so
 *   /dev/block/by-name never holds duplicates — its behavior with duplicate
 *   names is undefined).
 *
 * Modes:
 *   --info <disk>                     print disk/sector size, PMBR protective
 *                                     check, full GPT table with sysfs-resolved
 *                                     device nodes (never rely on by-name)
 *   --backup <disk> <head> <tail>     10MiB head + 10MiB tail raw copies
 *   --restore <disk> <head> <tail>    write them back (--force required)
 *   --apply <disk> --shrink <name> <new_end_lba>
 *                       --add <name> <type> <size> [...] [--dry-run|--force]
 *                       patch GPT: shrink one entry, append entries right
 *                       after it (1MiB-aligned, contiguous). Backup table +
 *                       header written first, then primary; re-read verify.
 *   --remove <disk> <name> --force    zero an entry (post-verify cleanup)
 *   --rename <disk> <old> <new> --force
 *                       rename first matching entry (legacy disambiguation;
 *                       call BEFORE apply so names are still unique)
 *
 * <type> accepts: esp | msdata (aliases efi/basic/windows) or a canonical
 * hyphenated GUID string. <size> accepts bytes or a GB suffix (1 GB = 2^30 B).
 *
 * Guards: EFI PART signature, header/entries CRC, PMBR 0xEE protective,
 * new entries must not overlap any untouched entry, usable-range bounds,
 * 1MiB alignment, free-slot availability, write-back CRC verification.
 * Position-independent pread/pwrite throughout (img2simg lesson).
 *
 * Builds: aarch64 static (device; cross-compiled in CI) and x86-64 (CI
 * self-test on regular-file fixtures; BLKSSZGET/BLKGETSIZE64 fail on files
 * -> sector sniffed from the GPT header's LBA1 position (4Kn/512), node
 * resolution degrades to "-").
 */

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <linux/fs.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>   /* strcasecmp */
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

#define GPT_SIG "EFI PART"
#define GPT_HDR_SIZE 92u
#define GPT_NENTRIES 128u
#define GPT_ENTRY_SIZE 128u
#define BACKUP_BYTES (10u * 1024u * 1024u) /* head/tail backup span */
#define ALIGN_BYTES (1u << 20)             /* 1 MiB */
#define MAX_ADDS 8

static const uint8_t TYPE_ESP[16] = {
    0x28, 0x73, 0x2a, 0xc1, 0x1f, 0xf8, 0xd2, 0x11,
    0xba, 0x4b, 0x00, 0xa0, 0xc9, 0x3e, 0xc9, 0x3b,
};
static const uint8_t TYPE_MSDATA[16] = {
    0xa2, 0xa0, 0xd0, 0xeb, 0xe5, 0xb9, 0x33, 0x44,
    0x87, 0xc0, 0x68, 0xb6, 0xb7, 0x26, 0x99, 0xc7,
};

static void fail(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "gptwrite: ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
    exit(2);
}

static void say(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    printf("gptwrite: ");
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
}

/* ---------------- little-endian helpers ---------------- */

static uint32_t rd32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint64_t rd64le(const uint8_t *p) {
    uint64_t v = 0;
    for (int i = 7; i >= 0; i--) v = (v << 8) | p[i];
    return v;
}
static void wr32le(uint8_t *p, uint32_t v) {
    p[0] = v & 0xff; p[1] = (v >> 8) & 0xff; p[2] = (v >> 16) & 0xff; p[3] = (v >> 24) & 0xff;
}
static void wr64le(uint8_t *p, uint64_t v) {
    for (int i = 0; i < 8; i++) { p[i] = v & 0xff; v >>= 8; }
}

/* ---------------- CRC32 (GPT spec, ISO 3309 reflected) ---------------- */

static uint32_t crc32_compute(const uint8_t *p, size_t n) {
    static uint32_t tab[256];
    static int init = 0;
    if (!init) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++)
                c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            tab[i] = c;
        }
        init = 1;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; i++)
        c = tab[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

/* ---------------- GUID helpers ---------------- */

/* Parse canonical hyphenated GUID text into GPT on-disk (mixed-endian) bytes. */
static int guid_parse(const char *s, uint8_t out[16]) {
    if (strlen(s) != 36) return -1;
    for (int i = 0; i < 36; i++) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (s[i] != '-') return -1;
        } else if (!isxdigit((unsigned char)s[i])) {
            return -1;
        }
    }
    unsigned long long a, b, c, d, e;
    if (sscanf(s, "%08llx-%04llx-%04llx-%04llx-%012llx", &a, &b, &c, &d, &e) != 5)
        return -1;
    wr32le(out, (uint32_t)a);
    out[4] = (uint8_t)(b & 0xff);      out[5] = (uint8_t)((b >> 8) & 0xff);
    out[6] = (uint8_t)(c & 0xff);      out[7] = (uint8_t)((c >> 8) & 0xff);
    out[8] = (uint8_t)(d & 0xff);      out[9] = (uint8_t)((d >> 8) & 0xff);
    for (int i = 0; i < 6; i++) out[10 + i] = (uint8_t)((e >> (40 - 8 * i)) & 0xff);
    return 0;
}

static int guid_random(uint8_t out[16]) {
    FILE *f = fopen("/dev/urandom", "rb");
    if (!f) return -1;
    size_t got = fread(out, 1, 16, f);
    fclose(f);
    if (got != 16) return -1;
    out[6] = (uint8_t)((out[6] & 0x0F) | 0x40); /* version 4 */
    out[8] = (uint8_t)((out[8] & 0x3F) | 0x80); /* variant 10 */
    return 0;
}

/* ---------------- entries ---------------- */

typedef struct {
    uint8_t raw[GPT_ENTRY_SIZE];
    uint64_t first, last;
    char name[40];
} Entry;

static void entry_unpack(const uint8_t *raw, Entry *e) {
    memcpy(e->raw, raw, GPT_ENTRY_SIZE);
    e->first = rd64le(raw + 32);
    e->last = rd64le(raw + 40);
    memset(e->name, 0, sizeof e->name);
    for (unsigned i = 0; i < 36; i++) {
        uint16_t u = (uint16_t)raw[56 + 2 * i] | ((uint16_t)raw[57 + 2 * i] << 8);
        if (u == 0) break;
        e->name[i] = (u < 0x80) ? (char)u : '?';
    }
    e->name[36] = 0;
}

static int entry_is_free(const uint8_t *raw) {
    for (unsigned i = 0; i < GPT_ENTRY_SIZE; i++)
        if (raw[i] != 0) return 0;
    return 1;
}

static void entry_pack_name(uint8_t *raw, const char *name) {
    memset(raw + 56, 0, 72);
    for (unsigned i = 0; i < 36 && name[i]; i++) {
        raw[56 + 2 * i] = (uint8_t)name[i];
        raw[57 + 2 * i] = 0;
    }
}

/* ---------------- disk ---------------- */

static uint64_t disk_bytes(int fd) {
    uint64_t sz = 0;
    if (ioctl(fd, BLKGETSIZE64, &sz) == 0 && sz > 0) return sz;
    off_t end = lseek(fd, 0, SEEK_END); /* regular file (CI fixture) */
    if (end < 0) fail("cannot determine disk size: %s", strerror(errno));
    return (uint64_t)end;
}

static int pread_full(int fd, void *buf, size_t n, uint64_t off) {
    size_t got = 0;
    while (got < n) {
        ssize_t r = pread(fd, (uint8_t *)buf + got, n - got, (off_t)(off + got));
        if (r < 0) { if (errno == EINTR) continue; return -1; }
        if (r == 0) return -1;
        got += (size_t)r;
    }
    return 0;
}

static uint32_t sector_bytes(int fd) {
    int sz = 0;
    if (ioctl(fd, BLKSSZGET, &sz) == 0 && sz > 0) return (uint32_t)sz;
    /* Regular file (CI fixture / forensic image): no ioctl. The GPT header
     * lives at LBA1 = offset sector_bytes, so its position IS the sector
     * size — sniff the signature at 4Kn then 512. */
    static const uint32_t cand[] = { 4096, 512 };
    uint8_t hdr[8];
    for (unsigned i = 0; i < sizeof cand / sizeof cand[0]; i++) {
        if (pread_full(fd, hdr, 8, (uint64_t)cand[i]) == 0
            && memcmp(hdr, GPT_SIG, 8) == 0)
            return cand[i];
    }
    return 512; /* no GPT signature found — let load_gpt report the real error */
}

static int pwrite_full(int fd, const void *buf, size_t n, uint64_t off) {
    size_t done = 0;
    while (done < n) {
        ssize_t w = pwrite(fd, (const uint8_t *)buf + done, n - done, (off_t)(off + done));
        if (w < 0) { if (errno == EINTR) continue; return -1; }
        if (w == 0) return -1;
        done += (size_t)w;
    }
    return 0;
}

/* ---------------- sysfs node resolution (avoid by-name duplicates) ------- */

typedef struct { uint64_t first_byte; char node[384]; } NodeMap;

static void resolve_nodes(NodeMap *map, unsigned nmap) {
    for (unsigned i = 0; i < nmap; i++) map[i].node[0] = 0;
    DIR *d = opendir("/sys/class/block");
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d)) != NULL) {
        if (de->d_name[0] == '.') continue;
        char p[512];
        snprintf(p, sizeof p, "/sys/class/block/%s/partition", de->d_name);
        if (access(p, R_OK) != 0) continue; /* whole disks have no "partition" */
        snprintf(p, sizeof p, "/sys/class/block/%s/start", de->d_name);
        FILE *f = fopen(p, "r");
        if (!f) continue;
        unsigned long long start512 = 0;
        if (fscanf(f, "%llu", &start512) != 1) { fclose(f); continue; }
        fclose(f);
        snprintf(p, sizeof p, "/sys/class/block/%s/dev", de->d_name);
        f = fopen(p, "r");
        if (!f) continue;
        char dev[32] = {0};
        if (fscanf(f, "%31s", dev) != 1) { fclose(f); continue; }
        fclose(f);
        for (unsigned i = 0; i < nmap; i++) {
            if (map[i].node[0] || map[i].first_byte != start512 * 512) continue;
            char cand[320];
            snprintf(cand, sizeof cand, "/dev/block/%s", dev);
            if (access(cand, F_OK) == 0) {
                snprintf(map[i].node, sizeof map[i].node, "%s", cand);
                continue;
            }
            snprintf(cand, sizeof cand, "/dev/block/%s", de->d_name);
            if (access(cand, F_OK) == 0)
                snprintf(map[i].node, sizeof map[i].node, "%s", cand);
            else
                snprintf(map[i].node, sizeof map[i].node, "/dev/%s", de->d_name);
        }
    }
    closedir(d);
}

/* ---------------- GPT state ---------------- */

typedef struct {
    uint8_t raw[GPT_HDR_SIZE];
    uint64_t entry_lba, nentries, entry_size;
    uint64_t first_usable, last_usable;
    uint32_t entry_crc;
    uint64_t disk_last_lba;
    uint32_t sector;
    uint8_t *entries; /* nentries * GPT_ENTRY_SIZE */
} Gpt;

static void load_gpt(int fd, Gpt *g, uint32_t sector) {
    memset(g, 0, sizeof *g);
    g->sector = sector;
    if (pread_full(fd, g->raw, GPT_HDR_SIZE, sector) < 0)
        fail("cannot read GPT header at LBA1: %s", strerror(errno));
    if (memcmp(g->raw, GPT_SIG, 8) != 0)
        fail("no GPT header at LBA1 (not a GPT disk?)");
    if (rd32le(g->raw + 12) != GPT_HDR_SIZE)
        fail("unsupported GPT header size %u", rd32le(g->raw + 12));
    if (rd64le(g->raw + 24) != 1)
        fail("unexpected MyLBA=%" PRIu64, rd64le(g->raw + 24));
    g->entry_lba = rd64le(g->raw + 72);
    g->nentries = rd32le(g->raw + 80);
    g->entry_size = rd32le(g->raw + 84);
    g->entry_crc = rd32le(g->raw + 88);
    g->first_usable = rd64le(g->raw + 40);
    g->last_usable = rd64le(g->raw + 48);
    if (g->nentries != GPT_NENTRIES || g->entry_size != GPT_ENTRY_SIZE)
        fail("non-standard GPT geometry (entries=%" PRIu64 " size=%" PRIu64 ") — refusing",
             g->nentries, g->entry_size);
    uint8_t hcopy[GPT_HDR_SIZE];
    memcpy(hcopy, g->raw, GPT_HDR_SIZE);
    wr32le(hcopy + 16, 0);
    if (crc32_compute(hcopy, GPT_HDR_SIZE) != rd32le(g->raw + 16))
        fail("GPT header CRC mismatch — refusing to touch a damaged table");
    g->entries = calloc((size_t)g->nentries, GPT_ENTRY_SIZE);
    if (!g->entries) fail("oom entries");
    size_t bytes = (size_t)g->nentries * GPT_ENTRY_SIZE;
    if (pread_full(fd, g->entries, bytes, g->entry_lba * sector) < 0)
        fail("cannot read partition entries: %s", strerror(errno));
    if (crc32_compute(g->entries, bytes) != g->entry_crc)
        fail("GPT entries CRC mismatch — refusing to touch a damaged table");
}

static void free_gpt(Gpt *g) { free(g->entries); g->entries = NULL; }

static int find_entry(Gpt *g, const char *name) {
    for (unsigned i = 0; i < g->nentries; i++) {
        Entry e;
        entry_unpack(g->entries + (size_t)i * GPT_ENTRY_SIZE, &e);
        if (e.first == 0 && e.last == 0) continue;
        if (strcmp(e.name, name) == 0) return (int)i;
    }
    return -1;
}

static int ranges_overlap(uint64_t a1, uint64_t a2, uint64_t b1, uint64_t b2) {
    return a1 <= b2 && b1 <= a2;
}

/* Write backup table+header first, then primary; re-read and verify.
 * Returns 0 ok, -1 verification failure. */
static int write_gpt(int fd, Gpt *g, const uint8_t *new_entries, uint32_t new_entry_crc) {
    uint64_t entry_lbas = (g->nentries * GPT_ENTRY_SIZE + g->sector - 1) / g->sector;
    uint64_t backup_entries_lba = g->disk_last_lba - entry_lbas;
    uint8_t hdr[GPT_HDR_SIZE];
    size_t bytes = (size_t)g->nentries * GPT_ENTRY_SIZE;

    if (pwrite_full(fd, new_entries, bytes, backup_entries_lba * g->sector) < 0)
        fail("write backup entries: %s", strerror(errno));
    memcpy(hdr, g->raw, GPT_HDR_SIZE);
    wr64le(hdr + 24, g->disk_last_lba);   /* MyLBA */
    wr64le(hdr + 32, 1);                  /* AlternateLBA */
    wr64le(hdr + 72, backup_entries_lba); /* PartitionEntryLBA */
    wr32le(hdr + 88, new_entry_crc);
    wr32le(hdr + 16, 0);
    wr32le(hdr + 16, crc32_compute(hdr, GPT_HDR_SIZE));
    if (pwrite_full(fd, hdr, GPT_HDR_SIZE, g->disk_last_lba * g->sector) < 0)
        fail("write backup header: %s", strerror(errno));
    if (fsync(fd) < 0) fail("fsync backup region: %s", strerror(errno));

    if (pwrite_full(fd, new_entries, bytes, g->entry_lba * g->sector) < 0)
        fail("write primary entries: %s", strerror(errno));
    memcpy(hdr, g->raw, GPT_HDR_SIZE);
    wr32le(hdr + 88, new_entry_crc);
    wr32le(hdr + 16, 0);
    wr32le(hdr + 16, crc32_compute(hdr, GPT_HDR_SIZE));
    if (pwrite_full(fd, hdr, GPT_HDR_SIZE, g->sector) < 0)
        fail("write primary header: %s", strerror(errno));
    if (fsync(fd) < 0) fail("fsync primary region: %s", strerror(errno));

    uint8_t chk[GPT_HDR_SIZE];
    if (pread_full(fd, chk, GPT_HDR_SIZE, g->sector) < 0) return -1;
    if (memcmp(chk, hdr, GPT_HDR_SIZE) != 0) return -1;
    uint8_t *chk_entries = malloc(bytes);
    if (!chk_entries) return -1;
    if (pread_full(fd, chk_entries, bytes, g->entry_lba * g->sector) < 0) {
        free(chk_entries);
        return -1;
    }
    int ok = memcmp(chk_entries, new_entries, bytes) == 0
          && crc32_compute(chk_entries, bytes) == new_entry_crc;
    free(chk_entries);
    return ok ? 0 : -1;
}

static void print_entry(unsigned i, const uint8_t *raw, uint32_t sector, const char *node) {
    Entry e;
    entry_unpack(raw, &e);
    if (e.first == 0 && e.last == 0) return;
    uint64_t bytes = (e.last - e.first + 1) * sector;
    printf("entry: idx=%u name=%s first_lba=%" PRIu64 " last_lba=%" PRIu64
           " size_bytes=%" PRIu64 " size_gb=%.2f node=%s\n",
           i, e.name, e.first, e.last, bytes, bytes / 1073741824.0, node ? node : "-");
}

/* ---------------- size parse ---------------- */

static uint64_t parse_bytes(const char *s) {
    char *end = NULL;
    double v = strtod(s, &end);
    if (end == s) fail("bad size: %s", s);
    while (*end == ' ' || *end == '\t') end++;
    if (*end == 0) return (uint64_t)v;
    char u[8] = {0};
    size_t n = strlen(end);
    if (n > 6) fail("bad size suffix: %s", s);
    for (size_t i = 0; i < n; i++) u[i] = (char)toupper((unsigned char)end[i]);
    if (!strcmp(u, "GB")) return (uint64_t)(v * 1073741824.0);
    if (!strcmp(u, "MB")) return (uint64_t)(v * 1048576.0);
    if (!strcmp(u, "B"))  return (uint64_t)v;
    fail("bad size suffix (allowed: B/MB/GB): %s", s);
    return 0;
}

/* ---------------- modes ---------------- */

static int mode_info(int argc, char **argv, int idx) {
    if (idx + 1 >= argc) fail("--info needs <disk>");
    const char *disk = argv[idx + 1];
    int fd = open(disk, O_RDONLY);
    if (fd < 0) fail("open %s: %s", disk, strerror(errno));
    uint32_t sector = sector_bytes(fd);
    uint64_t total = disk_bytes(fd);
    Gpt g;
    load_gpt(fd, &g, sector);
    g.disk_last_lba = total / sector - 1;

    uint8_t mbr[512];
    int pmbr = 0;
    if (pread_full(fd, mbr, 512, 0) == 0 && mbr[510] == 0x55 && mbr[511] == 0xAA
        && mbr[446 + 4] == 0xEE)
        pmbr = 1;

    NodeMap *nodes = calloc(g.nentries, sizeof(NodeMap));
    if (nodes) {
        for (unsigned i = 0; i < g.nentries; i++) {
            Entry e;
            entry_unpack(g.entries + (size_t)i * GPT_ENTRY_SIZE, &e);
            nodes[i].first_byte = e.first * sector;
        }
        resolve_nodes(nodes, g.nentries);
    }
    printf("disk=%s disk_bytes=%" PRIu64 " sector_bytes=%" PRIu32
           " pmbr_protective=%s first_usable_lba=%" PRIu64 " last_usable_lba=%" PRIu64 "\n",
           disk, total, sector, pmbr ? "yes" : "NO", g.first_usable, g.last_usable);
    for (unsigned i = 0; i < g.nentries; i++) {
        Entry e;
        entry_unpack(g.entries + (size_t)i * GPT_ENTRY_SIZE, &e);
        if (e.first == 0 && e.last == 0) continue;
        print_entry(i, g.entries + (size_t)i * GPT_ENTRY_SIZE, sector,
                    nodes && nodes[i].node[0] ? nodes[i].node : "-");
    }
    free(nodes);
    free_gpt(&g);
    close(fd);
    return 0;
}

static int mode_backup(int argc, char **argv, int idx) {
    if (idx + 3 >= argc) fail("--backup needs <disk> <head_file> <tail_file>");
    const char *disk = argv[idx + 1], *hf = argv[idx + 2], *tf = argv[idx + 3];
    int fd = open(disk, O_RDONLY);
    if (fd < 0) fail("open %s: %s", disk, strerror(errno));
    uint64_t total = disk_bytes(fd);
    uint8_t *buf = malloc(BACKUP_BYTES);
    if (!buf) fail("oom");
    uint64_t head_bytes = total < BACKUP_BYTES ? total : BACKUP_BYTES;
    uint64_t tail_bytes = total < BACKUP_BYTES ? total : BACKUP_BYTES;
    if (pread_full(fd, buf, (size_t)head_bytes, 0) < 0) fail("read head: %s", strerror(errno));
    FILE *f = fopen(hf, "wb");
    if (!f) fail("create %s: %s", hf, strerror(errno));
    if (fwrite(buf, 1, (size_t)head_bytes, f) != head_bytes) fail("write %s", hf);
    fclose(f);
    if (pread_full(fd, buf, (size_t)tail_bytes, total - tail_bytes) < 0)
        fail("read tail: %s", strerror(errno));
    f = fopen(tf, "wb");
    if (!f) fail("create %s: %s", tf, strerror(errno));
    if (fwrite(buf, 1, (size_t)tail_bytes, f) != tail_bytes) fail("write %s", tf);
    fclose(f);
    free(buf);
    close(fd);
    say("backup OK: head=%" PRIu64 " B (%s), tail=%" PRIu64 " B (%s)",
        head_bytes, hf, tail_bytes, tf);
    return 0;
}

static int mode_restore(int argc, char **argv, int idx, int force) {
    if (idx + 3 >= argc) fail("--restore needs <disk> <head_file> <tail_file>");
    if (!force) fail("--restore is destructive: pass --force");
    const char *disk = argv[idx + 1], *hf = argv[idx + 2], *tf = argv[idx + 3];
    int fd = open(disk, O_RDWR);
    if (fd < 0) fail("open %s: %s", disk, strerror(errno));
    uint64_t total = disk_bytes(fd);
    uint64_t head_bytes = total < BACKUP_BYTES ? total : BACKUP_BYTES;
    uint64_t tail_bytes = total < BACKUP_BYTES ? total : BACKUP_BYTES;
    uint8_t *buf = malloc(BACKUP_BYTES);
    if (!buf) fail("oom");
    FILE *f = fopen(hf, "rb");
    if (!f) fail("open %s: %s", hf, strerror(errno));
    if (fread(buf, 1, (size_t)head_bytes, f) != head_bytes) fail("read %s (truncated?)", hf);
    fclose(f);
    if (pwrite_full(fd, buf, (size_t)head_bytes, 0) < 0)
        fail("restore head: %s", strerror(errno));
    f = fopen(tf, "rb");
    if (!f) fail("open %s: %s", tf, strerror(errno));
    if (fread(buf, 1, (size_t)tail_bytes, f) != tail_bytes) fail("read %s (truncated?)", tf);
    fclose(f);
    if (pwrite_full(fd, buf, (size_t)tail_bytes, total - tail_bytes) < 0)
        fail("restore tail: %s", strerror(errno));
    if (fsync(fd) < 0) fail("fsync: %s", strerror(errno));
    free(buf);
    close(fd);
    say("restore OK: head %" PRIu64 " B + tail %" PRIu64 " B written", head_bytes, tail_bytes);
    return 0;
}

static int mode_apply(int argc, char **argv, int idx, int dry_run, int force) {
    if (idx + 1 >= argc) fail("--apply needs <disk>");
    const char *disk = argv[idx + 1];
    const char *shrink_name = NULL;
    uint64_t new_end = 0;
    struct { const char *name; const char *type; uint64_t bytes; } adds[MAX_ADDS];
    int nadds = 0;
    for (int i = idx + 2; i < argc; i++) {
        if (!strcmp(argv[i], "--shrink") && i + 2 < argc) {
            shrink_name = argv[++i];
            new_end = strtoull(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--add") && i + 3 < argc) {
            if (nadds >= MAX_ADDS) fail("too many --add (max %d)", MAX_ADDS);
            adds[nadds].name = argv[i + 1];
            adds[nadds].type = argv[i + 2];
            adds[nadds].bytes = parse_bytes(argv[i + 3]);
            i += 3;
            nadds++;
        } else if (!strcmp(argv[i], "--dry-run") || !strcmp(argv[i], "--force")) {
            /* parsed by main()'s pre-scan; single token, nothing to consume */
        } else {
            fail("unknown apply argument: %s", argv[i]);
        }
    }
    if (!shrink_name || !new_end) fail("--apply requires --shrink <name> <new_end_lba>");
    if (nadds < 1) fail("--apply requires at least one --add");
    if (!dry_run && !force) fail("apply is destructive: pass --force (or --dry-run first)");

    int fd = open(disk, dry_run ? O_RDONLY : O_RDWR);
    if (fd < 0) fail("open %s: %s", disk, strerror(errno));
    uint32_t sector = sector_bytes(fd);
    uint64_t total = disk_bytes(fd);
    uint64_t align_lbas = ALIGN_BYTES / sector;
    Gpt g;
    load_gpt(fd, &g, sector);
    g.disk_last_lba = total / sector - 1;

    uint8_t mbr[512];
    if (pread_full(fd, mbr, 512, 0) < 0 || mbr[446 + 4] != 0xEE)
        fail("PMBR is not a protective 0xEE MBR — refusing (hybrid-MBR hazard)");

    int si = find_entry(&g, shrink_name);
    if (si < 0) fail("shrink target not found: %s", shrink_name);
    Entry se;
    entry_unpack(g.entries + (size_t)si * GPT_ENTRY_SIZE, &se);
    if (new_end >= se.last)
        fail("--shrink %s new_end_lba=%" PRIu64 " must be < current last_lba=%" PRIu64,
             shrink_name, new_end, se.last);
    if (new_end < se.first) fail("--shrink %s: new_end_lba below first_lba", shrink_name);
    if ((new_end + 1) % align_lbas != 0)
        fail("--shrink end LBA %" PRIu64 " breaks 1MiB alignment (sector=%u)", new_end, sector);

    uint64_t cur = (new_end + 1 + align_lbas - 1) / align_lbas * align_lbas;
    uint64_t add_first[MAX_ADDS], add_last[MAX_ADDS];
    for (int a = 0; a < nadds; a++) {
        if (adds[a].bytes % sector != 0) fail("--add %s: size not a multiple of sector", adds[a].name);
        uint64_t lb = adds[a].bytes / sector;
        if (lb == 0) fail("--add %s: zero size", adds[a].name);
        add_first[a] = cur;
        add_last[a] = cur + lb - 1;
        cur = add_last[a] + 1;
        if (add_last[a] > g.last_usable)
            fail("--add %s: ends at LBA %" PRIu64 " beyond last usable %" PRIu64
                 " (carve exceeds budget — shrink userdata more or shrink the keep amount)",
                 adds[a].name, add_last[a], g.last_usable);
    }

    for (unsigned i = 0; i < g.nentries; i++) {
        if ((int)i == si) continue;
        Entry e;
        entry_unpack(g.entries + (size_t)i * GPT_ENTRY_SIZE, &e);
        if (e.first == 0 && e.last == 0) continue;
        for (int a = 0; a < nadds; a++) {
            if (ranges_overlap(add_first[a], add_last[a], e.first, e.last))
                fail("--add %s [LBA %" PRIu64 "..%" PRIu64 "] overlaps existing entry "
                     "idx=%u name=%s [%" PRIu64 "..%" PRIu64 "]",
                     adds[a].name, add_first[a], add_last[a], i, e.name, e.first, e.last);
        }
    }

    int slots[MAX_ADDS];
    int nfree = 0;
    for (unsigned i = 0; i < g.nentries && nfree < nadds; i++) {
        if ((int)i == si) continue;
        if (entry_is_free(g.entries + (size_t)i * GPT_ENTRY_SIZE)) slots[nfree++] = (int)i;
    }
    if (nfree < nadds) fail("no free GPT entry slots (need %d, found %d)", nadds, nfree);

    uint8_t *new_entries = malloc((size_t)g.nentries * GPT_ENTRY_SIZE);
    if (!new_entries) fail("oom");
    memcpy(new_entries, g.entries, (size_t)g.nentries * GPT_ENTRY_SIZE);
    wr64le(new_entries + (size_t)si * GPT_ENTRY_SIZE + 40, new_end); /* shrink last_lba */
    for (int a = 0; a < nadds; a++) {
        uint8_t *e = new_entries + (size_t)slots[a] * GPT_ENTRY_SIZE;
        memset(e, 0, GPT_ENTRY_SIZE);
        const char *t = adds[a].type;
        const uint8_t *tg = NULL;
        uint8_t guid[16];
        if (!strcasecmp(t, "esp") || !strcasecmp(t, "efi")) tg = TYPE_ESP;
        else if (!strcasecmp(t, "msdata") || !strcasecmp(t, "basic") || !strcasecmp(t, "windows"))
            tg = TYPE_MSDATA;
        else if (guid_parse(t, guid) == 0) tg = guid;
        else fail("--add type must be esp|msdata or a GUID: %s", t);
        memcpy(e + 0, tg, 16);
        uint8_t pguid[16];
        if (guid_random(pguid) < 0) fail("/dev/urandom unavailable");
        memcpy(e + 16, pguid, 16);
        wr64le(e + 32, add_first[a]);
        wr64le(e + 40, add_last[a]);
        wr64le(e + 48, 0);
        entry_pack_name(e, adds[a].name);
    }
    uint32_t new_crc = crc32_compute(new_entries, (size_t)g.nentries * GPT_ENTRY_SIZE);

    printf("== apply plan (%s) ==\n", dry_run ? "DRY RUN, no writes" : "FORCE");
    printf("shrink: name=%s first_lba=%" PRIu64 " last_lba=%" PRIu64 " -> %" PRIu64 "\n",
           shrink_name, se.first, se.last, new_end);
    for (int a = 0; a < nadds; a++)
        printf("add: slot=%d name=%s type=%s first_lba=%" PRIu64 " last_lba=%" PRIu64
               " size_bytes=%" PRIu64 " size_gb=%.2f\n",
               slots[a], adds[a].name, adds[a].type, add_first[a], add_last[a],
               adds[a].bytes, adds[a].bytes / 1073741824.0);

    if (dry_run) {
        for (unsigned i = 0; i < g.nentries; i++)
            print_entry(i, new_entries + (size_t)i * GPT_ENTRY_SIZE, sector, NULL);
        say("DRY RUN OK — table valid, no writes performed");
        free(new_entries);
        free_gpt(&g);
        close(fd);
        return 0;
    }

    if (write_gpt(fd, &g, new_entries, new_crc) < 0) {
        fprintf(stderr, "gptwrite: WRITE-BACK VERIFICATION FAILED — do not reboot; "
                        "restore with: gptwrite --restore %s <head.bin> <tail.bin> --force\n", disk);
        free(new_entries);
        free_gpt(&g);
        close(fd);
        return 4;
    }
    say("apply OK — GPT patched and verified (backup written before primary)");
    for (int a = 0; a < nadds; a++) {
        int hits = 0;
        for (unsigned i = 0; i < g.nentries; i++) {
            Entry e;
            entry_unpack(g.entries + (size_t)i * GPT_ENTRY_SIZE, &e);
            if (e.first == 0 && e.last == 0) continue;
            if (strcmp(e.name, adds[a].name) == 0) hits++;
        }
        if (hits > 0)
            fprintf(stderr, "gptwrite: WARNING: name '%s' exists on %d entries — by-name "
                            "symlinks are ambiguous; resolve nodes via GPT scan "
                            "(gptwrite --info), never /dev/block/by-name\n",
                    adds[a].name, hits + 1);
    }
    free(new_entries);
    free_gpt(&g);
    close(fd);
    return 0;
}

static int mode_remove(int argc, char **argv, int idx, int force) {
    if (idx + 2 >= argc) fail("--remove needs <disk> <name>");
    if (!force) fail("--remove is destructive: pass --force");
    const char *disk = argv[idx + 1], *name = argv[idx + 2];
    int fd = open(disk, O_RDWR);
    if (fd < 0) fail("open %s: %s", disk, strerror(errno));
    uint32_t sector = sector_bytes(fd);
    uint64_t total = disk_bytes(fd);
    Gpt g;
    load_gpt(fd, &g, sector);
    g.disk_last_lba = total / sector - 1;
    int i = find_entry(&g, name);
    if (i < 0) fail("entry not found: %s", name);
    uint8_t *new_entries = malloc((size_t)g.nentries * GPT_ENTRY_SIZE);
    if (!new_entries) fail("oom");
    memcpy(new_entries, g.entries, (size_t)g.nentries * GPT_ENTRY_SIZE);
    memset(new_entries + (size_t)i * GPT_ENTRY_SIZE, 0, GPT_ENTRY_SIZE);
    uint32_t new_crc = crc32_compute(new_entries, (size_t)g.nentries * GPT_ENTRY_SIZE);
    if (write_gpt(fd, &g, new_entries, new_crc) < 0) {
        fprintf(stderr, "gptwrite: WRITE-BACK VERIFICATION FAILED — restore from backup\n");
        free(new_entries); free_gpt(&g); close(fd);
        return 4;
    }
    say("remove OK: entry %s (idx %d) zeroed in primary + backup tables", name, i);
    free(new_entries);
    free_gpt(&g);
    close(fd);
    return 0;
}

static int mode_rename(int argc, char **argv, int idx, int force) {
    if (idx + 4 >= argc) fail("--rename needs <disk> <old> <new>");
    if (!force) fail("--rename is destructive: pass --force");
    const char *disk = argv[idx + 1], *oldn = argv[idx + 2], *newn = argv[idx + 3];
    int fd = open(disk, O_RDWR);
    if (fd < 0) fail("open %s: %s", disk, strerror(errno));
    uint32_t sector = sector_bytes(fd);
    uint64_t total = disk_bytes(fd);
    Gpt g;
    load_gpt(fd, &g, sector);
    g.disk_last_lba = total / sector - 1;
    int i = find_entry(&g, oldn);
    if (i < 0) fail("entry not found: %s", oldn);
    uint8_t *new_entries = malloc((size_t)g.nentries * GPT_ENTRY_SIZE);
    if (!new_entries) fail("oom");
    memcpy(new_entries, g.entries, (size_t)g.nentries * GPT_ENTRY_SIZE);
    entry_pack_name(new_entries + (size_t)i * GPT_ENTRY_SIZE, newn);
    uint32_t new_crc = crc32_compute(new_entries, (size_t)g.nentries * GPT_ENTRY_SIZE);
    if (write_gpt(fd, &g, new_entries, new_crc) < 0) {
        fprintf(stderr, "gptwrite: WRITE-BACK VERIFICATION FAILED — restore from backup\n");
        free(new_entries); free_gpt(&g); close(fd);
        return 4;
    }
    say("rename OK: idx %d '%s' -> '%s'", i, oldn, newn);
    free(new_entries);
    free_gpt(&g);
    close(fd);
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2)
        fail("usage: gptwrite --info <disk> | --backup <disk> <head> <tail> | "
             "--restore <disk> <head> <tail> --force | "
             "--apply <disk> --shrink <name> <end_lba> --add <name> <type> <size>... "
             "[--dry-run|--force] | --remove <disk> <name> --force | "
             "--rename <disk> <old> <new> --force");
    int idx = 1;
    if (!strcmp(argv[idx], "--info")) return mode_info(argc, argv, idx);
    if (!strcmp(argv[idx], "--backup")) return mode_backup(argc, argv, idx);
    if (!strcmp(argv[idx], "--restore")) {
        int force = 0;
        for (int i = idx + 4; i < argc; i++) if (!strcmp(argv[i], "--force")) force = 1;
        return mode_restore(argc, argv, idx, force);
    }
    if (!strcmp(argv[idx], "--apply")) {
        int dry = 0, force = 0;
        for (int i = idx + 2; i < argc; i++) {
            if (!strcmp(argv[i], "--dry-run")) dry = 1;
            else if (!strcmp(argv[i], "--force")) force = 1;
        }
        if (dry && force) fail("--dry-run and --force are mutually exclusive");
        return mode_apply(argc, argv, idx, dry, force);
    }
    if (!strcmp(argv[idx], "--remove")) {
        int force = 0;
        for (int i = idx + 3; i < argc; i++) if (!strcmp(argv[i], "--force")) force = 1;
        return mode_remove(argc, argv, idx, force);
    }
    if (!strcmp(argv[idx], "--rename")) {
        int force = 0;
        for (int i = idx + 4; i < argc; i++) if (!strcmp(argv[i], "--force")) force = 1;
        return mode_rename(argc, argv, idx, force);
    }
    fail("unknown mode: %s", argv[idx]);
    return 2;
}
