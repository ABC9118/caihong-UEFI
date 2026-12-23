/*
 * caihongkeys.sys - read-only SPMI button reader for caihong (OnePlus Pad Pro,
 * SM8650 / pineapple).  Phase 1 "emergency input" kernel side.
 *
 * What it does
 *   A system thread maps the SPMI PMIC arbiter (v7) AP-owned windows and polls
 *   three PMIC registers through the arbiter's *observer* channel, exactly the
 *   register set the UEFI CaiHongSpmiKeys driver already proved on this board:
 *
 *     ARB_CORE 0x0C400000 (ver, APID count, PPID map @+0x2000)
 *     ARB_CFG  0x0C42D000 (owner @4*APID)
 *     ARB_OBS  0x0C440000 (per-APID channel = 0x20*APID; cmd @+0,
 *                          state @+8 bit0=done bits1-3=err, data @+0x18)
 *
 *     PMK8550 PON   PPID 0x013 / RT_STS 0x1310: bit7 KPDPWR (power),
 *                                              bit6 RESIN  (volume up)
 *     PM8550 GPIO6  PPID 0x18D / RT_STS 0x8D10: bit0 active-low (volume down)
 *
 *   Only 1-byte EXT_READL observer commands are issued: zero PMIC writes, zero
 *   interrupt/clock/arbiter re-configuration.  Same access method as the
 *   Lenovo Xiaoxin Pad Pro GT tb710batt.sys (SM8650) SPMI observer read and
 *   the OnePlus Pad Pro UEFI key driver; on this board the UEFI twin printed
 *   "PON APID=533 GPIO6 APID=559".
 *
 *   Debounced edges become PRESS / RELEASE events in a 64-entry ring that
 *   user mode drains through \\.\CaiHongKeys (CAIHONGKEYS_IOCTL_GET_EVENTS).
 *   Key-to-keystroke mapping lives in the helper (caihongkeys.exe).
 *
 * Device: legacy control device \Device\CaiHongKeys (no PnP, no AddDevice);
 * installed as a test-signed kernel service by the logon script.
 * Log: \SystemRoot\caihongkeys.log (truncated on each driver start).
 */
#include <ntddk.h>
#include "caihongkeys_ioctl.h"

#define SPMI_CORE_PHYS    0x0C400000ULL
#define SPMI_CORE_SIZE    0x4000u
#define SPMI_CFG_PHYS     0x0C42D000ULL
#define SPMI_CFG_SIZE     0x1000u
#define SPMI_OBS_PHYS     0x0C440000ULL
#define SPMI_OBS_SIZE     0x8000u

#define PPID_PON          0x013u
#define PPID_GPIO6        0x18Du
#define REG_PON_RT_STS    0x1310u
#define REG_GPIO6_RT_STS  0x8D10u

#define POLL_MS           10u
#define DEBOUNCE_SAMPLES  3u      /* 3 stable samples ~= 30 ms */
#define EVENT_RING        64u
#define MAX_APID          1024u
#define LOG_PATH          L"\\SystemRoot\\caihongkeys.log"

typedef struct _KEYS_EXT {
    PDEVICE_OBJECT Device;
    KSPIN_LOCK     Lock;
    KEVENT         StopEvent;
    PKTHREAD       Thread;

    volatile ULONG *SpmiCore;
    volatile ULONG *SpmiCfg;
    volatile ULONG *SpmiObs;

    ULONG PonApid;
    ULONG GpioApid;
    ULONG ArbVersion;
    ULONG SpmiOk;
    ULONG RawBits;
    ULONG StableBits;
    ULONG SampleCount;
    ULONG ErrCount;
    ULONG LastErrState;
    ULONG PressCount[3];       /* PWR, VOLUP, VOLDOWN */

    CAIHONGKEYS_EVENT Events[EVENT_RING];
    ULONG EvHead;              /* next write */
    ULONG EvTail;              /* next read */
    ULONG EvCount;
} KEYS_EXT;

/* ------------------------------------------------------------------ log -- */

static PFILE_OBJECT gLogFile;
static LARGE_INTEGER gLogPos;

static VOID LogRaw(PCSTR S, ULONG Len)
{
    IO_STATUS_BLOCK iosb;
    if (!gLogFile || !Len) return;
    (VOID)ZwWriteFile(gLogFile, NULL, NULL, NULL, &iosb, (PVOID)S, Len, &gLogPos, NULL);
    gLogPos.QuadPart += (LONGLONG)Len;
}

static VOID LogStr(PCSTR S)
{
    ULONG n = 0;
    while (S[n]) n++;
    LogRaw(S, n);
}

/* prints "Label=value" (decimal or 0x hex) followed by CRLF */
static VOID LogNum(PCSTR Label, ULONG V, BOOLEAN Hex)
{
    static const char hx[] = "0123456789ABCDEF";
    char b[64];
    ULONG n = 0, i;
    PCSTR p = Label;
    while (*p && n < 40) b[n++] = *p++;
    b[n++] = '=';
    if (Hex) {
        b[n++] = '0'; b[n++] = 'x';
        for (i = 0; i < 8; i++) b[n++] = hx[(V >> (28 - i * 4)) & 0xF];
    } else {
        char t[12];
        ULONG tn = 0;
        if (V == 0) t[tn++] = '0';
        while (V && tn < 12) { t[tn++] = (char)('0' + (V % 10u)); V /= 10u; }
        while (tn) b[n++] = t[--tn];
    }
    b[n++] = '\r'; b[n++] = '\n';
    LogRaw(b, n);
}

static VOID LogFlush(VOID)
{
    IO_STATUS_BLOCK iosb;
    if (gLogFile) (VOID)ZwFlushBuffersFile(gLogFile, &iosb);
}

static VOID LogOpen(VOID)
{
    OBJECT_ATTRIBUTES oa;
    IO_STATUS_BLOCK iosb;
    UNICODE_STRING path;
    RtlInitUnicodeString(&path, LOG_PATH);
    InitializeObjectAttributes(&oa, &path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    gLogPos.QuadPart = 0;
    (VOID)ZwCreateFile(&gLogFile, GENERIC_WRITE | SYNCHRONIZE, &oa, &iosb, NULL, 0,
                       FILE_SHARE_READ, FILE_OVERWRITE_IF, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
}

static VOID LogClose(VOID)
{
    if (gLogFile) { (VOID)ZwClose(gLogFile); gLogFile = NULL; }
}

/* ----------------------------------------------------------------- spmi -- */

/* Strictly read-only one-byte observer read (EXT_READL), as tb710batt.c. */
static BOOLEAN SpmiReadByte(KEYS_EXT *E, ULONG Apid, ULONG Addr, UCHAR *Val)
{
    volatile ULONG *obs;
    ULONG i, st = 0;

    if (Apid >= MAX_APID) return FALSE;
    obs = (volatile ULONG *)((PUCHAR)E->SpmiObs + 0x20UL * Apid);
    obs[1] = 0;                              /* clear status */
    KeMemoryBarrier();
    obs[0] = (1u << 27) | ((Addr & 0xFFu) << 4);
    KeMemoryBarrier();
    for (i = 0; i < 4000u; i++) {
        st = obs[2];
        if (st & 1u) break;
        KeStallExecutionProcessor(2);
    }
    E->LastErrState = st;
    if ((st & 1u) == 0u) return FALSE;
    if ((st & 0xEu) != 0u) return FALSE;
    *Val = (UCHAR)(obs[6] & 0xFFu);
    return TRUE;
}

static BOOLEAN SpmiFindApid(KEYS_EXT *E, ULONG Ppid, ULONG *ApidOut)
{
    ULONG i, count = E->SpmiCore[1] & 0x7FFu;
    if (count == 0 || count > MAX_APID) count = MAX_APID;
    for (i = 0; i < count; i++) {
        ULONG map = E->SpmiCore[(0x2000u / 4u) + i];
        ULONG owner;
        if (map == 0u || ((map >> 8) & 0xFFFu) != Ppid) continue;
        owner = E->SpmiCfg[i];
        if ((owner & 7u) != 0u) continue;
        *ApidOut = i;
        return TRUE;
    }
    return FALSE;
}

/* --------------------------------------------------------------- events -- */

static VOID EmitEvent(KEYS_EXT *E, ULONG Key, ULONG Type, ULONG DurationMs)
{
    KIRQL old;
    CAIHONGKEYS_EVENT *ev;

    KeAcquireSpinLock(&E->Lock, &old);
    if (E->EvCount < EVENT_RING) {
        ev = &E->Events[E->EvHead];
        ev->Key = Key;
        ev->Type = Type;
        ev->DurationMs = DurationMs;
        ev->Reserved = 0;
        E->EvHead = (E->EvHead + 1u) % EVENT_RING;
        E->EvCount++;
    }
    KeReleaseSpinLock(&E->Lock, old);

    LogStr("ev ");
    LogStr(Key == CAIHONGKEYS_KEY_POWER ? "PWR " : (Key == CAIHONGKEYS_KEY_VOLUP ? "VOLUP " : "VOLDOWN "));
    if (Type == CAIHONGKEYS_EVT_PRESS) {
        LogStr("press\r\n");
    } else {
        LogStr("release ");
        LogNum("dur", DurationMs, FALSE);
    }
    LogFlush();
}

/* --------------------------------------------------------------- thread -- */

static VOID KeysThread(PVOID Context)
{
    KEYS_EXT *E = (KEYS_EXT *)Context;
    PHYSICAL_ADDRESS pa;
    LARGE_INTEGER wait;
    ULONG attempt, ver = 0;
    UCHAR bPon = 0, bGpio = 0;
    BOOLEAN have = FALSE;
    ULONG stable = 0, cand = 0, candN = 0, lastRaw = 0xFFFFFFFFu;
    ULONG pressTick[3] = {0, 0, 0};
    ULONG errRun = 0;

    LogOpen();
    LogStr("caihongkeys 1.0.0 start\r\n");
    LogFlush();

    pa.QuadPart = (LONGLONG)SPMI_CORE_PHYS;
    E->SpmiCore = (volatile ULONG *)MmMapIoSpaceEx(pa, SPMI_CORE_SIZE, PAGE_READONLY | PAGE_NOCACHE);
    pa.QuadPart = (LONGLONG)SPMI_CFG_PHYS;
    E->SpmiCfg = (volatile ULONG *)MmMapIoSpaceEx(pa, SPMI_CFG_SIZE, PAGE_READONLY | PAGE_NOCACHE);
    pa.QuadPart = (LONGLONG)SPMI_OBS_PHYS;
    E->SpmiObs = (volatile ULONG *)MmMapIoSpaceEx(pa, SPMI_OBS_SIZE, PAGE_READWRITE | PAGE_NOCACHE);
    if (!E->SpmiCore || !E->SpmiCfg || !E->SpmiObs) {
        LogStr("map failed ");
        LogNum("core", E->SpmiCore != NULL, FALSE);
        LogNum("cfg", E->SpmiCfg != NULL, FALSE);
        LogNum("obs", E->SpmiObs != NULL, FALSE);
        LogFlush();
        goto done;
    }

    for (attempt = 0; attempt < 20u; attempt++) {
        ver = E->SpmiCore[0];
        E->ArbVersion = ver;
        if ((ver & 0xF0000000u) == 0x70000000u &&
            SpmiFindApid(E, PPID_PON, &E->PonApid) &&
            SpmiFindApid(E, PPID_GPIO6, &E->GpioApid)) {
            have = TRUE;
            break;
        }
        wait.QuadPart = -2500000LL; /* 250 ms */
        (VOID)KeWaitForSingleObject(&E->StopEvent, Executive, KernelMode, FALSE, &wait);
    }
    LogStr("arb ");
    LogNum("ver", ver, TRUE);
    if (!have) {
        LogStr("APID search failed (pon/gpio)\r\n");
        LogFlush();
        goto done;
    }
    E->SpmiOk = 1;
    LogNum("PON apid", E->PonApid, FALSE);
    LogNum("GPIO6 apid", E->GpioApid, FALSE);
    LogFlush();

    /* first read right away, then every POLL_MS via the stop-event timeout */
    for (;;) {
        ULONG now = 0, tick;
        BOOLEAN okP, okG;

        okP = SpmiReadByte(E, E->PonApid, REG_PON_RT_STS, &bPon);
        okG = SpmiReadByte(E, E->GpioApid, REG_GPIO6_RT_STS, &bGpio);

        if (okP && okG) {
            if (errRun) {
                LogStr("spmi read recovered, ");
                LogNum("errs", errRun, FALSE);
                errRun = 0;
            }
            E->SampleCount++;
            now = 0;
            if (bPon & 0x80u) now |= CAIHONGKEYS_KEY_POWER;
            if (bPon & 0x40u) now |= CAIHONGKEYS_KEY_VOLUP;
            if ((bGpio & 0x01u) == 0u) now |= CAIHONGKEYS_KEY_VOLDOWN;
            E->RawBits = now;
            if (now != lastRaw) {
                lastRaw = now;
                LogNum("raw bits", now, FALSE);
            }

            if (now != cand) { cand = now; candN = 1; }
            else if (candN < DEBOUNCE_SAMPLES) candN++;

            if (candN >= DEBOUNCE_SAMPLES && cand != stable) {
                ULONG pressed = cand & ~stable;
                ULONG released = stable & ~cand;
                ULONG k;
                tick = (ULONG)(KeQueryInterruptTime() / 10000ULL);
                for (k = 0; k < 3u; k++) {
                    ULONG bit = 1u << k;
                    if (released & bit) {
                        EmitEvent(E, bit, CAIHONGKEYS_EVT_RELEASE, tick - pressTick[k]);
                    }
                }
                for (k = 0; k < 3u; k++) {
                    ULONG bit = 1u << k;
                    if (pressed & bit) {
                        pressTick[k] = tick;
                        E->PressCount[k]++;
                        EmitEvent(E, bit, CAIHONGKEYS_EVT_PRESS, 0);
                    }
                }
                stable = cand;
                E->StableBits = stable;
            }
        } else {
            E->ErrCount++;
            errRun++;
            if (errRun <= 3u) {
                LogStr("spmi read failed ");
                LogNum("okP", okP, FALSE);
                LogNum("okG", okG, FALSE);
                LogNum("st", E->LastErrState, TRUE);
                LogFlush();
            }
        }

        wait.QuadPart = -10000LL * (LONGLONG)POLL_MS;
        if (KeWaitForSingleObject(&E->StopEvent, Executive, KernelMode, FALSE, &wait) != STATUS_TIMEOUT) {
            break;
        }
    }

done:
    E->SpmiOk = 0;
    LogStr("caihongkeys thread exit\r\n");
    LogFlush();
    if (E->SpmiCore) { MmUnmapIoSpace((PVOID)E->SpmiCore, SPMI_CORE_SIZE); E->SpmiCore = NULL; }
    if (E->SpmiCfg)  { MmUnmapIoSpace((PVOID)E->SpmiCfg, SPMI_CFG_SIZE);  E->SpmiCfg = NULL; }
    if (E->SpmiObs)  { MmUnmapIoSpace((PVOID)E->SpmiObs, SPMI_OBS_SIZE);  E->SpmiObs = NULL; }
    LogClose();
    PsTerminateSystemThread(STATUS_SUCCESS);
}

/* -------------------------------------------------------------- dispatch -- */

static NTSTATUS KeysCreateClose(PDEVICE_OBJECT Dev, PIRP Irp)
{
    UNREFERENCED_PARAMETER(Dev);
    Irp->IoStatus.Status = STATUS_SUCCESS;
    Irp->IoStatus.Information = 0;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return STATUS_SUCCESS;
}

static NTSTATUS KeysIoctl(PDEVICE_OBJECT Dev, PIRP Irp)
{
    PIO_STACK_LOCATION sl = IoGetCurrentIrpStackLocation(Irp);
    KEYS_EXT *E = (KEYS_EXT *)Dev->DeviceExtension;
    ULONG code = sl->Parameters.DeviceIoControl.IoControlCode;
    ULONG outLen = sl->Parameters.DeviceIoControl.OutputBufferLength;
    PVOID buf = Irp->AssociatedIrp.SystemBuffer;
    NTSTATUS st = STATUS_INVALID_DEVICE_REQUEST;
    ULONG info = 0;

    switch (code) {
    case CAIHONGKEYS_IOCTL_GET_STATE: {
        CAIHONGKEYS_STATE *s;
        if (outLen < sizeof(CAIHONGKEYS_STATE) || !buf) { st = STATUS_BUFFER_TOO_SMALL; break; }
        s = (CAIHONGKEYS_STATE *)buf;
        RtlZeroMemory(s, sizeof(*s));
        s->Magic = 0x594B4843u; /* 'CHKY' */
        s->Version = 1;
        s->SpmiOk = E->SpmiOk;
        s->PonApid = E->PonApid;
        s->GpioApid = E->GpioApid;
        s->ArbVersion = E->ArbVersion;
        s->RawBits = E->RawBits;
        s->StableBits = E->StableBits;
        s->SampleCount = E->SampleCount;
        s->ErrCount = E->ErrCount;
        s->LastErrState = E->LastErrState;
        s->PressCount[0] = E->PressCount[0];
        s->PressCount[1] = E->PressCount[1];
        s->PressCount[2] = E->PressCount[2];
        s->UptimeMs = (unsigned int)(KeQueryInterruptTime() / 10000ULL);
        s->PendingEvents = E->EvCount;
        info = sizeof(*s);
        st = STATUS_SUCCESS;
        break;
    }
    case CAIHONGKEYS_IOCTL_GET_EVENTS: {
        CAIHONGKEYS_EVENT *dst;
        ULONG maxN, n = 0;
        KIRQL old;
        if (outLen < sizeof(CAIHONGKEYS_EVENT) || !buf) { st = STATUS_BUFFER_TOO_SMALL; break; }
        dst = (CAIHONGKEYS_EVENT *)buf;
        maxN = outLen / sizeof(CAIHONGKEYS_EVENT);
        if (maxN > CAIHONGKEYS_MAX_EVENTS) maxN = CAIHONGKEYS_MAX_EVENTS;
        KeAcquireSpinLock(&E->Lock, &old);
        while (n < maxN && E->EvCount > 0) {
            dst[n++] = E->Events[E->EvTail];
            E->EvTail = (E->EvTail + 1u) % EVENT_RING;
            E->EvCount--;
        }
        KeReleaseSpinLock(&E->Lock, old);
        info = n * sizeof(CAIHONGKEYS_EVENT);
        st = STATUS_SUCCESS;
        break;
    }
    default:
        break;
    }

    Irp->IoStatus.Status = st;
    Irp->IoStatus.Information = info;
    IoCompleteRequest(Irp, IO_NO_INCREMENT);
    return st;
}

static VOID KeysUnload(PDRIVER_OBJECT Drv)
{
    PDEVICE_OBJECT dev = Drv->DeviceObject;
    UNICODE_STRING dos;

    if (dev) {
        KEYS_EXT *E = (KEYS_EXT *)dev->DeviceExtension;
        if (E->Thread) {
            KeSetEvent(&E->StopEvent, IO_NO_INCREMENT, FALSE);
            (VOID)KeWaitForSingleObject(E->Thread, Executive, KernelMode, FALSE, NULL);
            ObDereferenceObject(E->Thread);
            E->Thread = NULL;
        }
        RtlInitUnicodeString(&dos, CAIHONGKEYS_DOS_NAME);
        IoDeleteSymbolicLink(&dos);
        IoDeleteDevice(dev);
    }
}

NTSTATUS DriverEntry(PDRIVER_OBJECT Drv, PUNICODE_STRING Reg)
{
    NTSTATUS st;
    UNICODE_STRING devName, dosName;
    PDEVICE_OBJECT dev = NULL;
    KEYS_EXT *E;
    HANDLE hThread = NULL;
    ULONG i;
    UNREFERENCED_PARAMETER(Reg);

    DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_INFO_LEVEL, "caihongkeys: loaded (read-only SPMI)\r\n");

    RtlInitUnicodeString(&devName, CAIHONGKEYS_DEVICE_NAME);
    st = IoCreateDevice(Drv, sizeof(KEYS_EXT), &devName, FILE_DEVICE_UNKNOWN, 0, FALSE, &dev);
    if (!NT_SUCCESS(st)) return st;

    E = (KEYS_EXT *)dev->DeviceExtension;
    RtlZeroMemory(E, sizeof(*E));
    E->Device = dev;
    KeInitializeSpinLock(&E->Lock);
    KeInitializeEvent(&E->StopEvent, NotificationEvent, FALSE);

    RtlInitUnicodeString(&dosName, CAIHONGKEYS_DOS_NAME);
    st = IoCreateSymbolicLink(&dosName, &devName);
    if (!NT_SUCCESS(st)) {
        IoDeleteDevice(dev);
        return st;
    }

    for (i = 0; i <= IRP_MJ_MAXIMUM_FUNCTION; i++) Drv->MajorFunction[i] = KeysCreateClose;
    Drv->MajorFunction[IRP_MJ_DEVICE_CONTROL] = KeysIoctl;
    Drv->DriverUnload = KeysUnload;

    st = PsCreateSystemThread(&hThread, THREAD_ALL_ACCESS, NULL, NULL, NULL, KeysThread, E);
    if (!NT_SUCCESS(st)) {
        IoDeleteSymbolicLink(&dosName);
        IoDeleteDevice(dev);
        return st;
    }
    (VOID)ObReferenceObjectByHandle(hThread, THREAD_ALL_ACCESS, NULL, KernelMode, (PVOID *)&E->Thread, NULL);
    (VOID)ZwClose(hThread);

    dev->Flags &= ~DO_DEVICE_INITIALIZING;
    return STATUS_SUCCESS;
}
