/*
 * caihongtouch.sys — Native Windows 11 ARM64 WDM HID Multi-Touch Minidriver
 * for OnePlus Pad Pro (caihong / OPD2513 / SM8650).
 * Ported from Lenovo TB710FU tb710touch.c (same SoC, same NT36532 wiring);
 * diffs: resolution 3000x2120, firmware from caihong /odm/firmware/tp/23926/
 * FW_NT36532_HUAXING.img (FwUp 0x50-byte header stripped), ids/names.
 *
 * Hardware:
 *   - Novatek NT36532 TDDI touch IC (3000x2120 super-resolution 10x -> 30000x21200)
 *   - Qualcomm GENI QUPv3 Wrap1 SE4 SPI @ 0x00A90000 (DMA mode, SMMU SID 0xA3)
 *   - TLMM GPIO 161 = RESX (0x0F1A1000), GPIO 162 = INT (0x0F1A2000)
 *   - Firmware embedded from FW_NT36532_HUAXING.img +0x50 (HW-CRC cascade download)
 */

#include "wdm_arm64.h"
#include "nvt_fw_blob.h"

#define SE4_PHYS           0x00A90000ULL
#define TLMM_GPIO161_PHYS  0x0F1A1000ULL
#define TLMM_GPIO162_PHYS  0x0F1A2000ULL

/* SM8650 (pineapple) QUP1 SE4 bring-up resources - caihong UEFI never touches SE4 */
#define GCC_PHYS           0x00100000ULL
#define GCC_MAP_SIZE       0x00054000u   /* covers 0x52020 (gpll0) and 0x183c8 (s4 rcg) */
#define TLMM_SPI48_PHYS    0x0F030000ULL /* GPIO48..51 = qup1_se4 MISO/MOSI/CLK/CS */
#define SMMU_PHYS          0x15000000ULL
#define SMMU_MAP_SIZE      0x000D0000u
#define SE4_SMMU_SID       0x00A3u

#define DMA_ALLOC_SIZE     8192u
#define DMA_TX_OFF         0u
#define DMA_RX_OFF         4096u
#define NVT_XFER_CHUNK     2048u

#define NVT_SUPER_RES_N    10u
#define TOUCH_MAX_WIDTH    (3000u * NVT_SUPER_RES_N)  /* 30000 */
#define TOUCH_MAX_HEIGHT   (2120u * NVT_SUPER_RES_N)  /* 21200 */
#define TOUCH_MAX_FINGERS  10u
#define POINT_DATA_LEN     108u
#define POINT_CHECKSUM_LEN 65u

/* Novatek NT36532 register addresses (identical for cascade and single maps) */
#define NVT_ENG_RST_ADDR          0x7FFF80u
#define NVT_CHIP_VER_TRIM_ADDR    0x1FB104u
#define NVT_ENB_CASC_ADDR         0x1FB12Cu
#define NVT_SWRST_SIF_ADDR        0x1FB43Eu
#define NVT_G_ILM_CHECKSUM_ADDR   0x1FB500u
#define NVT_G_DLM_CHECKSUM_ADDR   0x1FB504u
#define NVT_BOOT_RDY_ADDR         0x1FB50Du
#define NVT_ILM_LENGTH_ADDR       0x1FB518u
#define NVT_R_ILM_CHECKSUM_ADDR   0x1FB520u
#define NVT_R_DLM_CHECKSUM_ADDR   0x1FB524u
#define NVT_ILM_DES_ADDR          0x1FB528u
#define NVT_DLM_DES_ADDR          0x1FB52Cu
#define NVT_DLM_LENGTH_ADDR       0x1FB530u
#define NVT_BLD_CRC_ADDR          0x1FB533u
#define NVT_TX_AUTO_COPY_EN       0x1FC925u
#define NVT_EVENT_BUF_ADDR        0x125800u
#define NVT_EVENT_HOST_CMD        0x50u
#define NVT_EVENT_RESET_COMPLETE  0x60u
#define NVT_EVENT_FWINFO          0x78u

#define HID_REPORT_ID_TOUCH       1u
#define HID_REPORT_ID_MAXCOUNT    2u
#define HID_REPORT_ID_THQA        3u
#define HID_TOUCH_REPORT_LEN      10u

#define MAX_PENDING_IRPS          16u
#define REPORT_QUEUE_CAP          64u

#define TLOG(...) DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL, "CAIHONGTOUCH: " __VA_ARGS__)

/* Minimal freestanding memory helpers in case compiler generates calls */
void *memcpy(void *dst, const void *src, size_t n) {
    UCHAR *d = (UCHAR *)dst;
    const UCHAR *s = (const UCHAR *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return dst;
}

void *memset(void *dst, int v, size_t n) {
    UCHAR *d = (UCHAR *)dst;
    for (size_t i = 0; i < n; i++) d[i] = (UCHAR)v;
    return dst;
}

/* Windows 11 Multi-Touch HID Report Descriptor (Hybrid Mode, 10 contacts, 30000x21200) */
static const UCHAR g_HidReportDesc[] = {
    0x05, 0x0D,                         /* Usage Page (Digitizers) */
    0x09, 0x04,                         /* Usage (Touch Screen) */
    0xA1, 0x01,                         /* Collection (Application) */
    0x85, HID_REPORT_ID_TOUCH,          /*   Report ID (1) */
    0x09, 0x22,                         /*   Usage (Finger) */
    0xA1, 0x02,                         /*   Collection (Logical) */
    0x09, 0x42,                         /*     Usage (Tip Switch) */
    0x15, 0x00,                         /*     Logical Minimum (0) */
    0x25, 0x01,                         /*     Logical Maximum (1) */
    0x75, 0x01,                         /*     Report Size (1) */
    0x95, 0x01,                         /*     Report Count (1) */
    0x81, 0x02,                         /*     Input (Data, Var, Abs) */
    0x75, 0x01,                         /*     Report Size (1) */
    0x95, 0x07,                         /*     Report Count (7) - padding */
    0x81, 0x03,                         /*     Input (Const, Var, Abs) */
    0x09, 0x51,                         /*     Usage (Contact Identifier) */
    0x15, 0x00,                         /*     Logical Minimum (0) */
    0x26, 0xFF, 0x00,                   /*     Logical Maximum (255) */
    0x75, 0x08,                         /*     Report Size (8) */
    0x95, 0x01,                         /*     Report Count (1) */
    0x81, 0x02,                         /*     Input (Data, Var, Abs) */
    0x05, 0x01,                         /*     Usage Page (Generic Desktop) */
    0x09, 0x30,                         /*     Usage (X) */
    0x55, 0x0E,                         /*     Unit Exponent (-2: 0.1 mm) */
    0x65, 0x11,                         /*     Unit (SI Linear: cm) */
    0x35, 0x00,                         /*     Physical Minimum (0) */
    0x46, 0xC4, 0x09,                   /*     Physical Maximum (2500 -> 250.0 mm, caihong panel) */
    0x15, 0x00,                         /*     Logical Minimum (0) */
    0x26, 0x30, 0x75,                   /*     Logical Maximum (30000) */
    0x75, 0x10,                         /*     Report Size (16) */
    0x95, 0x01,                         /*     Report Count (1) */
    0x81, 0x02,                         /*     Input (Data, Var, Abs) */
    0x09, 0x31,                         /*     Usage (Y) */
    0x46, 0xEA, 0x06,                   /*     Physical Maximum (1770 -> 177.0 mm, caihong panel) */
    0x26, 0xD0, 0x52,                   /*     Logical Maximum (21200) */
    0x81, 0x02,                         /*     Input (Data, Var, Abs) */
    0xC0,                               /*   End Collection (Finger) */
    0x05, 0x0D,                         /*   Usage Page (Digitizers) */
    0x55, 0x0C,                         /*   Unit Exponent (-4: 100 us) */
    0x66, 0x01, 0x10,                   /*   Unit (SI Linear: Seconds) */
    0x35, 0x00,                         /*   Physical Minimum (0) */
    0x45, 0x00,                         /*   Physical Maximum (0) */
    0x09, 0x56,                         /*   Usage (Scan Time) */
    0x15, 0x00,                         /*   Logical Minimum (0) */
    0x27, 0xFF, 0xFF, 0x00, 0x00,       /*   Logical Maximum (65535) */
    0x75, 0x10,                         /*   Report Size (16) */
    0x95, 0x01,                         /*   Report Count (1) */
    0x81, 0x02,                         /*   Input (Data, Var, Abs) */
    0x55, 0x00,                         /*   Unit Exponent (0) */
    0x65, 0x00,                         /*   Unit (None) */
    0x09, 0x54,                         /*   Usage (Contact Count) */
    0x15, 0x00,                         /*   Logical Minimum (0) */
    0x25, TOUCH_MAX_FINGERS,            /*   Logical Maximum (10) */
    0x75, 0x08,                         /*   Report Size (8) */
    0x95, 0x01,                         /*   Report Count (1) */
    0x81, 0x02,                         /*   Input (Data, Var, Abs) */
    0x85, HID_REPORT_ID_MAXCOUNT,       /*   Report ID (2) */
    0x09, 0x55,                         /*   Usage (Contact Count Maximum) */
    0x15, 0x00,                         /*   Logical Minimum (0) */
    0x25, TOUCH_MAX_FINGERS,            /*   Logical Maximum (10) */
    0x75, 0x08,                         /*   Report Size (8) */
    0x95, 0x01,                         /*   Report Count (1) */
    0xB1, 0x02,                         /*   Feature (Data, Var, Abs) */
    0x85, HID_REPORT_ID_THQA,           /*   Report ID (3) */
    0x06, 0x00, 0xFF,                   /*   Usage Page (Vendor Defined 0xFF00) */
    0x09, 0xC5,                         /*   Usage (0xC5 - Device Certification Status) */
    0x15, 0x00,                         /*   Logical Minimum (0) */
    0x26, 0xFF, 0x00,                   /*   Logical Maximum (255) */
    0x75, 0x08,                         /*   Report Size (8) */
    0x96, 0x00, 0x01,                   /*   Report Count (256) */
    0xB1, 0x02,                         /*   Feature (Data, Var, Abs) */
    0xC0                                /* End Collection (Application) */
};

/* Standard Microsoft Windows 8/10/11 THQA certification blob (256 bytes) */
static const UCHAR g_ThqaBlob[256] = {
    0xFC, 0x28, 0xFE, 0x84, 0x40, 0xCB, 0x9A, 0x87, 0x0D, 0xBE, 0x57, 0x3C, 0xB6, 0x70, 0x09, 0x88,
    0x07, 0x97, 0x2D, 0x2B, 0xE3, 0x38, 0x34, 0xB6, 0x6C, 0xED, 0xB0, 0xF7, 0xE5, 0x9C, 0xF6, 0xC2,
    0x2E, 0x84, 0x1B, 0xE8, 0xB4, 0x51, 0x78, 0x43, 0x1F, 0x28, 0x4B, 0x7C, 0x2D, 0x53, 0xAF, 0xFC,
    0x47, 0x70, 0x1B, 0x59, 0x6F, 0x74, 0x43, 0xC4, 0xF3, 0x47, 0x18, 0x53, 0x1A, 0xA2, 0xA1, 0x71,
    0xC7, 0x95, 0x0E, 0x31, 0x55, 0x21, 0xD3, 0xB5, 0x1E, 0xE9, 0x0C, 0xBA, 0xEC, 0xB8, 0x89, 0x19,
    0x3E, 0xB3, 0xAF, 0x75, 0x81, 0x9D, 0x53, 0xB9, 0x41, 0x57, 0xF4, 0x6D, 0x39, 0x25, 0x29, 0x7C,
    0x87, 0xD9, 0xB4, 0x98, 0x45, 0x7D, 0xA7, 0x26, 0x9C, 0x65, 0x3B, 0x85, 0x68, 0x89, 0xD7, 0x3B,
    0xBD, 0xFF, 0x14, 0x67, 0xF2, 0x2B, 0xF0, 0x2A, 0x41, 0x54, 0xF0, 0xFD, 0x2C, 0x66, 0x7C, 0xF8,
    0xC0, 0x8F, 0x33, 0x13, 0x03, 0xF1, 0xD3, 0xC1, 0x0B, 0x89, 0xD9, 0x1B, 0x62, 0xCD, 0x51, 0xB7,
    0x80, 0xB8, 0xAF, 0x3A, 0x10, 0xC1, 0x8A, 0x5B, 0xE8, 0x8A, 0x56, 0xF0, 0x8C, 0xAA, 0xFA, 0x35,
    0xE9, 0x42, 0xC4, 0xD8, 0x55, 0xC3, 0x38, 0xCC, 0x2B, 0x53, 0x5C, 0x69, 0x52, 0xD5, 0xC8, 0x73,
    0x02, 0x38, 0x7C, 0x73, 0xB6, 0x41, 0xE7, 0xFF, 0x05, 0xD8, 0x2B, 0x79, 0x9A, 0xE2, 0x34, 0x60,
    0x8F, 0xA3, 0x32, 0x1F, 0x09, 0x78, 0x62, 0xBC, 0x80, 0xE3, 0x0F, 0xBD, 0x65, 0x20, 0x08, 0x13,
    0xC1, 0xE2, 0xEE, 0x53, 0x2D, 0x86, 0x7E, 0xA7, 0x5A, 0xC5, 0xD3, 0x7D, 0x98, 0xBE, 0x31, 0x48,
    0x1F, 0xFB, 0xDA, 0xAF, 0xA2, 0xA8, 0x6A, 0x89, 0xD6, 0xBF, 0xF2, 0xD3, 0x32, 0x2A, 0x9A, 0xE4,
    0xCF, 0x17, 0xB7, 0xB8, 0xF4, 0xE1, 0x33, 0x08, 0x24, 0x8B, 0xC4, 0x43, 0xA5, 0xE5, 0x24, 0xC2
};

typedef struct _NVT_BIN_PART {
    ULONG BinAddr;
    ULONG SramAddr;
    ULONG Size;
    ULONG Crc;
} NVT_BIN_PART;

typedef struct _TOUCH_DEV_EXT {
    PDEVICE_OBJECT Self;
    KSPIN_LOCK     Lock;
    PIRP           PendingIrps[MAX_PENDING_IRPS];
    UCHAR          ReportQueue[REPORT_QUEUE_CAP][HID_TOUCH_REPORT_LEN];
    ULONG          QueueHead;
    ULONG          QueueTail;
    ULONG          QueueCount;

    PUCHAR         SeBase;
    PUCHAR         Gpio161Base;
    PUCHAR         Gpio162Base;
    PUCHAR         GccBase;
    PUCHAR         TlmmSpiBase;
    PUCHAR         SmmuBase;
    PUCHAR         DmaVa;
    ULONG          DmaPa;

    volatile LONG  StopFlag;
    volatile LONG  Running;
    volatile LONG  DisplayOff;
    BOOLEAN        TimerResSet;
    PVOID          PowerCbReg;
    KEVENT         WakeEvent;
    PVOID          ThreadObj;

    ULONG          SclkDiv;
    UCHAR          ChipId[6];
    UCHAR          FwVer;
    UCHAR          FwVerInv;
    UCHAR          IsCascade;
    ULONG          FlashOkCount;
    ULONG          FlashFailCount;
    ULONG          SpiErrors;
    ULONG          CsumErrors;
    ULONG          ReportsSent;

    CHAR           LogBuf[2048];
    ULONG          LogLen;
} TOUCH_DEV_EXT, *PTOUCH_DEV_EXT;

static const GUID GUID_CONSOLE_DISPLAY_STATE = {
    0x6FE69556u, 0x704Au, 0x47A0u, { 0x8Fu, 0x24u, 0xC2u, 0x8Du, 0x93u, 0x6Fu, 0xDAu, 0x47u }
};

static NTSTATUS TouchPowerSettingCb(LPCGUID SettingGuid, PVOID Value, ULONG ValueLength, PVOID Context) {
    (VOID)SettingGuid;
    PTOUCH_DEV_EXT E = (PTOUCH_DEV_EXT)Context;
    if (E != NULL && Value != NULL && ValueLength >= sizeof(ULONG)) {
        ULONG st = *(const ULONG *)Value;
        LONG off = (st == 0u) ? 1 : 0;
        LONG prev = __atomic_exchange_n(&E->DisplayOff, off, __ATOMIC_SEQ_CST);
        if (prev != off) {
            KeSetEvent(&E->WakeEvent, IO_NO_INCREMENT, FALSE);
        }
    }
    return STATUS_SUCCESS;
}

static PTOUCH_DEV_EXT GetMiniExt(PDEVICE_OBJECT DevObj) {
    PHID_DEVICE_EXTENSION hidExt = (PHID_DEVICE_EXTENSION)DevObj->DeviceExtension;
    return (PTOUCH_DEV_EXT)hidExt->MiniDeviceExtension;
}

static PDEVICE_OBJECT GetNextDev(PDEVICE_OBJECT DevObj) {
    PHID_DEVICE_EXTENSION hidExt = (PHID_DEVICE_EXTENSION)DevObj->DeviceExtension;
    return hidExt->NextDeviceObject;
}

/* ---- Simple ring-to-file boot log (written at PASSIVE_LEVEL to \SystemRoot\tb710touch.log) ---- */
static VOID LogAppendStr(PTOUCH_DEV_EXT E, PCSTR s) {
    while (*s && E->LogLen + 1 < sizeof(E->LogBuf)) {
        E->LogBuf[E->LogLen++] = *s++;
    }
    E->LogBuf[E->LogLen] = 0;
}

static VOID LogAppendHex(PTOUCH_DEV_EXT E, ULONG v, ULONG digits) {
    static const CHAR hex[] = "0123456789ABCDEF";
    for (LONG i = (LONG)digits - 1; i >= 0; i--) {
        if (E->LogLen + 1 < sizeof(E->LogBuf)) {
            E->LogBuf[E->LogLen++] = hex[(v >> (i * 4)) & 0xFu];
        }
    }
    E->LogBuf[E->LogLen] = 0;
}

static VOID LogFlushToFile(PTOUCH_DEV_EXT E) {
    UNICODE_STRING path;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK iosb;
    HANDLE h = NULL;
    NTSTATUS st;

    RtlInitUnicodeString(&path, L"\\SystemRoot\\caihongtouch.log");
    InitObjAttr(&oa, &path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE);
    st = ZwCreateFile(&h, GENERIC_WRITE | SYNCHRONIZE, &oa, &iosb, NULL,
                      FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OVERWRITE_IF,
                      FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    if (NT_SUCCESS(st) && h != NULL) {
        ZwWriteFile(h, NULL, NULL, NULL, &iosb, E->LogBuf, E->LogLen, NULL, NULL);
        ZwFlushBuffersFile(h, &iosb);   /* make the step marker survive a hard crash (900E dump) */
        ZwClose(h);
    }
}

static VOID DelayMs(ULONG ms) {
    LARGE_INTEGER dly;
    dly.QuadPart = -10000LL * (LONGLONG)ms;
    KeDelayExecutionThread(KernelMode, FALSE, &dly);
}

/* ---- GENI QUPv3 SE4 SPI DMA Engine (0x00A90000) ---- */
FORCEINLINE ULONG SeRd(PTOUCH_DEV_EXT E, ULONG off) {
    return ReadReg32((volatile ULONG *)(E->SeBase + off));
}

FORCEINLINE VOID SeWr(PTOUCH_DEV_EXT E, ULONG off, ULONG val) {
    WriteReg32((volatile ULONG *)(E->SeBase + off), val);
}

static BOOLEAN SeReinit(PTOUCH_DEV_EXT E, ULONG sclkDiv) {
    ULONG t, depth, fwRev, proto;

    fwRev = SeRd(E, 0x68);
    proto = (fwRev >> 8) & 0xFFu;
    if (proto != 1u) {
        TLOG("GENI SE4 fw_rev=0x%08X proto=%u (expected SPI=1)\n", fwRev, proto);
        LogAppendStr(E, "SE4 bad fw_rev=0x"); LogAppendHex(E, fwRev, 8); LogAppendStr(E, "\r\n");
        return FALSE;
    }

    SeWr(E, 0x604, 4u); /* M_CMD_CANCEL */
    for (t = 0; t < 1000 && !(SeRd(E, 0x610) & 0x10u); t++) KeStallExecutionProcessor(10);
    if (!(SeRd(E, 0x610) & 0x10u)) {
        SeWr(E, 0x604, 2u); /* M_CMD_ABORT */
        for (t = 0; t < 1000 && !(SeRd(E, 0x610) & 0x20u); t++) KeStallExecutionProcessor(10);
    }
    SeWr(E, 0xC58, 1u);
    SeWr(E, 0xD58, 1u);
    KeStallExecutionProcessor(2000);

    SeWr(E, 0xE18, 0u);
    SeWr(E, 0x618, 0xFFFFFFFFu);
    SeWr(E, 0x648, 0xFFFFFFFFu);
    SeWr(E, 0xC44, 0xFFFFFFFFu);
    SeWr(E, 0xD44, 0xFFFFFFFFu);
    SeWr(E, 0xE1C, 0xFFFFFFFFu);

    SeWr(E, 0x28, SeRd(E, 0x28) | 0x7Fu);
    SeWr(E, 0xE30, SeRd(E, 0xE30) | 0xFu);
    SeWr(E, 0x24, 0x7Fu);
    SeWr(E, 0x20, 1u);
    SeWr(E, 0x258, SeRd(E, 0x258) & ~1u);

    depth = (SeRd(E, 0xE24) >> 16) & 0x3Fu;
    if (depth < 4u) depth = 16u;
    SeWr(E, 0x810, depth - 3u);
    SeWr(E, 0x814, depth - 2u);
    SeWr(E, 0x614, SeRd(E, 0x614) | 0x7FC0007Fu);
    SeWr(E, 0x644, SeRd(E, 0x644) | 0x3Eu | 0x3E00u | 0x3000000u);

    SeWr(E, 0x22C, 0u);
    SeWr(E, 0x250, 0u);
    SeWr(E, 0x224, 0u); /* CPHA=0 */
    SeWr(E, 0x230, 0u); /* CPOL=0 */
    SeWr(E, 0x24C, 0u);
    SeWr(E, 0x25C, SeRd(E, 0x25C) & ~2u); /* no CS toggle */
    SeWr(E, 0x260, 0x7F8FEu);
    SeWr(E, 0x264, 0xFFEFEu);
    SeWr(E, 0x284, 0x7F8FEu);
    SeWr(E, 0x288, 0xFFEFEu);
    SeWr(E, 0x254, 0u);
    SeWr(E, 0x268, 4u); /* 8-bit words */
    SeWr(E, 0x7C, 0u);
    if (sclkDiv == 0) sclkDiv = 2u;
    SeWr(E, 0x48, (sclkDiv << 4) | 1u);
    E->SclkDiv = sclkDiv;
    return TRUE;
}

static BOOLEAN GeniSpiXfer(PTOUCH_DEV_EXT E, const UCHAR *tx, UCHAR *rx, ULONG len) {
    ULONG t, td = 0, rd = 0, m = 0;
    PUCHAR txb = E->DmaVa + DMA_TX_OFF;
    PUCHAR rxb = E->DmaVa + DMA_RX_OFF;
    ULONG txPa = E->DmaPa + DMA_TX_OFF;
    ULONG rxPa = E->DmaPa + DMA_RX_OFF;

    if (len == 0 || len > 4096u) return FALSE;

    if (tx != NULL) {
        memcpy(txb, tx, len);
    } else {
        memset(txb, 0, len);
    }
    if (rx != NULL) {
        memset(rxb, 0xEE, len);
    }
    KeMemoryBarrier();

    SeWr(E, 0xE18, 0u);
    SeWr(E, 0x618, 0xFFFFFFFFu);
    SeWr(E, 0x648, 0xFFFFFFFFu);
    SeWr(E, 0xC44, 0xFFFFFFFFu);
    SeWr(E, 0xD44, 0xFFFFFFFFu);
    SeWr(E, 0xE1C, 0xFFFFFFFFu);
    SeWr(E, 0x614, SeRd(E, 0x614) & ~(0x1u | 0x40000000u | 0x4000000u | 0x8000000u));
    SeWr(E, 0x258, SeRd(E, 0x258) | 1u); /* DMA_MODE_EN */
    SeWr(E, 0x26C, len);
    SeWr(E, 0x270, len);
    SeWr(E, 0x600, 3u << 27); /* SPI_TX_ONLY | SPI_RX_ONLY */

    /* Arm RX DMA then TX DMA */
    SeWr(E, 0xD4C, 7u);
    SeWr(E, 0xD30, rxPa);
    SeWr(E, 0xD34, 0u);
    SeWr(E, 0xD38, 0u);
    SeWr(E, 0xD3C, len);

    SeWr(E, 0xC4C, 7u);
    SeWr(E, 0xC30, txPa);
    SeWr(E, 0xC34, 0u);
    SeWr(E, 0xC38, 1u); /* EOT */
    SeWr(E, 0xC3C, len);

    for (t = 0; t < 30000u; t++) {
        td |= SeRd(E, 0xC40);
        rd |= SeRd(E, 0xD40);
        m  |= SeRd(E, 0x610);
        if ((td & 4u) || (rd & 4u) || (m & 0x3300003Eu)) break;
        if ((td & 1u) && (rd & 1u)) break;
        KeStallExecutionProcessor(10);
    }

    if (!(td & 1u) || !(rd & 1u) || (td & 4u) || (rd & 4u)) {
        E->SpiErrors++;
        SeWr(E, 0x604, 4u);
        KeStallExecutionProcessor(2000);
        SeWr(E, 0xC58, 1u);
        SeWr(E, 0xD58, 1u);
        KeStallExecutionProcessor(2000);
        SeWr(E, 0x618, 0xFFFFFFFFu);
        SeWr(E, 0xC44, 0xFFFFFFFFu);
        SeWr(E, 0xD44, 0xFFFFFFFFu);
        return FALSE;
    }

    for (t = 0; t < 2000u && (SeRd(E, 0x610) & 1u) == 0; t++) {
        KeStallExecutionProcessor(10);
    }
    SeWr(E, 0x618, 0xFFFFFFFFu);
    SeWr(E, 0xC44, 0xFFFFFFFFu);
    SeWr(E, 0xD44, 0xFFFFFFFFu);
    KeMemoryBarrier();

    if (rx != NULL) {
        memcpy(rx, rxb, len);
    }
    return TRUE;
}

/* ---- Novatek NT36532 SPI Protocol (exact port of NT36XXX_SPI) ---- */
static BOOLEAN NvtSpiWrite(PTOUCH_DEV_EXT E, UCHAR *buf, ULONG len) {
    buf[0] = (UCHAR)(buf[0] | 0x80u);
    for (ULONG r = 0; r < 5u; r++) {
        if (GeniSpiXfer(E, buf, NULL, len)) return TRUE;
    }
    return FALSE;
}

static BOOLEAN NvtSpiRead(PTOUCH_DEV_EXT E, UCHAR *buf, ULONG len) {
    /* Linux NT36XXX_SPI: DUMMY_BYTES = 1, copy rbuf[2..len] -> buf[1..len-1] */
    UCHAR tx[128];
    UCHAR rx[128];
    if (len == 0 || len + 1u > sizeof(tx)) return FALSE;
    memset(tx, 0, len + 1u);
    tx[0] = (UCHAR)(buf[0] & 0x7Fu);
    for (ULONG r = 0; r < 5u; r++) {
        if (GeniSpiXfer(E, tx, rx, len + 1u)) {
            if (len > 1u) memcpy(buf + 1, rx + 2, len - 1u);
            return TRUE;
        }
    }
    return FALSE;
}

static BOOLEAN NvtSetPage(PTOUCH_DEV_EXT E, ULONG addr) {
    UCHAR buf[3];
    buf[0] = 0xFFu;
    buf[1] = (UCHAR)((addr >> 15) & 0xFFu);
    buf[2] = (UCHAR)((addr >> 7) & 0xFFu);
    return NvtSpiWrite(E, buf, 3u);
}

static BOOLEAN NvtWriteAddr(PTOUCH_DEV_EXT E, ULONG addr, UCHAR val) {
    UCHAR buf[2];
    if (!NvtSetPage(E, addr)) return FALSE;
    buf[0] = (UCHAR)(addr & 0x7Fu);
    buf[1] = val;
    return NvtSpiWrite(E, buf, 2u);
}

static VOID NvtSetResetPin(PTOUCH_DEV_EXT E, BOOLEAN high) {
    if (E->Gpio161Base == NULL) return;
    /* Ensure GPIO 161 is output (bit 9 = OE, func 0) */
    WriteReg32((volatile ULONG *)(E->Gpio161Base + 0x00), 0x200u);
    WriteReg32((volatile ULONG *)(E->Gpio161Base + 0x04), high ? 2u : 0u);
}

static VOID NvtEngReset(PTOUCH_DEV_EXT E) {
    NvtWriteAddr(E, NVT_ENG_RST_ADDR, 0x5Au);
    DelayMs(2);
}

static VOID NvtBootloaderReset(PTOUCH_DEV_EXT E) {
    NvtWriteAddr(E, NVT_SWRST_SIF_ADDR, 0x69u);
    DelayMs(6);
}

static BOOLEAN NvtCheckChipId(PTOUCH_DEV_EXT E) {
    UCHAR buf[8];
    for (ULONG retry = 0; retry < 5u; retry++) {
        NvtBootloaderReset(E);
        NvtSetPage(E, NVT_CHIP_VER_TRIM_ADDR);
        memset(buf, 0, sizeof(buf));
        buf[0] = (UCHAR)(NVT_CHIP_VER_TRIM_ADDR & 0x7Fu);
        NvtSpiWrite(E, buf, 7u);

        memset(buf, 0, sizeof(buf));
        buf[0] = (UCHAR)(NVT_CHIP_VER_TRIM_ADDR & 0x7Fu);
        if (!NvtSpiRead(E, buf, 7u)) {
            DelayMs(10);
            continue;
        }
        memcpy(E->ChipId, buf + 1, 6u);
        if (buf[4] == 0x32u && buf[5] == 0x65u && buf[6] == 0x03u) {
            /* Check cascade bit at 0x1FB12C */
            NvtSetPage(E, NVT_ENB_CASC_ADDR);
            buf[0] = (UCHAR)(NVT_ENB_CASC_ADDR & 0x7Fu);
            buf[1] = 0;
            NvtSpiRead(E, buf, 2u);
            E->IsCascade = (buf[1] & 1u) ? 0 : 1;
            return TRUE;
        }
        DelayMs(10);
    }
    return FALSE;
}

static ULONG RdLe32(const UCHAR *p) {
    return (ULONG)p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}

static VOID NvtSetBldCrcBank(PTOUCH_DEV_EXT E, ULONG desAddr, ULONG sramAddr,
                             ULONG lenAddr, ULONG size, ULONG gCsumAddr, ULONG crc) {
    UCHAR buf[5];
    NvtSetPage(E, desAddr);

    buf[0] = (UCHAR)(desAddr & 0x7Fu);
    buf[1] = (UCHAR)(sramAddr & 0xFFu);
    buf[2] = (UCHAR)((sramAddr >> 8) & 0xFFu);
    buf[3] = (UCHAR)((sramAddr >> 16) & 0xFFu);
    NvtSpiWrite(E, buf, 4u);

    buf[0] = (UCHAR)(lenAddr & 0x7Fu);
    buf[1] = (UCHAR)(size & 0xFFu);
    buf[2] = (UCHAR)((size >> 8) & 0xFFu);
    buf[3] = (UCHAR)((size >> 16) & 0xFFu);
    NvtSpiWrite(E, buf, 4u); /* HWCRC_LEN_3Bytes */

    buf[0] = (UCHAR)(gCsumAddr & 0x7Fu);
    buf[1] = (UCHAR)(crc & 0xFFu);
    buf[2] = (UCHAR)((crc >> 8) & 0xFFu);
    buf[3] = (UCHAR)((crc >> 16) & 0xFFu);
    buf[4] = (UCHAR)((crc >> 24) & 0xFFu);
    NvtSpiWrite(E, buf, 5u);
}

static BOOLEAN NvtWriteSram(PTOUCH_DEV_EXT E, ULONG sramAddr, ULONG binAddr, ULONG totalBytes) {
    static UCHAR s_Chunk[NVT_XFER_CHUNK + 4u];
    ULONG rem = totalBytes;

    while (rem > 0) {
        ULONG chunk = (rem < NVT_XFER_CHUNK) ? rem : NVT_XFER_CHUNK;
        if (!NvtSetPage(E, sramAddr)) return FALSE;
        s_Chunk[0] = (UCHAR)(sramAddr & 0x7Fu);
        memcpy(s_Chunk + 1, g_NvtFwBlob + binAddr, chunk);
        if (!NvtSpiWrite(E, s_Chunk, chunk + 1u)) return FALSE;
        sramAddr += chunk;
        binAddr  += chunk;
        rem      -= chunk;
    }
    return TRUE;
}

static BOOLEAN NvtWaitAutoCopy(PTOUCH_DEV_EXT E) {
    UCHAR buf[2];
    for (ULONG i = 0; i < 200u; i++) {
        NvtSetPage(E, NVT_TX_AUTO_COPY_EN);
        buf[0] = (UCHAR)(NVT_TX_AUTO_COPY_EN & 0x7Fu);
        buf[1] = 0xFFu;
        if (NvtSpiRead(E, buf, 2u) && buf[1] == 0x00u) return TRUE;
        DelayMs(1);
    }
    return FALSE;
}

static BOOLEAN NvtCheckResetState(PTOUCH_DEV_EXT E, UCHAR minState) {
    UCHAR buf[6];
    NvtSetPage(E, NVT_EVENT_BUF_ADDR | NVT_EVENT_RESET_COMPLETE);
    for (ULONG retry = 0; retry < 25u; retry++) {
        memset(buf, 0, sizeof(buf));
        buf[0] = NVT_EVENT_RESET_COMPLETE;
        if (NvtSpiRead(E, buf, 6u) && buf[1] >= minState && buf[1] <= 0xAFu) {
            return TRUE;
        }
        DelayMs(10);
    }
    return FALSE;
}

static BOOLEAN NvtGetFwInfo(PTOUCH_DEV_EXT E) {
    UCHAR buf[40];
    for (ULONG r = 0; r < 5u; r++) {
        NvtSetPage(E, NVT_EVENT_BUF_ADDR | NVT_EVENT_FWINFO);
        memset(buf, 0, sizeof(buf));
        buf[0] = NVT_EVENT_FWINFO;
        if (NvtSpiRead(E, buf, 39u) && (UCHAR)(buf[1] + buf[2]) == 0xFFu && buf[1] != 0u) {
            E->FwVer = buf[1];
            E->FwVerInv = buf[2];
            return TRUE;
        }
        DelayMs(20);
    }
    return FALSE;
}

static BOOLEAN NvtDownloadFirmware(PTOUCH_DEV_EXT E) {
    NVT_BIN_PART parts[32];
    ULONG headerEnd = RdLe32(g_NvtFwBlob + 0);
    UCHAR casc2nd   = (g_NvtFwBlob[0x20] & 0x02u) >> 1;
    UCHAR ovlyInfo  = (g_NvtFwBlob[0x28] & 0x10u) >> 4;
    UCHAR ovlyNum   = ovlyInfo ? (g_NvtFwBlob[0x28] & 0x0Fu) : 0u;
    ULONG infoNum   = 0;
    ULONG pos       = 0x30u;
    ULONG limit     = casc2nd ? (headerEnd / 2u) : headerEnd;
    while (pos < limit) { infoNum++; pos += 0x10u; }
    if (casc2nd) infoNum++;

    ULONG partCount = 2u + infoNum + ovlyNum;
    if (partCount > 32u) return FALSE;

    BOOLEAN foundBinHdr = FALSE;
    for (ULONG i = 0; i < partCount; i++) {
        if (i < 2u) {
            parts[i].BinAddr  = RdLe32(g_NvtFwBlob + i * 12u);
            parts[i].SramAddr = RdLe32(g_NvtFwBlob + 4u + i * 12u);
            parts[i].Size     = RdLe32(g_NvtFwBlob + 8u + i * 12u);
            parts[i].Crc      = RdLe32(g_NvtFwBlob + 0x18u + i * 4u);
        } else if (i < 2u + infoNum) {
            ULONG p = (!foundBinHdr) ? (0x30u + 0x10u * (i - 2u)) : (headerEnd - 0x10u);
            parts[i].SramAddr = RdLe32(g_NvtFwBlob + p);
            parts[i].Size     = RdLe32(g_NvtFwBlob + p + 4u);
            parts[i].BinAddr  = RdLe32(g_NvtFwBlob + p + 8u);
            parts[i].Crc      = RdLe32(g_NvtFwBlob + p + 12u);
            if (parts[i].BinAddr < headerEnd && parts[i].Size != 0u) foundBinHdr = TRUE;
        } else {
            ULONG p = parts[1].BinAddr + 0x10u * (i - 2u - infoNum);
            parts[i].SramAddr = RdLe32(g_NvtFwBlob + p);
            parts[i].Size     = RdLe32(g_NvtFwBlob + p + 4u);
            parts[i].BinAddr  = RdLe32(g_NvtFwBlob + p + 8u);
            parts[i].Crc      = RdLe32(g_NvtFwBlob + p + 12u);
        }
        if (parts[i].BinAddr + parts[i].Size >= NVT_FW_BLOB_SIZE) return FALSE;
    }

    for (ULONG retry = 0; retry < 3u; retry++) {
        BOOLEAN ok = TRUE;
        UCHAR cmd[8];

        NvtBootloaderReset(E);
        NvtSetBldCrcBank(E, NVT_ILM_DES_ADDR, parts[0].SramAddr,
                         NVT_ILM_LENGTH_ADDR, parts[0].Size,
                         NVT_G_ILM_CHECKSUM_ADDR, parts[0].Crc);
        NvtSetBldCrcBank(E, NVT_DLM_DES_ADDR, parts[1].SramAddr,
                         NVT_DLM_LENGTH_ADDR, parts[1].Size,
                         NVT_G_DLM_CHECKSUM_ADDR, parts[1].Crc);

        if (casc2nd) {
            /* CHECK_TX_AUTO_COPY_EN: write 0x56 to 0x1FC925 */
            NvtWriteAddr(E, NVT_TX_AUTO_COPY_EN, 0x56u);
        }

        for (ULONG i = 0; i < partCount; i++) {
            if (parts[i].Size == 0u) continue;
            if (!NvtWriteSram(E, parts[i].SramAddr, parts[i].BinAddr, parts[i].Size + 1u)) {
                ok = FALSE;
                break;
            }
        }
        if (!ok) continue;

        if (casc2nd && !NvtWaitAutoCopy(E)) {
            continue;
        }

        /* nvt_fw_crc_enable() */
        NvtSetPage(E, NVT_EVENT_BUF_ADDR);
        memset(cmd, 0, sizeof(cmd));
        cmd[0] = NVT_EVENT_RESET_COMPLETE;
        NvtSpiWrite(E, cmd, 7u);
        cmd[0] = NVT_EVENT_HOST_CMD;
        cmd[1] = 0xAEu;
        cmd[2] = 0x00u;
        NvtSpiWrite(E, cmd, 3u);

        /* nvt_boot_ready() */
        NvtWriteAddr(E, NVT_BOOT_RDY_ADDR, 0x01u);
        DelayMs(5);

        if (!NvtCheckResetState(E, 0xA0u)) continue;
        if (!NvtGetFwInfo(E)) continue;

        /* Leave page on EVENT_BUF_ADDR for coordinate reads */
        NvtSetPage(E, NVT_EVENT_BUF_ADDR);
        return TRUE;
    }
    return FALSE;
}

static BOOLEAN NvtBootAndFlash(PTOUCH_DEV_EXT E) {
    /* Hardware reset pulse on GPIO 161 (RESX) + eng reset (exact Linux sequence) */
    NvtSetResetPin(E, FALSE);
    DelayMs(2);
    NvtEngReset(E);
    NvtSetResetPin(E, TRUE);
    DelayMs(15);

    if (!NvtCheckChipId(E)) {
        /* Fallback to slower SCLK (6.4 MHz) if 9.6 MHz failed */
        if (E->SclkDiv != 3u) {
            SeReinit(E, 3u);
            NvtSetResetPin(E, FALSE);
            DelayMs(2);
            NvtEngReset(E);
            NvtSetResetPin(E, TRUE);
            DelayMs(15);
            if (!NvtCheckChipId(E)) {
                E->FlashFailCount++;
                return FALSE;
            }
        } else {
            E->FlashFailCount++;
            return FALSE;
        }
    }

    if (!NvtDownloadFirmware(E)) {
        E->FlashFailCount++;
        return FALSE;
    }
    E->FlashOkCount++;
    return TRUE;
}

/* ---- HID Report Queue & Pending Read IRP Completion ---- */
static VOID TouchCancelReadIrp(PDEVICE_OBJECT DevObj, PIRP Irp) {
    PTOUCH_DEV_EXT E = GetMiniExt(DevObj);
    KIRQL oldIrql;

    IoReleaseCancelSpinLock(Irp->CancelIrql);

    oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);
    for (ULONG i = 0; i < MAX_PENDING_IRPS; i++) {
        if (E->PendingIrps[i] == Irp) {
            E->PendingIrps[i] = NULL;
            break;
        }
    }
    KeReleaseSpinLock(&E->Lock, oldIrql);

    Irp->IoStatus.Status = STATUS_CANCELLED;
    Irp->IoStatus.Information = 0;
    IofCompleteRequest(Irp, IO_NO_INCREMENT);
}

static VOID TouchPushHidReport(PTOUCH_DEV_EXT E, const UCHAR rpt[HID_TOUCH_REPORT_LEN]) {
    PIRP irpToComplete = NULL;
    KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);

    for (ULONG i = 0; i < MAX_PENDING_IRPS; i++) {
        PIRP cand = E->PendingIrps[i];
        if (cand != NULL) {
            if (IoSetCancelRoutine(cand, NULL) != NULL) {
                E->PendingIrps[i] = NULL;
                irpToComplete = cand;
                break;
            }
            /* Cancel routine is running; leave it to cancel routine */
            E->PendingIrps[i] = NULL;
        }
    }

    if (irpToComplete == NULL) {
        if (E->QueueCount == REPORT_QUEUE_CAP) {
            E->QueueHead = (E->QueueHead + 1u) % REPORT_QUEUE_CAP;
            E->QueueCount--;
        }
        memcpy(E->ReportQueue[E->QueueTail], rpt, HID_TOUCH_REPORT_LEN);
        E->QueueTail = (E->QueueTail + 1u) % REPORT_QUEUE_CAP;
        E->QueueCount++;
    }

    KeReleaseSpinLock(&E->Lock, oldIrql);

    if (irpToComplete != NULL) {
        PIO_STACK_LOCATION sp = IoGetCurrentIrpStackLocation(irpToComplete);
        if (irpToComplete->UserBuffer != NULL && sp->Parameters.DeviceIoControl.OutputBufferLength >= HID_TOUCH_REPORT_LEN) {
            memcpy(irpToComplete->UserBuffer, rpt, HID_TOUCH_REPORT_LEN);
            irpToComplete->IoStatus.Status = STATUS_SUCCESS;
            irpToComplete->IoStatus.Information = HID_TOUCH_REPORT_LEN;
            E->ReportsSent++;
        } else {
            irpToComplete->IoStatus.Status = STATUS_BUFFER_TOO_SMALL;
            irpToComplete->IoStatus.Information = 0;
        }
        IofCompleteRequest(irpToComplete, IO_NO_INCREMENT);
    }
}

static VOID TouchCancelAllPendingIrps(PTOUCH_DEV_EXT E) {
    PIRP list[MAX_PENDING_IRPS];
    ULONG count = 0;
    KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);

    for (ULONG i = 0; i < MAX_PENDING_IRPS; i++) {
        PIRP cand = E->PendingIrps[i];
        if (cand != NULL) {
            E->PendingIrps[i] = NULL;
            if (IoSetCancelRoutine(cand, NULL) != NULL) {
                list[count++] = cand;
            }
        }
    }
    E->QueueHead = E->QueueTail = E->QueueCount = 0;
    KeReleaseSpinLock(&E->Lock, oldIrql);

    for (ULONG i = 0; i < count; i++) {
        list[i]->IoStatus.Status = STATUS_CANCELLED;
        list[i]->IoStatus.Information = 0;
        IofCompleteRequest(list[i], IO_NO_INCREMENT);
    }
}

/* ---- Polling Thread: Reads NT36532 108-byte frames & emits Windows HID reports ---- */
static BOOLEAN VerifyPointChecksum(const UCHAR *pt) {
    UCHAR sum = 0;
    for (ULONG i = 0; i < POINT_CHECKSUM_LEN - 1u; i++) {
        sum = (UCHAR)(sum + pt[i + 1u]);
    }
    sum = (UCHAR)((~sum) + 1u);
    return (sum == pt[POINT_CHECKSUM_LEN]);
}

static VOID TouchThread(PVOID Ctx) {
    PTOUCH_DEV_EXT E = (PTOUCH_DEV_EXT)Ctx;
    UCHAR pt[POINT_DATA_LEN + 4u];
    BOOLEAN prevDown[TOUCH_MAX_FINGERS];
    USHORT  prevX[TOUCH_MAX_FINGERS];
    USHORT  prevY[TOUCH_MAX_FINGERS];
    LARGE_INTEGER freq;
    ULONG idleTicks = 0;
    ULONG badRun = 0;
    ULONG loggedEvents = 0;

    memset(prevDown, 0, sizeof(prevDown));
    memset(prevX, 0, sizeof(prevX));
    memset(prevY, 0, sizeof(prevY));
    KeQueryPerformanceCounter(&freq);
    if (freq.QuadPart <= 0) freq.QuadPart = 19200000LL;

    LogAppendStr(E, "caihong NT36532 touch driver start\r\n");

    if (!SeReinit(E, 2u)) {
        LogAppendStr(E, "SeReinit failed!\r\n");
        LogFlushToFile(E);
        E->Running = 0;
        PsTerminateSystemThread(STATUS_SUCCESS);
        return;
    }

    if (NvtBootAndFlash(E)) {
        TLOG("NT36532 ready: id=%02X %02X %02X %02X %02X %02X casc=%u fw=0x%02X/~0x%02X\n",
             E->ChipId[0], E->ChipId[1], E->ChipId[2], E->ChipId[3], E->ChipId[4], E->ChipId[5],
             E->IsCascade, E->FwVer, E->FwVerInv);
        LogAppendStr(E, "NT36532 OK id=");
        for (ULONG k = 0; k < 6u; k++) { LogAppendHex(E, E->ChipId[k], 2); }
        LogAppendStr(E, " casc="); LogAppendHex(E, E->IsCascade, 1);
        LogAppendStr(E, " fw=0x"); LogAppendHex(E, E->FwVer, 2);
        LogAppendStr(E, " sclkDiv="); LogAppendHex(E, E->SclkDiv, 1);
        LogAppendStr(E, "\r\n");
    } else {
        TLOG("NT36532 init failed: id=%02X %02X %02X %02X %02X %02X spiErr=%u\n",
             E->ChipId[0], E->ChipId[1], E->ChipId[2], E->ChipId[3], E->ChipId[4], E->ChipId[5], E->SpiErrors);
        LogAppendStr(E, "NT36532 INIT FAIL id=");
        for (ULONG k = 0; k < 6u; k++) { LogAppendHex(E, E->ChipId[k], 2); }
        LogAppendStr(E, " spiErr=0x"); LogAppendHex(E, E->SpiErrors, 8);
        LogAppendStr(E, "\r\n");
    }
    LogFlushToFile(E);

    while (!E->StopFlag) {
        if (__atomic_load_n(&E->DisplayOff, __ATOMIC_ACQUIRE)) {
            if (E->TimerResSet) {
                ExSetTimerResolution(10000u, FALSE);
                E->TimerResSet = FALSE;
            }
            KeClearEvent(&E->WakeEvent);
            if (E->StopFlag) break;
            if (__atomic_load_n(&E->DisplayOff, __ATOMIC_ACQUIRE)) {
                (void)KeWaitForSingleObject(&E->WakeEvent, Executive, KernelMode, FALSE, NULL);
            }
            continue;
        }
        if (!E->TimerResSet) {
            ExSetTimerResolution(10000u, TRUE);
            E->TimerResSet = TRUE;
        }
        DelayMs(4);
        if (E->StopFlag) break;

        /* If never flashed successfully yet, retry every 2 seconds */
        if (E->FlashOkCount == 0) {
            idleTicks++;
            if (idleTicks >= 500u) {
                idleTicks = 0;
                SeReinit(E, E->SclkDiv);
                if (NvtBootAndFlash(E)) {
                    LogAppendStr(E, "Retry NT36532 OK fw=0x"); LogAppendHex(E, E->FwVer, 2); LogAppendStr(E, "\r\n");
                    LogFlushToFile(E);
                }
            }
            continue;
        }

        /* Read 108-byte touch frame from EVENT_BUF_ADDR (offset 0x00) */
        memset(pt, 0, sizeof(pt));
        pt[0] = 0x00u;
        if (!NvtSpiRead(E, pt, POINT_DATA_LEN + 1u)) {
            badRun++;
            if (badRun >= 20u) {
                badRun = 0;
                SeReinit(E, E->SclkDiv);
                NvtSetPage(E, NVT_EVENT_BUF_ADDR);
            }
            continue;
        }

        /* WDT recovery signature (0x77 / 0xFE) */
        if (pt[1] == 0x77u || pt[1] == 0xFEu) {
            TLOG("NT36532 WDT signature 0x%02X, reflashing\n", pt[1]);
            NvtBootAndFlash(E);
            badRun = 0;
            continue;
        }

        if (!VerifyPointChecksum(pt)) {
            E->CsumErrors++;
            badRun++;
            if (badRun >= 30u) {
                badRun = 0;
                if (!NvtGetFwInfo(E)) {
                    TLOG("NT36532 FW dead (csum fail), reflashing\n");
                    SeReinit(E, E->SclkDiv);
                    NvtBootAndFlash(E);
                } else {
                    NvtSetPage(E, NVT_EVENT_BUF_ADDR);
                }
            }
            continue;
        }
        badRun = 0;

        /* Parse up to 10 contacts (NVT_SUPER_RESOLUTION_N = 10 -> X:0..30000, Y:0..21200) */
        BOOLEAN nowDown[TOUCH_MAX_FINGERS];
        USHORT  nowX[TOUCH_MAX_FINGERS];
        USHORT  nowY[TOUCH_MAX_FINGERS];

        memset(nowDown, 0, sizeof(nowDown));
        for (ULONG i = 0; i < TOUCH_MAX_FINGERS; i++) {
            ULONG pos = 1u + 6u * i;
            UCHAR b0  = pt[pos];
            UCHAR id  = (UCHAR)(b0 >> 3);
            UCHAR evt = (UCHAR)(b0 & 0x07u);
            if (id == 0u || id > TOUCH_MAX_FINGERS) continue;
            if (evt == 1u || evt == 2u) {
                ULONG x = ((ULONG)pt[pos + 1u] << 8) | (ULONG)pt[pos + 2u];
                ULONG y = ((ULONG)pt[pos + 3u] << 8) | (ULONG)pt[pos + 4u];
                if (x > TOUCH_MAX_WIDTH || y > TOUCH_MAX_HEIGHT) continue;
                UCHAR slot = (UCHAR)(id - 1u);
                nowDown[slot] = TRUE;
                nowX[slot] = (USHORT)x;
                nowY[slot] = (USHORT)y;
            }
        }

        /* Build Hybrid-Mode list: currently down + just released */
        struct { UCHAR tip; UCHAR id; USHORT x; USHORT y; } ev[TOUCH_MAX_FINGERS];
        ULONG evCnt = 0;
        for (ULONG s = 0; s < TOUCH_MAX_FINGERS; s++) {
            if (nowDown[s]) {
                ev[evCnt].tip = 1u;
                ev[evCnt].id  = (UCHAR)s;
                ev[evCnt].x   = nowX[s];
                ev[evCnt].y   = nowY[s];
                evCnt++;
            } else if (prevDown[s]) {
                ev[evCnt].tip = 0u;
                ev[evCnt].id  = (UCHAR)s;
                ev[evCnt].x   = prevX[s];
                ev[evCnt].y   = prevY[s];
                evCnt++;
            }
        }

        if (evCnt > 0u) {
            idleTicks = 0;
            LARGE_INTEGER now = KeQueryPerformanceCounter(NULL);
            USHORT scanTime = (USHORT)(((ULONGLONG)now.QuadPart * 10000ULL) / (ULONGLONG)freq.QuadPart);
            for (ULONG k = 0; k < evCnt; k++) {
                UCHAR rpt[HID_TOUCH_REPORT_LEN];
                rpt[0] = HID_REPORT_ID_TOUCH;
                rpt[1] = ev[k].tip;
                rpt[2] = ev[k].id;
                rpt[3] = (UCHAR)(ev[k].x & 0xFFu);
                rpt[4] = (UCHAR)((ev[k].x >> 8) & 0xFFu);
                rpt[5] = (UCHAR)(ev[k].y & 0xFFu);
                rpt[6] = (UCHAR)((ev[k].y >> 8) & 0xFFu);
                rpt[7] = (UCHAR)(scanTime & 0xFFu);
                rpt[8] = (UCHAR)((scanTime >> 8) & 0xFFu);
                rpt[9] = (k == 0u) ? (UCHAR)evCnt : 0u;
                TouchPushHidReport(E, rpt);
            }
            if (loggedEvents < 5u) {
                loggedEvents++;
                LogAppendStr(E, "EV tip="); LogAppendHex(E, ev[0].tip, 1);
                LogAppendStr(E, " x=0x"); LogAppendHex(E, ev[0].x, 4);
                LogAppendStr(E, " y=0x"); LogAppendHex(E, ev[0].y, 4);
                LogAppendStr(E, "\r\n");
                LogFlushToFile(E);
            }
            memcpy(prevDown, nowDown, sizeof(prevDown));
            memcpy(prevX, nowX, sizeof(prevX));
            memcpy(prevY, nowY, sizeof(prevY));
        } else {
            /* Periodic 5-second health check while idle (matches Linux nvt_fw_health_work) */
            idleTicks++;
            if (idleTicks >= 1250u) {
                idleTicks = 0;
                if (!NvtGetFwInfo(E)) {
                    TLOG("NT36532 idle health check failed, reflashing\n");
                    SeReinit(E, E->SclkDiv);
                    NvtBootAndFlash(E);
                } else {
                    NvtSetPage(E, NVT_EVENT_BUF_ADDR);
                }
            }
        }
    }

    E->Running = 0;
    PsTerminateSystemThread(STATUS_SUCCESS);
}

/* ============================================================================
 * SM8650 SE4 bring-up (clocks, pin mux, SMMU bypass)
 *
 * tb710touch assumed the Lenovo UEFI had already powered SE4 (GCC clock vote,
 * TLMM pin mux, SMMU identity). caihong's UEFI never touches SE4, so the
 * Windows driver does it here. Register values are SM8650's (Linux mainline
 * gcc-sm8650.c / pinctrl-sm8650.c), the write sequence mirrors what
 * SharkyWoA/NovatekTouch does on SM8550 (sheng) from Windows:
 *   GCC vote reg 0x52008: core_2x bit18, core bit19, m_ahb bit20, s_ahb bit21, s4 bit26
 *   halt regs (bit31 = CLK_OFF): 0x23154 0x23144 0x2313c 0x23140 0x183bc
 *   GPLL0 enable 0x52020 bit0
 *   SE4 RCG cmd_rcgr 0x183c8, CFG +4: src 0 = BI_TCXO (19.2 MHz), div 1 -> 19.2 MHz sclk
 *     (SeReinit divides it by 2 -> 9.6 MHz SPI, as on tb710)
 *   TLMM GPIO48..51: func 1 (qup1_se4), 6 mA (code 2), no pull -> 0x84
 *   apps-SMMU @0x15000000: SID 0xA3 -> shared bypass context bank (last bank)
 * ========================================================================== */
#define GCC_GPLL0_EN       0x52020u
#define GCC_QUP1_VOTE      0x52008u
#define GCC_QUP1_VOTE_BITS 0x043C0000u   /* bit18|19|20|21|26 */
#define GCC_S4_RCG         0x183C8u

static const ULONG g_GccHaltRegs[5] = { 0x23154u, 0x23144u, 0x2313Cu, 0x23140u, 0x183BCu };

static ULONG GccRd(PTOUCH_DEV_EXT E, ULONG off) {
    return ReadReg32((volatile ULONG *)(E->GccBase + off));
}
static VOID GccWr(PTOUCH_DEV_EXT E, ULONG off, ULONG v) {
    WriteReg32((volatile ULONG *)(E->GccBase + off), v);
}

/* Each step is flushed to C:\Windows\caihongtouch.log BEFORE the risky access, so a
 * 900E dump tells us the exact access that faulted (caihong XPU-locks some clock regs). */
static VOID BringUpMark(PTOUCH_DEV_EXT E, const char *tag) {
    LogAppendStr(E, "BU "); LogAppendStr(E, tag); LogAppendStr(E, "\r\n");
    LogFlushToFile(E);
}

static VOID BringUpVal(PTOUCH_DEV_EXT E, const char *label, ULONG v) {
    LogAppendStr(E, "BU "); LogAppendStr(E, label); LogAppendStr(E, "=0x"); LogAppendHex(E, v, 8);
    LogAppendStr(E, "\r\n");
    LogFlushToFile(E);
}

static BOOLEAN TouchBringUpSe4(PTOUCH_DEV_EXT E) {
    PHYSICAL_ADDRESS pa;
    ULONG t, i, vote, cmd, cfg, v;
    BOOLEAN clkOk = FALSE;

    BringUpMark(E, "S0 enter");
    if (E->GccBase == NULL) {
        pa.QuadPart = (LONGLONG)GCC_PHYS;
        E->GccBase = (PUCHAR)MmMapIoSpaceEx(pa, GCC_MAP_SIZE, PAGE_READWRITE | PAGE_NOCACHE);
    }
    if (E->TlmmSpiBase == NULL) {
        pa.QuadPart = (LONGLONG)TLMM_SPI48_PHYS;
        E->TlmmSpiBase = (PUCHAR)MmMapIoSpaceEx(pa, 0x4000u, PAGE_READWRITE | PAGE_NOCACHE);
    }
    if (E->GccBase == NULL || E->TlmmSpiBase == NULL) {
        BringUpMark(E, "S1 map-FAIL");
        return FALSE;
    }
    BringUpMark(E, "S1 maps-ok");

    /* ---- read-only probes ---- */
    BringUpMark(E, "S2a READ 0x52008");
    vote = GccRd(E, GCC_QUP1_VOTE);
    BringUpVal(E, "S2a vote", vote);
    BringUpMark(E, "S2b READ 0x183bc");
    v = GccRd(E, 0x183BCu);
    BringUpVal(E, "S2b s4cbcr", v);
    BringUpMark(E, "S2c READ 0x183cc");
    cfg = GccRd(E, GCC_S4_RCG + 4u);
    BringUpVal(E, "S2c rcgcfg", cfg);
    BringUpMark(E, "S2d READ 0x52020");
    v = GccRd(E, GCC_GPLL0_EN);
    BringUpVal(E, "S2d gpll0en", v);

    /* ---- W1: GPLL0 vote bit ---- */
    BringUpMark(E, "W1 WRITE 0x52020");
    GccWr(E, GCC_GPLL0_EN, v | 1u);
    BringUpVal(E, "W1 rb", GccRd(E, GCC_GPLL0_EN));

    /* ---- W2: QUP1 wrap + SE4 branch vote ---- */
    BringUpMark(E, "W2 WRITE 0x52008");
    GccWr(E, GCC_QUP1_VOTE, vote | GCC_QUP1_VOTE_BITS);
    BringUpVal(E, "W2 rb", GccRd(E, GCC_QUP1_VOTE));
    BringUpMark(E, "W2b poll halts");
    for (t = 0; t < 2000u; t++) {
        BOOLEAN ok = TRUE;
        for (i = 0; i < 5u; i++) {
            if ((GccRd(E, g_GccHaltRegs[i]) & 0x80000000u) != 0u) { ok = FALSE; break; }
        }
        if (ok) break;
        KeStallExecutionProcessor(10);
    }
    v = GccRd(E, 0x183BCu);
    BringUpVal(E, "W2b s4cbcr", v);
    clkOk = ((v & 0x80000000u) == 0u);   /* CLK_OFF clear => SE4 branch really running */

    /* ---- W3: SE4 RCG -> BI_TCXO 19.2 MHz, div 1 ---- */
    BringUpMark(E, "W3a WRITE 0x183cc CFG");
    GccWr(E, GCC_S4_RCG + 4u, 0x1u);
    BringUpMark(E, "W3b WRITE 0x183c8 CMD");
    cmd = GccRd(E, GCC_S4_RCG);
    GccWr(E, GCC_S4_RCG, (cmd | 1u) & ~0x0u);
    for (t = 0; t < 5000u; t++) {
        if ((GccRd(E, GCC_S4_RCG) & 1u) == 0u) break;
        KeStallExecutionProcessor(1);
    }
    BringUpVal(E, "W3 rcgcfg", GccRd(E, GCC_S4_RCG + 4u));
    BringUpVal(E, "W3 rcgcmd", GccRd(E, GCC_S4_RCG));

    /* ---- W4: TLMM GPIO48..51 -> qup1_se4 (func 1, 6 mA, no pull) ---- */
    BringUpMark(E, "W4 WRITE tlmm 48-51");
    for (i = 0; i < 4u; i++) {
        WriteReg32((volatile ULONG *)(E->TlmmSpiBase + i * 0x1000u), 0x84u);
    }
    LogAppendStr(E, "BU W4 g48=0x"); LogAppendHex(E, ReadReg32((volatile ULONG *)(E->TlmmSpiBase + 0x0000u)), 8);
    LogAppendStr(E, " g49=0x"); LogAppendHex(E, ReadReg32((volatile ULONG *)(E->TlmmSpiBase + 0x1000u)), 8);
    LogAppendStr(E, " g50=0x"); LogAppendHex(E, ReadReg32((volatile ULONG *)(E->TlmmSpiBase + 0x2000u)), 8);
    LogAppendStr(E, " g51=0x"); LogAppendHex(E, ReadReg32((volatile ULONG *)(E->TlmmSpiBase + 0x3000u)), 8);
    LogAppendStr(E, "\r\n");
    LogFlushToFile(E);

    /* ---- W5: GPIO162 -> plain gpio input ---- */
    BringUpMark(E, "W5 WRITE gpio162 cfg");
    if (E->Gpio162Base != NULL) WriteReg32((volatile ULONG *)(E->Gpio162Base + 0x00u), 0x0u);
    BringUpMark(E, "W6 done");
    return clkOk;
}

/* apps-SMMU bypass for the SE4 DMA stream (port of SharkyWoA/NovatekTouch SmmuBypass.h logic) */
static ULONG SmmuRd(PTOUCH_DEV_EXT E, ULONG off) {
    return ReadReg32((volatile ULONG *)(E->SmmuBase + off));
}
static VOID SmmuWr(PTOUCH_DEV_EXT E, ULONG off, ULONG v) {
    WriteReg32((volatile ULONG *)(E->SmmuBase + off), v);
}

static BOOLEAN TouchSmmuBypass(PTOUCH_DEV_EXT E, ULONG dma, ULONG bytes) {
    PHYSICAL_ADDRESS pa;
    ULONG idr0, idr1, idr2, count, banks, pages, bank, slot = 0xFFFFFFFFu, i;
    ULONG matches = 0, sharing = 0, cb, sctlr, cbar, cba2r, smr, s2cr, mask;
    BOOLEAN reuse = FALSE, bankReady;

    if (E->SmmuBase == NULL) {
        pa.QuadPart = (LONGLONG)SMMU_PHYS;
        E->SmmuBase = (PUCHAR)MmMapIoSpaceEx(pa, SMMU_MAP_SIZE, PAGE_READWRITE | PAGE_NOCACHE);
    }
    if (E->SmmuBase == NULL) { LogAppendStr(E, "smmu: map fail\r\n"); return FALSE; }

    BringUpMark(E, "M2 READ smmu idr");
    idr0 = SmmuRd(E, 0x20u); idr1 = SmmuRd(E, 0x24u); idr2 = SmmuRd(E, 0x28u);
    LogAppendStr(E, "smmu idr0=0x"); LogAppendHex(E, idr0, 8);
    LogAppendStr(E, " idr1=0x"); LogAppendHex(E, idr1, 8);
    LogAppendStr(E, " idr2=0x"); LogAppendHex(E, idr2, 8);
    LogAppendStr(E, "\r\n");
    LogFlushToFile(E);
    if ((idr0 & (1u << 30)) == 0u || (idr2 & (1u << 12)) == 0u) {
        LogAppendStr(E, "smmu: not AArch64 S1 capable\r\n");
        return FALSE;
    }
    count = idr0 & 0xFFu;
    banks = idr1 & 0xFFu;
    pages = 1u << (((idr1 >> 28) & 7u) + 1u);
    if ((idr1 >> 31) || count == 0u || pages > 128u || banks < 2u || banks > 128u || (pages + banks) * 4096u > 0xd0000u) {
        LogAppendStr(E, "smmu: unsupported geometry\r\n");
        return FALSE;
    }
    if (count > 128u) count = 128u;
    bank = banks - 1u;
    BringUpMark(E, "M3 scan SMR/S2CR");
    for (i = 0; i < count; i++) {
        smr = SmmuRd(E, 0x800u + 4u * i);
        if ((smr & 0x80000000u) == 0u) { if (slot == 0xFFFFFFFFu) slot = i; continue; }
        s2cr = SmmuRd(E, 0xc00u + 4u * i);
        mask = (smr >> 16) & 0x7FFFu;
        {
            BOOLEAN ourBank = (((s2cr >> 16) & 3u) == 0u) && ((s2cr & 0xFFu) == bank);
            if (((smr ^ SE4_SMMU_SID) & 0xFFFFu & ~mask) == 0u) {
                matches++;
                if (matches > 1u || mask != 0u || !ourBank) { LogAppendStr(E, "smmu: conflicting stream mapping\r\n"); return FALSE; }
                reuse = TRUE; slot = i;
            } else if (ourBank) {
                sharing++;
            }
        }
    }
    BringUpMark(E, "M4 READ cb regs");
    cb = (pages + bank) * 4096u;
    sctlr = SmmuRd(E, cb);
    cbar = SmmuRd(E, 0x1000u + 4u * bank);
    cba2r = SmmuRd(E, 0x1800u + 4u * bank);
    bankReady = (sctlr == 0u && cbar == 0x10000u && (cba2r & ~1u) == 0u && (cba2r & 1u) != 0u);
    if ((sctlr & 1u) != 0u || ((sharing != 0u || reuse) && !bankReady)) {
        LogAppendStr(E, "smmu: reserved bank is not a bypass bank\r\n");
        return FALSE;
    }
    if (slot == 0xFFFFFFFFu) { LogAppendStr(E, "smmu: no free stream match group\r\n"); return FALSE; }
    if (!bankReady) {
        BringUpMark(E, "M5 WRITE bypass bank");
        SmmuWr(E, cb, 0u);
        SmmuWr(E, 0x1800u + 4u * bank, 1u);
        SmmuWr(E, 0x1000u + 4u * bank, 0x10000u);
    }
    if (SmmuRd(E, cb) != 0u || SmmuRd(E, 0x1800u + 4u * bank) != 1u || SmmuRd(E, 0x1000u + 4u * bank) != 0x10000u) {
        LogAppendStr(E, "smmu: bypass bank readback failed\r\n");
        return FALSE;
    }
    if (!reuse) {
        BringUpMark(E, "M6 WRITE stream S2CR/SMR");
        SmmuWr(E, 0xc00u + 4u * slot, bank);
        if (SmmuRd(E, 0xc00u + 4u * slot) != bank) { LogAppendStr(E, "smmu: s2cr readback failed\r\n"); return FALSE; }
        SmmuWr(E, 0x800u + 4u * slot, 0x80000000u | SE4_SMMU_SID);
    }
    if (SmmuRd(E, 0x800u + 4u * slot) != (0x80000000u | SE4_SMMU_SID) || SmmuRd(E, 0xc00u + 4u * slot) != bank) {
        LogAppendStr(E, "smmu: stream mapping readback failed\r\n");
        return FALSE;
    }
    LogAppendStr(E, "smmu SID a3 ok slot="); LogAppendHex(E, slot, 2);
    LogAppendStr(E, " bank="); LogAppendHex(E, bank, 2);
    LogAppendStr(E, reuse ? " (reused)" : "");
    LogAppendStr(E, "\r\n");
    LogFlushToFile(E);
    (VOID)dma; (VOID)bytes;
    return TRUE;
}

static NTSTATUS TouchStartHw(PTOUCH_DEV_EXT E) {
    PHYSICAL_ADDRESS pa, lo, hi, bnd;
    OBJECT_ATTRIBUTES oa;
    HANDLE hThread = NULL;
    NTSTATUS st;

    if (E->Running) return STATUS_SUCCESS;

    if (E->SeBase == NULL) {
        pa.QuadPart = (LONGLONG)SE4_PHYS;
        E->SeBase = (PUCHAR)MmMapIoSpaceEx(pa, 0x1000, PAGE_READWRITE | PAGE_NOCACHE);
        if (E->SeBase == NULL) return STATUS_INSUFFICIENT_RESOURCES;
    }
    if (E->Gpio161Base == NULL) {
        pa.QuadPart = (LONGLONG)TLMM_GPIO161_PHYS;
        E->Gpio161Base = (PUCHAR)MmMapIoSpaceEx(pa, 0x1000, PAGE_READWRITE | PAGE_NOCACHE);
    }
    if (E->Gpio162Base == NULL) {
        pa.QuadPart = (LONGLONG)TLMM_GPIO162_PHYS;
        E->Gpio162Base = (PUCHAR)MmMapIoSpaceEx(pa, 0x1000, PAGE_READWRITE | PAGE_NOCACHE);
    }
    if (E->DmaVa == NULL) {
        lo.QuadPart = 0;
        hi.QuadPart = 0xFFFFFFFFLL; /* below 4 GB for SMMU 0..4GB identity map */
        bnd.QuadPart = 0;
        E->DmaVa = (PUCHAR)MmAllocateContiguousMemorySpecifyCache(DMA_ALLOC_SIZE, lo, hi, bnd, MmNonCached);
        if (E->DmaVa == NULL) return STATUS_INSUFFICIENT_RESOURCES;
        E->DmaPa = (ULONG)MmGetPhysicalAddress(E->DmaVa).QuadPart;
    }

    /* SM8650 SE4 bring-up (tb710touch relied on Lenovo UEFI for this; caihong UEFI never does it).
     * Staged + flushed log: if an XPU-locked register write/read faults (900E dump), the last
     * "BU ..." marker in C:\Windows\caihongtouch.log identifies the exact access. */
    {
        BOOLEAN bu = TouchBringUpSe4(E);
        LogAppendStr(E, bu ? "bringup RESULT ok\r\n" : "bringup RESULT failed\r\n");
        LogFlushToFile(E);
        if (!bu) {
            E->Running = 0;
            return STATUS_SUCCESS;   /* never touch SE4/SMMU without the SE4 clock */
        }
    }
    (VOID)TouchSmmuBypass(E, E->DmaPa, DMA_ALLOC_SIZE);
    LogFlushToFile(E);

    if (!E->TimerResSet) {
        ExSetTimerResolution(10000u, TRUE);
        E->TimerResSet = TRUE;
    }

    E->StopFlag = 0;
    E->Running = 1;
    InitObjAttr(&oa, NULL, OBJ_KERNEL_HANDLE);
    st = PsCreateSystemThread(&hThread, THREAD_ALL_ACCESS, &oa, NULL, NULL, TouchThread, E);
    if (!NT_SUCCESS(st)) {
        E->Running = 0;
        return st;
    }
    ObReferenceObjectByHandle(hThread, THREAD_ALL_ACCESS, NULL, KernelMode, &E->ThreadObj, NULL);
    ZwClose(hThread);
    if (E->PowerCbReg == NULL) {
        (VOID)PoRegisterPowerSettingCallback(NULL, &GUID_CONSOLE_DISPLAY_STATE, TouchPowerSettingCb, E, &E->PowerCbReg);
    }
    return STATUS_SUCCESS;
}

static VOID TouchStopHw(PTOUCH_DEV_EXT E) {
    if (E->PowerCbReg != NULL) {
        (VOID)PoUnregisterPowerSettingCallback(E->PowerCbReg);
        E->PowerCbReg = NULL;
    }
    E->StopFlag = 1;
    KeSetEvent(&E->WakeEvent, IO_NO_INCREMENT, FALSE);
    if (E->ThreadObj != NULL) {
        KeWaitForSingleObject(E->ThreadObj, Executive, KernelMode, FALSE, NULL);
        ObfDereferenceObject(E->ThreadObj);
        E->ThreadObj = NULL;
    }
    TouchCancelAllPendingIrps(E);
    if (E->TimerResSet) {
        ExSetTimerResolution(10000u, FALSE);
        E->TimerResSet = FALSE;
    }
    if (E->DmaVa != NULL) {
        MmFreeContiguousMemorySpecifyCache(E->DmaVa, DMA_ALLOC_SIZE, MmNonCached);
        E->DmaVa = NULL;
        E->DmaPa = 0;
    }
    if (E->SeBase != NULL) {
        MmUnmapIoSpace(E->SeBase, 0x1000);
        E->SeBase = NULL;
    }
    if (E->Gpio161Base != NULL) {
        MmUnmapIoSpace(E->Gpio161Base, 0x1000);
        E->Gpio161Base = NULL;
    }
    if (E->Gpio162Base != NULL) {
        MmUnmapIoSpace(E->Gpio162Base, 0x1000);
        E->Gpio162Base = NULL;
    }
    if (E->GccBase != NULL) {
        MmUnmapIoSpace(E->GccBase, GCC_MAP_SIZE);
        E->GccBase = NULL;
    }
    if (E->TlmmSpiBase != NULL) {
        MmUnmapIoSpace(E->TlmmSpiBase, 0x4000u);
        E->TlmmSpiBase = NULL;
    }
    if (E->SmmuBase != NULL) {
        MmUnmapIoSpace(E->SmmuBase, SMMU_MAP_SIZE);
        E->SmmuBase = NULL;
    }
}

/* ---- WDM HID Minidriver Dispatch Routines ---- */
static NTSTATUS SyncCompletion(PDEVICE_OBJECT DevObj, PIRP Irp, PVOID Ctx) {
    (VOID)DevObj;
    (VOID)Irp;
    KeSetEvent((PKEVENT)Ctx, IO_NO_INCREMENT, FALSE);
    return STATUS_MORE_PROCESSING_REQUIRED;
}

static NTSTATUS TouchAddDevice(PDRIVER_OBJECT DrvObj, PDEVICE_OBJECT FunctionalDevObj) {
    (VOID)DrvObj;
    PTOUCH_DEV_EXT E = GetMiniExt(FunctionalDevObj);
    memset(E, 0, sizeof(*E));
    E->Self = FunctionalDevObj;
    KeInitializeSpinLock(&E->Lock);
    KeInitializeEvent(&E->WakeEvent, NotificationEvent, FALSE);
    TLOG("AddDevice FDO=%p\n", FunctionalDevObj);
    return STATUS_SUCCESS;
}

static NTSTATUS TouchCreateClose(PDEVICE_OBJECT DevObj, PIRP Irp) {
    (VOID)DevObj;
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IofCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS TouchInternalIoctl(PDEVICE_OBJECT DevObj, PIRP Irp) {
    PTOUCH_DEV_EXT E = GetMiniExt(DevObj);
    PIO_STACK_LOCATION sp = IoGetCurrentIrpStackLocation(Irp);
    ULONG code   = sp->Parameters.DeviceIoControl.IoControlCode;
    ULONG outLen = sp->Parameters.DeviceIoControl.OutputBufferLength;
    NTSTATUS st  = STATUS_NOT_SUPPORTED;
    ULONG_PTR info = 0;

    switch (code) {
    case IOCTL_HID_GET_DEVICE_DESCRIPTOR:
        if (Irp->UserBuffer == NULL || outLen < sizeof(HID_DESCRIPTOR)) {
            st = STATUS_BUFFER_TOO_SMALL;
        } else {
            PHID_DESCRIPTOR desc = (PHID_DESCRIPTOR)Irp->UserBuffer;
            desc->bLength = sizeof(HID_DESCRIPTOR);
            desc->bDescriptorType = 0x21u; /* HID_HID_DESCRIPTOR_TYPE */
            desc->bcdHID = 0x0111u;
            desc->bCountry = 0x00u;
            desc->bNumDescriptors = 1u;
            desc->DescriptorList[0].bReportType = 0x22u; /* HID_REPORT_DESCRIPTOR_TYPE */
            desc->DescriptorList[0].wReportLength = (USHORT)sizeof(g_HidReportDesc);
            info = sizeof(HID_DESCRIPTOR);
            st = STATUS_SUCCESS;
        }
        break;

    case IOCTL_HID_GET_REPORT_DESCRIPTOR:
        if (Irp->UserBuffer == NULL || outLen < sizeof(g_HidReportDesc)) {
            st = STATUS_BUFFER_TOO_SMALL;
        } else {
            memcpy(Irp->UserBuffer, g_HidReportDesc, sizeof(g_HidReportDesc));
            info = sizeof(g_HidReportDesc);
            st = STATUS_SUCCESS;
        }
        break;

    case IOCTL_HID_GET_DEVICE_ATTRIBUTES:
        if (Irp->UserBuffer == NULL || outLen < sizeof(HID_DEVICE_ATTRIBUTES)) {
            st = STATUS_BUFFER_TOO_SMALL;
        } else {
            PHID_DEVICE_ATTRIBUTES attr = (PHID_DEVICE_ATTRIBUTES)Irp->UserBuffer;
            memset(attr, 0, sizeof(*attr));
            attr->Size          = sizeof(HID_DEVICE_ATTRIBUTES);
            attr->VendorID      = 0x2A70u; /* OnePlus */
            attr->ProductID     = 0x3653u; /* caihong NT36532 */
            attr->VersionNumber = 0x0100u;
            info = sizeof(HID_DEVICE_ATTRIBUTES);
            st = STATUS_SUCCESS;
        }
        break;

    case IOCTL_HID_READ_REPORT: {
        if (Irp->UserBuffer == NULL || outLen < HID_TOUCH_REPORT_LEN) {
            st = STATUS_BUFFER_TOO_SMALL;
            break;
        }
        KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&E->Lock);
        if (E->QueueCount > 0u) {
            memcpy(Irp->UserBuffer, E->ReportQueue[E->QueueHead], HID_TOUCH_REPORT_LEN);
            E->QueueHead = (E->QueueHead + 1u) % REPORT_QUEUE_CAP;
            E->QueueCount--;
            E->ReportsSent++;
            KeReleaseSpinLock(&E->Lock, oldIrql);
            Irp->IoStatus.Status = STATUS_SUCCESS;
            Irp->IoStatus.Information = HID_TOUCH_REPORT_LEN;
            IofCompleteRequest(Irp, IO_NO_INCREMENT);
            return STATUS_SUCCESS;
        }

        ULONG slot = MAX_PENDING_IRPS;
        for (ULONG i = 0; i < MAX_PENDING_IRPS; i++) {
            if (E->PendingIrps[i] == NULL) { slot = i; break; }
        }
        if (slot == MAX_PENDING_IRPS) {
            KeReleaseSpinLock(&E->Lock, oldIrql);
            st = STATUS_INSUFFICIENT_RESOURCES;
            break;
        }

        IoMarkIrpPending(Irp);
        IoSetCancelRoutine(Irp, TouchCancelReadIrp);
        if (Irp->Cancel) {
            if (IoSetCancelRoutine(Irp, NULL) != NULL) {
                KeReleaseSpinLock(&E->Lock, oldIrql);
                Irp->IoStatus.Status = STATUS_CANCELLED;
                Irp->IoStatus.Information = 0;
                IofCompleteRequest(Irp, IO_NO_INCREMENT);
                return STATUS_CANCELLED;
            }
            /* Cancel routine will complete it */
            KeReleaseSpinLock(&E->Lock, oldIrql);
            return STATUS_PENDING;
        }
        E->PendingIrps[slot] = Irp;
        KeReleaseSpinLock(&E->Lock, oldIrql);
        return STATUS_PENDING;
    }

    case IOCTL_HID_GET_FEATURE: {
        PHID_XFER_PACKET pkt = (PHID_XFER_PACKET)Irp->UserBuffer;
        if (pkt == NULL || pkt->reportBuffer == NULL) {
            st = STATUS_INVALID_PARAMETER;
        } else if (pkt->reportId == HID_REPORT_ID_MAXCOUNT) {
            if (pkt->reportBufferLen < 2u) {
                st = STATUS_BUFFER_TOO_SMALL;
            } else {
                pkt->reportBuffer[0] = HID_REPORT_ID_MAXCOUNT;
                pkt->reportBuffer[1] = TOUCH_MAX_FINGERS;
                info = 2u;
                st = STATUS_SUCCESS;
            }
        } else if (pkt->reportId == HID_REPORT_ID_THQA) {
            if (pkt->reportBufferLen < 257u) {
                st = STATUS_BUFFER_TOO_SMALL;
            } else {
                pkt->reportBuffer[0] = HID_REPORT_ID_THQA;
                memcpy(pkt->reportBuffer + 1, g_ThqaBlob, 256u);
                info = 257u;
                st = STATUS_SUCCESS;
            }
        } else {
            st = STATUS_INVALID_DEVICE_REQUEST;
        }
        break;
    }

    case IOCTL_HID_ACTIVATE_DEVICE:
    case IOCTL_HID_DEACTIVATE_DEVICE:
        st = STATUS_SUCCESS;
        info = 0;
        break;

    default:
        st = STATUS_NOT_SUPPORTED;
        info = 0;
        break;
    }

    Irp->IoStatus.Status = st;
    Irp->IoStatus.Information = info;
    IofCompleteRequest(Irp, IO_NO_INCREMENT);
    return st;
}

static NTSTATUS TouchPnP(PDEVICE_OBJECT DevObj, PIRP Irp) {
    PTOUCH_DEV_EXT E = GetMiniExt(DevObj);
    PDEVICE_OBJECT nextDev = GetNextDev(DevObj);
    PIO_STACK_LOCATION sp = IoGetCurrentIrpStackLocation(Irp);
    UCHAR minor = sp->MinorFunction;

    if (minor == IRP_MN_START_DEVICE) {
        KEVENT ev;
        KeInitializeEvent(&ev, NotificationEvent, FALSE);
        IoCopyCurrentIrpStackLocationToNext(Irp);
        IoSetCompletionRoutine(Irp, SyncCompletion, &ev);
        NTSTATUS st = IofCallDriver(nextDev, Irp);
        if (st == STATUS_PENDING) {
            KeWaitForSingleObject(&ev, Executive, KernelMode, FALSE, NULL);
            st = Irp->IoStatus.Status;
        }
        if (NT_SUCCESS(st)) {
            st = TouchStartHw(E);
        }
        Irp->IoStatus.Status = st;
        IofCompleteRequest(Irp, IO_NO_INCREMENT);
        return st;
    }

    if (minor == IRP_MN_STOP_DEVICE ||
        minor == IRP_MN_REMOVE_DEVICE ||
        minor == IRP_MN_SURPRISE_REMOVAL) {
        TouchStopHw(E);
    }

    IoCopyCurrentIrpStackLocationToNext(Irp);
    return IofCallDriver(nextDev, Irp);
}

static NTSTATUS TouchPower(PDEVICE_OBJECT DevObj, PIRP Irp) {
    PoStartNextPowerIrp(Irp);
    IoCopyCurrentIrpStackLocationToNext(Irp);
    return PoCallDriver(GetNextDev(DevObj), Irp);
}

static NTSTATUS TouchSystemControl(PDEVICE_OBJECT DevObj, PIRP Irp) {
    IoCopyCurrentIrpStackLocationToNext(Irp);
    return IofCallDriver(GetNextDev(DevObj), Irp);
}

static VOID TouchUnload(PDRIVER_OBJECT DrvObj) {
    (VOID)DrvObj;
    TLOG("Unload\n");
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    HID_MINIDRIVER_REGISTRATION reg;

    DriverObject->DriverExtension->AddDevice                  = TouchAddDevice;
    DriverObject->DriverUnload                                = TouchUnload;
    DriverObject->MajorFunction[IRP_MJ_CREATE]                = TouchCreateClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE]                 = TouchCreateClose;
    DriverObject->MajorFunction[IRP_MJ_INTERNAL_DEVICE_CONTROL] = TouchInternalIoctl;
    DriverObject->MajorFunction[IRP_MJ_PNP]                   = TouchPnP;
    DriverObject->MajorFunction[IRP_MJ_POWER]                 = TouchPower;
    DriverObject->MajorFunction[IRP_MJ_SYSTEM_CONTROL]        = TouchSystemControl;

    memset(&reg, 0, sizeof(reg));
    reg.Revision            = HID_REVISION;
    reg.DriverObject        = DriverObject;
    reg.RegistryPath        = RegistryPath;
    reg.DeviceExtensionSize = sizeof(TOUCH_DEV_EXT);
    reg.DevicesArePolled    = FALSE;

    NTSTATUS st = HidRegisterMinidriver(&reg);
    TLOG("DriverEntry HidRegisterMinidriver -> 0x%08X\n", (ULONG)st);
    return st;
}
