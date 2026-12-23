/*
 * caihongkeys_ioctl.h - shared ABI between caihongkeys.sys (kernel) and
 * caihongkeys.exe (user-mode helper).  Plain C types only, no WDK/Win32 headers.
 */
#ifndef CAIHONGKEYS_IOCTL_H
#define CAIHONGKEYS_IOCTL_H

#define CAIHONGKEYS_DEVICE_NAME   L"\\Device\\CaiHongKeys"
#define CAIHONGKEYS_DOS_NAME      L"\\DosDevices\\CaiHongKeys"
#define CAIHONGKEYS_WIN32_NAME    L"\\\\.\\CaiHongKeys"

/* key bits (same encoding as UEFI CaiHongSpmiKeys / Pad2Keys) */
#define CAIHONGKEYS_KEY_POWER     0x01u
#define CAIHONGKEYS_KEY_VOLUP     0x02u
#define CAIHONGKEYS_KEY_VOLDOWN   0x04u

#define CAIHONGKEYS_EVT_PRESS     1u
#define CAIHONGKEYS_EVT_RELEASE   2u

/* CTL_CODE(FILE_DEVICE_UNKNOWN=0x22, 0x800/0x801, METHOD_BUFFERED=0, FILE_ANY_ACCESS=0) */
#define CAIHONGKEYS_IOCTL_GET_STATE   0x00222000u
#define CAIHONGKEYS_IOCTL_GET_EVENTS  0x00222004u
#define CAIHONGKEYS_MAX_EVENTS        16u

typedef struct _CAIHONGKEYS_EVENT {
    unsigned int Key;         /* CAIHONGKEYS_KEY_* */
    unsigned int Type;        /* CAIHONGKEYS_EVT_* */
    unsigned int DurationMs;  /* valid on RELEASE */
    unsigned int Reserved;
} CAIHONGKEYS_EVENT;

typedef struct _CAIHONGKEYS_STATE {
    unsigned int Magic;        /* 'CHKY' 0x594B4843 */
    unsigned int Version;      /* 1 */
    unsigned int SpmiOk;       /* 1 when the polling thread is sampling */
    unsigned int PonApid;
    unsigned int GpioApid;
    unsigned int ArbVersion;   /* ARB_CORE[0] */
    unsigned int RawBits;      /* last raw sample */
    unsigned int StableBits;   /* debounced state */
    unsigned int SampleCount;
    unsigned int ErrCount;
    unsigned int LastErrState;
    unsigned int PressCount[3];/* PWR, VOLUP, VOLDOWN */
    unsigned int PendingEvents;
    unsigned int UptimeMs;     /* KeQueryInterruptTime-derived ms counter */
} CAIHONGKEYS_STATE;

#endif
