/*
 * caihongprobe.sys - READ-ONLY bring-up probe for caihong (OPD2513 / SM8650).
 *
 * Purpose: before porting the GPU KMD (needs GMEM/CU/core-id/topology) and the
 * physical-keys driver (needs SPMI ARB + PON readability from Windows), measure what
 * the hardware actually answers on THIS board. Nothing is written to any device
 * register and nothing is configured: MmMapIoSpace -> read a fixed offset list ->
 * MmUnmapIoSpace, then the log goes to \SystemRoot\caihongprobe.log (resolves to the
 * PE ramdisk X:\Windows\caihongprobe.log, so it works in WinPE where C:\ does not exist).
 *
 * Bases are from this device's live DT (tools/ref/dtb/fdt.dts), not another board:
 *   qcom,kgsl-3d0@3d00000   GPU core
 *   gmu wrapper             0x03d6a000 / GBIF 0x03d80000 / 0x03d90000
 *   qcom,mdss_mdp@ae00000   MDP/MDSS (+ 0xae01000 MDSS util/stream)
 *   apps-smmu@15000000      SMMU TCU (+ CB/TLU windows)
 *   spi@a90000              GENI SE4 used by NT36532 touch (alive? clocked?)
 *   0x0f100000              TLMM (GPIO 51/133/161/162 config words)
 *   qcom,spmi@c42d000       SPMI PMIC arbiter (+ cmd/upm/status/data regions)
 *
 * Device node: it binds to ACPI\QCOM0750 (our SSDT_gpu node) simply because that node
 * exists in every PE boot and has no driver yet. Install Adreno750 instead of this
 * once the numbers below are known.
 *
 * USB bring-up line (batch #158, 2026-12-28): read-only windows over the whole USB
 *   stack - DWC3 core 0x0A600000/64KB, QSCRATCH 0x0A6F8800, eUSB2 HS PHY 0x088E3000,
 *   QMP SS PHY 0x088E8000/12KB, ssusb TCSR dyn-en 0x01FC6000. Ground truth = local
 *   live DT export (2026-12-18) + adb live (2026-12-28): peripheral mode, super-speed,
 *   udc configured, gcc_usb30_prim_gdsc + gcc_usb3_phy_gdsc both enabled, IRQ 340 =
 *   GSIV 165. Probing is MMIO-physical (bind node is irrelevant - MmMapIoSpace takes
 *   any PA), so the USB windows ride the existing QCOM0750 borrow-bind with zero
 *   ACPI dependency. If a window SEA-faults at Windows handoff (USB GDSC gated off
 *   before our FD runs), the __try handler records FAULTED and continues - that
 *   verdict IS the bring-up answer (clock/power domain state), not a probe failure.
 */
#include <ntddk.h>

#define TAG_PRT 'rtpC'

#define PROBE_MAX_OFFSETS 32
typedef struct {
  PCSTR Name;
  ULONG64 Base;
  ULONG Map;
  ULONG Offsets[PROBE_MAX_OFFSETS];
  ULONG Count;
} REGION;

/* gen7 register ids worth reading first (all reads) */
static ULONG GpuOffs[]   = { 0x0000, 0x0004, 0x0010, 0x0014, 0x0190, 0x0200, 0x0204, 0x0218, 0x0400, 0x0404, 0x10b8, 0x10bc };
static ULONG GmuOffs[]   = { 0x0000, 0x0004, 0x0008, 0x0020, 0x0024, 0x0028, 0x0040, 0x0044, 0x0050, 0x0054, 0x0058, 0x0060 };
static ULONG MdpOffs[]   = { 0x0000, 0x0004, 0x0010, 0x0014, 0x0020, 0x0024, 0x0028, 0x002c, 0x0030, 0x0034, 0x0040, 0x0044 };
static ULONG SmmuOffs[]  = { 0x0000, 0x0004, 0x0008, 0x000c, 0x0010, 0x0018, 0x0020, 0x0024, 0x0040, 0x0044, 0x00c0, 0x00c4 };
static ULONG Se4Offs[]   = { 0x0000, 0x0004, 0x0008, 0x0018, 0x0020, 0x0060, 0x0064, 0x0270, 0x0610, 0x0614, 0x0700, 0x0728 };
/* TLMM: first 12 words of GPIO0 page + 4 words each for GPIO51 (CS), GPIO161 (reset), GPIO162 (IRQ). GPIO n = 0x0F100000 + n*0x1000 (GPIO161=0x0F1A1000 matches tb710touch). */
static ULONG TlmmOffs[]  = { 0x0000, 0x0004, 0x0008, 0x000c, 0x0010, 0x0014, 0x0018, 0x001c, 0x0020, 0x0024, 0x0028, 0x002c,
                             0x33000, 0x33004, 0x33008, 0x3300c,
                             0xa1000, 0xa1004, 0xa1008, 0xa100c,
                             0xa2000, 0xa2004, 0xa2008, 0xa200c };
static ULONG SpmiOffs[]  = { 0x0000, 0x0004, 0x0008, 0x000c, 0x0010, 0x0014, 0x0018, 0x001c, 0x0020, 0x0024, 0x0028, 0x002c };
static ULONG PmicOffs[]  = { 0x0000, 0x0004, 0x0008, 0x000c, 0x0010, 0x0014, 0x0018, 0x001c, 0x0020, 0x0024, 0x0028, 0x002c };
/* USB line (batch #158). Offset sets from DT/live ground truth (see header). Decode
 * targets: DWC3 GCTL@C110 (PRTCAPDIR bits13:12), GSNPSID@C120, GSTS@C160,
 * GUSB2PHYCFG0@C200, GUSB3PIPECTL0@C2C0, DCFG@C700/DCTL@C704/DEVTEN@C708/DEVSTS@C70C
 * /DEVEVT@C710; QSCRATCH HS_PHY_CTRL@+0x10 (VBUS/SESSVLD override bits), SS_PHY_CTRL@+0x30;
 * eUSB2 regs per upstream phy-snps-eusb2.c (UTMI_CTRL0 3c / UTMI_CTRL5 50 /
 * HS_PHY_CTRL_COMMON0 54 / CFG_CTRL_1..10 58-80 / CFG0 94 / UTMI_CMN_CTRL0 98 /
 * FSEL_SEL b8 / APB_ACCESS_CMD 130 / APB_STATUS 134); QMP PCS per rm9 reg-offset
 * table (PCS_STATUS 1c14 bit0 = SS PHY ready poll point) + DT qmp-phy-reg-offset;
 * TCSR dyn-en dis at ssusb reg second segment. */
static ULONG Dwc3Offs[]    = { 0xC110, 0xC120, 0xC160, 0xC200, 0xC2C0, 0xC700, 0xC704, 0xC708, 0xC70C, 0xC710 };
static ULONG QscratchOffs[]= { 0x0000, 0x0004, 0x0008, 0x0010, 0x0020, 0x0030, 0x0034, 0x0040, 0x0044, 0x0060 };
static ULONG Eusb2Offs[]   = { 0x003c, 0x0050, 0x0054, 0x0058, 0x005c, 0x0060, 0x0064, 0x0068, 0x006c, 0x0070, 0x0074, 0x0078, 0x007c, 0x0080, 0x0094, 0x0098, 0x00b8, 0x0130, 0x0134 };
static ULONG QmpOffs[]     = { 0x0000, 0x0004, 0x0008, 0x000c, 0x0010, 0x001c, 0x1c00, 0x1c14, 0x1c40, 0x1c44, 0x1e00, 0x1f08, 0x1f14 };
static ULONG TcsrOffs[]    = { 0x0000, 0x0004 };
/* v1.0.0.9 diagnostics: what does Windows storufs actually see at handoff? */
/* v1.0.0.10 focused handoff-state dump (~36 lines): GCC clocks + SMMU key slots + UFSHC */
static ULONG GccUfsOffs[] = { 0x018,0x024,0x068,0x074,0x000,0x004 };
static ULONG SmmuG0Offs[] = { 0x000,0x020,0x024,0x800,0x804,0x810,0x9a8,0xc00,0xc04,0xc10,0xda8 };
static ULONG SmmuCb0Offs[]= { 0x000,0x004,0x010,0x020,0x024,0x030,0x058 };
static ULONG UfsHcOffs[]  = { 0x000,0x008,0x020,0x024,0x030,0x034,0x050,0x054,0x058,0x060,0x070,0x080,0x0e4 };

/*
 * Regions. In WinPE the GPU/GMU/MDP/SMMU clock+power domains are OFF, and reading
 * an unclocked SoC block raises a Synchronous External Abort (SEA) that __try/__except
 * CANNOT catch -> kernel BSOD 0x124 WHEA_UNCORRECTABLE_ERROR (observed on v5 and v6).
 * Because a BSOD reboots to Android and wipes the X: ramdisk, a crashed run yields NO
 * log -> we must go INCREMENTALLY. TLMM-only (v1.0.0.5) was proven on 2026-12-21:
 * driver load -> QCOM0750 bind -> ZwWriteFile to ramdisk -> screen shows 12 TLMM words.
 * v1.0.0.7 batches the low-risk always-on reads in ONE boot: TLMM (GPIO0/51/161/162
 * config pages) + SPMI ARB cnfg (0x0C42D000) + SPMI intr/PMICSTAT (0x0C4C0000);
 * v1.0.0.8 adds SE4 (GENI QUPv1 SE4 0x00A90000) LAST: the only unproven/potentially unclocked block.
 */
static REGION Regions[] = {
  { "GCCUFS ", 0x00177000ULL, 0x00001000, {0}, 6 },
  { "SMMUKEY", 0x15000000ULL, 0x00001000, {0}, 11 },
  { "SMMUCB0", 0x15080000ULL, 0x00001000, {0}, 7 },
  { "UFSHC  ", 0x01D84000ULL, 0x00004000, {0}, 13 },
  { "DWC3   ", 0x0A600000ULL, 0x00010000, {0}, 10 },
  { "QSCR   ", 0x0A6F8800ULL, 0x00001000, {0}, 10 },
  { "EUSB2  ", 0x088E3000ULL, 0x00001000, {0}, 19 },
  { "QMP    ", 0x088E8000ULL, 0x00003000, {0}, 13 },
  { "TCSRDY ", 0x01FC6000ULL, 0x00001000, {0}, 2 },
};

static PFILE_OBJECT gLogFile;
static LARGE_INTEGER gLogPos = {0};
static NTSTATUS RemoveDevice(PDEVICE_OBJECT D, PIRP Irp);

static VOID LogStr(PCSTR S)
{
  IO_STATUS_BLOCK iosb;
  UNICODE_STRING path;
  ANSI_STRING a;
  if (!gLogFile) return;
  RtlInitAnsiString(&a, (PSTR)S);
  if (RtlAnsiStringToUnicodeString(&path, &a, TRUE) != STATUS_SUCCESS) return;
  ZwWriteFile(gLogFile, NULL, NULL, NULL, &iosb, (PVOID)S, (ULONG)a.Length, &gLogPos, NULL);
  gLogPos.QuadPart += (LONGLONG)a.Length;
  RtlFreeUnicodeString(&path);
}

static VOID LogU64(PCSTR Label, ULONG64 V)
{
  static const char hx[] = "0123456789ABCDEF";
  char b[64];
  ULONG n = 0, i;
  PCSTR p = Label;
  while (*p && n < 32) { b[n++] = *p++; }
  b[n++] = '='; b[n++] = '0'; b[n++] = 'x';
  for (i = 0; i < 16; i++) { b[n++] = hx[(ULONG)((V >> (60 - i * 4)) & 0xF)]; }
  b[n++] = '\r'; b[n++] = '\n'; b[n] = 0;
  LogStr(b);
}

static VOID LogReg(ULONG Off, ULONG Val)
{
  static const char hx[] = "0123456789ABCDEF";
  char b[32];
  ULONG n = 0, i;
  b[n++] = ' '; b[n++] = ' '; b[n++] = '+'; b[n++] = '0'; b[n++] = 'x';
  for (i = 0; i < 5; i++) { b[n++] = hx[(Off >> (16 - i * 4)) & 0xF]; }
  b[n++] = ' '; b[n++] = '='; b[n++] = ' '; b[n++] = '0'; b[n++] = 'x';
  for (i = 0; i < 8; i++) { b[n++] = hx[(Val >> (28 - i * 4)) & 0xF]; }
  b[n++] = '\r'; b[n++] = '\n'; b[n] = 0;
  LogStr(b);
}
static VOID FlushLog(VOID)
{
  IO_STATUS_BLOCK iosb;
  if (gLogFile) ZwFlushBuffersFile(gLogFile, &iosb);
}

static VOID ProbeRegion(REGION *R)
{
  PHYSICAL_ADDRESS pa;
  PVOID map = NULL;
  ULONG *offs = NULL;
  ULONG i;

  if (R->Base == 0x00177000ULL) { offs = GccUfsOffs; }
  else if (R->Base == 0x15000000ULL) { offs = SmmuG0Offs; }
  else if (R->Base == 0x15080000ULL) { offs = SmmuCb0Offs; }
  else if (R->Base == 0x01D84000ULL) { offs = UfsHcOffs; }
  else if (R->Base == 0x0A600000ULL) { offs = Dwc3Offs; }
  else if (R->Base == 0x0A6F8800ULL) { offs = QscratchOffs; }
  else if (R->Base == 0x088E3000ULL) { offs = Eusb2Offs; }
  else if (R->Base == 0x088E8000ULL) { offs = QmpOffs; }
  else if (R->Base == 0x01FC6000ULL) { offs = TcsrOffs; }
  else switch (R->Name[0]) {
    case 'G': if (R->Base == 0x03D00000ULL) offs = GpuOffs; else if (R->Base == 0x03D6A000ULL) offs = GmuOffs; else offs = NULL; break;
    case 'M': offs = MdpOffs; break;
    case 'S': if (R->Base == 0x15000000ULL) offs = SmmuOffs; else if (R->Base == 0x00A90000ULL) offs = Se4Offs; else if (R->Base == 0x0C42D000ULL) offs = SpmiOffs; else offs = NULL; break;
    case 'T': offs = TlmmOffs; break;
    case 'P': offs = PmicOffs; break;
    default: offs = NULL;
  }
  pa.QuadPart = (LONGLONG)R->Base;
  LogStr("---- region ");
  LogStr(R->Name);
  LogU64(" base", R->Base);
  FlushLog();   /* persist the header BEFORE the reads: if this region SEA-faults,
                   the log still shows which region we died on */
  __try {
    map = MmMapIoSpace(pa, R->Map, MmNonCached);
    if (!map) { LogStr("  MmMapIoSpace FAILED\r\n"); return; }
    for (i = 0; i < R->Count; i++) {
      volatile ULONG *p = (volatile ULONG *)((PUCHAR)map + offs[i]);
      LogReg(offs[i], *p);
    }
  } __except (EXCEPTION_EXECUTE_HANDLER) {
    LogStr("  FAULTED reading this region (clock domain off?) - continuing\r\n");
    FlushLog();
  }
  if (map) MmUnmapIoSpace(map, R->Map);
}

static VOID OpenLog(VOID)
{
  OBJECT_ATTRIBUTES oa;
  IO_STATUS_BLOCK iosb;
  UNICODE_STRING path;
  RtlInitUnicodeString(&path, L"\\SystemRoot\\caihongprobe.log");
  InitializeObjectAttributes(&oa, &path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
  (VOID)ZwCreateFile(&gLogFile, GENERIC_WRITE | SYNCHRONIZE, &oa, &iosb, NULL, 0,
                     FILE_SHARE_READ, FILE_OVERWRITE_IF, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
}

static VOID CloseLog(VOID)
{
  if (gLogFile) { ZwClose(gLogFile); gLogFile = NULL; }
}

static NTSTATUS DispatchPnp(PDEVICE_OBJECT D, PIRP Irp)
{
  PIO_STACK_LOCATION sl = IoGetCurrentIrpStackLocation(Irp);
  NTSTATUS st = STATUS_SUCCESS;
  UNREFERENCED_PARAMETER(D);
  if (sl->MajorFunction == IRP_MJ_PNP && sl->MinorFunction == IRP_MN_REMOVE_DEVICE) {
    return RemoveDevice(D, Irp);
  }
  if (sl->MajorFunction == IRP_MJ_PNP && sl->MinorFunction == IRP_MN_START_DEVICE) {
    OpenLog();
    if (gLogFile) {
      ULONG i;
      LogStr("caihongprobe start\r\n");
      FlushLog();
      for (i = 0; i < ARRAYSIZE(Regions); i++) ProbeRegion(&Regions[i]);
      LogStr("caihongprobe done\r\n");
      FlushLog();
      CloseLog();
    }
  }
  Irp->IoStatus.Status = st;
  Irp->IoStatus.Information = 0;
  IoCompleteRequest(Irp, IO_NO_INCREMENT);
  return st;
}

static NTSTATUS DispatchStub(PDEVICE_OBJECT D, PIRP Irp)
{
  UNREFERENCED_PARAMETER(D);
  Irp->IoStatus.Status = STATUS_SUCCESS;
  Irp->IoStatus.Information = 0;
  IoCompleteRequest(Irp, IO_NO_INCREMENT);
  return STATUS_SUCCESS;
}

static NTSTATUS AddDevice(PDRIVER_OBJECT Drv, PDEVICE_OBJECT PDO)
{
  PDEVICE_OBJECT fdo = NULL;
  PDEVICE_OBJECT top;
  NTSTATUS st = IoCreateDevice(Drv, sizeof(PDEVICE_OBJECT), NULL, FILE_DEVICE_UNKNOWN, 0, FALSE, &fdo);
  if (!NT_SUCCESS(st)) return st;
  top = IoAttachDeviceToDeviceStack(fdo, PDO);
  if (!top) { IoDeleteDevice(fdo); return STATUS_NO_SUCH_DEVICE; }
  *(PDEVICE_OBJECT *)fdo->DeviceExtension = top;
  fdo->Flags |= DO_DIRECT_IO;
  fdo->Flags &= ~DO_DEVICE_INITIALIZING;
  DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_INFO_LEVEL, "caihongprobe: FDO attached to PDO %p\r\n", PDO);
  return STATUS_SUCCESS;
}

static NTSTATUS RemoveDevice(PDEVICE_OBJECT D, PIRP Irp)
{
  PDEVICE_OBJECT top = *(PDEVICE_OBJECT *)D->DeviceExtension;
  Irp->IoStatus.Status = STATUS_SUCCESS;
  Irp->IoStatus.Information = 0;
  IoDetachDevice(top);
  IoDeleteDevice(D);
  IoCompleteRequest(Irp, IO_NO_INCREMENT);
  return STATUS_SUCCESS;
}

NTSTATUS DriverEntry(PDRIVER_OBJECT Drv, PUNICODE_STRING Reg)
{
  ULONG i;
  UNREFERENCED_PARAMETER(Reg);
  DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_INFO_LEVEL, "caihongprobe: loaded (read-only)\r\n");
  for (i = 0; i <= IRP_MJ_MAXIMUM_FUNCTION; i++) Drv->MajorFunction[i] = DispatchStub;
  Drv->MajorFunction[IRP_MJ_PNP] = DispatchPnp;
  Drv->DriverExtension->AddDevice = AddDevice;
  return STATUS_SUCCESS;
}
