/*
 * tb710batt.sys — Native Windows 11 ARM64 Battery Class Minidriver (battc.sys)
 * for OnePlus Pad Pro (OPD2404 / SM8650). Read-only battery telemetry.
 *
 * Data source: the already-installed tb710adsp.sys owns the ADSP GLINK
 * transport (PMIC_RTR_ADSP_APPS channel). This driver never touches SMEM,
 * IPCC or SPMI; its worker thread simply sends IOCTL_ADSP_RUN_STAGE
 * (stage 23, arg 0 = battery property GET, owner 0x800A, opcode 0x30) to
 * \Device\Tb710AdspPil every 5 s and receives ex0 = capacity (0..10000 =
 * 0.01 %) and ex1 = status (1 charging, 2 discharging, 3 not charging,
 * 4 full). All ADSP requests are read-only GETs; no charger SET is ever sent.
 *
 * ABI header wdm_batt.h is copied from the TB710FU WOA reference (MIT)
 * and verified against ARM64 battc.sys 26300.
 *
 * Device ID: ROOT\TB710BATT (Class = Battery)
 * Diagnostics: C:\Windows\tb710batt.log
 */

#include "wdm_batt.h"

#define BATT_TAG              0x4F504432u /* 'OPD2' */
#define BATT_NOMINAL_MV       3890u       /* single-cell Li-Ion nominal (mV) */
#define BATT_DESIGN_MAH       9492u       /* OPD2404 design/full capacity (mAh, ADSP prop 16/17) */
#define BATT_DESIGN_MWH       ((BATT_DESIGN_MAH * BATT_NOMINAL_MV) / 1000u)
#define BATT_POLL_MS          5000u
#define BATT_IOCTL_TIMEOUT_MS 20000u

#define IOCTL_ADSP_RUN_STAGE  0x222404u

#define FILE_READ_DATA        0x0001u

typedef struct _ADSP_STAGE_IN {
    int32_t  stage;
    uint32_t arg;
} ADSP_STAGE_IN;

typedef struct _ADSP_STAGE_OUT {
    int32_t  stage, rc;
    uint32_t done_mask, x0_lo, x0_hi, x1_lo, x1_hi, ex0, ex1, ex2, ex3;
} ADSP_STAGE_OUT;
_Static_assert(sizeof(ADSP_STAGE_IN) == 8, "ADSP_STAGE_IN size");
_Static_assert(sizeof(ADSP_STAGE_OUT) == 44, "ADSP_STAGE_OUT size");

NTKERNELAPI PIRP IoBuildDeviceIoControlRequest(
    ULONG IoControlCode, PDEVICE_OBJECT DeviceObject,
    PVOID InputBuffer, ULONG InputBufferLength,
    PVOID OutputBuffer, ULONG OutputBufferLength,
    BOOLEAN InternalDeviceIoControl, PKEVENT Event, PIO_STATUS_BLOCK IoStatusBlock);
NTKERNELAPI NTSTATUS IoGetDeviceObjectPointer(
    PUNICODE_STRING ObjectName, ULONG DesiredAccess,
    PVOID *FileObject, PDEVICE_OBJECT *DeviceObject);
NTKERNELAPI VOID ObfDereferenceObject(PVOID Object);

#define LOG_BUF_CAP 4096u

typedef struct _BATT_EXT {
    PDEVICE_OBJECT Fdo;
    PDEVICE_OBJECT LowerDevice;
    PDEVICE_OBJECT Pdo;
    PVOID          ClassHandle;
    PVOID          WorkerThread;
    KSPIN_LOCK     Lock;
    KEVENT         StopEvent;
    volatile LONG  Stopping;

    /* Cached telemetry, protected by Lock */
    BOOLEAN        HasValidData;
    BOOLEAN        NotifyEnabled;
    ULONG          DesignMwh;
    ULONG          FullMwh;
    ULONG          RemainingMwh;
    ULONG          VoltageMv;
    LONG           RateMw;
    ULONG          TempDeciK;
    ULONG          CycleCount;
    ULONG          TteSec;
    ULONG          PowerState;
    ULONG          SocPct;
    ULONG          RawCap;
    ULONG          RawStatus;
    BATTERY_NOTIFY Notify;

    /* Worker diagnostics + log ring (worker thread, PASSIVE only) */
    ULONG          Polls;
    ULONG          OkSamples;
    ULONG          FailSamples;
    ULONG          LastLoggedCap;
    ULONG          LastLoggedStatus;
    CHAR           LogBuf[LOG_BUF_CAP];
    ULONG          LogLen;
} BATT_EXT, *PBATT_EXT;

/* ---- freestanding memcpy/memset ---- */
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

/* ---- log helpers (same pattern as TB710FU tb710batt) ---- */
static VOID LogAppendStr(PBATT_EXT Ext, PCSTR s) {
    while (*s && Ext->LogLen + 1 < LOG_BUF_CAP) Ext->LogBuf[Ext->LogLen++] = *s++;
    Ext->LogBuf[Ext->LogLen] = '\0';
}
static VOID LogAppendU32(PBATT_EXT Ext, ULONG v) {
    CHAR tmp[16]; int i = 0;
    if (v == 0) tmp[i++] = '0';
    else { while (v && i < 15) { tmp[i++] = (CHAR)('0' + (v % 10u)); v /= 10u; } }
    while (i > 0 && Ext->LogLen + 1 < LOG_BUF_CAP) Ext->LogBuf[Ext->LogLen++] = tmp[--i];
    Ext->LogBuf[Ext->LogLen] = '\0';
}
static VOID LogAppendS32(PBATT_EXT Ext, LONG v) {
    if (v < 0) { LogAppendStr(Ext, "-"); LogAppendU32(Ext, (ULONG)(-(LONGLONG)v)); }
    else LogAppendU32(Ext, (ULONG)v);
}
static VOID LogAppendHex(PBATT_EXT Ext, ULONG v) {
    static const CHAR hex[] = "0123456789ABCDEF";
    LogAppendStr(Ext, "0x");
    for (int sh = 28; sh >= 0; sh -= 4) {
        if (Ext->LogLen + 1 < LOG_BUF_CAP) Ext->LogBuf[Ext->LogLen++] = hex[(v >> sh) & 0xFu];
    }
    Ext->LogBuf[Ext->LogLen] = '\0';
}
static VOID LogFlushFile(PBATT_EXT Ext) {
    UNICODE_STRING path;
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK iosb;
    HANDLE h = NULL;
    RtlInitUnicodeString(&path, L"\\??\\C:\\Windows\\tb710batt.log");
    InitObjAttr(&oa, &path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE);
    memset(&iosb, 0, sizeof(iosb));
    NTSTATUS st = ZwCreateFile(&h, GENERIC_WRITE | SYNCHRONIZE, &oa, &iosb, NULL,
                               FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OVERWRITE_IF,
                               FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    if (NT_SUCCESS(st) && h) {
        LARGE_INTEGER off;
        off.QuadPart = 0;
        (void)ZwWriteFile(h, NULL, NULL, NULL, &iosb, Ext->LogBuf, Ext->LogLen, &off, NULL);
        ZwClose(h);
    }
}

/* ---- ADSP battery query (read-only stage 23 via tb710adsp) ---- */
static BOOLEAN QueryAdspBattery(ULONG *CapRaw, ULONG *StatusRaw, LONG *StageRc) {
    *CapRaw = 0xFFFFFFFFu; *StatusRaw = 0; *StageRc = -1;
    UNICODE_STRING devName;
    RtlInitUnicodeString(&devName, L"\\??\\Tb710AdspPil");
    PVOID fileObj = NULL;
    PDEVICE_OBJECT devObj = NULL;
    NTSTATUS st = IoGetDeviceObjectPointer(&devName, FILE_READ_DATA, &fileObj, &devObj);
    if (!NT_SUCCESS(st) || devObj == NULL) {
        if (fileObj) ObfDereferenceObject(fileObj);
        return FALSE;
    }

    ADSP_STAGE_IN in;
    in.stage = 23;
    in.arg = 0;
    ADSP_STAGE_OUT out;
    memset(&out, 0, sizeof(out));
    KEVENT ev;
    KeInitializeEvent(&ev, NotificationEvent, FALSE);
    IO_STATUS_BLOCK iosb;
    memset(&iosb, 0, sizeof(iosb));

    PIRP irp = IoBuildDeviceIoControlRequest(IOCTL_ADSP_RUN_STAGE, devObj,
                                             &in, sizeof(in), &out, sizeof(out),
                                             FALSE, &ev, &iosb);
    BOOLEAN ok = FALSE;
    if (irp != NULL) {
        NTSTATUS cs = IofCallDriver(devObj, irp);
        if (cs == STATUS_PENDING) {
            LARGE_INTEGER tv;
            tv.QuadPart = -((LONGLONG)BATT_IOCTL_TIMEOUT_MS * 10000LL);
            cs = KeWaitForSingleObject(&ev, Executive, KernelMode, FALSE, &tv);
        }
        NTSTATUS fs = (cs == STATUS_PENDING) ? STATUS_TIMEOUT : iosb.Status;
        if (NT_SUCCESS(fs)) {
            *StageRc = out.rc;
            if (out.rc == 0 && out.ex0 <= 10000u && out.ex1 >= 1u && out.ex1 <= 4u) {
                *CapRaw = out.ex0;
                *StatusRaw = out.ex1;
                ok = TRUE;
            }
        }
    }
    ObfDereferenceObject(fileObj);
    return ok;
}

static VOID PollBatteryOnce(PBATT_EXT Ext) {
    Ext->Polls++;
    ULONG capRaw = 0, stRaw = 0;
    LONG innerRc = -1;
    if (!QueryAdspBattery(&capRaw, &stRaw, &innerRc)) {
        Ext->FailSamples++;
        if (Ext->FailSamples == 1u || (Ext->FailSamples % 12u) == 0u) {
            if (Ext->LogLen > LOG_BUF_CAP - 256u) Ext->LogLen = 0u;
            LogAppendStr(Ext, "FAIL #"); LogAppendU32(Ext, Ext->FailSamples);
            LogAppendStr(Ext, " rc="); LogAppendS32(Ext, innerRc);
            LogAppendStr(Ext, " poll="); LogAppendU32(Ext, Ext->Polls);
            LogAppendStr(Ext, "\r\n");
            LogFlushFile(Ext);
        }
        return;
    }

    ULONG fullMwh = BATT_DESIGN_MWH;
    ULONG remMwh = (ULONG)(((ULONGLONG)fullMwh * (ULONGLONG)capRaw) / 10000ULL);
    if (remMwh > fullMwh) remMwh = fullMwh;
    ULONG socPct = (capRaw + 50u) / 100u;
    if (socPct > 100u) socPct = 100u;

    /* ADSP status: 1=charging, 2=discharging, 3=not charging, 4=full */
    ULONG ps = 0;
    switch (stRaw) {
    case 1u: ps = BATTERY_POWER_ON_LINE | BATTERY_CHARGING; break;
    case 2u: ps = BATTERY_DISCHARGING; break;
    case 3u: ps = BATTERY_POWER_ON_LINE; break;
    case 4u: ps = BATTERY_POWER_ON_LINE; break;
    default: ps = BATTERY_DISCHARGING; break;
    }
    if ((ps & BATTERY_DISCHARGING) && socPct <= 5u) ps |= BATTERY_CRITICAL;

    KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&Ext->Lock);
    BOOLEAN first = !Ext->HasValidData;
    ULONG prevPs = Ext->PowerState;
    ULONG prevSoc = Ext->SocPct;
    Ext->HasValidData  = TRUE;
    Ext->DesignMwh     = BATT_DESIGN_MWH;
    Ext->FullMwh       = fullMwh;
    Ext->RemainingMwh  = remMwh;
    Ext->VoltageMv     = BATTERY_UNKNOWN_VOLTAGE;
    Ext->RateMw        = BATTERY_UNKNOWN_RATE;
    Ext->TempDeciK     = 2981u;
    Ext->CycleCount    = 0;
    Ext->TteSec        = BATTERY_UNKNOWN_TIME;
    Ext->PowerState    = ps;
    Ext->SocPct        = socPct;
    Ext->RawCap        = capRaw;
    Ext->RawStatus     = stRaw;
    BOOLEAN notify = FALSE;
    if (first || ps != prevPs || socPct != prevSoc) {
        notify = TRUE;
    } else if (Ext->NotifyEnabled) {
        if (ps != Ext->Notify.PowerState ||
            remMwh <= Ext->Notify.LowCapacity ||
            remMwh >= Ext->Notify.HighCapacity) {
            notify = TRUE;
        }
    }
    KeReleaseSpinLock(&Ext->Lock, oldIrql);

    Ext->OkSamples++;
    if (notify && Ext->ClassHandle) {
        (void)BatteryClassStatusNotify(Ext->ClassHandle);
    }

    if (first || stRaw != Ext->LastLoggedStatus || Ext->LastLoggedCap == 0xFFFFFFFFu ||
        Ext->OkSamples <= 3u || (Ext->OkSamples % 12u) == 0u) {
        if (Ext->LogLen > LOG_BUF_CAP - 256u) Ext->LogLen = 0u;
        LogAppendStr(Ext, "SAMPLE #"); LogAppendU32(Ext, Ext->OkSamples);
        LogAppendStr(Ext, ": soc="); LogAppendU32(Ext, socPct);
        LogAppendStr(Ext, "% raw="); LogAppendU32(Ext, capRaw);
        LogAppendStr(Ext, " st="); LogAppendU32(Ext, stRaw);
        LogAppendStr(Ext, " ps="); LogAppendHex(Ext, ps);
        LogAppendStr(Ext, " remMwh="); LogAppendU32(Ext, remMwh);
        LogAppendStr(Ext, "/"); LogAppendU32(Ext, fullMwh);
        LogAppendStr(Ext, " fail="); LogAppendU32(Ext, Ext->FailSamples);
        LogAppendStr(Ext, "\r\n");
        LogFlushFile(Ext);
    }
    Ext->LastLoggedCap = capRaw;
    Ext->LastLoggedStatus = stRaw;
}

static VOID NTAPI BattWorkerThread(PVOID Ctx) {
    PBATT_EXT Ext = (PBATT_EXT)Ctx;
    LogAppendStr(Ext, "TB710BATT (OPD2404) v1.0.0.1 read-only battery minidriver started\r\n");
    LogAppendStr(Ext, "cfg: pollMs="); LogAppendU32(Ext, BATT_POLL_MS);
    LogAppendStr(Ext, " designMah="); LogAppendU32(Ext, BATT_DESIGN_MAH);
    LogAppendStr(Ext, " nominalMv="); LogAppendU32(Ext, BATT_NOMINAL_MV);
    LogAppendStr(Ext, "\r\n");
    LogFlushFile(Ext);

    for (;;) {
        if (__atomic_load_n(&Ext->Stopping, __ATOMIC_SEQ_CST)) break;
        PollBatteryOnce(Ext);
        LARGE_INTEGER iv;
        iv.QuadPart = -((LONGLONG)BATT_POLL_MS * 10000LL);
        NTSTATUS w = KeWaitForSingleObject(&Ext->StopEvent, Executive, KernelMode, FALSE, &iv);
        if (w == STATUS_SUCCESS || __atomic_load_n(&Ext->Stopping, __ATOMIC_SEQ_CST)) break;
    }
    PsTerminateSystemThread(STATUS_SUCCESS);
}

/* ---- Battery class callbacks (read-only) ---- */
static NTSTATUS BattQueryTag(PVOID Context, PULONG BatteryTag) {
    (void)Context;
    if (!BatteryTag) return STATUS_INVALID_PARAMETER;
    *BatteryTag = BATT_TAG;
    return STATUS_SUCCESS;
}

static NTSTATUS BattQueryInformation(PVOID Context, ULONG BatteryTag,
                                     BATTERY_QUERY_INFORMATION_LEVEL Level, LONG AtRate,
                                     PVOID Buffer, ULONG BufferLength, PULONG ReturnedLength) {
    PBATT_EXT Ext = (PBATT_EXT)Context;
    (void)AtRate;
    if (BatteryTag != BATT_TAG) return STATUS_NO_SUCH_DEVICE;
    if (!ReturnedLength) return STATUS_INVALID_PARAMETER;
    *ReturnedLength = 0;

    static const WCHAR kDevName[]  = L"OPD2404 Battery";
    static const WCHAR kMfgName[]  = L"OnePlus";
    static const WCHAR kUniqueId[] = L"OPD2404-SM8650-BATTMGR";

    KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&Ext->Lock);
    BOOLEAN valid  = Ext->HasValidData;
    ULONG design   = valid ? Ext->DesignMwh : BATT_DESIGN_MWH;
    ULONG full     = valid ? Ext->FullMwh : BATT_DESIGN_MWH;
    ULONG rem      = valid ? Ext->RemainingMwh : (BATT_DESIGN_MWH / 2u);
    ULONG tempDk   = valid ? Ext->TempDeciK : 2981u;
    ULONG cycles   = valid ? Ext->CycleCount : 0u;
    ULONG tteSec   = valid ? Ext->TteSec : BATTERY_UNKNOWN_TIME;
    ULONG ps       = valid ? Ext->PowerState : BATTERY_POWER_ON_LINE;
    LONG  rateMw   = valid ? Ext->RateMw : BATTERY_UNKNOWN_RATE;
    KeReleaseSpinLock(&Ext->Lock, oldIrql);

    BATTERY_INFORMATION bi;
    BATTERY_REPORTING_SCALE scale;
    ULONG ulongVal = 0;
    const VOID *src = NULL;
    ULONG len = 0;

    switch (Level) {
    case BatteryInformation:
        memset(&bi, 0, sizeof(bi));
        bi.Capabilities = BATTERY_SYSTEM_BATTERY;
        bi.Technology = 1;
        bi.Chemistry[0] = 'L'; bi.Chemistry[1] = 'I'; bi.Chemistry[2] = 'O'; bi.Chemistry[3] = 'N';
        bi.DesignedCapacity = design;
        bi.FullChargedCapacity = full;
        bi.DefaultAlert1 = (full * 5u) / 100u;
        bi.DefaultAlert2 = (full * 10u) / 100u;
        bi.CriticalBias = 0;
        bi.CycleCount = cycles;
        src = &bi; len = sizeof(bi);
        break;
    case BatteryGranularityInformation:
        scale.Granularity = 10u;
        scale.Capacity = full;
        src = &scale; len = sizeof(scale);
        break;
    case BatteryTemperature:
        ulongVal = tempDk;
        src = &ulongVal; len = sizeof(ulongVal);
        break;
    case BatteryEstimatedTime: {
        if ((ps & BATTERY_DISCHARGING) && tteSec != BATTERY_UNKNOWN_TIME) {
            ulongVal = tteSec;
        } else {
            ulongVal = BATTERY_UNKNOWN_TIME;
        }
        src = &ulongVal; len = sizeof(ulongVal);
        break;
    }
    case BatteryDeviceName:
        src = kDevName; len = sizeof(kDevName); break;
    case BatteryManufactureName:
        src = kMfgName; len = sizeof(kMfgName); break;
    case BatteryUniqueID:
        src = kUniqueId; len = sizeof(kUniqueId); break;
    default:
        return STATUS_INVALID_DEVICE_REQUEST;
    }
    (void)rateMw; (void)rem;
    *ReturnedLength = len;
    if (BufferLength < len) return STATUS_BUFFER_TOO_SMALL;
    if (src && Buffer && len > 0) memcpy(Buffer, src, len);
    return STATUS_SUCCESS;
}

static NTSTATUS BattQueryStatus(PVOID Context, ULONG BatteryTag, PBATTERY_STATUS BatteryStatus) {
    PBATT_EXT Ext = (PBATT_EXT)Context;
    if (BatteryTag != BATT_TAG) return STATUS_NO_SUCH_DEVICE;
    if (!BatteryStatus) return STATUS_INVALID_PARAMETER;
    KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&Ext->Lock);
    if (Ext->HasValidData) {
        BatteryStatus->PowerState = Ext->PowerState;
        BatteryStatus->Capacity   = Ext->RemainingMwh;
        BatteryStatus->Voltage    = Ext->VoltageMv;
        BatteryStatus->Rate       = Ext->RateMw;
    } else {
        BatteryStatus->PowerState = BATTERY_POWER_ON_LINE;
        BatteryStatus->Capacity   = BATTERY_UNKNOWN_CAPACITY;
        BatteryStatus->Voltage    = BATTERY_UNKNOWN_VOLTAGE;
        BatteryStatus->Rate       = BATTERY_UNKNOWN_RATE;
    }
    KeReleaseSpinLock(&Ext->Lock, oldIrql);
    return STATUS_SUCCESS;
}

static NTSTATUS BattSetStatusNotify(PVOID Context, ULONG BatteryTag, PBATTERY_NOTIFY BatteryNotify) {
    PBATT_EXT Ext = (PBATT_EXT)Context;
    if (BatteryTag != BATT_TAG) return STATUS_NO_SUCH_DEVICE;
    if (!BatteryNotify) return STATUS_INVALID_PARAMETER;
    KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&Ext->Lock);
    Ext->Notify = *BatteryNotify;
    Ext->NotifyEnabled = TRUE;
    KeReleaseSpinLock(&Ext->Lock, oldIrql);
    return STATUS_SUCCESS;
}

static NTSTATUS BattDisableStatusNotify(PVOID Context) {
    PBATT_EXT Ext = (PBATT_EXT)Context;
    KIRQL oldIrql = KeAcquireSpinLockRaiseToDpc(&Ext->Lock);
    Ext->NotifyEnabled = FALSE;
    KeReleaseSpinLock(&Ext->Lock, oldIrql);
    return STATUS_SUCCESS;
}

static NTSTATUS BattSetInformation(PVOID Context, ULONG BatteryTag,
                                   BATTERY_SET_INFORMATION_LEVEL Level, PVOID Buffer) {
    (void)Context; (void)BatteryTag; (void)Level; (void)Buffer;
    return STATUS_NOT_SUPPORTED; /* read-only battery: never change charge state */
}

/* ---- WDM dispatch ---- */
static NTSTATUS BattSyncComplete(PDEVICE_OBJECT Dev, PIRP Irp, PVOID Ctx) {
    (void)Dev; (void)Irp;
    KeSetEvent((PKEVENT)Ctx, IO_NO_INCREMENT, FALSE);
    return STATUS_MORE_PROCESSING_REQUIRED;
}

static NTSTATUS BattForwardSync(PBATT_EXT Ext, PIRP Irp) {
    KEVENT ev;
    KeInitializeEvent(&ev, NotificationEvent, FALSE);
    IoCopyCurrentIrpStackLocationToNext(Irp);
    IoSetCompletionRoutine(Irp, BattSyncComplete, &ev);
    NTSTATUS st = IofCallDriver(Ext->LowerDevice, Irp);
    if (st == STATUS_PENDING) {
        KeWaitForSingleObject(&ev, Executive, KernelMode, FALSE, NULL);
        st = Irp->IoStatus.Status;
    }
    return st;
}

static NTSTATUS BattCreateClose(PDEVICE_OBJECT Dev, PIRP Irp) {
    (void)Dev;
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IofCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS BattDeviceControl(PDEVICE_OBJECT Dev, PIRP Irp) {
    PBATT_EXT Ext = (PBATT_EXT)Dev->DeviceExtension;
    NTSTATUS st = STATUS_NOT_SUPPORTED;
    if (Ext->ClassHandle) st = BatteryClassIoctl(Ext->ClassHandle, Irp);
    if (st == STATUS_NOT_SUPPORTED) {
        IoSkipCurrentIrpStackLocation(Irp);
        st = IofCallDriver(Ext->LowerDevice, Irp);
    }
    return st;
}

static VOID BattStopWorker(PBATT_EXT Ext) {
    __atomic_store_n(&Ext->Stopping, 1, __ATOMIC_SEQ_CST);
    KeSetEvent(&Ext->StopEvent, IO_NO_INCREMENT, FALSE);
    if (Ext->WorkerThread) {
        KeWaitForSingleObject(Ext->WorkerThread, Executive, KernelMode, FALSE, NULL);
        ObfDereferenceObject(Ext->WorkerThread);
        Ext->WorkerThread = NULL;
    }
}

static NTSTATUS BattPnp(PDEVICE_OBJECT Dev, PIRP Irp) {
    PBATT_EXT Ext = (PBATT_EXT)Dev->DeviceExtension;
    PIO_STACK_LOCATION sp = IoGetCurrentIrpStackLocation(Irp);
    NTSTATUS st;

    switch (sp->MinorFunction) {
    case IRP_MN_START_DEVICE:
        st = BattForwardSync(Ext, Irp);
        if (NT_SUCCESS(st)) {
            BATTERY_MINIPORT_INFO info;
            memset(&info, 0, sizeof(info));
            info.MajorVersion        = BATTERY_CLASS_MAJOR_VERSION;
            info.MinorVersion        = BATTERY_CLASS_MINOR_VERSION;
            info.Context             = Ext;
            info.QueryTag            = BattQueryTag;
            info.QueryInformation    = BattQueryInformation;
            info.SetInformation      = BattSetInformation;
            info.QueryStatus         = BattQueryStatus;
            info.SetStatusNotify     = BattSetStatusNotify;
            info.DisableStatusNotify = BattDisableStatusNotify;
            info.Pdo                 = Ext->Pdo;
            info.DeviceName          = NULL;
            st = BatteryClassInitializeDevice(&info, &Ext->ClassHandle);
            if (NT_SUCCESS(st)) {
                __atomic_store_n(&Ext->Stopping, 0, __ATOMIC_SEQ_CST);
                KeClearEvent(&Ext->StopEvent);
                HANDLE hThread = NULL;
                OBJECT_ATTRIBUTES oa;
                InitObjAttr(&oa, NULL, OBJ_KERNEL_HANDLE);
                NTSTATUS tst = PsCreateSystemThread(&hThread, THREAD_ALL_ACCESS, &oa, NULL, NULL,
                                                    BattWorkerThread, Ext);
                if (NT_SUCCESS(tst) && hThread) {
                    ObReferenceObjectByHandle(hThread, THREAD_ALL_ACCESS, NULL, KernelMode,
                                              &Ext->WorkerThread, NULL);
                    ZwClose(hThread);
                } else {
                    __atomic_store_n(&Ext->Stopping, 1, __ATOMIC_SEQ_CST);
                }
            }
        }
        Irp->IoStatus.Status = st;
        IofCompleteRequest(Irp, IO_NO_INCREMENT);
        return st;

    case IRP_MN_QUERY_REMOVE_DEVICE:
    case IRP_MN_CANCEL_REMOVE_DEVICE:
    case IRP_MN_QUERY_STOP_DEVICE:
    case IRP_MN_CANCEL_STOP_DEVICE:
    case IRP_MN_STOP_DEVICE:
        Irp->IoStatus.Status = STATUS_SUCCESS;
        IoSkipCurrentIrpStackLocation(Irp);
        return IofCallDriver(Ext->LowerDevice, Irp);

    case IRP_MN_SURPRISE_REMOVAL:
        __atomic_store_n(&Ext->Stopping, 1, __ATOMIC_SEQ_CST);
        KeSetEvent(&Ext->StopEvent, IO_NO_INCREMENT, FALSE);
        Irp->IoStatus.Status = STATUS_SUCCESS;
        IoSkipCurrentIrpStackLocation(Irp);
        return IofCallDriver(Ext->LowerDevice, Irp);

    case IRP_MN_REMOVE_DEVICE:
        BattStopWorker(Ext);
        if (Ext->ClassHandle) {
            (void)BatteryClassUnload(Ext->ClassHandle);
            Ext->ClassHandle = NULL;
        }
        Irp->IoStatus.Status = STATUS_SUCCESS;
        IoSkipCurrentIrpStackLocation(Irp);
        st = IofCallDriver(Ext->LowerDevice, Irp);
        IoDetachDevice(Ext->LowerDevice);
        IoDeleteDevice(Dev);
        return st;

    case IRP_MN_QUERY_CAPABILITIES:
        st = BattForwardSync(Ext, Irp);
        if (NT_SUCCESS(st) && sp->Parameters.DeviceCapabilities.Capabilities) {
            sp->Parameters.DeviceCapabilities.Capabilities->Flags |= (1u << 7) | (1u << 8);
        }
        Irp->IoStatus.Status = st;
        IofCompleteRequest(Irp, IO_NO_INCREMENT);
        return st;

    default:
        IoSkipCurrentIrpStackLocation(Irp);
        return IofCallDriver(Ext->LowerDevice, Irp);
    }
}

static NTSTATUS BattPower(PDEVICE_OBJECT Dev, PIRP Irp) {
    PBATT_EXT Ext = (PBATT_EXT)Dev->DeviceExtension;
    PoStartNextPowerIrp(Irp);
    IoSkipCurrentIrpStackLocation(Irp);
    return PoCallDriver(Ext->LowerDevice, Irp);
}

static NTSTATUS BattSystemControl(PDEVICE_OBJECT Dev, PIRP Irp) {
    PBATT_EXT Ext = (PBATT_EXT)Dev->DeviceExtension;
    IoSkipCurrentIrpStackLocation(Irp);
    return IofCallDriver(Ext->LowerDevice, Irp);
}

static NTSTATUS BattAddDevice(PDRIVER_OBJECT DriverObject, PDEVICE_OBJECT Pdo) {
    PDEVICE_OBJECT fdo = NULL;
    NTSTATUS st = IoCreateDevice(DriverObject, sizeof(BATT_EXT), NULL, FILE_DEVICE_BATTERY,
                                 FILE_DEVICE_SECURE_OPEN, FALSE, &fdo);
    if (!NT_SUCCESS(st)) return st;
    PBATT_EXT Ext = (PBATT_EXT)fdo->DeviceExtension;
    memset(Ext, 0, sizeof(*Ext));
    Ext->Fdo = fdo;
    Ext->Pdo = Pdo;
    KeInitializeSpinLock(&Ext->Lock);
    KeInitializeEvent(&Ext->StopEvent, NotificationEvent, FALSE);
    Ext->DesignMwh = BATT_DESIGN_MWH;
    Ext->FullMwh = BATT_DESIGN_MWH;
    Ext->RemainingMwh = BATT_DESIGN_MWH / 2u;
    Ext->VoltageMv = BATTERY_UNKNOWN_VOLTAGE;
    Ext->RateMw = BATTERY_UNKNOWN_RATE;
    Ext->TempDeciK = 2981u;
    Ext->TteSec = BATTERY_UNKNOWN_TIME;
    Ext->LastLoggedCap = 0xFFFFFFFFu;
    Ext->LastLoggedStatus = 0xFFFFFFFFu;

    Ext->LowerDevice = IoAttachDeviceToDeviceStack(fdo, Pdo);
    if (!Ext->LowerDevice) {
        IoDeleteDevice(fdo);
        return STATUS_NO_SUCH_DEVICE;
    }
    fdo->Flags |= DO_BUFFERED_IO | DO_POWER_PAGABLE;
    fdo->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}

static VOID BattUnload(PDRIVER_OBJECT DriverObject) {
    (void)DriverObject;
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
    (void)RegistryPath;
    DriverObject->DriverExtension->AddDevice            = BattAddDevice;
    DriverObject->DriverUnload                          = BattUnload;
    DriverObject->MajorFunction[IRP_MJ_CREATE]          = BattCreateClose;
    DriverObject->MajorFunction[IRP_MJ_CLOSE]           = BattCreateClose;
    DriverObject->MajorFunction[IRP_MJ_DEVICE_CONTROL]  = BattDeviceControl;
    DriverObject->MajorFunction[IRP_MJ_PNP]             = BattPnp;
    DriverObject->MajorFunction[IRP_MJ_POWER]           = BattPower;
    DriverObject->MajorFunction[IRP_MJ_SYSTEM_CONTROL]  = BattSystemControl;
    return STATUS_SUCCESS;
}
