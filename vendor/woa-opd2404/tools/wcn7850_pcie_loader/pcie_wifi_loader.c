/*
 * PcieWifiLoader.efi — OPD2404 WCN7850 PCIe0 bring-up + ACPI installer + chain loader
 *
 * Runs as a UEFI application (placed temporarily at EFI\BOOT\BOOTAA64.EFI during
 * Wi-Fi probe rounds; original bootmgfw is at EFI\Microsoft\Boot\bootmgfw_win.efi).
 *
 * Sequence:
 *   1. Map required PCIe0/GCC/CRM/SMMU/TLMM MMIO via DXE Services (GCD).
 *   2. Run OPD2404-adapted TbPcie0BringUp (KEEP mode, from TB710FU, TLMM=0x0F000000,
 *      PHY seq from OPD2404 DT, all WCN rails verified against OPD2404 DT ranges).
 *   3. SMMU Apps bypass/translate mapping for EP stream ID 0x1401.
 *   4. Install MCFG (ECAM 0x60000000, seg0, bus 0..1) and WCN7850.aml SSDT
 *      (\_SB.PCI0, \_SB.RES0, \_SB.WIRQ / ACPI\TBI0001) via EFI_ACPI_TABLE_PROTOCOL.
 *   5. Persist log to \EFI\CAIHONG\PCIE\PCIE_WIFI.LOG on the ESP.
 *   6. Chain-load \EFI\Microsoft\Boot\bootmgfw_win.efi from the same HD() device path.
 */
#include "efi_min.h"
#include "pcie_tables.h"

/* ---- UEFI service prototypes we use ---- */
typedef EFI_STATUS (EFIAPI *PFN_HandleProtocol)(EFI_HANDLE, EFI_GUID *, VOID **);
typedef EFI_STATUS (EFIAPI *PFN_LocateProtocol)(EFI_GUID *, VOID *, VOID **);
typedef EFI_STATUS (EFIAPI *PFN_LoadImage)(BOOLEAN, EFI_HANDLE, VOID *, VOID *, UINTN, EFI_HANDLE *);
typedef EFI_STATUS (EFIAPI *PFN_StartImage)(EFI_HANDLE, UINTN *, CHAR16 **);
typedef EFI_STATUS (EFIAPI *PFN_Stall)(UINTN);
typedef EFI_STATUS (EFIAPI *PFN_AllocatePages)(UINTN, UINTN, UINTN, EFI_PHYSICAL_ADDRESS *);
typedef EFI_STATUS (EFIAPI *PFN_GetMemDesc)(EFI_PHYSICAL_ADDRESS, EFI_GCD_MEMORY_SPACE_DESCRIPTOR *);
typedef EFI_STATUS (EFIAPI *PFN_AddMemSpace)(EFI_GCD_MEMORY_TYPE, EFI_PHYSICAL_ADDRESS, UINT64, UINT64);
typedef EFI_STATUS (EFIAPI *PFN_SetMemAttr)(EFI_PHYSICAL_ADDRESS, UINT64, UINT64);
typedef EFI_STATUS (EFIAPI *PFN_OpenVolume)(VOID *, EFI_FILE_PROTOCOL **);
typedef EFI_STATUS (EFIAPI *PFN_FileOpen)(EFI_FILE_PROTOCOL *, EFI_FILE_PROTOCOL **, CHAR16 *, UINT64, UINT64);
typedef EFI_STATUS (EFIAPI *PFN_FileClose)(EFI_FILE_PROTOCOL *);
typedef EFI_STATUS (EFIAPI *PFN_FileDelete)(EFI_FILE_PROTOCOL *);
typedef EFI_STATUS (EFIAPI *PFN_FileRead)(EFI_FILE_PROTOCOL *, UINTN *, VOID *);
typedef EFI_STATUS (EFIAPI *PFN_FileWrite)(EFI_FILE_PROTOCOL *, UINTN *, VOID *);
typedef EFI_STATUS (EFIAPI *PFN_FileFlush)(EFI_FILE_PROTOCOL *);

#define EFIAPI_CALL(type, fn, ...) ((type)(fn))(__VA_ARGS__)
#define EFI_FILE_MODE_READ   0x0000000000000001ULL
#define EFI_FILE_MODE_WRITE  0x0000000000000002ULL
#define EFI_FILE_MODE_CREATE 0x8000000000000000ULL
#define ALLOCATE_MAX_ADDRESS 1ULL
#define EFI_RESERVED_MEMORY_TYPE 0ULL

static EFI_SYSTEM_TABLE *gST;
static EFI_BOOT_SERVICES *gBS;
static EFI_HANDLE gImageHandle;
static EFI_FILE_PROTOCOL *gRoot = NULL;
static DXE_SERVICES_TABLE *gDS = NULL;

/* C runtime intrinsics (compiler may emit these even with -fno-builtin) */
void *memset(void *dst, int c, UINTN n) {
    unsigned char *p = (unsigned char *)dst;
    for (UINTN i = 0; i < n; i++) p[i] = (unsigned char)c;
    return dst;
}
void *memcpy(void *dst, const void *src, UINTN n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    for (UINTN i = 0; i < n; i++) d[i] = s[i];
    return dst;
}

/* ---- GUIDs ---- */
static EFI_GUID gEfiLoadedImageProtocolGuid = { 0x5b1b31a1, 0x9562, 0x11d2, { 0x8e, 0x3f, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } };
static EFI_GUID gEfiSimpleFileSystemProtocolGuid = { 0x964e5b22, 0x6459, 0x11d2, { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } };
static EFI_GUID gEfiAcpiTableProtocolGuid = { 0xffe06bdd, 0x6107, 0x46a6, { 0x7b, 0xb2, 0x5a, 0x9c, 0x7e, 0xc5, 0x27, 0x5c } };
static EFI_GUID gEfiDxeServicesTableGuid = { 0x05ad34ba, 0x6f02, 0x4214, { 0x95, 0x2e, 0x4d, 0xa0, 0x39, 0x8e, 0x2b, 0xb9 } };
static EFI_GUID gEfiAcpi20TableGuid = { 0x8868e871, 0xe4f1, 0x11d3, { 0xbc, 0x22, 0x00, 0x80, 0xc7, 0x3c, 0x88, 0x81 } };
static EFI_GUID gEfiAcpi10TableGuid = { 0xeb9d2d31, 0x2d88, 0x11d3, { 0x9a, 0x16, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d } };

static BOOLEAN GuidEq(const EFI_GUID *a, const EFI_GUID *b) {
    const UINT32 *x = (const UINT32 *)a;
    const UINT32 *y = (const UINT32 *)b;
    return x[0] == y[0] && x[1] == y[1] && x[2] == y[2] && x[3] == y[3];
}

/* ---- MMIO helpers ---- */
#define MMR(a)      (*(volatile UINT32 *)(UINTN)(a))
#define MMW(a, v)   (*(volatile UINT32 *)(UINTN)(a) = (UINT32)(v))

static UINT32 AsciiLen(const char *s) { UINT32 n = 0; while (s[n]) n++; return n; }
static void MemCopy(void *d, const void *s, UINTN n) { memcpy(d, s, n); }
static void MemZero(void *d, UINTN n) { memset(d, 0, n); }

/* ---- Log buffer ---- */
#define LOG_CAP 65536U
static CHAR8 gLogBuf[LOG_CAP];
static UINTN gLogLen = 0;
static int gAutoFlush = 0;
static VOID FlushLog(void);

static void LogRaw(const char *s, UINTN n) {
    if (n > LOG_CAP - 1 || gLogLen > LOG_CAP - 1 - n) return;
    for (UINTN i = 0; i < n; i++) gLogBuf[gLogLen++] = s[i];
    gLogBuf[gLogLen] = '\0';
}
static void LogS(const char *s) { LogRaw(s, AsciiLen(s)); if (gAutoFlush) FlushLog(); }
static void LogHexW(UINT64 v, UINT32 width) {
    char tmp[24];
    const char *hex = "0123456789abcdef";
    UINT32 i = 0;
    if (width > 20) width = 20;
    if (width == 0) width = 1;
    UINT64 t = v;
    while (t) { tmp[i++] = hex[t & 0xF]; t >>= 4; }
    while (i < width) tmp[i++] = '0';
    while (i) LogRaw(&tmp[--i], 1);
}
static void LogDecW(UINT64 v) {
    char tmp[24];
    UINT32 i = 0;
    if (!v) { LogRaw("0", 1); return; }
    while (v) { tmp[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i) LogRaw(&tmp[--i], 1);
}
/* mini printf: %s = char*, %x = u32 hex, %08x = 8-wide u32 hex, %p = u64 hex, %u = u32 dec, %d = int dec */
static void LogF(const char *fmt, ...) {
    __builtin_va_list ap;
    __builtin_va_start(ap, fmt);
    while (*fmt) {
        if (*fmt != '%') { LogRaw(fmt, 1); fmt++; continue; }
        fmt++;
        UINT32 w = 0;
        if (*fmt == '0') { fmt++; w = (UINT32)(*fmt - '0'); fmt++; }
        switch (*fmt) {
        case 's': LogS(__builtin_va_arg(ap, const char *)); break;
        case 'x': LogHexW((UINT32)__builtin_va_arg(ap, UINT32), w); break;
        case 'p': LogHexW((UINT64)__builtin_va_arg(ap, UINT64), w); break;
        case 'u': LogDecW((UINT64)__builtin_va_arg(ap, UINT32)); break;
        case 'd': { INT32 d = __builtin_va_arg(ap, INT32); if (d < 0) { LogS("-"); d = -d; } LogDecW((UINT64)d); break; }
        case 'c': { char ch = (char)__builtin_va_arg(ap, int); LogRaw(&ch, 1); break; }
        case '%': LogRaw("%", 1); break;
        default: LogS("%?"); break;
        }
        fmt++;
    }
    __builtin_va_end(ap);
    if (gAutoFlush) FlushLog();
}

/* ---- Delay / timers ---- */
static UINT64 NowUs(void) {
    UINT64 Cnt;
    __asm__ __volatile__("mrs %0, cntvct_el0" : "=r"(Cnt));
    return Cnt / 19ULL;
}
static void DelayMs(UINTN Ms) {
    while (Ms-- > 0) EFIAPI_CALL(PFN_Stall, gBS->Stall, 1000);
}
static BOOLEAN PollMask(UINT64 Addr, UINT32 Mask, UINT32 Want, UINTN TimeoutUs) {
    for (UINTN i = 0; i < TimeoutUs; i += 10) {
        if ((MMR(Addr) & Mask) == Want) return TRUE;
        EFIAPI_CALL(PFN_Stall, gBS->Stall, 10);
    }
    return (MMR(Addr) & Mask) == Want;
}

/* ---- Files on ESP (gRoot) ---- */
static EFI_FILE_PROTOCOL *g_LogF = NULL;
static UINTN g_FlushedLen = 0;

static VOID FlushLog(void) {
    if (!g_LogF) return;
    if (gLogLen < g_FlushedLen) g_FlushedLen = 0;
    if (gLogLen == g_FlushedLen) return;
    UINTN Wr = gLogLen - g_FlushedLen;
    EFIAPI_CALL(PFN_FileWrite, g_LogF->Write, g_LogF, &Wr, gLogBuf + g_FlushedLen);
    EFIAPI_CALL(PFN_FileFlush, g_LogF->Flush, g_LogF);
    g_FlushedLen += Wr;
}

static BOOLEAN OpenLogFile(void) {
    if (!gRoot) return FALSE;
    EFI_FILE_PROTOCOL *F = NULL;
    EFI_STATUS St = EFIAPI_CALL(PFN_FileOpen, gRoot->Open, gRoot, &F, (CHAR16 *)L"\\EFI\\CAIHONG\\PCIE\\PCIE_WIFI.LOG",
                               EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
    if (!EFI_ERROR(St) && F) {
        EFIAPI_CALL(PFN_FileDelete, F->Delete, F);
        F = NULL;
    }
    St = EFIAPI_CALL(PFN_FileOpen, gRoot->Open, gRoot, &F, (CHAR16 *)L"\\EFI\\CAIHONG\\PCIE\\PCIE_WIFI.LOG",
                     EFI_FILE_MODE_CREATE | EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
    if (EFI_ERROR(St) || !F) return FALSE;
    g_LogF = F;
    g_FlushedLen = 0;
    return TRUE;
}

static BOOLEAN FileExistsEsp(const CHAR16 *Path) {
    if (!gRoot) return FALSE;
    EFI_FILE_PROTOCOL *F = NULL;
    EFI_STATUS St = EFIAPI_CALL(PFN_FileOpen, gRoot->Open, gRoot, &F, (CHAR16 *)Path, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(St) || !F) return FALSE;
    EFIAPI_CALL(PFN_FileClose, F->Close, F);
    return TRUE;
}
static BOOLEAN WriteEspFile(const CHAR16 *Path, const VOID *Data, UINTN Len) {
    if (!gRoot) return FALSE;
    EFI_FILE_PROTOCOL *F = NULL;
    EFI_STATUS St = EFIAPI_CALL(PFN_FileOpen, gRoot->Open, gRoot, &F, (CHAR16 *)Path, EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
    if (!EFI_ERROR(St) && F) {
        EFIAPI_CALL(PFN_FileDelete, F->Delete, F);
        F = NULL;
    }
    St = EFIAPI_CALL(PFN_FileOpen, gRoot->Open, gRoot, &F, (CHAR16 *)Path, EFI_FILE_MODE_CREATE | EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
    if (EFI_ERROR(St) || !F) return FALSE;
    UINTN Wr = Len;
    St = EFIAPI_CALL(PFN_FileWrite, F->Write, F, &Wr, (VOID *)Data);
    EFIAPI_CALL(PFN_FileFlush, F->Flush, F);
    EFIAPI_CALL(PFN_FileClose, F->Close, F);
    return !EFI_ERROR(St);
}
static UINTN ReadEspFile(const CHAR16 *Path, VOID *Buf, UINTN MaxLen) {
    if (!gRoot) return 0;
    EFI_FILE_PROTOCOL *F = NULL;
    EFI_STATUS St = EFIAPI_CALL(PFN_FileOpen, gRoot->Open, gRoot, &F, (CHAR16 *)Path, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(St) || !F) return 0;
    UINTN Rd = MaxLen;
    St = EFIAPI_CALL(PFN_FileRead, F->Read, F, &Rd, Buf);
    EFIAPI_CALL(PFN_FileClose, F->Close, F);
    return EFI_ERROR(St) ? 0 : Rd;
}

/* ---- GCD MMIO mapping ---- */
static BOOLEAN EnsureMmio(UINT64 Base, UINT64 Len, const char *Name) {
    EFI_GCD_MEMORY_SPACE_DESCRIPTOR Desc;
    UINT64 Cur = Base, End = Base + Len;
    while (Cur < End) {
        MemZero(&Desc, sizeof(Desc));
        EFI_STATUS St = EFIAPI_CALL(PFN_GetMemDesc, gDS->GetMemorySpaceDescriptor, Cur, &Desc);
        if (EFI_ERROR(St)) { LogF("[MMIO] %s 0x%p GetDesc failed st=0x%p\n", Name, Cur, St); return FALSE; }
        UINT64 Chunk = Desc.BaseAddress + Desc.Length - Cur;
        if (Chunk == 0) { LogF("[MMIO] zero chunk at 0x%p\n", Cur); break; }
        if (Chunk > (End - Cur)) Chunk = End - Cur;
        if (Desc.GcdMemoryType == EfiGcdMemoryTypeMemoryMappedIo) { Cur += Chunk; continue; }
        if (Desc.GcdMemoryType != EfiGcdMemoryTypeNonExistent) {
            LogF("[MMIO] %s 0x%p unexpected GCD type=%u\n", Name, Cur, (UINT32)Desc.GcdMemoryType);
            return FALSE;
        }
        St = EFIAPI_CALL(PFN_AddMemSpace, gDS->AddMemorySpace, EfiGcdMemoryTypeMemoryMappedIo, Cur, Chunk, EFI_MEMORY_UC | EFI_MEMORY_XP);
        if (EFI_ERROR(St)) { LogF("[MMIO] %s 0x%p Add failed st=0x%p\n", Name, Cur, St); return FALSE; }
        St = EFIAPI_CALL(PFN_SetMemAttr, gDS->SetMemorySpaceAttributes, Cur, Chunk, EFI_MEMORY_UC | EFI_MEMORY_XP);
        if (EFI_ERROR(St)) { LogF("[MMIO] %s 0x%p SetAttr failed st=0x%p\n", Name, Cur, St); return FALSE; }
        Cur += Chunk;
    }
    return TRUE;
}

/* ---- Board constants (OPD2404 verified) ---- */
#define GCC_B        0x00100000ULL
#define PARF_B       0x01C00000ULL
#define PHY_B        0x01C06000ULL
#define CRM_B        0x01D01000ULL
#define SM_B         0x01D07000ULL
#define TCSR_CLKREF  0x01FF1100ULL
#define QMP_B        0x0C300000ULL
#define IPCC_B       0x00406000ULL
#define SPMI_CORE    0x0C400000ULL
#define SPMI_CNFG    0x0C42D000ULL
#define SPMI_CHNLS   0x0C500000ULL
#define TLMM_GLOBAL  0x0F000000ULL /* controller global tile (DT pinctrl@f000000 reg 0x0F000000/0x1000000 is the superset) */
#define TLMM_B       0x0F100000ULL /* per-pin register tile: pin n page = TLMM_B + n*0x1000 (v1.2.0.0 caihong touch finding: 0x0F000000 is NOT pin regs) */
#define SMMU_B       0x15000000ULL
#define SMMU_CB_B    0x15080000ULL
#define RSC_TCS_B    (0x17A20000ULL + 0xD00ULL)
#define CMDDB_B      0x81C60000ULL
#define DBI_B        0x60000000ULL
#define ATU_B        0x60001000ULL
#define CFG_B        0x60100000ULL
#define MEM_B        0x60200000ULL

static void GpioCfg(UINT32 Pin, UINT32 Cfg, INT32 OutLevel) {
    UINT64 B = TLMM_B + 0x1000ULL * Pin;
    UINT32 PreCfg = MMR(B), PreIo = MMR(B + 4);
    LogF("[GPIO] pin=%u base=0x%p out=%d cfg=0x%x pre(cfg=0x%x io=0x%x)\n", Pin, B, OutLevel, Cfg, PreCfg, PreIo);
    if (OutLevel >= 0) {
        LogF("[GPIO] pin=%u W out@0x%p <= %u\n", Pin, B + 4, OutLevel ? 2U : 0U);
        MMW(B + 4, OutLevel ? 2U : 0U);
    }
    LogF("[GPIO] pin=%u W cfg@0x%p <= 0x%x\n", Pin, B, Cfg);
    MMW(B, Cfg);
    LogF("[GPIO] pin=%u done\n", Pin);
}

/* ---- CMD DB + RPMh ---- */
static UINT32 CmdDbAddr(const char *Name) {
    const UINT8 *H = (const UINT8 *)(UINTN)CMDDB_B;
    UINTN NameLen = AsciiLen(Name);
    if (H[4] != 0xDB || H[5] != 0x30 || H[6] != 0x03 || H[7] != 0x0C) return 0;
    for (UINT32 i = 0; i < 8; i++) {
        const UINT8 *R = H + 8 + 16 * i;
        UINT16 HdrOff = *(const UINT16 *)(R + 2);
        UINT16 Cnt = *(const UINT16 *)(R + 6);
        if (*(const UINT16 *)(R) == 0) break;
        const UINT8 *E = H + 144 + HdrOff;
        for (UINT32 j = 0; j < Cnt; j++, E += 24) {
            BOOLEAN m = TRUE;
            for (UINT32 k = 0; k < 8; k++) {
                char ch = (k < NameLen) ? Name[k] : '\0';
                if (E[k] != (UINT8)ch) { m = FALSE; break; }
            }
            if (m) return *(const UINT32 *)(E + 16);
        }
    }
    return 0;
}

#define TCS_REG(id, r)         (RSC_TCS_B + 672ULL * (id) + (r))
#define TCS_CMD(id, cmd, r)    (TCS_REG(id, r) + 24ULL * (cmd))

static BOOLEAN RpmhWrite(UINT32 Addr, UINT32 Data) {
    const UINT32 Id = 0;
    UINT32 St = 0;
    UINT32 SvCmdEn = MMR(TCS_REG(Id, 0x2C));
    UINT32 SvMsg[4], SvAddr[4], SvData[4];
    for (UINT32 i = 0; i < 4; i++) {
        SvMsg[i] = MMR(TCS_CMD(Id, i, 0x34));
        SvAddr[i] = MMR(TCS_CMD(Id, i, 0x38));
        SvData[i] = MMR(TCS_CMD(Id, i, 0x3C));
    }
    MMW(RSC_TCS_B + 0x08, 1U << Id);
    MMW(TCS_REG(Id, 0x2C), 0);
    MMW(TCS_REG(Id, 0x34), 8U | 0x100U | 0x10000U);
    MMW(TCS_REG(Id, 0x38), Addr);
    MMW(TCS_REG(Id, 0x3C), Data);
    MMW(TCS_REG(Id, 0x2C), 1U);
    UINT32 En = MMR(TCS_REG(Id, 0x24));
    En &= ~(1U << 24); MMW(TCS_REG(Id, 0x24), En); (VOID)MMR(TCS_REG(Id, 0x24));
    En &= ~(1U << 16); MMW(TCS_REG(Id, 0x24), En); (VOID)MMR(TCS_REG(Id, 0x24));
    En |= (1U << 16); MMW(TCS_REG(Id, 0x24), En); (VOID)MMR(TCS_REG(Id, 0x24));
    En |= (1U << 24); MMW(TCS_REG(Id, 0x24), En);
    for (UINT32 i = 0; i < 200000; i++) {
        St = MMR(RSC_TCS_B + 0x04);
        if (St & (1U << Id)) break;
        EFIAPI_CALL(PFN_Stall, gBS->Stall, 1);
    }
    MMW(TCS_REG(Id, 0x2C), SvCmdEn);
    for (UINT32 i = 0; i < 4; i++) {
        MMW(TCS_CMD(Id, i, 0x34), SvMsg[i]);
        MMW(TCS_CMD(Id, i, 0x38), SvAddr[i]);
        MMW(TCS_CMD(Id, i, 0x3C), SvData[i]);
    }
    MMW(RSC_TCS_B + 0x08, 1U << Id);
    return (St & (1U << Id)) != 0;
}
static void RailSet(const char *Name, UINT32 Uv, INT32 Mode) {
    UINT32 Addr = CmdDbAddr(Name);
    if (Addr == 0) { LogF("[PCIE] rail %s not in cmd-db\n", Name); return; }
    BOOLEAN Ok1 = RpmhWrite(Addr + 0, Uv / 1000U);
    BOOLEAN Ok2 = TRUE;
    if (Mode >= 0) Ok2 = RpmhWrite(Addr + 8, (UINT32)Mode);
    BOOLEAN Ok3 = RpmhWrite(Addr + 4, 1U);
    LogF("[PCIE] rail %s (0x%x) -> %u mV mode=%d ok=%u/%u/%u\n", Name, Addr, Uv / 1000U, Mode,
         Ok1 ? 1U : 0U, Ok2 ? 1U : 0U, Ok3 ? 1U : 0U);
}

/* ---- SPMI 32 kHz sleep clock on PMK8550 GPIO3 ---- */
static BOOLEAN SpmiWriteByte(UINT32 Apid, UINT8 RegOff, UINT8 Val) {
    UINT64 Off = SPMI_CHNLS + 0x1000ULL * Apid;
    UINT32 St = 0;
    MMW(Off + 0x10, Val);
    __asm__ __volatile__("dsb sy" ::: "memory");
    MMW(Off + 0x00, ((UINT32)RegOff << 4));
    __asm__ __volatile__("dsb sy" ::: "memory");
    for (UINT32 i = 0; i < 1000; i++) {
        St = MMR(Off + 0x08);
        if (St & 1U) break;
        EFIAPI_CALL(PFN_Stall, gBS->Stall, 1);
    }
    return ((St & 1U) != 0) && ((St & 0xEU) == 0);
}
static void Pmk8550SleepClkSetup(void) {
    UINT32 Ver = MMR(SPMI_CORE);
    if ((Ver & 0xF0000000U) != 0x70000000U) { LogF("[PCIE] SPMI ver=0x%x unexpected\n", Ver); return; }
    UINT32 Found = 0xFFFFFFFFU, Owner = 0xFFU;
    for (UINT32 Apid = 0; Apid < 1024; Apid++) {
        UINT32 V = MMR(SPMI_CORE + 0x2000 + 4ULL * Apid);
        if (V != 0 && (((V >> 8) & 0xFFFU) == 0x0BAU)) { Found = Apid; Owner = MMR(SPMI_CNFG + 4ULL * Apid) & 7U; break; }
    }
    if (Found == 0xFFFFFFFFU) { LogS("[PCIE] pmk8550 gpio3 not mapped\n"); return; }
    LogF("[PCIE] pmk8550 gpio3 apid=%u owner=%u\n", Found, Owner);
    if (Owner == 0U) {
        SpmiWriteByte(Found, 0x40, 0x01);
        SpmiWriteByte(Found, 0x41, 0x00);
        SpmiWriteByte(Found, 0x42, 0x05);
        SpmiWriteByte(Found, 0x44, 0x02);
        SpmiWriteByte(Found, 0x45, 0x03);
        SpmiWriteByte(Found, 0x46, 0x80);
        DelayMs(5);
        LogS("[PCIE] pmk8550 sleep clk configured\n");
    }
}

/* ---- AOP QMP wlan_pdc table ---- */
static UINT32 mQmpOff = 0;
static BOOLEAN QmpWait(UINT64 Reg, UINT32 Want, UINT32 Ms) {
    for (UINT32 i = 0; i < Ms * 10U; i++) {
        if (MMR(Reg) == Want) return TRUE;
        EFIAPI_CALL(PFN_Stall, gBS->Stall, 100);
    }
    return MMR(Reg) == Want;
}
static BOOLEAN QmpOpen(void) {
    UINT32 D0, D4, D34, D38, D24, D30, D14, D0C;
    LogS("[QMP] enter QmpOpen\n");
    LogF("[QMP] R magic@0x%p ...\n", QMP_B);
    D0 = MMR(QMP_B);
    LogF("[QMP] R magic@0x%p = 0x%x\n", QMP_B, D0);
    LogF("[QMP] R ver@0x%p ...\n", QMP_B + 4);
    D4 = MMR(QMP_B + 4);
    LogF("[QMP] R ver@0x%p = 0x%x\n", QMP_B + 4, D4);
    LogF("[QMP] R size@0x%p ...\n", QMP_B + 0x34);
    D34 = MMR(QMP_B + 0x34);
    LogF("[QMP] R size@0x%p = 0x%x\n", QMP_B + 0x34, D34);
    if (D0 != 0x4D41494CU || D4 != 1U || D34 < 0x44U) {
        LogF("[PCIE] qmp bad desc magic=0x%x ver=%u\n", D0, D4);
        return FALSE;
    }
    LogF("[QMP] R off@0x%p ...\n", QMP_B + 0x38);
    D38 = MMR(QMP_B + 0x38);
    mQmpOff = D38;
    LogF("[QMP] R off@0x%p = 0x%x\n", QMP_B + 0x38, D38);
    LogF("[QMP] R +0x24@0x%p ...\n", QMP_B + 0x24);
    D24 = MMR(QMP_B + 0x24);
    LogF("[QMP] R +0x24 = 0x%x\n", D24);
    LogF("[QMP] R +0x30@0x%p ...\n", QMP_B + 0x30);
    D30 = MMR(QMP_B + 0x30);
    LogF("[QMP] R +0x30 = 0x%x\n", D30);
    LogF("[QMP] R +0x14@0x%p ...\n", QMP_B + 0x14);
    D14 = MMR(QMP_B + 0x14);
    LogF("[QMP] R +0x14 = 0x%x\n", D14);
    if (D24 == 0xFFFFU && D30 == 0xFFFFU && D14 == 0xFFFFU) {
        LogF("[PCIE] qmp already open off=0x%x\n", mQmpOff);
        return TRUE;
    }
    LogF("[QMP] R +0x0C@0x%p ...\n", QMP_B + 0x0C);
    D0C = MMR(QMP_B + 0x0C);
    LogF("[QMP] R +0x0C = 0x%x\n", D0C);
    LogS("[QMP] W +0x10 <= that ...\n");
    MMW(QMP_B + 0x10, D0C);
    LogS("[QMP] W +0x10 done\n");
    LogS("[QMP] W +0x24 <= 0xffff ...\n");
    MMW(QMP_B + 0x24, 0xFFFFU);
    LogS("[QMP] W +0x24 done\n");
    LogS("[QMP] W IPCC+0x0C <= 0 ...\n");
    MMW(IPCC_B + 0x0C, 0);
    LogS("[QMP] W IPCC+0x0C done\n");
    BOOLEAN A = QmpWait(QMP_B + 0x28, 0xFFFFU, 1000);
    LogS("[QMP] W +0x2C <= 0xffff ...\n");
    MMW(QMP_B + 0x2C, 0xFFFFU);
    LogS("[QMP] W +0x2C done\n");
    LogS("[QMP] W IPCC+0x0C <= 0 ...\n");
    MMW(IPCC_B + 0x0C, 0);
    LogS("[QMP] W IPCC+0x0C done\n");
    BOOLEAN B = QmpWait(QMP_B + 0x14, 0xFFFFU, 1000);
    LogS("[QMP] W +0x18 <= 0xffff ...\n");
    MMW(QMP_B + 0x18, 0xFFFFU);
    LogS("[QMP] W +0x18 done\n");
    LogS("[QMP] W IPCC+0x0C <= 0 ...\n");
    MMW(IPCC_B + 0x0C, 0);
    LogS("[QMP] W IPCC+0x0C done\n");
    BOOLEAN C = QmpWait(QMP_B + 0x30, 0xFFFFU, 1000);
    LogF("[PCIE] qmp open A=%u B=%u C=%u off=0x%x\n", A ? 1U : 0U, B ? 1U : 0U, C ? 1U : 0U, mQmpOff);
    return A && B && C;
}
static BOOLEAN QmpSend(const char *Msg) {
    UINT32 Buf[16];
    MemZero(Buf, sizeof(Buf));
    UINT32 L = AsciiLen(Msg);
    if (L > sizeof(Buf) - 1) L = sizeof(Buf) - 1;
    for (UINT32 i = 0; i < L; i++) ((char *)Buf)[i] = Msg[i];
    if (!QmpWait(QMP_B + mQmpOff, 0, 100)) return FALSE;
    for (UINT32 i = 0; i < 16; i++) MMW(QMP_B + mQmpOff + 4 + 4ULL * i, Buf[i]);
    MMW(QMP_B + mQmpOff, sizeof(Buf));
    (VOID)MMR(QMP_B + mQmpOff);
    MMW(IPCC_B + 0x0C, 0);
    BOOLEAN Ok = QmpWait(QMP_B + mQmpOff, 0, 1000);
    if (!Ok) MMW(QMP_B + mQmpOff, 0);
    return Ok;
}

/* ---- SMMU ---- */
static void SmmuForgetSid(UINT32 Sid) {
    UINT32 Num = MMR(SMMU_B + 0x20) & 0xFFU, Freed = 0;
    for (UINT32 i = 0; i < Num; i++) {
        UINT32 Smr = MMR(SMMU_B + 0x800 + 4ULL * i);
        UINT32 S2cr = MMR(SMMU_B + 0xC00 + 4ULL * i);
        if ((Smr & 0x80000000U) && ((Smr & 0x7FFFU) == (Sid & 0x7FFFU)) && (((Smr >> 16) & 0x7FFFU) == 0)) {
            if (((S2cr >> 16) & 3U) == 0) {
                UINT32 Cb = S2cr & 0xFFU;
                MMW(SMMU_CB_B + 0x1000ULL * Cb + 0x00, 0);
                MMW(SMMU_CB_B + 0x1000ULL * Cb + 0x58, 0xFFFFFFFFU);
                MMW(SMMU_B + 0x1000 + 4ULL * Cb, 0);
                MMW(SMMU_B + 0x1800 + 4ULL * Cb, 0);
            }
            MMW(SMMU_B + 0x800 + 4ULL * i, 0);
            MMW(SMMU_B + 0xC00 + 4ULL * i, 0x00020000U);
            Freed++;
        }
    }
    LogF("[SMMU] sid=0x%x forgot %u entries\n", Sid, Freed);
}
static UINT64 *mPgd64 = NULL;
static BOOLEAN SmmuBypassSid64(UINT32 Sid) {
    UINT32 Num = MMR(SMMU_B + 0x20) & 0xFFU, NumCb = MMR(SMMU_B + 0x24) & 0xFFU;
    UINT32 Idr2 = MMR(SMMU_B + 0x28), Oas = (Idr2 >> 4) & 7U;
    UINT32 MaxGb = (Oas == 0U) ? 4U : ((Oas == 1U) ? 64U : 512U);
    UINT32 N = 0xFFFFFFFFU, Cb = 0xFFFFFFFFU;
    for (UINT32 i = Num; i > 0; i--) {
        UINT32 Smr = MMR(SMMU_B + 0x800 + 4ULL * (i - 1));
        UINT32 S2cr = MMR(SMMU_B + 0xC00 + 4ULL * (i - 1));
        if (!(Smr & 0x80000000U) && ((S2cr >> 16) & 3U) == 2U) { N = i - 1; break; }
    }
    for (UINT32 i = NumCb; i > 0; i--) {
        if (!(MMR(SMMU_CB_B + 0x1000ULL * (i - 1)) & 1U) && !(MMR(SMMU_B + 0x1000 + 4ULL * (i - 1)) & 0x30000U)) { Cb = i - 1; break; }
    }
    if (N == 0xFFFFFFFFU || Cb == 0xFFFFFFFFU) { LogF("[SMMU] sid=0x%x no free slot\n", Sid); return FALSE; }
    if (mPgd64 == NULL) {
        EFI_PHYSICAL_ADDRESS Pg = 0xFFFFFFFFULL;
        EFI_STATUS St = EFIAPI_CALL(PFN_AllocatePages, gBS->AllocatePages, ALLOCATE_MAX_ADDRESS, EFI_RESERVED_MEMORY_TYPE, 1, &Pg);
        if (EFI_ERROR(St)) { LogF("[SMMU] PGD alloc failed st=0x%p\n", St); return FALSE; }
        mPgd64 = (UINT64 *)(UINTN)Pg;
        MemZero(mPgd64, 4096);
        for (UINT32 i = 0; i < MaxGb; i++) {
            mPgd64[i] = ((UINT64)i << 30) | (1ULL << 10) | (3ULL << 8) | (1ULL << 6) | ((i < 2U) ? (1ULL << 2) : 0ULL) | 1ULL;
        }
        for (UINTN p = (UINTN)mPgd64; p < (UINTN)mPgd64 + 4096; p += 64) {
            __asm__ __volatile__("dc civac, %0" :: "r"(p) : "memory");
        }
        __asm__ __volatile__("dsb sy" ::: "memory");
        LogF("[SMMU] PGD at 0x%p MaxGb=%u\n", (UINT64)(UINTN)mPgd64, MaxGb);
    }
    UINT64 CbB = SMMU_CB_B + 0x1000ULL * Cb;
    UINT32 Tcr2 = (Oas & 7U) | (7U << 15);
    UINT32 Tcr = (1U << 23) | (3U << 12) | (1U << 10) | (1U << 8) | 25U;
    MMW(SMMU_B + 0x1800 + 4ULL * Cb, 1U);
    MMW(SMMU_B + 0x1000 + 4ULL * Cb, 0x00010000U);
    MMW(CbB + 0x10, Tcr2);
    MMW(CbB + 0x30, Tcr);
    MMW(CbB + 0x20, (UINT32)(UINTN)mPgd64);
    MMW(CbB + 0x24, (UINT32)(((UINT64)(UINTN)mPgd64) >> 32));
    MMW(CbB + 0x38, 0xFFU);
    MMW(CbB + 0x3C, 0U);
    MMW(CbB + 0x618, 0);
    MMW(CbB + 0x7F0, 0);
    for (UINT32 t = 0; t < 1000 && (MMR(CbB + 0x7F4) & 1U); t++) EFIAPI_CALL(PFN_Stall, gBS->Stall, 10);
    MMW(CbB + 0x58, 0xFFFFFFFFU);
    MMW(CbB + 0x00, 0x27U);
    MMW(SMMU_B + 0xC00 + 4ULL * N, Cb);
    MMW(SMMU_B + 0x800 + 4ULL * N, 0x80000000U | (Sid & 0x7FFFU));
    __asm__ __volatile__("dsb sy" ::: "memory");
    UINT32 R = MMR(SMMU_B + 0xC00 + 4ULL * N);
    LogF("[SMMU] sid=0x%x smr[%u]=0x%x s2cr=0x%x cb=%u\n", Sid, N, MMR(SMMU_B + 0x800 + 4ULL * N), R, Cb);
    return (((R >> 16) & 3U) == 0) && ((R & 0xFFU) == Cb) && ((MMR(CbB) & 1U) != 0);
}

/* ---- PCIe0 bring-up KEEP mode ---- */
static BOOLEAN Pcie0BringUpKeep(void) {
    BOOLEAN LinkUp = FALSE;
    UINT32 I, K, Pass, V;
    UINT64 TWlan = 0, TCrm = 0, TPhy = 0, TPerst = 0;
    UINT32 PhyN = sizeof(OPD_PCIE_PHY_SEQ) / sizeof(OPD_PCIE_PHY_SEQ[0]);
    BOOLEAN SkipQmp, SkipGpioPre;

    LogF("=== OPD2404 PCIe0 / WCN7850 bring-up KEEP (phy=%u) ===\n", PhyN);
    SkipQmp = FileExistsEsp(L"\\EFI\\CAIHONG\\PCIE\\SKIP_QMP");
    SkipGpioPre = FileExistsEsp(L"\\EFI\\CAIHONG\\PCIE\\SKIP_GPIO_PRE");
    LogF("[PCIE] flags SKIP_QMP=%u SKIP_GPIO_PRE=%u\n", SkipQmp ? 1U : 0U, SkipGpioPre ? 1U : 0U);

    if (!EnsureMmio(GCC_B, 0x80000, "GCC") ||
        !EnsureMmio(PARF_B, 0x8000, "PARF_PHY") ||
        !EnsureMmio(CRM_B, 0x6000, "PCIE_CRM") ||
        !EnsureMmio(SM_B, 0x7000, "PCIE_SM") ||
        !EnsureMmio(0x01F00000ULL, 0x100000, "TCSR") ||
        !EnsureMmio(QMP_B, 0x1000, "QMP") ||
        !EnsureMmio(IPCC_B, 0x1000, "IPCC") ||
        !EnsureMmio(TLMM_GLOBAL, 0x1000000, "TLMM") ||
        !EnsureMmio(SMMU_B, 0x100000, "SMMU") ||
        !EnsureMmio(DBI_B, 0x200000, "PCIE0_AXI") ||
        !EnsureMmio(MEM_B, 0x3E00000, "PCIE0_MEM")) {
        LogS("[PCIE] MMIO mapping failed, aborting\n");
        return FALSE;
    }
    LogF("[PCIE] pre: gpll0=0x%x pcie0_gdsc=0x%x phy_gdsc=0x%x tcsr_clkref=0x%x\n",
         MMR(GCC_B + 0), MMR(GCC_B + 0x6B004), MMR(GCC_B + 0x6C000), MMR(TCSR_CLKREF));

    Pmk8550SleepClkSetup();
    if (SkipGpioPre) {
        LogS("[PCIE] SKIP_GPIO_PRE: skipping pre-power GpioCfg(94/95/96)\n");
    } else {
        LogS("[PCIE] pre-power GpioCfg(94/95/96) begin\n");
        GpioCfg(94, 0x201, 1);
        GpioCfg(95, 3, -1);
        GpioCfg(96, 3, -1);
        LogS("[PCIE] pre-power GpioCfg(94/95/96) done\n");
    }

    if (SkipQmp) {
        LogS("[PCIE] SKIP_QMP: skipping QmpOpen + wlan_pdc\n");
    } else if (QmpOpen()) {
        const char *Msgs[] = {
            "{class: wlan_pdc, ss: rf, res: s3c.v, upval: 916}",  "{class: wlan_pdc, ss: rf, res: s3c.v, dwnval: 612}",
            "{class: wlan_pdc, ss: rf, res: s1c.v, upval: 1316}", "{class: wlan_pdc, ss: rf, res: s1c.v, dwnval: 944}",
            "{class: wlan_pdc, ss: rf, res: s6c.v, upval: 1864}", "{class: wlan_pdc, ss: rf, res: s6c.v, dwnval: 1820}",
            "{class: wlan_pdc, ss: rf, res: s3c.v, upval: 916}",  "{class: wlan_pdc, ss: rf, res: s3c.v, dwnval: 612}",
            "{class: wlan_pdc, ss: rf, res: s1c.v, upval: 1316}", "{class: wlan_pdc, ss: rf, res: s1c.v, dwnval: 944}",
            "{class: wlan_pdc, ss: rf, res: s6c.v, upval: 1864}", "{class: wlan_pdc, ss: rf, res: s6c.v, dwnval: 1820}",
            "{class: wlan_pdc, ss: bb, res: s2c.v, upval: 976}",  "{class: wlan_pdc, ss: bb, res: s2c.v, dwnval: 512}",
            "{class: wlan_pdc, ss: bb, res: s4i.v, upval: 940}",  "{class: wlan_pdc, ss: bb, res: s4i.v, dwnval: 420}",
        };
        UINT32 QOk = 0, QN = sizeof(Msgs) / sizeof(Msgs[0]);
        for (K = 0; K < QN; K++) if (QmpSend(Msgs[K])) QOk++;
        LogF("[PCIE] qmp wlan_pdc: %u/%u ok\n", QOk, QN);
    }

    LogS("[PCIE] sw_ctrl GPIO18/19/96 out writes begin\n");
    MMW(TLMM_B + 0x1000ULL * 18 + 8, 0x7C2);
    MMW(TLMM_B + 0x1000ULL * 19 + 8, 0x7C2);
    MMW(TLMM_B + 0x1000ULL * 96 + 8, 0x7C2);
    LogS("[PCIE] sw_ctrl done\n");

    /* SM sequence (identical to OPD2404 DT qcom,pcie-sm-seq / branch-seq) */
    LogS("[PCIE] sm-seq begin\n");
    {
        static const UINT32 SmSeq[13] = {
            0x1C018081, 0x70074002, 0x50028000, 0x28007003, 0x80804002, 0x70021C01, 0x18001802,
            0x70005000, 0x10004000, 0x80814002, 0x18001C01, 0x1C018080, 0x00000100
        };
        static const UINT32 SmBranch[7] = { 0x04, 0x1C, 0x24, 0x2C, 0, 0, 0 };
        for (K = 0; K < sizeof(PCIE_CRM_PROBE) / sizeof(PCIE_CRM_PROBE[0]); K++) MMW(PCIE_CRM_PROBE[K][0], PCIE_CRM_PROBE[K][1]);
        MMW(SM_B + 0x1040, 0);
        MMW(SM_B + 0x1048, 0);
        for (K = 0; K < 13; K++) MMW(SM_B + 4ULL * K, SmSeq[K]);
        for (K = 0; K < 7; K++) MMW(SM_B + 0x1000 + 4ULL * K, SmBranch[K]);
        MMW(SM_B + 0x1090, 1);
        DelayMs(1);
    }
    LogS("[PCIE] sm-seq done\n");

    LogS("[PCIE] rails begin\n");
    RailSet("ldoi3", 1200000, 7);
    RailSet("ldoi1", 880000, 7);
    RailSet("smpc3", 916000, -1);
    RailSet("smpc2", 976000, -1);
    RailSet("smpi4", 940000, -1);
    RailSet("ldoc3", 1200000, 7);
    RailSet("ldob15", 1800000, 7);
    RailSet("ldok6", 1800000, 7);
    RailSet("smpc1", 1315000, 7);
    RailSet("smpc6", 1863000, -1);
    {
        UINT32 Ck = CmdDbAddr("clka1");
        if (Ck != 0) { BOOLEAN Ok = RpmhWrite(Ck + 4, 1U); LogF("[PCIE] clka1 ok=%u\n", Ok ? 1U : 0U); }
        else LogS("[PCIE] clka1 not in cmd-db\n");
    }
    LogS("[PCIE] rails done, delay 300ms\n");
    DelayMs(300);

    TWlan = NowUs();
    LogS("[PCIE] WLAN/BT/CLKREQ/WAKE/PERST gpio begin\n");
    GpioCfg(17, (7U << 6) | 3U | (1U << 9), 1);
    EFIAPI_CALL(PFN_Stall, gBS->Stall, 2000);
    GpioCfg(16, (7U << 6) | 3U | (1U << 9), 1);
    EFIAPI_CALL(PFN_Stall, gBS->Stall, 1500);
    GpioCfg(95, (1U << 2) | 3U, -1);
    GpioCfg(96, 3U, -1);
    GpioCfg(94, 0x201, 0);
    LogS("[PCIE] WLAN/BT/CLKREQ/WAKE/PERST gpio done\n");

    LogS("[PCIE] CRM_PWR writes begin\n");
    for (K = 0; K < sizeof(PCIE_CRM_PWR) / sizeof(PCIE_CRM_PWR[0]); K++) {
        MMW(PCIE_CRM_PWR[K][0], PCIE_CRM_PWR[K][1]);
        if (PCIE_CRM_PWR[K][0] == 0x1D02020U) {
            UINT32 S0 = MMR(0x1D02000ULL), S1 = S0, W;
            for (W = 0; W < 100 && S1 == S0; W++) { EFIAPI_CALL(PFN_Stall, gBS->Stall, 100); S1 = MMR(0x1D02000ULL); }
        }
    }
    LogS("[PCIE] CRM_PWR done\n");
    TCrm = NowUs();

    LogS("[PCIE] GCC/TCSR clock enable begin\n");
    MMW(TCSR_CLKREF, MMR(TCSR_CLKREF) | 1U);
    MMW(GCC_B + 0x5214C, MMR(GCC_B + 0x5214C) & ~(1U << 3));
    MMW(GCC_B + 0x6C000, MMR(GCC_B + 0x6C000) & ~1U);
    PollMask(GCC_B + 0x6C000, 0x80000000U, 0x80000000U, 20000);

    MMW(GCC_B + 0x6B078, 0);
    MMW(GCC_B + 0x6B074, MMR(GCC_B + 0x6B074) | 2U);
    MMW(GCC_B + 0x6B074, MMR(GCC_B + 0x6B074) | 1U);
    PollMask(GCC_B + 0x6B074, 1U, 0, 2000);

    MMW(GCC_B + 0x6B058, 2U);
    MMW(GCC_B + 0x6B05C, 0x100001U);
    MMW(GCC_B + 0x6B058, 0x13U);
    PollMask(GCC_B + 0x6B058, 1U, 0, 2000);
    MMW(GCC_B + 0x6B058, 0);

    MMW(GCC_B + 0x52008, MMR(GCC_B + 0x52008) | 0x6FU);
    MMW(GCC_B + 0x52000, MMR(GCC_B + 0x52000) | (1U << 12) | (1U << 19) | (1U << 22));
    DelayMs(1);
    LogS("[PCIE] clock enable done; pass loop begin\n");

    for (Pass = 0; Pass < 2; Pass++) {
        if (Pass > 0) {
            LogF("[PCIE] pass%u reset retry prep\n", Pass);
            MMW(TLMM_B + 0x1000ULL * 94 + 4, 0);
            MMW(PARF_B + 0x1B0, 0);
            DelayMs(100);
        }
        MMW(GCC_B + 0x6B000, 1U);
        MMW(GCC_B + 0x6C014, 1U);
        DelayMs(1);
        MMW(GCC_B + 0x6B000, 0);
        MMW(GCC_B + 0x6C014, 0);
        DelayMs(1);

        LogF("[PCIE] pass%u PARF config begin\n", Pass);
        MMW(PARF_B + 0x1000, 4U);
        MMW(PARF_B + 0x20, 0);
        MMW(PARF_B + 0x40, 0x900U);
        MMW(PARF_B + 0x350, 0);
        MMW(PARF_B + 0x0, 0x365EU);
        MMW(PARF_B + 0x174, 0x13U);
        MMW(PARF_B + 0x22C, 0);
        MMW(PARF_B + 0x22C, 0x7F80D202U);
        MMW(PARF_B + 0x358, 0x4000000U);
        MMW(PARF_B + 0x1A8, 0x80000014U);

        MMW(GCC_B + 0x6C01C, 1U);
        DelayMs(1);
        MMW(GCC_B + 0x6C01C, 0);
        DelayMs(1);
        MMW(GCC_B + 0x6B070, 0);
        MMW(GCC_B + 0x52008, MMR(GCC_B + 0x52008) | (1U << 4));
        LogF("[PCIE] pass%u PHY seq begin (%u writes)\n", Pass, PhyN);
        for (I = 0; I < PhyN; I++) {
            MMW(PHY_B + OPD_PCIE_PHY_SEQ[I][0], OPD_PCIE_PHY_SEQ[I][1]);
            if (OPD_PCIE_PHY_SEQ[I][2] != 0) EFIAPI_CALL(PFN_Stall, gBS->Stall, OPD_PCIE_PHY_SEQ[I][2]);
        }
        PollMask(PHY_B + 0x214, 1U << 6, 0, 200000);
        TPhy = NowUs();
        LogF("[PCIE] pass%u PHY seq done phy214=0x%x\n", Pass, MMR(PHY_B + 0x214));

        DelayMs(10);
        LogF("[PCIE] pass%u PARF/DBI pre-PERST writes\n", Pass);
        MMW(PARF_B + 0x2C4, 0x68U);
        MMW(PARF_B + 0x2C4, 0x168U);
        MMW(DBI_B + 0x714, 0x8000020U);
        LogF("[PCIE] pass%u release PERST (gpio94 out=2)\n", Pass);
        MMW(TLMM_B + 0x1000ULL * 94 + 4, 2U);
        TPerst = NowUs();

        EFIAPI_CALL(PFN_Stall, gBS->Stall, 1000);
        LogF("[PCIE] pass%u DBI config writes begin\n", Pass);
        MMW(DBI_B + 0x8BC, MMR(DBI_B + 0x8BC) | 1U);
        MMW(DBI_B + 0x80C, 0x130190U);
        MMW(DBI_B + 0x890, 0x2001U);
        MMW(DBI_B + 0x8A8, 0xC000060U);
        MMW(DBI_B + 0x890, 0x2000U);
        MMW(DBI_B + 0x8AC, 0x155A0U);
        MMW(DBI_B + 0x8BC, 0x5BF41U);
        MMW(DBI_B + 0x154, 0x55555555U);
        MMW(DBI_B + 0x8BC, 0x5BF40U);
        MMW(DBI_B + 0xA0, 0x10041U);
        MMW(DBI_B + 0x78, 0x105810U);
        MMW(PARF_B + 0x1B0, 0x100U);
        LogF("[PCIE] pass%u DBI config done; poll ltssm\n", Pass);

        for (I = 0; I < 3; I++) {
            DelayMs(100);
            V = MMR(DBI_B + 0x72C);
            LinkUp = ((V & 0x10U) != 0) && ((V & (1U << 29)) == 0);
            LogF("[PCIE] pass%u t=%ums ltssm=0x%x dbg1=0x%x linkup=%u phy214=0x%x\n",
                 Pass, (I + 1) * 100, MMR(PARF_B + 0x1B0), V, LinkUp ? 1U : 0U, MMR(PHY_B + 0x214));
            if (LinkUp) break;
        }
        if (LinkUp) break;
    }

    LogF("[PCIE] timing us: crm=%p phy=%p perst=%p clkreq_in=%u wake_in=%u\n",
         TCrm - TWlan, TPhy - TWlan, TPerst - TWlan,
         MMR(TLMM_B + 0x5F004) & 1U, MMR(TLMM_B + 0x60004) & 1U);
    LogF("[PCIE] RC cfg: id=0x%x cmd=0x%x class=0x%x lnksta=0x%x\n",
         MMR(DBI_B + 0), MMR(DBI_B + 4), MMR(DBI_B + 8), MMR(DBI_B + 0x80));

    if (LinkUp) {
        DelayMs(100);
        LogS("[PCIE] linkup=1: RC cmd + ATU config begin\n");
        MMW(DBI_B + 0x18, 0x00010100U);
        MMW(DBI_B + 0x04, MMR(DBI_B + 0x04) | 6U);

        MMW(ATU_B + 0x00, 4U);
        MMW(ATU_B + 0x08, (UINT32)CFG_B);
        MMW(ATU_B + 0x0C, 0);
        MMW(ATU_B + 0x10, (UINT32)CFG_B + 0x7FFFU);
        MMW(ATU_B + 0x14, 0x01000000U);
        MMW(ATU_B + 0x18, 0);
        MMW(ATU_B + 0x04, 0x90000000U);

        MMW(ATU_B + 0x200 + 0x00, 5U);
        MMW(ATU_B + 0x200 + 0x08, (UINT32)CFG_B + 0x8000U);
        MMW(ATU_B + 0x200 + 0x0C, 0);
        MMW(ATU_B + 0x200 + 0x10, (UINT32)CFG_B + 0xFFFFFU);
        MMW(ATU_B + 0x200 + 0x14, 0x7F000000U);
        MMW(ATU_B + 0x200 + 0x18, 0);
        MMW(ATU_B + 0x200 + 0x04, 0x80000000U);

        MMW(PARF_B + 0x2C00, 0);
        MMW(PARF_B + 0x2000, 0);
        MMW(PARF_B + 0x2054, 0x01000100U);

        LogF("[PCIE] EP cfg: d0f0=0x%x cmd=0x%x class=0x%x bar0=0x%x d0f1=0x%x d1f0=0x%x\n",
             MMR(CFG_B + 0), MMR(CFG_B + 4), MMR(CFG_B + 8), MMR(CFG_B + 0x10), MMR(CFG_B + 0x1000), MMR(CFG_B + 0x8000));

        LogS("[PCIE] RP class/bars config begin\n");
        MMW(DBI_B + 0x8BC, MMR(DBI_B + 0x8BC) | 1U);
        MMW(DBI_B + 0x08, (MMR(DBI_B + 0x08) & 0xFFU) | 0x06040000U);
        MMW(DBI_B + 0x40, (MMR(DBI_B + 0x40) & 0xFFFF00FFU) | 0x00007000U);
        MMW(DBI_B + 0x3C, (MMR(DBI_B + 0x3C) & 0xFFFF00FFU) | 0x00000100U);
        MMW(DBI_B + 0x8BC, MMR(DBI_B + 0x8BC) & ~1U);
        MMW(DBI_B + 0x20, 0x0000FFF0U);
        MMW(DBI_B + 0x24, 0x0000FFF0U);
        MMW(ATU_B + 0x400 + 0x04, 0);

        LogS("[PCIE] MSI pre-arm begin\n");
        if ((MMR(CFG_B + 0x50) & 0xFFU) == 0x05U) {
            UINT16 MsiCtl = *(volatile UINT16 *)(UINTN)(CFG_B + 0x52);
            BOOLEAN Is64 = (MsiCtl & 0x0080U) != 0;
            BOOLEAN HasMsk = (MsiCtl & 0x0100U) != 0;
            UINT32 DatOff = Is64 ? 0x5CU : 0x58U;
            UINT32 MskOff = Is64 ? 0x60U : 0x5CU;
            *(volatile UINT16 *)(UINTN)(CFG_B + 0x52) = (UINT16)((MsiCtl & ~0x0071U) | 0x0040U);
            MMW(CFG_B + 0x54, 0x17110040U);
            if (Is64) MMW(CFG_B + 0x58, 0U);
            *(volatile UINT16 *)(UINTN)(CFG_B + DatOff) = 800U;
            if (HasMsk) MMW(CFG_B + MskOff, 0U);
            *(volatile UINT16 *)(UINTN)(CFG_B + 0x52) = (UINT16)((MsiCtl & ~0x0071U) | 0x0041U);
            LogF("[PCIE] EP MSI pre-armed cap50=0x%x lo=0x%x\n", MMR(CFG_B + 0x50), MMR(CFG_B + 0x54));
        }
        LogS("[PCIE] SMMU 0x1401 forget+bypass begin\n");
        SmmuForgetSid(0x1401);
        SmmuBypassSid64(0x1401);
        LogF("[PCIE] KEEP: left UP (RP class=0x%x EP vid/did=0x%x)\n", MMR(DBI_B + 8), MMR(CFG_B + 0));
    } else {
        LogS("[PCIE] link NOT up after 2 passes; leaving safe state\n");
    }
    return LinkUp;
}

/* ---- ACPI tables ---- */
static VOID ChecksumFix(UINT8 *Tbl) {
    Tbl[9] = 0;
    UINTN Len = *(const UINT32 *)(Tbl + 4);
    UINT32 Sum = 0;
    for (UINTN i = 0; i < Len; i++) Sum += Tbl[i];
    Tbl[9] = (UINT8)((256U - (Sum & 0xFFU)) & 0xFFU);
}

static void BuildMcfg(UINT8 *Buf) {
    MemZero(Buf, 60);
    Buf[0] = 'M'; Buf[1] = 'C'; Buf[2] = 'F'; Buf[3] = 'G';
    *(UINT32 *)(Buf + 4) = 60;
    Buf[8] = 1; /* revision */
    Buf[10] = 'Y'; Buf[11] = 'C'; Buf[12] = 'C'; Buf[13] = 'C'; Buf[14] = 'X'; Buf[15] = ' ';
    *(UINT64 *)(Buf + 16) = 0x2026123100000001ULL;
    Buf[24] = 'I'; Buf[25] = 'N'; Buf[26] = 'T'; Buf[27] = 'L';
    *(UINT32 *)(Buf + 28) = 0x20261231U;
    /* Entry at offset 36..52 (per spec MCFG header is 36 bytes + 8 reserved = 44? Verify spec!) */
    /* MCFG fixed header per ACPI spec: SDT(36B) + 8 bytes reserved (36..43), entries start at 44.
       BUT UEFI PI / ACPICA: MCFG entries begin at offset 44 (ACPI_MCFG_ALLOCATION at 44). */
    *(UINT64 *)(Buf + 44) = 0x60000000ULL;
    *(UINT16 *)(Buf + 52) = 0;      /* segment 0 */
    Buf[54] = 0;                    /* start bus 0 */
    Buf[55] = 1;                    /* end bus 1 */
    *(UINT32 *)(Buf + 56) = 0;
    /* length = 44 + 16 = 60 */
    ChecksumFix(Buf);
}

static void InstallAcpiTables(void) {
    EFI_ACPI_TABLE_PROTOCOL *pAcpi = NULL;
    EFI_STATUS St = EFIAPI_CALL(PFN_LocateProtocol, gBS->LocateProtocol, &gEfiAcpiTableProtocolGuid, NULL, (VOID **)&pAcpi);
    LogF("[ACPI] LocateProtocol(ACPI_TABLE) st=0x%p ptr=%p\n", St, (UINT64)(UINTN)pAcpi);
    if (EFI_ERROR(St) || !pAcpi) return;

    /* Log existing configuration table GUIDs and XSDT/RSDT entries */
    UINTN Ecnt = gST->NumberOfTableEntries;
    LogF("[ACPI] ST config tables=%u\n", (UINT32)Ecnt);
    /* Proper walk: VendorGuid in EFI_CONFIGURATION_TABLE is first field (Size=0 in UEFI 2.x -> Hdr layout!) */
    /* NOTE: in UEFI 2.x EFI_CONFIGURATION_TABLE layout is { EFI_GUID VendorGuid; VOID *VendorTable; } (NOT Size first!).
       Our efi_min.h declared {UINT64 Size; EFI_GUID VendorGuid;} which is WRONG for walking gST->ConfigurationTable!
       Walk raw memory safely using byte offsets: VendorGuid at +0 (16 bytes), VendorTable pointer at +16. */
    for (UINTN i = 0; i < Ecnt; i++) {
        UINT8 *row = (UINT8 *)gST->ConfigurationTable + i * 24;
        EFI_GUID *guid = (EFI_GUID *)row;
        VOID *vtab = *(VOID **)(row + 16);
        if (!GuidEq(guid, &gEfiAcpi20TableGuid) && !GuidEq(guid, &gEfiAcpi10TableGuid)) continue;
        if (!vtab) continue;
        UINT32 *hdr = (UINT32 *)vtab;
        UINTN len = hdr[1];
        LogF("[ACPI] %c%c%c%c len=%u at %p\n", (int)((char *)hdr)[0], (int)((char *)hdr)[1], (int)((char *)hdr)[2], (int)((char *)hdr)[3], (UINT32)len, (UINT64)(UINTN)vtab);
        if (len >= 44 && len < (1U << 20)) {
            BOOLEAN isX = (((char *)hdr)[0] == 'X');
            UINTN cnt = (len - 36) / (isX ? 8 : 4);
            for (UINTN k = 0; k < cnt; k++) {
                UINT64 pa = isX ? ((UINT64 *)(UINTN)(hdr + 9))[k] : (UINT64)((UINT32 *)(UINTN)(hdr + 9))[k];
                UINT32 *t = (UINT32 *)(UINTN)pa;
                if (!t || pa < 0x1000) continue;
                LogF("[ACPI]   entry[%u] %c%c%c%c len=%u\n", (UINT32)k, (int)((char *)t)[0], (int)((char *)t)[1], (int)((char *)t)[2], (int)((char *)t)[3], t[1]);
            }
        }
    }

    static UINT8 Mcfg[60];
    BuildMcfg(Mcfg);
    UINTN Key = 0;
    St = pAcpi->InstallAcpiTable(pAcpi, Mcfg, 60, &Key);
    LogF("[ACPI] InstallAcpiTable(MCFG) st=0x%p key=%u\n", St, (UINT32)Key);
    WriteEspFile(L"\\EFI\\CAIHONG\\PCIE\\MCFG.aml", Mcfg, 60);

    static UINT8 SsdtBuf[65536];
    UINTN Sz = ReadEspFile(L"\\EFI\\CAIHONG\\PCIE\\WCN7850.aml", SsdtBuf, sizeof(SsdtBuf));
    LogF("[ACPI] read WCN7850.aml size=%u\n", (UINT32)Sz);
    if (Sz >= 36) {
        UINT32 DeclLen = *(UINT32 *)(SsdtBuf + 4);
        LogF("[ACPI] SSDT sig=%c%c%c%c declLen=%u\n", SsdtBuf[0], SsdtBuf[1], SsdtBuf[2], SsdtBuf[3], DeclLen);
        if (DeclLen == Sz) {
            ChecksumFix(SsdtBuf);
            Key = 0;
            St = pAcpi->InstallAcpiTable(pAcpi, SsdtBuf, Sz, &Key);
            LogF("[ACPI] InstallAcpiTable(SSDT) st=0x%p key=%u\n", St, (UINT32)Key);
        } else {
            LogS("[ACPI] SSDT length mismatch - skipped\n");
        }
    }
    FlushLog();
}

/* ---- UEFI timer watchdog: auto cold-reset if UEFI stage hangs >150s ---- */
static VOID *g_WdEv = NULL;
typedef EFI_STATUS (EFIAPI *PFN_CreateEvent)(UINT32, UINTN, VOID *, VOID *, VOID **);
typedef EFI_STATUS (EFIAPI *PFN_SetTimer)(VOID *, UINT32, UINT64);
typedef void (EFIAPI *PFN_ResetSystem)(UINT32, UINT64, UINTN, VOID *);

static VOID EFIAPI WatchdogCb(VOID *Ev, VOID *Ctx) {
    (void)Ev; (void)Ctx;
    UINT8 *rt = (UINT8 *)gST->RuntimeServices;
    PFN_ResetSystem rsFn = *(PFN_ResetSystem *)(rt + 104);
    if (rsFn) rsFn(0 /* EfiResetCold */, EFI_SUCCESS, 0, NULL);
}
static VOID ArmWatchdog(void) {
    PFN_CreateEvent ce = (PFN_CreateEvent)gBS->CreateEvent;
    PFN_SetTimer st = (PFN_SetTimer)gBS->SetTimer;
    if (EFI_ERROR(ce(0x80000000U | 0x00000200U, 8 /* TPL_CALLBACK */, (VOID *)WatchdogCb, NULL, &g_WdEv))) { g_WdEv = NULL; return; }
    st(g_WdEv, 2 /* TimerRelative */, 150ULL * 10000000ULL);
}
static VOID DisarmWatchdog(void) {
    if (!g_WdEv) return;
    PFN_SetTimer st = (PFN_SetTimer)gBS->SetTimer;
    st(g_WdEv, 0 /* TimerCancel */, 0);
}

/* ---- Device path helper to chain-load bootmgfw_win.efi ---- */
typedef struct { UINT8 Type; UINT8 SubType; UINT16 Length; } DP_NODE;
static EFI_GUID gEfiDevicePathProtocolGuid = { 0x09576e91, 0x6d3f, 0x11d2, { 0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b } };

static UINTN DpTotalLen(const UINT8 *p, UINTN Max) {
    UINTN n = 0;
    while (n + 4 <= Max) {
        const DP_NODE *nd = (const DP_NODE *)(p + n);
        if (nd->Length < 4) return 0;
        n += nd->Length;
        if (n > Max) return 0;
        if (nd->Type == 0x7F) return n;
    }
    return 0;
}

static EFI_STATUS ChainBootWindows(void) {
    EFI_LOADED_IMAGE_PROTOCOL *li = NULL;
    EFI_STATUS St = EFIAPI_CALL(PFN_HandleProtocol, gBS->HandleProtocol, gImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&li);
    LogF("[BOOT] HandleProtocol(LoadedImage) st=0x%p li=%p\n", St, (UINT64)(UINTN)li);
    FlushLog();
    if (EFI_ERROR(St) || !li) return St;

    /* Dump li->FilePath raw bytes (diagnostic: caihong BDS may hand us a short-form path without HD()) */
    UINT8 *src = (UINT8 *)li->FilePath;
    LogF("[BOOT] li->FilePath=%p raw:", (UINT64)(UINTN)src);
    if (src) { for (UINTN i = 0; i < 48; i++) LogF(" %02x", (UINT32)src[i]); }
    LogS("\n");

    UINT8 DpBuf[1024];
    MemZero(DpBuf, sizeof(DpBuf));
    UINTN prefixLen = 0;

    /* Prefer the volume handle's own device path (SimpleFileSystem handle -> .../HD(...)) */
    VOID *dpDev = NULL;
    EFI_STATUS St2 = EFIAPI_CALL(PFN_HandleProtocol, gBS->HandleProtocol, li->DeviceHandle, &gEfiDevicePathProtocolGuid, &dpDev);
    LogF("[BOOT] DevicePath(DeviceHandle) st=0x%p dp=%p\n", St2, (UINT64)(UINTN)dpDev);
    if (!EFI_ERROR(St2) && dpDev) {
        const UINT8 *d = (const UINT8 *)dpDev;
        UINTN total = DpTotalLen(d, 512);
        LogF("[BOOT] volume DevicePath totalLen=%u raw:", (UINT32)total);
        if (total >= 4) { for (UINTN i = 0; i < total && i < 48; i++) LogF(" %02x", (UINT32)d[i]); }
        LogS("\n");
        if (total >= 4 && total - 4 <= 600) {
            MemCopy(DpBuf, d, total - 4);
            prefixLen = total - 4;
        }
    }

    /* Fallback: HD() prefix scan in li->FilePath */
    if (prefixLen == 0 && src) {
        UINTN pos = 0;
        for (int i = 0; i < 32; i++) {
            DP_NODE *nd = (DP_NODE *)(src + pos);
            if (nd->Length < 4) break;
            if (nd->Type == 4 && nd->SubType == 1) { prefixLen = pos + nd->Length; break; }
            if (nd->Type == 0x7F) break;
            pos += nd->Length;
        }
        LogF("[BOOT] FilePath HD() scan prefixLen=%u\n", (UINT32)prefixLen);
    }
    if (prefixLen == 0 || prefixLen > 600) {
        LogF("[BOOT] could not build device-path prefix (prefixLen=%u)\n", (UINT32)prefixLen);
        FlushLog();
        return 2ULL;
    }
    UINT8 *p = DpBuf + prefixLen;
    CHAR16 PathW[] = L"\\EFI\\Microsoft\\Boot\\bootmgfw_win.efi";
    UINTN chars = 0;
    while (PathW[chars]) chars++;
    chars++; /* null terminator */
    UINT16 nodeLen = (UINT16)(4 + chars * 2);
    p[0] = 4; p[1] = 4; p[2] = (UINT8)(nodeLen & 0xFF); p[3] = (UINT8)(nodeLen >> 8);
    MemCopy(p + 4, PathW, nodeLen - 4);
    UINT8 *end = p + nodeLen;
    end[0] = 0x7F; end[1] = 0xFF; end[2] = 4; end[3] = 0;

    DisarmWatchdog();
    FlushLog();
    EFI_HANDLE BootHandle = NULL;
    LogS("[BOOT] LoadImage(bootmgfw_win.efi)...\n");
    FlushLog();
    St = EFIAPI_CALL(PFN_LoadImage, gBS->LoadImage, TRUE, gImageHandle, DpBuf, NULL, 0, &BootHandle);
    LogF("[BOOT] LoadImage st=0x%p handle=%p\n", St, (UINT64)(UINTN)BootHandle);
    FlushLog();
    if (EFI_ERROR(St) || !BootHandle) return St;

    UINTN ExitDataSize = 0;
    CHAR16 *ExitData = NULL;
    LogS("[BOOT] StartImage(bootmgfw_win.efi)...\n");
    FlushLog();
    gAutoFlush = 0;
    if (g_LogF) { EFIAPI_CALL(PFN_FileClose, g_LogF->Close, g_LogF); g_LogF = NULL; }
    St = EFIAPI_CALL(PFN_StartImage, gBS->StartImage, BootHandle, &ExitDataSize, &ExitData);
    LogF("[BOOT] StartImage RETURNED st=0x%p\n", St);
    FlushLog();
    return St;
}

EFI_STATUS EFIAPI efi_main(EFI_HANDLE ImageHandle, EFI_SYSTEM_TABLE *SystemTable) {
    gST = SystemTable;
    gBS = SystemTable->BootServices;
    gImageHandle = ImageHandle;
    gLogLen = 0;

    LogS("=== PcieWifiLoader start ===\n");

    /* Locate DXE Services Table in gST->ConfigurationTable (24-byte rows: GUID@0, ptr@16) */
    for (UINTN i = 0; i < gST->NumberOfTableEntries; i++) {
        UINT8 *row = (UINT8 *)gST->ConfigurationTable + i * 24;
        if (GuidEq((EFI_GUID *)row, &gEfiDxeServicesTableGuid)) {
            gDS = *(DXE_SERVICES_TABLE **)(row + 16);
            break;
        }
    }
    LogF("[INIT] gDS=%p NumberOfTableEntries=%u\n", (UINT64)(UINTN)gDS, (UINT32)gST->NumberOfTableEntries);

    EFI_LOADED_IMAGE_PROTOCOL *li = NULL;
    EFI_STATUS St = EFIAPI_CALL(PFN_HandleProtocol, gBS->HandleProtocol, gImageHandle, &gEfiLoadedImageProtocolGuid, (VOID **)&li);
    LogF("[INIT] LoadedImage st=0x%p li=%p\n", St, (UINT64)(UINTN)li);
    if (!EFI_ERROR(St) && li) {
        VOID *sfs = NULL;
        St = EFIAPI_CALL(PFN_HandleProtocol, gBS->HandleProtocol, li->DeviceHandle, &gEfiSimpleFileSystemProtocolGuid, &sfs);
        LogF("[INIT] SimpleFileSystem st=0x%p sfs=%p\n", St, (UINT64)(UINTN)sfs);
        if (!EFI_ERROR(St) && sfs) {
            /* SimpleFileSystem struct: Revision (UINT64) then OpenVolume fn ptr */
            EFI_STATUS (EFIAPI *ovFn)(VOID *, EFI_FILE_PROTOCOL **) = *(EFI_STATUS (EFIAPI **)(VOID *, EFI_FILE_PROTOCOL **))((UINT8 *)sfs + 8);
            EFI_FILE_PROTOCOL *root = NULL;
            St = ovFn(sfs, &root);
            if (!EFI_ERROR(St)) gRoot = root;
        }
    }
    LogF("[INIT] ESP root=%p\n", (UINT64)(UINTN)gRoot);
    if (OpenLogFile()) { gAutoFlush = 1; }
    LogF("[INIT] log handle opened\n");
    ArmWatchdog();
    LogS("[INIT] watchdog armed for 150s\n");
    LogF("[INIT] CMDDB magic bytes: %02x %02x %02x %02x %02x %02x %02x %02x\n",
         *(volatile UINT8 *)(UINTN)(CMDDB_B + 4), *(volatile UINT8 *)(UINTN)(CMDDB_B + 5),
         *(volatile UINT8 *)(UINTN)(CMDDB_B + 6), *(volatile UINT8 *)(UINTN)(CMDDB_B + 7),
         *(volatile UINT8 *)(UINTN)(CMDDB_B), *(volatile UINT8 *)(UINTN)(CMDDB_B + 1),
         *(volatile UINT8 *)(UINTN)(CMDDB_B + 2), *(volatile UINT8 *)(UINTN)(CMDDB_B + 3));
    FlushLog();

    if (!gDS) {
        LogS("[FATAL] gDS not found; cannot map MMIO\n");
        FlushLog();
        ChainBootWindows(); /* still boot Windows unmodified rather than hanging */
        for (;;) EFIAPI_CALL(PFN_Stall, gBS->Stall, 1000000);
    }

    if (FileExistsEsp(L"\\EFI\\CAIHONG\\PCIE\\NO_PCIE_BRINGUP")) {
        LogS("[PCIE] NO_PCIE_BRINGUP flag present -> skipping PCIe power-up\n");
    } else {
        Pcie0BringUpKeep();
    }

    InstallAcpiTables();

    EFI_STATUS CSt = ChainBootWindows();
    LogF("[FATAL] chain boot failed st=0x%p (halting)\n", CSt);
    FlushLog();
    for (;;) EFIAPI_CALL(PFN_Stall, gBS->Stall, 1000000);
    return EFI_SUCCESS;
}
