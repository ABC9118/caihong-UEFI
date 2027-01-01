/*
 * caihongusbphy.sys - caihong (OnePlus Pad Pro / SM8650 / pineapple) USB PHY
 * bring-up kernel driver. Path B: Windows-side PHY init.
 *
 * Why this exists (evidence chain, docs/usb-u0-uefi-runtime-groundtruth sec 7-9):
 *   UEFI DXE runs at EL1-NS; writes to the GCC/TCSR USB clock registers raise a
 *   synchronous abort (iter3.47), and a data-path-only PHY replay leaves the PHY
 *   unclocked (PCS-SILENT, sec 8). The CurrentEL probe (sec 9, commit bdcde03) measured
 *   DXE = EL1, so the clock wall is EL1-specific. The Android kernel runs at EL2
 *   and writes these exact registers at boot (rm9 MMIO ftrace) - USB works on
 *   Android. The Windows kernel also runs at EL2, so replaying the rm9 sequence
 *   from a kernel driver should bring the PHYs up the way Android does.
 *
 * The sequence (rm9 UsbPhyPrep, CaiHongUsbPhy.c): GDSC presence check, USB GDSCs
 * on, TCSR clkref enables, PHY aux/comaux/pipe, eUSB2 BCR pulse + 28-write init
 * table, USB3/DP BCR pulses, QMP 176-write init table, PCS_STATUS poll. Tables are
 * UsbReplayTables.h (rm9 verbatim; center 165 pairs byte-identical to caihong DT
 * qcom,qmp-phy-init-seq).
 *
 * SAFETY - read this before flipping the write gate:
 *   The sibling touch driver's comments record that Windows touching the GCC
 *   *SE4* clock-vote registers dumped the SoC into 900E (DLOAD); those are
 *   XPU-locked Serial-Engine registers, a DIFFERENT set from the USB GDSC/clkref
 *   registers used here. Android's trace writes the USB registers below without
 *   faulting, which proves they are not XPU-locked against EL2. Even so, every
 *   risky GCC/TCSR write is staged-logged (flush per line) so a fault localizes
 *   to one register, and the default build is READ-ONLY (USBPHY_WRITE_SEQ=0):
 *   it maps the regions, reads the clock/GDSC/PCS state, and logs it - zero write
 *   risk - to confirm EL2 accessibility before any write is attempted.
 *
 * Build gate (compile-time, see build.bat):
 *   USBPHY_WRITE_STAGE  0 = read-only probe, 1 = clocks only, 2 = clocks + eUSB2,
 *                       3 = clocks + eUSB2 + USB3/QMP, 4 = stage 3 + VBUS override,
 *                       5 = stage 4 + DWC3 host role (shawude ForceDwc3HostMode).
 *   USBPHY_WRITE_SEQ is kept as a compatibility alias (1 maps to stage 4).
 *
 * Toolchain: freestanding WDM, clang --target=aarch64-pc-windows-msvc + lld-link
 * against WDK km\arm64 (same as caihongtouch / caihongprobe). wdm_arm64.h supplies
 * the WDM subset; ReadReg32/WriteReg32 carry dmb barriers.
 */

#include "wdm_arm64.h"

// wdm_arm64.h (shared with caihongtouch) has no UINTN typedef; add it here so
// the shared header stays untouched. C11 allows a repeated identical typedef,
// so this remains safe if wdm_arm64.h ever grows its own.
typedef ULONG_PTR UINTN;

// wdm_arm64.h defines MmNonCached (0) but not MmCached; the value is fixed by
// the DDK (MEMORY_CACHE_PROTECT). Added locally so the shared header stays
// untouched - same pattern as the UINTN typedef above.
#define MmCached 1

// Run 4 verdict: MmNonCached(0)/MmCached(1) failed for ALL four regions in PE
// (both attempts returned VA=0 -> FATAL).  The touch driver maps TLMM pages in
// the same PE with PAGE_READWRITE|PAGE_NOCACHE (0x204) and works, so iter 5
// maps every region through a Protect/size matrix and runs a TLMM control to
// isolate Protect value vs physical range as the differentiator.
#define UPHY_PROT_TOUCH  (PAGE_READWRITE | PAGE_NOCACHE)   // 0x204, touch-proven
#define UPHY_PROT_RW     PAGE_READWRITE                    // 0x04, cached-style
#define UPHY_CTL_TLMM    0x0F1A1000ULL                     // TLMM GPIO161 page (touch-proven range)

// Legacy 2-arg mapper: absent from the shared subset header; caihongprobe
// (hwprobe) links the same export successfully, so it exists on this build.
NTKERNELAPI PVOID MmMapIoSpace(PHYSICAL_ADDRESS PhysicalAddress, SIZE_T NumberOfBytes);

//
// rm9 register bases (identical to CaiHongUsbPhy.c / UsbReplayTables.h).
// GCC/TCSR are the clock domain (EL1-locked, EL2-open); PERIPH_SS holds eUSB2+QMP;
// USB holds the DWC3 core + QSCRATCH. All are NS_DEVICE regions on this SoC.
//
#define UPHY_GCC      0x00100000ULL   // Global Clock Controller
#define UPHY_TCSR     0x01F40000ULL   // CLK_TCSR registers (device live DT clock-controller@1f40000, qcom,pineapple-tcsrcc)
#define UPHY_PERIPHSS 0x08800000ULL   // PERIPH_SS (eUSB2 @ +0xE3000, QMP @ +0xE8000)
#define UPHY_USB      0x0A600000ULL   // DWC3 core + QSCRATCH (@ +0xF8800)
#define UPHY_EUSB2_OFF 0x000E3000u    // eUSB2 HS PHY within PERIPH_SS
#define UPHY_QMP_OFF   0x000E8000u    // QMP USB3/DP SS PHY within PERIPH_SS
#define UPHY_QSCR_OFF  0x000F8800u    // QSCRATCH within USB (HS_PHY_CTRL @ +0x10, SS @ +0x30)
// SM8650 (pineapple) TCSR USB clkref registers. Base = device live DT
// clock-controller@1f40000 (qcom,pineapple-tcsrcc) = 0x01F40000; offsets from
// oneplus tcsrcc-pineapple.c (USB3 enable_reg 0xb1108, USB2 0xb1118):
//   USB3 clkref = 0x01F40000 + 0xB1108 = 0x01FF1108
//   USB2 clkref = 0x01F40000 + 0xB1118 = 0x01FF1118
// (matches lenovo HANDOFF.md: "SM8650's 0x01FF1108/118").
#define UPHY_TCSR_USB3_CLKREF 0x000B1108u  // physical 0x01FF1108
#define UPHY_TCSR_USB2_CLKREF 0x000B1118u  // physical 0x01FF1118

// iter9: iter8 proved the AddDevice guard lets DriverEntry return SUCCESS
// without a 0x7E, so turn the evidence gates back on together: ESP-native
// logging (survives a bugcheck) plus the four-region map matrix + read probe.
// The probe is read-only; USBPHY_WRITE_SEQ stays 0.
#ifndef CH_USBPHY_ESP_LOG
#define CH_USBPHY_ESP_LOG 1
#endif
#ifndef CH_USBPHY_MAP_MATRIX
#define CH_USBPHY_MAP_MATRIX 1
#endif

#define SZ_GCC      0x00200000u
#define SZ_TCSR     0x00100000u
#define SZ_PERIPHSS 0x00100000u
#define SZ_USB      0x00200000u

//
// Build gate: 0 = read-only probe (default, zero write risk), 1 = clocks only,
// 2 = clocks + eUSB2, 3 = clocks + eUSB2 + USB3/QMP, 4 = stage 3 + QSCRATCH VBUS,
// 5 = stage 4 + DWC3 host role (shawude ForceDwc3HostMode, SM8750 v35).
//
#ifndef USBPHY_WRITE_SEQ
#define USBPHY_WRITE_SEQ 0
#endif
#ifndef USBPHY_WRITE_STAGE
#if USBPHY_WRITE_SEQ
#define USBPHY_WRITE_STAGE 4
#else
#define USBPHY_WRITE_STAGE 0
#endif
#endif

//
// rm9 replay tables (EDK2-typed header; adapt STATIC/CONST/UINT32 for the
// freestanding build). Kept byte-identical to the UEFI-side UsbReplayTables.h so
// the two never drift.
//
#define STATIC static
#define CONST const
#define UINT32 ULONG
#include "UsbReplayTables.h"
#undef STATIC
#undef CONST
#undef UINT32

#define PHYLOG(...) \
  DbgPrintEx(DPFLTR_IHVDRIVER_ID, DPFLTR_ERROR_LEVEL, "CAIHONGUSBPHY: " __VA_ARGS__)

//
// Mapped-region virtual bases (UINTN so register offsets stay byte-exact).
//
static UINTN g_Gcc = 0, g_Tcsr = 0, g_Periph = 0, g_Usb = 0;

// Unmapped-region guards: MapAll can leave a base at 0 (run 3: MmMapIoSpaceEx
// failed for a range another live instance already held mapped).  Reads
// return an unmistakable sentinel instead of dereferencing NULL; writes skip
// silently (the intent LogLine precedes them anyway).  Call sites must pass a
// plain base (g_X), never g_X + offset, so the == 0 test sees the real base.
#define RD(base, off)   ((base) == 0 ? 0x5BAD0000u : ReadReg32((volatile ULONG *)((base) + (off))))
#define WR(base, off, v) do { if ((base) != 0) { WriteReg32((volatile ULONG *)((base) + (off)), (v)); } } while (0)

//
// Retrievable log: \SystemRoot\caihongusbphy.log (flush per line so a fault /
// DLOAD leaves the last written line on disk). Mirrors the touch driver's
// LogAppendStr/LogFlushToFile discipline, simplified to one append+flush helper.
//
static HANDLE  g_Log = NULL;
static BOOLEAN g_LogReady = FALSE;

// ESP-native log channel (touch-proven): the live harness writes LogPath into
// HKLM\...\Control\CaiHongUsbPhyLog before drvload (a Control key, which
// package staging never rewrites - unlike service keys), so the per-line
// flushed log lands on the ESP FAT volume and survives a bugcheck mid-probe.
// Runs 5/6 crashed with WHEA_UNCORRECTABLE_ERROR and left zero ESP traces;
// with ramdisk-only logging a crash takes the evidence with it.
static WCHAR   g_LogPath[260];
static BOOLEAN g_LogPathReady = FALSE;

#if CH_USBPHY_ESP_LOG
static ULONG PhyRdLe32(const UCHAR *p) {
  return (ULONG)p[0] | ((ULONG)p[1] << 8) | ((ULONG)p[2] << 16) | ((ULONG)p[3] << 24);
}

// Freestanding builds have no string.h; implicit memcpy/memset declarations
// are a hard error (CI 52886301953).  The touch driver solves this with its
// own loop implementations; small static helpers keep the symbols local.
static VOID PhyMemZero(void *dst, ULONG n) {
  UCHAR *p = (UCHAR *)dst;
  while (n-- > 0) { *p++ = 0; }
}

static VOID PhyMemCopy(void *dst, const void *src, ULONG n) {
  UCHAR *d = (UCHAR *)dst;
  const UCHAR *s = (const UCHAR *)src;
  while (n-- > 0) { *d++ = *s++; }
}

// Mirror of the touch driver's TouchRegLoadLogPath (same validation rules),
// reading the harness-written Control key instead of the service key.
static VOID PhyRegLoadLogPath(VOID) {
  UNICODE_STRING keyPath, valueName;
  OBJECT_ATTRIBUTES oa;
  HANDLE hk = NULL;
  union { ULONG Align; UCHAR Bytes[640]; } q;
  ULONG got = 0;
  ULONG type, bytes, wchars;
  NTSTATUS qs;

  RtlInitUnicodeString(&valueName, L"LogPath");
  RtlInitUnicodeString(&keyPath, L"\\Registry\\Machine\\System\\CurrentControlSet\\Control\\CaiHongUsbPhyLog");
  InitObjAttr(&oa, &keyPath, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE);
  if (!NT_SUCCESS(ZwOpenKey(&hk, KEY_READ, &oa)) || hk == NULL) { return; }

  PhyMemZero(&q, (ULONG)sizeof(q));
  got = 0;
  qs = ZwQueryValueKey(hk, &valueName, 2u /* KeyValuePartialInformation */,
                       &q, sizeof(q.Bytes), &got);
  ZwClose(hk);
  if (!NT_SUCCESS(qs) || got < 12u) { return; }

  type = PhyRdLe32(q.Bytes + 4u);
  bytes = PhyRdLe32(q.Bytes + 8u);
  wchars = bytes / 2u;
  if (type != 1u /* REG_SZ */ || bytes < 4u || (bytes & 1u) != 0u ||
      got < 12u + bytes || wchars > sizeof(g_LogPath) / sizeof(g_LogPath[0])) { return; }
  PhyMemCopy(g_LogPath, q.Bytes + 12u, bytes);
  if (g_LogPath[wchars - 1u] != 0u) {
    PhyMemZero(g_LogPath, (ULONG)sizeof(g_LogPath));
    return;
  }
  g_LogPathReady = TRUE;
}
#endif // CH_USBPHY_ESP_LOG

static VOID LogOpen(VOID) {
  UNICODE_STRING path;
  OBJECT_ATTRIBUTES oa;
  IO_STATUS_BLOCK iosb;
  NTSTATUS st;
  RtlInitUnicodeString(&path, g_LogPathReady ? g_LogPath : L"\\SystemRoot\\caihongusbphy.log");
  InitObjAttr(&oa, &path, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE);
  /* Share with readers: the live harness snapshots this log while the driver
     may still be loaded (run 2026-12-31 lost the log to the exclusive
     handle).  FILE_SHARE_READ alone suffices and is the only share flag the
     freestanding wdm subset defines (CI 52880296968: FILE_SHARE_WRITE
     undeclared): a Read-access opener with a full share mask (cmd type)
     passes the sharing matrix against our Write access. */
  st = ZwCreateFile(&g_Log, GENERIC_WRITE | SYNCHRONIZE, &oa, &iosb, NULL,
                    FILE_ATTRIBUTE_NORMAL,
                    FILE_SHARE_READ,
                    FILE_OVERWRITE_IF,
                    FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
  if (!NT_SUCCESS(st) && g_LogPathReady) {
    // ESP-native open failed (volume missing / not writable this boot?):
    // fall back to the ramdisk log so retrieval still works after a clean
    // reboot; the DriverEntry channel line says which one is live.
    PHYLOG("esp log open %08X; falling back to ramdisk\n", st);
    RtlInitUnicodeString(&path, L"\\SystemRoot\\caihongusbphy.log");
    InitObjAttr(&oa, &path, OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE);
    st = ZwCreateFile(&g_Log, GENERIC_WRITE | SYNCHRONIZE, &oa, &iosb, NULL,
                      FILE_ATTRIBUTE_NORMAL, FILE_SHARE_READ, FILE_OVERWRITE_IF,
                      FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
  }
  g_LogReady = NT_SUCCESS(st);
  PHYLOG("log open %08X\n", st);
}

// Explicit-length write: LogLine/LogHex build stack buffers WITHOUT a NUL
// terminator, so the old strlen scan wrote unpredictable stack garbage after
// every line (run 3's 116-byte log: stray 0xF6/0x29 bytes between messages).
static VOID LogStrLen(PCSTR S, ULONG Len) {
  IO_STATUS_BLOCK iosb;
  if (!g_LogReady || g_Log == NULL || Len == 0) { return; }
  (VOID)ZwWriteFile(g_Log, NULL, NULL, NULL, &iosb, (PVOID)S, Len, NULL, NULL);
  /* Make the step marker durable before the next MMIO access: a 0x124
     bugcheck otherwise loses the ESP FAT buffer cached in the PE kernel. */
  (VOID)ZwFlushBuffersFile(g_Log, &iosb);
}

static VOID LogLine(PCSTR S) {
  CHAR buf[280];
  ULONG i = 0, n = 0;
  while (S[n] != '\0' && n < sizeof(buf) - 4) { n++; }
  buf[0] = '\r'; buf[1] = '\n';
  for (i = 0; i < n; i++) { buf[2 + i] = S[i]; }
  buf[2 + n] = '\r'; buf[3 + n] = '\n';
  LogStrLen((PCSTR)buf, 4 + n);
}

#if CH_USBPHY_MAP_MATRIX
static VOID LogHex(PCSTR Label, ULONG V) {
  static const CHAR H[] = "0123456789ABCDEF";
  CHAR buf[80];
  ULONG i = 0, n = 0;
  buf[i++] = '\r'; buf[i++] = '\n';
  while (Label[n] != '\0' && i < sizeof(buf) - 14) { buf[i++] = Label[n++]; }
  buf[i++] = '='; buf[i++] = '0'; buf[i++] = 'x';
  for (n = 0; n < 8; n++) { buf[i++] = H[(V >> ((7 - n) * 4)) & 0xF]; }
  buf[i++] = '\r'; buf[i++] = '\n';
  LogStrLen((PCSTR)buf, i);
}
#endif // CH_USBPHY_MAP_MATRIX

#if CH_USBPHY_MAP_MATRIX
// One mapping attempt with a prebuilt request label; logs and flushes the
// request before entering the kernel mapper, then records the resulting VA.
// A 0x124 inside either mapper therefore leaves its target on the ESP log.
// Legacy routes to the 2-arg MmMapIoSpace (the real export takes two
// arguments; a third is ignored).
static UINTN MapTry(PCSTR Req, PHYSICAL_ADDRESS Pa, ULONG Sz, ULONG Protect, BOOLEAN Legacy) {
  UINTN va;
  LogLine(Req);
  if (Legacy) { va = (UINTN)MmMapIoSpace(Pa, Sz); }
  else        { va = (UINTN)MmMapIoSpaceEx(Pa, Sz, Protect); }
  LogHex("  VA", (ULONG)va);
  return va;
}

static VOID MapAll(VOID) {
  PHYSICAL_ADDRESS pa;
  UINTN va;
  // Control first (isolate Protect vs range): the touch driver maps this exact
  // TLMM GPIO161 page (0x0F1A1000/0x1000) with PAGE_READWRITE|PAGE_NOCACHE in
  // every PE session and works.  If p=0000/p=0001 fail here while p=0204 maps,
  // the Protect value - not the physical range - is what run 4 tripped over.
  pa.QuadPart = (LONGLONG)UPHY_CTL_TLMM;
  (VOID)MapTry("ctl TLMM161 try p=0000 sz=00001000", pa, 0x1000u, MmNonCached, FALSE);
  (VOID)MapTry("ctl TLMM161 try p=0001 sz=00001000", pa, 0x1000u, MmCached, FALSE);
  (VOID)MapTry("ctl TLMM161 try p=0204 sz=00001000", pa, 0x1000u, UPHY_PROT_TOUCH, FALSE);

  // Each region: touch recipe full size, then PAGE_READWRITE, then legacy
  // 2-arg; first full-size success feeds the probe base.  If every full-size
  // attempt fails, one 4KB diagnostic page answers "does the range map at all"
  // (size/boundary theory) - logged, but NOT used as a probe base (GCC
  // registers reach +0x39068, far beyond one page).
  pa.QuadPart = (LONGLONG)UPHY_GCC;
  va = MapTry("GCC try p=0204 sz=00200000", pa, SZ_GCC, UPHY_PROT_TOUCH, FALSE);
  if (va == 0) { va = MapTry("GCC try p=0004 sz=00200000", pa, SZ_GCC, UPHY_PROT_RW, FALSE); }
  if (va == 0) { va = MapTry("GCC try legacy sz=00200000", pa, SZ_GCC, 0u, TRUE); }
  g_Gcc = va;
  if (va == 0) { (VOID)MapTry("GCC diag p=0204 sz=00001000", pa, 0x1000u, UPHY_PROT_TOUCH, FALSE); }

  pa.QuadPart = (LONGLONG)UPHY_TCSR;
  va = MapTry("TCSR try p=0204 sz=00100000", pa, SZ_TCSR, UPHY_PROT_TOUCH, FALSE);
  if (va == 0) { va = MapTry("TCSR try p=0004 sz=00100000", pa, SZ_TCSR, UPHY_PROT_RW, FALSE); }
  if (va == 0) { va = MapTry("TCSR try legacy sz=00100000", pa, SZ_TCSR, 0u, TRUE); }
  g_Tcsr = va;
  if (va == 0) { (VOID)MapTry("TCSR diag p=0204 sz=00001000", pa, 0x1000u, UPHY_PROT_TOUCH, FALSE); }

  pa.QuadPart = (LONGLONG)UPHY_PERIPHSS;
  va = MapTry("PERIPHSS try p=0204 sz=00100000", pa, SZ_PERIPHSS, UPHY_PROT_TOUCH, FALSE);
  if (va == 0) { va = MapTry("PERIPHSS try p=0004 sz=00100000", pa, SZ_PERIPHSS, UPHY_PROT_RW, FALSE); }
  if (va == 0) { va = MapTry("PERIPHSS try legacy sz=00100000", pa, SZ_PERIPHSS, 0u, TRUE); }
  g_Periph = va;
  if (va == 0) { (VOID)MapTry("PERIPHSS diag p=0204 sz=00001000", pa, 0x1000u, UPHY_PROT_TOUCH, FALSE); }

  pa.QuadPart = (LONGLONG)UPHY_USB;
  va = MapTry("USB try p=0204 sz=00200000", pa, SZ_USB, UPHY_PROT_TOUCH, FALSE);
  if (va == 0) { va = MapTry("USB try p=0004 sz=00200000", pa, SZ_USB, UPHY_PROT_RW, FALSE); }
  if (va == 0) { va = MapTry("USB try legacy sz=00200000", pa, SZ_USB, 0u, TRUE); }
  g_Usb = va;
  if (va == 0) { (VOID)MapTry("USB diag p=0204 sz=00001000", pa, 0x1000u, UPHY_PROT_TOUCH, FALSE); }
}
#endif // CH_USBPHY_MAP_MATRIX

//
// Read-only probe (always runs): dump the clock/GDSC/PHY state so EL2
// accessibility and the pre-init baseline are on disk before any write decision.
//
#if CH_USBPHY_MAP_MATRIX
static VOID PhyProbeRead(VOID) {
  ULONG gdsc30, gdsc3, tcsr08, tcsr18, aux, comaux, pipe, hs, ss, pcs;

  LogLine("--- read-only probe (runs before any write stage) ---");
  LogLine("an intent line precedes every read: a fault leaves the target");
  LogLine("register identified as the last line on disk.");

  LogLine("rd GCC+0x39004 (usb30_prim GDSC, bit31=powered)");
  gdsc30 = RD(g_Gcc, 0x39004);
  LogHex("GCC usb30_prim GDSC @0x39004", gdsc30);
  LogLine("rd GCC+0x50018 (usb3_phy GDSC)");
  gdsc3  = RD(g_Gcc, 0x50018);
  LogHex("GCC usb3_phy    GDSC @0x50018", gdsc3);
  PHYLOG("GDSC usb30_prim=%08X (bit31=%u) usb3_phy=%08X\n",
         gdsc30, (gdsc30 >> 31) & 1u, gdsc3);

  LogLine("rd TCSR+0xB1108 (usb3 clkref_en)");
  tcsr08 = RD(g_Tcsr, UPHY_TCSR_USB3_CLKREF);
  LogHex("TCSR usb3 clkref @0xB1108", tcsr08);
  LogLine("rd TCSR+0xB1118 (usb2 clkref_en)");
  tcsr18 = RD(g_Tcsr, UPHY_TCSR_USB2_CLKREF);
  LogHex("TCSR usb2 clkref @0xB1118", tcsr18);

  LogLine("rd GCC+0x39060 (phy_aux)");
  aux    = RD(g_Gcc, 0x39060);
  LogHex("GCC phy_aux    @0x39060", aux);
  LogLine("rd GCC+0x39064 (phy_com_aux)");
  comaux = RD(g_Gcc, 0x39064);
  LogHex("GCC phy_com_aux @0x39064", comaux);
  LogLine("rd GCC+0x39068 (phy_pipe)");
  pipe   = RD(g_Gcc, 0x39068);
  LogHex("GCC phy_pipe   @0x39068", pipe);

  LogLine("rd QSCRATCH+0x10 (HS_PHY_CTRL)");
  hs  = RD(g_Usb, UPHY_QSCR_OFF + 0x10);
  LogHex("QSCRATCH HS_PHY_CTRL", hs);
  LogLine("rd QSCRATCH+0x30 (SS_PHY_CTRL)");
  ss  = RD(g_Usb, UPHY_QSCR_OFF + 0x30);
  LogHex("QSCRATCH SS_PHY_CTRL", ss);
  LogLine("rd QMP+0x1C14 (PCS_STATUS, rm9 poll point)");
  pcs = RD(g_Periph, UPHY_QMP_OFF + 0x1C14);
  LogHex("QMP PCS_STATUS @+0x1C14", pcs);
  PHYLOG("QSCRATCH HS=%08X SS=%08X PCS=%08X\n", hs, ss, pcs);

  // Replay-table smoke test: proves the rm9 tables linked into this binary
  // (and keeps them referenced in probe-only builds, no unused-variable noise).
  LogHex("eUSB2 tbl[0] addr", mUrEusb2Replay[0][0]);
  LogHex("eUSB2 tbl[0] val",  mUrEusb2Replay[0][1]);
  LogHex("QMP   tbl[0] addr", mUrQmpReplay[0][0]);
  LogHex("QMP   tbl[0] val",  mUrQmpReplay[0][1]);
  LogLine("probe done: if all lines above are real values (not 0/0xFFFFFFFF),");
  LogLine("EL2 can read the clock/PHY regions; rebuild with USBPHY_WRITE_STAGE=1..4");
  LogLine("to run the full rm9 init sequence (GDSC-on + BCR + tables + poll).");
}
#endif // CH_USBPHY_MAP_MATRIX

#if USBPHY_WRITE_STAGE >= 1
//
// Staged rm9 UsbPhyPrep write sequence. Each risky GCC/TCSR write is logged
// BEFORE it happens, so a fault leaves the target register as the last line.
//
static VOID PhyWriteSeq(VOID) {
  ULONG gdsc30;
#if USBPHY_WRITE_STAGE >= 3
  ULONG st;
#endif
#if USBPHY_WRITE_STAGE >= 2
  ULONG i, t;
#endif

  LogLine("--- staged USB PHY write sequence (stage 1: clocks) ---");
#if USBPHY_WRITE_STAGE >= 2
  LogLine("stage 2 enabled: eUSB2");
#endif
#if USBPHY_WRITE_STAGE >= 3
  LogLine("stage 3 enabled: USB3/QMP");
#endif
#if USBPHY_WRITE_STAGE >= 4
  LogLine("stage 4 enabled: QSCRATCH VBUS override");
#endif
#if USBPHY_WRITE_STAGE >= 5
  LogLine("stage 5 enabled: DWC3 host role");
#endif

  gdsc30 = RD(g_Gcc, 0x39004);
  LogHex("pre GDSC usb30_prim", gdsc30);
  if ((gdsc30 & 0x80000000u) == 0) {
    LogLine("USB GDSC off - aborting write sequence (matches rm9 no-op guard)");
    PHYLOG("USB GDSC off, no PHY prep\n");
    return;
  }

  // clocks: GDSCs on, TCSR clkrefs, PHY aux/comaux/pipe
  LogLine("w GCC+0x39004 usb30_prim gdsc on");
  WR(g_Gcc, 0x39004, gdsc30 & ~1u);
  LogLine("w GCC+0x50018 usb3_phy gdsc on");
  WR(g_Gcc, 0x50018, RD(g_Gcc, 0x50018) & ~1u);
  LogLine("w TCSR+0xB1118 usb2 clkref_en=1");
  WR(g_Tcsr, UPHY_TCSR_USB2_CLKREF, 1u);
  LogLine("w TCSR+0xB1108 usb3 clkref_en=1");
  WR(g_Tcsr, UPHY_TCSR_USB3_CLKREF, 1u);
  LogLine("w GCC+0x39064 phy_com_aux |1");
  WR(g_Gcc, 0x39064, RD(g_Gcc, 0x39064) | 1u);
  LogLine("w GCC+0x39060 phy_aux |1");
  WR(g_Gcc, 0x39060, RD(g_Gcc, 0x39060) | 1u);
  LogLine("w GCC+0x39068 phy_pipe |1");
  WR(g_Gcc, 0x39068, RD(g_Gcc, 0x39068) | 1u);
  KeStallExecutionProcessor(1000);
  LogHex("post GCC usb30_prim GDSC", RD(g_Gcc, 0x39004));
  LogHex("post GCC usb3_phy GDSC", RD(g_Gcc, 0x50018));
  LogHex("post TCSR usb3 clkref", RD(g_Tcsr, UPHY_TCSR_USB3_CLKREF));
  LogHex("post TCSR usb2 clkref", RD(g_Tcsr, UPHY_TCSR_USB2_CLKREF));
  LogHex("post GCC phy_aux", RD(g_Gcc, 0x39060));
  LogHex("post GCC phy_com_aux", RD(g_Gcc, 0x39064));
  LogHex("post GCC phy_pipe", RD(g_Gcc, 0x39068));
  LogLine("clocks done");

#if USBPHY_WRITE_STAGE >= 2
  // eUSB2 HS PHY: BCR pulse + init table
  LogLine("w GCC+0x12000 eusb2 BCR assert");
  WR(g_Gcc, 0x12000, 1u);
  KeStallExecutionProcessor(170);
  LogLine("w GCC+0x12000 eusb2 BCR deassert");
  WR(g_Gcc, 0x12000, 0u);
  LogLine("eUSB2 table replay (28)");
  for (i = 0; i < sizeof(mUrEusb2Replay) / sizeof(mUrEusb2Replay[0]); i++) {
    WR(g_Periph, UPHY_EUSB2_OFF + mUrEusb2Replay[i][0], mUrEusb2Replay[i][1]);
  }
  KeStallExecutionProcessor(400);
  LogHex("post eUSB2 0x94", RD(g_Periph, UPHY_EUSB2_OFF + 0x94));
  LogHex("post eUSB2 0x64", RD(g_Periph, UPHY_EUSB2_OFF + 0x64));
  LogHex("post eUSB2 0x130", RD(g_Periph, UPHY_EUSB2_OFF + 0x130));
  LogLine("eUSB2 table done");
#endif

#if USBPHY_WRITE_STAGE >= 3
  // USB3/DP PHY BCR pulses
  LogHex("pre GCC USB3_PHY_BCR", RD(g_Gcc, 0x50000));
  LogHex("pre GCC USB3_DP_PHY_BCR", RD(g_Gcc, 0x50008));
  LogLine("w GCC+0x50008 dp BCR assert");
  WR(g_Gcc, 0x50008, 1u);
  LogLine("w GCC+0x50000 dp BCR assert");
  WR(g_Gcc, 0x50000, 1u);
  KeStallExecutionProcessor(10);
  LogLine("w GCC+0x50000 dp BCR deassert");
  WR(g_Gcc, 0x50000, 0u);
  LogLine("w GCC+0x50008 dp BCR deassert");
  WR(g_Gcc, 0x50008, 0u);
  LogHex("post GCC USB3_PHY_BCR", RD(g_Gcc, 0x50000));
  LogHex("post GCC USB3_DP_PHY_BCR", RD(g_Gcc, 0x50008));

  // QMP SS PHY init table + PCS ready poll (bit0 clears)
  LogHex("pre QMP PCS_STATUS", RD(g_Periph, UPHY_QMP_OFF + 0x1C14));
  LogLine("QMP table replay (176)");
  for (i = 0; i < sizeof(mUrQmpReplay) / sizeof(mUrQmpReplay[0]); i++) {
    WR(g_Periph, UPHY_QMP_OFF + mUrQmpReplay[i][0], mUrQmpReplay[i][1]);
  }
  LogHex("post QMP PCS_STATUS (pre-poll)", RD(g_Periph, UPHY_QMP_OFF + 0x1C14));
  st = 0xFFFFFFFFu;
  for (t = 0; t < 100; t++) {
    st = RD(g_Periph, UPHY_QMP_OFF + 0x1C14);
    if ((st & 1u) == 0) { break; }
    KeStallExecutionProcessor(10000);
  }
  LogHex("PCS_STATUS final", st);
  PHYLOG("PCS_STATUS=%08X after %u polls (bit0=%u)\n", st, t, st & 1u);
  if ((st & 1u) == 0) {
    LogLine("VERDICT: PCS LOCKED from EL2 - Path B PHY init works");
  } else {
    LogLine("VERDICT: PCS still busy (bit0=1) - link not settled");
  }
#endif

#if USBPHY_WRITE_STAGE >= 4
  // MuChain.c UsbVbusOverride: DWC3 glue overrides used by dwc3-msm in
  // peripheral mode. This is only the VBUS/session view; Type-C 5V boost is
  // a separate PMIC GLINK concern and is not enabled by this stage.
  LogHex("pre QSCRATCH HS_PHY_CTRL", RD(g_Usb, UPHY_QSCR_OFF + 0x10));
  LogHex("pre QSCRATCH SS_PHY_CTRL", RD(g_Usb, UPHY_QSCR_OFF + 0x30));
  LogHex("pre QSCRATCH GENERAL_CFG", RD(g_Usb, UPHY_QSCR_OFF + 0x08));
  LogLine("w QSCRATCH+0x10 UTMI_OTG_VBUS_VALID | SW_SESSVLD_SEL");
  WR(g_Usb, UPHY_QSCR_OFF + 0x10, RD(g_Usb, UPHY_QSCR_OFF + 0x10) | (1u << 20) | (1u << 28));
  LogLine("w QSCRATCH+0x30 LANE0_PWR_PRESENT");
  WR(g_Usb, UPHY_QSCR_OFF + 0x30, RD(g_Usb, UPHY_QSCR_OFF + 0x30) | (1u << 24));
  LogLine("w QSCRATCH+0x08 GENERAL_CFG |0x2");
  WR(g_Usb, UPHY_QSCR_OFF + 0x08, RD(g_Usb, UPHY_QSCR_OFF + 0x08) | 2u);
  LogHex("post QSCRATCH HS_PHY_CTRL", RD(g_Usb, UPHY_QSCR_OFF + 0x10));
  LogHex("post QSCRATCH SS_PHY_CTRL", RD(g_Usb, UPHY_QSCR_OFF + 0x30));
  LogHex("post QSCRATCH GENERAL_CFG", RD(g_Usb, UPHY_QSCR_OFF + 0x08));
  LogLine("stage 4 VBUS override done");
#endif

#if USBPHY_WRITE_STAGE >= 5
  // shawude/oneplus13-sm8750-woa ForceDwc3HostMode (SM8750 v35 verified):
  // clear Device-mode forced VBUS/SESSVLD, switch DWC3 PRTCAPDIR[13:12]=1,
  // disable clock gating (bit0), keep USB2 HS and USB3 PIPE awake.
  // Source kept at 参考资料/usb-host-reference/shawude-PlatformBootManager.c.
  // This is the DWC3 role decision only; Type-C 5V boost (PMIC GLINK) and
  // ACPI PNP0D10 are separate later layers.
  LogLine("--- stage 5: DWC3 host role (shawude ForceDwc3HostMode) ---");
  LogHex("pre GSNPSID +0xC120", RD(g_Usb, 0xC120));
  LogHex("pre Cap +0x0000", RD(g_Usb, 0x0000));
  LogHex("pre GCTL +0xC110", RD(g_Usb, 0xC110));
  LogHex("pre GSTS +0xC160", RD(g_Usb, 0xC160));
  LogHex("pre GUSB2PHYCFG +0xC200", RD(g_Usb, 0xC200));
  LogHex("pre GUSB3PIPECTL0 +0xC2C0", RD(g_Usb, 0xC2C0));
  LogHex("pre QSCRATCH HS_PHY_CTRL", RD(g_Usb, UPHY_QSCR_OFF + 0x10));
  LogHex("pre QSCRATCH SS_PHY_CTRL", RD(g_Usb, UPHY_QSCR_OFF + 0x30));

  if (RD(g_Usb, 0xC120) == 0u || RD(g_Usb, 0xC120) == 0xFFFFFFFFu) {
    LogLine("GSNPSID invalid - skip host role writes (matches shawude guard)");
  } else {
    // Clear Device-mode forced VBUS/SESSVLD in QSCRATCH HS_PHY_CTRL.
    LogLine("w QSCRATCH+0x10 HS_PHY_CTRL &= ~(bit20|bit28)");
    WR(g_Usb, UPHY_QSCR_OFF + 0x10,
       RD(g_Usb, UPHY_QSCR_OFF + 0x10) & ~((1u << 20) | (1u << 28)));
    LogHex("post QSCRATCH HS_PHY_CTRL", RD(g_Usb, UPHY_QSCR_OFF + 0x10));

    // Switch DWC3 PRTCAPDIR [13:12] to 1 (Host) and disable clock gating (bit0).
    LogLine("w GCTL+0xC110 PRTCAPDIR[13:12]=1 | bit0 clock-gate off");
    WR(g_Usb, 0xC110, (RD(g_Usb, 0xC110) & ~(3u << 12)) | (1u << 12) | 1u);
    LogHex("post GCTL +0xC110", RD(g_Usb, 0xC110));

    // Keep USB2 HS PHY awake (clear SUSPHY bit6 and ENBLSLPM bit8).
    LogLine("w GUSB2PHYCFG+0xC200 &= ~(bit6|bit8)");
    WR(g_Usb, 0xC200, RD(g_Usb, 0xC200) & ~((1u << 6) | (1u << 8)));
    LogHex("post GUSB2PHYCFG +0xC200", RD(g_Usb, 0xC200));

    // Keep USB3 PIPE awake (clear SUSPENDUSB20 bit17).
    LogLine("w GUSB3PIPECTL0+0xC2C0 &= ~(bit17)");
    WR(g_Usb, 0xC2C0, RD(g_Usb, 0xC2C0) & ~(1u << 17));
    LogHex("post GUSB3PIPECTL0 +0xC2C0", RD(g_Usb, 0xC2C0));

    LogHex("final GCTL +0xC110", RD(g_Usb, 0xC110));
    LogHex("final GSTS +0xC160", RD(g_Usb, 0xC160));
    LogHex("final QSCRATCH HS_PHY_CTRL", RD(g_Usb, UPHY_QSCR_OFF + 0x10));
    LogLine("stage 5 host role done");
  }
#endif

  LogLine("staged write sequence done");
}
#endif // USBPHY_WRITE_STAGE >= 1

static VOID PhyUnload(PDRIVER_OBJECT DriverObject) {
  (VOID)DriverObject;
  if (g_Gcc)    { MmUnmapIoSpace((PVOID)g_Gcc, SZ_GCC); }
  if (g_Tcsr)   { MmUnmapIoSpace((PVOID)g_Tcsr, SZ_TCSR); }
  if (g_Periph) { MmUnmapIoSpace((PVOID)g_Periph, SZ_PERIPHSS); }
  if (g_Usb)    { MmUnmapIoSpace((PVOID)g_Usb, SZ_USB); }
  if (g_LogReady && g_Log != NULL) { (VOID)ZwClose(g_Log); }
}

// iter7 returned STATUS_SUCCESS without installing AddDevice.  PnP then
// dispatched through DriverExtension->AddDevice (NULL) and raised 0x7E during
// drvload.  This routine is only a guard: it explicitly declines the bind
// instead of letting PnP call through a null callback.
static NTSTATUS PhyAddDevice(PDRIVER_OBJECT DriverObject, PDEVICE_OBJECT PhysicalDeviceObject) {
  (VOID)DriverObject;
  (VOID)PhysicalDeviceObject;
  PHYLOG("AddDevice called - declining PnP bind\n");
  return STATUS_UNSUCCESSFUL;
}

NTSTATUS DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath) {
  (VOID)RegistryPath;
  PHYLOG("DriverEntry v1.0 (USBPHY_WRITE_STAGE=%u)\n", USBPHY_WRITE_STAGE);

#if CH_USBPHY_ESP_LOG
  PhyRegLoadLogPath();
#endif
  LogOpen();
  LogLine("caihongusbphy v1.0 iter9 esp-log + map-matrix probe - SM8650 USB PHY bring-up (Path B)");
  LogLine(g_LogPathReady ? "log channel: esp-native (Control\\CaiHongUsbPhyLog)" : "log channel: ramdisk fallback");

#if CH_USBPHY_MAP_MATRIX
  MapAll();
  if (g_Gcc == 0 && g_Tcsr == 0 && g_Periph == 0 && g_Usb == 0) {
    LogLine("FATAL: all four regions failed every map attempt (matrix above)");
    if (g_LogReady && g_Log != NULL) { (VOID)ZwClose(g_Log); g_LogReady = FALSE; }
    PHYLOG("map fail: all four regions\n");
    return STATUS_UNSUCCESSFUL;
  }
  LogLine("map summary above; 0x5BAD0000 reads mark unmapped regions");

  PhyProbeRead();
#else
  LogLine("map matrix + probe compiled OUT (CH_USBPHY_MAP_MATRIX=0)");
#endif

#if USBPHY_WRITE_STAGE >= 1
  PhyWriteSeq();
#else
  LogLine("write sequence compiled OUT (USBPHY_WRITE_STAGE=0); probe-only build");
#endif

  DriverObject->DriverUnload = PhyUnload;
  if (DriverObject->DriverExtension != NULL) {
    DriverObject->DriverExtension->AddDevice = PhyAddDevice;
  }
  PHYLOG("DriverEntry done\n");
  return STATUS_SUCCESS;
}
