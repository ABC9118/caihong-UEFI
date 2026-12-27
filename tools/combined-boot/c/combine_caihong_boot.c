/*
 * combine_caihong_boot.c — caihong 合体 BOOT 组装/校验器（C 移植版，CI 与安卓 App 同源）
 *
 * 与 tools/combined-boot/combine_caihong_boot.py 同算法、同守卫（逐函数对照移植）。
 * 请求页写者口径 = CHSB2 默认（融合批 #150：与选择器 v7-FUSED 协议感知读者 +
 *   主仓 Python packer（#138 GUI 批 apply）+ bootswitch/SetDefault 全链路
 *   同口径原子切换，无过渡窗口）：
 *   64B 记录 = magic 'CHSB'/ver=2@4/size=64@8/target@12/seq u64@16/
 *   generation[16]=FD sha256 前 16 字节@24/crc32([40,44) 归零整记录)@40/
 *   reserved 零@44，余页零。
 *   --protocol chsb1 产 v1 对照件（16B 三字段 magic/target@4/~target@8/
 *   seq u32(掩码)@12，余页零；选择器 v1 兼容映射接受）。
 * 一份源码两用：
 *   - CI：x86_64 原生编译，与 Python 版做黄金回归双跑对账（fixture 与真件两级）；
 *   - 安卓 App：aarch64-linux-android 静态交叉编译，经 Release 资产分发，App 内
 *     su 执行（现场读 boot_b 节点 -> 组装 -> 写回 boot_b 节点，零中间文件落地）。
 * 对 Python 版（main v1）的增强：--stock/--out 支持块设备节点（stat S_ISBLK 判定）。
 *   节点输入：默认跳过 sha 基线钉死（现读现修口径；显式 --expect-sha256 则校验）
 *     【NET-C2 返工：has_expect 标志实现，文书三处口径与实现一致】；
 *   节点输出：强制 --force（写 boot 分区=最高风险类操作）。
 * 输入口径：只受 raw boot 镜像（.img）。xz/gz 解压在 CI 前置步完成
 *   （build-combined-boot.yml 既有 xz -dc 步）；App 读节点即 raw。
 * 有意收紧（对 Python 版）：FD 尺寸守卫无条件化（Python 版 append 模式不校验
 *   fd 尺寸=布局假设缺口；本版一律校验 FD_SIZE，拒超守卫失真输入）。
 *
 * 布局（krel = 相对 kernel 段基址 = 文件偏移 - PAGE）：
 *   krel 0                boot 头（header_version=4，header_size=1584）
 *   krel PAGE             原厂 arm64 Image（kernel_size 字节，原样）
 *   ...                   原厂 AVB vbmeta blob + 零填充 + 末尾 64B AVBf
 *   PAGE+span+0x00000     请求页 4 KiB（v1 记录 16B 余零；chsb2 对照件=64B 记录）
 *   PAGE+span+0x10000     选择器槽 64 KiB（M2 外部选择器；M1b 留零）
 *   PAGE+span+0x20000     Mu BootShim 112 B（位置无关，头里带 FD_BASE/FD_SIZE）
 *   PAGE+span+0x20000+shim  SILICIUM_UEFI.fd 4 MiB（原始非压缩）
 *   span = 原厂 Image 头 +0x10 的 image_size（内核内存跨度，含 BSS），
 *   所以载荷落在内核内存足迹之外，不会被 BSS 清零覆盖。
 *
 * 模式（语义与 Python 版逐字一致）：
 *   verify   M0 只读校验 + 无损重排自检（不产出镜像）
 *   append   M1 仅追加载荷 + 放大 kernel_size，code1 不跳 -> Android 行为零改变
 *   uefi     M1b code1 直接跳 BootShim -> 恒定进 UEFI（免电脑验证 FD 位置可用性）
 *   request  M2  code1 跳外部选择器（--selector），选择器读请求页决定 Android/UEFI
 *
 * 指令编码：只用已用真机 Mu BootShim 逐位对齐验证过的编码（B / BR）。
 * ADR、LDR-literal 的域位置未经本地工具链验证，需要读内存地址的逻辑
 * （请求页判断、PMIC 按键窗口）一律由 CI 的 clang 编成 --selector 交进来，
 * 本程序不手写（与 Python 版纪律一致）。
 *
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <getopt.h>
#include <inttypes.h>
#if defined(__linux__)
#include <linux/fs.h>
#include <sys/ioctl.h>
#endif
#if defined(_WIN32)
#include <io.h>                 /* _commit/_fileno（宿主语法门口径） */
#endif
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* ------------------------------------------------------------------ */
/* 常量（与 Python 版逐字一致；CHSB2 增补与 #138 staged packer 同口径） */
/* ------------------------------------------------------------------ */

#define PAGE            4096u
#define FOOTER_BYTES    64u
#define SEL_SLOT        0x10000u          /* 请求页槽 / 选择器槽 / 载荷区步长 */
#define REQ_MAGIC       0x43485342u       /* 'CHSB' */
#define TARGET_ANDROID  0u
#define TARGET_UEFI     1u
#define FD_BASE         0xA7100000ULL
#define FD_SIZE         0x400000u         /* 4 MiB 原始非压缩 FD */
#define EXPECTED_SHA    "e4890b8e56832c75a9a6f8d583c8dbb3d120464a9e725aa4bd15afc412ee0ee9"

#define SHIM_MIN_BYTES  0x70u             /* BootShim 最小尺寸（头校验需求） */

/* CHSB2 v2 请求页记录（默认写者；对照 #138 GUI 批 packer request_page
 * chsb2 分支，融合批 #150 起与选择器 v7-FUSED 读者同口径默认）。
 * v1 对照记录=16B 三字段，见 request_page_chsb1（--protocol chsb1；
 * 选择器 v1 兼容映射接受） */
#define REQ_VER2        2u
#define REQ_REC_SIZE    64u
#define REQ_CRC_OFF     40u
#define GEN_BYTES       16u
/* 协议枚举（--protocol chsb2|chsb1，默认 chsb2=与选择器 v7-FUSED 协议感知读者一致） */
#define PROTOCOL_CHSB2  2
#define PROTOCOL_CHSB1  1

/* ------------------------------------------------------------------ */
/* 基础工具                                                            */
/* ------------------------------------------------------------------ */

static void die(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "combine: ");
    vfprintf(stderr, fmt, ap);
    fputc('\n', stderr);
    va_end(ap);
    exit(1);
}

static void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p)
        die("out of memory: %zu bytes", n);
    return p;
}

static uint32_t rd32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t rd64le(const uint8_t *p)
{
    return (uint64_t)rd32le(p) | ((uint64_t)rd32le(p + 4) << 32);
}

static uint64_t rd64be(const uint8_t *p)
{
    return ((uint64_t)p[0] << 56) | ((uint64_t)p[1] << 48) |
           ((uint64_t)p[2] << 40) | ((uint64_t)p[3] << 32) |
           ((uint64_t)p[4] << 24) | ((uint64_t)p[5] << 16) |
           ((uint64_t)p[6] << 8)  | (uint64_t)p[7];
}

static void wr32le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void wr64le(uint8_t *p, uint64_t v)
{
    wr32le(p, (uint32_t)(v & 0xFFFFFFFFu));
    wr32le(p + 4, (uint32_t)(v >> 32));
}

/* ------------------------------------------------------------------ */
/* SHA-256（FIPS 180-4，公共领域算法实现，随 C 件入库）                 */
/* ------------------------------------------------------------------ */

typedef struct {
    uint32_t state[8];
    uint64_t bitlen;
    uint8_t buf[64];
    size_t buflen;
} sha256_ctx;

static const uint32_t SHA256_K[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u,
    0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
    0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
    0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u,
    0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
    0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u,
    0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u,
    0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
    0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

static uint32_t rotr32(uint32_t x, unsigned n)
{
    return (x >> n) | (x << (32u - n));
}

static void sha256_transform(sha256_ctx *c, const uint8_t blk[64])
{
    uint32_t w[64];
    uint32_t a, b, cc, d, e, f, g, h;
    int i;

    for (i = 0; i < 16; ++i)
        w[i] = ((uint32_t)blk[i * 4] << 24) | ((uint32_t)blk[i * 4 + 1] << 16) |
               ((uint32_t)blk[i * 4 + 2] << 8) | (uint32_t)blk[i * 4 + 3];
    for (; i < 64; ++i) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = c->state[0]; b = c->state[1]; cc = c->state[2]; d = c->state[3];
    e = c->state[4]; f = c->state[5]; g = c->state[6]; h = c->state[7];
    for (i = 0; i < 64; ++i) {
        uint32_t S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = h + S1 + ch + SHA256_K[i] + w[i];
        uint32_t S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & cc) ^ (b & cc);
        uint32_t t2 = S0 + maj;
        h = g; g = f; f = e; e = d + t1;
        d = cc; cc = b; b = a; a = t1 + t2;
    }
    c->state[0] += a; c->state[1] += b; c->state[2] += cc; c->state[3] += d;
    c->state[4] += e; c->state[5] += f; c->state[6] += g; c->state[7] += h;
}

static void sha256_init(sha256_ctx *c)
{
    static const uint32_t iv[8] = {
        0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
        0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u
    };
    memcpy(c->state, iv, sizeof(iv));
    c->bitlen = 0;
    c->buflen = 0;
}

static void sha256_update(sha256_ctx *c, const uint8_t *p, size_t n)
{
    c->bitlen += (uint64_t)n * 8;
    if (c->buflen) {
        size_t take = 64 - c->buflen;
        if (take > n)
            take = n;
        memcpy(c->buf + c->buflen, p, take);
        c->buflen += take;
        p += take;
        n -= take;
        if (c->buflen == 64) {
            sha256_transform(c, c->buf);
            c->buflen = 0;
        }
    }
    while (n >= 64) {
        sha256_transform(c, p);
        p += 64;
        n -= 64;
    }
    if (n) {
        memcpy(c->buf, p, n);
        c->buflen = n;
    }
}

static void sha256_final(sha256_ctx *c, uint8_t out[32])
{
    uint64_t bits = c->bitlen;
    uint8_t pad = 0x80;
    int i;
    sha256_update(c, &pad, 1);
    pad = 0x00;
    while (c->buflen != 56)
        sha256_update(c, &pad, 1);
    {
        uint8_t lenbe[8];
        for (i = 7; i >= 0; --i) {
            lenbe[i] = (uint8_t)(bits & 0xFFu);
            bits >>= 8;
        }
        sha256_update(c, lenbe, 8);
    }
    for (i = 0; i < 8; ++i) {
        out[i * 4]     = (uint8_t)(c->state[i] >> 24);
        out[i * 4 + 1] = (uint8_t)(c->state[i] >> 16);
        out[i * 4 + 2] = (uint8_t)(c->state[i] >> 8);
        out[i * 4 + 3] = (uint8_t)(c->state[i]);
    }
}

static void sha256_hex(const uint8_t *p, size_t n, char out[65])
{
    sha256_ctx c;
    uint8_t digest[32];
    int i;
    sha256_init(&c);
    sha256_update(&c, p, n);
    sha256_final(&c, digest);
    for (i = 0; i < 32; ++i)
        sprintf(out + i * 2, "%02x", digest[i]);
    out[64] = '\0';
}

/* hex 字符串前 32 字符 -> 16 字节（generation 构建，packer bytes.fromhex(sha)[:16] 同口径） */
static void hex16_to_bytes(const char *hex, uint8_t out[GEN_BYTES])
{
    size_t i;
    for (i = 0; i < GEN_BYTES; ++i) {
        unsigned v;
        if (sscanf(hex + i * 2, "%2x", &v) != 1)
            die("FD sha256 hex 解析失败（generation 构建）");
        out[i] = (uint8_t)v;
    }
}

/* ------------------------------------------------------------------ */
/* CRC32（IEEE reflected，多项式 0xEDB88320——与 chv_chsb2.c ChvCrc32   */
/* 及 packer zlib.crc32 同式；请求页 v2 记录 CRC 用）                    */
/* ------------------------------------------------------------------ */

static uint32_t crc32_ieee(const uint8_t *p, size_t n)
{
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;
    unsigned b;
    for (i = 0; i < n; ++i) {
        crc ^= p[i];
        for (b = 0; b < 8; ++b)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

/* ------------------------------------------------------------------ */
/* 文件 / 节点 IO（stdio 口径三平台一致；节点 pread 仅 Linux/Android）  */
/* ------------------------------------------------------------------ */

typedef struct {
    char path[1024];
    int fd;
    int is_node;          /* S_ISBLK：块设备节点（boot 分区） */
    uint64_t size;        /* 字节尺寸（节点=BLKGETSIZE64） */
    uint8_t *blob;        /* 全内存镜像（与 Python 版同口径） */
} image_t;

static void image_open(image_t *im, const char *path)
{
    struct stat st;
    FILE *f;
    snprintf(im->path, sizeof(im->path), "%s", path);
    im->fd = -1;
    im->blob = NULL;
    im->size = 0;
    im->is_node = 0;
    if (stat(path, &st) < 0)
        die("stat %s: %s", path, strerror(errno));
    im->is_node = S_ISBLK(st.st_mode);
    if (im->is_node) {
#if defined(__linux__)
        uint64_t off = 0;
        im->fd = open(path, O_RDONLY);
        if (im->fd < 0)
            die("open %s: %s", path, strerror(errno));
        if (ioctl(im->fd, BLKGETSIZE64, &im->size) < 0) {
            close(im->fd);
            die("BLKGETSIZE64 %s: %s（节点输入必须是块设备节点）", path, strerror(errno));
        }
        im->blob = xmalloc((size_t)im->size);
        while (off < im->size) {
            ssize_t r = pread(im->fd, im->blob + off, (size_t)(im->size - off), (off_t)off);
            if (r < 0)
                die("pread %s @0x%" PRIx64 ": %s", path, off, strerror(errno));
            if (r == 0)
                die("pread %s: 意外 EOF @0x%" PRIx64 "（读得 %" PRIu64 "/%" PRIu64 "）",
                    path, off, off, im->size);
            off += (uint64_t)r;
        }
        close(im->fd);
#else
        die("%s: 块设备节点输入仅 Linux/Android 口径", path);
#endif
    } else {
        if (!S_ISREG(st.st_mode))
            die("%s: 既非常规文件也非常规块设备节点（mode=%o）", path, (unsigned)st.st_mode);
        im->size = (uint64_t)st.st_size;
        im->blob = xmalloc((size_t)im->size);
        f = fopen(path, "rb");
        if (!f)
            die("open %s: %s", path, strerror(errno));
        if (fread(im->blob, 1, (size_t)im->size, f) != (size_t)im->size)
            die("fread %s 失败（尺寸变化？）", path);
        fclose(f);
    }
    if (im->size == 0 || (im->size % PAGE) != 0)
        die("%s: 分区尺寸 %" PRIu64 " 非页对齐或为空", path, im->size);
    im->fd = -1;
}

static void image_close(image_t *im)
{
    free(im->blob);
    im->blob = NULL;
}

/* 全量写（文件 "wb" O_TRUNC；节点 "r+b" 不截断且调用方已确认 --force）。
 * stdio 口径三平台一致；落盘 commit 用 fsync（Linux/Android）/_commit（Windows）。 */
static void image_write_all(const char *path, const uint8_t *blob, uint64_t size,
                            int is_node)
{
    FILE *f = fopen(path, is_node ? "r+b" : "wb");
    if (!f)
        die("open for write %s: %s", path, strerror(errno));
    if (fwrite(blob, 1, (size_t)size, f) != (size_t)size)
        die("fwrite %s 失败", path);
    if (fflush(f) != 0)
        die("fflush %s: %s", path, strerror(errno));
#if defined(_WIN32)
    if (_commit(_fileno(f)) != 0)
#else
    if (fsync(fileno(f)) != 0)
#endif
        die("commit %s: %s", path, strerror(errno));
    if (fclose(f) != 0)
        die("fclose %s: %s", path, strerror(errno));
}

/* ------------------------------------------------------------------ */
/* arm64 指令编码（与 Python 版逐字一致）                              */
/* ------------------------------------------------------------------ */

static uint32_t enc_b(uint64_t pos, uint64_t dst)
{
    int64_t delta = (int64_t)dst - (int64_t)pos;
    int64_t imm26;
    if ((delta & 3u) != 0)
        die("branch target must be 4-byte aligned");
    imm26 = delta / 4;
    if (imm26 < -(1LL << 25) || imm26 >= (1LL << 25))
        die("branch out of +/-128MiB range");
    return 0x14000000u | (uint32_t)(imm26 & 0x3FFFFFFu);
}

static int decode_b(uint32_t word, int64_t *out)
{
    int64_t imm26;
    if ((word >> 26) != 5u)
        return 0;
    imm26 = (int64_t)(word & 0x3FFFFFFu);
    if (imm26 & (1LL << 25))
        imm26 -= (1LL << 26);
    *out = imm26 * 4;
    return 1;
}

/* ------------------------------------------------------------------ */
/* 原厂镜像解析 / 校验（StockBoot，守卫与 Python 版逐条对应）          */
/* ------------------------------------------------------------------ */

typedef struct {
    const char *source;         /* basename */
    uint8_t *blob;
    uint64_t size;
    uint32_t kernel_size;         /* boot 头 @8 */
    uint32_t header_size;         /* @20 */
    uint32_t header_version;      /* @40 */
    uint32_t code0, code1;        /* Image 头 @PAGE */
    uint64_t text_offset;         /* Image @PAGE+8 */
    uint64_t image_size;          /* Image @PAGE+16 = span */
    uint64_t stext;               /* code1 反解目标（krel） */
    uint64_t span;
    uint64_t vb_off, vb_size, vb_end;
    uint64_t footer_start;
    uint64_t pad_start, pad_len;
} stock_boot_t;

static void stock_parse(stock_boot_t *s, image_t *im, const char *expect_sha)
{
    const uint8_t *b = im->blob;
    uint64_t n = im->size;
    uint64_t i;
    char sha[65];
    const char *slash = strrchr(im->path, '/');
    const char *bs = strrchr(im->path, '\\');
    const char *base = im->path;
    if (slash && (!bs || slash >= bs))
        base = slash + 1;
    else if (bs)
        base = bs + 1;

    s->source = base;
    s->blob = im->blob;
    s->size = n;
    s->kernel_size = rd32le(b + 8);
    s->header_size = rd32le(b + 20);
    s->header_version = rd32le(b + 40);

    if (memcmp(b, "ANDROID!", 8) != 0)
        die("不是 Android boot 镜像（magic 不匹配）");
    if (s->header_version != 4)
        die("header_version=%u，本机 ABL 要求 v4", s->header_version);
    if (s->header_size != 1584u)
        die("header_size=%u，与已验证的原厂布局不符", s->header_size);
    if (s->kernel_size < 64u || PAGE + (uint64_t)s->kernel_size > n)
        die("kernel_size 越界：%u", s->kernel_size);
    if (memcmp(b + PAGE, "MZ", 2) != 0)
        die("kernel 段不是原始 arm64 Image（缺 MZ）");

    s->code0 = rd32le(b + PAGE);
    s->code1 = rd32le(b + PAGE + 4);
    s->text_offset = rd64le(b + PAGE + 8);
    s->image_size = rd64le(b + PAGE + 16);
    {
        int64_t off;
        if (!decode_b(s->code1, &off))
            die("Image code1 不是 B 指令，无法定位 stext");
        s->stext = (uint64_t)(off + 4);
    }
    if (!(64 <= s->stext && s->stext < (uint64_t)s->kernel_size))
        die("stext=%" PRIu64 " 不在 kernel 段内", s->stext);
    s->span = s->image_size;
    if (s->span < (uint64_t)s->kernel_size)
        die("image_size(%" PRIu64 ") < kernel_size(%u)，内存跨度异常", s->span, s->kernel_size);

    /* AVBf footer / vbmeta blob */
    if (memcmp(b + n - FOOTER_BYTES, "AVBf", 4) != 0)
        die("末尾 64 字节不是 AVBf footer");
    s->vb_off = rd64be(b + n - FOOTER_BYTES + 20);
    s->vb_size = rd64be(b + n - FOOTER_BYTES + 28);
    if (s->vb_off + s->vb_size > n - FOOTER_BYTES ||
        memcmp(b + s->vb_off, "AVB0", 4) != 0)
        die("vbmeta blob 缺失（0x%" PRIx64 "）", s->vb_off);
    s->vb_end = s->vb_off + s->vb_size;
    s->footer_start = n - FOOTER_BYTES;

    /* 载荷落地区域必须当前全零（否则会踩掉真实数据） */
    s->pad_start = (s->vb_end > PAGE + s->span) ? s->vb_end : (PAGE + s->span);
    s->pad_len = s->footer_start - s->pad_start;
    for (i = s->pad_start; i < s->footer_start; ++i) {
        if (b[i] != 0)
            die("零填充区在 0x%" PRIx64 " 处非零，布局假设不成立", i);
    }
    if (s->pad_len < 2ull * SEL_SLOT + FD_SIZE + 0x20000u)
        die("零填充区不足：只有 %" PRIu64 " 字节", s->pad_len);

    /* 原厂 sha256 钉死（节点输入默认跳过——现读现修口径；显式 --expect-sha256 则校验） */
    if (expect_sha && expect_sha[0]) {
        sha256_hex(b, (size_t)n, sha);
        if (strcmp(sha, expect_sha) != 0)
            die("原厂镜像 sha256 与清单不符：%s（应为 %s）", sha, expect_sha);
    }
}

static void stock_offsets(const stock_boot_t *s, uint64_t *req_file,
                          uint64_t *sel_file, uint64_t *shim_file,
                          uint64_t *req_krel, uint64_t *sel_krel, uint64_t *shim_krel)
{
    uint64_t base = PAGE + s->span;
    *req_file = base;
    *sel_file = base + SEL_SLOT;
    *shim_file = base + 2 * SEL_SLOT;
    *req_krel = s->span;
    *sel_krel = s->span + SEL_SLOT;
    *shim_krel = s->span + 2 * SEL_SLOT;
}

/* ------------------------------------------------------------------ */
/* BootShim 校验（load_shim 同口径）                                   */
/* ------------------------------------------------------------------ */

static void shim_validate(const uint8_t *s, size_t len)
{
    uint32_t w0;
    if (len < SHIM_MIN_BYTES)
        die("BootShim 太小：%zu 字节", len);
    w0 = rd32le(s);
    if ((w0 & 0xFC000000u) != 0x10000000u)
        die("BootShim 首词不是 ADR 家族（%08X）", w0);
    if (rd64le(s + 8) != FD_BASE)
        die("BootShim FD_BASE != 0x%llX", (unsigned long long)FD_BASE);
    if (rd64le(s + 0x10) != FD_SIZE)
        die("BootShim FD_SIZE != 0x%X", FD_SIZE);
    if (memcmp(s + 0x38, "ARM\x64", 4) != 0)
        die("BootShim 缺 ARM\\x64 魔数");
}

/* ------------------------------------------------------------------ */
/* 请求页构造（CHSB2 v2 默认写者=与选择器 v7-FUSED 读者同口径；v1=对照件） */
/* （融合批 #150：#138 GUI 批 packer 默认 chsb2 + 选择器协议感知读者同批  */
/*  原子到位，切默认无过渡窗口）。                                       */
/* 口径对照 #138 GUI 批 packer request_page()：                          */
/*   chsb1：v1 形态 magic/target@4/~target@8/seq u32(掩码)@12，余零。    */
/*   chsb2：64B 记录 magic/ver=2/size=64/target@12/seq u64@16/          */
/*          generation[16]@24/crc32([40,44) 归零整记录)@40/reserved 零   */
/*          @44，余页零。                                               */
/* ------------------------------------------------------------------ */

static void request_page_chsb2(uint8_t *page, uint32_t target, uint64_t seq,
                               const uint8_t generation[GEN_BYTES])
{
    uint8_t rec[REQ_REC_SIZE];
    memset(page, 0, PAGE);
    memset(rec, 0, sizeof(rec));
    wr32le(rec + 0, REQ_MAGIC);
    wr32le(rec + 4, REQ_VER2);
    wr32le(rec + 8, REQ_REC_SIZE);
    wr32le(rec + 12, target);
    wr64le(rec + 16, seq);
    memcpy(rec + 24, generation, GEN_BYTES);
    /* crc32 over full 64B record with [40,44) zero（rec 此处置零未写） */
    wr32le(rec + REQ_CRC_OFF, crc32_ieee(rec, REQ_REC_SIZE));
    memcpy(page, rec, REQ_REC_SIZE);
}

static void request_page_chsb1(uint8_t *page, uint32_t target, uint32_t seq)
{
    memset(page, 0, PAGE);
    wr32le(page + 0, REQ_MAGIC);
    wr32le(page + 4, target);
    wr32le(page + 8, target ^ 0xFFFFFFFFu);
    wr32le(page + 12, seq & 0x7FFFFFFFu);
}

static void request_page(uint8_t *page, uint32_t target, uint64_t seq,
                         const uint8_t generation[GEN_BYTES], int protocol)
{
    if (protocol == PROTOCOL_CHSB2)
        request_page_chsb2(page, target, seq, generation);
    else
        request_page_chsb1(page, target, (uint32_t)seq);
}

/* 请求页仲裁（packer 自检用 parse_request_page 的迷你镜像）：
 * 返回 0=无效（撕裂/半写/垃圾/CRC 失败→安全基线 Android）；1=v1；2=v2。 */
static int arbitrate_request_page(const uint8_t *page, uint32_t *target,
                                  uint64_t *seq, uint8_t generation[GEN_BYTES])
{
    uint32_t magic = rd32le(page + 0);
    uint8_t rec[REQ_REC_SIZE];
    if (magic != REQ_MAGIC)
        return 0;
    if (rd32le(page + 4) == REQ_VER2) {
        uint32_t size = rd32le(page + 8);
        uint32_t t = rd32le(page + 12);
        unsigned i;
        if (size != REQ_REC_SIZE)
            return 0;
        if (t != TARGET_ANDROID && t != TARGET_UEFI)
            return 0;
        for (i = 44; i < REQ_REC_SIZE; ++i)
            if (page[i] != 0)
                return 0;                       /* reserved 非零 = 撕裂/垃圾 */
        memcpy(rec, page, REQ_REC_SIZE);
        memset(rec + REQ_CRC_OFF, 0, 4);      /* CRC 域按零计算 */
        if (crc32_ieee(rec, REQ_REC_SIZE) != rd32le(page + REQ_CRC_OFF))
            return 0;
        if (rd64le(page + 16) == 0 && t != TARGET_ANDROID)
            return 0;                           /* seq=0 仅允许 target=0（防回退） */
        *target = t;
        *seq = rd64le(page + 16);
        memcpy(generation, page + 24, GEN_BYTES);
        return 2;
    }
    /* v1 回落 */
    {
        uint32_t t = rd32le(page + 4);
        uint32_t inv = rd32le(page + 8);
        if (t != TARGET_ANDROID && t != TARGET_UEFI)
            return 0;
        if (inv != (t ^ 0xFFFFFFFFu))
            return 0;
        *target = t;
        *seq = rd32le(page + 12);
        memset(generation, 0, GEN_BYTES);
        return 1;
    }
}

/* ------------------------------------------------------------------ */
/* 组装（combine）                                                     */
/* ------------------------------------------------------------------ */

typedef struct {
    char mode[16];
    /* stock 子对象（与 Python report() 键集一致） */
    char stock_source[1024];
    uint64_t stock_size;
    char stock_sha256[65];
    uint32_t header_version, header_size, kernel_size;
    uint64_t kernel_section_file;
    uint64_t image_text_offset, image_size_span;
    char code1_word[9];
    uint64_t stext_krel;
    uint64_t vbmeta_blob_file, vbmeta_blob_size;
    uint64_t zero_fill_from, zero_fill_len;
    uint64_t req_page_file, req_page_sector, selector_file, shim_file;
    /* 组合字段（与 Python info 键集一致；CHSB2 增补三键） */
    uint64_t fd_bytes;
    char fd_sha256[65];
    uint64_t shim_bytes;
    char shim_sha256[65];
    uint64_t selector_bytes;
    char selector_sha256[65];
    uint64_t request_page_file, request_page_sector;
    char request_protocol[16];
    int32_t request_target;          /* -1 = null（Python None） */
    uint64_t request_seq;
    uint8_t request_generation[GEN_BYTES];
    int request_generation_bound;    /* chsb2=1（FD 绑定）；chsb1=0（None） */
    uint64_t selector_load_krel, fd_file, payload_end_file, new_kernel_size;
    int avb_footer_preserved, stock_vbmeta_preserved, stock_kernel_bytes_preserved;
    int device_boot_performed;
    char out_path[1024];
    uint64_t out_size;
    char out_sha256[65];
} combine_info_t;

/* 模式：1=append 2=uefi 3=request（verify 在 main 分派，不产出） */
static uint8_t *combine(const stock_boot_t *s, const uint8_t *fd, size_t fd_len,
                        const uint8_t *shim, size_t shim_len,
                        const uint8_t *selector, size_t selector_len,
                        int mode, uint32_t target, uint64_t seq, int protocol,
                        combine_info_t *info)
{
    uint8_t *out;
    uint64_t req_file, sel_file, shim_file, req_krel, sel_krel, shim_krel;
    uint64_t base, fd_file, end, kernel_size;
    uint64_t i;
    int64_t d = 0;    /* 初始化：decode_b 指针赋值+短路下 GCC maybe-uninitialized 保守判定 */
    uint32_t w;
    int exempt_code1 = (mode == 2 || mode == 3);
    uint8_t generation[GEN_BYTES];
    char fd_hex[65];
    uint64_t rec_len;

    stock_offsets(s, &req_file, &sel_file, &shim_file, &req_krel, &sel_krel, &shim_krel);
    base = PAGE + s->span;
    (void)base; (void)req_krel;

    out = xmalloc((size_t)s->size);
    memcpy(out, s->blob, (size_t)s->size);

    /* 1) 请求页（CHSB2 v2 默认写者：与选择器 v7-FUSED 读者同口径；
     *    generation 绑定 FD sha256 前 16 字节、seq=1 起防回退基数——
     *    口径与 #138 GUI 批 packer combine() 默认一致；v1=--protocol chsb1
     *    对照件） */
    sha256_hex(fd, fd_len, fd_hex);
    if (protocol == PROTOCOL_CHSB2)
        hex16_to_bytes(fd_hex, generation);
    else
        memset(generation, 0, sizeof(generation));   /* chsb1：页不使用 generation */
    request_page(out + req_file,
                 (mode == 3) ? target : TARGET_ANDROID,
                 seq, generation, protocol);

    /* 2) 选择器槽（M1/M1b 留零，M2 放外部选择器） */
    memset(out + sel_file, 0, SEL_SLOT);
    if (mode == 3) {
        if (!selector)
            die("request 模式必须提供 --selector（CI clang 产物）");
        if (selector_len > SEL_SLOT)
            die("选择器 %zu 字节超出 %u 槽位", selector_len, SEL_SLOT);
        memcpy(out + sel_file, selector, selector_len);
    }

    /* 3) BootShim + FD */
    if (mode == 2 || mode == 3) {
        if (!shim)
            die("%s 模式必须提供 --shim（CI 先跑 extract_mu_shim.py）",
                (mode == 2) ? "uefi" : "request");
        memcpy(out + shim_file, shim, shim_len);
    }
    fd_file = shim_file + (exempt_code1 ? shim_len : 0);
    memcpy(out + fd_file, fd, fd_len);
    end = fd_file + fd_len;
    kernel_size = ((end + PAGE - 1) / PAGE) * PAGE;
    if (kernel_size > s->size - FOOTER_BYTES)
        die("合体后超出分区容量：需要 %" PRIu64 "，可用 %" PRIu64,
            kernel_size, s->size - FOOTER_BYTES);

    /* 4) code1 */
    if (mode == 1) {
        /* append：完全不跳，Android 行为不变 */
    } else if (mode == 2) {
        wr32le(out + PAGE + 4, enc_b(4, shim_krel));
    } else if (mode == 3) {
        wr32le(out + PAGE + 4, enc_b(4, sel_krel));
    } else {
        die("未知模式");
    }

    /* 5) kernel_size 覆盖全部载荷 */
    wr32le(out + 8, (uint32_t)kernel_size);

    /* ---------------- 自检链（与 Python 版逐条对应；请求页段 CHSB2 升级） ---------------- */
    if (memcmp(out + s->vb_off, s->blob + s->vb_off, (size_t)s->vb_size) != 0)
        die("自检失败：原厂 vbmeta blob 被改动");
    if (memcmp(out + s->footer_start, s->blob + s->footer_start, FOOTER_BYTES) != 0)
        die("自检失败：原厂 AVB footer 被改动");
    if (memcmp(out + 12, s->blob + 12, (size_t)(PAGE - 12)) != 0)
        die("自检失败：boot 头其它字段被改动");
    if (memcmp(out + PAGE, s->blob + PAGE, 4) != 0)
        die("自检失败：code0 被改动（应保留 MZ）");
    /* 原厂内核字节逐字节不变（uefi/request 豁免 code1 4 字节） */
    {
        size_t klen = (size_t)s->kernel_size;
        for (i = 0; i < klen; ++i) {
            if (out[PAGE + i] == s->blob[PAGE + i])
                continue;
            if (exempt_code1 && i >= 4 && i < 8)
                continue;
            die("自检失败：原厂内核字节被改动（段内偏移 0x%zx）", i);
        }
    }
    if (rd32le(out + 8) != (uint32_t)kernel_size)
        die("自检失败：kernel_size 未写入");
    /* 载荷区回读逐字节一致 */
    if (exempt_code1 && memcmp(out + shim_file, shim, shim_len) != 0)
        die("自检失败：BootShim 字节不一致");
    if (memcmp(out + fd_file, fd, fd_len) != 0)
        die("自检失败：FD 字节不一致");
    /* 请求页自检：记录仲裁 + target 口径 + 记录区外零（v1/v2 协议感知，
     * 对照 staged packer L399-411） */
    {
        uint32_t ptarget;
        uint64_t pseq;
        uint8_t pgen[GEN_BYTES];
        int pr = arbitrate_request_page(out + req_file, &ptarget, &pseq, pgen);
        if (pr == 0)
            die("自检失败：请求页记录仲裁失败（packer 自身写出）");
        if (mode == 3) {
            if (ptarget != target)
                die("自检失败：请求页 target 与 --default 不符");
        } else {
            if (ptarget != TARGET_ANDROID)
                die("自检失败：非 request 模式请求页非 Android 默认");
        }
        rec_len = (protocol == PROTOCOL_CHSB2) ? REQ_REC_SIZE : 16;
        for (i = rec_len; i < PAGE; ++i) {
            if (out[req_file + i] != 0)
                die("自检失败：请求页记录区外非零");
        }
        /* generation 回读对账（chsb2：FD sha256[:16]；chsb1：None） */
        if (protocol == PROTOCOL_CHSB2) {
            uint8_t want[GEN_BYTES];
            hex16_to_bytes(fd_hex, want);
            if (memcmp(pgen, want, GEN_BYTES) != 0)
                die("自检失败：请求页 generation 与 FD sha256[:16] 不符");
        }
    }
    /* code1 目标校验 */
    if (exempt_code1) {
        w = rd32le(out + PAGE + 4);
        if (!decode_b(w, &d) || (uint64_t)(d + 4) != (mode == 2 ? shim_krel : sel_krel))
            die("自检失败：code1 未指向预期目标（got %" PRId64 " want 0x%" PRIx64 "）",
                (int64_t)d, (uint64_t)(mode == 2 ? shim_krel : sel_krel));
    }

    /* ---------------- info 字段（与 Python 版 json 键集逐字一致） ---------------- */
    memset(info, 0, sizeof(*info));
    snprintf(info->mode, sizeof(info->mode), "%s",
             (mode == 1) ? "append" : (mode == 2) ? "uefi" : "request");
    snprintf(info->stock_source, sizeof(info->stock_source), "%s", s->source);
    info->stock_size = s->size;
    sha256_hex(s->blob, (size_t)s->size, info->stock_sha256);
    info->header_version = s->header_version;
    info->header_size = s->header_size;
    info->kernel_size = s->kernel_size;
    info->kernel_section_file = PAGE;
    info->image_text_offset = s->text_offset;
    info->image_size_span = s->span;
    snprintf(info->code1_word, sizeof(info->code1_word), "%08X", s->code1);
    info->stext_krel = s->stext;
    info->vbmeta_blob_file = s->vb_off;
    info->vbmeta_blob_size = s->vb_size;
    info->zero_fill_from = s->pad_start;
    info->zero_fill_len = s->pad_len;
    info->req_page_file = req_file;
    info->req_page_sector = req_file / 512;
    info->selector_file = sel_file;
    info->shim_file = shim_file;
    info->fd_bytes = fd_len;
    sha256_hex(fd, fd_len, info->fd_sha256);
    info->shim_bytes = exempt_code1 ? shim_len : 0;   /* append 不追加 shim（Python 口径） */
    if (shim_len)
        sha256_hex(shim, shim_len, info->shim_sha256);
    info->selector_bytes = selector_len;
    if (selector_len)
        sha256_hex(selector, selector_len, info->selector_sha256);
    info->request_page_file = req_file;
    info->request_page_sector = req_file / 512;
    snprintf(info->request_protocol, sizeof(info->request_protocol),
             "%s", (protocol == PROTOCOL_CHSB2) ? "chsb2" : "chsb1");
    info->request_target = (mode == 3) ? (int32_t)target : -1;
    info->request_seq = seq;
    if (protocol == PROTOCOL_CHSB2) {
        memcpy(info->request_generation, generation, GEN_BYTES);
        info->request_generation_bound = 1;
    }
    info->selector_load_krel = sel_krel;
    info->fd_file = fd_file;
    info->payload_end_file = end;
    info->new_kernel_size = kernel_size;
    info->avb_footer_preserved = 1;
    info->stock_vbmeta_preserved = 1;
    info->stock_kernel_bytes_preserved = 1;
    info->device_boot_performed = 0;
    return out;
}

/* ------------------------------------------------------------------ */
/* verify（M0 无损重排自检）                                           */
/* ------------------------------------------------------------------ */

static int verify_mode(const stock_boot_t *s, const uint8_t *fd, size_t fd_len)
{
    uint8_t *out;
    combine_info_t info;
    uint64_t req_file, sel_file, shim_file, req_krel, sel_krel, shim_krel;
    uint64_t i, total = 0;
    int blocks = 0;
    int in_run = 0;
    int rc = 0;

    stock_offsets(s, &req_file, &sel_file, &shim_file, &req_krel, &sel_krel, &shim_krel);
    (void)sel_file; (void)shim_file; (void)sel_krel; (void)shim_krel;
    out = combine(s, fd, fd_len, NULL, 0, NULL, 0, 1, TARGET_ANDROID, 1,
                  PROTOCOL_CHSB2, &info);

    printf("== M0 无损重排自检 ==\n");
    for (i = 0; i < s->size; ++i) {
        if (out[i] != s->blob[i]) {
            if (!in_run) {
                if (blocks < 6)
                    printf("  diff@0x%" PRIx64 "\n", i);
                ++blocks;
                in_run = 1;
            }
            ++total;
        } else {
            in_run = 0;
        }
    }
    printf("  改动区块            %d 处，共 %" PRIu64 " 字节\n", blocks, total);
    /* 允许区：kernel_size 字段（8..11）与其后的零填充载荷区 */
    for (i = 0; i < s->size; ++i) {
        if (out[i] != s->blob[i] && !((8 <= i && i <= 11) || i >= req_file)) {
            fprintf(stderr, "自检失败：意外改动位置 0x%" PRIx64 "\n", i);
            rc = 1;
            break;
        }
    }
    if (rc == 0)
        printf("  仅 kernel_size + 零填充区被改动  OK\n");
    free(out);
    return rc;
}

/* ------------------------------------------------------------------ */
/* JSON 输出（键集与 Python 版逐模式一致；CHSB2 增补三键）              */
/* ------------------------------------------------------------------ */

static void json_emit_string(FILE *f, const char *key, const char *val, int last)
{
    const char *p;
    fprintf(f, "  \"%s\": ", key);
    if (!val) {
        fprintf(f, "null%s\n", last ? "" : ",");
        return;
    }
    fputc('"', f);
    for (p = val; *p; ++p) {
        if (*p == '"' || *p == '\\')
            fputc('\\', f);
        fputc(*p, f);
    }
    fprintf(f, "\"%s\n", last ? "" : ",");
}

static void json_emit_generation(FILE *f, const combine_info_t *i)
{
    size_t k;
    if (!i->request_generation_bound) {
        fprintf(f, "  \"request_generation\": null\n");
        return;
    }
    fprintf(f, "  \"request_generation\": \"");
    for (k = 0; k < GEN_BYTES; ++k)
        fprintf(f, "%02x", i->request_generation[k]);
    fprintf(f, "\",\n");
}

/* verify 模式 = stock.report()（Python 版同口径，无 mode/out 等键） */
static void json_out_report(const char *path, const stock_boot_t *s)
{
    uint64_t req_file, sel_file, shim_file, req_krel, sel_krel, shim_krel;
    FILE *f = fopen(path, "w");
    char sha[65];
    if (!f)
        die("json-out open %s: %s", path, strerror(errno));
    stock_offsets(s, &req_file, &sel_file, &shim_file, &req_krel, &sel_krel, &shim_krel);
    sha256_hex(s->blob, (size_t)s->size, sha);
    fprintf(f, "{\n");
    fprintf(f, "  \"source\": \"%s\",\n", s->source);
    fprintf(f, "  \"size\": %" PRIu64 ",\n", s->size);
    fprintf(f, "  \"sha256\": \"%s\",\n", sha);
    fprintf(f, "  \"header_version\": %u,\n", s->header_version);
    fprintf(f, "  \"header_size\": %u,\n", s->header_size);
    fprintf(f, "  \"kernel_size\": %u,\n", s->kernel_size);
    fprintf(f, "  \"kernel_section_file\": %u,\n", PAGE);
    fprintf(f, "  \"image_text_offset\": %" PRIu64 ",\n", s->text_offset);
    fprintf(f, "  \"image_size_span\": %" PRIu64 ",\n", s->span);
    fprintf(f, "  \"code1_word\": \"%08X\",\n", s->code1);
    fprintf(f, "  \"stext_krel\": %" PRIu64 ",\n", s->stext);
    fprintf(f, "  \"vbmeta_blob_file\": %" PRIu64 ",\n", s->vb_off);
    fprintf(f, "  \"vbmeta_blob_size\": %" PRIu64 ",\n", s->vb_size);
    fprintf(f, "  \"zero_fill_from\": %" PRIu64 ",\n", s->pad_start);
    fprintf(f, "  \"zero_fill_len\": %" PRIu64 ",\n", s->pad_len);
    fprintf(f, "  \"req_page_file\": %" PRIu64 ",\n", req_file);
    fprintf(f, "  \"req_page_sector\": %" PRIu64 ",\n", req_file / 512);
    fprintf(f, "  \"selector_file\": %" PRIu64 ",\n", sel_file);
    fprintf(f, "  \"shim_file\": %" PRIu64 "\n", shim_file);
    fprintf(f, "}\n");
    fclose(f);
}

static void json_out(const char *path, const combine_info_t *i)
{
    FILE *f = fopen(path, "w");
    if (!f)
        die("json-out open %s: %s", path, strerror(errno));
    fprintf(f, "{\n");
    fprintf(f, "  \"mode\": \"%s\",\n", i->mode);
    fprintf(f, "  \"stock\": {\n");
    fprintf(f, "    \"source\": \"%s\",\n", i->stock_source);
    fprintf(f, "    \"size\": %" PRIu64 ",\n", i->stock_size);
    fprintf(f, "    \"sha256\": \"%s\",\n", i->stock_sha256);
    fprintf(f, "    \"header_version\": %u,\n", i->header_version);
    fprintf(f, "    \"header_size\": %u,\n", i->header_size);
    fprintf(f, "    \"kernel_size\": %u,\n", i->kernel_size);
    fprintf(f, "    \"kernel_section_file\": %" PRIu64 ",\n", i->kernel_section_file);
    fprintf(f, "    \"image_text_offset\": %" PRIu64 ",\n", i->image_text_offset);
    fprintf(f, "    \"image_size_span\": %" PRIu64 ",\n", i->image_size_span);
    fprintf(f, "    \"code1_word\": \"%s\",\n", i->code1_word);
    fprintf(f, "    \"stext_krel\": %" PRIu64 ",\n", i->stext_krel);
    fprintf(f, "    \"vbmeta_blob_file\": %" PRIu64 ",\n", i->vbmeta_blob_file);
    fprintf(f, "    \"vbmeta_blob_size\": %" PRIu64 ",\n", i->vbmeta_blob_size);
    fprintf(f, "    \"zero_fill_from\": %" PRIu64 ",\n", i->zero_fill_from);
    fprintf(f, "    \"zero_fill_len\": %" PRIu64 ",\n", i->zero_fill_len);
    fprintf(f, "    \"req_page_file\": %" PRIu64 ",\n", i->req_page_file);
    fprintf(f, "    \"req_page_sector\": %" PRIu64 ",\n", i->req_page_file / 512);
    fprintf(f, "    \"selector_file\": %" PRIu64 ",\n", i->selector_file);
    fprintf(f, "    \"shim_file\": %" PRIu64 "\n", i->shim_file);
    fprintf(f, "  },\n");
    fprintf(f, "  \"fd_bytes\": %" PRIu64 ",\n", i->fd_bytes);
    json_emit_string(f, "fd_sha256", i->fd_sha256, 0);
    fprintf(f, "  \"shim_bytes\": %" PRIu64 ",\n", i->shim_bytes);
    json_emit_string(f, "shim_sha256", i->shim_sha256[0] ? i->shim_sha256 : NULL, 0);
    fprintf(f, "  \"selector_bytes\": %" PRIu64 ",\n", i->selector_bytes);
    json_emit_string(f, "selector_sha256", i->selector_sha256[0] ? i->selector_sha256 : NULL, 0);
    fprintf(f, "  \"request_page_file\": %" PRIu64 ",\n", i->request_page_file);
    fprintf(f, "  \"request_page_sector\": %" PRIu64 ",\n", i->request_page_sector);
    if (i->request_target < 0)
        fprintf(f, "  \"request_target\": null,\n");
    else
        fprintf(f, "  \"request_target\": %d,\n", i->request_target);
    /* v2 增补三键仅 chsb2 输出（融合批 #150 起默认口径=chsb2，两端键集一致；
     * --protocol chsb1 对照件键集=主仓 Python packer --protocol chsb1 口径，
     * 黄金回归 json_cmp 直接对账无需豁免） */
    if (strcmp(i->request_protocol, "chsb2") == 0) {
        fprintf(f, "  \"request_protocol\": \"%s\",\n", i->request_protocol);
        fprintf(f, "  \"request_seq\": %" PRIu64 ",\n", i->request_seq);
        json_emit_generation(f, i);
    }
    fprintf(f, "  \"selector_file\": %" PRIu64 ",\n", i->selector_file);
    fprintf(f, "  \"selector_load_krel\": %" PRIu64 ",\n", i->selector_load_krel);
    fprintf(f, "  \"shim_file\": %" PRIu64 ",\n", i->shim_file);
    fprintf(f, "  \"fd_file\": %" PRIu64 ",\n", i->fd_file);
    fprintf(f, "  \"payload_end_file\": %" PRIu64 ",\n", i->payload_end_file);
    fprintf(f, "  \"new_kernel_size\": %" PRIu64 ",\n", i->new_kernel_size);
    fprintf(f, "  \"avb_footer_preserved\": %s,\n", i->avb_footer_preserved ? "true" : "false");
    fprintf(f, "  \"stock_vbmeta_preserved\": %s,\n", i->stock_vbmeta_preserved ? "true" : "false");
    fprintf(f, "  \"stock_kernel_bytes_preserved\": %s,\n",
            i->stock_kernel_bytes_preserved ? "true" : "false");
    fprintf(f, "  \"device_boot_performed\": %s,\n", i->device_boot_performed ? "true" : "false");
    if (i->out_path[0]) {
        json_emit_string(f, "out", i->out_path, 0);
        fprintf(f, "  \"out_size\": %" PRIu64 ",\n", i->out_size);
        json_emit_string(f, "out_sha256", i->out_sha256, 1);
    } else {
        fprintf(f, "  \"out\": null,\n");
        fprintf(f, "  \"out_size\": 0,\n");
        fprintf(f, "  \"out_sha256\": null\n");
    }
    fprintf(f, "}\n");
    fclose(f);
}

/* ------------------------------------------------------------------ */
/* main                                                                */
/* ------------------------------------------------------------------ */

static void usage(void)
{
    fprintf(stderr,
        "用法: combine_caihong_boot <mode> --stock <file|node> --fd <file> "
        "[--shim <file>] [--selector <file>] [--default android|uefi]\n"
        "       [--seq N] [--protocol chsb2|chsb1] --out <file|node> "
        "[--expect-sha256 <sha|->] [--json-out <file>] [--force]\n"
        "模式: verify | append | uefi | request（语义与 Python 版逐字一致）\n"
        "请求页: --protocol 默认 chsb2（CHSB2 v2 64B 记录 magic/ver@4/size@8/\n"
        "      target@12/seq u64@16/generation@24/crc32@40，与选择器 v7-FUSED\n"
        "      协议感知读者 + Python packer 默认三方自洽）；chsb1=v1 对照件\n"
        "      （16B 三字段，v1 兼容读者映射）。\n"
        "节点: --stock/--out 支持块设备节点；节点输入默认跳过 sha 基线钉死\n"
        "      （现读现修口径；显式 --expect-sha256 则校验）；节点输出强制 --force。\n");
    exit(2);
}

static void read_regular(const char *path, uint8_t **buf, size_t *len, const char *what)
{
    FILE *f = fopen(path, "rb");
    struct stat st;
    if (!f)
        die("open %s (%s): %s", path, what, strerror(errno));
    if (fstat(fileno(f), &st) < 0 || !S_ISREG(st.st_mode)) {
        fclose(f);
        die("%s (%s): 必须是常规文件", path, what);
    }
    *len = (size_t)st.st_size;
    *buf = xmalloc(*len ? *len : 1);
    if (fread(*buf, 1, *len, f) != *len)
        die("read %s (%s) 失败", path, what);
    fclose(f);
}

int main(int argc, char **argv)
{
    const char *mode_s = NULL, *stock_p = NULL, *fd_p = NULL, *shim_p = NULL;
    const char *selector_p = NULL, *out_p = NULL, *expect_p = EXPECTED_SHA;
    const char *json_p = NULL, *default_s = "android", *protocol_s = "chsb2";
    int force = 0, mode = -1, has_seq = 0, has_expect = 0, protocol = PROTOCOL_CHSB2;
    uint64_t seq = 0;             /* 默认口径与主仓 Python packer 对齐（time()）；
                                    * 显式 --seq 覆盖；chsb2 防回退基数由调用方显式给 */
    uint32_t target = TARGET_ANDROID;
    int opt;
    image_t stock;
    stock_boot_t s;
    uint8_t *fd = NULL, *shim = NULL, *selector = NULL, *out;
    size_t fd_len = 0, shim_len = 0, selector_len = 0;
    combine_info_t info;
    struct stat st;
    const char *expect_arg;       /* 传给 stock_parse 的有效口径（见 NET-C2） */

    memset(&stock, 0, sizeof(stock));
    memset(&s, 0, sizeof(s));

    if (argc < 2)
        usage();
    mode_s = argv[1];
    if (!strcmp(mode_s, "verify"))
        mode = 0;
    else if (!strcmp(mode_s, "append"))
        mode = 1;
    else if (!strcmp(mode_s, "uefi"))
        mode = 2;
    else if (!strcmp(mode_s, "request"))
        mode = 3;
    else
        usage();

    static struct option lopts[] = {
        {"stock", required_argument, 0, 'S'},
        {"fd", required_argument, 0, 'F'},
        {"shim", required_argument, 0, 'H'},
        {"selector", required_argument, 0, 'L'},
        {"default", required_argument, 0, 'D'},
        {"seq", required_argument, 0, 'Q'},
        {"protocol", required_argument, 0, 'R'},
        {"out", required_argument, 0, 'O'},
        {"expect-sha256", required_argument, 0, 'E'},
        {"json-out", required_argument, 0, 'J'},
        {"force", no_argument, 0, 'f'},
        {0, 0, 0, 0}
    };

    while ((opt = getopt_long(argc, argv, "", lopts, NULL)) != -1) {
        switch (opt) {
        case 'S': stock_p = optarg; break;
        case 'F': fd_p = optarg; break;
        case 'H': shim_p = optarg; break;
        case 'L': selector_p = optarg; break;
        case 'D': default_s = optarg; break;
        case 'Q': seq = strtoull(optarg, NULL, 0); has_seq = 1; break;
        case 'R': protocol_s = optarg; break;
        case 'O': out_p = optarg; break;
        case 'E': expect_p = optarg; has_expect = 1; break;
        case 'J': json_p = optarg; break;
        case 'f': force = 1; break;
        default: usage();
        }
    }
    if (!stock_p || (!fd_p && mode != 0))
        usage();
    if (!strcmp(default_s, "uefi"))
        target = TARGET_UEFI;
    else if (strcmp(default_s, "android") != 0)
        die("--default 只接受 android|uefi");
    if (!strcmp(protocol_s, "chsb2"))
        protocol = PROTOCOL_CHSB2;
    else if (!strcmp(protocol_s, "chsb1"))
        protocol = PROTOCOL_CHSB1;
    else
        die("--protocol 只接受 chsb2|chsb1");
    if (!has_seq)
        seq = (uint64_t)time(NULL);   /* 与主仓 Python packer 默认口径对齐（双轨确定性由 CI/黄金回归显式 --seq 保证） */

    /* ---- 输入读取 ---- */
    image_open(&stock, stock_p);
    /* NET-C2：节点输入默认跳过 sha 基线钉死（现读现修口径）；
     * 显式 --expect-sha256 则校验（文件/节点皆是）；""/"-" 显式跳过。 */
    if (has_expect) {
        expect_arg = (expect_p[0] && strcmp(expect_p, "-") != 0) ? expect_p : NULL;
    } else {
        expect_arg = stock.is_node ? NULL : EXPECTED_SHA;
    }
    stock_parse(&s, &stock, expect_arg);

    printf("== 原厂镜像校验 ==\n");
    printf("  source              %s\n", s.source);
    printf("  size                %" PRIu64 "\n", s.size);
    printf("  header_version      %u\n", s.header_version);
    printf("  header_size         %u\n", s.header_size);
    printf("  kernel_size         %u\n", s.kernel_size);
    printf("  image_text_offset   0x%" PRIx64 "\n", s.text_offset);
    printf("  image_size_span     %" PRIu64 "\n", s.span);
    printf("  code1_word          %08X\n", s.code1);
    printf("  stext_krel          0x%" PRIx64 "\n", s.stext);
    printf("  vbmeta_blob_file    0x%" PRIx64 " (%" PRIu64 " B)\n", s.vb_off, s.vb_size);
    printf("  zero_fill_from      0x%" PRIx64 "\n", s.pad_start);
    printf("  zero_fill_len       %" PRIu64 " (%" PRIu64 " MiB)\n", s.pad_len, s.pad_len / 1048576u);
    if (expect_arg)
        printf("  sha256 匹配清单     OK\n");

    /* ---- verify（M0） ---- */
    if (mode == 0) {
        uint8_t *fd0 = NULL;
        size_t fd0_len = 0;
        int rc;
        if (fd_p) {
            read_regular(fd_p, &fd0, &fd0_len, "FD");
            if (fd0_len != FD_SIZE)
                die("FD 尺寸 %zu != 0x%X（应为原始未压缩 FD）", fd0_len, FD_SIZE);
        } else {
            fd0 = xmalloc(FD_SIZE);
            memset(fd0, 0, FD_SIZE);
            fd0_len = FD_SIZE;
        }
        rc = verify_mode(&s, fd0, fd0_len);
        free(fd0);
        if (rc == 0 && json_p) {
            json_out_report(json_p, &s);
            printf("  布局清单 -> %s\n", json_p);
        }
        image_close(&stock);
        return rc;
    }

    /* ---- 组装模式输入 ---- */
    if (!fd_p)
        die("该模式需要 --fd");
    read_regular(fd_p, &fd, &fd_len, "FD");
    if (fd_len != FD_SIZE)
        die("FD 尺寸 %zu != 0x%X（应为原始未压缩 FD）", fd_len, FD_SIZE);
    if (shim_p) {
        read_regular(shim_p, &shim, &shim_len, "BootShim");
        shim_validate(shim, shim_len);
    } else if (mode == 2 || mode == 3) {
        die("该模式需要 --shim（或 CI 先跑 extract_mu_shim.py）");
    }
    if (selector_p) {
        read_regular(selector_p, &selector, &selector_len, "选择器");
    }
    if (mode == 3 && !selector_p)
        die("request 模式必须提供 --selector（CI clang 产物）");

    out = combine(&s, fd, fd_len, shim, shim_len, selector, selector_len,
                  mode, target, seq, protocol, &info);

    if (!out_p)
        die("该模式需要 --out");

    /* ---- 输出：文件或节点 ---- */
    {
        int out_is_node = 0;
        if (stat(out_p, &st) == 0 && S_ISBLK(st.st_mode))
            out_is_node = 1;
        if (out_is_node && !force)
            die("--out 是块设备节点 %s：写 boot 分区=最高风险类操作，必须显式 --force", out_p);
        if (out_is_node && !stock.is_node)
            fprintf(stderr, "警告: --stock 为文件而 --out 为节点（混合口径，确认几何一致）\n");
        image_write_all(out_p, out, s.size, out_is_node);
        /* 回读验证（Python 版同口径五项） */
        {
            image_t rb;
            image_open(&rb, out_p);
            if (rb.size != s.size)
                die("回读尺寸不符");
            if (rd32le(rb.blob + 8) != (uint32_t)info.new_kernel_size)
                die("回读 kernel_size 不符");
            if (memcmp(rb.blob + s.vb_off, s.blob + s.vb_off, (size_t)s.vb_size) != 0)
                die("回读 vbmeta blob 不符");
            if (memcmp(rb.blob + s.footer_start, s.blob + s.footer_start, FOOTER_BYTES) != 0)
                die("回读 AVB footer 不符");
            if (memcmp(rb.blob + info.fd_file, fd, fd_len) != 0)
                die("回读 FD 不符");
            image_close(&rb);
        }
    }

    {   /* out=basename（与 Python 版 os.path.basename(a.out) 同口径） */
        const char *slash = strrchr(out_p, '/');
        const char *bs = strrchr(out_p, '\\');
        const char *base = out_p;
        if (slash && (!bs || slash >= bs))
            base = slash + 1;
        else if (bs)
            base = bs + 1;
        snprintf(info.out_path, sizeof(info.out_path), "%s", base);
    }
    info.out_size = s.size;
    sha256_hex(out, (size_t)s.size, info.out_sha256);

    printf("== 合体完成 ==\n");
    printf("  mode                %s\n", info.mode);
    if (info.request_target >= 0)
        printf("  request_target      %d\n", info.request_target);
    if (strcmp(info.request_protocol, "chsb2") == 0) {
        printf("  request_protocol    %s\n", info.request_protocol);
        printf("  request_seq         %" PRIu64 "\n", info.request_seq);
    }
    printf("  new_kernel_size     %" PRIu64 " (0x%" PRIx64 ")\n",
           info.new_kernel_size, info.new_kernel_size);
    printf("  request_page_sector %" PRIu64 "\n", info.request_page_sector);
    printf("  selector_load_krel  0x%" PRIx64 "\n", info.selector_load_krel);
    printf("  shim_file           0x%" PRIx64 "\n", info.shim_file);
    printf("  fd_file             0x%" PRIx64 "\n", info.fd_file);
    printf("  out_size            %" PRIu64 "\n", info.out_size);
    printf("  out_sha256          %s\n", info.out_sha256);
    if (json_p) {
        json_out(json_p, &info);
        printf("  清单 -> %s\n", json_p);
    }

    free(out);
    free(fd);
    free(shim);
    free(selector);
    image_close(&stock);
    return 0;
}
