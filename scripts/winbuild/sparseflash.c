/*
 * sparseflash — write a zstd-compressed Android sparse image stream to a
 * block device (or regular file), with target-size adaptation.
 *
 * Device-side flashing for the caihong Windows image pipeline
 * (docs/stage3-image-pipeline-blueprint.md §8, scheme D + scheme B adaptivity):
 *   - input: ordered segment files; each is an independent zstd frame whose
 *            decoded concatenation is one sparse v1 image
 *   - the sparse file header (28 B) comes from the first segment's stream;
 *     subsequent segments continue chunks seamlessly
 *   - don't-care ranges are skipped (seek) or zero-filled (--zero-fill,
 *     default on: scrubs stale data incl. the tail beyond the image)
 *   - adaptation: ioctl(BLKGETSIZE64) the target; REFUSE if the sparse image
 *     is larger than the target; zero-fill the tail if smaller
 *   - --info: print target size and exit (partition discovery)
 *
 * Encoder contract (img2simg.py): RAW chunks carry exactly one 4096 B block,
 * FILL chunks carry a 4-byte pattern, DONTCARE carries nothing. The parser
 * tolerates multi-block RAW/FILL anyway.
 *
 * CI builds: aarch64 static (device; libzstd linked in) and x86-64 (host
 * self-test round-trip). No deps beyond libzstd.
 *
 * Usage:
 *   sparseflash --info <target>
 *   sparseflash [--zero-fill|--no-zero-fill] [--progress N] <target> <seg1.zst> [seg2.zst ...]
 */

#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <linux/fs.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <zstd.h>

#define SPARSE_MAGIC 0xED26FF3Au
#define CHUNK_RAW 0xCAC1u
#define CHUNK_FILL 0xCAC2u
#define CHUNK_DONTCARE 0xCAC3u
#define CHUNK_CRC32 0xCAC4u
#define BLOCK 4096u
#define FILE_HDR_SZ 28u
#define CHUNK_HDR_SZ 8u   /* sparse v1: u16 type + u16 blocks + u32 total_sz */
#define MAX_SEGMENTS 1024

static void fail(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(2);
}

static int64_t target_size(int fd) {
    uint64_t sz = 0;
    if (ioctl(fd, BLKGETSIZE64, &sz) == 0) return (int64_t)sz;
    off_t end = lseek(fd, 0, SEEK_END); /* regular file (self-test) */
    if (end < 0) fail("cannot determine target size: %s", strerror(errno));
    return (int64_t)end;
}

/* ---------------- byte source: concatenated zstd-decoded segments ------------ */

typedef struct {
    FILE *fp;
    const char *const *segs;
    int nsegs, seg_idx;
    ZSTD_DStream *ds;
    uint8_t inbuf[1 << 20];
    uint8_t outbuf[4 << 20];
    size_t in_pos, in_size;
    size_t out_pos, out_size;
    int in_eof, stream_done;
} Source;

static int src_open_next(Source *s) {
    if (s->fp) { fclose(s->fp); s->fp = NULL; }
    while (s->seg_idx < s->nsegs) {
        const char *path = s->segs[s->seg_idx++];
        s->fp = fopen(path, "rb");
        if (s->fp) return 1;
        fprintf(stderr, "sparseflash: cannot open segment %s: %s\n", path, strerror(errno));
    }
    return 0;
}

/* 1 if outbuf holds data, 0 at total end of all segments. */
static int src_fill(Source *s) {
    for (;;) {
        if (s->out_pos < s->out_size) return 1;
        if (s->stream_done) {
            if (!src_open_next(s)) return 0;
            ZSTD_initDStream(s->ds);
            s->in_pos = s->in_size = 0;
            s->in_eof = 0;
            s->stream_done = 0;
            continue;
        }
        if (s->in_pos >= s->in_size && !s->in_eof) {
            size_t n = fread(s->inbuf, 1, sizeof(s->inbuf), s->fp);
            s->in_size = n;
            s->in_pos = 0;
            if (n == 0) s->in_eof = 1;
        }
        if (s->in_pos >= s->in_size && s->in_eof)
            fail("segment stream ended mid-frame (truncated segment %d)", s->seg_idx - 1);
        ZSTD_inBuffer in = { s->inbuf, s->in_size, s->in_pos };
        ZSTD_outBuffer out = { s->outbuf, sizeof(s->outbuf), 0 };
        size_t ret = ZSTD_decompressStream(s->ds, &out, &in);
        if (ZSTD_isError(ret)) fail("zstd decode error: %s", ZSTD_getErrorName(ret));
        s->in_pos = in.pos;
        s->out_pos = 0;
        s->out_size = out.pos;
        if (ret == 0) s->stream_done = 1;
    }
}

/* Read exactly n bytes. 0 = ok, -1 = unexpected end. */
static int src_read(Source *s, uint8_t *dst, size_t n) {
    size_t got = 0;
    while (got < n) {
        if (!src_fill(s)) return -1;
        size_t avail = s->out_size - s->out_pos;
        size_t want = n - got;
        size_t take = avail < want ? avail : want;
        memcpy(dst + got, s->outbuf + s->out_pos, take);
        s->out_pos += take;
        got += take;
    }
    return 0;
}

/* ---------------- writer ------------------------------------------------------ */

static const uint8_t zero_block[BLOCK];

static int64_t pwrite_full(int fd, const uint8_t *buf, int64_t n, int64_t off) {
    int64_t done = 0;
    while (done < n) {
        ssize_t w = pwrite(fd, buf + done, (size_t)(n - done), (off_t)(off + done));
        if (w < 0) { if (errno == EINTR) continue; return -1; }
        if (w == 0) return -1;
        done += w;
    }
    return done;
}

static int64_t write_zeros(int fd, int64_t n, int64_t off) {
    int64_t done = 0;
    while (done < n) {
        int64_t step = n - done;
        if (step > (int64_t)sizeof(zero_block)) step = sizeof(zero_block);
        if (pwrite_full(fd, zero_block, step, off + done) < 0) return -1;
        done += step;
    }
    return done;
}

int main(int argc, char **argv) {
    int zero_fill = 1;          /* scrub don't-care + tail by default */
    int progress_every = 50000;
    int info_only = 0;
    const char *target = NULL;
    const char *segs[MAX_SEGMENTS];
    int nsegs = 0;

    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--info")) info_only = 1;
        else if (!strcmp(argv[i], "--zero-fill")) zero_fill = 1;
        else if (!strcmp(argv[i], "--no-zero-fill")) zero_fill = 0;
        else if (!strcmp(argv[i], "--progress") && i + 1 < argc) progress_every = atoi(argv[++i]);
        else if (argv[i][0] == '-' && argv[i][1]) fail("unknown option %s", argv[i]);
        else if (!target) target = argv[i];
        else if (nsegs < MAX_SEGMENTS) segs[nsegs++] = argv[i];
        else fail("too many segments (max %d)", MAX_SEGMENTS);
    }
    if (!target) fail("usage: sparseflash [--info] [--zero-fill|--no-zero-fill] [--progress N] <target> <seg.zst> [...]");

    int fd = open(target, O_WRONLY);
    if (fd < 0) fail("cannot open target %s: %s", target, strerror(errno));
    int64_t dev_size = target_size(fd);
    printf("target=%s size=%" PRId64 " bytes (%.3f GiB)\n", target, dev_size, dev_size / 1073741824.0);
    if (info_only) { close(fd); return 0; }
    if (nsegs == 0) fail("no segments given");

    Source src;
    memset(&src, 0, sizeof(src));
    src.segs = segs;
    src.nsegs = nsegs;
    src.ds = ZSTD_createDStream();
    if (!src.ds) fail("zstd ctx alloc");
    if (ZSTD_isError(ZSTD_initDStream(src.ds))) fail("zstd init");
    if (!src_open_next(&src)) fail("no readable segments");

    uint8_t fh[FILE_HDR_SZ];
    if (src_read(&src, fh, FILE_HDR_SZ) != 0) fail("truncated: sparse header missing");
    uint32_t magic, block_sz, total_blocks, total_chunks, image_size_f;
    uint16_t major, minor, fh_sz, ch_sz;
    memcpy(&magic, fh + 0, 4); memcpy(&major, fh + 4, 2); memcpy(&minor, fh + 6, 2);
    memcpy(&fh_sz, fh + 8, 2); memcpy(&ch_sz, fh + 10, 2);
    memcpy(&block_sz, fh + 12, 4); memcpy(&total_blocks, fh + 16, 4);
    memcpy(&total_chunks, fh + 20, 4); memcpy(&image_size_f, fh + 24, 4);
    if (magic != SPARSE_MAGIC) fail("bad sparse magic %08x", magic);
    if (major != 1 || minor != 0) fail("unsupported sparse v%u.%u", major, minor);
    if (fh_sz != FILE_HDR_SZ || ch_sz != CHUNK_HDR_SZ || block_sz != BLOCK)
        fail("bad geometry fh=%u ch=%u blk=%u", fh_sz, ch_sz, block_sz);
    int64_t virtual_bytes = (int64_t)total_blocks * BLOCK;
    printf("sparse: blocks=%u chunks=%u virtual=%" PRId64 " bytes (%.3f GiB)\n",
           total_blocks, total_chunks, virtual_bytes, virtual_bytes / 1073741824.0);

    if (virtual_bytes > dev_size)
        fail("REFUSED: image virtual size %" PRId64 " > target size %" PRId64
             " — build with part_size <= target size (sparseflash --info reads it)",
             virtual_bytes, dev_size);

    int64_t write_off = 0;      /* cursor in virtual image bytes */
    int64_t written = 0, zeroed = 0, skipped = 0;
    uint8_t hdr[CHUNK_HDR_SZ], payload[BLOCK];

    for (uint32_t ci = 0; ci < total_chunks; ci++) {
        if (src_read(&src, hdr, CHUNK_HDR_SZ) != 0) fail("truncated: chunk %u header", ci);
        uint16_t ctype, cblocks;
        uint32_t ctot;
        memcpy(&ctype, hdr + 0, 2); memcpy(&cblocks, hdr + 2, 2); memcpy(&ctot, hdr + 4, 4);
        int64_t span = (int64_t)cblocks * BLOCK;
        switch (ctype) {
        case CHUNK_RAW: {
            int64_t remaining = span;
            while (remaining > 0) {
                int64_t step = remaining > (int64_t)BLOCK ? (int64_t)BLOCK : remaining;
                if (src_read(&src, payload, (size_t)step) != 0)
                    fail("truncated: raw chunk %u", ci);
                if (pwrite_full(fd, payload, step, write_off) < 0)
                    fail("pwrite raw chunk %u at %" PRId64 ": %s", ci, write_off, strerror(errno));
                write_off += step;
                written += step;
                remaining -= step;
            }
            break;
        }
        case CHUNK_FILL: {
            uint8_t pattern[4];
            if (src_read(&src, pattern, 4) != 0) fail("truncated: fill chunk %u", ci);
            uint8_t block[BLOCK];
            for (int o = 0; o < (int)BLOCK; o += 4) memcpy(block + o, pattern, 4);
            for (int64_t b = 0; b < span; b += BLOCK) {
                int64_t step = span - b > (int64_t)BLOCK ? (int64_t)BLOCK : span - b;
                if (pwrite_full(fd, block, step, write_off + b) < 0)
                    fail("pwrite fill chunk %u: %s", ci, strerror(errno));
                written += step;
            }
            write_off += span;
            break;
        }
        case CHUNK_DONTCARE:
            if (zero_fill) {
                if (write_zeros(fd, span, write_off) < 0)
                    fail("zero-fill chunk %u: %s", ci, strerror(errno));
                zeroed += span;
            } else {
                if (lseek(fd, span, SEEK_CUR) < 0) fail("lseek chunk %u: %s", ci, strerror(errno));
                skipped += span;
            }
            write_off += span;
            break;
        case CHUNK_CRC32:
            /* carries no blocks; skip its 4-byte payload if present */
            if (ctot == CHUNK_HDR_SZ + 4) {
                uint8_t crc[4];
                if (src_read(&src, crc, 4) != 0) fail("truncated: crc chunk %u", ci);
            }
            break;
        default:
            fail("unknown chunk type %04x at chunk %u", ctype, ci);
        }
        if (progress_every > 0 && (ci + 1) % (uint32_t)progress_every == 0)
            fprintf(stderr, "sparseflash: chunk %u/%u, write_off=%" PRId64 " (%.1f GiB)\n",
                    ci + 1, total_chunks, write_off, write_off / 1073741824.0);
    }

    if (write_off != virtual_bytes)
        fail("chunk stream ended at %" PRId64 ", header declares %" PRId64, write_off, virtual_bytes);

    /* scheme B adaptivity: image smaller than target -> scrub the tail */
    if (virtual_bytes < dev_size) {
        int64_t tail = dev_size - virtual_bytes;
        if (zero_fill) {
            printf("tail: zero-filling %" PRId64 " bytes (%.3f GiB) beyond image end\n",
                   tail, tail / 1073741824.0);
            if (write_zeros(fd, tail, virtual_bytes) < 0)
                fail("tail zero-fill: %s", strerror(errno));
            zeroed += tail;
        } else {
            printf("tail: %" PRId64 " bytes beyond image end left untouched\n", tail);
        }
    }

    if (fsync(fd) != 0) fprintf(stderr, "sparseflash: fsync warning: %s\n", strerror(errno));
    close(fd);

    printf("done: virtual=%" PRId64 " written_data=%" PRId64 " zeroed=%" PRId64 " skipped=%" PRId64 "\n",
           virtual_bytes, written, zeroed, skipped);
    printf("target fully covered: %s\n", written + zeroed + skipped == dev_size ? "yes" : "CHECK");
    return 0;
}
