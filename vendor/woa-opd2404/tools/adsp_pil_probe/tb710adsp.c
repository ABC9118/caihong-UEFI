/*
 * tb710adsp.sys v1.0.0.31 - OPD2404 (SM8650) ADSP PIL + GLINK/GPR + M3 audio staged driver.
 *
 * v1.0.0.14 adds M2: GLINK transport on SMEM items 478/479/480 using the UniXNU QcomGlink
 * state machine (stages 14-16). Stage 14 registers ONLY the passive PMIC_RTR_ADSP_APPS
 * channel (waits for the ADSP's OPEN); stage 15 registers/opens adsp_apps (initiator) only
 * after PMIC_RTR is up with remote intents; stage 16 sends the GPR pure query
 * APM_CMD_GET_SPF_STATE on adsp_apps and records the firmware reply.
 * v1.0.0.15: stage 9 zeroes the GLINK descriptor indices while the ADSP is halted (clean
 * rings on reboot); stage 15 finishes a remote-initiated adsp_apps OPEN that arrived before
 * the channel was registered (recorded rcid table in QcomGlink.c, RX-ring scan fallback).
 *
 * Design rules (learned from 05:1x M1 hard-hang):
 *  - PnP start NEVER touches ADSP hardware. All M1 actions run only via
 *    IOCTL_ADSP_RUN_STAGE from user mode (adsp_ctl.exe), one stage per call.
 *  - Strict prerequisite bitmask (g_DoneMask). Failed QMP / RPMh / PAS steps
 *    stop progression and never fall through to carveout writes or AUTH.
 *  - PAS_INIT_IMAGE + PAS_MEM_SETUP (for QCOM_MDT_RELOCATABLE flag 0x08000000)
 *    + WriteCombined segment placement using QcomMdt rules (base + (pa - minPa)).
 *  - QMP uses UniXNU QcomQmp.c exact handshake state machine and 0x64 message.
 *  - RPMh links UniXNU QcomRpmh.c directly (active request on TCS1).
 *  - Every micro-step writes a flush-through checkpoint to BOTH
 *      C:\Users\Public\tb710_adsp.log (append, flushed)
 *      C:\Users\Public\tb710_step.txt (overwritten single-line latest marker)
 */
#include "win_nt_min.h"
#include "winsheng_klog.h"
#include "QcomScm.h"
#include "QcomRpmh.h"
#include "QcomGlink.h"
#include "pad_dsp.h"

#include <stdint.h>
#include <stddef.h>

DLLIMPORT BOOLEAN NTAPI IoForwardIrpSynchronously(PDEVICE_OBJECT DeviceObject, PIRP Irp);

#define PA_SMEM_BASE            0x81D00000ULL
#define SZ_SMEM                 0x00200000U
#define SZ_SMEM_TOC             0x00001000U
#define TOC_MAGIC               0x434F5424U
#define PART_MAGIC              0x54525024U
#define SMEM_CANARY             0xA5A5U
#define SMEM_HOST_APPS          0U
#define SMEM_HOST_ADSP          2U
#define SMEM_GLINK_DESC         478U
#define SMEM_GLINK_FIFO_0       479U
#define SMEM_GLINK_FIFO_1       480U
#define SMEM_SMP2P_IN           443U
#define SMEM_SMP2P_OUT          429U
#define SMEM_SMP2P_CRASH        423U
#define SMP2P_MAGIC             0x504D5324U
#define SMP2P_ITEM_BYTES        340U  /* 20 + 20*16 */
#define PA_CMD_DB_BASE          0x81C60000ULL
#define SZ_CMD_DB               0x00020000U

#define PA_TCSR_MUTEX3          0x01F43000ULL
#define PA_IPCC_BASE            0x00406000ULL
#define SZ_IPCC                 0x00001000U
#define IPCC_SEND_OFF           0x000CU
#define IPCC_ID_AOP_QMP         0x00000000U  /* client 0 (AOP), signal 0 (QMP) */
#define IPCC_ID_ADSP_SMP2P      0x00030002U  /* client 3 (ADSP), signal 2 (SMP2P) */
#define IPCC_ID_ADSP_GLINK      0x00030000U  /* client 3 (ADSP), signal 0 (GLINK) */
#define PA_QMP_BASE             0x0C300000ULL
#define SZ_QMP                  0x00000400U
#define QMP_MAGIC               0x4D41494CU
#define QMP_UP                  0x0000FFFFU
#define QMP_MSG_LEN             0x64U

#define PA_RSC_DRV2_BASE        0x17A20000ULL
#define SZ_RSC_DRV2             0x00010000U
#define RSC_TCS_BASE            0x0D00U
#define RSC_TCS_FOR_ADSP        1U           /* TCS0=WiFi/GPU, TCS2=QcomIris; UniXNU ADSP uses TCS1 */

#define PA_ADSP_DTB_BASE        0x9DE80000ULL
#define SZ_ADSP_DTB_REGION      0x00080000U
#define PA_ADSP_FW_BASE         0x9DF00000ULL
#define SZ_ADSP_FW_REGION       0x05280000U
#define PAS_ID_ADSP             1U
#define PAS_ID_ADSP_DTB         36U
#define QCOM_MDT_TYPE_MASK      (7U << 24)
#define QCOM_MDT_TYPE_HASH      (2U << 24)
#define QCOM_MDT_RELOCATABLE    (1U << 27)

#define ADSP_FW_DIR             L"\\??\\C:\\caihong\\adsp\\fw"
#define ADSP_POOL_TAG           0x50534441U  /* 'ASPD' */

#define IOCTL_ADSP_GET_STATUS   0x222400UL
#define IOCTL_ADSP_RUN_STAGE    0x222404UL
#define ADSP_STATUS_MAGIC       0x54424453UL /* 'TDBS' */

static const WCHAR g_LogPath[]   = L"\\??\\C:\\Users\\Public\\tb710_adsp.log";
static const WCHAR g_StepPath[]  = L"\\??\\C:\\Users\\Public\\tb710_step.txt";
static const WCHAR g_DevName[]   = L"\\Device\\Tb710AdspPil";
static const WCHAR g_SymLink[]   = L"\\DosDevices\\Tb710AdspPil";
static WINSHENG_KLOG g_Log;

static uint32_t g_DoneMask = 0;
static volatile LONG g_Busy = 0;
static PVOID  g_MetaDtbVa = NULL;   static uint32_t g_MetaDtbSz = 0;   static uint32_t g_MetaDtbBytes = 0;
static PVOID  g_MetaAdspVa = NULL;  static uint32_t g_MetaAdspSz = 0;  static uint32_t g_MetaAdspBytes = 0;
static int64_t  g_LastScmX0 = 0; static uint64_t g_LastScmX1 = 0;

/* ---- M2: GLINK (+GPR) state, persistent across IOCTL stage calls ---- */
#define GLINK_PMIC_INTENT_SIZE    512U
#define GLINK_PMIC_INTENT_COUNT   8U
#define GLINK_ADSP_INTENT_SIZE    4096U
#define GLINK_ADSP_INTENT_COUNT   8U
#define GPR_HDR_LEN               24U
#define GPR_APM_CMD_GET_SPF_STATE      0x01001021U
#define GPR_APM_CMD_RSP_GET_SPF_STATE  0x02001007U
#define GPR_IBASIC_RSP_RESULT          0x02001005U
#define GPR_APM_PORT              1U
#define GPR_APPS_SRC_PORT         0x2000U
#define GPR_FIRST_TOKEN           0x77U
#define GPR_RX_RECS               4U

static QcomGlink g_Glink;
static QcomGlinkChannel *g_GlinkPmic = NULL;
static QcomGlinkChannel *g_GlinkAdsp = NULL;
static volatile uint8_t *g_GlinkSmem = NULL;
static uint32_t g_GlinkInited = 0;
static uint8_t g_PmicIntentBuf[GLINK_PMIC_INTENT_SIZE * GLINK_PMIC_INTENT_COUNT];
static uint8_t g_AdspIntentBuf[GLINK_ADSP_INTENT_SIZE * GLINK_ADSP_INTENT_COUNT];

typedef struct {
    uint32_t len, opcode, token;
    uint32_t w[8];
} GPR_RX_REC;
static GPR_RX_REC g_GprRx[GPR_RX_RECS];
static uint32_t g_GprRxCount = 0;
static uint32_t g_GprRspValid = 0;
static uint32_t g_GprRspOpcode = 0;
static uint32_t g_GprRspToken = 0;
static uint32_t g_GprRspLen = 0;
static uint32_t g_GprRspW[8] = {0};
static uint32_t g_PmicRxCount = 0;
/* Stage 23: last payload received on the PMIC_RTR_ADSP_APPS channel (battmgr replies). */
#define PMIC_GLINK_OWNER_BATTMGR   0x800AU
#define BATTMGR_BAT_PROPERTY_GET   0x30U
#define BATTMGR_USB_PROPERTY_GET   0x32U
#define PMIC_LAST_MAX              64U
static uint8_t  g_PmicLast[PMIC_LAST_MAX];
static uint32_t g_PmicLastLen = 0;
static uint32_t g_PmicLastSeq = 0;
static uint32_t g_BattCapRaw = 0xFFFFFFFFU;
static uint32_t g_BattStatusRaw = 0xFFFFFFFFU;
static uint32_t g_GprPending = 0;
static uint32_t g_GprNextToken = GPR_FIRST_TOKEN;
static uint32_t g_GprSentToken = 0;

/* M3: generic GPR response capture (payload up to 512 B) for all AudioReach/PRM commands. */
static uint8_t  g_GprPay[512];
static uint32_t g_GprPayLen = 0;
static uint32_t g_GprPayOpcode = 0;
static uint32_t g_GprPayToken = 0;
static uint32_t g_GprPaySeq = 0;
static void glink_free_host(void);
static void m3_free_host(void);
static void m3b_free_host(void);

typedef struct _ADSP_EXT {
    PDEVICE_OBJECT fdo;
    PDEVICE_OBJECT pdo;
    PDEVICE_OBJECT lower;
    BOOLEAN started;
} ADSP_EXT;

/* all-u32 layout so kernel and user-mode structs are layout-identical */
typedef struct _ADSP_STAGE_OUT {
    uint32_t stage;
    int32_t  rc;
    uint32_t done_mask;
    uint32_t scm_x0_lo, scm_x0_hi, scm_x1_lo, scm_x1_hi;
    uint32_t extra0, extra1, extra2, extra3;
} ADSP_STAGE_OUT;

typedef struct _ADSP_STATUS_OUT {
    uint32_t magic, done_mask;
    uint32_t smem_toc_ok, item429_found, item443_found, slave_kernel_val;
    uint32_t item478_found, item479_found, item480_found, item480_size;
    uint32_t qmp_magic, qmp_ver, qmp_mcore_link, qmp_mcore_link_ack, qmp_mcore_ch, qmp_mcore_ch_ack;
    uint32_t qmp_ucore_ch, qmp_ucore_ch_ack, qmp_box_used;
    uint32_t meta_dtb_loaded, meta_adsp_loaded, crash_found;
} ADSP_STATUS_OUT;

/* M4 (PortCls) streaming ABI: tb710aud.sys -> tb710adsp.sys, METHOD_BUFFERED. */
#define IOCTL_ADSP_STREAM_OPEN  0x222408UL
#define IOCTL_ADSP_STREAM_START 0x22240CUL
#define IOCTL_ADSP_STREAM_STOP  0x222410UL
#define IOCTL_ADSP_STREAM_CLOSE 0x222414UL
#define IOCTL_ADSP_STREAM_POS   0x222418UL
#define IOCTL_ADSP_STREAM_VOL   0x22241CUL

typedef struct _ADSP_STREAM_OPEN_IN {
    uint32_t ring_pa_lo, ring_pa_hi, ring_size, atten;
} ADSP_STREAM_OPEN_IN;

typedef struct _ADSP_STREAM_OUT {
    int32_t  rc;
    uint32_t state;
    uint32_t ring_size;
    uint32_t up_mask;
} ADSP_STREAM_OUT;

typedef struct _ADSP_STREAM_POS_OUT {
    uint32_t play_lo, play_hi;
    uint32_t index;
    uint32_t state;
} ADSP_STREAM_POS_OUT;

/* minimal memset/memcpy in case compiler emits calls despite -fno-builtin */
void *memset(void *d, int c, size_t n) {
    uint8_t *p = (uint8_t *)d; for (size_t i = 0; i < n; i++) p[i] = (uint8_t)c; return d;
}
void *memcpy(void *d, const void *s, size_t n) {
    uint8_t *a = (uint8_t *)d; const uint8_t *b = (const uint8_t *)s;
    for (size_t i = 0; i < n; i++) a[i] = b[i]; return d;
}

/* ------------------------------------------------------------------ */
/* low level helpers                                                   */
/* ------------------------------------------------------------------ */
static void dmb_sy(void) { __asm__ volatile("dmb sy" ::: "memory"); }
static void dsb_sy(void) { __asm__ volatile("dsb sy" ::: "memory"); }

static uint32_t rd32(const volatile uint8_t *b, uint32_t off) {
    return *(const volatile uint32_t *)(b + off);
}
static uint16_t rd16(const volatile uint8_t *b, uint32_t off) {
    return (uint16_t)((uint16_t)b[off] | ((uint16_t)b[off + 1] << 8));
}
static void wr32(volatile uint8_t *b, uint32_t off, uint32_t v) {
    *(volatile uint32_t *)(b + off) = v;
}
static void wr16(volatile uint8_t *b, uint32_t off, uint16_t v) {
    b[off] = (uint8_t)(v & 0xFFU); b[off + 1] = (uint8_t)((v >> 8) & 0xFFU);
}
static void zero_volatile(volatile uint8_t *b, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) b[i] = 0;
}
static uint32_t le16(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8); }
static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static volatile uint8_t *map_io(uint64_t pa, uint32_t sz) {
    PHYSICAL_ADDRESS p; p.QuadPart = (LONGLONG)pa;
    return (volatile uint8_t *)MmMapIoSpace(p, sz, MmNonCached);
}
static volatile uint8_t *map_wc(uint64_t pa, uint32_t sz) {
    PHYSICAL_ADDRESS p; p.QuadPart = (LONGLONG)pa;
    return (volatile uint8_t *)MmMapIoSpace(p, sz, MmWriteCombined);
}
static void sleep_ms(uint32_t ms) {
    LARGE_INTEGER li; li.QuadPart = -(LONGLONG)ms * 10000LL;
    (void)KeDelayExecutionThread(KernelMode, FALSE, &li);
}
static void clean_to_poc(const volatile void *addr, size_t len) {
    uint64_t ctr = 0;
    __asm__ volatile("mrs %0, ctr_el0" : "=r"(ctr));
    uintptr_t line = (uintptr_t)4U << ((ctr >> 16) & 0xFU);
    if (line < 16U) line = 64U;
    uintptr_t p = (uintptr_t)addr & ~(line - 1U);
    uintptr_t end = (uintptr_t)addr + len;
    for (; p < end; p += line) __asm__ volatile("dc civac, %0" :: "r"(p) : "memory");
    dsb_sy();
}

/* Direct write-through tiny file writer (works even if g_Log is full). */
static void write_small(const WCHAR *path, const char *buf, uint32_t len) {
    UNICODE_STRING us; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK iosb; HANDLE h = NULL;
    LARGE_INTEGER off; off.QuadPart = 0;
    RtlInitUnicodeString(&us, path);
    InitializeObjectAttributes(&oa, &us, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    if (!NT_SUCCESS(ZwCreateFile(&h, FILE_WRITE_DATA | SYNCHRONIZE, &oa, &iosb, NULL,
                                 FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                 FILE_OVERWRITE_IF, FILE_WRITE_THROUGH | FILE_SYNCHRONOUS_IO_NONALERT,
                                 NULL, 0))) return;
    (void)ZwWriteFile(h, NULL, NULL, NULL, &iosb, (PVOID)buf, len, &off, NULL);
    (void)ZwClose(h);
}

static uint32_t g_StepSeq = 0;
static uint32_t g_CurStage = 0;
static void ckpt(const char *tag, uint32_t a, uint32_t b) {
    char tmp[256];
    uint32_t n = 0;
    const char *pfx = "S";
    tmp[n++] = pfx[0];
    tmp[n++] = (char)('0' + (g_CurStage / 10U) % 10U);
    tmp[n++] = (char)('0' + g_CurStage % 10U);
    tmp[n++] = '#';
    uint32_t seq = ++g_StepSeq;
    char num[16]; int k = 0;
    if (!seq) num[k++] = '0';
    while (seq) { num[k++] = (char)('0' + seq % 10U); seq /= 10U; }
    while (k) tmp[n++] = num[--k];
    tmp[n++] = ' ';
    while (*tag && n < 210U) tmp[n++] = *tag++;
    const char *hx = "0123456789ABCDEF";
    tmp[n++] = ' '; tmp[n++] = '0'; tmp[n++] = 'x';
    for (int s = 28; s >= 0; s -= 4) tmp[n++] = hx[(a >> s) & 0xFU];
    tmp[n++] = ' ';
    tmp[n++] = '0'; tmp[n++] = 'x';
    for (int s = 28; s >= 0; s -= 4) tmp[n++] = hx[(b >> s) & 0xFU];
    tmp[n++] = '\r'; tmp[n++] = '\n';
    write_small(g_StepPath, tmp, n);

    klog_str(&g_Log, tmp);
    klog_flush(&g_Log, g_LogPath);
}

static void log_hex(const char *s, uint32_t v) {
    klog_str(&g_Log, s); klog_hex32(&g_Log, v); klog_nl(&g_Log);
}

/* ------------------------------------------------------------------ */
/* SCM                                                                 */
/* ------------------------------------------------------------------ */
typedef struct { int64_t x0; uint64_t x1; } SCM_RET;

static SCM_RET scm_pil(uint32_t cmd, unsigned cnt, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint32_t args) {
    SCM_RET res; res.x0 = -1; res.x1 = 0;
    uint32_t arginfo = args ? args : qcom_scm_args(cnt, 0, 0, 0);
    for (unsigned busy = 0; busy < 20U; busy++) {
        uint64_t fn = qcom_scm_fn(QCOM_SCM_SVC_PIL, cmd), sess = 0;
        for (unsigned r = 0; r < 100000U; r++) {
            register uint64_t x0 __asm__("x0") = fn;
            register uint64_t x1 __asm__("x1") = arginfo;
            register uint64_t x2 __asm__("x2") = a;
            register uint64_t x3 __asm__("x3") = b;
            register uint64_t x4 __asm__("x4") = c;
            register uint64_t x5 __asm__("x5") = d;
            register uint64_t x6 __asm__("x6") = sess;
            register uint64_t x7 __asm__("x7") = 0;
            __asm__ volatile("smc #0"
                : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3), "+r"(x4), "+r"(x5), "+r"(x6), "+r"(x7)
                :: "x8", "x9", "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "memory");
            res.x0 = (int64_t)x0; res.x1 = x1;
            if (res.x0 != QCOM_SCM_INTERRUPTED) break;
            fn = QCOM_SCM_INTERRUPTED; sess = x6;
        }
        if (res.x0 != QCOM_SCM_V2_EBUSY) break;
        sleep_ms(30U);
    }
    g_LastScmX0 = res.x0; g_LastScmX1 = res.x1;
    return res;
}

static void kick_ipcc(uint32_t value) {
    volatile uint8_t *ipcc = map_io(PA_IPCC_BASE, SZ_IPCC);
    if (!ipcc) return;
    *(volatile uint32_t *)(ipcc + IPCC_SEND_OFF) = value;
    dsb_sy();
    MmUnmapIoSpace((PVOID)ipcc, SZ_IPCC);
}

/* ------------------------------------------------------------------ */
/* SMEM helpers (layout per UniXNU QcomSmem.c)                         */
/* ------------------------------------------------------------------ */
static BOOLEAN smem_part_find(const volatile uint8_t *smem, uint16_t tgt_h0, uint16_t tgt_h1,
                              uint32_t *outPoff, uint32_t *outPsz, uint32_t *outCacheline) {
    uint32_t toc = SZ_SMEM - SZ_SMEM_TOC;
    if (rd32(smem, toc) != TOC_MAGIC || rd32(smem, toc + 4U) != 1U) return FALSE;
    uint32_t count = rd32(smem, toc + 8U);
    if (count > (SZ_SMEM_TOC - 32U) / 48U) return FALSE;
    for (uint32_t i = 0; i < count; i++) {
        uint32_t e = toc + 32U + i * 48U;
        uint32_t off = rd32(smem, e), sz = rd32(smem, e + 4U);
        uint32_t hosts = rd32(smem, e + 12U), cl = rd32(smem, e + 16U);
        uint16_t h0 = (uint16_t)(hosts & 0xFFFFU), h1 = (uint16_t)(hosts >> 16);
        if (!off || !sz) continue;
        if (!((h0 == tgt_h0 && h1 == tgt_h1) || (h0 == tgt_h1 && h1 == tgt_h0))) continue;
        if (off > toc || sz < 64U || sz > toc - off) continue;
        if (rd32(smem, off) != PART_MAGIC) return FALSE;
        *outPoff = off; *outPsz = sz;
        *outCacheline = cl ? cl : 8U;
        return TRUE;
    }
    return FALSE;
}

static BOOLEAN smem_find_in_part(const volatile uint8_t *smem, uint32_t poff, uint32_t psz, uint32_t cl,
                                 uint16_t item, uint32_t *outOff, uint32_t *outSz) {
    uint32_t end = rd32(smem, poff + 12U);
    uint32_t at = 32U;
    while (at < end) {
        if (at + 16U > end || at + 16U > psz) return FALSE;
        uint32_t w0 = rd32(smem, poff + at), bytes = rd32(smem, poff + at + 4U);
        uint32_t pads = rd32(smem, poff + at + 8U);
        if ((w0 & 0xFFFFU) != SMEM_CANARY) return FALSE;
        if ((uint64_t)at + 16U + (pads >> 16) + bytes > end) return FALSE;
        if ((uint16_t)(w0 >> 16) == item) {
            if ((pads & 0xFFFFU) > bytes) return FALSE;
            *outOff = poff + at + 16U + (pads >> 16);
            *outSz = bytes - (pads & 0xFFFFU);
            return TRUE;
        }
        at += 16U + (pads >> 16) + bytes;
    }
    /* cached list grows down from psz */
    if (cl < 8U || cl > 256U || (cl & (cl - 1U)) != 0U) cl = 8U;
    uint32_t hdr = (16U + cl - 1U) & ~(cl - 1U);
    uint32_t last = rd32(smem, poff + 16U);
    if (psz < hdr) return FALSE;
    uint32_t e = psz - hdr;
    while (e > last) {
        uint32_t w0 = rd32(smem, poff + e), bytes = rd32(smem, poff + e + 4U), pads = rd32(smem, poff + e + 8U);
        if ((w0 & 0xFFFFU) != SMEM_CANARY || bytes > e || (pads & 0xFFFFU) > bytes) return FALSE;
        if ((uint16_t)(w0 >> 16) == item) {
            *outOff = poff + e - bytes; *outSz = bytes - (pads & 0xFFFFU);
            return TRUE;
        }
        if (e < bytes + hdr) return FALSE;
        e -= bytes + hdr;
    }
    return FALSE;
}

static BOOLEAN smem_find_item(const volatile uint8_t *smem, uint16_t h0, uint16_t h1, uint16_t item,
                              uint32_t *outOff, uint32_t *outSz) {
    uint32_t poff = 0, psz = 0, cl = 8;
    if (!smem_part_find(smem, h0, h1, &poff, &psz, &cl)) return FALSE;
    return smem_find_in_part(smem, poff, psz, cl, item, outOff, outSz);
}

static BOOLEAN smem_find_any_part(const volatile uint8_t *smem, uint16_t item, uint32_t *outOff, uint32_t *outSz) {
    /* NEVER scan all TOC partitions: foreign private SMEM partitions are XPU-protected
       and reading them causes External Abort (bugcheck 0x124, param1 0x11).
       Only query APPS<->ADSP private partition and GLOBAL (0xFFFE,0xFFFE) partition,
       matching UniXNU part crash(423) and readCrashReason(). */
    if (smem_find_item(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, item, outOff, outSz)) return TRUE;
    if (smem_find_item(smem, 0xFFFEU, 0xFFFEU, item, outOff, outSz)) return TRUE;
    return FALSE;
}

static BOOLEAN smem_alloc_item(volatile uint8_t *smem, uint16_t h0, uint16_t h1, uint16_t item, uint32_t reqSize,
                               uint32_t *outOff, uint32_t *outSz) {
    uint32_t poff = 0, psz = 0, cl = 8;
    if (!smem_part_find(smem, h0, h1, &poff, &psz, &cl)) return FALSE;
    if (smem_find_in_part(smem, poff, psz, cl, item, outOff, outSz)) return TRUE;

    volatile uint8_t *mtx = map_io(PA_TCSR_MUTEX3, 0x1000U);
    if (!mtx) return FALSE;
    BOOLEAN locked = FALSE;
    for (uint32_t i = 0; i < 1000U; i++) {
        *(volatile uint32_t *)mtx = 1U; dmb_sy();
        if (*(volatile uint32_t *)mtx == 1U) { locked = TRUE; break; }
        KeStallExecutionProcessor(10U);
    }
    BOOLEAN ok = FALSE;
    if (locked) {
        if (smem_find_in_part(smem, poff, psz, cl, item, outOff, outSz)) {
            ok = TRUE;
        } else {
            uint32_t at = rd32(smem, poff + 12U);  /* end of uncached list */
            uint32_t freeC = rd32(smem, poff + 16U);
            uint32_t aligned = (reqSize + 7U) & ~7U;
            if (at >= 32U && at <= freeC && freeC <= psz && (uint64_t)at + 16U + aligned <= freeC) {
                wr32(smem, poff + at, SMEM_CANARY | ((uint32_t)item << 16));
                wr32(smem, poff + at + 4U, aligned);
                wr32(smem, poff + at + 8U, aligned - reqSize);
                wr32(smem, poff + at + 12U, 0U);
                zero_volatile(smem + poff + at + 16U, aligned);
                dmb_sy();
                wr32(smem, poff + 12U, at + 16U + aligned);  /* publish free mark last */
                dmb_sy();
                *outOff = poff + at + 16U;
                *outSz = reqSize;
                ok = TRUE;
            }
        }
        *(volatile uint32_t *)mtx = 0U;
        dmb_sy();
    }
    MmUnmapIoSpace((PVOID)mtx, 0x1000U);
    return ok;
}

static int smp2p_find_named(const volatile uint8_t *smem, uint32_t off, uint32_t sz, const char *name) {
    if (sz < 20U || rd32(smem, off) != SMP2P_MAGIC) return -1;
    uint32_t valid = rd32(smem, off + 12U) >> 16;
    if (valid > 16U) valid = 16U;
    for (uint32_t i = 0; i < valid; i++) {
        uint32_t eo = off + 20U + i * 20U;
        if (eo + 20U > off + sz) break;
        uint32_t k = 0;
        while (k < 16U && name[k] && (char)((rd32(smem, eo + (k / 4U) * 4U) >> (8U * (k % 4U))) & 0xFFU) == name[k]) k++;
        if (name[k] == 0 && (k == 16U || ((rd32(smem, eo + (k / 4U) * 4U) >> (8U * (k % 4U))) & 0xFFU) == 0)) return (int)i;
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* Stage 1: SMP2P item 429 + master-kernel entry + kick                 */
/* ------------------------------------------------------------------ */
static int stage1_smp2p(void) {
    ckpt("smem_map", 0, 0);
    volatile uint8_t *smem = map_io(PA_SMEM_BASE, SZ_SMEM);
    if (!smem) return -10;
    uint32_t off = 0, sz = 0;
    BOOLEAN existed = smem_find_item(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, SMEM_SMP2P_OUT, &off, &sz);
    ckpt("smem_lookup_429", existed ? 1U : 0U, off);
    if (!existed) {
        if (!smem_alloc_item(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, SMEM_SMP2P_OUT, SMP2P_ITEM_BYTES, &off, &sz)) {
            ckpt("smem_alloc_429_FAIL", 0, 0);
            MmUnmapIoSpace((PVOID)smem, SZ_SMEM);
            return -11;
        }
        ckpt("smem_alloc_429_OK", off, sz);
    }
    if (sz < SMP2P_ITEM_BYTES || (off & 7U)) {
        MmUnmapIoSpace((PVOID)smem, SZ_SMEM); return -12;
    }
    volatile uint8_t *item = smem + off;
    /* init out item per UniXNU QcomSmp2p.c (only if not already $SMP with entry) */
    int idx = -1;
    if (rd32(item, 0) != SMP2P_MAGIC || (rd32(item, 12U) >> 16) == 0U) {
        ckpt("smp2p_init_hdr", 0, 0);
        zero_volatile(item, SMP2P_ITEM_BYTES);
        dmb_sy();
        wr32(item, 0U, SMP2P_MAGIC);
        wr32(item, 8U, SMEM_HOST_APPS | ((uint32_t)SMEM_HOST_ADSP << 16));
        wr32(item, 12U, 16U);
        wr32(item, 16U, 0U);
        dmb_sy();
        wr32(item, 4U, 1U | (1U << 8));  /* version 1, feature SSR_ACK */
        dmb_sy();
        idx = 0;
        wr32(item, 20U, (uint32_t)'m' | ((uint32_t)'a' << 8) | ((uint32_t)'s' << 16) | ((uint32_t)'t' << 24));
        wr32(item, 24U, (uint32_t)'e' | ((uint32_t)'r' << 8) | ((uint32_t)'-' << 16) | ((uint32_t)'k' << 24));
        wr32(item, 28U, (uint32_t)'e' | ((uint32_t)'r' << 8) | ((uint32_t)'n' << 16) | ((uint32_t)'e' << 24));
        wr32(item, 32U, (uint32_t)'l' | ((uint32_t)'\0' << 8) | ((uint32_t)'\0' << 16) | ((uint32_t)'\0' << 24));
        wr32(item, 36U, 0U);
        dmb_sy();
        wr32(item, 12U, 16U | (1U << 16));
        dmb_sy();
        ckpt("smp2p_entry_added", 0, rd32(item, 12U));
    } else {
        idx = smp2p_find_named(smem, off, sz, "master-kernel");
        ckpt("smp2p_already_init", (uint32_t)idx, rd32(item, 4U));
        if (idx < 0) {
            MmUnmapIoSpace((PVOID)smem, SZ_SMEM);
            return -13;
        }
    }
    uint32_t magic = rd32(item, 0U), ver = rd32(item, 4U), cnt = rd32(item, 12U);
    klog_str(&g_Log, "s1 smp2p magic="); klog_hex32(&g_Log, magic);
    klog_str(&g_Log, " ver="); klog_hex32(&g_Log, ver);
    klog_str(&g_Log, " cnt="); klog_hex32(&g_Log, cnt); klog_nl(&g_Log);
    MmUnmapIoSpace((PVOID)smem, SZ_SMEM);

    ckpt("kick_smp2p_doorbell", IPCC_ID_ADSP_SMP2P, 0);
    kick_ipcc(IPCC_ID_ADSP_SMP2P);
    ckpt("kick_smp2p_done", 0, 0);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Stage 2: AOSS QMP open + load_state=on (UniXNU QcomQmp.c exact)      */
/* ------------------------------------------------------------------ */
#define QD_UCORE_LINK      (3U * 4U)
#define QD_UCORE_LINK_ACK  (4U * 4U)
#define QD_UCORE_CH        (5U * 4U)
#define QD_UCORE_CH_ACK    (6U * 4U)
#define QD_MCORE_LINK      (9U * 4U)
#define QD_MCORE_LINK_ACK  (10U * 4U)
#define QD_MCORE_CH        (11U * 4U)
#define QD_MCORE_CH_ACK    (12U * 4U)
#define QD_MCORE_SIZE      (13U * 4U)
#define QD_MCORE_OFFSET    (14U * 4U)

static uint32_t qmp_step(volatile uint8_t *ram, uint32_t *boxOff, int state) {
    uint32_t r;
    switch (state) {
    case 0: /* Idle */
        if (rd32(ram, 0U) != QMP_MAGIC || rd32(ram, 4U) != 1U) return 0xFFFFFFFFU; /* -1 bad desc */
        r = rd32(ram, QD_MCORE_OFFSET);
        uint32_t sz = rd32(ram, QD_MCORE_SIZE);
        if ((r & 3U) || sz < QMP_MSG_LEN + 4U || r < 0x3CU || r > 0x400U || sz > 0x400U - r) return 0xFFFFFFFFU;
        *boxOff = r;
        if (rd32(ram, QD_MCORE_LINK) == QMP_UP && rd32(ram, QD_MCORE_LINK_ACK) == QMP_UP &&
            rd32(ram, QD_MCORE_CH) == QMP_UP && rd32(ram, QD_UCORE_CH) == QMP_UP &&
            rd32(ram, QD_MCORE_CH_ACK) == QMP_UP) {
            return 4U; /* QcomQmpOpen */
        }
        wr32(ram, QD_UCORE_LINK_ACK, rd32(ram, QD_UCORE_LINK));
        wr32(ram, QD_MCORE_LINK, QMP_UP);
        dsb_sy();
        kick_ipcc(IPCC_ID_AOP_QMP);
        state = 1U;
        /* fallthrough */
    case 1: /* LinkWait */
        if (rd32(ram, QD_MCORE_LINK_ACK) != QMP_UP) return state;
        wr32(ram, QD_MCORE_CH, QMP_UP);
        dsb_sy();
        kick_ipcc(IPCC_ID_AOP_QMP);
        state = 2U;
        /* fallthrough */
    case 2: /* ChannelWait */
        if (rd32(ram, QD_UCORE_CH) != QMP_UP) return state;
        wr32(ram, QD_UCORE_CH_ACK, QMP_UP);
        dsb_sy();
        kick_ipcc(IPCC_ID_AOP_QMP);
        state = 3U;
        /* fallthrough */
    case 3: /* AckWait */
        if (rd32(ram, QD_MCORE_CH_ACK) != QMP_UP) return state;
        return 4U;
    case 5: /* Sending */
        if (rd32(ram, *boxOff) != 0U) return 5U;
        return 4U;
    default:
        return state;
    }
}

static int qmp_wait_open(volatile uint8_t *ram, uint32_t *boxOff, int *state, uint32_t timeoutMs) {
    uint32_t waited = 0;
    for (;;) {
        *state = (int)qmp_step(ram, boxOff, *state);
        if (*state == 4 || *state < 0) return (*state == 4) ? 0 : -1;
        if (waited >= timeoutMs) return -2;
        sleep_ms(5U);
        waited += 5U;
    }
}

static int stage2_qmp(void) {
    volatile uint8_t *qmp = map_io(PA_QMP_BASE, SZ_QMP);
    if (!qmp) return -20;
    uint32_t box = 0;
    int st = 0;
    ckpt("qmp_desc_read", rd32(qmp, 0U), rd32(qmp, QD_MCORE_OFFSET));
    log_hex("s2 qmp magic=", rd32(qmp, 0U));
    log_hex("s2 qmp ver=", rd32(qmp, 4U));
    log_hex("s2 mlink=", rd32(qmp, QD_MCORE_LINK));
    log_hex("s2 mlack=", rd32(qmp, QD_MCORE_LINK_ACK));
    log_hex("s2 mch=", rd32(qmp, QD_MCORE_CH));
    log_hex("s2 uch=", rd32(qmp, QD_UCORE_CH));
    log_hex("s2 box_off=", rd32(qmp, QD_MCORE_OFFSET));
    log_hex("s2 box_size=", rd32(qmp, QD_MCORE_SIZE));

    ckpt("qmp_open_begin", 0, 0);
    int rc = qmp_wait_open(qmp, &box, &st, 1500U);
    ckpt("qmp_open_end", (uint32_t)st, (uint32_t)rc);
    if (rc != 0) {
        klog_str(&g_Log, "s2 QMP open failed state="); klog_i32(&g_Log, st); klog_nl(&g_Log);
        MmUnmapIoSpace((PVOID)qmp, SZ_QMP);
        return -21;
    }

    static const char msg[] = "{class: image, res: load_state, name: adsp, val: on}";
    uint32_t words[QMP_MSG_LEN / 4U];
    for (unsigned i = 0; i < QMP_MSG_LEN / 4U; i++) words[i] = 0;
    unsigned n = 0;
    while (msg[n]) {
        if (n >= QMP_MSG_LEN - 1U) { MmUnmapIoSpace((PVOID)qmp, SZ_QMP); return -22; }
        words[n / 4U] |= (uint32_t)(uint8_t)msg[n] << (8U * (n % 4U));
        n++;
    }
    ckpt("qmp_send_begin_boxcheck", rd32(qmp, box), box);
    if (rd32(qmp, box) != 0U) {
        ckpt("qmp_box_busy_abandon_prev", rd32(qmp, box), 0);
        wr32(qmp, box, 0U); dsb_sy();
    }
    for (unsigned i = 0; i < QMP_MSG_LEN / 4U; i++) wr32(qmp, box + 4U + i * 4U, words[i]);
    dsb_sy();
    wr32(qmp, box, QMP_MSG_LEN);
    dsb_sy();
    kick_ipcc(IPCC_ID_AOP_QMP);

    uint32_t waited = 0;
    BOOLEAN sent = FALSE;
    while (waited < 1500U) {
        if (rd32(qmp, box) == 0U) { sent = TRUE; break; }
        sleep_ms(5U); waited += 5U;
    }
    ckpt("qmp_send_end", sent ? 1U : 0U, waited);
    if (!sent) {
        wr32(qmp, box, 0U); dsb_sy();
        MmUnmapIoSpace((PVOID)qmp, SZ_QMP);
        return -23;
    }
    MmUnmapIoSpace((PVOID)qmp, SZ_QMP);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Stage 3: RPMh proxy votes lcx/lmx/xo on TCS1 via QcomRpmh.c          */
/* ------------------------------------------------------------------ */
static int stage3_rpmh(void) {
    volatile uint8_t *rsc = map_io(PA_RSC_DRV2_BASE, SZ_RSC_DRV2);
    volatile uint8_t *db = map_io(PA_CMD_DB_BASE, SZ_CMD_DB);
    if (!rsc || !db) {
        if (rsc) MmUnmapIoSpace((PVOID)rsc, SZ_RSC_DRV2);
        if (db) MmUnmapIoSpace((PVOID)db, SZ_CMD_DB);
        return -30;
    }
    uint32_t drvId = rd32(rsc, 0U);
    QcomRscLayout layout = qcom_rsc_layout(drvId);
    ckpt("rpmh_drv_id", drvId, layout.control);
    klog_str(&g_Log, "s3 rsc drvId="); klog_hex32(&g_Log, drvId);
    klog_str(&g_Log, " tcs_stride="); klog_u32(&g_Log, layout.tcs_stride); klog_nl(&g_Log);

    QcomRpmhResource resLcx, resLmx, resXo;
    memset(&resLcx, 0, sizeof resLcx); memset(&resLmx, 0, sizeof resLmx); memset(&resXo, 0, sizeof resXo);
    int r1 = qcom_cmd_db_find((const uint8_t *)db, SZ_CMD_DB, "lcx.lvl", &resLcx);
    int r2 = qcom_cmd_db_find((const uint8_t *)db, SZ_CMD_DB, "lmx.lvl", &resLmx);
    int r3 = qcom_cmd_db_find((const uint8_t *)db, SZ_CMD_DB, "xo.lvl", &resXo);
    uint32_t lcx = 0, lmx = 0;
    int l1 = qcom_rpmh_level_index(&resLcx, 0x180U, &lcx);
    int l2 = qcom_rpmh_level_index(&resLmx, 0x180U, &lmx);
    klog_str(&g_Log, "s3 db r="); klog_u32(&g_Log, (uint32_t)r1); klog_str(&g_Log, ",");
    klog_u32(&g_Log, (uint32_t)r2); klog_str(&g_Log, ","); klog_u32(&g_Log, (uint32_t)r3);
    klog_str(&g_Log, " addrs="); klog_hex32(&g_Log, resLcx.address); klog_str(&g_Log, ",");
    klog_hex32(&g_Log, resLmx.address); klog_str(&g_Log, ","); klog_hex32(&g_Log, resXo.address); klog_nl(&g_Log);
    klog_str(&g_Log, "s3 lvls lcx="); klog_u32(&g_Log, lcx); klog_str(&g_Log, " lmx="); klog_u32(&g_Log, lmx); klog_nl(&g_Log);
    if (r1 || r2 || r3 || l1 || l2) {
        MmUnmapIoSpace((PVOID)db, SZ_CMD_DB); MmUnmapIoSpace((PVOID)rsc, SZ_RSC_DRV2);
        return -31;
    }

    /* enable irq for our TCS (per UniXNU ensureRpmhReady) */
    *(volatile uint32_t *)(rsc + RSC_TCS_BASE + 0U) |= (1U << RSC_TCS_FOR_ADSP);
    dmb_sy();

    uint32_t addrs[3] = { resLcx.address, resLmx.address, resXo.address };
    uint32_t vals[3]  = { lcx, lmx, 3U };
    unsigned cnt = 3U;
    QcomRpmhWrite writes[32], fin[8];
    unsigned n = qcom_rpmh_active_request(&layout, RSC_TCS_FOR_ADSP, addrs, vals, cnt, writes, 32U);
    if (!n) {
        MmUnmapIoSpace((PVOID)db, SZ_CMD_DB); MmUnmapIoSpace((PVOID)rsc, SZ_RSC_DRV2);
        return -32;
    }

    ckpt("rpmh_tcs1_trigger", n, cnt);
    uint32_t irqStatusBefore = rd32(rsc, RSC_TCS_BASE + layout.irq_status);
    for (unsigned i = 0; i < n; i++) {
        wr32(rsc, RSC_TCS_BASE + writes[i].offset, writes[i].value);
        dmb_sy();
    }

    uint32_t bit = 1U << RSC_TCS_FOR_ADSP;
    uint32_t waited = 0;
    BOOLEAN done = FALSE;
    while (waited < 100U) {
        uint32_t st = rd32(rsc, RSC_TCS_BASE + layout.irq_status);
        if (st & bit) { done = TRUE; break; }
        sleep_ms(1U); waited += 1U;
    }
    uint32_t irqStatusAfter = rd32(rsc, RSC_TCS_BASE + layout.irq_status);
    ckpt("rpmh_tcs1_done_poll", done ? 1U : 0U, irqStatusAfter);

    unsigned m = qcom_rpmh_finish(&layout, RSC_TCS_FOR_ADSP, fin, 8U);
    for (unsigned i = 0; i < m; i++) {
        wr32(rsc, RSC_TCS_BASE + fin[i].offset, fin[i].value);
        dmb_sy();
    }
    MmUnmapIoSpace((PVOID)db, SZ_CMD_DB);
    MmUnmapIoSpace((PVOID)rsc, SZ_RSC_DRV2);
    klog_str(&g_Log, "s3 rpmh done="); klog_u32(&g_Log, done ? 1U : 0U);
    klog_str(&g_Log, " irqBefore="); klog_hex32(&g_Log, irqStatusBefore);
    klog_str(&g_Log, " irqAfter="); klog_hex32(&g_Log, irqStatusAfter); klog_nl(&g_Log);
    /* Per UniXNU marble vote(): TCS request takes effect on hardware even when the
       done interrupt bit is not observed (polling without ISR). Log done in ckpt;
       accept as long as TCS writes completed. */
    return 0;
}

/* ------------------------------------------------------------------ */
/* PAS helpers (UniXNU authenticateHeader + loadSegments rules)         */
/* ------------------------------------------------------------------ */
typedef struct {
    uint32_t pa, fs, ms, flags;
} SEG_PH;

typedef struct {
    uint32_t phnum;
    uint32_t hdrSize;     /* phdr[0].file_size = ELF header + phdrs */
    uint32_t metaBytes;   /* hdrSize + hash file_size (== mdt file size) */
    uint32_t hashIdx;
    uint64_t minPa, maxEnd;
    uint32_t relocatable;
    SEG_PH seg[64];
} MDT_INFO;

static int parse_mdt_info(const uint8_t *mdt, uint32_t mdtLen, MDT_INFO *mi) {
    memset(mi, 0, sizeof *mi);
    if (mdtLen < 52U || mdt[0] != 0x7F || mdt[1] != 'E' || mdt[2] != 'L' || mdt[3] != 'F' || mdt[4] != 1 || mdt[5] != 1)
        return -1;
    uint32_t phoff = le32(mdt + 28);
    uint32_t phentsize = le16(mdt + 42);
    uint32_t phnum = le16(mdt + 44);
    if (phentsize != 32U || phnum == 0U || phnum > 64U || phoff + phnum * 32U > mdtLen) return -2;
    mi->phnum = phnum;
    mi->hashIdx = 0xFFFFFFFFU;
    mi->minPa = 0xFFFFFFFFFFFFFFFFULL;
    mi->maxEnd = 0;
    for (uint32_t i = 0; i < phnum; i++) {
        const uint8_t *p = mdt + phoff + i * 32U;
        uint32_t type = le32(p), fl = le32(p + 24), pa = le32(p + 12);
        uint32_t fs = le32(p + 16), ms = le32(p + 20);
        mi->seg[i].pa = pa; mi->seg[i].fs = fs; mi->seg[i].ms = ms; mi->seg[i].flags = fl;
        if (i == 0U) mi->hdrSize = fs;
        if ((fl & QCOM_MDT_TYPE_MASK) == QCOM_MDT_TYPE_HASH) {
            if (mi->hashIdx == 0xFFFFFFFFU) mi->hashIdx = i;
            continue;
        }
        if (type != 1U || !ms) continue;
        if (fs > ms) return -3;
        mi->seg[i].flags |= 0x40000000U; /* internal marker: loadable segment */
        if (fl & QCOM_MDT_RELOCATABLE) mi->relocatable = 1;
        if ((uint64_t)pa < mi->minPa) mi->minPa = pa;
        if ((uint64_t)pa + ms > mi->maxEnd) mi->maxEnd = (uint64_t)pa + ms;
    }
    if (mi->hashIdx == 0xFFFFFFFFU || mi->hdrSize < phoff + phnum * 32U) return -4;
    mi->metaBytes = mi->hdrSize + mi->seg[mi->hashIdx].fs;
    if (mi->metaBytes > mdtLen) return -5;
    return 0;
}

static HANDLE fw_open_name(const WCHAR *imgName, uint32_t segIdx, BOOLEAN isMdt) {
    WCHAR path[320]; uint32_t n = 0;
    const WCHAR *p = ADSP_FW_DIR;
    while (p[n]) { path[n] = p[n]; n++; }
    path[n++] = L'\\';
    const WCHAR *q = imgName;
    while (*q && n < 300U) path[n++] = *q++;
    if (isMdt) {
        path[n++] = L'.'; path[n++] = L'm'; path[n++] = L'd'; path[n++] = L't';
    } else {
        path[n++] = L'.'; path[n++] = L'b';
        path[n++] = (WCHAR)(L'0' + (segIdx / 10U) % 10U);
        path[n++] = (WCHAR)(L'0' + segIdx % 10U);
    }
    path[n] = 0;
    UNICODE_STRING u; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK isb; HANDLE h = NULL;
    RtlInitUnicodeString(&u, path);
    InitializeObjectAttributes(&oa, &u, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    if (!NT_SUCCESS(ZwCreateFile(&h, GENERIC_READ, &oa, &isb, NULL, 0,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_OPEN,
                                 FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0))) return NULL;
    return h;
}

typedef struct _ADSP_FILE_STD_INFO {
    uint64_t AllocationSize;
    uint64_t EndOfFile;
    uint32_t NumberOfLinks;
    BOOLEAN DeletePending;
    BOOLEAN Directory;
} ADSP_FILE_STD_INFO;

static BOOLEAN read_entire_file(HANDLE fh, uint8_t *dst, uint32_t want, uint32_t *outLen) {
    uint32_t done = 0;
    uint32_t target = want;
    IO_STATUS_BLOCK isb;
    ADSP_FILE_STD_INFO fsi;
    memset(&fsi, 0, sizeof fsi);
    DLLIMPORT NTSTATUS NTAPI ZwQueryInformationFile(HANDLE, PIO_STATUS_BLOCK, PVOID, ULONG, ULONG);
    if (NT_SUCCESS(ZwQueryInformationFile(fh, &isb, &fsi, (ULONG)sizeof fsi, (ULONG)5 /* FileStandardInformation */)) &&
        fsi.EndOfFile > 0 && fsi.EndOfFile <= (uint64_t)want) {
        target = (uint32_t)fsi.EndOfFile;
    }
    while (done < target) {
        LARGE_INTEGER off; off.QuadPart = (LONGLONG)done;
        uint32_t chunk = target - done;
        NTSTATUS st = ZwReadFile(fh, NULL, NULL, NULL, &isb, dst + done, chunk, &off, NULL);
        if (st == (NTSTATUS)0xC0000011L) break; /* STATUS_END_OF_FILE: keep bytes already read */
        if (!NT_SUCCESS(st)) { *outLen = done; return FALSE; }
        if (isb.Information == 0U) break;
        done += (uint32_t)isb.Information;
    }
    *outLen = done;
    return done > 0U;
}

static int pas_init_and_setup(const WCHAR *imgName, uint32_t pasId, uint64_t carveBase, uint32_t carveSz,
                              PVOID *metaVaSlot, uint32_t *metaSzSlot, uint32_t *metaBytesSlot,
                              MDT_INFO *outInfo) {
    WCHAR mdtName[16];
    mdtName[0] = imgName[0]; mdtName[1] = 0;
    for (int i = 1; imgName[i] && i < 14; i++) { mdtName[i] = imgName[i]; mdtName[i + 1] = 0; }
    HANDLE fh = fw_open_name(imgName, 0, TRUE);
    if (!fh) { ckpt("fw_open_mdt_FAIL", pasId, 0); return -40; }

    uint8_t *tmp = (uint8_t *)ExAllocatePool2(POOL_FLAG_NON_PAGED, 65536U, ADSP_POOL_TAG);
    if (!tmp) { ZwClose(fh); return -41; }
    uint32_t got = 0;
    BOOLEAN okRead = read_entire_file(fh, tmp, 65536U, &got);
    ZwClose(fh);
    if (!okRead || got < 52U) { ExFreePoolWithTag(tmp, ADSP_POOL_TAG); return -42; }

    MDT_INFO mi;
    int pr = parse_mdt_info(tmp, got, &mi);
    uint32_t span = (uint32_t)(((mi.maxEnd + 0xFFFULL) & ~0xFFFULL) - mi.minPa);
    klog_str(&g_Log, "s pas parse "); klog_str(&g_Log, imgName == NULL ? "" : "");
    klog_u32(&g_Log, pasId);
    klog_str(&g_Log, " pr="); klog_i32(&g_Log, pr);
    klog_str(&g_Log, " minPa="); klog_hex32(&g_Log, (uint32_t)mi.minPa);
    klog_str(&g_Log, " span="); klog_hex32(&g_Log, span);
    klog_str(&g_Log, " relo="); klog_u32(&g_Log, mi.relocatable);
    klog_str(&g_Log, " metaB="); klog_u32(&g_Log, mi.metaBytes); klog_nl(&g_Log);
    if (pr != 0) { ExFreePoolWithTag(tmp, ADSP_POOL_TAG); return -43; }
    if (mi.minPa < carveBase || span > carveSz || (mi.minPa - carveBase) != 0) {
        ckpt("pas_minpa_mismatch", (uint32_t)mi.minPa, (uint32_t)carveBase);
        ExFreePoolWithTag(tmp, ADSP_POOL_TAG);
        return -44;
    }

    uint32_t metaAlloc = (mi.metaBytes + 0xFFFU) & ~0xFFFU;
    if (*metaVaSlot) {
        MmFreeContiguousMemorySpecifyCache(*metaVaSlot, *metaSzSlot, MmCached);
        *metaVaSlot = NULL;
    }
    PHYSICAL_ADDRESS lo, hi, bd;
    lo.QuadPart = 0; hi.QuadPart = 0xFFFFFFFFLL; bd.QuadPart = 0;
    PVOID mva = MmAllocateContiguousMemorySpecifyCache(metaAlloc, lo, hi, bd, MmCached);
    if (!mva) { ExFreePoolWithTag(tmp, ADSP_POOL_TAG); return -45; }
    memset(mva, 0, metaAlloc);
    memcpy(mva, tmp, mi.metaBytes);
    ExFreePoolWithTag(tmp, ADSP_POOL_TAG);
    clean_to_poc(mva, metaAlloc);
    uint64_t mpa = (uint64_t)MmGetPhysicalAddress(mva).QuadPart;
    *metaVaSlot = mva; *metaSzSlot = metaAlloc; *metaBytesSlot = mi.metaBytes;
    ckpt("pas_init_image_call", pasId, (uint32_t)mpa);
    SCM_RET r = scm_pil(QCOM_SCM_PAS_INIT_IMAGE, 2, pasId, mpa, 0, 0, qcom_scm_args(2, QCOM_SCM_VAL, QCOM_SCM_RW, 0));
    klog_str(&g_Log, "s INIT_IMAGE("); klog_u32(&g_Log, pasId);
    klog_str(&g_Log, ") x0="); klog_hex32(&g_Log, (uint32_t)r.x0);
    klog_str(&g_Log, " x1="); klog_hex32(&g_Log, (uint32_t)r.x1); klog_nl(&g_Log);
    ckpt("pas_init_image_ret", (uint32_t)r.x0, (uint32_t)r.x1);
    if (r.x0 != 0 || r.x1 != 0) {
        /* A previous driver instance may have left this PAS image in INIT_IMAGE state.
           Clean it with PAS_SHUTDOWN (result ignored) and retry INIT_IMAGE once. */
        SCM_RET sd = scm_pil(QCOM_SCM_PAS_SHUTDOWN, 1, pasId, 0, 0, 0, qcom_scm_args(1, 0, 0, 0));
        ckpt("pas_shutdown_retry_before_init", (uint32_t)sd.x0, (uint32_t)sd.x1);
        clean_to_poc(mva, metaAlloc);
        r = scm_pil(QCOM_SCM_PAS_INIT_IMAGE, 2, pasId, mpa, 0, 0, qcom_scm_args(2, QCOM_SCM_VAL, QCOM_SCM_RW, 0));
        ckpt("pas_init_image_retry_ret", (uint32_t)r.x0, (uint32_t)r.x1);
        if (r.x0 != 0 || r.x1 != 0) return -46;
    }

    if (mi.relocatable) {
        ckpt("pas_mem_setup_call", pasId, span);
        r = scm_pil(QCOM_SCM_PAS_MEM_SETUP, 3, pasId, carveBase, span, 0, qcom_scm_args(3, 0, 0, 0));
        klog_str(&g_Log, "s MEM_SETUP("); klog_u32(&g_Log, pasId);
        klog_str(&g_Log, ") x0="); klog_hex32(&g_Log, (uint32_t)r.x0);
        klog_str(&g_Log, " x1="); klog_hex32(&g_Log, (uint32_t)r.x1); klog_nl(&g_Log);
        ckpt("pas_mem_setup_ret", (uint32_t)r.x0, (uint32_t)r.x1);
        if (r.x0 != 0 || r.x1 != 0) return -47;
    }
    if (outInfo) *outInfo = mi;
    return 0;
}

static int pas_write_segments(const WCHAR *imgName, uint64_t carveBase, uint32_t carveSz) {
    /* Re-parse mdt for phdr details */
    HANDLE fh = fw_open_name(imgName, 0, TRUE);
    if (!fh) return -50;
    uint8_t *tmp = (uint8_t *)ExAllocatePool2(POOL_FLAG_NON_PAGED, 65536U, ADSP_POOL_TAG);
    if (!tmp) { ZwClose(fh); return -51; }
    uint32_t got = 0;
    read_entire_file(fh, tmp, 65536U, &got);
    ZwClose(fh);
    MDT_INFO mi;
    if (parse_mdt_info(tmp, got, &mi) != 0) { ExFreePoolWithTag(tmp, ADSP_POOL_TAG); return -52; }
    ExFreePoolWithTag(tmp, ADSP_POOL_TAG);

    uint8_t *bounce = (uint8_t *)ExAllocatePool2(POOL_FLAG_NON_PAGED, 262144U, ADSP_POOL_TAG);
    if (!bounce) return -53;

    ckpt("carve_map_wc", (uint32_t)carveBase, carveSz);
    volatile uint8_t *carve = map_wc(carveBase, carveSz);
    if (!carve) { ExFreePoolWithTag(bounce, ADSP_POOL_TAG); return -54; }
    ckpt("carve_mapped", (uint32_t)carveBase, 0);

    int rc = 0;
    unsigned loaded = 0;
    for (uint32_t i = 0; i < mi.phnum && rc == 0; i++) {
        if (!(mi.seg[i].flags & 0x40000000U)) continue;
        uint32_t pa = mi.seg[i].pa, fs = mi.seg[i].fs, ms = mi.seg[i].ms;
        uint64_t at = mi.relocatable ? ((uint64_t)pa - mi.minPa) : ((uint64_t)pa - carveBase);
        if ((uint64_t)pa < (mi.relocatable ? mi.minPa : carveBase) || at + ms > carveSz) {
            rc = -55; break;
        }
        if ((loaded & 3U) == 0U || ms >= 0x100000U) {
            ckpt("seg_begin", i, (uint32_t)(carveBase + at));
        }
        volatile uint8_t *dst = carve + (uint32_t)at;
        if (fs > 0U) {
            uint32_t sIdx = i;
            HANDLE sh = fw_open_name(imgName, sIdx, FALSE);
            if (!sh) { rc = -56; ckpt("seg_open_b_FAIL", i, sIdx); break; }
            uint32_t done = 0;
            IO_STATUS_BLOCK isb;
            while (done < fs && rc == 0) {
                uint32_t chunk = fs - done; if (chunk > 262144U) chunk = 262144U;
                LARGE_INTEGER roff; roff.QuadPart = (LONGLONG)done;
                NTSTATUS rst = ZwReadFile(sh, NULL, NULL, NULL, &isb, bounce, chunk, &roff, NULL);
                if (!NT_SUCCESS(rst) || isb.Information == 0U) { rc = -57; break; }
                uint32_t n = (uint32_t)isb.Information;
                for (uint32_t k = 0; k < n; k++) dst[done + k] = bounce[k];
                done += n;
            }
            ZwClose(sh);
            if (rc != 0 || done != fs) { if (!rc) rc = -58; break; }
        }
        if (ms > fs) {
            for (uint32_t k = fs; k < ms; k++) dst[k] = 0;
        }
        dsb_sy();
        loaded++;
    }
    dsb_sy();
    ckpt("carve_write_done", loaded, (uint32_t)carveBase);
    /* readback check of first loaded segment's first word (after unmap via clean map? do before unmap) */
    uint32_t firstVal = 0;
    for (uint32_t i = 0; i < mi.phnum; i++) {
        if (mi.seg[i].flags & 0x40000000U) {
            uint64_t at = mi.relocatable ? ((uint64_t)mi.seg[i].pa - mi.minPa) : ((uint64_t)mi.seg[i].pa - carveBase);
            firstVal = rd32(carve, (uint32_t)at);
            break;
        }
    }
    klog_str(&g_Log, "s carve first word="); klog_hex32(&g_Log, firstVal); klog_nl(&g_Log);
    MmUnmapIoSpace((PVOID)carve, carveSz);
    ExFreePoolWithTag(bounce, ADSP_POOL_TAG);
    return rc;
}

/* ------------------------------------------------------------------ */
/* Stage 9 / 10 helpers                                                */
/* ------------------------------------------------------------------ */
static BOOLEAN service_smp2p_ack_once(uint32_t *slaveValOut) {
    volatile uint8_t *smem = map_io(PA_SMEM_BASE, SZ_SMEM);
    *slaveValOut = 0xFFFFFFFFU;
    if (!smem) return FALSE;
    BOOLEAN kicked = FALSE;
    uint32_t inOff = 0, inSz = 0, outOff = 0, outSz = 0;
    if (smem_find_item(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, SMEM_SMP2P_IN, &inOff, &inSz) &&
        smem_find_item(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, SMEM_SMP2P_OUT, &outOff, &outSz) &&
        inSz >= 20U && outSz >= 20U &&
        rd32(smem, inOff) == SMP2P_MAGIC && rd32(smem, outOff) == SMP2P_MAGIC) {
        uint32_t inVer = rd32(smem, inOff + 4U), outVer = rd32(smem, outOff + 4U);
        uint32_t inFlags = rd32(smem, inOff + 16U), outFlags = rd32(smem, outOff + 16U);
        if ((inVer & 0xFFU) == 1U && ((outVer >> 8) & 1U)) {
            uint32_t feats = ((outVer >> 8) & (inVer >> 8));
            if (feats != ((outVer >> 8) & 0xFFU)) {
                wr32(smem, outOff + 4U, (outVer & 0xFFU) | (feats << 8));
                kicked = TRUE;
            }
            if (feats & 1U) {
                uint32_t inRestart = (inFlags & 1U) ? 1U : 0U;
                outFlags = rd32(smem, outOff + 16U);
                uint32_t outAck = (outFlags >> 1) & 1U;
                if (inRestart != outAck) {
                    outFlags = inRestart ? (outFlags | 2U) : (outFlags & ~2U);
                    wr32(smem, outOff + 16U, outFlags);
                    kicked = TRUE;
                }
            }
        }
        dmb_sy();
        int idx = smp2p_find_named(smem, inOff, inSz, "slave-kernel");
        if (idx >= 0) {
            uint32_t vo = inOff + 20U + (uint32_t)idx * 20U + 16U;
            if (vo + 4U <= inOff + inSz) *slaveValOut = rd32(smem, vo);
        }
    }
    MmUnmapIoSpace((PVOID)smem, SZ_SMEM);
    if (kicked) kick_ipcc(IPCC_ID_ADSP_SMP2P);
    return kicked;
}

static void fill_status(ADSP_STATUS_OUT *st) {
    uint32_t savedStage = g_CurStage;
    g_CurStage = 98;
    memset(st, 0, sizeof *st);
    st->magic = ADSP_STATUS_MAGIC;
    st->done_mask = g_DoneMask;
    st->meta_dtb_loaded = g_MetaDtbVa ? 1U : 0U;
    st->meta_adsp_loaded = g_MetaAdspVa ? 1U : 0U;

    ckpt("st_enter", 0, 0);
    volatile uint8_t *smem = map_io(PA_SMEM_BASE, SZ_SMEM);
    if (smem) {
        ckpt("st_smem_mapped", 1, 0);
        uint32_t toc = SZ_SMEM - SZ_SMEM_TOC;
        uint32_t m0 = rd32(smem, toc);
        ckpt("st_toc_word0", m0, toc);
        uint32_t v1 = rd32(smem, toc + 4U);
        uint32_t cnt = rd32(smem, toc + 8U);
        ckpt("st_toc_ver_cnt", v1, cnt);
        st->smem_toc_ok = (m0 == TOC_MAGIC) ? 1U : 0U;

        uint32_t poff = 0, psz = 0, cl = 8;
        BOOLEAN pfound = smem_part_find(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, &poff, &psz, &cl);
        ckpt("st_part_find_done", pfound ? 1U : 0U, poff);
        ckpt("st_part_sz_cl", psz, cl);

        uint32_t off = 0, sz = 0;
        ckpt("st_i429_pre", 0, 0);
        st->item429_found = smem_find_item(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, SMEM_SMP2P_OUT, &off, &sz) ? 1U : 0U;
        ckpt("st_i429_post", off, sz);

        ckpt("st_i443_pre", 0, 0);
        st->item443_found = smem_find_item(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, SMEM_SMP2P_IN, &off, &sz) ? 1U : 0U;
        ckpt("st_i443_post", off, sz);
        st->slave_kernel_val = 0xFFFFFFFFU;
        if (st->item443_found) {
            ckpt("st_named_pre", off, sz);
            int idx = smp2p_find_named(smem, off, sz, "slave-kernel");
            ckpt("st_named_post", (uint32_t)idx, 0);
            if (idx >= 0) st->slave_kernel_val = rd32(smem, off + 20U + (uint32_t)idx * 20U + 16U);
            ckpt("st_sv_read", st->slave_kernel_val, 0);
        }

        ckpt("st_i478_pre", 0, 0);
        st->item478_found = smem_find_item(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, SMEM_GLINK_DESC, &off, &sz) ? 1U : 0U;
        ckpt("st_i478_post", off, sz);

        ckpt("st_i479_pre", 0, 0);
        st->item479_found = smem_find_item(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, SMEM_GLINK_FIFO_0, &off, &sz) ? 1U : 0U;
        ckpt("st_i479_post", off, sz);

        ckpt("st_i480_pre", 0, 0);
        st->item480_found = smem_find_item(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, SMEM_GLINK_FIFO_1, &off, &sz) ? 1U : 0U;
        ckpt("st_i480_post", off, sz);
        st->item480_size = st->item480_found ? sz : 0U;

        ckpt("st_anypart_pre", 0, 0);
        st->crash_found = smem_find_any_part(smem, SMEM_SMP2P_CRASH, &off, &sz) ? 1U : 0U;
        ckpt("st_anypart_post", off, sz);

        ckpt("st_before_unmap", 0, 0);
        MmUnmapIoSpace((PVOID)smem, SZ_SMEM);
        ckpt("st_done", 0, 0);
    } else {
        ckpt("st_smem_map_failed", 0, 0);
    }
    g_CurStage = savedStage;
}

static void log_crash_text(void) {
    volatile uint8_t *smem = map_io(PA_SMEM_BASE, SZ_SMEM);
    if (!smem) return;
    uint32_t off = 0, sz = 0;
    if (smem_find_any_part(smem, SMEM_SMP2P_CRASH, &off, &sz)) {
        klog_str(&g_Log, "s11 crash(423) text: ");
        for (uint32_t i = 0; i < sz && i < 240U; i++) {
            char c = (char)smem[off + i];
            if (!c) break;
            klog_char(&g_Log, (c >= 32 && c < 127) ? c : '.');
        }
        klog_nl(&g_Log);
    } else {
        klog_str(&g_Log, "s11 no crash item 423\r\n");
    }
    MmUnmapIoSpace((PVOID)smem, SZ_SMEM);
}

static void free_metas(void) {
    glink_free_host();
    m3_free_host();
    m3b_free_host();
    if (g_MetaDtbVa) { MmFreeContiguousMemorySpecifyCache(g_MetaDtbVa, g_MetaDtbSz, MmCached); g_MetaDtbVa = NULL; g_MetaDtbSz = 0; }
    if (g_MetaAdspVa) { MmFreeContiguousMemorySpecifyCache(g_MetaAdspVa, g_MetaAdspSz, MmCached); g_MetaAdspVa = NULL; g_MetaAdspSz = 0; }
}

static int stage12_qmp_probe(void) {
    ckpt("s12_enter", 0, 0);
    volatile uint8_t *qmp = map_io(PA_QMP_BASE, SZ_QMP);
    if (!qmp) { ckpt("s12_map_fail", 0, 0); return -12; }
    ckpt("s12_mapped", 0, 0);
    uint32_t magic = rd32(qmp, 0U);
    ckpt("s12_magic", magic, 0);
    uint32_t ver = rd32(qmp, 4U);
    ckpt("s12_ver", ver, 0);
    uint32_t ml = rd32(qmp, QD_MCORE_LINK);
    uint32_t mla = rd32(qmp, QD_MCORE_LINK_ACK);
    ckpt("s12_links", ml, mla);
    uint32_t mc = rd32(qmp, QD_MCORE_CH);
    uint32_t mca = rd32(qmp, QD_MCORE_CH_ACK);
    ckpt("s12_ch", mc, mca);
    uint32_t box = rd32(qmp, QD_MCORE_OFFSET);
    ckpt("s12_boxoff", box, 0);
    if ((box & 3U) == 0U && box >= 0x3CU && box + 4U <= 0x400U) {
        uint32_t bw = rd32(qmp, box);
        ckpt("s12_boxword", bw, box);
    }
    for (uint32_t w = 0; w < 16U; w++) {
        log_hex("s12 w[", w);
        klog_str(&g_Log, "] = ");
        klog_hex32(&g_Log, rd32(qmp, w * 4U));
        klog_nl(&g_Log);
    }
    klog_flush(&g_Log, g_LogPath);
    MmUnmapIoSpace((PVOID)qmp, SZ_QMP);
    ckpt("s12_done", magic, box);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Stage dispatcher                                                    */
/* ------------------------------------------------------------------ */
/* Stage 13: pure read-only inspection of APPS<->ADSP SMEM partition (never touches other partitions) */
static int stage13_glink_smem_inspect(void) {
    volatile uint8_t *smem = map_io(PA_SMEM_BASE, SZ_SMEM);
    if (!smem) return -130;
    uint32_t poff = 0, psz = 0, cl = 8;
    if (!smem_part_find(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, &poff, &psz, &cl)) {
        MmUnmapIoSpace((PVOID)smem, SZ_SMEM);
        return -131;
    }
    uint32_t end = rd32(smem, poff + 12U);
    if (end > psz) end = psz;
    uint32_t at = 32U, items = 0;
    while (at < end && at + 16U <= psz && items < 40U) {
        uint32_t w0 = rd32(smem, poff + at), bytes = rd32(smem, poff + at + 4U), pads = rd32(smem, poff + at + 8U);
        if ((w0 & 0xFFFFU) != SMEM_CANARY) break;
        if ((uint64_t)at + 16U + (pads >> 16) + bytes > end) break;
        klog_str(&g_Log, "gl item id="); klog_u32(&g_Log, (w0 >> 16));
        klog_str(&g_Log, " off="); klog_hex32(&g_Log, poff + at + 16U + (pads >> 16));
        klog_str(&g_Log, " sz="); klog_hex32(&g_Log, bytes - (pads & 0xFFFFU)); klog_nl(&g_Log);
        at += 16U + (pads >> 16) + bytes;
        items++;
    }
    klog_str(&g_Log, "gl uncached total="); klog_u32(&g_Log, items); klog_nl(&g_Log);

    uint32_t dOff = 0, dSz = 0;
    if (smem_find_item(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, SMEM_GLINK_DESC, &dOff, &dSz) && dSz >= 32U) {
        for (uint32_t w = 0; w < 8U; w++) {
            klog_str(&g_Log, "gl desc d["); klog_u32(&g_Log, w); klog_str(&g_Log, "]="); klog_hex32(&g_Log, rd32(smem, dOff + w * 4U)); klog_nl(&g_Log);
        }
    } else {
        klog_str(&g_Log, "gl desc 478 not found\r\n");
    }
    uint32_t tOff = 0, tSz = 0;
    if (smem_find_item(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, SMEM_GLINK_FIFO_0, &tOff, &tSz) && tSz >= 32U) {
        klog_str(&g_Log, "gl 479 sz="); klog_hex32(&g_Log, tSz); klog_nl(&g_Log);
        for (uint32_t w = 0; w < 6U; w++) log_hex("gl 479 w=", rd32(smem, tOff + w * 4U));
    }
    uint32_t rOff = 0, rSz = 0;
    if (smem_find_item(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, SMEM_GLINK_FIFO_1, &rOff, &rSz) && rSz >= 32U) {
        klog_str(&g_Log, "gl 480 FOUND sz="); klog_hex32(&g_Log, rSz); klog_nl(&g_Log);
        for (uint32_t w = 0; w < 6U; w++) log_hex("gl 480 w=", rd32(smem, rOff + w * 4U));
    } else {
        klog_str(&g_Log, "gl 480 not found in APPS<->ADSP\r\n");
    }
    klog_flush(&g_Log, g_LogPath);
    MmUnmapIoSpace((PVOID)smem, SZ_SMEM);
    return 0;
}

/* ------------------------------------------------------------------ */
/* M2: GLINK transport (UniXNU QcomGlink.c state machine) + GPR query  */
/* ------------------------------------------------------------------ */
static void put32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

static void glink_kick_cb(void *ctx) {
    (void)ctx;
    kick_ipcc(IPCC_ID_ADSP_GLINK);
}

static void glink_state_cb(void *ctx, QcomGlinkChannel *c, int up) {
    (void)ctx;
    klog_str(&g_Log, "glink state ");
    klog_str(&g_Log, c ? c->name : "?");
    klog_str(&g_Log, up ? " UP" : " DOWN");
    if (c) {
        klog_str(&g_Log, " lcid="); klog_u32(&g_Log, c->lcid);
        klog_str(&g_Log, " rcid="); klog_u32(&g_Log, c->rcid);
    }
    klog_nl(&g_Log);
}

/* Receive callback: non-blocking only. Copies/records into static memory; NEVER sleeps or does I/O. */
static KEVENT *g_PushWakeEvt = NULL;
static void glink_receive_cb(void *ctx, QcomGlinkChannel *c, const uint8_t *data, uint32_t length) {
    (void)ctx;
    if (!c || !data) return;
    if (c == g_GlinkPmic) {
        g_PmicRxCount++;
        uint32_t n = length < PMIC_LAST_MAX ? length : PMIC_LAST_MAX;
        for (uint32_t i = 0; i < n; i++) g_PmicLast[i] = data[i];
        g_PmicLastLen = length;
        g_PmicLastSeq++;
        return;
    }
    if (c != g_GlinkAdsp) return;
    GPR_RX_REC rec;
    rec.len = length; rec.opcode = 0; rec.token = 0;
    for (uint32_t i = 0; i < 8U; i++) rec.w[i] = 0;
    if (length >= GPR_HDR_LEN) {
        rec.token = le32(data + 16U);
        rec.opcode = le32(data + 20U);
        uint32_t plen = length - GPR_HDR_LEN;
        for (uint32_t i = 0; i < 8U; i++)
            if ((i + 1U) * 4U <= plen) rec.w[i] = le32(data + GPR_HDR_LEN + i * 4U);

        /* M3: copy the whole payload for the generic GPR transaction helper. */
        uint32_t pcap = length - GPR_HDR_LEN;
        if (pcap > sizeof(g_GprPay)) pcap = sizeof(g_GprPay);
        for (uint32_t i = 0; i < pcap; i++) g_GprPay[i] = data[GPR_HDR_LEN + i];
        g_GprPayLen = pcap;
        g_GprPayOpcode = rec.opcode;
        g_GprPayToken = rec.token;
        g_GprPaySeq++;
    }
    uint32_t idx = g_GprRxCount++;
    g_GprRx[idx % GPR_RX_RECS] = rec;
    if (rec.opcode == 0x05001004U && g_PushWakeEvt) {
        (void)KeSetEvent(g_PushWakeEvt, IO_NO_INCREMENT, FALSE);
    }
    if (rec.opcode == GPR_APM_CMD_RSP_GET_SPF_STATE || rec.opcode == GPR_IBASIC_RSP_RESULT) {
        g_GprRspValid = 1U;
        g_GprRspOpcode = rec.opcode;
        g_GprRspToken = rec.token;
        g_GprRspLen = rec.len;
        for (uint32_t i = 0; i < 8U; i++) g_GprRspW[i] = rec.w[i];
    }
}

static uint32_t glink_remote_intent_count(QcomGlinkChannel *c) {
    uint32_t n = 0;
    if (c) for (uint32_t k = 0; k < QCOM_GLINK_MAX_REMOTE_INTENTS; k++) if (c->remote[k].valid) n++;
    return n;
}

static void glink_log_state(const char *tag) {
    klog_str(&g_Log, tag);
    klog_str(&g_Log, " ver="); klog_u32(&g_Log, g_Glink.version_sent);
    klog_char(&g_Log, '/'); klog_u32(&g_Log, g_Glink.version_agreed);
    klog_str(&g_Log, " brk="); klog_u32(&g_Log, g_Glink.broken);
    klog_str(&g_Log, " rxmsg="); klog_u32(&g_Log, g_Glink.rx_messages);
    klog_str(&g_Log, " txmsg="); klog_u32(&g_Log, g_Glink.tx_messages);
    klog_str(&g_Log, " rxdata="); klog_u32(&g_Log, g_Glink.rx_data);
    klog_str(&g_Log, " unk="); klog_u32(&g_Log, g_Glink.unknown_opens);
    klog_str(&g_Log, " drop="); klog_u32(&g_Log, g_Glink.dropped);
    klog_nl(&g_Log);
    klog_str(&g_Log, tag);
    klog_str(&g_Log, " fifo d0="); klog_hex32(&g_Log, *g_Glink.tx.tail);
    klog_str(&g_Log, " d1="); klog_hex32(&g_Log, *g_Glink.tx.head);
    klog_str(&g_Log, " d2="); klog_hex32(&g_Log, *g_Glink.rx.tail);
    klog_str(&g_Log, " d3="); klog_hex32(&g_Log, *g_Glink.rx.head);
    klog_str(&g_Log, " feats="); klog_hex32(&g_Log, g_Glink.features);
    klog_str(&g_Log, " nextlcid="); klog_u32(&g_Log, g_Glink.next_lcid);
    klog_nl(&g_Log);
    if (g_Glink.unknown_names[0]) {
        klog_str(&g_Log, tag); klog_str(&g_Log, " unknown=["); klog_str(&g_Log, g_Glink.unknown_names);
        klog_str(&g_Log, "] last="); klog_str(&g_Log, g_Glink.last_unknown); klog_nl(&g_Log);
    }
    if (g_GlinkPmic) {
        QcomGlinkChannel *c = g_GlinkPmic;
        klog_str(&g_Log, tag); klog_str(&g_Log, " pmic sent="); klog_u32(&g_Log, c->open_sent);
        klog_str(&g_Log, " ack="); klog_u32(&g_Log, c->open_acked);
        klog_str(&g_Log, " rem="); klog_u32(&g_Log, c->remote_open);
        klog_str(&g_Log, " up="); klog_u32(&g_Log, c->up);
        klog_str(&g_Log, " lcid="); klog_u32(&g_Log, c->lcid);
        klog_str(&g_Log, " rcid="); klog_u32(&g_Log, c->rcid);
        klog_str(&g_Log, " rint="); klog_u32(&g_Log, glink_remote_intent_count(c));
        klog_str(&g_Log, " prx="); klog_u32(&g_Log, g_PmicRxCount);
        klog_nl(&g_Log);
    }
    if (g_GlinkAdsp) {
        QcomGlinkChannel *c = g_GlinkAdsp;
        klog_str(&g_Log, tag); klog_str(&g_Log, " adsp sent="); klog_u32(&g_Log, c->open_sent);
        klog_str(&g_Log, " ack="); klog_u32(&g_Log, c->open_acked);
        klog_str(&g_Log, " rem="); klog_u32(&g_Log, c->remote_open);
        klog_str(&g_Log, " up="); klog_u32(&g_Log, c->up);
        klog_str(&g_Log, " lcid="); klog_u32(&g_Log, c->lcid);
        klog_str(&g_Log, " rcid="); klog_u32(&g_Log, c->rcid);
        klog_str(&g_Log, " rint="); klog_u32(&g_Log, glink_remote_intent_count(c));
        klog_str(&g_Log, " grx="); klog_u32(&g_Log, g_GprRxCount);
        klog_str(&g_Log, " pend="); klog_u32(&g_Log, g_GprPending);
        klog_nl(&g_Log);
    }
}

static void glink_free_host(void) {
    g_GlinkInited = 0;
    g_GlinkPmic = NULL;
    g_GlinkAdsp = NULL;
    g_GprRxCount = 0; g_GprRspValid = 0; g_GprRspOpcode = 0; g_GprRspToken = 0; g_GprRspLen = 0;
    g_PmicRxCount = 0; g_GprPending = 0; g_GprNextToken = GPR_FIRST_TOKEN; g_GprSentToken = 0;
    g_GprPayLen = 0; g_GprPayOpcode = 0; g_GprPayToken = 0; g_GprPaySeq = 0;
    for (uint32_t i = 0; i < 8U; i++) g_GprRspW[i] = 0;
    for (uint32_t i = 0; i < GPR_RX_RECS; i++) { g_GprRx[i].len = 0; g_GprRx[i].opcode = 0; g_GprRx[i].token = 0; for (uint32_t k = 0; k < 8U; k++) g_GprRx[i].w[k] = 0; }
    if (g_GlinkSmem) { MmUnmapIoSpace((PVOID)g_GlinkSmem, SZ_SMEM); g_GlinkSmem = NULL; }
    for (uint32_t i = 0; i < sizeof(g_Glink); i++) ((uint8_t *)&g_Glink)[i] = 0;
}

/* Stage 14: GLINK init (items 478/479/480) + register ONLY the passive PMIC_RTR_ADSP_APPS channel. */
static int stage14_glink_pmic(void) {
    if (!g_GlinkInited) {
        if (!g_GlinkSmem) {
            g_GlinkSmem = map_io(PA_SMEM_BASE, SZ_SMEM);
            if (!g_GlinkSmem) return -1410;
        }
        volatile uint8_t *smem = g_GlinkSmem;
        uint32_t poff = 0, psz = 0, cl = 8;
        if (!smem_part_find(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, &poff, &psz, &cl)) return -1411;
        /* ADSP-alive check: SMP2P item 443 "slave-kernel" has kReady (0x2). */
        uint32_t iOff = 0, iSz = 0;
        if (!smem_find_in_part(smem, poff, psz, cl, SMEM_SMP2P_IN, &iOff, &iSz)) return -1412;
        int svIdx = smp2p_find_named(smem, iOff, iSz, "slave-kernel");
        if (svIdx < 0) return -1413;
        uint32_t sv = rd32(smem, iOff + 20U + (uint32_t)svIdx * 20U + 16U);
        if (!(sv & 0x2U)) return -1414;
        uint32_t dOff = 0, dSz = 0, tOff = 0, tSz = 0, rOff = 0, rSz = 0;
        if (!smem_find_in_part(smem, poff, psz, cl, SMEM_GLINK_DESC, &dOff, &dSz) || dSz < 16U) return -1415;
        if (!smem_find_in_part(smem, poff, psz, cl, SMEM_GLINK_FIFO_0, &tOff, &tSz) || tSz < 1024U) return -1416;
        if (!smem_find_in_part(smem, poff, psz, cl, SMEM_GLINK_FIFO_1, &rOff, &rSz) || rSz < 1024U) return -1417;
        klog_str(&g_Log, "s14 init sv="); klog_hex32(&g_Log, sv);
        klog_str(&g_Log, " desc="); klog_hex32(&g_Log, dOff);
        klog_str(&g_Log, " tx="); klog_hex32(&g_Log, tOff); klog_str(&g_Log, "/"); klog_hex32(&g_Log, tSz);
        klog_str(&g_Log, " rx="); klog_hex32(&g_Log, rOff); klog_str(&g_Log, "/"); klog_hex32(&g_Log, rSz);
        klog_nl(&g_Log);
        klog_str(&g_Log, "s14 pre d0..3=");
        for (uint32_t i = 0; i < 4U; i++) { klog_hex32(&g_Log, rd32(smem, dOff + i * 4U)); klog_char(&g_Log, ' '); }
        klog_nl(&g_Log);
        QcomGlinkFifo tx, rx;
        tx.tail = (volatile uint32_t *)(smem + dOff + 0U);
        tx.head = (volatile uint32_t *)(smem + dOff + 4U);
        tx.data = smem + tOff; tx.length = tSz;
        rx.tail = (volatile uint32_t *)(smem + dOff + 8U);
        rx.head = (volatile uint32_t *)(smem + dOff + 12U);
        rx.data = smem + rOff; rx.length = rSz;
        g_GprRxCount = 0; g_GprRspValid = 0; g_GprPending = 0; g_PmicRxCount = 0;
    g_PmicLastLen = 0; g_PmicLastSeq = 0; g_BattCapRaw = 0xFFFFFFFFU; g_BattStatusRaw = 0xFFFFFFFFU;
        g_GprNextToken = GPR_FIRST_TOKEN; g_GprSentToken = 0;
        qcom_glink_init(&g_Glink, tx, rx, glink_kick_cb, NULL);
        QcomGlinkClient client;
        client.state = glink_state_cb;
        client.receive = glink_receive_cb;
        g_GlinkPmic = qcom_glink_channel(&g_Glink, "PMIC_RTR_ADSP_APPS",
                                         GLINK_PMIC_INTENT_SIZE, GLINK_PMIC_INTENT_COUNT,
                                         g_PmicIntentBuf, &client, NULL, 0);
        if (!g_GlinkPmic) return -1418;
        g_GlinkInited = 1;
        ckpt("s14_glink_inited", g_GlinkPmic->lcid, dOff);
    }
    uint32_t waits = 0, spins = 0, handled = 0;
    int pollErr = 0;
    while (waits < 800U && spins < 20000U) {
        int n = qcom_glink_poll(&g_Glink);
        if (n < 0) { pollErr = n; break; }
        if (n > 0) { handled += (uint32_t)n; spins++; }
        if (g_GlinkPmic->up && glink_remote_intent_count(g_GlinkPmic) > 0U) break;
        if (n == 0) { sleep_ms(5U); waits++; }
    }
    klog_str(&g_Log, "s14 pump waits="); klog_u32(&g_Log, waits);
    klog_str(&g_Log, " handled="); klog_u32(&g_Log, handled);
    klog_str(&g_Log, " err="); klog_i32(&g_Log, pollErr);
    klog_nl(&g_Log);
    glink_log_state("s14");
    klog_flush(&g_Log, g_LogPath);
    if (pollErr) return -1421;
    if (!g_GlinkPmic->up) return -1422;
    if (glink_remote_intent_count(g_GlinkPmic) == 0U) return -1423;
    return 0;
}

/* Stage 15: only after PMIC_RTR is READY, register and actively open adsp_apps (initiator=1). */
static uint32_t glink_rx_byte_at(uint32_t off) {
    if (!g_Glink.rx.data || off >= g_Glink.rx.length) return 0U;
    return ((const volatile uint8_t *)g_Glink.rx.data)[off];
}

/* Scan the RX FIFO ring bytes already consumed for an OPEN frame naming `name`; returns its rcid. */
static uint32_t glink_scan_rx_open(const char *name) {
    if (!g_Glink.rx.data) return 0U;
    uint32_t nlen = 0;
    while (name[nlen] && nlen < QCOM_GLINK_NAME - 1U) nlen++;
    if (!nlen) return 0U;
    uint32_t lim = g_Glink.rx.length;
    for (uint32_t o = 0; o + 8U + nlen + 1U <= lim; o += 4U) {
        if (glink_rx_byte_at(o) != 0x02U || glink_rx_byte_at(o + 1U) != 0x00U) continue;  /* cmd = OPEN */
        uint32_t n = glink_rx_byte_at(o + 4U) | (glink_rx_byte_at(o + 5U) << 8);
        if (n != nlen && n != nlen + 1U) continue;
        uint32_t same = 1;
        for (uint32_t k = 0; k < nlen; k++) if (glink_rx_byte_at(o + 8U + k) != (uint8_t)name[k]) { same = 0; break; }
        if (!same) continue;
        uint32_t rcid = glink_rx_byte_at(o + 2U) | (glink_rx_byte_at(o + 3U) << 8);
        if (rcid != 0U) return rcid;
    }
    return 0U;
}

static int stage15_glink_adsp_apps(void) {
    if (!g_GlinkInited || !g_GlinkPmic) return -1500;
    if (!g_GlinkPmic->up) return -1501;
    if (glink_remote_intent_count(g_GlinkPmic) == 0U) return -1502;
    if (!g_GlinkAdsp) {
        QcomGlinkClient client;
        client.state = glink_state_cb;
        client.receive = glink_receive_cb;
        g_GlinkAdsp = qcom_glink_channel(&g_Glink, "adsp_apps",
                                         GLINK_ADSP_INTENT_SIZE, GLINK_ADSP_INTENT_COUNT,
                                         g_AdspIntentBuf, &client, NULL, 1);
        if (!g_GlinkAdsp) return -1503;
        ckpt("s15_adsp_channel_reg", g_GlinkAdsp->lcid, 0);
    }
    if (!g_GlinkAdsp->remote_open) {
        /* The ADSP already announced its adsp_apps side right after boot (it was recorded while
           only PMIC was registered, or is still in the RX ring). Finish that remote-initiated
           open now that PMIC is READY. */
        uint32_t rcid = qcom_glink_unknown_rcid(&g_Glink, "adsp_apps");
        const char *src = "table";
        if (rcid == 0U) { rcid = glink_scan_rx_open("adsp_apps"); src = "scan"; }
        if (rcid != 0U) {
            int ar = qcom_glink_ack_late_open(&g_Glink, g_GlinkAdsp, rcid);
            klog_str(&g_Log, "s15 late ack adsp_apps rcid="); klog_u32(&g_Log, rcid);
            klog_str(&g_Log, " src="); klog_str(&g_Log, src);
            klog_str(&g_Log, " rc="); klog_i32(&g_Log, ar); klog_nl(&g_Log);
        }
    }
    uint32_t waits = 0, spins = 0, handled = 0;
    int pollErr = 0;
    while (waits < 800U && spins < 20000U) {
        int n = qcom_glink_poll(&g_Glink);
        if (n < 0) { pollErr = n; break; }
        if (n > 0) { handled += (uint32_t)n; spins++; }
        if (g_GlinkAdsp->up) break;
        if (n == 0) { sleep_ms(5U); waits++; }
    }
    klog_str(&g_Log, "s15 pump waits="); klog_u32(&g_Log, waits);
    klog_str(&g_Log, " handled="); klog_u32(&g_Log, handled);
    klog_str(&g_Log, " err="); klog_i32(&g_Log, pollErr);
    klog_nl(&g_Log);
    glink_log_state("s15");
    klog_flush(&g_Log, g_LogPath);
    if (pollErr) return -1521;
    return g_GlinkAdsp->up ? 0 : -1522;
}

/* Stage 16: GPR pure query APM_CMD_GET_SPF_STATE on adsp_apps; wait for the firmware reply. */
static int stage16_gpr_get_spf_state(void) {
    if (!g_GlinkInited || !g_GlinkAdsp) return -1600;
    if (!g_GlinkAdsp->up) return -1601;
    uint32_t waits = 0, spins = 0, handled = 0, sent = 0;
    int pollErr = 0;
    while (waits < 600U && spins < 20000U) {
        int n = qcom_glink_poll(&g_Glink);
        if (n < 0) { pollErr = n; break; }
        if (n > 0) { handled += (uint32_t)n; spins++; }
        if (g_GprRspValid) break;
        if (!g_GprPending) {
            uint8_t pkt[GPR_HDR_LEN];
            for (uint32_t i = 0; i < GPR_HDR_LEN; i++) pkt[i] = 0;
            put32le(pkt + 0, (6U << 4) | (((uint32_t)GPR_HDR_LEN & 0xFFFFFFU) << 8));
            pkt[4] = 2U;  /* dest_domain = ADSP */
            pkt[5] = 3U;  /* src_domain  = APPS */
            put32le(pkt + 8, GPR_APPS_SRC_PORT);
            put32le(pkt + 12, GPR_APM_PORT);
            uint32_t tok = g_GprNextToken++;
            put32le(pkt + 16, tok);
            put32le(pkt + 20, GPR_APM_CMD_GET_SPF_STATE);
            int sr = qcom_glink_send(&g_Glink, g_GlinkAdsp, pkt, GPR_HDR_LEN);
            if (sr == QcomGlinkOk) {
                g_GprPending = 1U; g_GprSentToken = tok; sent++;
                klog_str(&g_Log, "s16 GPR sent tok="); klog_hex32(&g_Log, tok); klog_nl(&g_Log);
            } else if (sr != QcomGlinkAgain) {
                klog_str(&g_Log, "s16 send fail rc="); klog_i32(&g_Log, sr); klog_nl(&g_Log);
            }
        }
        if (g_GprRspValid) break;
        if (n == 0) { sleep_ms(5U); waits++; }
    }
    klog_str(&g_Log, "s16 pump waits="); klog_u32(&g_Log, waits);
    klog_str(&g_Log, " handled="); klog_u32(&g_Log, handled);
    klog_str(&g_Log, " sent="); klog_u32(&g_Log, sent);
    klog_str(&g_Log, " err="); klog_i32(&g_Log, pollErr);
    klog_nl(&g_Log);
    uint32_t nrec = g_GprRxCount < GPR_RX_RECS ? g_GprRxCount : GPR_RX_RECS;
    for (uint32_t i = 0; i < nrec; i++) {
        GPR_RX_REC *r = &g_GprRx[i];
        klog_str(&g_Log, "s16 rx["); klog_u32(&g_Log, i);
        klog_str(&g_Log, "] len="); klog_u32(&g_Log, r->len);
        klog_str(&g_Log, " tok="); klog_hex32(&g_Log, r->token);
        klog_str(&g_Log, " op="); klog_hex32(&g_Log, r->opcode);
        klog_str(&g_Log, " w=");
        for (uint32_t k = 0; k < 8U; k++) { klog_hex32(&g_Log, r->w[k]); klog_char(&g_Log, ' '); }
        klog_nl(&g_Log);
    }
    if (g_GprRspValid) {
        klog_str(&g_Log, "s16 rsp op="); klog_hex32(&g_Log, g_GprRspOpcode);
        klog_str(&g_Log, " tok="); klog_hex32(&g_Log, g_GprRspToken);
        klog_str(&g_Log, " senttok="); klog_hex32(&g_Log, g_GprSentToken);
        klog_str(&g_Log, " len="); klog_u32(&g_Log, g_GprRspLen);
        klog_str(&g_Log, " state/status="); klog_hex32(&g_Log, g_GprRspW[0]);
        klog_nl(&g_Log);
    }
    glink_log_state("s16");
    klog_flush(&g_Log, g_LogPath);
    g_GprPending = 0U;
    if (pollErr) return -1621;
    if (!g_GprRspValid) return -1622;
    return 0;
}

/* ------------------------------------------------------------------ */
/* M4 prep / battery: PMIC GLINK battmgr read-only GET (stage 23)       */
/* Ported from TB710FU tb710batt.c BattmgrPropExchange (owner 0x800A).  */
/* ------------------------------------------------------------------ */
static uint32_t le32_at(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* One battmgr GET: sends [owner=0x800A, type=1, opcode, batt_id=0, prop, val=0] on the
   PMIC_RTR_ADSP_APPS channel and waits for [owner, type, opcode, prop, val, res].
   Read-only: opcode 0x30 (battery) / 0x32 (USB); the 0x33 SET is never sent here. */
static int pmic_battmgr_get(uint32_t opcode, uint32_t prop, uint32_t *out_val, uint32_t *out_res) {
    *out_val = 0; *out_res = 0xFFFFFFFFU;
    uint8_t req[24];
    for (uint32_t i = 0; i < 24U; i++) req[i] = 0;
    put32le(req + 0, PMIC_GLINK_OWNER_BATTMGR);
    put32le(req + 4, 1U);          /* type = REQ_RESP */
    put32le(req + 8, opcode);
    put32le(req + 12, 0U);         /* battery_id */
    put32le(req + 16, prop);
    put32le(req + 20, 0U);         /* value (ignored on GET) */

    uint32_t waits = 0, pollErr = 0;
    uint32_t startSeq = g_PmicLastSeq;
    int rc = qcom_glink_send(&g_Glink, g_GlinkPmic, req, 24U);
    if (rc != QcomGlinkOk) return -2311;
    while (waits < 200U) {
        int n = qcom_glink_poll(&g_Glink);
        if (n < 0) { pollErr = 1; break; }
        if (g_PmicLastSeq != startSeq) {
            startSeq = g_PmicLastSeq;
            if (g_PmicLastLen >= 24U) {
                uint32_t rOwner = le32_at(g_PmicLast + 0);
                uint32_t rOp    = le32_at(g_PmicLast + 8);
                uint32_t rProp  = le32_at(g_PmicLast + 12);
                uint32_t rVal   = le32_at(g_PmicLast + 16);
                uint32_t rRes   = le32_at(g_PmicLast + 20);
                if (rOwner == PMIC_GLINK_OWNER_BATTMGR && rOp == opcode && rProp == prop) {
                    *out_val = rVal; *out_res = rRes;
                    return (rRes == 0U) ? 0 : -2312;
                }
                klog_str(&g_Log, "s23 other rx owner="); klog_hex32(&g_Log, rOwner);
                klog_str(&g_Log, " op="); klog_hex32(&g_Log, rOp);
                klog_str(&g_Log, " prop="); klog_u32(&g_Log, rProp);
                klog_str(&g_Log, " res="); klog_hex32(&g_Log, rRes); klog_nl(&g_Log);
            }
        }
        if (n == 0) { sleep_ms(5U); waits++; }
    }
    return pollErr ? -2313 : -2314;
}

/* Stage 23: query ADSP battmgr battery (arg=0, opcode 0x30) or USB (arg=1, opcode 0x32)
   properties read-only and log each reply. Never touches a charger setting or an audio port. */
static int stage23_battmgr_get(uint32_t arg) {
    if (!g_GlinkInited || !g_GlinkPmic) return -2300;
    if (!g_GlinkPmic->up) return -2301;
    static const uint32_t batt_props[] = {0,1,2,4,6,7,8,9,12,14,15,16,17,20};
    static const uint32_t usb_props[]  = {0,1,3,4,5,6};
    const uint32_t *props = (arg == 1U) ? usb_props : batt_props;
    uint32_t nprops = (arg == 1U) ? (uint32_t)(sizeof(usb_props) / sizeof(usb_props[0]))
                                  : (uint32_t)(sizeof(batt_props) / sizeof(batt_props[0]));
    uint32_t opcode = (arg == 1U) ? BATTMGR_USB_PROPERTY_GET : BATTMGR_BAT_PROPERTY_GET;
    uint32_t ok = 0, fail = 0;
    for (uint32_t i = 0; i < nprops; i++) {
        uint32_t v = 0, res = 0;
        int r = pmic_battmgr_get(opcode, props[i], &v, &res);
        klog_str(&g_Log, "s23 prop="); klog_u32(&g_Log, props[i]);
        klog_str(&g_Log, " rc="); klog_i32(&g_Log, r);
        klog_str(&g_Log, " val="); klog_u32(&g_Log, v);
        klog_str(&g_Log, " res="); klog_hex32(&g_Log, res);
        klog_nl(&g_Log);
        if (r == 0) {
            ok++;
            if (arg != 1U) {
                if (props[i] == 4U) g_BattCapRaw = v;
                if (props[i] == 0U) g_BattStatusRaw = v;
            }
        } else {
            fail++;
        }
    }
    klog_str(&g_Log, "s23 done ok="); klog_u32(&g_Log, ok);
    klog_str(&g_Log, " fail="); klog_u32(&g_Log, fail); klog_nl(&g_Log);
    klog_flush(&g_Log, g_LogPath);
    return (ok > 0) ? 0 : -2322;
}

/* ------------------------------------------------------------------ */
/* M3: GENI I2C (SE4 0x990000 / SE7 0x99c000) + AW88261 probe          */
/* ------------------------------------------------------------------ */
#define PA_GCC_BASE             0x00100000ULL
#define SZ_GCC                  0x00080000U
#define PA_TLMM_BASE            0x0F100000ULL
#define SZ_TLMM                 0x00200000U

#define GCC_QUPV3_I2C_VOTE      0x52008U
#define GCC_VOTE_CORE_BIT       (1U << 8)
#define GCC_VOTE_AHB_BIT        (1U << 7)
#define GCC_VOTE_SE4_BIT        (1U << 14)
#define GCC_VOTE_SE7_BIT        (1U << 17)
#define GCC_SE4_HALT_REG        0x17074U
#define GCC_SE4_RCG_CMD_REG     0x17078U
#define GCC_SE7_HALT_REG        0x170C8U
#define GCC_SE7_RCG_CMD_REG     0x170CCU
#define GCC_QUPV3_CORE_HALT_REG 0x23004U
#define GCC_QUPV3_AHB_HALT_REG  0x23000U

#define PA_I2C_SE4_BASE         0x00990000ULL
#define PA_I2C_SE7_BASE         0x0099C000ULL
#define SZ_GENI_SE              0x00004000U
#define TLMM_CTL(p)             ((uint32_t)(p) * 0x1000U)
#define TLMM_MUX_MASK           (0x7U << 2)
#define TLMM_PULL_MASK          0x3U
#define TLMM_EGPIO_PRESENT      (1U << 11)
#define TLMM_EGPIO_EN           (1U << 12)

/* GENI SE register offsets (i2c-qcom-geni.c / tb710fu tb710audio) */
#define GENI_FORCE_DEFAULT_REG  0x020U
#define GENI_OUTPUT_CTRL        0x024U
#define GENI_CGC_CTRL           0x028U
#define SE_GENI_STATUS          0x040U
#define GENI_SER_M_CLK_CFG      0x048U
#define SE_GENI_CLK_SEL         0x07CU
#define SE_GENI_BYTE_GRAN       0x254U
#define SE_GENI_DMA_MODE_EN     0x258U
#define SE_GENI_TX_PACKING_CFG0 0x260U
#define SE_GENI_TX_PACKING_CFG1 0x264U
#define SE_I2C_TX_TRANS_LEN     0x26CU
#define SE_I2C_RX_TRANS_LEN     0x270U
#define SE_I2C_SCL_COUNTERS     0x278U
#define SE_GENI_RX_PACKING_CFG0 0x284U
#define SE_GENI_RX_PACKING_CFG1 0x288U
#define SE_GENI_M_CMD0          0x600U
#define SE_GENI_M_CMD_CTRL_REG  0x604U
#define SE_GENI_M_IRQ_STATUS    0x610U
#define SE_GENI_M_IRQ_CLEAR     0x618U
#define SE_GENI_S_IRQ_CLEAR     0x648U
#define SE_GENI_TX_FIFOn        0x700U
#define SE_GENI_RX_FIFOn        0x780U
#define SE_GENI_RX_FIFO_STATUS  0x804U
#define SE_GENI_TX_WATERMARK    0x80CU
#define SE_GENI_RX_WATERMARK    0x810U
#define SE_DMA_TX_IRQ_CLR       0xC44U
#define SE_DMA_RX_IRQ_CLR       0xD44U
#define SE_GSI_EVENT_EN         0xE18U
#define SE_IRQ_EN               0xE1CU
#define SE_DMA_GENERAL_CFG      0xE30U
#define M_GENI_CMD_ACTIVE       (1U << 0)
#define M_GENI_CMD_ABORT        (1U << 1)
#define M_CMD_DONE_EN           (1U << 0)
#define M_I2C_ERR_MASK          ((1U << 1) | (1U << 2) | (1U << 3) | (1U << 5) | \
                                 (1U << 9) | (1U << 10) | (1U << 12) | (1U << 13))
#define I2C_OP_WRITE            1U
#define I2C_OP_READ             2U
#define I2C_STOP_STRETCH        (1U << 2)
#define I2C_SLV_ADDR_SHFT       9U
#define PACKING_4X8_MSB_CFG0    0x0007F8FEU
#define PACKING_4X8_MSB_CFG1    0x000FFEFEU
#define I2C_100K_SER_M_CLK_CFG  ((7U << 4) | 1U)
#define I2C_100K_SCL_COUNTERS   ((10U << 20) | (11U << 10) | 26U)
#define AW88261_CHIP_ID         0x2113U

typedef struct { uint8_t bus; uint8_t addr7; uint8_t channel; } AW_AMP_MAP;
static const AW_AMP_MAP g_AwMap[6] = {
    { 4U, 0x34U, 0U }, { 7U, 0x34U, 1U },
    { 4U, 0x35U, 2U }, { 7U, 0x35U, 3U },
    { 4U, 0x37U, 6U }, { 7U, 0x37U, 5U },
};

static volatile uint8_t *g_M3Gcc = NULL;
static volatile uint8_t *g_M3Tlmm = NULL;
static volatile uint8_t *g_M3Se4 = NULL;
static volatile uint8_t *g_M3Se7 = NULL;
static uint32_t g_M3I2cInited = 0;
static uint32_t g_AwProbedMask = 0;
static uint32_t g_AwLastId = 0;
static void m3_free_host(void) {
    if (g_M3Se4) { MmUnmapIoSpace((PVOID)g_M3Se4, SZ_GENI_SE); g_M3Se4 = NULL; }
    if (g_M3Se7) { MmUnmapIoSpace((PVOID)g_M3Se7, SZ_GENI_SE); g_M3Se7 = NULL; }
    if (g_M3Tlmm) { MmUnmapIoSpace((PVOID)g_M3Tlmm, SZ_TLMM); g_M3Tlmm = NULL; }
    if (g_M3Gcc) { MmUnmapIoSpace((PVOID)g_M3Gcc, SZ_GCC); g_M3Gcc = NULL; }
    g_M3I2cInited = 0; g_AwProbedMask = 0; g_AwLastId = 0;
}

static BOOLEAN m3_poll_clear(const volatile uint8_t *b, uint32_t off, uint32_t mask, uint32_t expect, uint32_t tries) {
    for (uint32_t t = 0; t < tries; t++) {
        if ((rd32(b, off) & mask) == expect) return TRUE;
        KeStallExecutionProcessor(100U);
    }
    return FALSE;
}

static void m3_geni_enable_se(volatile uint8_t *gcc, volatile uint8_t *tlmm, uint32_t seBit, uint32_t haltReg,
                              uint32_t rcgReg, uint32_t pinSda, uint32_t pinScl, const char *tag) {
    uint32_t v = rd32(gcc, GCC_QUPV3_I2C_VOTE);
    wr32(gcc, GCC_QUPV3_I2C_VOTE, v | GCC_VOTE_CORE_BIT | GCC_VOTE_AHB_BIT | seBit);
    BOOLEAN ahb = m3_poll_clear(gcc, GCC_QUPV3_AHB_HALT_REG, 0x80000000U, 0U, 200U);
    BOOLEAN core = m3_poll_clear(gcc, GCC_QUPV3_CORE_HALT_REG, 0x80000000U, 0U, 200U);
    if (rd32(gcc, rcgReg) & 0x80000000U) {
        wr32(gcc, rcgReg + 4U, 0U);
        wr32(gcc, rcgReg, 1U);
        (void)m3_poll_clear(gcc, rcgReg, 1U, 0U, 100U);
    }
    BOOLEAN se = m3_poll_clear(gcc, haltReg, 0x80000000U, 0U, 200U);
    klog_str(&g_Log, tag); klog_str(&g_Log, " clk ahb="); klog_u32(&g_Log, ahb ? 1U : 0U);
    klog_str(&g_Log, " core="); klog_u32(&g_Log, core ? 1U : 0U);
    klog_str(&g_Log, " se="); klog_u32(&g_Log, se ? 1U : 0U);
    klog_str(&g_Log, " vote="); klog_hex32(&g_Log, rd32(gcc, GCC_QUPV3_I2C_VOTE));
    klog_nl(&g_Log);
    for (uint32_t i = 0; i < 2U; i++) {
        uint32_t pin = (i == 0U) ? pinSda : pinScl;
        uint32_t cfg = rd32(tlmm, TLMM_CTL(pin));
        cfg &= ~(TLMM_MUX_MASK | TLMM_PULL_MASK | (0x7U << 6));
        if (cfg & TLMM_EGPIO_PRESENT) cfg |= TLMM_EGPIO_EN;
        cfg |= (1U << 2) | TLMM_PULL_MASK | (2U << 6);
        wr32(tlmm, TLMM_CTL(pin), cfg);
        klog_str(&g_Log, tag); klog_str(&g_Log, " tlmm gpio"); klog_u32(&g_Log, pin);
        klog_str(&g_Log, " cfg="); klog_hex32(&g_Log, cfg); klog_nl(&g_Log);
    }
    KeStallExecutionProcessor(50U);
}

static void m3_geni_abort(volatile uint8_t *se) {
    wr32(se, SE_GENI_M_CMD_CTRL_REG, M_GENI_CMD_ABORT);
    (void)m3_poll_clear(se, SE_GENI_STATUS, M_GENI_CMD_ACTIVE, 0U, 100U);
    wr32(se, SE_GENI_M_IRQ_CLEAR, 0xFFFFFFFFU);
}

static void m3_geni_setup(volatile uint8_t *se) {
    wr32(se, SE_GSI_EVENT_EN, 0U);
    wr32(se, SE_IRQ_EN, 0U);
    wr32(se, SE_GENI_M_IRQ_CLEAR, 0xFFFFFFFFU);
    wr32(se, SE_GENI_S_IRQ_CLEAR, 0xFFFFFFFFU);
    wr32(se, SE_DMA_TX_IRQ_CLR, 0xFFFFFFFFU);
    wr32(se, SE_DMA_RX_IRQ_CLR, 0xFFFFFFFFU);
    wr32(se, GENI_CGC_CTRL, rd32(se, GENI_CGC_CTRL) | 0x7FU);
    wr32(se, SE_DMA_GENERAL_CFG, rd32(se, SE_DMA_GENERAL_CFG) | 0x0FU);
    wr32(se, GENI_OUTPUT_CTRL, 0x7FU);
    wr32(se, GENI_FORCE_DEFAULT_REG, 1U);
    wr32(se, SE_GENI_DMA_MODE_EN, 0U);
    for (uint32_t d = 0U; d < 16U; d++) {
        if ((rd32(se, SE_GENI_RX_FIFO_STATUS) & 0x01FFFFFFU) == 0U) break;
        (void)rd32(se, SE_GENI_RX_FIFOn);
    }
    wr32(se, SE_GENI_BYTE_GRAN, 0U);
    wr32(se, SE_GENI_TX_PACKING_CFG0, PACKING_4X8_MSB_CFG0);
    wr32(se, SE_GENI_TX_PACKING_CFG1, PACKING_4X8_MSB_CFG1);
    wr32(se, SE_GENI_RX_PACKING_CFG0, PACKING_4X8_MSB_CFG0);
    wr32(se, SE_GENI_RX_PACKING_CFG1, PACKING_4X8_MSB_CFG1);
    wr32(se, SE_GENI_CLK_SEL, 0U);
    wr32(se, GENI_SER_M_CLK_CFG, I2C_100K_SER_M_CLK_CFG);
    wr32(se, SE_I2C_SCL_COUNTERS, I2C_100K_SCL_COUNTERS);
    wr32(se, SE_GENI_TX_WATERMARK, 0U);
    wr32(se, SE_GENI_RX_WATERMARK, 1U);
}

static uint32_t m3_pack_bytes(const uint8_t *b, uint32_t n) {
    uint32_t w = 0U;
    for (uint32_t i = 0; i < n; i++) w |= (uint32_t)b[i] << (8U * i);
    return w;
}

static uint32_t m3_geni_write(volatile uint8_t *se, uint8_t addr7, const uint8_t *buf, uint32_t n) {
    if (rd32(se, SE_GENI_STATUS) & M_GENI_CMD_ACTIVE) m3_geni_abort(se);
    if (rd32(se, SE_GENI_STATUS) & M_GENI_CMD_ACTIVE) return 0xE0000002U;
    m3_geni_setup(se);
    uint32_t mp = ((uint32_t)(addr7 & 0x7FU) << I2C_SLV_ADDR_SHFT);
    wr32(se, SE_I2C_TX_TRANS_LEN, n);
    wr32(se, SE_GENI_M_CMD0, (I2C_OP_WRITE << 27) | mp);
    for (uint32_t off = 0; off < n; off += 4U) {
        uint32_t chunk = (n - off > 4U) ? 4U : (n - off);
        wr32(se, SE_GENI_TX_FIFOn, m3_pack_bytes(buf + off, chunk));
    }
    uint32_t st = 0U;
    for (uint32_t t = 0; t < 4000U; t++) {
        st = rd32(se, SE_GENI_M_IRQ_STATUS);
        if (st & (M_CMD_DONE_EN | M_I2C_ERR_MASK)) {
            wr32(se, SE_GENI_M_IRQ_CLEAR, st);
            if (st & M_I2C_ERR_MASK) { m3_geni_abort(se); return st; }
            return 0U;
        }
        KeStallExecutionProcessor(5U);
    }
    m3_geni_abort(se);
    return 0xE0000040U;
}

static uint32_t m3_geni_write_read(volatile uint8_t *se, uint8_t addr7, const uint8_t *tx, uint32_t txLen,
                                   uint8_t *rx, uint32_t rxLen) {
    if (rd32(se, SE_GENI_STATUS) & M_GENI_CMD_ACTIVE) m3_geni_abort(se);
    if (rd32(se, SE_GENI_STATUS) & M_GENI_CMD_ACTIVE) return 0xE0000002U;
    m3_geni_setup(se);
    uint32_t mp = ((uint32_t)(addr7 & 0x7FU) << I2C_SLV_ADDR_SHFT) | I2C_STOP_STRETCH;
    wr32(se, SE_I2C_TX_TRANS_LEN, txLen);
    wr32(se, SE_GENI_M_CMD0, (I2C_OP_WRITE << 27) | mp);
    wr32(se, SE_GENI_TX_FIFOn, m3_pack_bytes(tx, txLen));
    uint32_t st = 0U;
    BOOLEAN done = FALSE;
    for (uint32_t t = 0; t < 4000U; t++) {
        st = rd32(se, SE_GENI_M_IRQ_STATUS);
        if (st & (M_CMD_DONE_EN | M_I2C_ERR_MASK)) {
            wr32(se, SE_GENI_M_IRQ_CLEAR, st);
            done = TRUE;
            break;
        }
        KeStallExecutionProcessor(5U);
    }
    if (!done || (st & M_I2C_ERR_MASK)) { m3_geni_abort(se); return done ? st : 0xE0000010U; }
    mp = ((uint32_t)(addr7 & 0x7FU) << I2C_SLV_ADDR_SHFT);
    wr32(se, SE_I2C_RX_TRANS_LEN, rxLen);
    wr32(se, SE_GENI_M_CMD0, (I2C_OP_READ << 27) | mp);
    done = FALSE;
    for (uint32_t t = 0; t < 4000U; t++) {
        st = rd32(se, SE_GENI_M_IRQ_STATUS);
        if (st & (M_CMD_DONE_EN | M_I2C_ERR_MASK)) {
            wr32(se, SE_GENI_M_IRQ_CLEAR, st);
            done = TRUE;
            break;
        }
        KeStallExecutionProcessor(5U);
    }
    if (!done || (st & M_I2C_ERR_MASK)) { m3_geni_abort(se); return done ? st : 0xE0000020U; }
    if ((rd32(se, SE_GENI_RX_FIFO_STATUS) & 0x01FFFFFFU) == 0U) return 0xE0000030U;
    uint32_t rxw = rd32(se, SE_GENI_RX_FIFOn);
    for (uint32_t i = 0; i < rxLen; i++) rx[i] = (uint8_t)(rxw >> (8U * i));
    return 0U;
}

/* AW88261: 8-bit register address + 16-bit big-endian value. */
static uint32_t m3_aw_read(volatile uint8_t *se, uint8_t addr7, uint8_t reg, uint16_t *val) {
    uint8_t tx[1]; uint8_t rx[2];
    tx[0] = reg;
    uint32_t err = m3_geni_write_read(se, addr7, tx, 1U, rx, 2U);
    if (err) return err;
    *val = (uint16_t)(((uint16_t)rx[0] << 8) | rx[1]);
    return 0U;
}
static uint32_t m3_aw_write(volatile uint8_t *se, uint8_t addr7, uint8_t reg, uint16_t val) {
    uint8_t buf[3];
    buf[0] = reg; buf[1] = (uint8_t)(val >> 8); buf[2] = (uint8_t)val;
    return m3_geni_write(se, addr7, buf, 3U);
}

/* Stage 17: bring up both GENI I2C SEs (clocks + pins) and probe all 6 AW88261 (read reg 0x00). */
static int stage17_i2c_probe_aw(void) {
    if (!g_M3Gcc) g_M3Gcc = map_io(PA_GCC_BASE, SZ_GCC);
    if (!g_M3Tlmm) g_M3Tlmm = map_io(PA_TLMM_BASE, SZ_TLMM);
    if (!g_M3Se4) g_M3Se4 = map_io(PA_I2C_SE4_BASE, SZ_GENI_SE);
    if (!g_M3Se7) g_M3Se7 = map_io(PA_I2C_SE7_BASE, SZ_GENI_SE);
    if (!g_M3Gcc || !g_M3Tlmm || !g_M3Se4 || !g_M3Se7) return -1700;
    if (!g_M3I2cInited) {
        m3_geni_enable_se(g_M3Gcc, g_M3Tlmm, GCC_VOTE_SE4_BIT, GCC_SE4_HALT_REG, GCC_SE4_RCG_CMD_REG, 72U, 73U, "s17 se4");
        m3_geni_enable_se(g_M3Gcc, g_M3Tlmm, GCC_VOTE_SE7_BIT, GCC_SE7_HALT_REG, GCC_SE7_RCG_CMD_REG, 78U, 79U, "s17 se7");
        g_M3I2cInited = 1;
        ckpt("s17_i2c_clk_ready", 0, 0);
    }
    g_AwProbedMask = 0; g_AwLastId = 0;
    for (uint32_t i = 0; i < 6U; i++) {
        volatile uint8_t *se = (g_AwMap[i].bus == 4U) ? g_M3Se4 : g_M3Se7;
        uint16_t id = 0U;
        uint32_t err = m3_aw_read(se, g_AwMap[i].addr7, 0x00U, &id);
        klog_str(&g_Log, "s17 aw["); klog_u32(&g_Log, i);
        klog_str(&g_Log, "] bus="); klog_u32(&g_Log, g_AwMap[i].bus);
        klog_str(&g_Log, " addr=0x"); klog_hex8(&g_Log, g_AwMap[i].addr7);
        klog_str(&g_Log, " ch="); klog_u32(&g_Log, g_AwMap[i].channel);
        klog_str(&g_Log, " id=0x"); klog_hex8(&g_Log, (uint8_t)(id >> 8)); klog_hex8(&g_Log, (uint8_t)id);
        klog_str(&g_Log, " err="); klog_hex32(&g_Log, err);
        klog_nl(&g_Log);
        if (err == 0U && id == AW88261_CHIP_ID) g_AwProbedMask |= (1U << i);
        g_AwLastId = id;
    }
    klog_str(&g_Log, "s17 probed mask="); klog_hex32(&g_Log, g_AwProbedMask); klog_nl(&g_Log);
    klog_flush(&g_Log, g_LogPath);
    return (g_AwProbedMask == 0x3FU) ? 0 : -1701;
}

/* ================================================================== */
/* M3 part 2: GPR bulk commands, AW88261 init, APPS-SMMU, PRM clocks,  */
/* AudioReach graph (pull-mode) and a 1 kHz test tone                  */
/* ================================================================== */
#include "aw88261_acf_table.h"

#define M3_APM_IID              0x00000001U
#define M3_PRM_IID              0x00000002U
#define M3_CLIENT_PORT          0x00002000U

#define M3_APM_CMD_GRAPH_OPEN           0x01001000U
#define M3_APM_CMD_GRAPH_PREPARE        0x01001001U
#define M3_APM_CMD_GRAPH_START          0x01001002U
#define M3_APM_CMD_GRAPH_STOP           0x01001003U
#define M3_APM_CMD_GRAPH_CLOSE          0x01001004U
#define M3_APM_CMD_SET_CFG              0x01001006U
#define M3_APM_CMD_SHARED_MEM_MAP       0x0100100CU
#define M3_APM_CMD_RSP_SHARED_MEM_MAP   0x02001001U
#define M3_APM_CMD_SHARED_MEM_UNMAP     0x0100100DU
#define M3_PRM_CMD_REQUEST_HW_RSC       0x0100100FU
#define M3_PRM_CMD_RELEASE_HW_RSC       0x01001010U

#define M3_PARAM_RSC_LPASS_CORE         0x0800102BU
#define M3_PARAM_RSC_HW_CORE            0x08001032U
#define M3_PARAM_RSC_AUDIO_HW_CLK       0x0800102CU

#define M3_PARAM_CONTAINER_CONFIG       0x08001000U
#define M3_PARAM_SUB_GRAPH_CONFIG       0x08001001U
#define M3_PARAM_MODULE_LIST            0x08001002U
#define M3_PARAM_MODULE_PROP            0x08001003U
#define M3_PARAM_MODULE_CONN            0x08001004U
#define M3_PARAM_SUB_GRAPH_LIST         0x08001005U
#define M3_PARAM_PCM_OUTPUT_FORMAT      0x08001008U
#define M3_PARAM_SH_MEM_PULL_PUSH_CFG   0x0800100AU
#define M3_PARAM_MEDIA_FORMAT           0x0800100CU
#define M3_SG_PROP_PERF_MODE            0x0800100EU
#define M3_SG_PROP_DIRECTION            0x0800100FU
#define M3_SG_PROP_SCENARIO_ID          0x08001010U
#define M3_CONT_PROP_CAP_LIST           0x08001011U
#define M3_CONT_PROP_GRAPH_POS          0x08001012U
#define M3_CONT_PROP_STACK_SIZE         0x08001013U
#define M3_CONT_PROP_PROC_DOMAIN        0x08001014U
#define M3_MOD_PROP_PORT_INFO           0x08001015U
#define M3_PARAM_HW_EP_MF_CFG           0x08001017U
#define M3_PARAM_HW_EP_FS_FACTOR        0x08001018U
#define M3_PARAM_TDM_INTF_CFG           0x0800101BU
#define M3_PARAM_MFC_OUTPUT_FORMAT      0x08001024U

#define M3_APM_CONTAINER_TYPE_ID_GC     0x0B001001U
#define M3_MODULE_ID_WR_SHARED_MEM_EP   0x07001000U
#define M3_MODULE_ID_PCM_CNV            0x07001003U
#define M3_MODULE_ID_PCM_DEC            0x07001005U
#define M3_MODULE_ID_SH_MEM_PULL_MODE   0x07001006U
#define M3_MODULE_ID_TDM_SINK           0x0700100EU
#define M3_MODULE_ID_MFC                0x07001015U
#define M3_DATA_FORMAT_FIXED_POINT      1U
#define M3_MEDIA_FMT_ID_PCM             0x09001000U

#define M3_SG_DEV_ID                    0x00004002U
#define M3_CONT_DEV_ID                  0x00005002U
#define M3_MIID_WR_SHMEM                0x00006001U
#define M3_MIID_PCM_DEC                 0x00006002U
#define M3_MIID_PCM_CNV                 0x00006003U
#define M3_MIID_MFC                     0x00006004U
#define M3_MIID_TDM_SINK                0x00006010U

#define M3_TDM_LPAIF_TYPE               0U
#define M3_TDM_INTF_IDX                 1U
#define M3_TDM_SYNC_SRC                 1U
#define M3_TDM_SLOT_MASK                0x6FU   /* slots 0,1,2,3,5,6 (slot 4 unused) */
#define M3_TDM_SLOTS_PER_FRAME          8U
#define M3_TDM_SLOT_WIDTH               32U
#define M3_TDM_EP_BITS                  32U
#define M3_TDM_EP_CHANNELS              6U
#define M3_TDM_CLK_ID                   0x102U
#define M3_TDM_CLK_HZ                   12288000U
#define M3_LPASS_CORE_ID                1U

#define M3_SAMPLE_RATE                  48000U
#define M3_RING_SIZE                    49152U
#define M3_POS_SIZE                     4096U
#define M3_PA_APPS_SMMU                 0x15000000ULL
#define M3_SZ_APPS_SMMU                 0x00100000U
#define M3_DEFAULT_MSW                  0x0BU

typedef struct {
    volatile uint32_t FrameCounter;
    volatile uint32_t Index;
    volatile uint32_t TimestampUsLo;
    volatile uint32_t TimestampUsHi;
} M3_POS_BUF;

static uint8_t g_M3TxPkt[24U + 1024U];
static uint8_t g_M3RxPay[64];

static volatile uint8_t *g_M3Smmu = NULL;
static uint32_t g_M3SmmuActive = 0U;
static uint32_t g_M3SmmuPgSize = 0U, g_M3SmmuCbBase = 0U, g_M3SmmuCbIdx = 0U;
static uint32_t g_M3SmmuS0 = 0U, g_M3SmmuS1 = 0U;
static uint32_t g_M3SmmuOrigS2cr0 = 0U, g_M3SmmuOrigS2cr1 = 0U;
static const uint32_t g_M3SmmuSid[2] = { 0x100BU, 0x1061U };
static const uint32_t g_M3SmmuMsk[2] = { 0U, 0U };

static uint8_t *g_M3RingVa = NULL;
static uint64_t g_M3RingPa = 0ULL;
static uint8_t *g_M3PosVa = NULL;
static uint64_t g_M3PosPa = 0ULL;

static uint32_t g_M3MemHandle = 0U, g_M3PosMemHandle = 0U;
static uint32_t g_M3GraphOpened = 0U, g_M3GraphPrepared = 0U, g_M3GraphStarted = 0U;
static uint32_t g_M3ClocksOn = 0U, g_M3CoreVoted = 0U;
static uint32_t g_M3Msw = M3_DEFAULT_MSW;

/* AW88261 register bits (same family layout as AW88461 used by tb710audio) */
#define AW_REG_ID        0x00U
#define AW_REG_SYSST     0x01U
#define AW_REG_SYSINTM   0x03U
#define AW_REG_SYSCTRL   0x04U
#define AW_REG_SYSCTRL2  0x05U
#define AW_REG_NGCTRL3   0x5EU
#define AW_SOFT_RESET    0x55AAU
#define AW_PWDN          (1U << 0)
#define AW_AMPPD         (1U << 1)
#define AW_HMUTE         (1U << 8)
#define AW_TXEN          (1U << 13)
#define AW_ULS_HMUTE     (1U << 14)
#define AW_VOLUME        0x3FFU
#define AW_PLL_LOCK      ((1U << 4) | (1U << 0))
#define AW_BOOST_READY   (1U << 9)
#define AW_SWITCHING     (1U << 8)
#define AW_FAULTS        ((1U << 14) | (1U << 11) | (1U << 5) | (1U << 3) | (1U << 1))
#define AW_NOISE_GATE    (1U << 0)

static uint16_t g_AwTxEn[6];
static uint16_t g_AwVol[6];
static uint16_t g_AwAttenNow[6];
static uint16_t g_AwReg08Full[6];
static uint32_t g_AwReadyMask = 0U;

/* 1 kHz sine, 48 frames per period, 32-bit signed, amplitude 0x08000000 (-24 dBFS) */
static const int32_t g_M3Sin48[48] = {
    0, 17518929, 34738104, 51362901, 67108864, 81706576,
    94906266, 106482083, 116235962, 124001012, 129644370, 133069477,
    134217728, 133069477, 129644370, 124001012, 116235962, 106482083,
    94906266, 81706576, 67108864, 51362901, 34738104, 17518929,
    0, -17518929, -34738104, -51362901, -67108864, -81706576,
    -94906266, -106482083, -116235962, -124001012, -129644370, -133069477,
    -134217728, -133069477, -129644370, -124001012, -116235962, -106482083,
    -94906266, -81706576, -67108864, -51362901, -34738104, -17518929
};

static uint32_t m3_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static uint32_t m3_put32(uint8_t *p, uint32_t off, uint32_t v) { put32le(p + off, v); return off + 4U; }
static uint32_t m3_put16(uint8_t *p, uint32_t off, uint16_t v) {
    p[off] = (uint8_t)v; p[off + 1U] = (uint8_t)(v >> 8); return off + 2U;
}
static uint32_t m3_putprop(uint8_t *p, uint32_t off, uint32_t id, uint32_t val) {
    off = m3_put32(p, off, id); off = m3_put32(p, off, 4U); return m3_put32(p, off, val);
}

static uint32_t g_GprMaxPoll = 3000U;
/* one GPR request/response round-trip (token matched), payload up to 1024 B */
static int m3_gpr_raw(uint32_t dstPort, uint32_t srcPort, uint32_t opcode, const uint8_t *pay, uint32_t plen,
                      uint32_t *outRspOp, uint32_t *outStatus, uint8_t *outPay, uint32_t *outPayLen) {
    if (!g_GlinkInited || !g_GlinkAdsp || !g_GlinkAdsp->up) return -2200;
    if (plen > 1024U) return -2201;
    uint32_t total = GPR_HDR_LEN + plen;
    for (uint32_t i = 0; i < total; i++) g_M3TxPkt[i] = 0U;
    put32le(g_M3TxPkt + 0U, (6U << 4) | ((total & 0xFFFFFFU) << 8));
    g_M3TxPkt[4] = 2U;
    g_M3TxPkt[5] = 3U;
    put32le(g_M3TxPkt + 8U, srcPort);
    put32le(g_M3TxPkt + 12U, dstPort);
    uint32_t tok = g_GprNextToken++;
    put32le(g_M3TxPkt + 16U, tok);
    put32le(g_M3TxPkt + 20U, opcode);
    for (uint32_t i = 0; i < plen; i++) g_M3TxPkt[24U + i] = pay[i];

    int sr = QcomGlinkAgain;
    for (uint32_t t = 0; t < 300U; t++) {
        sr = qcom_glink_send(&g_Glink, g_GlinkAdsp, g_M3TxPkt, total);
        if (sr == QcomGlinkOk) break;
        if (sr != QcomGlinkAgain) return -2202;
        (void)qcom_glink_poll(&g_Glink);
        sleep_ms(1U);
    }
    if (sr != QcomGlinkOk) return -2203;

    uint32_t seq0 = g_GprPaySeq;
    for (uint32_t t = 0; t < g_GprMaxPoll; t++) {
        int n = qcom_glink_poll(&g_Glink);
        if (n < 0) return -2204;
        if (g_GprPaySeq != seq0) {
            seq0 = g_GprPaySeq;
            if (g_GprPayToken == tok) {
                uint32_t rop = g_GprPayOpcode, rlen = g_GprPayLen;
                uint32_t st = 0U;
                if (rop == GPR_IBASIC_RSP_RESULT) st = (rlen >= 8U) ? m3_le32(g_GprPay + 4U) : 0xFFFFFFFFU;
                else if (rop == M3_APM_CMD_RSP_SHARED_MEM_MAP) st = 0U;
                else if (rlen >= 8U && m3_le32(g_GprPay) >= 0x08000000U) st = m3_le32(g_GprPay + 4U);
                else if (rlen >= 4U) st = m3_le32(g_GprPay);
                if (outRspOp) *outRspOp = rop;
                if (outStatus) *outStatus = st;
                if (outPayLen) *outPayLen = rlen;
                if (outPay) {
                    uint32_t c = rlen > 32U ? 32U : rlen;
                    for (uint32_t i = 0; i < c; i++) outPay[i] = g_GprPay[i];
                }
                return 0;
            }
            continue;
        }
        if (n == 0) sleep_ms(1U);
    }
    return -2205;
}

static int m3_gpr_cmd(const char *tag, uint32_t dstPort, uint32_t srcPort, uint32_t opcode,
                      const uint8_t *pay, uint32_t plen, uint32_t *outStatus, uint8_t *outPay, uint32_t *outPayLen) {
    uint32_t rop = 0U, st = 0xFFFFFFFFU, rlen = 0U;
    uint8_t rp[32];
    for (uint32_t i = 0; i < 32U; i++) rp[i] = 0U;
    int rc = m3_gpr_raw(dstPort, srcPort, opcode, pay, plen, &rop, &st, rp, &rlen);
    klog_str(&g_Log, tag);
    klog_str(&g_Log, " op="); klog_hex32(&g_Log, opcode);
    klog_str(&g_Log, " rc="); klog_i32(&g_Log, rc);
    if (rc == 0) {
        klog_str(&g_Log, " rsp="); klog_hex32(&g_Log, rop);
        klog_str(&g_Log, " st="); klog_hex32(&g_Log, st);
        klog_str(&g_Log, " len="); klog_u32(&g_Log, rlen);
        klog_str(&g_Log, " p0="); klog_hex32(&g_Log, m3_le32(rp));
        klog_str(&g_Log, " p1="); klog_hex32(&g_Log, m3_le32(rp + 4U));
        klog_str(&g_Log, " p2="); klog_hex32(&g_Log, m3_le32(rp + 8U));
    }
    klog_nl(&g_Log);
    if (outStatus) *outStatus = st;
    if (rc == 0 && outPay && outPayLen) {
        uint32_t c = rlen > 32U ? 32U : rlen;
        for (uint32_t i = 0; i < c; i++) outPay[i] = rp[i];
        *outPayLen = rlen;
    }
    if (rc != 0) return rc;
    return (st == 0U) ? 0 : -2210;
}

/* ---------------- AW88261 helpers ---------------- */
static volatile uint8_t *m3_aw_se(uint32_t i) { return (g_AwMap[i].bus == 4U) ? g_M3Se4 : g_M3Se7; }

static uint32_t m3_aw_update_bits(volatile uint8_t *se, uint8_t addr7, uint8_t reg, uint16_t mask, uint16_t val) {
    uint16_t cur = 0U;
    uint32_t err = m3_aw_read(se, addr7, reg, &cur);
    if (err) return err;
    return m3_aw_write(se, addr7, reg, (uint16_t)((cur & ~mask) | (val & mask)));
}

static void m3_aw_force_safe_off(uint32_t i) {
    (void)m3_aw_update_bits(m3_aw_se(i), g_AwMap[i].addr7, AW_REG_SYSCTRL,
        (uint16_t)(AW_HMUTE | AW_ULS_HMUTE | AW_TXEN | AW_AMPPD | AW_PWDN),
        (uint16_t)(AW_HMUTE | AW_ULS_HMUTE | AW_AMPPD | AW_PWDN));
}

static uint32_t m3_aw_fade_step(uint32_t i, uint32_t from, uint32_t to, uint32_t step, uint32_t delayUs) {
    volatile uint8_t *se = m3_aw_se(i);
    uint8_t a = g_AwMap[i].addr7;
    uint32_t cur = from;
    uint32_t err = 0U;
    while (cur != to && err == 0U) {
        err = m3_aw_update_bits(se, a, AW_REG_SYSCTRL2, AW_VOLUME, (uint16_t)cur);
        if (err) break;
        KeStallExecutionProcessor(delayUs);
        if (cur < to) cur = (cur + step < to) ? (cur + step) : to;
        else          cur = (cur > to + step) ? (cur - step) : to;
    }
    if (err == 0U) err = m3_aw_update_bits(se, a, AW_REG_SYSCTRL2, AW_VOLUME, (uint16_t)to);
    g_AwAttenNow[i] = (uint16_t)to;
    return err;
}

static uint32_t m3_aw_fade(uint32_t i, uint32_t from, uint32_t to, uint32_t delayUs) {
    return m3_aw_fade_step(i, from, to, 64U, delayUs);
}

/* Fade all amps in upMask down to AW_VOLUME (max attenuation = silence) in interleaved
 * small steps so all channels drop together. Returns OR of I2C errors. */
static uint32_t m3_aw_fade_all_down(uint32_t upMask, uint32_t step, uint32_t delayUs) {
    uint32_t cur[6];
    uint32_t err = 0U;
    for (uint32_t i = 0; i < 6U; i++) cur[i] = g_AwAttenNow[i];
    for (uint32_t k = 0; k < 256U; k++) {
        uint32_t any = 0U;
        for (uint32_t i = 0; i < 6U; i++) {
            if (!(upMask & (1U << i))) continue;
            if (cur[i] < AW_VOLUME) {
                cur[i] = (cur[i] + step < AW_VOLUME) ? (cur[i] + step) : AW_VOLUME;
                any = 1U;
                uint32_t e = m3_aw_update_bits(m3_aw_se(i), g_AwMap[i].addr7, AW_REG_SYSCTRL2, AW_VOLUME, (uint16_t)cur[i]);
                if (e != 0U) err |= e;
            }
        }
        if (!any) break;
        KeStallExecutionProcessor(delayUs);
    }
    for (uint32_t i = 0; i < 6U; i++) {
        if (!(upMask & (1U << i))) continue;
        g_AwAttenNow[i] = AW_VOLUME;
        if (cur[i] != AW_VOLUME) {
            uint32_t e = m3_aw_update_bits(m3_aw_se(i), g_AwMap[i].addr7, AW_REG_SYSCTRL2, AW_VOLUME, (uint16_t)AW_VOLUME);
            if (e != 0U) err |= e;
        }
    }
    return err;
}

/* Stage 18: soft reset + ACF music table on all 6 AW88261; amps stay in PWDN/HMUTE (silent). */
static int stage18_aw_init(void) {
    if (g_AwProbedMask != 0x3FU) return -1800;
    if (!g_M3Se4 || !g_M3Se7) return -1801;
    const uint16_t sysIdle = (uint16_t)(0x3250U | AW_PWDN | AW_AMPPD | AW_HMUTE | AW_ULS_HMUTE);
    uint32_t okMask = 0U;
    for (uint32_t i = 0; i < 6U; i++) {
        volatile uint8_t *se = m3_aw_se(i);
        uint8_t a = g_AwMap[i].addr7;
        uint32_t err = m3_aw_write(se, a, AW_REG_ID, AW_SOFT_RESET);
        if (err == 0U) {
            sleep_ms(2U);
            /* PID 0x2113 sequence: reg 0x73 = 0x1D40 mandatory after soft reset */
            err = m3_aw_write(se, a, 0x73U, 0x1D40U);
            sleep_ms(3U);
        }
        /* Capture ACF per-amp defaults (do NOT overwrite reg05 volume with 0x3FF) */
        uint16_t r5 = 0x14U, r6 = 0U, r7 = 0U, r8 = 0U, r61 = 0U;
        for (uint32_t j = 0; j < AW_ACF_PAIRS; j++) {
            uint8_t reg = (uint8_t)g_AwAcfTbl[i][j][0];
            uint16_t val = g_AwAcfTbl[i][j][1];
            if (reg == 0x05U) r5 = val;
            else if (reg == 0x06U) r6 = val;
            else if (reg == 0x07U) r7 = val;
            else if (reg == 0x08U) r8 = val;
            else if (reg == 0x61U) r61 = val;
        }
        g_AwVol[i] = r5;
        g_AwTxEn[i] = 0x2000U;
        g_AwReg08Full[i] = r8;
        if (err == 0U) err = m3_aw_write(se, a, AW_REG_SYSCTRL, sysIdle);
        /* UniXNU order: reg05, 06, 07, 08(bit6 cleared while idle), 61, then common regs */
        if (err == 0U) err = m3_aw_write(se, a, 0x05U, r5);
        if (err == 0U) err = m3_aw_write(se, a, 0x06U, r6);
        if (err == 0U) err = m3_aw_write(se, a, 0x07U, r7);
        if (err == 0U) err = m3_aw_write(se, a, 0x08U, (uint16_t)(r8 & ~0x0040U));
        if (err == 0U) err = m3_aw_write(se, a, 0x61U, r61);
        for (uint32_t j = 0; j < AW_ACF_PAIRS && err == 0U; j++) {
            uint8_t reg = (uint8_t)g_AwAcfTbl[i][j][0];
            if (reg == 0x00U || reg == 0x04U || reg == 0x05U || reg == 0x06U ||
                reg == 0x07U || reg == 0x08U || reg == 0x61U) continue;
            uint16_t val = g_AwAcfTbl[i][j][1];
            if (reg == AW_REG_SYSINTM || reg == 0x03U) val = 0xFFFFU;
            err = m3_aw_write(se, a, reg, val);
        }
        uint16_t c1 = 0U, c2 = 0U, c3 = 0U;
        uint32_t rerr = m3_aw_read(se, a, 0x06U, &c1);
        rerr |= m3_aw_read(se, a, 0x07U, &c2);
        rerr |= m3_aw_read(se, a, 0x08U, &c3);
        klog_str(&g_Log, "s18u aw["); klog_u32(&g_Log, i);
        klog_str(&g_Log, "] err="); klog_hex32(&g_Log, err);
        klog_str(&g_Log, " rerr="); klog_hex32(&g_Log, rerr);
        klog_str(&g_Log, " r5="); klog_hex32(&g_Log, r5);
        klog_str(&g_Log, " 06="); klog_hex32(&g_Log, c1);
        klog_str(&g_Log, " 07="); klog_hex32(&g_Log, c2);
        klog_str(&g_Log, " 08="); klog_hex32(&g_Log, c3);
        klog_nl(&g_Log);
        if (err == 0U && rerr == 0U) okMask |= (1U << i);
    }
    klog_str(&g_Log, "s18u ready mask="); klog_hex32(&g_Log, okMask); klog_nl(&g_Log);
    klog_flush(&g_Log, g_LogPath);
    g_AwReadyMask = okMask;
    return (okMask == 0x3FU) ? 0 : -1802;
}

/* Stage 19: allocate the pull-mode ring + position buffers and set up the APPS-SMMU identity CB. */
static void m3_smmu_clear(void) {
    if (g_M3Smmu && g_M3SmmuActive) {
        wr32(g_M3Smmu, 0x0800U + 4U * g_M3SmmuS0, 0U);
        wr32(g_M3Smmu, 0x0800U + 4U * g_M3SmmuS1, 0U);
        wr32(g_M3Smmu, 0x0C00U + 4U * g_M3SmmuS0, g_M3SmmuOrigS2cr0);
        wr32(g_M3Smmu, 0x0C00U + 4U * g_M3SmmuS1, g_M3SmmuOrigS2cr1);
        uint32_t cbOff = g_M3SmmuCbBase + g_M3SmmuCbIdx * g_M3SmmuPgSize;
        wr32(g_M3Smmu, cbOff + 0x000U, 0U);
        wr32(g_M3Smmu, 0x070U, 0U);
        for (uint32_t t = 0; t < 100U; t++) { if ((rd32(g_M3Smmu, 0x074U) & 1U) == 0U) break; KeStallExecutionProcessor(10U); }
        g_M3SmmuActive = 0U;
        klog_str(&g_Log, "smmu cleared\n");
        klog_flush(&g_Log, g_LogPath);
    }
}

static void m3_free_bufs(void) {
    if (g_M3RingVa) { MmFreeContiguousMemory(g_M3RingVa); g_M3RingVa = NULL; g_M3RingPa = 0ULL; }
    if (g_M3PosVa) { MmFreeContiguousMemory(g_M3PosVa); g_M3PosVa = NULL; g_M3PosPa = 0ULL; }
}

static void m3b_free_host(void) {
    m3_smmu_clear();
    if (g_M3Smmu) { MmUnmapIoSpace((PVOID)g_M3Smmu, M3_SZ_APPS_SMMU); g_M3Smmu = NULL; }
    m3_free_bufs();
    g_M3GraphOpened = 0U; g_M3GraphPrepared = 0U; g_M3GraphStarted = 0U;
    g_M3MemHandle = 0U; g_M3PosMemHandle = 0U; g_M3ClocksOn = 0U; g_M3CoreVoted = 0U;
}

static int stage19_m3_alloc_smmu(uint32_t arg) {
    if (arg != 0U) g_M3Msw = arg;
    PHYSICAL_ADDRESS lo, hi, bnd;
    lo.QuadPart = 0LL; hi.QuadPart = 0xFFFFFFFFLL; bnd.QuadPart = 0LL;
    if (!g_M3RingVa) {
        g_M3RingVa = (uint8_t *)MmAllocateContiguousMemorySpecifyCache(M3_RING_SIZE, lo, hi, bnd, MmNonCached);
        if (!g_M3RingVa) return -1901;
        for (uint32_t i = 0; i < M3_RING_SIZE; i++) g_M3RingVa[i] = 0U;
        g_M3RingPa = (uint64_t)MmGetPhysicalAddress(g_M3RingVa).QuadPart;
    }
    if (!g_M3PosVa) {
        g_M3PosVa = (uint8_t *)MmAllocateContiguousMemorySpecifyCache(M3_POS_SIZE, lo, hi, bnd, MmNonCached);
        if (!g_M3PosVa) return -1902;
        for (uint32_t i = 0; i < M3_POS_SIZE; i++) g_M3PosVa[i] = 0U;
        g_M3PosPa = (uint64_t)MmGetPhysicalAddress(g_M3PosVa).QuadPart;
    }
    klog_str(&g_Log, "s19 ring pa="); klog_hex32(&g_Log, (uint32_t)(g_M3RingPa >> 32)); klog_char(&g_Log, '_'); klog_hex32(&g_Log, (uint32_t)g_M3RingPa);
    klog_str(&g_Log, " size="); klog_u32(&g_Log, M3_RING_SIZE);
    klog_str(&g_Log, " pos pa="); klog_hex32(&g_Log, (uint32_t)(g_M3PosPa >> 32)); klog_char(&g_Log, '_'); klog_hex32(&g_Log, (uint32_t)g_M3PosPa);
    klog_str(&g_Log, " msw=0x"); klog_hex32(&g_Log, g_M3Msw); klog_nl(&g_Log);

    if (g_M3SmmuActive) { klog_flush(&g_Log, g_LogPath); return 0; }
    if (!g_M3Smmu) g_M3Smmu = map_io(M3_PA_APPS_SMMU, M3_SZ_APPS_SMMU);
    if (!g_M3Smmu) return -1903;
    volatile uint8_t *sms = g_M3Smmu;

    uint32_t sidr0 = rd32(sms, 0x020U);
    uint32_t sidr1 = rd32(sms, 0x024U);
    klog_str(&g_Log, "s19 smmu SIDR0="); klog_hex32(&g_Log, sidr0);
    klog_str(&g_Log, " SIDR1="); klog_hex32(&g_Log, sidr1); klog_nl(&g_Log);
    if (sidr0 == 0U || sidr0 == 0xFFFFFFFFU) return -1904;
    uint32_t pgSize = (sidr1 & (1U << 31)) ? 0x10000U : 0x1000U;
    uint32_t numPage = 1U << (((sidr1 >> 28) & 7U) + 1U);
    uint32_t numCb = sidr1 & 0xFFU;
    uint32_t numSmr = sidr0 & 0xFFU;
    if (numSmr > 128U) numSmr = 128U;
    uint32_t cbBase = numPage * pgSize;
    if (cbBase + pgSize > M3_SZ_APPS_SMMU || numCb < 10U) return -1905;

    uint32_t cbUsedMask[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
    uint32_t s0 = 0xFFFFFFFFU, s1 = 0xFFFFFFFFU;
    for (uint32_t i = 0; i < numSmr; i++) {
        uint32_t smr = rd32(sms, 0x0800U + 4U * i);
        uint32_t s2cr = rd32(sms, 0x0C00U + 4U * i);
        if (smr & 0x80000000U) {
            uint32_t id = smr & 0x7FFFU;
            uint32_t mask = (smr >> 16) & 0x7FFFU;
            for (uint32_t s = 0; s < 2U; s++) {
                if (((g_M3SmmuSid[s] ^ id) & ~(mask | g_M3SmmuMsk[s])) == 0U) {
                    klog_str(&g_Log, "s19 smmu SID "); klog_hex32(&g_Log, g_M3SmmuSid[s]);
                    klog_str(&g_Log, " already mapped SMR["); klog_u32(&g_Log, i);
                    klog_str(&g_Log, "] id="); klog_hex32(&g_Log, id);
                    klog_str(&g_Log, " mask="); klog_hex32(&g_Log, mask); klog_nl(&g_Log);
                    klog_flush(&g_Log, g_LogPath);
                    return -1906;
                }
            }
            if (((s2cr >> 16) & 3U) == 0U) {
                uint32_t cb = s2cr & 0xFFU;
                cbUsedMask[cb >> 5] |= (1U << (cb & 31U));
            }
        } else if (smr == 0U && s2cr == 0x00020000U) {
            if (s0 == 0xFFFFFFFFU) s0 = i;
            else if (s1 == 0xFFFFFFFFU) s1 = i;
        }
    }
    if (s0 == 0xFFFFFFFFU || s1 == 0xFFFFFFFFU) {
        klog_str(&g_Log, "s19 no free SMR pair s0="); klog_u32(&g_Log, s0);
        klog_str(&g_Log, " s1="); klog_u32(&g_Log, s1); klog_nl(&g_Log);
        klog_flush(&g_Log, g_LogPath);
        return -1907;
    }
    uint32_t cbIdx = 0xFFFFFFFFU;
    for (int32_t c = (int32_t)numCb - 2; c >= 8; c--) {
        uint32_t uc = (uint32_t)c;
        if (cbBase + (uc + 1U) * pgSize > M3_SZ_APPS_SMMU) continue;
        if (cbUsedMask[uc >> 5] & (1U << (uc & 31U))) continue;
        uint32_t sctlr = rd32(sms, cbBase + uc * pgSize + 0x00U);
        uint32_t fsr = rd32(sms, cbBase + uc * pgSize + 0x58U);
        uint32_t cbar = rd32(sms, pgSize + 4U * uc);
        uint32_t cba2r = rd32(sms, pgSize + 0x800U + 4U * uc);
        if ((sctlr & 0x61U) == 0U && (fsr & ~0x400U) == 0U &&
            ((cbar == 0U && cba2r == 0U) || (cbar == 0x0001F300U && cba2r == 1U))) {
            cbIdx = uc;
            break;
        }
    }
    if (cbIdx == 0xFFFFFFFFU) {
        klog_str(&g_Log, "s19 no free identity CB\n");
        klog_flush(&g_Log, g_LogPath);
        return -1908;
    }

    uint32_t cbOff = cbBase + cbIdx * pgSize;
    g_M3SmmuPgSize = pgSize; g_M3SmmuCbBase = cbBase; g_M3SmmuCbIdx = cbIdx;
    g_M3SmmuS0 = s0; g_M3SmmuS1 = s1;

    wr32(sms, cbOff + 0x000U, 0U);
    wr32(sms, pgSize + 0x800U + 4U * cbIdx, 0x00000001U);
    wr32(sms, pgSize + 0x000U + 4U * cbIdx, 0x0001F300U);
    wr32(sms, cbOff + 0x010U, 0x00000060U);
    wr32(sms, cbOff + 0x020U, 0U); wr32(sms, cbOff + 0x024U, 0U);
    wr32(sms, cbOff + 0x028U, 0U); wr32(sms, cbOff + 0x02CU, 0U);
    wr32(sms, cbOff + 0x030U, 0x80A000A0U);
    wr32(sms, cbOff + 0x034U, 0U); wr32(sms, cbOff + 0x038U, 0U); wr32(sms, cbOff + 0x03CU, 0U);
    wr32(sms, cbOff + 0x000U, 0x0A5F00E0U);

    g_M3SmmuOrigS2cr0 = rd32(sms, 0x0C00U + 4U * s0);
    g_M3SmmuOrigS2cr1 = rd32(sms, 0x0C00U + 4U * s1);
    for (uint32_t s = 0; s < 2U; s++) {
        uint32_t smrIdx = (s == 0U) ? s0 : s1;
        uint32_t smrVal = 0x80000000U | (g_M3SmmuMsk[s] << 16) | g_M3SmmuSid[s];
        wr32(sms, 0x0C00U + 4U * smrIdx, cbIdx);
        wr32(sms, 0x0800U + 4U * smrIdx, smrVal);
        klog_str(&g_Log, "s19 smmu map SID "); klog_hex32(&g_Log, g_M3SmmuSid[s]);
        klog_str(&g_Log, " SMR["); klog_u32(&g_Log, smrIdx);
        klog_str(&g_Log, "] smr="); klog_hex32(&g_Log, smrVal);
        klog_str(&g_Log, " cb="); klog_u32(&g_Log, cbIdx); klog_nl(&g_Log);
    }
    wr32(sms, 0x070U, 0U);
    for (uint32_t t = 0; t < 100U; t++) { if ((rd32(sms, 0x074U) & 1U) == 0U) break; KeStallExecutionProcessor(10U); }
    g_M3SmmuActive = 1U;
    klog_str(&g_Log, "s19 smmu identity CB["); klog_u32(&g_Log, cbIdx);
    klog_str(&g_Log, "] off="); klog_hex32(&g_Log, cbOff);
    klog_str(&g_Log, " sGFSR="); klog_hex32(&g_Log, rd32(sms, 0x048U));
    klog_str(&g_Log, " cbFSR="); klog_hex32(&g_Log, rd32(sms, cbOff + 0x58U)); klog_nl(&g_Log);
    klog_flush(&g_Log, g_LogPath);
    return 0;
}

/* ---------------- PRM clocks / TDM pins ---------------- */
static int m3_prm_core_req(uint32_t paramId, uint32_t coreId, uint32_t enable) {
    uint8_t p[36];
    for (uint32_t i = 0; i < 36U; i++) p[i] = 0U;
    m3_put32(p, 12U, 20U);
    m3_put32(p, 16U, M3_PRM_IID);
    m3_put32(p, 20U, paramId);
    m3_put32(p, 24U, 4U);
    m3_put32(p, 32U, coreId);
    uint32_t st = 0xFFFFFFFFU;
    return m3_gpr_cmd("s20 prm", M3_PRM_IID, M3_CLIENT_PORT,
                      enable ? M3_PRM_CMD_REQUEST_HW_RSC : M3_PRM_CMD_RELEASE_HW_RSC,
                      p, 36U, &st, NULL, NULL);
}

static int m3_prm_clk_req(uint32_t clkId, uint32_t hz, uint32_t enable) {
    if (enable) {
        uint8_t p[52];
        for (uint32_t i = 0; i < 52U; i++) p[i] = 0U;
        m3_put32(p, 12U, 36U);
        m3_put32(p, 16U, M3_PRM_IID);
        m3_put32(p, 20U, M3_PARAM_RSC_AUDIO_HW_CLK);
        m3_put32(p, 24U, 20U);
        m3_put32(p, 32U, 1U);
        m3_put32(p, 36U, clkId);
        m3_put32(p, 40U, hz);
        m3_put32(p, 44U, 1U);
        m3_put32(p, 48U, 0U);
        uint32_t st = 0xFFFFFFFFU;
        return m3_gpr_cmd("s20 clk", M3_PRM_IID, M3_CLIENT_PORT, M3_PRM_CMD_REQUEST_HW_RSC, p, 52U, &st, NULL, NULL);
    } else {
        uint8_t p[40];
        for (uint32_t i = 0; i < 40U; i++) p[i] = 0U;
        m3_put32(p, 12U, 24U);
        m3_put32(p, 16U, M3_PRM_IID);
        m3_put32(p, 20U, M3_PARAM_RSC_AUDIO_HW_CLK);
        m3_put32(p, 24U, 8U);
        m3_put32(p, 32U, 1U);
        m3_put32(p, 36U, clkId);
        uint32_t st = 0xFFFFFFFFU;
        return m3_gpr_cmd("s20 clkr", M3_PRM_IID, M3_CLIENT_PORT, M3_PRM_CMD_RELEASE_HW_RSC, p, 40U, &st, NULL, NULL);
    }
}

static int stage20_clocks(void) {
    if (!g_GlinkInited || !g_GlinkAdsp || !g_GlinkAdsp->up) return -2000;
    if (!g_M3Gcc) g_M3Gcc = map_io(PA_GCC_BASE, SZ_GCC);
    if (!g_M3Tlmm) g_M3Tlmm = map_io(PA_TLMM_BASE, SZ_TLMM);
    if (!g_M3Gcc || !g_M3Tlmm) return -2001;

    int rcCore = 0;
    if (!g_M3CoreVoted) {
        rcCore = m3_prm_core_req(M3_PARAM_RSC_HW_CORE, M3_LPASS_CORE_ID, 1U);
        if (rcCore != 0) rcCore = m3_prm_core_req(M3_PARAM_RSC_LPASS_CORE, M3_LPASS_CORE_ID, 1U);
        if (rcCore == 0) g_M3CoreVoted = 1U;
    }
    int rcClk = 0;
    if (!g_M3ClocksOn) {
        rcClk = m3_prm_clk_req(M3_TDM_CLK_ID, M3_TDM_CLK_HZ, 1U);
        if (rcClk == 0) g_M3ClocksOn = 1U;
    }
    static const uint32_t tdmPins[4] = { 121U, 122U, 123U, 124U };
    for (uint32_t i = 0; i < 4U; i++) {
        uint32_t pin = tdmPins[i];
        uint32_t cfg = rd32(g_M3Tlmm, TLMM_CTL(pin));
        cfg &= ~(TLMM_MUX_MASK | TLMM_PULL_MASK | (0x7U << 6));
        if (cfg & TLMM_EGPIO_PRESENT) cfg |= TLMM_EGPIO_EN;
        cfg |= (1U << 2) | (3U << 6);
        wr32(g_M3Tlmm, TLMM_CTL(pin), cfg);
        klog_str(&g_Log, "s20 tdm gpio"); klog_u32(&g_Log, pin);
        klog_str(&g_Log, " cfg="); klog_hex32(&g_Log, cfg); klog_nl(&g_Log);
    }
    KeStallExecutionProcessor(100U);
    klog_str(&g_Log, "s20 core_rc="); klog_i32(&g_Log, rcCore);
    klog_str(&g_Log, " clk_rc="); klog_i32(&g_Log, rcClk); klog_nl(&g_Log);
    klog_flush(&g_Log, g_LogPath);
    if (rcCore != 0) return -2002;
    if (rcClk != 0) return -2003;
    return 0;
}

/* ---------------- AudioReach graph builders ---------------- */
static int m3_try_graph_open(uint32_t devDir) {
    static uint8_t buf[1024];
    uint32_t o = 16U;
    for (uint32_t i = 0; i < 1024U; i++) buf[i] = 0U;

    uint32_t sgStart = o;
    o = m3_put32(buf, o, M3_APM_IID);
    o = m3_put32(buf, o, M3_PARAM_SUB_GRAPH_CONFIG);
    uint32_t sgPsizeOff = o; o += 4U;
    o = m3_put32(buf, o, 0U);
    o = m3_put32(buf, o, 1U);
    o = m3_put32(buf, o, M3_SG_DEV_ID); o = m3_put32(buf, o, 3U);
    o = m3_putprop(buf, o, M3_SG_PROP_PERF_MODE, 2U);
    o = m3_putprop(buf, o, M3_SG_PROP_DIRECTION, devDir);
    o = m3_putprop(buf, o, M3_SG_PROP_SCENARIO_ID, 1U);
    o = (o + 7U) & ~7U;
    m3_put32(buf, sgPsizeOff, o - sgStart - 16U);

    uint32_t cStart = o;
    o = m3_put32(buf, o, M3_APM_IID);
    o = m3_put32(buf, o, M3_PARAM_CONTAINER_CONFIG);
    uint32_t cPsizeOff = o; o += 4U;
    o = m3_put32(buf, o, 0U);
    o = m3_put32(buf, o, 1U);
    o = m3_put32(buf, o, M3_CONT_DEV_ID);
    o = m3_put32(buf, o, 4U);
    o = m3_put32(buf, o, M3_CONT_PROP_CAP_LIST); o = m3_put32(buf, o, 8U);
    o = m3_put32(buf, o, 1U); o = m3_put32(buf, o, M3_APM_CONTAINER_TYPE_ID_GC);
    o = m3_putprop(buf, o, M3_CONT_PROP_GRAPH_POS, 1U);
    o = m3_putprop(buf, o, M3_CONT_PROP_STACK_SIZE, 8192U);
    o = m3_putprop(buf, o, M3_CONT_PROP_PROC_DOMAIN, 2U);
    o = (o + 7U) & ~7U;
    m3_put32(buf, cPsizeOff, o - cStart - 16U);

    uint32_t mlStart = o;
    o = m3_put32(buf, o, M3_APM_IID);
    o = m3_put32(buf, o, M3_PARAM_MODULE_LIST);
    uint32_t mlPsizeOff = o; o += 4U;
    o = m3_put32(buf, o, 0U);
    o = m3_put32(buf, o, 1U);
    o = m3_put32(buf, o, M3_SG_DEV_ID); o = m3_put32(buf, o, M3_CONT_DEV_ID); o = m3_put32(buf, o, 5U);
    o = m3_put32(buf, o, M3_MODULE_ID_SH_MEM_PULL_MODE); o = m3_put32(buf, o, M3_MIID_WR_SHMEM);
    o = m3_put32(buf, o, M3_MODULE_ID_PCM_DEC);          o = m3_put32(buf, o, M3_MIID_PCM_DEC);
    o = m3_put32(buf, o, M3_MODULE_ID_MFC);              o = m3_put32(buf, o, M3_MIID_MFC);
    o = m3_put32(buf, o, M3_MODULE_ID_PCM_CNV);          o = m3_put32(buf, o, M3_MIID_PCM_CNV);
    o = m3_put32(buf, o, M3_MODULE_ID_TDM_SINK);         o = m3_put32(buf, o, M3_MIID_TDM_SINK);
    o = (o + 7U) & ~7U;
    m3_put32(buf, mlPsizeOff, o - mlStart - 16U);

    uint32_t mpStart = o;
    o = m3_put32(buf, o, M3_APM_IID);
    o = m3_put32(buf, o, M3_PARAM_MODULE_PROP);
    uint32_t mpPsizeOff = o; o += 4U;
    o = m3_put32(buf, o, 0U);
    o = m3_put32(buf, o, 5U);
    static const uint32_t miids[5] = { M3_MIID_WR_SHMEM, M3_MIID_PCM_DEC, M3_MIID_MFC, M3_MIID_PCM_CNV, M3_MIID_TDM_SINK };
    static const uint32_t maxIp[5] = { 0U, 1U, 1U, 1U, 1U };
    static const uint32_t maxOp[5] = { 1U, 1U, 1U, 1U, 0U };
    for (uint32_t i = 0; i < 5U; i++) {
        o = m3_put32(buf, o, miids[i]); o = m3_put32(buf, o, 1U);
        o = m3_put32(buf, o, M3_MOD_PROP_PORT_INFO); o = m3_put32(buf, o, 8U);
        o = m3_put32(buf, o, maxIp[i]); o = m3_put32(buf, o, maxOp[i]);
    }
    o = (o + 7U) & ~7U;
    m3_put32(buf, mpPsizeOff, o - mpStart - 16U);

    uint32_t mcStart = o;
    o = m3_put32(buf, o, M3_APM_IID);
    o = m3_put32(buf, o, M3_PARAM_MODULE_CONN);
    uint32_t mcPsizeOff = o; o += 4U;
    o = m3_put32(buf, o, 0U);
    o = m3_put32(buf, o, 4U);
    o = m3_put32(buf, o, M3_MIID_WR_SHMEM); o = m3_put32(buf, o, 1U); o = m3_put32(buf, o, M3_MIID_PCM_DEC);  o = m3_put32(buf, o, 2U);
    o = m3_put32(buf, o, M3_MIID_PCM_DEC);  o = m3_put32(buf, o, 1U); o = m3_put32(buf, o, M3_MIID_MFC);      o = m3_put32(buf, o, 2U);
    o = m3_put32(buf, o, M3_MIID_MFC);      o = m3_put32(buf, o, 1U); o = m3_put32(buf, o, M3_MIID_PCM_CNV);  o = m3_put32(buf, o, 2U);
    o = m3_put32(buf, o, M3_MIID_PCM_CNV);  o = m3_put32(buf, o, 1U); o = m3_put32(buf, o, M3_MIID_TDM_SINK); o = m3_put32(buf, o, 2U);
    o = (o + 7U) & ~7U;
    m3_put32(buf, mcPsizeOff, o - mcStart - 16U);

    m3_put32(buf, 12U, o - 16U);
    uint32_t st = 0xFFFFFFFFU;
    int rc = m3_gpr_cmd("s21 open", M3_APM_IID, M3_APM_IID, M3_APM_CMD_GRAPH_OPEN, buf, o, &st, NULL, NULL);
    klog_str(&g_Log, "s21 open dir="); klog_u32(&g_Log, devDir);
    klog_str(&g_Log, " len="); klog_u32(&g_Log, o);
    klog_str(&g_Log, " rc="); klog_i32(&g_Log, rc); klog_nl(&g_Log);
    return rc;
}

static int m3_map_shared(uint64_t dmaAddr, uint32_t sizeBytes, uint32_t flags, uint32_t *outHandle) {
    uint8_t mp[20];
    for (uint32_t i = 0; i < 20U; i++) mp[i] = 0U;
    mp[0] = 3U; mp[1] = 0U;      /* pool id 3 */
    mp[2] = 1U; mp[3] = 0U;      /* 1 region */
    m3_put32(mp, 4U, flags);
    m3_put32(mp, 8U, (uint32_t)(dmaAddr & 0xFFFFFFFFULL));
    m3_put32(mp, 12U, (uint32_t)(dmaAddr >> 32));
    m3_put32(mp, 16U, sizeBytes);
    uint32_t st = 0xFFFFFFFFU;
    uint8_t rp[32]; uint32_t rl = 0U;
    int rc = m3_gpr_cmd("s21 map", M3_APM_IID, M3_APM_IID, M3_APM_CMD_SHARED_MEM_MAP, mp, 20U, &st, rp, &rl);
    if (rc == 0) *outHandle = m3_le32(rp);
    return rc;
}

static int m3_set_pullpush(uint64_t ringDma, uint32_t ringSize, uint32_t ringHandle, uint64_t posDma, uint32_t posHandle) {
    uint8_t cfg[64];
    uint32_t k = 16U;
    for (uint32_t i = 0; i < 64U; i++) cfg[i] = 0U;
    k = m3_put32(cfg, k, M3_MIID_WR_SHMEM);
    k = m3_put32(cfg, k, M3_PARAM_SH_MEM_PULL_PUSH_CFG);
    k = m3_put32(cfg, k, 28U);
    k = m3_put32(cfg, k, 0U);
    k = m3_put32(cfg, k, (uint32_t)(ringDma & 0xFFFFFFFFULL));
    k = m3_put32(cfg, k, (uint32_t)(ringDma >> 32));
    k = m3_put32(cfg, k, ringSize);
    k = m3_put32(cfg, k, ringHandle);
    k = m3_put32(cfg, k, (uint32_t)(posDma & 0xFFFFFFFFULL));
    k = m3_put32(cfg, k, (uint32_t)(posDma >> 32));
    k = m3_put32(cfg, k, posHandle);
    m3_put32(cfg, 12U, k - 16U);
    uint32_t st = 0xFFFFFFFFU;
    return m3_gpr_cmd("s21 pp", M3_APM_IID, M3_APM_IID, M3_APM_CMD_SET_CFG, cfg, k, &st, NULL, NULL);
}

static int m3_set_tdm_ep(void) {
    uint8_t cfg[128];
    uint32_t k = 16U;
    for (uint32_t i = 0; i < 128U; i++) cfg[i] = 0U;
    k = m3_put32(cfg, k, M3_MIID_TDM_SINK); k = m3_put32(cfg, k, M3_PARAM_TDM_INTF_CFG);
    k = m3_put32(cfg, k, 28U);           k = m3_put32(cfg, k, 0U);
    k = m3_put32(cfg, k, M3_TDM_LPAIF_TYPE);
    k = m3_put32(cfg, k, M3_TDM_INTF_IDX);
    k = m3_put16(cfg, k, M3_TDM_SYNC_SRC);
    k = m3_put16(cfg, k, 1U);
    k = m3_put32(cfg, k, M3_TDM_SLOT_MASK);
    k = m3_put16(cfg, k, M3_TDM_SLOTS_PER_FRAME);
    k = m3_put16(cfg, k, M3_TDM_SLOT_WIDTH);
    k = m3_put16(cfg, k, 0U);
    k = m3_put16(cfg, k, 0U);
    k = m3_put16(cfg, k, 0U);
    k = m3_put16(cfg, k, 0U);
    k = (k + 7U) & ~7U;

    k = m3_put32(cfg, k, M3_MIID_TDM_SINK); k = m3_put32(cfg, k, M3_PARAM_HW_EP_MF_CFG);
    k = m3_put32(cfg, k, 16U);           k = m3_put32(cfg, k, 0U);
    k = m3_put32(cfg, k, M3_SAMPLE_RATE);
    k = m3_put16(cfg, k, M3_TDM_EP_BITS);
    k = m3_put16(cfg, k, M3_TDM_EP_CHANNELS);
    k = m3_put32(cfg, k, M3_DATA_FORMAT_FIXED_POINT);
    k = (k + 7U) & ~7U;

    k = m3_put32(cfg, k, M3_MIID_TDM_SINK); k = m3_put32(cfg, k, M3_PARAM_HW_EP_FS_FACTOR);
    k = m3_put32(cfg, k, 8U);            k = m3_put32(cfg, k, 0U);
    k = m3_put32(cfg, k, 1U);
    k = (k + 7U) & ~7U;

    m3_put32(cfg, 12U, k - 16U);
    uint32_t st = 0xFFFFFFFFU;
    return m3_gpr_cmd("s21 tdm", M3_APM_IID, M3_CLIENT_PORT, M3_APM_CMD_SET_CFG, cfg, k, &st, NULL, NULL);
}

static int m3_set_stream_formats(void) {
    const uint32_t bits = 32U;
    uint8_t pfmt[96];
    uint32_t k = 16U;
    uint32_t st = 0xFFFFFFFFU;
    int rc;

    /* PCM_DEC output: deinterleaved (1), 32-bit, 2 ch {FL,FR} (own SET_CFG per module) */
    for (uint32_t i = 0; i < 96U; i++) pfmt[i] = 0U;
    k = m3_put32(pfmt, k, M3_MIID_PCM_DEC);
    k = m3_put32(pfmt, k, M3_PARAM_PCM_OUTPUT_FORMAT);
    k = m3_put32(pfmt, k, 32U); k = m3_put32(pfmt, k, 0U);
    k = m3_put32(pfmt, k, M3_DATA_FORMAT_FIXED_POINT); k = m3_put32(pfmt, k, M3_MEDIA_FMT_ID_PCM); k = m3_put32(pfmt, k, 20U);
    k = m3_put16(pfmt, k, (uint16_t)bits); k = m3_put16(pfmt, k, 1U);
    k = m3_put16(pfmt, k, (uint16_t)bits); k = m3_put16(pfmt, k, (uint16_t)(bits - 1U));
    k = m3_put16(pfmt, k, 1U); k = m3_put16(pfmt, k, 1U);
    k = m3_put16(pfmt, k, 0U); k = m3_put16(pfmt, k, 2U);
    pfmt[k++] = 1U; pfmt[k++] = 2U; k += 2U;
    m3_put32(pfmt, 12U, k - 16U);
    rc = m3_gpr_cmd("s21 fmtd", M3_APM_IID, M3_CLIENT_PORT, M3_APM_CMD_SET_CFG, pfmt, k, &st, NULL, NULL);
    if (rc != 0) return rc;

    /* PCM_CNV output: interleaved (3), 32-bit, 6 ch {FL,FR,FL,FR,FL,FR} for TDM slots {0,1,2,3,5,6} */
    k = 16U;
    for (uint32_t i = 0; i < 96U; i++) pfmt[i] = 0U;
    k = m3_put32(pfmt, k, M3_MIID_PCM_CNV);
    k = m3_put32(pfmt, k, M3_PARAM_PCM_OUTPUT_FORMAT);
    k = m3_put32(pfmt, k, 32U); k = m3_put32(pfmt, k, 0U);
    k = m3_put32(pfmt, k, M3_DATA_FORMAT_FIXED_POINT); k = m3_put32(pfmt, k, M3_MEDIA_FMT_ID_PCM); k = m3_put32(pfmt, k, 20U);
    k = m3_put16(pfmt, k, (uint16_t)M3_TDM_EP_BITS); k = m3_put16(pfmt, k, 1U);
    k = m3_put16(pfmt, k, (uint16_t)M3_TDM_EP_BITS); k = m3_put16(pfmt, k, (uint16_t)(M3_TDM_EP_BITS - 1U));
    k = m3_put16(pfmt, k, 1U); k = m3_put16(pfmt, k, 3U);
    k = m3_put16(pfmt, k, 0U); k = m3_put16(pfmt, k, (uint16_t)M3_TDM_EP_CHANNELS);
    pfmt[k++] = 1U; pfmt[k++] = 2U; pfmt[k++] = 1U; pfmt[k++] = 2U; pfmt[k++] = 1U; pfmt[k++] = 2U;
    k = (k + 3U) & ~3U;
    m3_put32(pfmt, 24U, k - 32U);      /* param_size */
    m3_put32(pfmt, 12U, k - 16U);
    st = 0xFFFFFFFFU;
    rc = m3_gpr_cmd("s21 fmtc", M3_APM_IID, M3_CLIENT_PORT, M3_APM_CMD_SET_CFG, pfmt, k, &st, NULL, NULL);
    if (rc != 0) return rc;

    /* MFC: 2ch -> 6ch {FL,FR,FL,FR,FL,FR} */
    uint8_t mfc[64];
    k = 16U;
    for (uint32_t i = 0; i < 64U; i++) mfc[i] = 0U;
    k = m3_put32(mfc, k, M3_MIID_MFC); k = m3_put32(mfc, k, M3_PARAM_MFC_OUTPUT_FORMAT);
    k = m3_put32(mfc, k, 16U);      k = m3_put32(mfc, k, 0U);
    k = m3_put32(mfc, k, M3_SAMPLE_RATE);
    k = m3_put16(mfc, k, (uint16_t)M3_TDM_EP_BITS);
    k = m3_put16(mfc, k, (uint16_t)M3_TDM_EP_CHANNELS);
    k = m3_put16(mfc, k, 1U); k = m3_put16(mfc, k, 2U);
    k = m3_put16(mfc, k, 1U); k = m3_put16(mfc, k, 2U);
    k = m3_put16(mfc, k, 1U); k = m3_put16(mfc, k, 2U);
    m3_put32(mfc, 24U, k - 32U);       /* param_size = 8 + 2*ch */
    m3_put32(mfc, 12U, k - 16U);
    st = 0xFFFFFFFFU;
    rc = m3_gpr_cmd("s21 mfc", M3_APM_IID, M3_CLIENT_PORT, M3_APM_CMD_SET_CFG, mfc, k, &st, NULL, NULL);
    if (rc != 0) return rc;

    /* WR_SHARED_MEM_EP media format: 2 ch, 32-bit, 48 kHz */
    uint8_t mf[64];
    k = 16U;
    for (uint32_t i = 0; i < 64U; i++) mf[i] = 0U;
    k = m3_put32(mf, k, M3_MIID_WR_SHMEM); k = m3_put32(mf, k, M3_PARAM_MEDIA_FORMAT);
    k = m3_put32(mf, k, 32U); k = m3_put32(mf, k, 0U);
    k = m3_put32(mf, k, 1U); k = m3_put32(mf, k, M3_MEDIA_FMT_ID_PCM); k = m3_put32(mf, k, 20U);
    k = m3_put32(mf, k, M3_SAMPLE_RATE);
    k = m3_put16(mf, k, (uint16_t)bits); k = m3_put16(mf, k, 1U);
    k = m3_put16(mf, k, (uint16_t)bits); k = m3_put16(mf, k, (uint16_t)(bits - 1U));
    k = m3_put16(mf, k, 1U); k = m3_put16(mf, k, 2U);
    mf[k++] = 1U; mf[k++] = 2U;
    k = (k + 7U) & ~7U;
    m3_put32(mf, 24U, k - 32U);        /* param_size */
    m3_put32(mf, 12U, k - 16U);
    st = 0xFFFFFFFFU;
    rc = m3_gpr_cmd("s21 wrmf", M3_MIID_WR_SHMEM, M3_CLIENT_PORT, M3_APM_CMD_SET_CFG, mf, k, &st, NULL, NULL);
    return rc;
}

static uint32_t g_M3SgCount = 1U;

static uint32_t m3_graph_list_len(void) { return (g_M3SgCount == 2U) ? 48U : 40U; }

static void m3_build_graph_list(uint8_t *buf) {
    for (uint32_t i = 0; i < 48U; i++) buf[i] = 0U;
    if (g_M3SgCount == 2U) {
        /* s23 live-verified shape: sub-graph list = {SG_STREAM_ID 0x4001, SG_DEV_ID 0x4002} */
        m3_put32(buf, 12U, 32U);
        m3_put32(buf, 16U, M3_APM_IID); m3_put32(buf, 20U, M3_PARAM_SUB_GRAPH_LIST);
        m3_put32(buf, 24U, 16U);
        m3_put32(buf, 32U, 2U); m3_put32(buf, 36U, 0x00004001U); m3_put32(buf, 40U, M3_SG_DEV_ID);
    } else {
        m3_put32(buf, 12U, 24U);
        m3_put32(buf, 16U, M3_APM_IID); m3_put32(buf, 20U, M3_PARAM_SUB_GRAPH_LIST);
        m3_put32(buf, 24U, 8U);
        m3_put32(buf, 32U, 1U); m3_put32(buf, 36U, M3_SG_DEV_ID);
    }
}

static int m3_graph_setup_core(uint64_t ringPa, uint32_t ringSize) {
    if (!g_GlinkInited || !g_GlinkAdsp || !g_GlinkAdsp->up) return -2100;
    if (!g_M3PosVa) return -2101;
    uint64_t ringDma = ringPa | ((uint64_t)g_M3Msw << 32);
    uint64_t posDma  = g_M3PosPa  | ((uint64_t)g_M3Msw << 32);
    int rc;
    if (!g_M3GraphOpened) {
        rc = m3_try_graph_open(1U);
        if (rc != 0) {
            klog_str(&g_Log, "s21 open dir=1 failed, retry dir=2\n");
            rc = m3_try_graph_open(2U);
        }
        if (rc != 0) { klog_flush(&g_Log, g_LogPath); return -2102; }
        g_M3GraphOpened = 1U;
    }
    if (g_M3MemHandle == 0U) {
        rc = m3_map_shared(ringDma, ringSize, 0U, &g_M3MemHandle);
        if (rc != 0) { klog_flush(&g_Log, g_LogPath); return -2103; }
    }
    if (g_M3PosMemHandle == 0U) {
        rc = m3_map_shared(posDma, M3_POS_SIZE, 2U, &g_M3PosMemHandle);
        if (rc != 0) { klog_flush(&g_Log, g_LogPath); return -2104; }
    }
    rc = m3_set_pullpush(ringDma, ringSize, g_M3MemHandle, posDma, g_M3PosMemHandle);
    if (rc != 0) { klog_flush(&g_Log, g_LogPath); return -2105; }
    rc = m3_set_tdm_ep();
    if (rc != 0) { klog_flush(&g_Log, g_LogPath); return -2106; }
    rc = m3_set_stream_formats();
    if (rc != 0) { klog_flush(&g_Log, g_LogPath); return -2107; }
    if (!g_M3GraphPrepared) {
        uint8_t gm2[48];
        uint32_t st = 0xFFFFFFFFU;
        m3_build_graph_list(gm2);
        rc = m3_gpr_cmd("s21 prep", M3_APM_IID, M3_APM_IID, M3_APM_CMD_GRAPH_PREPARE, gm2, 40U, &st, NULL, NULL);
        if (rc != 0) {
            klog_str(&g_Log, "s21 prep count=1 failed, try count=2\n");
            g_M3SgCount = 2U;
            m3_build_graph_list(gm2);
            rc = m3_gpr_cmd("s21 prep2", M3_APM_IID, M3_APM_IID, M3_APM_CMD_GRAPH_PREPARE, gm2, m3_graph_list_len(), &st, NULL, NULL);
            if (rc != 0) g_M3SgCount = 1U;
        }
        if (rc != 0) { klog_flush(&g_Log, g_LogPath); return -2108; }
        g_M3GraphPrepared = 1U;
    }
    klog_str(&g_Log, "s21 graph ready handles "); klog_hex32(&g_Log, g_M3MemHandle);
    klog_char(&g_Log, ' '); klog_hex32(&g_Log, g_M3PosMemHandle); klog_nl(&g_Log);
    klog_flush(&g_Log, g_LogPath);
    return 0;
}

static int stage21_graph_setup(uint32_t arg) {
    if (arg != 0U) g_M3Msw = arg;
    if (!g_M3RingVa || !g_M3PosVa) return -2101;
    return m3_graph_setup_core(g_M3RingPa, M3_RING_SIZE);
}

/* ---------------- amps power up/down + tone ---------------- */
static uint32_t m3_aw_power_up(uint16_t attenTarget, uint32_t soloMask) {
    uint32_t active = 0U, locked = 0U, lastErr = 0U;
    uint16_t lastSt[6] = { 0, 0, 0, 0, 0, 0 };
    uint16_t want[6] = { 0, 0, 0, 0, 0, 0 };
    if (!g_AwReadyMask) return 0xE0000001U;
    for (uint32_t i = 0; i < 6U; i++) {
        if (!(g_AwReadyMask & (1U << i))) continue;
        uint32_t err = m3_aw_update_bits(m3_aw_se(i), g_AwMap[i].addr7, AW_REG_SYSCTRL, AW_PWDN, 0U);
        if (err == 0U) active |= (1U << i);
        else { lastErr = err; m3_aw_force_safe_off(i); }
    }
    sleep_ms(2U);
    for (uint32_t t = 0; t < 50U && locked != active; t++) {
        for (uint32_t i = 0; i < 6U; i++) {
            if (!(active & (1U << i)) || (locked & (1U << i))) continue;
            uint16_t sst = 0U;
            if (m3_aw_read(m3_aw_se(i), g_AwMap[i].addr7, AW_REG_SYSST, &sst) == 0U) {
                lastSt[i] = sst;
                if ((sst & AW_PLL_LOCK) == AW_PLL_LOCK) locked |= (1U << i);
            }
        }
        if (locked != active) sleep_ms(2U);
    }
    for (uint32_t i = 0; i < 6U; i++) {
        if ((active & (1U << i)) && !(locked & (1U << i))) {
            klog_str(&g_Log, "s22 pll timeout amp"); klog_u32(&g_Log, i);
            klog_str(&g_Log, " sysst="); klog_hex32(&g_Log, lastSt[i]); klog_nl(&g_Log);
            m3_aw_force_safe_off(i);
            lastErr = 0xE0000050U;
        }
    }
    active = locked;
    for (uint32_t i = 0; i < 6U; i++) {
        if (!(active & (1U << i))) continue;
        uint32_t err = m3_aw_update_bits(m3_aw_se(i), g_AwMap[i].addr7, AW_REG_SYSCTRL, AW_AMPPD, 0U);
        if (err != 0U) { lastErr = err; active &= ~(1U << i); m3_aw_force_safe_off(i); continue; }
        uint16_t ng = 0U;
        want[i] = (uint16_t)(AW_PLL_LOCK | AW_BOOST_READY);
        if (m3_aw_read(m3_aw_se(i), g_AwMap[i].addr7, AW_REG_NGCTRL3, &ng) == 0U && (ng & AW_NOISE_GATE) == 0U)
            want[i] |= AW_SWITCHING;
    }
    if (active) sleep_ms(2U);
    uint32_t readyMask = 0U;
    for (uint32_t t = 0; t < 10U && readyMask != active; t++) {
        for (uint32_t i = 0; i < 6U; i++) {
            if (!(active & (1U << i)) || (readyMask & (1U << i))) continue;
            uint16_t sst = 0U;
            if (m3_aw_read(m3_aw_se(i), g_AwMap[i].addr7, AW_REG_SYSST, &sst) == 0U) {
                lastSt[i] = sst;
                if ((sst & want[i]) == want[i]) readyMask |= (1U << i);
            }
        }
        if (readyMask != active) sleep_ms(2U);
    }
    uint32_t upMask = 0U;
    for (uint32_t i = 0; i < 6U; i++) {
        if (!(active & (1U << i))) continue;
        if (!(readyMask & (1U << i))) {
            klog_str(&g_Log, "s22 not ready amp"); klog_u32(&g_Log, i);
            klog_str(&g_Log, " sysst="); klog_hex32(&g_Log, lastSt[i]);
            klog_str(&g_Log, " want="); klog_hex32(&g_Log, want[i]); klog_nl(&g_Log);
            m3_aw_force_safe_off(i); lastErr = 0xE0000051U; continue;
        }
        if (lastSt[i] & AW_FAULTS) {
            klog_str(&g_Log, "s22 fault amp"); klog_u32(&g_Log, i);
            klog_str(&g_Log, " sysst="); klog_hex32(&g_Log, lastSt[i]); klog_nl(&g_Log);
            m3_aw_force_safe_off(i); lastErr = 0xE0000052U; continue;
        }
        /* soloMask != 0: only the selected amp index(es) actually output; others stay
           HMUTE'd with TXEN=0 and volume at AW_VOLUME (0x3FF). */
        uint32_t muted = (soloMask != 0U && !(soloMask & (1U << i))) ? 1U : 0U;
        uint16_t tgt = muted ? (uint16_t)AW_VOLUME : attenTarget;
        uint32_t err = m3_aw_update_bits(m3_aw_se(i), g_AwMap[i].addr7, AW_REG_SYSCTRL, AW_TXEN, muted ? 0U : g_AwTxEn[i]);
        if (err == 0U && !muted) err = m3_aw_update_bits(m3_aw_se(i), g_AwMap[i].addr7, AW_REG_SYSCTRL, (uint16_t)(AW_HMUTE | AW_ULS_HMUTE), 0U);
        if (err == 0U) err = m3_aw_fade(i, AW_VOLUME, tgt, 100U);
        klog_str(&g_Log, "s22 amp"); klog_u32(&g_Log, i);
        klog_str(&g_Log, " up sysst="); klog_hex32(&g_Log, lastSt[i]);
        klog_str(&g_Log, " txen="); klog_u32(&g_Log, muted ? 0U : g_AwTxEn[i]);
        klog_str(&g_Log, " atten="); klog_u32(&g_Log, tgt);
        klog_str(&g_Log, " muted="); klog_u32(&g_Log, muted);
        klog_str(&g_Log, " err="); klog_hex32(&g_Log, err); klog_nl(&g_Log);
        if (err == 0U) upMask |= (1U << i);
        else { lastErr = err; m3_aw_force_safe_off(i); }
    }
    klog_str(&g_Log, "s22 up mask="); klog_hex32(&g_Log, upMask);
    klog_str(&g_Log, " lastErr="); klog_hex32(&g_Log, lastErr); klog_nl(&g_Log);
    return upMask;
}

static void m3_aw_power_down(uint32_t upMask) {
    if (!upMask) return;
    for (uint32_t i = 0; i < 6U; i++) {
        if (!(upMask & (1U << i))) continue;
        (void)m3_aw_update_bits(m3_aw_se(i), g_AwMap[i].addr7, AW_REG_SYSCTRL, AW_ULS_HMUTE, AW_ULS_HMUTE);
    }
    /* gentle synchronized fade-out to silence first (24-step = 2.25 dB/step, 250 us apart -> ~9 ms);
       the old code used 6 dB jumps per 150 us per amp. */
    uint32_t ferr = m3_aw_fade_all_down(upMask, 24U, 250U);
    sleep_ms(5U);
    for (uint32_t i = 0; i < 6U; i++) {
        if (!(upMask & (1U << i))) continue;
        (void)m3_aw_update_bits(m3_aw_se(i), g_AwMap[i].addr7, AW_REG_SYSCTRL, AW_HMUTE, AW_HMUTE);
    }
    sleep_ms(20U);
    for (uint32_t i = 0; i < 6U; i++) {
        if (!(upMask & (1U << i))) continue;
        (void)m3_aw_update_bits(m3_aw_se(i), g_AwMap[i].addr7, AW_REG_SYSCTRL, AW_TXEN, 0U);
    }
    sleep_ms(2U);
    for (uint32_t i = 0; i < 6U; i++) {
        if (!(upMask & (1U << i))) continue;
        (void)m3_aw_update_bits(m3_aw_se(i), g_AwMap[i].addr7, AW_REG_SYSCTRL,
                                (uint16_t)(AW_AMPPD | AW_PWDN), (uint16_t)(AW_AMPPD | AW_PWDN));
    }
    klog_str(&g_Log, "pd done fadeErr="); klog_hex32(&g_Log, ferr); klog_nl(&g_Log);
}

static void m3_fill_ring_tone(void) {
    uint8_t *r = g_M3RingVa;
    uint32_t frames = M3_RING_SIZE / 8U;
    for (uint32_t f = 0; f < frames; f++) {
        int32_t s = g_M3Sin48[f % 48U];
        uint32_t u = (uint32_t)s;
        put32le(r + f * 8U + 0U, u);
        put32le(r + f * 8U + 4U, u);
    }
    __sync_synchronize();
}

static void m3_release_clocks(void) {
    if (g_M3ClocksOn) { (void)m3_prm_clk_req(M3_TDM_CLK_ID, M3_TDM_CLK_HZ, 0U); g_M3ClocksOn = 0U; }
    if (g_M3CoreVoted) { (void)m3_prm_core_req(M3_PARAM_RSC_HW_CORE, M3_LPASS_CORE_ID, 0U); g_M3CoreVoted = 0U; }
}

/* Stage 22: fill ring with 1 kHz, GRAPH_START, power amps (0.6 s), power down, stop/close/unmap,
 * release clocks/core, clear SMMU, free buffers. arg low 10 bits = amp attenuation steps (0=384). */
static int stage22_play_tone(uint32_t arg) {
    if (!g_GlinkInited || !g_GlinkAdsp || !g_GlinkAdsp->up) return -2220;
    if (!g_M3GraphPrepared || !g_M3GraphOpened) return -2221;
    if (!g_M3RingVa || !g_M3PosVa) return -2222;
    uint32_t atten = ((arg & 0x3FFU) != 0U) ? (arg & 0x3FFU) : 384U;
    /* arg[15:10] = duration in 100 ms units (0 -> 600 ms default); arg[9:0] = atten. */
    uint32_t dur_ms = ((arg >> 10) & 0x3FU) * 100U;
    if (dur_ms == 0U) dur_ms = 600U;
    /* arg[21:16] = solo amp-index mask (bit i = g_AwMap[i]; 0 = all six). */
    uint32_t soloMask = (arg >> 16) & 0x3FU;
    klog_str(&g_Log, "s22 cfg atten="); klog_u32(&g_Log, atten);
    klog_str(&g_Log, " dur_ms="); klog_u32(&g_Log, dur_ms);
    klog_str(&g_Log, " solo=0x"); klog_hex32(&g_Log, soloMask); klog_nl(&g_Log);

    m3_fill_ring_tone();
    {
        M3_POS_BUF *pb = (M3_POS_BUF *)g_M3PosVa;
        pb->FrameCounter = 0U; pb->Index = 0U; pb->TimestampUsLo = 0U; pb->TimestampUsHi = 0U;
    }
    __sync_synchronize();

    uint8_t gm2[48];
    m3_build_graph_list(gm2);
    uint32_t st = 0xFFFFFFFFU;
    int rc = m3_gpr_cmd("s22 start", M3_APM_IID, M3_APM_IID, M3_APM_CMD_GRAPH_START, gm2, m3_graph_list_len(), &st, NULL, NULL);
    int result = 0;
    if (rc != 0) {
        result = -2223;
    } else {
        g_M3GraphStarted = 1U;
        for (uint32_t t = 0; t < 3U; t++) {
            sleep_ms(10U);
            M3_POS_BUF *pb = (M3_POS_BUF *)g_M3PosVa;
            klog_str(&g_Log, "s22 pos"); klog_u32(&g_Log, t);
            klog_str(&g_Log, " fc="); klog_u32(&g_Log, pb->FrameCounter);
            klog_str(&g_Log, " idx="); klog_hex32(&g_Log, pb->Index); klog_nl(&g_Log);
        }
        uint32_t upMask = m3_aw_power_up((uint16_t)atten, soloMask);
        uint32_t iters = dur_ms / 50U;
        if (iters == 0U) iters = 1U;
        for (uint32_t t = 0; t < iters; t++) {
            sleep_ms(50U);
            if (t == 3U || t + 1U == iters) {
                M3_POS_BUF *pb = (M3_POS_BUF *)g_M3PosVa;
                klog_str(&g_Log, "s22 posW"); klog_u32(&g_Log, t);
                klog_str(&g_Log, " fc="); klog_u32(&g_Log, pb->FrameCounter);
                klog_str(&g_Log, " idx="); klog_hex32(&g_Log, pb->Index); klog_nl(&g_Log);
            }
        }
        m3_aw_power_down(upMask);
    }

    /* cleanup: STOP/CLOSE/UNMAP, release PRM votes, clear SMMU, free buffers */
    if (g_M3GraphStarted) {
        (void)m3_gpr_cmd("s22 stop", M3_APM_IID, M3_APM_IID, M3_APM_CMD_GRAPH_STOP, gm2, m3_graph_list_len(), &st, NULL, NULL);
    }
    if (g_M3GraphOpened) {
        (void)m3_gpr_cmd("s22 close", M3_APM_IID, M3_APM_IID, M3_APM_CMD_GRAPH_CLOSE, gm2, m3_graph_list_len(), &st, NULL, NULL);
    }
    if (g_M3MemHandle) {
        uint8_t h[4]; m3_put32(h, 0U, g_M3MemHandle);
        (void)m3_gpr_cmd("s22 unmr", M3_APM_IID, M3_APM_IID, M3_APM_CMD_SHARED_MEM_UNMAP, h, 4U, &st, NULL, NULL);
    }
    if (g_M3PosMemHandle) {
        uint8_t h[4]; m3_put32(h, 0U, g_M3PosMemHandle);
        (void)m3_gpr_cmd("s22 unmp", M3_APM_IID, M3_APM_IID, M3_APM_CMD_SHARED_MEM_UNMAP, h, 4U, &st, NULL, NULL);
    }
    g_M3GraphOpened = 0U; g_M3GraphPrepared = 0U; g_M3GraphStarted = 0U;
    g_M3MemHandle = 0U; g_M3PosMemHandle = 0U;
    m3_release_clocks();
    m3_smmu_clear();
    m3_free_bufs();
    klog_str(&g_Log, "s22 done result="); klog_i32(&g_Log, result); klog_nl(&g_Log);
    klog_flush(&g_Log, g_LogPath);
    return result;
}

static uint32_t g_S24DoneCount = 0U;
static int stage24_pull_silent_selftest(uint32_t arg);
static int run_stage(uint32_t stage, uint32_t arg, ADSP_STAGE_OUT *out) {
    g_CurStage = stage;
    g_LastScmX0 = 0; g_LastScmX1 = 0;
    if (g_Log.len > 14000U) {
        klog_reset(&g_Log);
        klog_str(&g_Log, "[log rotated; doneMask="); klog_hex32(&g_Log, g_DoneMask); klog_str(&g_Log, "]\r\n");
        klog_flush(&g_Log, g_LogPath);
    }
    ckpt("stage_enter", stage, g_DoneMask);
    int rc = 0;
    uint32_t extra0 = 0, extra1 = 0;

    switch (stage) {
    case 0: /* reset host-side bookkeeping only (never touches ADSP HW) */
        free_metas();
        g_DoneMask = 0;
        ckpt("stage0_reset_host_state", 0, 0);
        rc = 0;
        break;

    case 1: /* SMP2P 429 + kick */
        rc = stage1_smp2p();
        if (rc == 0) g_DoneMask |= (1U << 1);
        break;

    case 2: /* AOSS QMP load_state=on */
        if (!(g_DoneMask & (1U << 1))) { rc = -9001; break; }
        rc = stage2_qmp();
        if (rc == 0) g_DoneMask |= (1U << 2);
        break;

    case 3: /* RPMh votes lcx/lmx/xo */
        if (!(g_DoneMask & (1U << 2))) { rc = -9002; break; }
        rc = stage3_rpmh();
        if (rc == 0) g_DoneMask |= (1U << 3);
        break;

    case 4: { /* PAS 36 INIT_IMAGE + MEM_SETUP (no segment write, no AUTH) */
        if ((g_DoneMask & ((1U << 2) | (1U << 3))) != ((1U << 2) | (1U << 3))) { rc = -9003; break; }
        rc = pas_init_and_setup(L"adsp_dtb", PAS_ID_ADSP_DTB, PA_ADSP_DTB_BASE, SZ_ADSP_DTB_REGION,
                                &g_MetaDtbVa, &g_MetaDtbSz, &g_MetaDtbBytes, NULL);
        if (rc == 0) g_DoneMask |= (1U << 4);
        break;
    }

    case 5: /* PAS 36 write segments to carveout (no AUTH) */
        if (!(g_DoneMask & (1U << 4))) { rc = -9004; break; }
        rc = pas_write_segments(L"adsp_dtb", PA_ADSP_DTB_BASE, SZ_ADSP_DTB_REGION);
        if (rc == 0) g_DoneMask |= (1U << 5);
        break;

    case 6: { /* PAS 36 AUTH_AND_RESET (isolated!) */
        if (!(g_DoneMask & (1U << 5))) { rc = -9005; break; }
        ckpt("auth36_smc_before", PAS_ID_ADSP_DTB, 0);
        SCM_RET r = scm_pil(QCOM_SCM_PAS_AUTH_AND_RESET, 1, PAS_ID_ADSP_DTB, 0, 0, 0, qcom_scm_args(1, 0, 0, 0));
        g_LastScmX0 = r.x0; g_LastScmX1 = r.x1;
        ckpt("auth36_smc_after", (uint32_t)r.x0, (uint32_t)r.x1);
        rc = (r.x0 == 0 && r.x1 == 0) ? 0 : -61;
        if (rc == 0) g_DoneMask |= (1U << 6);
        /* NOTE: never call PAS_SHUTDOWN automatically on error */
        break;
    }

    case 7: { /* PAS 1 adsp INIT_IMAGE + MEM_SETUP */
        if (!(g_DoneMask & (1U << 6))) { rc = -9006; break; }
        rc = pas_init_and_setup(L"adsp", PAS_ID_ADSP, PA_ADSP_FW_BASE, SZ_ADSP_FW_REGION,
                                &g_MetaAdspVa, &g_MetaAdspSz, &g_MetaAdspBytes, NULL);
        if (rc == 0) g_DoneMask |= (1U << 7);
        break;
    }

    case 8: /* PAS 1 write segments to carveout */
        if (!(g_DoneMask & (1U << 7))) { rc = -9007; break; }
        rc = pas_write_segments(L"adsp", PA_ADSP_FW_BASE, SZ_ADSP_FW_REGION);
        if (rc == 0) g_DoneMask |= (1U << 8);
        break;

    case 9: { /* PAS 1 adsp AUTH_AND_RESET (boot ADSP!) */
        if (!(g_DoneMask & (1U << 8))) { rc = -9008; break; }
        /* DSP is halted here: zero the GLINK SMEM descriptor indices (d0..d3) so both sides
           restart the rings from 0 (same intent as UniXNU startGlink(false) before AUTH). */
        {
            volatile uint8_t *smem = map_io(PA_SMEM_BASE, SZ_SMEM);
            if (smem) {
                uint32_t dOff = 0, dSz = 0;
                if (smem_find_item(smem, SMEM_HOST_APPS, SMEM_HOST_ADSP, SMEM_GLINK_DESC, &dOff, &dSz) && dSz >= 16U) {
                    klog_str(&g_Log, "s9 glink desc pre=");
                    for (uint32_t i = 0; i < 4U; i++) { klog_hex32(&g_Log, rd32(smem, dOff + i * 4U)); klog_char(&g_Log, ' '); }
                    klog_nl(&g_Log);
                    for (uint32_t i = 0; i < 4U; i++) wr32(smem, dOff + i * 4U, 0U);
                    dmb_sy();
                    ckpt("s9_glink_idx_zeroed", dOff, 0);
                }
                MmUnmapIoSpace((PVOID)smem, SZ_SMEM);
            }
        }
        glink_free_host();  /* drop any previous M2 host state (driver-instance local) */
        ckpt("auth1_smc_before", PAS_ID_ADSP, 0);
        SCM_RET r = scm_pil(QCOM_SCM_PAS_AUTH_AND_RESET, 1, PAS_ID_ADSP, 0, 0, 0, qcom_scm_args(1, 0, 0, 0));
        g_LastScmX0 = r.x0; g_LastScmX1 = r.x1;
        ckpt("auth1_smc_after", (uint32_t)r.x0, (uint32_t)r.x1);
        rc = (r.x0 == 0 && r.x1 == 0) ? 0 : -91;
        if (rc == 0) g_DoneMask |= (1U << 9);
        break;
    }

    case 10: { /* service SMP2P (feature negotiate + restart ACK) and report slave-kernel */
        uint32_t sv = 0xFFFFFFFFU;
        BOOLEAN kicked = service_smp2p_ack_once(&sv);
        extra0 = sv;
        extra1 = kicked ? 1U : 0U;
        log_hex("s10 slave-kernel=", sv);
        rc = 0;
        break;
    }

    case 11: /* dump crash item text to log */
        log_crash_text();
        klog_flush(&g_Log, g_LogPath);
        rc = 0;
        break;

    case 12: /* pure read-only QMP probe with disk checkpoints per read */
        rc = stage12_qmp_probe();
        break;

    case 13: /* pure read-only SMEM GLINK item/descriptor inspection */
        rc = stage13_glink_smem_inspect();
        break;

    case 14: /* M2: GLINK init + register ONLY passive PMIC_RTR_ADSP_APPS */
        rc = stage14_glink_pmic();
        if (rc == 0) { g_DoneMask |= (1U << 14); extra0 = 1U; extra1 = g_GlinkPmic ? g_GlinkPmic->rcid : 0U; }
        break;

    case 15: /* M2: after PMIC READY, register + open adsp_apps (initiator=1) */
        rc = stage15_glink_adsp_apps();
        if (rc == 0) { g_DoneMask |= (1U << 15); extra0 = 1U; extra1 = g_GlinkAdsp ? g_GlinkAdsp->rcid : 0U; }
        break;

    case 16: /* M2: GPR pure query APM_CMD_GET_SPF_STATE (no port/amp config) */
        rc = stage16_gpr_get_spf_state();
        if (rc == 0) { g_DoneMask |= (1U << 16); extra0 = g_GprRspOpcode; extra1 = g_GprRspW[0]; }
        break;

    case 17: /* M3: GENI I2C SE4/SE7 bring-up + 6x AW88261 probe (read-only) */
        rc = stage17_i2c_probe_aw();
        extra0 = g_AwProbedMask; extra1 = g_AwLastId;
        if (rc == 0) g_DoneMask |= (1U << 17);
        break;

    case 18: /* M3: AW88261 soft reset + ACF music table (amps stay powered down) */
        rc = stage18_aw_init();
        extra0 = g_AwReadyMask;
        if (rc == 0) g_DoneMask |= (1U << 18);
        break;

    case 19: /* M3: ring/pos buffers + APPS-SMMU identity mapping (arg = msw nibble) */
        rc = stage19_m3_alloc_smmu(arg);
        extra0 = (uint32_t)(g_M3RingPa & 0xFFFFFFFFULL);
        extra1 = (uint32_t)(g_M3RingPa >> 32);
        if (rc == 0) g_DoneMask |= (1U << 19);
        break;

    case 20: /* M3: PRM LPASS core + TDM clock votes, TDM TLMM pins */
        rc = stage20_clocks();
        if (rc == 0) g_DoneMask |= (1U << 20);
        break;

    case 21: /* M3: AudioReach graph open + shared mem + pull-push + TDM + formats + prepare */
        rc = stage21_graph_setup(arg);
        extra0 = g_M3MemHandle; extra1 = g_M3PosMemHandle;
        if (rc == 0) g_DoneMask |= (1U << 21);
        break;

    case 22: /* M3: 1 kHz tone -> GRAPH_START -> amps -> stop/close -> cleanup (arg=atten) */
        rc = stage22_play_tone(arg);
        if (rc == 0) g_DoneMask |= (1U << 22);
        break;

    case 23: /* battery prep: PMIC GLINK battmgr read-only GET (arg=0 battery, 1 USB) */
        rc = stage23_battmgr_get(arg);
        extra0 = g_BattCapRaw; extra1 = g_BattStatusRaw;
        if (rc == 0) g_DoneMask |= (1U << 23);
        break;

    case 24: /* M4 silent pull-engine self-test: fake 2ch ring -> CPU DSP -> 8ch pull DMA, amps OFF */
        rc = stage24_pull_silent_selftest(arg);
        extra0 = g_S24DoneCount;
        if (rc == 0) g_DoneMask |= (1U << 24);
        break;

    default:
        rc = -999;
        break;
    }

    ckpt("stage_exit", (uint32_t)rc, g_DoneMask);
    out->stage = stage;
    out->rc = rc;
    out->done_mask = g_DoneMask;
    out->scm_x0_lo = (uint32_t)((uint64_t)g_LastScmX0 & 0xFFFFFFFFULL);
    out->scm_x0_hi = (uint32_t)((uint64_t)g_LastScmX0 >> 32);
    out->scm_x1_lo = (uint32_t)(g_LastScmX1 & 0xFFFFFFFFULL);
    out->scm_x1_hi = (uint32_t)(g_LastScmX1 >> 32);
    out->extra0 = extra0; out->extra1 = extra1; out->extra2 = 0; out->extra3 = 0;
    return rc;
}


/* ------------------------------------------------------------------ */
/* M4: PortCls streaming IOCTLs (STREAM_OPEN/START/STOP/CLOSE/POS)      */
/* Pull-DMA engine v1.0.0.31 (verified against OPD2404 FW preflight):   */
/*   WaveRT 2ch ring (tb710aud) -> CPU int DSP (pad_dsp FLAT/2800 Hz)   */
/*   -> 8-slot 32-bit TDM ring (122880 B = 8 blocks x 480 frames)       */
/*   -> SH_MEM_PULL_MODE (0x07001006) HW DMA -> PCM_CNV -> TDM_SINK     */
/* Graph: SG A(dir 1) [PULL, CNV] + SG B(dir 2) [TDM] in one GRAPH_OPEN */
/* ------------------------------------------------------------------ */
#define STREAM_OPEN_MIN_BYTES   0x1000U
#define STREAM_DEFAULT_ATTEN    256U

#define PULL_RING_BYTES         122880U  /* 8 x 15360 = 80 ms of 8ch/32bit */
#define PULL_POS_BYTES          4096U
#define PULL_BLK_FRAMES         480U
#define PULL_BLK_BYTES          (PULL_BLK_FRAMES * 8U * 4U)  /* 15360 */
#define PULL_IN_BYTES           (PULL_BLK_FRAMES * 2U * 4U)  /* 3840  */
#define PULL_Q28_SHIFT          4U       /* int32>>3 is Q28; extra >>1 = -6 dB headroom */

#define PULL_SG_A               0x00004150U
#define PULL_SG_B               0x00004151U
#define PULL_CONT_A             0x00005150U
#define PULL_CONT_B             0x00005151U
#define PULL_MIID_PULL          0x00006401U
#define PULL_MIID_CNV           0x00006403U
#define PULL_MIID_TDM           0x00006410U

typedef struct {
    volatile uint32_t FrameCounter;
    volatile uint32_t Index;          /* byte offset in the pull ring (mod ringSize) */
    volatile uint32_t TimestampUsLo;
    volatile uint32_t TimestampUsHi;
} PULL_POS_BUF;

static uint32_t g_StreamOpened = 0U;
static uint32_t g_StreamOn = 0U;
static uint64_t g_StreamRingPa = 0ULL;
static uint32_t g_StreamRingSize = 0U;
static uint32_t g_StreamUpMask = 0U;
static uint64_t g_StreamPlayed = 0ULL;

static uint8_t *g_InRingVa = NULL;
static uint32_t g_InRingBytes = 0U;

static uint8_t *g_PullRingVa = NULL;
static uint64_t g_PullRingPa = 0ULL;
static uint8_t *g_PullPosVa = NULL;
static uint64_t g_PullPosPa = 0ULL;
static uint32_t g_PullRingHandle = 0U;
static uint32_t g_PullPosHandle = 0U;
static uint32_t g_PullGraphOpened = 0U;
static uint32_t g_PullGraphPrepared = 0U;
static uint32_t g_PullGraphStarted = 0U;
static uint32_t g_PullAmpUp = 0U;
static uint32_t g_PlSilentOnly = 0U;

static KEVENT g_PullWake;
static HANDLE g_PullThreadHandle = NULL;
static volatile LONG g_PullExit = 0;
static volatile LONG g_PullWantRun = 0;
static volatile LONG g_StrVolPct = 50;
static volatile LONG g_StrMute = 0;
static volatile uint32_t g_PullHwBytes = 0U;
static volatile uint32_t g_PullProdBytes = 0U;

static PadAudioDsp g_Dsp;
static int32_t g_PlInQ28[PULL_BLK_FRAMES * 2U];
static int32_t g_PlOutTdm[PULL_BLK_FRAMES * 8U];

static int aw_wait_sysst_clean(uint32_t i, uint16_t mask) {
    volatile uint8_t *se = m3_aw_se(i);
    uint8_t a = g_AwMap[i].addr7;
    for (uint32_t t = 0; t < 200U; t++) {
        uint16_t v = 0U;
        if (m3_aw_read(se, a, AW_REG_SYSST, &v) == 0U && (v & mask) == mask) return 0;
        sleep_ms(1U);
    }
    return -1;
}

static uint32_t aw_power_up_clean(uint32_t soloMask) {
    uint32_t upMask = 0U;
    const uint16_t sysActive = 0x3250U; /* includes TXEN bit13 like UniXNU */
    for (uint32_t i = 0; i < 6U; i++) {
        if (soloMask != 0U && !(soloMask & (1U << i))) continue;
        volatile uint8_t *se = m3_aw_se(i);
        uint8_t a = g_AwMap[i].addr7;
        /* UniXNU: reg08 (with bit6) -> SYSCTRL 0x7352 (clear PWDN) -> SYSCTRL 0x7350 (clear AMPPD) -> SYSCTRL 0x3250 (clear mutes) */
        (void)m3_aw_write(se, a, 0x08U, g_AwReg08Full[i]);
        (void)m3_aw_write(se, a, AW_REG_SYSCTRL, (uint16_t)(sysActive | AW_AMPPD | AW_HMUTE | AW_ULS_HMUTE));
        sleep_ms(2U);
        (void)aw_wait_sysst_clean(i, 0x0011U);
        (void)m3_aw_write(se, a, AW_REG_SYSCTRL, (uint16_t)(sysActive | AW_HMUTE | AW_ULS_HMUTE));
        sleep_ms(2U);
        (void)aw_wait_sysst_clean(i, 0x0311U);
        (void)m3_aw_write(se, a, AW_REG_SYSCTRL, sysActive);
        /* Keep factory reg05 (g_AwVol[i]: 0x14 woofer / 0x4c tweeter) untouched; volume via DSP gain */
        (void)m3_aw_write(se, a, 0x05U, g_AwVol[i]);
        upMask |= (1U << i);
    }
    return upMask;
}

static void aw_power_down_clean(uint32_t upMask) {
    if (!upMask) return;
    const uint16_t sysBase = 0x3250U;
    /* UniXNU: SYSCTRL = active|HMUTE|ULS_HMUTE (0x7350), 5ms -> +AMPPD (0x7352), 2ms -> reg08 &~0x40, 1ms -> SYSCTRL_IDLE (0x7353) */
    for (uint32_t i = 0; i < 6U; i++) {
        if (!(upMask & (1U << i))) continue;
        volatile uint8_t *se = m3_aw_se(i);
        uint8_t a = g_AwMap[i].addr7;
        (void)m3_aw_write(se, a, AW_REG_SYSCTRL, (uint16_t)(sysBase | AW_HMUTE | AW_ULS_HMUTE));
    }
    sleep_ms(5U);
    for (uint32_t i = 0; i < 6U; i++) {
        if (!(upMask & (1U << i))) continue;
        volatile uint8_t *se = m3_aw_se(i);
        uint8_t a = g_AwMap[i].addr7;
        (void)m3_aw_write(se, a, AW_REG_SYSCTRL, (uint16_t)(sysBase | AW_AMPPD | AW_HMUTE | AW_ULS_HMUTE));
    }
    sleep_ms(2U);
    for (uint32_t i = 0; i < 6U; i++) {
        if (!(upMask & (1U << i))) continue;
        volatile uint8_t *se = m3_aw_se(i);
        uint8_t a = g_AwMap[i].addr7;
        (void)m3_aw_write(se, a, 0x08U, (uint16_t)(g_AwReg08Full[i] & ~0x0040U));
    }
    sleep_ms(1U);
    for (uint32_t i = 0; i < 6U; i++) {
        if (!(upMask & (1U << i))) continue;
        volatile uint8_t *se = m3_aw_se(i);
        uint8_t a = g_AwMap[i].addr7;
        (void)m3_aw_write(se, a, AW_REG_SYSCTRL, (uint16_t)(sysBase | AW_PWDN | AW_AMPPD | AW_HMUTE | AW_ULS_HMUTE));
    }
}

/* Correct param builder: header is EXACTLY 16 bytes [iid, pid, psize, 0]; body starts immediately with count. */
static uint32_t qb_begin(uint8_t *b, uint32_t *k, uint32_t iid, uint32_t pid) {
    uint32_t off = *k;
    uint32_t o = off;
    o = m3_put32(b, o, iid);
    o = m3_put32(b, o, pid);
    o = m3_put32(b, o, 0U); /* psize field */
    o = m3_put32(b, o, 0U); /* reserved (M3's 0U slot) */
    *k = o;                 /* body starts right here -> NO extra leading 0 */
    return off;
}
static void qb_end(uint8_t *b, uint32_t *k, uint32_t off) {
    uint32_t o = (*k + 7U) & ~7U;
    for (uint32_t i = *k; i < o; i++) b[i] = 0U;
    m3_put32(b, off + 8U, o - off - 16U);
    *k = o;
}

/* M3 exact PCM_OUTPUT_FORMAT body (matches M3's verified 32B/36B layout) */
static void qb_m3_pcmout(uint8_t *b, uint32_t miid, uint16_t ch, uint16_t interleave, uint32_t *outLen) {
    for (uint32_t i = 0; i < 128U; i++) b[i] = 0U;
    uint32_t k = 16U;
    uint32_t p = qb_begin(b, &k, miid, M3_PARAM_PCM_OUTPUT_FORMAT);
    /* body begins directly with data_format FIXED(1) */
    k = m3_put32(b, k, M3_DATA_FORMAT_FIXED_POINT);
    k = m3_put32(b, k, M3_MEDIA_FMT_ID_PCM);
    k = m3_put32(b, k, (uint32_t)((16U + ch + 3U) & ~3U));
    k = m3_put16(b, k, 32U); k = m3_put16(b, k, 1U);
    k = m3_put16(b, k, 32U); k = m3_put16(b, k, 31U);
    k = m3_put16(b, k, 1U);  k = m3_put16(b, k, interleave);
    k = m3_put16(b, k, 0U);  k = m3_put16(b, k, ch);
    for (uint16_t i = 0; i < ch; i++) b[k++] = (uint8_t)(i + 1U);
    qb_end(b, &k, p);
    m3_put32(b, 12U, k - 16U);
    *outLen = k;
}

/* Pull SH_MEM media format body for N channels, 32-bit, 48kHz */
static void qb_pull_mf(uint8_t *b, uint32_t miid, uint16_t ch, uint32_t *outLen) {
    for (uint32_t i = 0; i < 128U; i++) b[i] = 0U;
    uint32_t k = 16U;
    uint32_t p = qb_begin(b, &k, miid, M3_PARAM_MEDIA_FORMAT);
    k = m3_put32(b, k, 1U);
    k = m3_put32(b, k, M3_MEDIA_FMT_ID_PCM);
    k = m3_put32(b, k, (uint32_t)(16U + ch));
    k = m3_put32(b, k, M3_SAMPLE_RATE);
    k = m3_put16(b, k, 32U); k = m3_put16(b, k, 1U);
    k = m3_put16(b, k, 32U); k = m3_put16(b, k, 31U);
    k = m3_put16(b, k, 1U);  k = m3_put16(b, k, ch);
    for (uint16_t i = 0; i < ch; i++) b[k++] = (uint8_t)(i + 1U);
    qb_end(b, &k, p);
    m3_put32(b, 12U, k - 16U);
    *outLen = k;
}

/* ---------------- pull graph builder (1:1 with verified preflight row 3) ---------------- */
static uint32_t pl_sg_list(uint8_t *gm) {
    for (uint32_t i = 0; i < 48U; i++) gm[i] = 0U;
    m3_put32(gm, 12U, 32U);
    m3_put32(gm, 16U, M3_APM_IID);
    m3_put32(gm, 20U, M3_PARAM_SUB_GRAPH_LIST);
    m3_put32(gm, 24U, 16U);
    m3_put32(gm, 32U, 2U);
    m3_put32(gm, 36U, PULL_SG_A);
    m3_put32(gm, 40U, PULL_SG_B);
    return 48U;
}

static int pl_graph_open_and_cfg(void) {
    uint8_t buf[1024];
    for (uint32_t i = 0; i < 1024U; i++) buf[i] = 0U;
    uint32_t k = 16U, p;

    /* SUB_GRAPH_CONFIG */
    p = qb_begin(buf, &k, M3_APM_IID, M3_PARAM_SUB_GRAPH_CONFIG);
    k = m3_put32(buf, k, 2U);
    k = m3_put32(buf, k, PULL_SG_A); k = m3_put32(buf, k, 3U);
    k = m3_putprop(buf, k, M3_SG_PROP_PERF_MODE, 2U);
    k = m3_putprop(buf, k, M3_SG_PROP_DIRECTION, 1U);
    k = m3_putprop(buf, k, M3_SG_PROP_SCENARIO_ID, 1U);
    k = m3_put32(buf, k, PULL_SG_B); k = m3_put32(buf, k, 3U);
    k = m3_putprop(buf, k, M3_SG_PROP_PERF_MODE, 2U);
    k = m3_putprop(buf, k, M3_SG_PROP_DIRECTION, 2U);
    k = m3_putprop(buf, k, M3_SG_PROP_SCENARIO_ID, 1U);
    qb_end(buf, &k, p);

    /* CONTAINER_CONFIG: stream container pos=1, device container pos=4 */
    p = qb_begin(buf, &k, M3_APM_IID, M3_PARAM_CONTAINER_CONFIG);
    k = m3_put32(buf, k, 2U);
    for (uint32_t i = 0; i < 2U; i++) {
        k = m3_put32(buf, k, (i == 0U) ? PULL_CONT_A : PULL_CONT_B);
        k = m3_put32(buf, k, 4U);
        k = m3_put32(buf, k, M3_CONT_PROP_CAP_LIST); k = m3_put32(buf, k, 8U);
        k = m3_put32(buf, k, 1U); k = m3_put32(buf, k, M3_APM_CONTAINER_TYPE_ID_GC);
        k = m3_putprop(buf, k, M3_CONT_PROP_GRAPH_POS, (i == 0U) ? 1U : 4U);
        k = m3_putprop(buf, k, M3_CONT_PROP_STACK_SIZE, 8192U);
        k = m3_putprop(buf, k, M3_CONT_PROP_PROC_DOMAIN, 2U);
    }
    qb_end(buf, &k, p);

    /* MODULE_LIST: ctA = {PULL, CNV}, ctB = {TDM} */
    p = qb_begin(buf, &k, M3_APM_IID, M3_PARAM_MODULE_LIST);
    k = m3_put32(buf, k, 2U);
    k = m3_put32(buf, k, PULL_SG_A); k = m3_put32(buf, k, PULL_CONT_A); k = m3_put32(buf, k, 2U);
    k = m3_put32(buf, k, M3_MODULE_ID_SH_MEM_PULL_MODE); k = m3_put32(buf, k, PULL_MIID_PULL);
    k = m3_put32(buf, k, M3_MODULE_ID_PCM_CNV);          k = m3_put32(buf, k, PULL_MIID_CNV);
    k = m3_put32(buf, k, PULL_SG_B); k = m3_put32(buf, k, PULL_CONT_B); k = m3_put32(buf, k, 1U);
    k = m3_put32(buf, k, M3_MODULE_ID_TDM_SINK);          k = m3_put32(buf, k, PULL_MIID_TDM);
    qb_end(buf, &k, p);

    /* MODULE_PROP: PULL(0 in,1 out), CNV(1 in,1 out), TDM(1 in,0 out) */
    p = qb_begin(buf, &k, M3_APM_IID, M3_PARAM_MODULE_PROP);
    k = m3_put32(buf, k, 3U);
    k = m3_put32(buf, k, PULL_MIID_PULL); k = m3_put32(buf, k, 1U);
    k = m3_put32(buf, k, M3_MOD_PROP_PORT_INFO); k = m3_put32(buf, k, 8U);
    k = m3_put32(buf, k, 0U); k = m3_put32(buf, k, 1U);
    k = m3_put32(buf, k, PULL_MIID_CNV); k = m3_put32(buf, k, 1U);
    k = m3_put32(buf, k, M3_MOD_PROP_PORT_INFO); k = m3_put32(buf, k, 8U);
    k = m3_put32(buf, k, 1U); k = m3_put32(buf, k, 1U);
    k = m3_put32(buf, k, PULL_MIID_TDM); k = m3_put32(buf, k, 1U);
    k = m3_put32(buf, k, M3_MOD_PROP_PORT_INFO); k = m3_put32(buf, k, 8U);
    k = m3_put32(buf, k, 1U); k = m3_put32(buf, k, 0U);
    qb_end(buf, &k, p);

    /* MODULE_CONN: PULL->CNV, CNV->TDM */
    p = qb_begin(buf, &k, M3_APM_IID, M3_PARAM_MODULE_CONN);
    k = m3_put32(buf, k, 2U);
    k = m3_put32(buf, k, PULL_MIID_PULL); k = m3_put32(buf, k, 1U);
    k = m3_put32(buf, k, PULL_MIID_CNV);  k = m3_put32(buf, k, 2U);
    k = m3_put32(buf, k, PULL_MIID_CNV);  k = m3_put32(buf, k, 1U);
    k = m3_put32(buf, k, PULL_MIID_TDM);  k = m3_put32(buf, k, 2U);
    qb_end(buf, &k, p);
    m3_put32(buf, 12U, k - 16U);

    uint32_t st = 0xFFFFFFFFU;
    int rc = m3_gpr_cmd("pl open", M3_APM_IID, M3_APM_IID, M3_APM_CMD_GRAPH_OPEN, buf, k, &st, NULL, NULL);
    if (rc != 0) { klog_str(&g_Log, "pl open FAILED\n"); klog_flush(&g_Log, g_LogPath); return -2500; }
    g_PullGraphOpened = 1U;

    /* MAP pull ring (flags 0) + position page (flags 2) */
    uint64_t ringDma = g_PullRingPa | ((uint64_t)g_M3Msw << 32);
    uint64_t posDma  = g_PullPosPa  | ((uint64_t)g_M3Msw << 32);
    rc = m3_map_shared(ringDma, PULL_RING_BYTES, 0U, &g_PullRingHandle);
    if (rc != 0) { klog_str(&g_Log, "pl map ring FAILED\n"); klog_flush(&g_Log, g_LogPath); return -2501; }
    rc = m3_map_shared(posDma, PULL_POS_BYTES, 2U, &g_PullPosHandle);
    if (rc != 0) { klog_str(&g_Log, "pl map pos FAILED\n"); klog_flush(&g_Log, g_LogPath); return -2502; }

    /* SH_MEM_PULL_PUSH_CFG */
    uint8_t cfg[256];
    for (uint32_t i = 0; i < 256U; i++) cfg[i] = 0U;
    uint32_t ck = 16U, q;
    q = qb_begin(cfg, &ck, PULL_MIID_PULL, M3_PARAM_SH_MEM_PULL_PUSH_CFG);
    ck = m3_put32(cfg, ck, (uint32_t)(ringDma & 0xFFFFFFFFULL));
    ck = m3_put32(cfg, ck, (uint32_t)(ringDma >> 32));
    ck = m3_put32(cfg, ck, PULL_RING_BYTES);
    ck = m3_put32(cfg, ck, g_PullRingHandle);
    ck = m3_put32(cfg, ck, (uint32_t)(posDma & 0xFFFFFFFFULL));
    ck = m3_put32(cfg, ck, (uint32_t)(posDma >> 32));
    ck = m3_put32(cfg, ck, g_PullPosHandle);
    qb_end(cfg, &ck, q);
    m3_put32(cfg, 12U, ck - 16U);
    st = 0xFFFFFFFFU;
    rc = m3_gpr_cmd("pl ppcfg", M3_APM_IID, M3_APM_IID, M3_APM_CMD_SET_CFG, cfg, ck, &st, NULL, NULL);
    if (rc != 0) { klog_str(&g_Log, "pl ppcfg FAILED\n"); klog_flush(&g_Log, g_LogPath); return -2503; }

    /* TDM sink: 8 slots, 32-bit, slot_mask 0xFF (verified) */
    for (uint32_t i = 0; i < 256U; i++) cfg[i] = 0U;
    ck = 16U;
    q = qb_begin(cfg, &ck, PULL_MIID_TDM, M3_PARAM_TDM_INTF_CFG);
    ck = m3_put32(cfg, ck, M3_TDM_LPAIF_TYPE);
    ck = m3_put32(cfg, ck, M3_TDM_INTF_IDX);
    ck = m3_put16(cfg, ck, M3_TDM_SYNC_SRC);
    ck = m3_put16(cfg, ck, 1U);
    ck = m3_put32(cfg, ck, 0xFFU);
    ck = m3_put16(cfg, ck, 8U);
    ck = m3_put16(cfg, ck, 32U);
    ck = m3_put16(cfg, ck, 0U); ck = m3_put16(cfg, ck, 0U); ck = m3_put16(cfg, ck, 0U); ck = m3_put16(cfg, ck, 0U);
    qb_end(cfg, &ck, q);
    q = qb_begin(cfg, &ck, PULL_MIID_TDM, M3_PARAM_HW_EP_MF_CFG);
    ck = m3_put32(cfg, ck, M3_SAMPLE_RATE);
    ck = m3_put16(cfg, ck, 32U); ck = m3_put16(cfg, ck, 8U);
    ck = m3_put32(cfg, ck, M3_DATA_FORMAT_FIXED_POINT);
    qb_end(cfg, &ck, q);
    q = qb_begin(cfg, &ck, PULL_MIID_TDM, M3_PARAM_HW_EP_FS_FACTOR);
    ck = m3_put32(cfg, ck, 1U);
    qb_end(cfg, &ck, q);
    m3_put32(cfg, 12U, ck - 16U);
    st = 0xFFFFFFFFU;
    rc = m3_gpr_cmd("pl tdm", M3_APM_IID, M3_CLIENT_PORT, M3_APM_CMD_SET_CFG, cfg, ck, &st, NULL, NULL);
    if (rc != 0) { klog_str(&g_Log, "pl tdm FAILED\n"); klog_flush(&g_Log, g_LogPath); return -2504; }

    /* Pull endpoint media format: 8ch 32-bit 48 kHz (6ch was rejected by FW) */
    uint32_t fl = 0U;
    qb_pull_mf(cfg, PULL_MIID_PULL, 8U, &fl);
    st = 0xFFFFFFFFU;
    rc = m3_gpr_cmd("pl mf", PULL_MIID_PULL, M3_CLIENT_PORT, M3_APM_CMD_SET_CFG, cfg, fl, &st, NULL, NULL);
    if (rc != 0) { klog_str(&g_Log, "pl mf FAILED\n"); klog_flush(&g_Log, g_LogPath); return -2505; }

    /* PCM_CNV output format: 8ch 32-bit deinterleave=3 (verified) */
    qb_m3_pcmout(cfg, PULL_MIID_CNV, 8U, 3U, &fl);
    st = 0xFFFFFFFFU;
    rc = m3_gpr_cmd("pl fmtc", M3_APM_IID, M3_CLIENT_PORT, M3_APM_CMD_SET_CFG, cfg, fl, &st, NULL, NULL);
    if (rc != 0) { klog_str(&g_Log, "pl fmtc FAILED\n"); klog_flush(&g_Log, g_LogPath); return -2506; }

    /* PREPARE */
    {
        uint8_t gm[48]; uint32_t glen = pl_sg_list(gm);
        st = 0xFFFFFFFFU;
        rc = m3_gpr_cmd("pl prep", M3_APM_IID, M3_APM_IID, M3_APM_CMD_GRAPH_PREPARE, gm, glen, &st, NULL, NULL);
        if (rc != 0) { klog_str(&g_Log, "pl prep FAILED\n"); klog_flush(&g_Log, g_LogPath); return -2507; }
    }
    g_PullGraphPrepared = 1U;
    klog_str(&g_Log, "pl graph ready (pull 8ch dma)\n");
    klog_flush(&g_Log, g_LogPath);
    return 0;
}

static int pl_graph_start(void) {
    uint8_t gm[48]; uint32_t glen = pl_sg_list(gm); uint32_t st = 0xFFFFFFFFU;
    int rc = m3_gpr_cmd("pl gstart", M3_APM_IID, M3_APM_IID, M3_APM_CMD_GRAPH_START, gm, glen, &st, NULL, NULL);
    if (rc == 0) g_PullGraphStarted = 1U;
    return rc;
}

/* ---------------- ring feed helpers (pump thread only) ---------------- */
static void pl_ring_write_block(const uint32_t *src) {
    uint32_t off = g_PullProdBytes % PULL_RING_BYTES;
    volatile uint8_t *r = (volatile uint8_t *)g_PullRingVa;
    const uint8_t *s8 = (const uint8_t *)src;
    uint32_t first = PULL_RING_BYTES - off;
    if (first > PULL_BLK_BYTES) first = PULL_BLK_BYTES;
    for (uint32_t i = 0; i < first; i++) r[off + i] = s8[i];
    for (uint32_t i = first; i < PULL_BLK_BYTES; i++) r[i - first] = s8[i];
    __sync_synchronize();
    g_PullProdBytes += PULL_BLK_BYTES;
}

static void pl_write_zero_block(void) {
    uint32_t off = g_PullProdBytes % PULL_RING_BYTES;
    volatile uint8_t *r = (volatile uint8_t *)g_PullRingVa;
    uint32_t first = PULL_RING_BYTES - off;
    if (first > PULL_BLK_BYTES) first = PULL_BLK_BYTES;
    for (uint32_t i = 0; i < first; i++) r[off + i] = 0U;
    for (uint32_t i = first; i < PULL_BLK_BYTES; i++) r[i - first] = 0U;
    __sync_synchronize();
    g_PullProdBytes += PULL_BLK_BYTES;
}

/* Read 480 frames (2ch int32) from WaveRT ring, run crossover DSP, write 480x8 slots. */
static void pl_fill_audio_block(int fadeIn) {
    if (!g_InRingVa || g_InRingBytes < 4096U) { pl_write_zero_block(); return; }
    uint32_t readOff = (uint32_t)(g_StreamPlayed % (uint64_t)g_InRingBytes);
    for (uint32_t f = 0; f < PULL_BLK_FRAMES; f++) {
        uint32_t o0 = (readOff + f * 8U) % g_InRingBytes;
        uint32_t o1 = (readOff + f * 8U + 4U) % g_InRingBytes;
        int32_t l = (int32_t)((uint32_t)*(volatile uint32_t *)(g_InRingVa + o0));
        int32_t r = (int32_t)((uint32_t)*(volatile uint32_t *)(g_InRingVa + o1));
        *(volatile uint32_t *)(g_InRingVa + o0) = 0U;
        *(volatile uint32_t *)(g_InRingVa + o1) = 0U;
        g_PlInQ28[f * 2U + 0U] = l >> PULL_Q28_SHIFT;
        g_PlInQ28[f * 2U + 1U] = r >> PULL_Q28_SHIFT;
    }
    PadAudioDspRuntime rt = { (uint32_t)(g_StrVolPct * 10), 0, (uint32_t)(g_StrMute != 0), 500U, 0U, 0 };
    pad_audio_dsp_process_speaker(&g_Dsp, g_PlInQ28, g_PlOutTdm, PULL_BLK_FRAMES, &rt, fadeIn, 0);
    pl_ring_write_block((const uint32_t *)g_PlOutTdm);
    g_StreamPlayed += PULL_IN_BYTES;
}

/* Dedicated PASSIVE thread: polls HW position, feeds ring, owns amp power & DSP. */
static VOID pull_pump_main(PVOID ctx) {
    (void)ctx;
    uint32_t state = 0U;   /* 0=off, 1=armed(DMA on silence, amps off), 2=running, 3=draining */
    uint32_t lastIdx = 0U;
    uint32_t zeroCnt = 0U, drainTarget = 0U, drainWait = 0U;
    int firstAudio = 0;

    while (!g_PullExit) {
        if (g_PullPosVa) {
            PULL_POS_BUF *pb = (PULL_POS_BUF *)g_PullPosVa;
            uint32_t idx = pb->Index;
            if (idx < PULL_RING_BYTES) {
                uint32_t d = (idx >= lastIdx) ? (idx - lastIdx) : (PULL_RING_BYTES - lastIdx + idx);
                if (d > 0U && d < (PULL_RING_BYTES / 2U)) { g_PullHwBytes += d; lastIdx = idx; }
                else if (d >= (PULL_RING_BYTES / 2U)) { lastIdx = idx; }
            }
        }
        int wantRun = (g_PullWantRun != 0);

        if (state == 0U) {
            if (wantRun) {
                if (pl_graph_start() == 0) {
                    state = 1U;
                    klog_str(&g_Log, "pl: dma started (silence armed)\n"); klog_flush(&g_Log, g_LogPath);
                } else {
                    __atomic_store_n(&g_PullWantRun, 0L, __ATOMIC_RELEASE);
                    klog_str(&g_Log, "pl: GRAPH_START failed\n"); klog_flush(&g_Log, g_LogPath);
                }
            }
        } else if (state == 1U) {
            if (wantRun && g_PullHwBytes >= PULL_BLK_BYTES) {
                if (g_PlSilentOnly) {
                    state = 2U; firstAudio = 1; zeroCnt = 0U;
                } else {
                    if (!g_PullAmpUp) {
                        g_PullAmpUp = aw_power_up_clean(0U);
                        g_StreamUpMask = g_PullAmpUp;
                        pad_audio_dsp_reset_filters(&g_Dsp);
                    }
                    state = 2U; firstAudio = 1; zeroCnt = 0U;
                    klog_str(&g_Log, "pl: amps up mask="); klog_hex32(&g_Log, g_PullAmpUp);
                    klog_str(&g_Log, " hw="); klog_u32(&g_Log, g_PullHwBytes); klog_nl(&g_Log);
                    klog_flush(&g_Log, g_LogPath);
                }
            }
        } else if (state == 2U) {
            if (!wantRun) { state = 3U; zeroCnt = 0U; drainWait = 0U; }
        } else if (state == 3U) {
            if (zeroCnt >= 2U) {
                if ((int32_t)(g_PullHwBytes - drainTarget) >= 0) {
                    if (g_PullAmpUp) { aw_power_down_clean(g_PullAmpUp); g_PullAmpUp = 0U; g_StreamUpMask = 0U; }
                    state = 1U;
                    klog_str(&g_Log, "pl: amps down (silence drained) hw="); klog_u32(&g_Log, g_PullHwBytes); klog_nl(&g_Log);
                    klog_flush(&g_Log, g_LogPath);
                } else if (++drainWait > 600U) {
                    if (g_PullAmpUp) { aw_power_down_clean(g_PullAmpUp); g_PullAmpUp = 0U; g_StreamUpMask = 0U; }
                    state = 1U;
                    klog_str(&g_Log, "pl: amps down (drain timeout)\n"); klog_flush(&g_Log, g_LogPath);
                }
            }
        }

        /* feed while there is a full block of free space ahead of the HW read pointer */
        for (uint32_t guard = 0U; guard < 12U; guard++) {
            uint32_t used = g_PullProdBytes - g_PullHwBytes;
            if (used > PULL_RING_BYTES) used = PULL_RING_BYTES;
            if ((PULL_RING_BYTES - used) < PULL_BLK_BYTES) break;
            if (state == 2U) {
                int fi = firstAudio; firstAudio = 0;
                pl_fill_audio_block(fi);
            } else if (state == 3U) {
                pl_write_zero_block();
                zeroCnt++;
                if (zeroCnt == 2U) drainTarget = g_PullProdBytes;
            } else {
                pl_write_zero_block();
            }
        }

        LARGE_INTEGER tmo; tmo.QuadPart = -20000LL; /* 2 ms */
        (void)KeWaitForSingleObject(&g_PullWake, Executive, KernelMode, FALSE, &tmo);
    }

    if (g_PullAmpUp) { aw_power_down_clean(g_PullAmpUp); g_PullAmpUp = 0U; g_StreamUpMask = 0U; }
    klog_str(&g_Log, "pl: pump exit\n"); klog_flush(&g_Log, g_LogPath);
    PsTerminateSystemThread(STATUS_SUCCESS);
}

static int stream_ensure_init(void) {
    static const uint32_t need[] = { 1U,2U,3U,4U,5U,6U,7U,8U,9U,10U,13U,14U,15U,16U,17U,18U };
    ADSP_STAGE_OUT tmp;
    for (uint32_t i = 0; i < (uint32_t)(sizeof(need) / sizeof(need[0])); i++) {
        uint32_t s = need[i];
        if ((g_DoneMask & (1U << s)) != 0U) continue;
        for (uint32_t k = 0; k < sizeof(tmp); k++) ((uint8_t *)&tmp)[k] = 0U;
        int rc = run_stage(s, 0U, &tmp);
        if (rc != 0) {
            klog_str(&g_Log, "m4u ensure fail stage="); klog_u32(&g_Log, s);
            klog_str(&g_Log, " rc="); klog_i32(&g_Log, rc); klog_nl(&g_Log);
            klog_flush(&g_Log, g_LogPath);
            return rc;
        }
    }
    if (!g_M3SmmuActive) {
        for (uint32_t k = 0; k < sizeof(tmp); k++) ((uint8_t *)&tmp)[k] = 0U;
        int rc = run_stage(19U, 0x0BU, &tmp);
        if (rc != 0) return rc;
    }
    if (!g_M3ClocksOn || !g_M3CoreVoted) {
        for (uint32_t k = 0; k < sizeof(tmp); k++) ((uint8_t *)&tmp)[k] = 0U;
        int rc = run_stage(20U, 0U, &tmp);
        if (rc != 0) return rc;
    }
    return 0;
}

static int stream_close(void);
static int stream_open(uint64_t ringPa, uint32_t ringSize, uint32_t atten) {
    (void)atten;
    if (ringSize < STREAM_OPEN_MIN_BYTES || ringSize > 0x200000U) return -2401;
    if (g_StreamOpened && g_StreamRingPa == ringPa && g_StreamRingSize == (ringSize & ~7U)) return 0;
    if (g_StreamOpened) (void)stream_close();

    int rc = stream_ensure_init();
    if (rc != 0) return rc;

    PHYSICAL_ADDRESS ppa; ppa.QuadPart = (LONGLONG)ringPa;
    uint8_t *ringVa = (uint8_t *)MmMapIoSpace(ppa, ringSize, MmNonCached);
    if (!ringVa) return -2402;

    PHYSICAL_ADDRESS lo, hi, bnd;
    lo.QuadPart = 0LL; hi.QuadPart = 0xFFFFFFFFLL; bnd.QuadPart = 0LL;
    uint8_t *plRing = (uint8_t *)MmAllocateContiguousMemorySpecifyCache(PULL_RING_BYTES, lo, hi, bnd, MmNonCached);
    uint8_t *plPos  = (uint8_t *)MmAllocateContiguousMemorySpecifyCache(PULL_POS_BYTES, lo, hi, bnd, MmNonCached);
    if (!plRing || !plPos) {
        if (plRing) MmFreeContiguousMemory(plRing);
        if (plPos) MmFreeContiguousMemory(plPos);
        MmUnmapIoSpace(ringVa, ringSize);
        return -2403;
    }
    for (uint32_t i = 0; i < PULL_RING_BYTES; i++) plRing[i] = 0U;
    for (uint32_t i = 0; i < PULL_POS_BYTES; i++) plPos[i] = 0U;

    g_InRingVa = ringVa;
    g_InRingBytes = ringSize & ~7U;
    g_PullRingVa = plRing;
    g_PullRingPa = (uint64_t)MmGetPhysicalAddress(plRing).QuadPart;
    g_PullPosVa = plPos;
    g_PullPosPa = (uint64_t)MmGetPhysicalAddress(plPos).QuadPart;
    g_PullRingHandle = 0U; g_PullPosHandle = 0U;
    g_PullGraphOpened = 0U; g_PullGraphPrepared = 0U; g_PullGraphStarted = 0U;
    g_PullAmpUp = 0U; g_StreamUpMask = 0U;
    g_StreamRingPa = ringPa; g_StreamRingSize = g_InRingBytes;
    g_StreamPlayed = 0ULL;
    g_PullHwBytes = 0U;
    g_PullProdBytes = PULL_RING_BYTES;   /* ring prefilled with 80 ms of silence */

    pad_audio_dsp_init(&g_Dsp);
    {
        PadAudioDspParams p;
        pad_audio_dsp_default_params(&p);
        p.preset = PAD_DSP_PRESET_FLAT;
        p.xover_idx = PAD_DSP_XOVER_2800;
        p.spatial = 0; p.bass = 0; p.loudness = 0; p.mbdrc = 0;
        p.spin_deg = 0; p.solo_mask = 0; p.woofer_trim_q4 = 0; p.tweeter_trim_q4 = 0;
        pad_audio_dsp_set_params(&g_Dsp, &p);
    }

    rc = pl_graph_open_and_cfg();
    if (rc != 0) goto fail;

    KeInitializeEvent(&g_PullWake, SynchronizationEvent, FALSE);
    g_PushWakeEvt = &g_PullWake;
    g_PullExit = 0;
    g_PullWantRun = 0;
    {
        HANDLE th = NULL;
        NTSTATUS nts = PsCreateSystemThread(&th, 0x1FFFFFU, NULL, NULL, NULL, pull_pump_main, NULL);
        if (!NT_SUCCESS(nts)) { g_PushWakeEvt = NULL; rc = -2404; goto fail; }
        g_PullThreadHandle = th;
    }
    g_StreamOpened = 1U;
    g_StreamOn = 0U;
    klog_str(&g_Log, "pull stream open OK inRing="); klog_u32(&g_Log, g_InRingBytes);
    klog_str(&g_Log, " pullRingPa="); klog_hex32(&g_Log, (uint32_t)g_PullRingPa); klog_nl(&g_Log);
    klog_flush(&g_Log, g_LogPath);
    return 0;

fail:
    {
        uint8_t h[4]; uint32_t st = 0xFFFFFFFFU;
        if (g_PullRingHandle) {
            m3_put32(h, 0U, g_PullRingHandle);
            (void)m3_gpr_cmd("pl unmr", M3_APM_IID, M3_APM_IID, M3_APM_CMD_SHARED_MEM_UNMAP, h, 4U, &st, NULL, NULL);
            g_PullRingHandle = 0U; st = 0xFFFFFFFFU;
        }
        if (g_PullPosHandle) {
            m3_put32(h, 0U, g_PullPosHandle);
            (void)m3_gpr_cmd("pl unmp", M3_APM_IID, M3_APM_IID, M3_APM_CMD_SHARED_MEM_UNMAP, h, 4U, &st, NULL, NULL);
            g_PullPosHandle = 0U; st = 0xFFFFFFFFU;
        }
        if (g_PullGraphOpened) {
            uint8_t gm[48]; uint32_t glen = pl_sg_list(gm);
            (void)m3_gpr_cmd("pl cls2", M3_APM_IID, M3_APM_IID, M3_APM_CMD_GRAPH_CLOSE, gm, glen, &st, NULL, NULL);
            g_PullGraphOpened = 0U; g_PullGraphPrepared = 0U;
        }
    }
    if (g_PullRingVa) { MmFreeContiguousMemory(g_PullRingVa); g_PullRingVa = NULL; g_PullRingPa = 0ULL; }
    if (g_PullPosVa) { MmFreeContiguousMemory(g_PullPosVa); g_PullPosVa = NULL; g_PullPosPa = 0ULL; }
    if (g_InRingVa) { MmUnmapIoSpace(g_InRingVa, ringSize); g_InRingVa = NULL; }
    g_InRingBytes = 0U; g_StreamRingPa = 0ULL; g_StreamRingSize = 0U;
    klog_flush(&g_Log, g_LogPath);
    return rc;
}

/* Flag-only transitions: SAFE at ANY IRQL <= DISPATCH_LEVEL. */
static int stream_start(uint32_t atten) {
    (void)atten;
    if (!g_StreamOpened || !g_PullThreadHandle) return -2410;
    __atomic_store_n(&g_PullWantRun, 1L, __ATOMIC_RELEASE);
    __atomic_store_n(&g_StreamOn, 1U, __ATOMIC_RELEASE);
    if (g_PushWakeEvt) (void)KeSetEvent(g_PushWakeEvt, IO_NO_INCREMENT, FALSE);
    return 0;
}

static int stream_stop(void) {
    __atomic_store_n(&g_PullWantRun, 0L, __ATOMIC_RELEASE);
    __atomic_store_n(&g_StreamOn, 0U, __ATOMIC_RELEASE);
    if (g_PushWakeEvt) (void)KeSetEvent(g_PushWakeEvt, IO_NO_INCREMENT, FALSE);
    return 0;
}

static int stream_close(void) {
    if (!g_StreamOpened) return 0;
    __atomic_store_n(&g_PullWantRun, 0L, __ATOMIC_RELEASE);
    __atomic_store_n(&g_StreamOn, 0U, __ATOMIC_RELEASE);
    if (g_PushWakeEvt) (void)KeSetEvent(g_PushWakeEvt, IO_NO_INCREMENT, FALSE);

    if (g_PullThreadHandle) {
        __atomic_store_n(&g_PullExit, 1L, __ATOMIC_RELEASE);
        if (g_PushWakeEvt) (void)KeSetEvent(g_PushWakeEvt, IO_NO_INCREMENT, FALSE);
        PVOID thObj = NULL;
        if (NT_SUCCESS(ObReferenceObjectByHandle(g_PullThreadHandle, 0x1FFFFFU, NULL, KernelMode, &thObj, NULL)) && thObj) {
            LARGE_INTEGER tmo; tmo.QuadPart = -30000000LL;
            (void)KeWaitForSingleObject(thObj, Executive, KernelMode, FALSE, &tmo);
            ObfDereferenceObject(thObj);
        }
        (void)ZwClose(g_PullThreadHandle);
        g_PullThreadHandle = NULL;
        g_PushWakeEvt = NULL;
    }
    if (g_PullAmpUp || g_StreamUpMask) {
        aw_power_down_clean(g_PullAmpUp | g_StreamUpMask);
        g_PullAmpUp = 0U; g_StreamUpMask = 0U;
    }

    uint8_t gm[48]; uint32_t glen = pl_sg_list(gm); uint32_t st = 0xFFFFFFFFU;
    if (g_PullGraphStarted) {
        (void)m3_gpr_cmd("pl cls stop", M3_APM_IID, M3_APM_IID, M3_APM_CMD_GRAPH_STOP, gm, glen, &st, NULL, NULL);
        g_PullGraphStarted = 0U; st = 0xFFFFFFFFU;
    }
    if (g_PullGraphOpened) {
        (void)m3_gpr_cmd("pl close", M3_APM_IID, M3_APM_IID, M3_APM_CMD_GRAPH_CLOSE, gm, glen, &st, NULL, NULL);
        g_PullGraphOpened = 0U; g_PullGraphPrepared = 0U; st = 0xFFFFFFFFU;
    }
    if (g_PullRingHandle) {
        uint8_t h[4]; m3_put32(h, 0U, g_PullRingHandle);
        (void)m3_gpr_cmd("pl unmap ring", M3_APM_IID, M3_APM_IID, M3_APM_CMD_SHARED_MEM_UNMAP, h, 4U, &st, NULL, NULL);
        g_PullRingHandle = 0U; st = 0xFFFFFFFFU;
    }
    if (g_PullPosHandle) {
        uint8_t h[4]; m3_put32(h, 0U, g_PullPosHandle);
        (void)m3_gpr_cmd("pl unmap pos", M3_APM_IID, M3_APM_IID, M3_APM_CMD_SHARED_MEM_UNMAP, h, 4U, &st, NULL, NULL);
        g_PullPosHandle = 0U;
    }
    if (g_InRingVa && g_StreamRingSize) { MmUnmapIoSpace(g_InRingVa, g_StreamRingSize); g_InRingVa = NULL; }
    if (g_PullRingVa) { MmFreeContiguousMemory(g_PullRingVa); g_PullRingVa = NULL; g_PullRingPa = 0ULL; }
    if (g_PullPosVa) { MmFreeContiguousMemory(g_PullPosVa); g_PullPosVa = NULL; g_PullPosPa = 0ULL; }
    g_InRingBytes = 0U;
    g_StreamOpened = 0U; g_StreamOn = 0U; g_StreamRingPa = 0ULL; g_StreamRingSize = 0U;
    klog_str(&g_Log, "pull stream close done\n");
    klog_flush(&g_Log, g_LogPath);
    return 0;
}

/* Position read: pure cached counters, safe at ANY IRQL. */
static void stream_pos(ADSP_STREAM_POS_OUT *o) {
    uint64_t pl = __atomic_load_n(&g_StreamPlayed, __ATOMIC_RELAXED);
    o->play_lo = (uint32_t)(pl & 0xFFFFFFFFULL);
    o->play_hi = (uint32_t)(pl >> 32);
    o->index = __atomic_load_n(&g_PullHwBytes, __ATOMIC_RELAXED);
    o->state = __atomic_load_n(&g_StreamOn, __ATOMIC_RELAXED);
}

static int stream_set_vol(uint32_t v) {
    uint32_t pct = v & 0xFFFFU;
    if (pct > 100U) pct = 100U;
    __atomic_store_n(&g_StrVolPct, (LONG)pct, __ATOMIC_RELEASE);
    __atomic_store_n(&g_StrMute, (LONG)((v >> 16) & 1U), __ATOMIC_RELEASE);
    return 0;
}

/* Silent pull-engine self test: fake WaveRT ring, amps stay OFF (g_PlSilentOnly=1). */
static int stage24_pull_silent_selftest(uint32_t arg) {
    (void)arg;
    if (g_StreamOpened) return -2490;
    aw_power_down_clean(0x3FU);
    PHYSICAL_ADDRESS lo, hi, bnd;
    lo.QuadPart = 0LL; hi.QuadPart = 0xFFFFFFFFLL; bnd.QuadPart = 0LL;
    uint8_t *fake = (uint8_t *)MmAllocateContiguousMemorySpecifyCache(32768U, lo, hi, bnd, MmNonCached);
    if (!fake) return -2480;
    for (uint32_t i = 0; i < 32768U; i++) fake[i] = 0U;
    uint64_t pa = (uint64_t)MmGetPhysicalAddress(fake).QuadPart;

    g_PlSilentOnly = 1U;
    int rc = stream_open(pa, 32768U, 0U);
    if (rc == 0) rc = stream_start(0U);
    if (rc == 0) {
        for (uint32_t t = 0; t < 10U; t++) {
            sleep_ms(50U);
            ADSP_STREAM_POS_OUT po; stream_pos(&po);
            uint64_t played = ((uint64_t)po.play_hi << 32) | po.play_lo;
            klog_str(&g_Log, "s24 t="); klog_u32(&g_Log, t * 50U);
            klog_str(&g_Log, " playedB="); klog_u32(&g_Log, (uint32_t)played);
            klog_str(&g_Log, " hwB="); klog_u32(&g_Log, po.index);
            klog_str(&g_Log, " st="); klog_u32(&g_Log, po.state); klog_nl(&g_Log);
            klog_flush(&g_Log, g_LogPath);
        }
        ADSP_STREAM_POS_OUT po; stream_pos(&po);
        uint64_t played = ((uint64_t)po.play_hi << 32) | po.play_lo;
        g_S24DoneCount = (uint32_t)(played >> 10); /* KB consumed from fake ring */
        rc = (played > 0U) ? 0 : -2481;
    }
    (void)stream_stop();
    sleep_ms(150U);
    (void)stream_close();
    g_PlSilentOnly = 0U;
    MmFreeContiguousMemory(fake);
    aw_power_down_clean(0x3FU);
    klog_str(&g_Log, "s24 silent pull selftest rc="); klog_i32(&g_Log, rc);
    klog_str(&g_Log, " kB="); klog_u32(&g_Log, g_S24DoneCount); klog_nl(&g_Log);
    klog_flush(&g_Log, g_LogPath);
    return rc;
}

/* ------------------------------------------------------------------ */
/* WDM plumbing                                                        */
/* ------------------------------------------------------------------ */
static NTSTATUS AdspCreateClose(PDEVICE_OBJECT Dev, PIRP Irp) {
    (void)Dev;
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS AdspDeviceControl(PDEVICE_OBJECT Dev, PIRP Irp) {
    (void)Dev;
    PIO_STACK_LOCATION sl = IoGetCurrentIrpStackLocation(Irp);
    ULONG code = sl->Parameters.DeviceIoControl.IoControlCode;
    ULONG inLen = sl->Parameters.DeviceIoControl.InputBufferLength;
    ULONG outLen = sl->Parameters.DeviceIoControl.OutputBufferLength;
    PVOID buf = Irp->AssociatedIrp.SystemBuffer;
    NTSTATUS st = STATUS_SUCCESS;
    ULONG_PTR info = 0;

    if (code == IOCTL_ADSP_GET_STATUS) {
        if (!buf || outLen < sizeof(ADSP_STATUS_OUT)) {
            st = STATUS_BUFFER_TOO_SMALL;
        } else {
            fill_status((ADSP_STATUS_OUT *)buf);
            info = sizeof(ADSP_STATUS_OUT);
        }
    } else if (code == IOCTL_ADSP_RUN_STAGE) {
        if (!buf || inLen < 4U || outLen < sizeof(ADSP_STAGE_OUT)) {
            st = STATUS_BUFFER_TOO_SMALL;
        } else if (__sync_val_compare_and_swap(&g_Busy, 0, 1) != 0) {
            st = STATUS_DEVICE_BUSY;
        } else {
            uint32_t stage = *(uint32_t *)buf;
            uint32_t arg = (inLen >= 8U) ? ((uint32_t *)buf)[1] : 0U;
            memset(buf, 0, sizeof(ADSP_STAGE_OUT));
            (void)run_stage(stage, arg, (ADSP_STAGE_OUT *)buf);
            info = sizeof(ADSP_STAGE_OUT);
            __sync_lock_release(&g_Busy);
        }
    } else if (code == IOCTL_ADSP_STREAM_OPEN) {
        if (!buf || inLen < sizeof(ADSP_STREAM_OPEN_IN) || outLen < sizeof(ADSP_STREAM_OUT)) {
            st = STATUS_BUFFER_TOO_SMALL;
        } else if (__sync_val_compare_and_swap(&g_Busy, 0, 1) != 0) {
            st = STATUS_DEVICE_BUSY;
        } else {
            ADSP_STREAM_OPEN_IN in = *(ADSP_STREAM_OPEN_IN *)buf;
            uint64_t pa = ((uint64_t)in.ring_pa_hi << 32) | (uint64_t)in.ring_pa_lo;
            int rc = stream_open(pa, in.ring_size, in.atten);
            ADSP_STREAM_OUT *o = (ADSP_STREAM_OUT *)buf;
            o->rc = rc; o->state = g_StreamOpened; o->ring_size = g_StreamRingSize; o->up_mask = 0U;
            info = sizeof(ADSP_STREAM_OUT);
            __sync_lock_release(&g_Busy);
        }
    } else if (code == IOCTL_ADSP_STREAM_START) {
        if (!buf || inLen < 4U || outLen < sizeof(ADSP_STREAM_OUT)) {
            st = STATUS_BUFFER_TOO_SMALL;
        } else {
            uint32_t atten = *(uint32_t *)buf;
            int rc = stream_start(atten);
            ADSP_STREAM_OUT *o = (ADSP_STREAM_OUT *)buf;
            o->rc = rc; o->state = g_StreamOn; o->ring_size = g_StreamRingSize; o->up_mask = g_StreamUpMask;
            info = sizeof(ADSP_STREAM_OUT);
        }
    } else if (code == IOCTL_ADSP_STREAM_STOP) {
        if (!buf || outLen < sizeof(ADSP_STREAM_OUT)) {
            st = STATUS_BUFFER_TOO_SMALL;
        } else {
            int rc = stream_stop();
            ADSP_STREAM_OUT *o = (ADSP_STREAM_OUT *)buf;
            o->rc = rc; o->state = g_StreamOn; o->ring_size = g_StreamRingSize; o->up_mask = g_StreamUpMask;
            info = sizeof(ADSP_STREAM_OUT);
        }
    } else if (code == IOCTL_ADSP_STREAM_CLOSE) {
        if (!buf || outLen < sizeof(ADSP_STREAM_OUT)) {
            st = STATUS_BUFFER_TOO_SMALL;
        } else if (__sync_val_compare_and_swap(&g_Busy, 0, 1) != 0) {
            st = STATUS_DEVICE_BUSY;
        } else {
            int rc = stream_close();
            ADSP_STREAM_OUT *o = (ADSP_STREAM_OUT *)buf;
            o->rc = rc; o->state = g_StreamOn; o->ring_size = g_StreamRingSize; o->up_mask = g_StreamUpMask;
            info = sizeof(ADSP_STREAM_OUT);
            __sync_lock_release(&g_Busy);
        }
    } else if (code == IOCTL_ADSP_STREAM_VOL) {
        if (!buf || inLen < 4U || outLen < sizeof(ADSP_STREAM_OUT)) {
            st = STATUS_BUFFER_TOO_SMALL;
        } else {
            uint32_t pct = *(uint32_t *)buf;
            (void)stream_set_vol(pct);
            ADSP_STREAM_OUT *o = (ADSP_STREAM_OUT *)buf;
            o->rc = 0; o->state = pct; o->ring_size = g_StreamRingSize; o->up_mask = g_StreamUpMask;
            info = sizeof(ADSP_STREAM_OUT);
        }
    } else if (code == IOCTL_ADSP_STREAM_POS) {
        if (!buf || outLen < sizeof(ADSP_STREAM_POS_OUT)) {
            st = STATUS_BUFFER_TOO_SMALL;
        } else {
            ADSP_STREAM_POS_OUT *o = (ADSP_STREAM_POS_OUT *)buf;
            stream_pos(o);
            info = sizeof(ADSP_STREAM_POS_OUT);
        }
    } else {
        st = STATUS_INVALID_DEVICE_REQUEST;
    }

    Irp->IoStatus.Status = st;
    Irp->IoStatus.Information = info;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return st;
}

static NTSTATUS AdspPassThrough(PDEVICE_OBJECT Dev, PIRP Irp) {
    ADSP_EXT *e = (ADSP_EXT *)Dev->DeviceExtension;
    IoSkipCurrentIrpStackLocation(Irp);
    return IoCallDriver(e->lower, Irp);
}

static NTSTATUS AdspPnp(PDEVICE_OBJECT Dev, PIRP Irp) {
    ADSP_EXT *e = (ADSP_EXT *)Dev->DeviceExtension;
    PIO_STACK_LOCATION sl = IoGetCurrentIrpStackLocation(Irp);
    UCHAR minor = sl->MinorFunction;

    if (minor == IRP_MN_START_DEVICE) {
        NTSTATUS st = STATUS_UNSUCCESSFUL;
        if (IoForwardIrpSynchronously(e->lower, Irp)) {
            st = Irp->IoStatus.Status;
            if (NT_SUCCESS(st) && !e->started) {
                e->started = TRUE;
                /* NEVER auto-run M1 on PnP start. Only log and flush. */
                klog_reset(&g_Log);
                klog_str(&g_Log, "TB710ADSP v1.0.0.31 staged driver started (idle; IOCTL stages only)\r\n");
                klog_flush(&g_Log, g_LogPath);
            }
        }
        Irp->IoStatus.Status = st;
        Irp->IoStatus.Information = 0;
        IoCompleteRequest(Irp, IO_NO_INCREMENT);
        return st;
    }

    if (minor == IRP_MN_REMOVE_DEVICE) {
        free_metas();
        UNICODE_STRING sym;
        RtlInitUnicodeString(&sym, g_SymLink);
        IoDeleteSymbolicLink(&sym);
        IoSkipCurrentIrpStackLocation(Irp);
        NTSTATUS st = IoCallDriver(e->lower, Irp);
        IoDetachDevice(e->lower);
        IoDeleteDevice(Dev);
        return st;
    }

    IoSkipCurrentIrpStackLocation(Irp);
    return IoCallDriver(e->lower, Irp);
}

static NTSTATUS AdspAddDevice(PDRIVER_OBJECT Drv, PDEVICE_OBJECT Pdo) {
    UNICODE_STRING dev_name, sym_name;
    RtlInitUnicodeString(&dev_name, g_DevName);
    RtlInitUnicodeString(&sym_name, g_SymLink);
    PDEVICE_OBJECT fdo = NULL;
    NTSTATUS st = IoCreateDevice(Drv, sizeof(ADSP_EXT), &dev_name, FILE_DEVICE_UNKNOWN, FILE_DEVICE_SECURE_OPEN, FALSE, &fdo);
    if (!NT_SUCCESS(st)) return st;
    ADSP_EXT *e = (ADSP_EXT *)fdo->DeviceExtension;
    e->fdo = fdo;
    e->pdo = Pdo;
    e->lower = IoAttachDeviceToDeviceStack(fdo, Pdo);
    if (!e->lower) { IoDeleteDevice(fdo); return STATUS_NO_SUCH_DEVICE; }
    (void)IoCreateSymbolicLink(&sym_name, &dev_name);
    fdo->Flags |= DO_BUFFERED_IO | DO_POWER_PAGABLE;
    fdo->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}

static VOID AdspUnload(PDRIVER_OBJECT Drv) { (void)Drv; free_metas(); }

NTSTATUS DriverEntry(PDRIVER_OBJECT Drv, PUNICODE_STRING RegPath) {
    (void)RegPath;
    Drv->DriverUnload = AdspUnload;
    Drv->DriverExtension->AddDevice = AdspAddDevice;
    for (int i = 0; i <= IRP_MJ_MAXIMUM_FUNCTION; i++) Drv->MajorFunction[i] = AdspPassThrough;
    Drv->MajorFunction[IRP_MJ_CREATE] = AdspCreateClose;
    Drv->MajorFunction[IRP_MJ_CLOSE] = AdspCreateClose;
    Drv->MajorFunction[IRP_MJ_PNP] = AdspPnp;
    Drv->MajorFunction[IRP_MJ_DEVICE_CONTROL] = AdspDeviceControl;
    return STATUS_SUCCESS;
}
