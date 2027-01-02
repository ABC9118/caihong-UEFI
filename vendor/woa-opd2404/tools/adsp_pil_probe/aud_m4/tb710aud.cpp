/*
 * tb710aud.cpp - OPD2404 (SM8650) PortCls WaveRT render endpoint (M4).
 *
 * Minimal single "Speakers" render endpoint: PortCls WaveRT render pin + topology filter.
 * The PCM path is NOT in this driver: tb710adsp.sys owns ADSP PIL, GLINK/GPR, AudioReach
 * graph, APPS-SMMU identity CB and the 6x AW88261 amps, and exposes streaming IOCTLs
 * (STREAM_OPEN/START/STOP/CLOSE/POS). This driver allocates the WaveRT buffer (physically
 * contiguous, NonCached, <4GB), hands its PA to tb710adsp.sys, starts/stops the stream on
 * KSSTATE changes, and reports the DSP-pulled byte position back to WaveRT.
 *
 * Adapted from the Lenovo TB710FU tb710audio.cpp PortCls layer (same SoC, same WaveRT /
 * topology layout) with the hardware engine replaced by tb710adsp.sys IOCTLs.
 */
#define PUT_GUIDS_HERE
#include <portcls.h>

/* Not declared by wdm.h (only ntddk.h/ntifs.h); kernel-mode ZwDeviceIoControlFile. */
extern "C" NTKERNELAPI NTSTATUS NTAPI ZwDeviceIoControlFile(
    _In_ HANDLE FileHandle, _In_opt_ HANDLE Event, _In_opt_ PIO_APC_ROUTINE ApcRoutine,
    _In_opt_ PVOID ApcContext, _Out_ PIO_STATUS_BLOCK IoStatusBlock, _In_ ULONG IoControlCode,
    _In_opt_ PVOID InputBuffer, _In_ ULONG InputBufferLength,
    _Out_opt_ PVOID OutputBuffer, _In_ ULONG OutputBufferLength);

/* ---- tb710adsp.sys stream IOCTL ABI (must match drivers/tb710adsp/tb710adsp.c) ---- */
#define TB710_IOCTL_STREAM_OPEN   0x222408UL
#define TB710_IOCTL_STREAM_START  0x22240CUL
#define TB710_IOCTL_STREAM_STOP   0x222410UL
#define TB710_IOCTL_STREAM_CLOSE  0x222414UL
#define TB710_IOCTL_STREAM_POS    0x222418UL
#define TB710_IOCTL_STREAM_VOL    0x22241CUL

typedef struct _TB710_STREAM_OPEN_IN {
    ULONG ring_pa_lo, ring_pa_hi, ring_size, atten;
} TB710_STREAM_OPEN_IN;

typedef struct _TB710_STREAM_OUT {
    LONG  rc;
    ULONG state;
    ULONG ring_size;
    ULONG up_mask;
} TB710_STREAM_OUT;

typedef struct _TB710_STREAM_POS_OUT {
    ULONG play_lo, play_hi;
    ULONG index;
    ULONG state;
} TB710_STREAM_POS_OUT;

#define TB710_SAMPLE_RATE          48000U
#define TB710_CHANNELS             2U
#define TB710_BITS_MIN             16U
#define TB710_BITS_MAX             32U
#define TB710_STREAM_DEFAULT_ATTEN 128U /* first post-fix test: one notch below M3's 256 */
#define TB710_AUDIO_TAG            'UA47'
#define TB710_VOL_MIN_DB_FIXED     (-96 * 65536)
#define TB710_VOL_MAX_DB_FIXED     (0)
#define TB710_VOL_STEP_DB_FIXED    (32768)
#define TB710_VOL_DEFAULT_DB_FIXED (-48 * 65536)

static const WCHAR g_AudLogPath[] = L"\\??\\C:\\Users\\Public\\tb710_aud.log";

/* ---- tiny append-file logger (PASSIVE_LEVEL only) ---- */
static char  g_ALog[512];
static ULONG g_ALogLen = 0;

static void AudLogFlush(void) {
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) { g_ALogLen = 0; return; }
    if (g_ALogLen == 0) return;
    UNICODE_STRING p; RtlInitUnicodeString(&p, g_AudLogPath);
    OBJECT_ATTRIBUTES oa;
    InitializeObjectAttributes(&oa, &p, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    HANDLE h = NULL; IO_STATUS_BLOCK iosb;
    NTSTATUS st = ZwCreateFile(&h, FILE_APPEND_DATA | SYNCHRONIZE, &oa, &iosb, NULL,
                               FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               FILE_OPEN_IF, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    if (NT_SUCCESS(st)) {
        ZwWriteFile(h, NULL, NULL, NULL, &iosb, g_ALog, g_ALogLen, NULL, NULL);
        ZwClose(h);
    }
    g_ALogLen = 0;
}

static void ALogC(char c) {
    if (g_ALogLen >= sizeof(g_ALog) - 1) AudLogFlush();
    g_ALog[g_ALogLen++] = c;
}
static void ALogS(const char *s) { while (*s) ALogC(*s++); }
static void ALogU(ULONG v) {
    char b[16]; int i = 0;
    if (v == 0) b[i++] = '0';
    while (v && i < 15) { b[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0) ALogC(b[--i]);
}
static void ALogHex(ULONG v) {
    const char *hx = "0123456789ABCDEF";
    ALogS("0x");
    for (int s = 28; s >= 0; s -= 4) ALogC(hx[(v >> s) & 0xF]);
}
static void ALogI(LONG v) { if (v < 0) { ALogC('-'); ALogU((ULONG)(-v)); } else ALogU((ULONG)v); }
static void ALogNL(void) { ALogS("\r\n"); AudLogFlush(); }

/* ---- tb710adsp.sys IOCTL helper: persistent handle, STRICT PASSIVE_LEVEL only ---- */
static HANDLE g_AudDevHandle = NULL;
static KSPIN_LOCK g_AudHandleLock;
static volatile LONG g_TopoVolDirty = 1;
static void SyncTopoVolumeToDsp(void);

static NTSTATUS AudIoctl(ULONG code, PVOID inBuf, ULONG inLen, PVOID outBuf, ULONG outLen) {
    if (KeGetCurrentIrql() != PASSIVE_LEVEL) return STATUS_INVALID_DEVICE_REQUEST;
    if (!g_AudDevHandle) {
        UNICODE_STRING dev; RtlInitUnicodeString(&dev, L"\\??\\Tb710AdspPil");
        OBJECT_ATTRIBUTES oa;
        InitializeObjectAttributes(&oa, &dev, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
        HANDLE h = NULL; IO_STATUS_BLOCK iosb;
        NTSTATUS ost = ZwOpenFile(&h, GENERIC_READ | GENERIC_WRITE, &oa, &iosb,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE, FILE_SYNCHRONOUS_IO_NONALERT);
        if (NT_SUCCESS(ost)) g_AudDevHandle = h;
        else return ost;
    }
    IO_STATUS_BLOCK iosb; RtlZeroMemory(&iosb, sizeof(iosb));
    NTSTATUS st = ZwDeviceIoControlFile(g_AudDevHandle, NULL, NULL, NULL, &iosb, code, inBuf, inLen, outBuf, outLen);
    if (st == STATUS_PENDING) st = iosb.Status;
    return st;
}

/* ============================================================================
 * Standalone CUnknownBase (No stdunk.h, no stdunk.lib, no operator delete)
 * ========================================================================== */
inline void *__cdecl operator new(size_t, void *p) noexcept { return p; }
void __cdecl operator delete(void *p) noexcept { if (p) ExFreePoolWithTag(p, TB710_AUDIO_TAG); }

template <typename TDerived, typename TInterface>
class DECLSPEC_NOVTABLE CUnknownBase : public TInterface {
protected:
    volatile LONG m_RefCount;
    CUnknownBase() : m_RefCount(1) {}
    ~CUnknownBase() {}

public:
    template <typename... TArgs>
    static TDerived *Create(TArgs &&...args) {
        void *mem = ExAllocatePool2(POOL_FLAG_NON_PAGED, sizeof(TDerived), TB710_AUDIO_TAG);
        if (!mem) return NULL;
        return new (mem) TDerived(static_cast<TArgs &&>(args)...);
    }

    STDMETHODIMP_(ULONG) AddRef() override {
        return (ULONG)InterlockedIncrement(&m_RefCount);
    }

    STDMETHODIMP_(ULONG) Release() override {
        ULONG rc = (ULONG)InterlockedDecrement(&m_RefCount);
        if (rc == 0) {
            TDerived *self = static_cast<TDerived *>(this);
            self->~TDerived();
            ExFreePoolWithTag(self, TB710_AUDIO_TAG);
        }
        return rc;
    }

    STDMETHODIMP_(NTSTATUS) QueryInterface(
        _In_         REFIID InterfaceId,
        _COM_Outptr_ PVOID *Interface
    ) override {
        if (!Interface) return STATUS_INVALID_PARAMETER;
        *Interface = NULL;
        if (IsEqualGUIDAligned(InterfaceId, IID_IUnknown) ||
            static_cast<TDerived *>(this)->MatchesIID(InterfaceId)) {
            *Interface = static_cast<TInterface *>(this);
            AddRef();
            return STATUS_SUCCESS;
        }
        return STATUS_INVALID_PARAMETER;
    }
};

/* ============================================================================
 * Static GUIDs in .rdata (zero dynamic initializers / zero .CRT$XCU)
 * ========================================================================== */
static const GUID g_GuidCatAudio    = { STATIC_KSCATEGORY_AUDIO };
static const GUID g_GuidNodeDac     = { STATIC_KSNODETYPE_DAC };
static const GUID g_GuidNodeVolume  = { STATIC_KSNODETYPE_VOLUME };
static const GUID g_GuidNodeMute    = { STATIC_KSNODETYPE_MUTE };
static const GUID g_GuidNodeSpeaker = { STATIC_KSNODETYPE_SPEAKER };
static const GUID g_GuidPropAudio   = { STATIC_KSPROPSETID_Audio };
static const GUID g_GuidPropJack    = { STATIC_KSPROPSETID_Jack };
static const GUID g_GuidPropTypeGen = { STATIC_KSPROPTYPESETID_General };
static const GUID g_GuidSubPcm      = { STATIC_KSDATAFORMAT_SUBTYPE_PCM };
static const GUID g_GuidFmtAudio    = { STATIC_KSDATAFORMAT_TYPE_AUDIO };
static const GUID g_GuidSpecWfx     = { STATIC_KSDATAFORMAT_SPECIFIER_WAVEFORMATEX };
static const GUID g_GuidWildcard    = { 0x00000000, 0x0000, 0x0000, { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } };

static PDRIVER_DISPATCH g_PcPnpDispatch = NULL;
static PDRIVER_UNLOAD   g_PcUnload      = NULL;
static LONG             g_StreamLogCnt  = 0;
static LONG             g_MiscLogCnt    = 0;

/* ============================================================================
 * WaveRT Stream (IMiniportWaveRTStreamNotification)
 * ========================================================================== */
class CTb710AudStream : public CUnknownBase<CTb710AudStream, IMiniportWaveRTStreamNotification> {
private:
    PPORTWAVERTSTREAM  m_PortStream;
    PMDL               m_BufferMdl;
    PVOID              m_BufferVa;
    ULONGLONG          m_BufferPa;
    ULONG              m_BufferSize;
    ULONG              m_AllocSize;
    KSSTATE            m_State;
    BOOLEAN            m_Bound;
    ULONG              m_Bits;
    volatile LONG      m_PosCalls;
    volatile ULONG     m_LastS0;
    volatile ULONG     m_LastS1;
    volatile ULONGLONG m_CachedPos;
    volatile LONG      m_ReqState;
    ULONG              m_FifoBytes;
    /* Background position pump (PASSIVE): polls tb710adsp STREAM_POS every 1 ms so that
       GetPosition (which portcls may call at DISPATCH_LEVEL) can return a fresh cached
       value, and signals the WaveRT notification events at each period boundary. */
    volatile LONG      m_PumpStop;
    PKTHREAD           m_PumpThread;
    ULONG              m_PeriodBytes;
    volatile ULONGLONG m_LastPeriod;
    KSPIN_LOCK         m_EventLock;
    PKEVENT            m_NotifyEvents[8];
    static VOID PumpThreadProc(PVOID Context);

    VOID StopPump() {
        if (m_PumpThread) {
            InterlockedExchange(&m_PumpStop, 1L);
            KeWaitForSingleObject((PVOID)m_PumpThread, Executive, KernelMode, FALSE, NULL);
            ObDereferenceObject(m_PumpThread);
            m_PumpThread = NULL;
        }
    }

    VOID CleanupBuffer() {
        InterlockedExchange(&m_ReqState, (LONG)KSSTATE_STOP);
        StopPump();
        if (m_Bound) {
            TB710_STREAM_OUT out; RtlZeroMemory(&out, sizeof(out));
            (void)AudIoctl(TB710_IOCTL_STREAM_CLOSE, NULL, 0, &out, sizeof(out));
            m_Bound = FALSE;
            ALogS("[RT] STREAM_CLOSE rc="); ALogI(out.rc); ALogNL();
        }
        if (m_BufferVa && m_BufferMdl && m_PortStream) {
            m_PortStream->UnmapAllocatedPages(m_BufferVa, m_BufferMdl);
            m_BufferVa = NULL;
        }
        if (m_BufferMdl && m_PortStream) {
            m_PortStream->FreePagesFromMdl(m_BufferMdl);
            m_BufferMdl = NULL;
        }
        m_BufferPa = 0; m_BufferSize = 0; m_AllocSize = 0;
    }

    NTSTATUS AllocateRingCommon(
        ULONG                NotificationCount,
        ULONG                RequestedSize,
        PMDL                *AudioBufferMdl,
        ULONG               *ActualSize,
        ULONG               *OffsetFromFirstPage,
        MEMORY_CACHING_TYPE *CacheType
    ) {
        if (!AudioBufferMdl || !ActualSize || !OffsetFromFirstPage || !CacheType || !m_PortStream) {
            return STATUS_INVALID_PARAMETER;
        }
        *AudioBufferMdl      = NULL;
        *ActualSize          = 0;
        *OffsetFromFirstPage = 0;
        *CacheType           = MmNonCached;

        CleanupBuffer();

        ULONG nCount = (NotificationCount >= 1U) ? NotificationCount : 2U;
        if (nCount > 8U) nCount = 8U;

        const ULONG blockAlign = TB710_CHANNELS * (m_Bits / 8U);
        const ULONG fiveMs = (TB710_SAMPLE_RATE / 200U) * blockAlign;
        const ULONG maxSz  = 32U * (TB710_SAMPLE_RATE / 100U) * blockAlign;
        ULONG gran = nCount * fiveMs;
        ULONG sz   = RequestedSize;
        if (sz < 2U * fiveMs) sz = 2U * fiveMs;
        if (sz < 32768U) sz = 32768U; /* >= 85 ms of 2ch 32-bit ring to avoid underruns */
        sz = ((sz + gran - 1U) / gran) * gran;
        if (sz > maxSz) sz = (maxSz / gran) * gran;
        if (sz < gran) sz = gran;
        ULONG allocSz = (sz + 0xFFFU) & ~0xFFFU;
        /* The ADSP SHARED_MEM_MAP rejects a region whose size is not a 4KB multiple
         * (firmware status 2 -> stream_open -2103), so the ring size IS the 4KB-aligned
         * allocation size. */
        sz = allocSz;

        PHYSICAL_ADDRESS lo, hi;
        lo.QuadPart = 0;
        hi.QuadPart = 0xFFFFFFFFULL;

        PMDL mdl = m_PortStream->AllocateContiguousPagesForMdl(lo, hi, allocSz);
        if (!mdl) {
            ALogS("[RT] AllocateContiguousPagesForMdl("); ALogU(allocSz); ALogS(") failed"); ALogNL();
            return STATUS_INSUFFICIENT_RESOURCES;
        }
        PVOID va = m_PortStream->MapAllocatedPages(mdl, MmNonCached);
        if (!va) {
            m_PortStream->FreePagesFromMdl(mdl);
            return STATUS_INSUFFICIENT_RESOURCES;
        }
        RtlZeroMemory(va, allocSz);
        ULONGLONG basePa = (ULONGLONG)m_PortStream->GetPhysicalPageAddress(mdl, 0).QuadPart;
        if (basePa == 0ULL || (basePa + allocSz) > 0x100000000ULL) {
            ALogS("[RT] PA out of 32-bit range"); ALogNL();
            m_PortStream->UnmapAllocatedPages(va, mdl);
            m_PortStream->FreePagesFromMdl(mdl);
            return STATUS_INSUFFICIENT_RESOURCES;
        }

        TB710_STREAM_OPEN_IN in;
        in.ring_pa_lo = (ULONG)(basePa & 0xFFFFFFFFULL);
        in.ring_pa_hi = (ULONG)(basePa >> 32);
        in.ring_size  = sz;
        in.atten      = TB710_STREAM_DEFAULT_ATTEN;
        TB710_STREAM_OUT out; RtlZeroMemory(&out, sizeof(out));
        NTSTATUS st = AudIoctl(TB710_IOCTL_STREAM_OPEN, &in, sizeof(in), &out, sizeof(out));
        if (InterlockedIncrement(&g_StreamLogCnt) <= 16) {
            ALogS("[RT] STREAM_OPEN pa="); ALogHex(in.ring_pa_hi); ALogC('_'); ALogHex(in.ring_pa_lo);
            ALogS(" sz="); ALogU(sz); ALogS(" st="); ALogHex((ULONG)st);
            ALogS(" rc="); ALogI(out.rc); ALogS(" state="); ALogU(out.state); ALogNL();
        }
        if (!NT_SUCCESS(st) || out.rc != 0) {
            m_PortStream->UnmapAllocatedPages(va, mdl);
            m_PortStream->FreePagesFromMdl(mdl);
            return STATUS_UNSUCCESSFUL;
        }

        m_BufferMdl  = mdl;
        m_BufferVa   = va;
        m_BufferPa   = basePa;
        m_BufferSize = sz;
        m_AllocSize  = allocSz;
        m_Bound      = TRUE;

        /* start the 1 ms position pump */
        /* m_PeriodBytes fixed to 10 ms (3840 B) above */
        m_LastPeriod = 0ULL;
        m_PeriodBytes = 3840U; /* fixed 10 ms notification cadence */
        m_FifoBytes = 768U;    /* 2 ms hardware FIFO model (upstream formula) */
        m_CachedPos = 0ULL;
        m_ReqState = (LONG)KSSTATE_STOP;
        m_PumpStop = 0L;
        m_PumpThread = NULL;
        {
            HANDLE hth = NULL;
            NTSTATUS tst = PsCreateSystemThread(&hth, THREAD_ALL_ACCESS, NULL, NULL, NULL,
                                                CTb710AudStream::PumpThreadProc, (PVOID)this);
            if (NT_SUCCESS(tst) && hth) {
                (void)ObReferenceObjectByHandle(hth, THREAD_ALL_ACCESS, NULL, KernelMode,
                                                (PVOID *)&m_PumpThread, NULL);
                ZwClose(hth);
            }
            ALogS("[RT] pump start st="); ALogHex((ULONG)tst);
            ALogS(" per="); ALogU(m_PeriodBytes); ALogNL();
        }

        *AudioBufferMdl      = mdl;
        *ActualSize          = sz;
        *OffsetFromFirstPage = 0U;
        *CacheType           = MmNonCached;
        return STATUS_SUCCESS;
    }

public:
    explicit CTb710AudStream(PPORTWAVERTSTREAM portStream)
        : m_PortStream(portStream), m_BufferMdl(NULL), m_BufferVa(NULL),
          m_BufferPa(0), m_BufferSize(0), m_AllocSize(0),
          m_State(KSSTATE_STOP), m_Bound(FALSE), m_Bits(TB710_BITS_MAX),
          m_PosCalls(0), m_LastS0(0), m_LastS1(0), m_CachedPos(0), m_ReqState((LONG)KSSTATE_STOP), m_FifoBytes(768),
          m_PumpStop(0), m_PumpThread(NULL), m_PeriodBytes(0), m_LastPeriod(0) {
        KeInitializeSpinLock(&m_EventLock);
        for (ULONG i = 0; i < 8U; i++) m_NotifyEvents[i] = NULL;
        if (m_PortStream) m_PortStream->AddRef();
    }

    ~CTb710AudStream() {
        CleanupBuffer();
        if (m_PortStream) { m_PortStream->Release(); m_PortStream = NULL; }
    }

    bool MatchesIID(REFIID iid) const {
        return IsEqualGUIDAligned(iid, IID_IMiniportWaveRTStream) ||
               IsEqualGUIDAligned(iid, IID_IMiniportWaveRTStreamNotification);
    }

    STDMETHODIMP_(NTSTATUS) SetFormat(_In_ PKSDATAFORMAT DataFormat) {
        if (!DataFormat || DataFormat->FormatSize < sizeof(KSDATAFORMAT_WAVEFORMATEX)) {
            return STATUS_INVALID_PARAMETER;
        }
        const WAVEFORMATEX *wfx = &((const KSDATAFORMAT_WAVEFORMATEX *)DataFormat)->WaveFormatEx;
        if (wfx->nChannels != TB710_CHANNELS ||
            wfx->nSamplesPerSec != TB710_SAMPLE_RATE ||
            wfx->wBitsPerSample != TB710_BITS_MAX) {
            return STATUS_NO_MATCH;
        }
        m_Bits = wfx->wBitsPerSample;
        return STATUS_SUCCESS;
    }

    STDMETHODIMP_(NTSTATUS) SetState(_In_ KSSTATE State) {
        /* NEVER call Zw* or write file logs here: portcls may invoke SetState at APC/DISPATCH IRQL.
           Just record the desired state in memory; the PASSIVE pump thread executes START/STOP. */
        InterlockedExchange(&m_ReqState, (LONG)State);
        m_State = State;
        return STATUS_SUCCESS;
    }

    STDMETHODIMP_(NTSTATUS) GetPosition(_Out_ PKSAUDIO_POSITION Position) {
        if (!Position) return STATUS_INVALID_PARAMETER;
        /* Pure cached read: safe at ANY IRQL, monotonic within a stream session. */
        ULONGLONG p = (ULONGLONG)InterlockedCompareExchange64((volatile LONG64 *)&m_CachedPos, 0, 0);
        Position->PlayOffset  = p;
        Position->WriteOffset = p + (ULONGLONG)m_FifoBytes;
        InterlockedIncrement(&m_PosCalls);
        return STATUS_SUCCESS;
    }

    STDMETHODIMP_(NTSTATUS) AllocateAudioBuffer(
        _In_  ULONG                RequestedSize,
        _Out_ PMDL                *AudioBufferMdl,
        _Out_ ULONG               *ActualSize,
        _Out_ ULONG               *OffsetFromFirstPage,
        _Out_ MEMORY_CACHING_TYPE *CacheType
    ) {
        return AllocateRingCommon(2U, RequestedSize, AudioBufferMdl, ActualSize, OffsetFromFirstPage, CacheType);
    }

    STDMETHODIMP_(VOID) FreeAudioBuffer(
        _In_opt_ PMDL  AudioBufferMdl,
        _In_     ULONG BufferSize
    ) {
        UNREFERENCED_PARAMETER(AudioBufferMdl);
        UNREFERENCED_PARAMETER(BufferSize);
        CleanupBuffer();
    }

    STDMETHODIMP_(VOID) GetHWLatency(_Out_ KSRTAUDIO_HWLATENCY *hwLatency) {
        if (!hwLatency) return;
        hwLatency->FifoSize     = m_FifoBytes;
        hwLatency->ChipsetDelay = 0U;
        hwLatency->CodecDelay   = 0U;
    }

    STDMETHODIMP_(NTSTATUS) GetPositionRegister(_Out_ KSRTAUDIO_HWREGISTER *Register) {
        UNREFERENCED_PARAMETER(Register);
        return STATUS_NOT_SUPPORTED;
    }

    STDMETHODIMP_(NTSTATUS) GetClockRegister(_Out_ KSRTAUDIO_HWREGISTER *Register) {
        UNREFERENCED_PARAMETER(Register);
        return STATUS_NOT_SUPPORTED;
    }

    STDMETHODIMP_(NTSTATUS) AllocateBufferWithNotification(
        _In_  ULONG                NotificationCount,
        _In_  ULONG                RequestedSize,
        _Out_ PMDL                *AudioBufferMdl,
        _Out_ ULONG               *ActualSize,
        _Out_ ULONG               *OffsetFromFirstPage,
        _Out_ MEMORY_CACHING_TYPE *CacheType
    ) {
        return AllocateRingCommon(NotificationCount, RequestedSize, AudioBufferMdl, ActualSize, OffsetFromFirstPage, CacheType);
    }

    STDMETHODIMP_(VOID) FreeBufferWithNotification(
        _In_ PMDL  AudioBufferMdl,
        _In_ ULONG BufferSize
    ) {
        UNREFERENCED_PARAMETER(AudioBufferMdl);
        UNREFERENCED_PARAMETER(BufferSize);
        CleanupBuffer();
    }

    STDMETHODIMP_(NTSTATUS) RegisterNotificationEvent(_In_ PKEVENT NotificationEvent) {
        if (!NotificationEvent) return STATUS_INVALID_PARAMETER;
        KIRQL irql;
        KeAcquireSpinLock(&m_EventLock, &irql);
        for (ULONG i = 0; i < 8U; i++) {
            if (m_NotifyEvents[i] == NotificationEvent) {
                KeReleaseSpinLock(&m_EventLock, irql);
                return STATUS_SUCCESS;
            }
        }
        for (ULONG i = 0; i < 8U; i++) {
            if (m_NotifyEvents[i] == NULL) {
                m_NotifyEvents[i] = NotificationEvent;
                KeReleaseSpinLock(&m_EventLock, irql);
                return STATUS_SUCCESS;
            }
        }
        KeReleaseSpinLock(&m_EventLock, irql);
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    STDMETHODIMP_(NTSTATUS) UnregisterNotificationEvent(_In_ PKEVENT NotificationEvent) {
        KIRQL irql;
        KeAcquireSpinLock(&m_EventLock, &irql);
        for (ULONG i = 0; i < 8U; i++) {
            if (m_NotifyEvents[i] == NotificationEvent) { m_NotifyEvents[i] = NULL; break; }
        }
        KeReleaseSpinLock(&m_EventLock, irql);
        return STATUS_SUCCESS;
    }
};

/* Background position pump: PASSIVE thread, 1 ms cadence. */
VOID CTb710AudStream::PumpThreadProc(PVOID Context) {
    CTb710AudStream *self = (CTb710AudStream *)Context;
    LARGE_INTEGER iv;
    iv.QuadPart = -50000LL; /* 5 ms PASSIVE tick */
    KSSTATE lastApplied = KSSTATE_STOP;
    ULONGLONG lastNotifPos = 0ULL;
    ULONG tick = 0U;
    while (InterlockedCompareExchange(&self->m_PumpStop, 0L, 0L) == 0L) {
        KSSTATE req = (KSSTATE)InterlockedCompareExchange(&self->m_ReqState, 0, 0L);
        if (req != lastApplied) {
            TB710_STREAM_OUT out; RtlZeroMemory(&out, sizeof(out));
            if (req == KSSTATE_RUN) {
                ULONG atten = 0U;
                NTSTATUS io = AudIoctl(TB710_IOCTL_STREAM_START, &atten, sizeof(atten), &out, sizeof(out));
                if (NT_SUCCESS(io) && out.rc == 0) {
                    lastApplied = KSSTATE_RUN;
                    lastNotifPos = self->m_CachedPos;
                }
            } else {
                (void)AudIoctl(TB710_IOCTL_STREAM_STOP, NULL, 0, &out, sizeof(out));
                lastApplied = KSSTATE_STOP;
            }
            ALogS("[RT] pump state apply -> "); ALogU((ULONG)lastApplied);
            ALogS(" rc="); ALogI(out.rc); ALogNL();
        }
        if (lastApplied == KSSTATE_RUN) {
            TB710_STREAM_POS_OUT pos; RtlZeroMemory(&pos, sizeof(pos));
            if (NT_SUCCESS(AudIoctl(TB710_IOCTL_STREAM_POS, NULL, 0, &pos, sizeof(pos)))) {
                ULONGLONG p = ((ULONGLONG)pos.play_hi << 32) | (ULONGLONG)pos.play_lo;
                ULONGLONG prev = self->m_CachedPos;
                if (p < prev) p = prev;
                InterlockedExchange64((volatile LONG64 *)&self->m_CachedPos, (LONG64)p);
                if (self->m_PeriodBytes != 0U && (p - lastNotifPos) >= (ULONGLONG)self->m_PeriodBytes) {
                    lastNotifPos = p;
                    KIRQL irql;
                    KeAcquireSpinLock(&self->m_EventLock, &irql);
                    for (ULONG i = 0; i < 8U; i++) {
                        if (self->m_NotifyEvents[i]) {
                            KeSetEvent(self->m_NotifyEvents[i], IO_SOUND_INCREMENT, FALSE);
                        }
                    }
                    KeReleaseSpinLock(&self->m_EventLock, irql);
                }
            }
        }
        if ((tick % 10U) == 0U && InterlockedExchange(&g_TopoVolDirty, 0L) != 0) {
            SyncTopoVolumeToDsp();
        }
        tick++;
        KeDelayExecutionThread(KernelMode, FALSE, &iv);
    }
    PsTerminateSystemThread(STATUS_SUCCESS);
}


/* ============================================================================
 * WaveRT Miniport Descriptor & Implementation (IMiniportWaveRT)
 * ========================================================================== */
static KSDATARANGE_AUDIO g_WavePinDataRangePcm = {
    {
        sizeof(KSDATARANGE_AUDIO),
        0,
        0,
        0,
        { STATIC_KSDATAFORMAT_TYPE_AUDIO },
        { STATIC_KSDATAFORMAT_SUBTYPE_PCM },
        { STATIC_KSDATAFORMAT_SPECIFIER_WAVEFORMATEX }
    },
    TB710_CHANNELS,
    TB710_BITS_MIN,
    TB710_BITS_MAX,
    TB710_SAMPLE_RATE,
    TB710_SAMPLE_RATE
};

static PKSDATARANGE g_WaveHostPinRanges[] = {
    (PKSDATARANGE)&g_WavePinDataRangePcm
};

static KSDATARANGE g_AnalogBridgeRange = {
    sizeof(KSDATARANGE),
    0,
    0,
    0,
    { STATIC_KSDATAFORMAT_TYPE_AUDIO },
    { STATIC_KSDATAFORMAT_SUBTYPE_ANALOG },
    { STATIC_KSDATAFORMAT_SPECIFIER_NONE }
};

static PKSDATARANGE g_AnalogBridgeRanges[] = {
    &g_AnalogBridgeRange
};

static const PCPIN_DESCRIPTOR g_WavePins[] = {
    /* Pin 0: WaveRT Host Render Sink */
    {
        1, 1, 0,
        NULL,
        {
            0, NULL,
            0, NULL,
            RTL_NUMBER_OF(g_WaveHostPinRanges), g_WaveHostPinRanges,
            KSPIN_DATAFLOW_IN,
            KSPIN_COMMUNICATION_SINK,
            &g_GuidCatAudio,
            NULL,
            0
        }
    },
    /* Pin 1: WaveRT Bridge Out -> Topology Bridge In */
    {
        0, 0, 0,
        NULL,
        {
            0, NULL,
            0, NULL,
            RTL_NUMBER_OF(g_AnalogBridgeRanges), g_AnalogBridgeRanges,
            KSPIN_DATAFLOW_OUT,
            KSPIN_COMMUNICATION_NONE,
            &g_GuidCatAudio,
            NULL,
            0
        }
    }
};

static const PCNODE_DESCRIPTOR g_WaveNodes[] = {
    { 0, NULL, &g_GuidNodeDac, NULL }
};

static const PCCONNECTION_DESCRIPTOR g_WaveConnections[] = {
    { PCFILTER_NODE, 0, 0, KSNODEPIN_STANDARD_IN },
    { 0, KSNODEPIN_STANDARD_OUT, PCFILTER_NODE, 1 }
};

static const GUID g_WaveCategories[] = {
    { STATIC_KSCATEGORY_AUDIO },
    { STATIC_KSCATEGORY_RENDER },
    { STATIC_KSCATEGORY_REALTIME }
};

static PCFILTER_DESCRIPTOR g_WaveFilterDesc = {
    0,
    NULL,
    sizeof(PCPIN_DESCRIPTOR),
    RTL_NUMBER_OF(g_WavePins),
    g_WavePins,
    sizeof(PCNODE_DESCRIPTOR),
    RTL_NUMBER_OF(g_WaveNodes),
    g_WaveNodes,
    RTL_NUMBER_OF(g_WaveConnections),
    g_WaveConnections,
    RTL_NUMBER_OF(g_WaveCategories),
    g_WaveCategories
};

class CTb710AudWaveMiniport : public CUnknownBase<CTb710AudWaveMiniport, IMiniportWaveRT> {
private:
    PPORTWAVERT m_Port;

public:
    CTb710AudWaveMiniport() : m_Port(NULL) {}
    ~CTb710AudWaveMiniport() {
        if (m_Port) { m_Port->Release(); m_Port = NULL; }
    }

    bool MatchesIID(REFIID iid) const {
        return IsEqualGUIDAligned(iid, IID_IMiniport) ||
               IsEqualGUIDAligned(iid, IID_IMiniportWaveRT);
    }

    IMP_IMiniportWaveRT;
};

STDMETHODIMP_(NTSTATUS) CTb710AudWaveMiniport::Init(
    _In_ PUNKNOWN      UnknownAdapter,
    _In_ PRESOURCELIST ResourceList,
    _In_ PPORTWAVERT   Port
) {
    UNREFERENCED_PARAMETER(UnknownAdapter);
    UNREFERENCED_PARAMETER(ResourceList);
    if (!Port) return STATUS_INVALID_PARAMETER;
    m_Port = Port;
    m_Port->AddRef();
    return STATUS_SUCCESS;
}

STDMETHODIMP_(NTSTATUS) CTb710AudWaveMiniport::GetDescription(_Out_ PPCFILTER_DESCRIPTOR *Description) {
    if (!Description) return STATUS_INVALID_PARAMETER;
    *Description = &g_WaveFilterDesc;
    return STATUS_SUCCESS;
}

STDMETHODIMP_(NTSTATUS) CTb710AudWaveMiniport::DataRangeIntersection(
    _In_  ULONG        PinId,
    _In_  PKSDATARANGE DataRange,
    _In_  PKSDATARANGE MatchingDataRange,
    _In_  ULONG        OutputBufferLength,
    _Out_writes_bytes_to_opt_(OutputBufferLength, *ResultantFormatLength) PVOID ResultantFormat,
    _Out_ PULONG       ResultantFormatLength
) {
    UNREFERENCED_PARAMETER(MatchingDataRange);
    if (!DataRange || !ResultantFormatLength || PinId != 0U) {
        return STATUS_NOT_IMPLEMENTED;
    }
    if ((!IsEqualGUIDAligned(DataRange->MajorFormat, g_GuidFmtAudio) &&
         !IsEqualGUIDAligned(DataRange->MajorFormat, g_GuidWildcard)) ||
        (!IsEqualGUIDAligned(DataRange->SubFormat, g_GuidSubPcm) &&
         !IsEqualGUIDAligned(DataRange->SubFormat, g_GuidWildcard)) ||
        DataRange->FormatSize < sizeof(KSDATARANGE_AUDIO)) {
        return STATUS_NO_MATCH;
    }

    const KSDATARANGE_AUDIO *ar = (const KSDATARANGE_AUDIO *)DataRange;
    if (ar->MaximumChannels < TB710_CHANNELS ||
        ar->MaximumBitsPerSample < TB710_BITS_MIN || ar->MinimumBitsPerSample > TB710_BITS_MAX ||
        ar->MinimumSampleFrequency > TB710_SAMPLE_RATE   || ar->MaximumSampleFrequency < TB710_SAMPLE_RATE) {
        return STATUS_NO_MATCH;
    }
    const ULONG bits = TB710_BITS_MAX;
    const ULONG blockAlign = TB710_CHANNELS * (bits / 8U);

    const ULONG needSize = sizeof(KSDATAFORMAT_WAVEFORMATEXTENSIBLE);
    *ResultantFormatLength = needSize;
    if (InterlockedIncrement(&g_MiscLogCnt) <= 40) {
        ALogS("[RT] DataRangeIntersection outLen="); ALogU(OutputBufferLength); ALogNL();
    }
    if (OutputBufferLength == 0U) {
        return STATUS_BUFFER_OVERFLOW;
    }
    if (OutputBufferLength < needSize || !ResultantFormat) {
        return STATUS_BUFFER_TOO_SMALL;
    }

    KSDATAFORMAT_WAVEFORMATEXTENSIBLE *out = (KSDATAFORMAT_WAVEFORMATEXTENSIBLE *)ResultantFormat;
    RtlZeroMemory(out, needSize);
    out->DataFormat.FormatSize                  = needSize;
    out->DataFormat.MajorFormat                 = g_GuidFmtAudio;
    out->DataFormat.SubFormat                   = g_GuidSubPcm;
    out->DataFormat.Specifier                   = g_GuidSpecWfx;
    out->DataFormat.SampleSize                  = blockAlign;
    out->WaveFormatExt.Format.wFormatTag        = WAVE_FORMAT_EXTENSIBLE;
    out->WaveFormatExt.Format.nChannels         = TB710_CHANNELS;
    out->WaveFormatExt.Format.nSamplesPerSec    = TB710_SAMPLE_RATE;
    out->WaveFormatExt.Format.wBitsPerSample    = bits;
    out->WaveFormatExt.Format.nBlockAlign       = blockAlign;
    out->WaveFormatExt.Format.nAvgBytesPerSec   = TB710_SAMPLE_RATE * blockAlign;
    out->WaveFormatExt.Format.cbSize            = 22U;
    out->WaveFormatExt.Samples.wValidBitsPerSample = bits;
    out->WaveFormatExt.dwChannelMask            = KSAUDIO_SPEAKER_STEREO;
    out->WaveFormatExt.SubFormat                = g_GuidSubPcm;
    return STATUS_SUCCESS;
}

STDMETHODIMP_(NTSTATUS) CTb710AudWaveMiniport::GetDeviceDescription(_Out_ PDEVICE_DESCRIPTION DeviceDescription) {
    UNREFERENCED_PARAMETER(DeviceDescription);
    return STATUS_NOT_SUPPORTED;
}

STDMETHODIMP_(NTSTATUS) CTb710AudWaveMiniport::NewStream(
    _Out_ PMINIPORTWAVERTSTREAM *Stream,
    _In_  PPORTWAVERTSTREAM      PortStream,
    _In_  ULONG                  Pin,
    _In_  BOOLEAN                Capture,
    _In_  PKSDATAFORMAT          DataFormat
) {
    if (!Stream || !PortStream || Pin != 0U || Capture) {
        return STATUS_INVALID_PARAMETER;
    }
    *Stream = NULL;

    CTb710AudStream *s = CTb710AudStream::Create(PortStream);
    if (!s) return STATUS_INSUFFICIENT_RESOURCES;

    NTSTATUS st = s->SetFormat(DataFormat);
    if (InterlockedIncrement(&g_MiscLogCnt) <= 40) {
        const WAVEFORMATEX *w = (DataFormat && DataFormat->FormatSize >= sizeof(KSDATAFORMAT_WAVEFORMATEX))
            ? &((const KSDATAFORMAT_WAVEFORMATEX *)DataFormat)->WaveFormatEx : NULL;
        ALogS("[RT] NewStream ch="); ALogU(w ? w->nChannels : 0U);
        ALogS(" hz="); ALogU(w ? w->nSamplesPerSec : 0U);
        ALogS(" bits="); ALogU(w ? w->wBitsPerSample : 0U);
        ALogS(" st="); ALogHex((ULONG)st); ALogNL();
    }
    if (!NT_SUCCESS(st)) {
        s->Release();
        return st;
    }
    *Stream = s;
    return STATUS_SUCCESS;
}

/* ============================================================================
 * Topology Miniport Property Handlers & Descriptor (IMiniportTopology)
 * Volume/mute are software-only state here (the AW88261 atten is fixed by
 * tb710adsp STREAM_START); the audio engine applies the volume in software.
 * ========================================================================== */
static LONG    g_TopoVolDb[TB710_CHANNELS] = { TB710_VOL_DEFAULT_DB_FIXED, TB710_VOL_DEFAULT_DB_FIXED };
static BOOLEAN g_TopoMute = FALSE;
static void SyncTopoVolumeToDsp(void) {
    LONG db = g_TopoVolDb[0];
    LONG minDb = TB710_VOL_MIN_DB_FIXED;
    LONG span = TB710_VOL_MAX_DB_FIXED - TB710_VOL_MIN_DB_FIXED;
    LONG pct = (LONG)(((LONGLONG)(db - minDb) * 100LL) / (LONGLONG)span);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    ULONG val = (ULONG)pct | (g_TopoMute ? 0x10000U : 0U);
    TB710_STREAM_OUT out; RtlZeroMemory(&out, sizeof(out));
    (void)AudIoctl(TB710_IOCTL_STREAM_VOL, &val, sizeof(val), &out, sizeof(out));
}

static NTSTATUS TopoPropCpuResources(_In_ PPCPROPERTY_REQUEST Req) {
    if (Req->Verb & KSPROPERTY_TYPE_BASICSUPPORT) {
        if (Req->ValueSize >= sizeof(ULONG) && Req->Value) {
            *(PULONG)Req->Value = KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_BASICSUPPORT;
            Req->ValueSize = sizeof(ULONG);
            return STATUS_SUCCESS;
        }
        Req->ValueSize = sizeof(ULONG);
        return STATUS_BUFFER_OVERFLOW;
    }
    if (Req->Verb & KSPROPERTY_TYPE_GET) {
        if (Req->ValueSize >= sizeof(ULONG) && Req->Value) {
            *(PULONG)Req->Value = KSAUDIO_CPU_RESOURCES_NOT_HOST_CPU;
            Req->ValueSize = sizeof(ULONG);
            return STATUS_SUCCESS;
        }
        Req->ValueSize = sizeof(ULONG);
        return STATUS_BUFFER_TOO_SMALL;
    }
    return STATUS_INVALID_DEVICE_REQUEST;
}

static NTSTATUS TopoPropVolume(_In_ PPCPROPERTY_REQUEST Req) {
    if (Req->Verb & KSPROPERTY_TYPE_BASICSUPPORT) {
        const ULONG fullSize = sizeof(KSPROPERTY_DESCRIPTION) +
                               sizeof(KSPROPERTY_MEMBERSHEADER) +
                               (TB710_CHANNELS * sizeof(KSPROPERTY_STEPPING_LONG));
        if (Req->ValueSize == 0U) {
            Req->ValueSize = fullSize;
            return STATUS_BUFFER_OVERFLOW;
        }
        if (Req->ValueSize == sizeof(ULONG) && Req->Value) {
            *(PULONG)Req->Value = KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_SET | KSPROPERTY_TYPE_BASICSUPPORT;
            Req->ValueSize = sizeof(ULONG);
            return STATUS_SUCCESS;
        }
        if (Req->ValueSize >= sizeof(KSPROPERTY_DESCRIPTION) && Req->Value) {
            PKSPROPERTY_DESCRIPTION desc = (PKSPROPERTY_DESCRIPTION)Req->Value;
            desc->AccessFlags        = KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_SET | KSPROPERTY_TYPE_BASICSUPPORT;
            desc->DescriptionSize    = fullSize;
            desc->PropTypeSet.Set    = g_GuidPropTypeGen;
            desc->PropTypeSet.Id     = VT_I4;
            desc->PropTypeSet.Flags  = 0U;
            desc->MembersListCount   = 1U;
            desc->Reserved           = 0U;
            if (Req->ValueSize >= fullSize) {
                PKSPROPERTY_MEMBERSHEADER mh = (PKSPROPERTY_MEMBERSHEADER)(desc + 1);
                mh->MembersFlags = KSPROPERTY_MEMBER_STEPPEDRANGES;
                mh->MembersSize  = sizeof(KSPROPERTY_STEPPING_LONG);
                mh->MembersCount = TB710_CHANNELS;
                mh->Flags        = KSPROPERTY_MEMBER_FLAG_BASICSUPPORT_MULTICHANNEL;
                PKSPROPERTY_STEPPING_LONG rng = (PKSPROPERTY_STEPPING_LONG)(mh + 1);
                for (ULONG i = 0U; i < TB710_CHANNELS; i++) {
                    rng[i].SteppingDelta        = (ULONG)TB710_VOL_STEP_DB_FIXED;
                    rng[i].Reserved             = 0U;
                    rng[i].Bounds.SignedMinimum = TB710_VOL_MIN_DB_FIXED;
                    rng[i].Bounds.SignedMaximum = TB710_VOL_MAX_DB_FIXED;
                }
                Req->ValueSize = fullSize;
            } else {
                Req->ValueSize = sizeof(KSPROPERTY_DESCRIPTION);
            }
            return STATUS_SUCCESS;
        }
        Req->ValueSize = fullSize;
        return STATUS_BUFFER_TOO_SMALL;
    }

    LONG ch = (Req->InstanceSize >= sizeof(LONG) && Req->Instance) ? *(PLONG)Req->Instance : -1;
    if (ch < -1 || ch >= (LONG)TB710_CHANNELS) {
        return STATUS_INVALID_PARAMETER;
    }
    if (Req->ValueSize < sizeof(LONG) || !Req->Value) {
        Req->ValueSize = sizeof(LONG);
        return STATUS_BUFFER_TOO_SMALL;
    }
    if (Req->Verb & KSPROPERTY_TYPE_GET) {
        *(PLONG)Req->Value = (ch < 0) ? g_TopoVolDb[0] : g_TopoVolDb[ch];
        Req->ValueSize = sizeof(LONG);
        return STATUS_SUCCESS;
    }
    if (Req->Verb & KSPROPERTY_TYPE_SET) {
        if (ch < 0) { g_TopoVolDb[0] = *(PLONG)Req->Value; g_TopoVolDb[1] = *(PLONG)Req->Value; }
        else g_TopoVolDb[ch] = *(PLONG)Req->Value;
        InterlockedExchange(&g_TopoVolDirty, 1L);
        return STATUS_SUCCESS;
    }
    return STATUS_INVALID_DEVICE_REQUEST;
}

static NTSTATUS TopoPropMute(_In_ PPCPROPERTY_REQUEST Req) {
    if (Req->Verb & KSPROPERTY_TYPE_BASICSUPPORT) {
        if (Req->ValueSize == 0U) {
            Req->ValueSize = sizeof(KSPROPERTY_DESCRIPTION);
            return STATUS_BUFFER_OVERFLOW;
        }
        if (Req->ValueSize == sizeof(ULONG) && Req->Value) {
            *(PULONG)Req->Value = KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_SET | KSPROPERTY_TYPE_BASICSUPPORT;
            Req->ValueSize = sizeof(ULONG);
            return STATUS_SUCCESS;
        }
        if (Req->ValueSize >= sizeof(KSPROPERTY_DESCRIPTION) && Req->Value) {
            PKSPROPERTY_DESCRIPTION desc = (PKSPROPERTY_DESCRIPTION)Req->Value;
            desc->AccessFlags        = KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_SET | KSPROPERTY_TYPE_BASICSUPPORT;
            desc->DescriptionSize    = sizeof(KSPROPERTY_DESCRIPTION);
            desc->PropTypeSet.Set    = g_GuidPropTypeGen;
            desc->PropTypeSet.Id     = VT_BOOL;
            desc->PropTypeSet.Flags  = 0U;
            desc->MembersListCount   = 0U;
            desc->Reserved           = 0U;
            Req->ValueSize = sizeof(KSPROPERTY_DESCRIPTION);
            return STATUS_SUCCESS;
        }
        Req->ValueSize = sizeof(KSPROPERTY_DESCRIPTION);
        return STATUS_BUFFER_TOO_SMALL;
    }

    if (Req->ValueSize < sizeof(BOOL) || !Req->Value) {
        Req->ValueSize = sizeof(BOOL);
        return STATUS_BUFFER_TOO_SMALL;
    }
    if (Req->Verb & KSPROPERTY_TYPE_GET) {
        *(PBOOL)Req->Value = g_TopoMute ? TRUE : FALSE;
        Req->ValueSize = sizeof(BOOL);
        return STATUS_SUCCESS;
    }
    if (Req->Verb & KSPROPERTY_TYPE_SET) {
        g_TopoMute = (*(PBOOL)Req->Value != 0) ? TRUE : FALSE;
        InterlockedExchange(&g_TopoVolDirty, 1L);
        return STATUS_SUCCESS;
    }
    return STATUS_INVALID_DEVICE_REQUEST;
}

static NTSTATUS TopoPropJackDescription(_In_ PPCPROPERTY_REQUEST Req) {
    ULONG pinId = (Req->InstanceSize >= sizeof(ULONG) && Req->Instance) ? *(PULONG)Req->Instance : (ULONG)-1;
    if (pinId != 1U) {
        return STATUS_INVALID_PARAMETER;
    }
    const ULONG needSize = sizeof(KSMULTIPLE_ITEM) + sizeof(KSJACK_DESCRIPTION);
    if (Req->Verb & KSPROPERTY_TYPE_BASICSUPPORT) {
        if (Req->ValueSize >= sizeof(ULONG) && Req->Value) {
            *(PULONG)Req->Value = KSPROPERTY_TYPE_GET | KSPROPERTY_TYPE_BASICSUPPORT;
            Req->ValueSize = sizeof(ULONG);
            return STATUS_SUCCESS;
        }
        Req->ValueSize = sizeof(ULONG);
        return STATUS_BUFFER_OVERFLOW;
    }
    if (Req->Verb & KSPROPERTY_TYPE_GET) {
        if (Req->ValueSize == 0U) {
            Req->ValueSize = needSize;
            return STATUS_BUFFER_OVERFLOW;
        }
        if (Req->ValueSize < needSize || !Req->Value) {
            Req->ValueSize = needSize;
            return STATUS_BUFFER_TOO_SMALL;
        }
        PKSMULTIPLE_ITEM mi = (PKSMULTIPLE_ITEM)Req->Value;
        mi->Size  = needSize;
        mi->Count = 1U;
        PKSJACK_DESCRIPTION jd = (PKSJACK_DESCRIPTION)(mi + 1);
        jd->ChannelMapping = KSAUDIO_SPEAKER_STEREO;
        jd->Color          = 0U;
        jd->ConnectionType = eConnTypeUnknown;
        jd->GeoLocation    = eGeoLocBottom;
        jd->GenLocation    = eGenLocInternal;
        jd->PortConnection = ePortConnIntegratedDevice;
        jd->IsConnected    = TRUE;
        Req->ValueSize     = needSize;
        return STATUS_SUCCESS;
    }
    return STATUS_INVALID_DEVICE_REQUEST;
}

static const PCPROPERTY_ITEM g_TopoVolProps[] = {
    { &g_GuidPropAudio, KSPROPERTY_AUDIO_VOLUMELEVEL,
      PCPROPERTY_ITEM_FLAG_GET | PCPROPERTY_ITEM_FLAG_SET | PCPROPERTY_ITEM_FLAG_BASICSUPPORT, TopoPropVolume },
    { &g_GuidPropAudio, KSPROPERTY_AUDIO_CPU_RESOURCES,
      PCPROPERTY_ITEM_FLAG_GET | PCPROPERTY_ITEM_FLAG_BASICSUPPORT, TopoPropCpuResources }
};

static const PCAUTOMATION_TABLE g_TopoVolAuto = {
    sizeof(PCPROPERTY_ITEM), RTL_NUMBER_OF(g_TopoVolProps), g_TopoVolProps,
    0, 0, NULL, 0, 0, NULL, 0
};

static const PCPROPERTY_ITEM g_TopoMuteProps[] = {
    { &g_GuidPropAudio, KSPROPERTY_AUDIO_MUTE,
      PCPROPERTY_ITEM_FLAG_GET | PCPROPERTY_ITEM_FLAG_SET | PCPROPERTY_ITEM_FLAG_BASICSUPPORT, TopoPropMute },
    { &g_GuidPropAudio, KSPROPERTY_AUDIO_CPU_RESOURCES,
      PCPROPERTY_ITEM_FLAG_GET | PCPROPERTY_ITEM_FLAG_BASICSUPPORT, TopoPropCpuResources }
};

static const PCAUTOMATION_TABLE g_TopoMuteAuto = {
    sizeof(PCPROPERTY_ITEM), RTL_NUMBER_OF(g_TopoMuteProps), g_TopoMuteProps,
    0, 0, NULL, 0, 0, NULL, 0
};

static const PCPROPERTY_ITEM g_TopoFilterProps[] = {
    { &g_GuidPropJack, KSPROPERTY_JACK_DESCRIPTION,
      PCPROPERTY_ITEM_FLAG_GET | PCPROPERTY_ITEM_FLAG_BASICSUPPORT, TopoPropJackDescription }
};

static const PCAUTOMATION_TABLE g_TopoFilterAuto = {
    sizeof(PCPROPERTY_ITEM), RTL_NUMBER_OF(g_TopoFilterProps), g_TopoFilterProps,
    0, 0, NULL, 0, 0, NULL, 0
};

static const PCPIN_DESCRIPTOR g_TopoPins[] = {
    /* Pin 0: Bridge In from WaveRT Pin 1 */
    {
        0, 0, 0,
        NULL,
        {
            0, NULL, 0, NULL,
            RTL_NUMBER_OF(g_AnalogBridgeRanges), g_AnalogBridgeRanges,
            KSPIN_DATAFLOW_IN,
            KSPIN_COMMUNICATION_NONE,
            &g_GuidCatAudio,
            NULL,
            0
        }
    },
    /* Pin 1: Physical Stereo Speaker Out */
    {
        0, 0, 0,
        NULL,
        {
            0, NULL, 0, NULL,
            RTL_NUMBER_OF(g_AnalogBridgeRanges), g_AnalogBridgeRanges,
            KSPIN_DATAFLOW_OUT,
            KSPIN_COMMUNICATION_NONE,
            &g_GuidNodeSpeaker,
            NULL,
            0
        }
    }
};

static const PCNODE_DESCRIPTOR g_TopoNodes[] = {
    { 0, &g_TopoVolAuto,  &g_GuidNodeVolume, NULL },
    { 0, &g_TopoMuteAuto, &g_GuidNodeMute,   NULL }
};

static const PCCONNECTION_DESCRIPTOR g_TopoConnections[] = {
    { PCFILTER_NODE, 0, 0, KSNODEPIN_STANDARD_IN },
    { 0, KSNODEPIN_STANDARD_OUT, 1, KSNODEPIN_STANDARD_IN },
    { 1, KSNODEPIN_STANDARD_OUT, PCFILTER_NODE, 1 }
};

static const GUID g_TopoCategories[] = {
    { STATIC_KSCATEGORY_AUDIO },
    { STATIC_KSCATEGORY_TOPOLOGY }
};

static PCFILTER_DESCRIPTOR g_TopoFilterDesc = {
    0,
    &g_TopoFilterAuto,
    sizeof(PCPIN_DESCRIPTOR),
    RTL_NUMBER_OF(g_TopoPins),
    g_TopoPins,
    sizeof(PCNODE_DESCRIPTOR),
    RTL_NUMBER_OF(g_TopoNodes),
    g_TopoNodes,
    RTL_NUMBER_OF(g_TopoConnections),
    g_TopoConnections,
    RTL_NUMBER_OF(g_TopoCategories),
    g_TopoCategories
};

class CTb710AudTopologyMiniport : public CUnknownBase<CTb710AudTopologyMiniport, IMiniportTopology> {
private:
    PPORTTOPOLOGY m_Port;

public:
    CTb710AudTopologyMiniport() : m_Port(NULL) {}
    ~CTb710AudTopologyMiniport() {
        if (m_Port) { m_Port->Release(); m_Port = NULL; }
    }

    bool MatchesIID(REFIID iid) const {
        return IsEqualGUIDAligned(iid, IID_IMiniport) ||
               IsEqualGUIDAligned(iid, IID_IMiniportTopology);
    }

    IMP_IMiniportTopology;
};

STDMETHODIMP_(NTSTATUS) CTb710AudTopologyMiniport::Init(
    _In_ PUNKNOWN      UnknownAdapter,
    _In_ PRESOURCELIST ResourceList,
    _In_ PPORTTOPOLOGY Port
) {
    UNREFERENCED_PARAMETER(UnknownAdapter);
    UNREFERENCED_PARAMETER(ResourceList);
    if (!Port) return STATUS_INVALID_PARAMETER;
    m_Port = Port;
    m_Port->AddRef();
    return STATUS_SUCCESS;
}

STDMETHODIMP_(NTSTATUS) CTb710AudTopologyMiniport::GetDescription(_Out_ PPCFILTER_DESCRIPTOR *Description) {
    if (!Description) return STATUS_INVALID_PARAMETER;
    *Description = &g_TopoFilterDesc;
    return STATUS_SUCCESS;
}

STDMETHODIMP_(NTSTATUS) CTb710AudTopologyMiniport::DataRangeIntersection(
    _In_  ULONG        PinId,
    _In_  PKSDATARANGE DataRange,
    _In_  PKSDATARANGE MatchingDataRange,
    _In_  ULONG        OutputBufferLength,
    _Out_writes_bytes_to_opt_(OutputBufferLength, *ResultantFormatLength) PVOID ResultantFormat,
    _Out_ PULONG       ResultantFormatLength
) {
    UNREFERENCED_PARAMETER(PinId);
    UNREFERENCED_PARAMETER(DataRange);
    UNREFERENCED_PARAMETER(MatchingDataRange);
    UNREFERENCED_PARAMETER(OutputBufferLength);
    UNREFERENCED_PARAMETER(ResultantFormat);
    UNREFERENCED_PARAMETER(ResultantFormatLength);
    return STATUS_NOT_IMPLEMENTED;
}

/* ============================================================================
 * Adapter StartDevice, AddDevice, PnP Cleanup, and DriverEntry
 * ========================================================================== */
static NTSTATUS Tb710AudStartDevice(
    _In_ PDEVICE_OBJECT DeviceObject,
    _In_ PIRP           Irp,
    _In_ PRESOURCELIST  ResourceList
) {
    UNREFERENCED_PARAMETER(Irp);
    NTSTATUS st = STATUS_SUCCESS;

    PPORT pWavePort = NULL;
    PPORT pTopoPort = NULL;
    CTb710AudWaveMiniport     *pWaveMini = NULL;
    CTb710AudTopologyMiniport *pTopoMini = NULL;

    /* 1. WaveRT subdevice ("WaveSpeaker") */
    st = PcNewPort(&pWavePort, CLSID_PortWaveRT);
    if (!NT_SUCCESS(st)) goto cleanup;
    pWaveMini = CTb710AudWaveMiniport::Create();
    if (!pWaveMini) { st = STATUS_INSUFFICIENT_RESOURCES; goto cleanup; }
    st = pWavePort->Init(DeviceObject, Irp, pWaveMini, NULL, ResourceList);
    if (!NT_SUCCESS(st)) goto cleanup;
    st = PcRegisterSubdevice(DeviceObject, (PWSTR)L"WaveSpeaker", pWavePort);
    if (!NT_SUCCESS(st)) goto cleanup;

    /* 2. Topology subdevice ("TopoSpeaker") */
    st = PcNewPort(&pTopoPort, CLSID_PortTopology);
    if (!NT_SUCCESS(st)) goto cleanup;
    pTopoMini = CTb710AudTopologyMiniport::Create();
    if (!pTopoMini) { st = STATUS_INSUFFICIENT_RESOURCES; goto cleanup; }
    st = pTopoPort->Init(DeviceObject, Irp, pTopoMini, NULL, ResourceList);
    if (!NT_SUCCESS(st)) goto cleanup;
    st = PcRegisterSubdevice(DeviceObject, (PWSTR)L"TopoSpeaker", pTopoPort);
    if (!NT_SUCCESS(st)) goto cleanup;

    /* 3. Physical connection: WaveSpeaker Pin 1 (bridge out) -> TopoSpeaker Pin 0 (bridge in) */
    st = PcRegisterPhysicalConnection(DeviceObject, pWavePort, 1U, pTopoPort, 0U);
    if (!NT_SUCCESS(st)) goto cleanup;

    ALogS("[DRV] StartDevice registered WaveSpeaker+TopoSpeaker OK"); ALogNL();

cleanup:
    if (pTopoMini) pTopoMini->Release();
    if (pWaveMini) pWaveMini->Release();
    if (pTopoPort) pTopoPort->Release();
    if (pWavePort) pWavePort->Release();
    if (!NT_SUCCESS(st)) {
        ALogS("[DRV] StartDevice failed st="); ALogHex((ULONG)st); ALogNL();
    }
    return st;
}

static NTSTATUS Tb710AudAddDevice(
    _In_ PDRIVER_OBJECT DriverObject,
    _In_ PDEVICE_OBJECT PhysicalDeviceObject
) {
    return PcAddAdapterDevice(DriverObject, PhysicalDeviceObject, Tb710AudStartDevice, 8U, 0U);
}

static NTSTATUS Tb710AudPnpDispatch(
    _In_ PDEVICE_OBJECT DeviceObject,
    _In_ PIRP           Irp
) {
    return g_PcPnpDispatch ? g_PcPnpDispatch(DeviceObject, Irp) : PcDispatchIrp(DeviceObject, Irp);
}

static VOID Tb710AudUnload(_In_ PDRIVER_OBJECT DriverObject) {
    if (g_PcUnload) {
        g_PcUnload(DriverObject);
    }
}

extern "C" NTSTATUS DriverEntry(
    _In_ PDRIVER_OBJECT  DriverObject,
    _In_ PUNICODE_STRING RegistryPath
) {
    NTSTATUS st = PcInitializeAdapterDriver(DriverObject, RegistryPath, Tb710AudAddDevice);
    if (NT_SUCCESS(st)) {
        g_PcPnpDispatch = DriverObject->MajorFunction[IRP_MJ_PNP];
        DriverObject->MajorFunction[IRP_MJ_PNP] = Tb710AudPnpDispatch;
        g_PcUnload = DriverObject->DriverUnload;
        DriverObject->DriverUnload = Tb710AudUnload;
        ALogS("[DRV] tb710aud loaded"); ALogNL();
    }
    return st;
}
