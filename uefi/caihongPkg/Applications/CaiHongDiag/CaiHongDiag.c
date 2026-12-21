/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 */

// caihong??nePlus Pad Pro / SM8650 / pineapple?????????????????? 1C ??? 2??//
// ????????efi/caihongPkg/README.md?????????????//   v1 ??????????????????? USB ?????????????????XhciDxe ???????????//   ????????????0x89c000 ??GENI qcom,qup_uart ??16550?????????????//   ????????depex=TRUE ????????????????Shell/?????//
// ????????//   1) ConOut ?????raphicsConsole??OP??????????????34 ??? 1.6 ?????//   2) ????????????????Display_Reserved ????????0x1C00000??4MB ?????//      ????????25.2MB ??????magic "CHDD"??//   3) ??? ??UEFI_Log ???0x81CE4000??otloader_mem??t-live???magic "CHLG"??//
// ??? MMIO??????????????????????????3.6 ????????? evidence ?N???
//   ???????T/cmdline ?????? AND DXE ?????????????????????????//   dt-live ????????DXE ????????????un#21 ITS @0x17140000 ??12 ???
//   ?????0xC ???????????SR EC=0x25/ISS=0x10??AR=0x1714000C???????//   ????????????????????????????????????????// ??? 3.8??????????????ICR rd1 @0x171C0000 ??giulia ??SoC ?????//   stride 0x40000 ???????????????????????alt ????????CAM ??????
//   ???????????????????????XE ???????????// ??? 3.11??un#29 ??????RamManagerDxe ???????????ManageRam ??????
//   ?????????????????FreePool ??DxeCore Pool.c(730) ASSERT????????????//   ??FdtRamManagerLib ???????????NULL ?????emoryMapLib 9 ?????????
//   PEI ????????? dump ???????// ??? 3.12??un#30 ??????ECAM ?????? halt??CAM+0x8 ????????8=0x60300008??//   ???????????? ???????????????????6 ?????????GICR rd1 ???????//   ???????????amManagerDxe ??? NOT_FOUND + ??????????????// ????????OP/???????????RAM ????????????+ ACPI ????????b???
// ???????????????GICD/GICR rd0 + rd1 ????????? ECAM ???????????// ??un#30 ????????? ??????????????????????+ CHDD/CHLG ?????//
// ??????????? 1A ???????+ 2026-12-19 ????????db root ?????????
//   PCIe ECAM = 0x60300000??proc/iomem: 60300000-63ffffff qcom,pcie@1c00000??//     bus0@60300000=17CB:0113 RC ???bus1@60400000=cnss 17CB:1107??????A ????0x60100000 ?????//   BT UART = SE2/0x898000??tyHS0??T HAL fd 11 -> /dev/ttyHS0 ??????
//   SE1/0xa9c000 = pogo ?????tyHS5??T tty-name-string ??????0x89c000 = ??????stdout-path????
#include <Uefi.h>
#include <Library/UefiDriverEntryPoint.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Protocol/GraphicsOutput.h>
#include <Protocol/AcpiTable.h>
#include <Protocol/SimpleFileSystem.h>

//
// ???????????u-Silicium ?????iliciumPkg/Include/Library/MemoryMapLib.h??// Silicon/Qualcomm/QcomPkg/Include/Library/ConfigurationMapLib.h?????Include
// ????????emoryMapLib.h ??PiPei.h/ArmLib.h????? DXE ???????????// ??i.h ????????EI ????????DXE ????????//
#include <Library/MemoryMapLib.h>
#include <Library/ConfigurationMapLib.h>
#include <Library/HobLib.h>
#include <Guid/Acpi.h>
#include <Guid/EventGroup.h>
#include <Guid/MemoryAttributesTable.h>
#include <IndustryStandard/Acpi.h>

#define DIAG_VERSION  "3.1-stage3-iter3.47"

//
// ????????? dt-live???
//   Display_Reserved 0xD5100000/0x02B00000??plash ???SimpleFbDxe ????????//   UEFI_Log         0x81CE4000/0x00010000??otloader_mem??// ????????= 3000*2120*4 = 0x183D800???25.2MB???????????0x1C00000??8MB???
// ??? 12MB????????????????//
#define EXPORT_FB_OFFSET   0x1C00000
#define EXPORT_FB_LIMIT    0xC00000

typedef struct {
  CONST CHAR8  *Name;
  UINT32       Base;
  UINT32       Len;
  CONST CHAR8  *Evidence;
} REG_WINDOW;

// ??????????????STATIC CONST REG_WINDOW mSafeWindows[] = {
  // GICv3??vidence/06 + stage1a ?3??istributor/redistributor/ITS ??? dt-live??  { "GICD distributor @0x17100000",        0x17100000, 0x200,   "dt-live" },
  { "GICR rd0 @0x17180000",                0x17180000, 0x40,    "dt-live" },
  // GICR rd1 @0x171C0000 ??????? 3.8 ????????????????????????iulia
  //   ??SoC ?????GICR stride 0x40000 ? 8 CPU = 0x200000 = ???????????  //   iter3.5 ?????0x171A0000 ??stride 0x20000 ??????run#20 halt ???????  //   ??? 3.12??un#30??c807ff??????????????????x171C0000/0x171C0004/
  //   0x171C0010/0x171C0014 ????????ord1=0x47000070 ??rd0 IIDR ???????  //   ??????????????????????iulia ?????stride 0x40000 + ?????????????  { "GICR rd1 @0x171C0000 (live-verified)", 0x171C0000, 0x40,   "giulia stride 0x40000 + run#30 live decode verified" },
  // GICR rd1 @0x171A0000 ??????? 3.5 ???????????evidence ?M???
  // ?????? stride 0x20000 ??????????DT ??????????un#19 ?????  // 0x171A0000 ??????????????ynchronous Exception at CaiHongDiag+0x27D0??  // ????????CaiHongDiag.pdb ???X8=0x171A0000??d0 @0x17180000 ??????
  // ??????? MMIO ?????rd1 ??????????????ake ??????????????????
  // ??? CPU ??rd0 ???PcdGicRedistributorsBase+0x14?????????????  // ?????DT/cmdline ????????tride ????????????????  //
  // ??? 3.6 ??????????????? evidence ?N??un#21???
  //   dt-live ??? ??DXE ??????????TS @0x17140000 ??DT ????????????
  //   ?????? 12 ?????x17140000..0x1714000B ??? 0x80000000/0x47000070/
  //   0x0003E731?????4 ??0x1714000C ??????????????SR 0x96000010
  //   EC=0x25/ISS=0x10??AR=0x1714000C??C=CaiHongDiag+0x27D0 dump ?????  //   ????????CaiHongDiag.pdb???????????????????????????????
  //   ????????????????????????????  //   { "ITS @0x17140000",                     0x17140000, 0x100,   "dt-live" },
  //   // SMMUv500??tage1a ?3.1??  //   { "apps-smmu @0x15000000",               0x15000000, 0x100,   "dt-live" },
  //   { "apps-smmu TCU @0x151FE000",           0x151FE000, 0x40,    "dt-live" },
  //   { "kgsl-smmu @0x3DA0000",                0x03DA0000, 0x100,   "dt-live" },
  //   { "ubwcp-smmu @0x179A0000",              0x179A0000, 0x100,   "dt-live" },
  //   // TLMM??vidence/74 raw??????????????????????????????????????  //   { "TLMM @0x0F000000 (raw 0x400)",        0x0F000000, 0x400,   "dt-live(per-pin offsets uefi-gate)" },
  //   // PCIe0 ???????????tage1a ?8??CAM ????????  //   { "PCIe0 parf @0x01C00000",              0x01C00000, 0x100,   "dt-live" },
  //   { "PCIe0 phy @0x01C06000",               0x01C06000, 0x100,   "dt-live" },
  //   { "PCIe0 pcie_sm @0x01D07000",           0x01D07000, 0x100,   "dt-live(cmdline pci-msm-drv.pcie_sm_regs)" },
  { "ITS/SMMU/TLMM/PCIe-ctrl DEFERRED (ECAM restored iter3.8)", 0, 0, "iter3.8-deferred" },
};

// ??????ABL/????????? splash/??????????????????????????// ??? 3.6??????????????????N ???????t-live ?????DXE ??????
// ITS ???????????????????????STATIC CONST REG_WINDOW mPeriphWindows[] = {
  // // MDSS/DSI??tage1a ?4.2??isplay ????????  // { "MDP @0x0AE00000",                     0x0AE00000, 0x200,   "dt-live" },
  // { "MDSS VBIF @0x0AEB0000",               0x0AEB0000, 0x100,   "dt-live" },
  // { "MDSS regdma @0x0AF80000",             0x0AF80000, 0x100,   "dt-live" },
  // { "IPCC @0x04000000",                    0x04000000, 0x100,   "dt-live(mdss reg-names ipcc_reg)" },
  // { "DSI ctrl0 @0x0AE94000",               0x0AE94000, 0x200,   "dt-live" },
  // { "DSI ctrl1 @0x0AE96000",               0x0AE96000, 0x200,   "dt-live" },
  // { "DSI phy0 @0x0AE95500",                0x0AE95500, 0x100,   "dt-live" },
  // { "DSI phy0 aux @0x0AE94200",            0x0AE94200, 0xA0,    "dt-live(phy reg-names second window)" },
  // { "DSI phy1 @0x0AE97500",                0x0AE97500, 0x100,   "dt-live" },
  // { "DSI phy1 aux @0x0AE96200",            0x0AE96200, 0xA0,    "dt-live(phy reg-names second window)" },
  // // USB??SUSB/dwc3 ??? 0xa600000??t-live??  // { "SSUSB/dwc3 @0x0A600000",              0x0A600000, 0x100,   "dt-live" },
  // // UFS??t-live??vidence/74??  // { "UFS @0x01D84000",                     0x01D84000, 0x100,   "dt-live" },
  // // SPMI arb??t-live??  // { "SPMI arb @0x0C42D000",                0x0C42D000, 0x100,   "dt-live" },
  // // UART????????2026-12-19??T=ttyHS0=SE2/0x898000??ogo=ttyHS5=SE1/0xa9c000??????=ttyMSM0=0x89c000??  // { "GENI SE2 @0x008C0000",                0x008C0000, 0x100,   "dt-live+live-fdt(BT UART ttyHS0)" },
  // { "QUP UART SE2 @0x00898000 (BT)",       0x00898000, 0x100,   "live(BT ttyHS0; BT HAL fd 11 -> /dev/ttyHS0)" },
  // { "QUP UART SE2 @0x0089C000 (console)",  0x0089C000, 0x100,   "live(qcom,geni-debug-uart; stdout-path ttyMSM0 115200n8)" },
  // { "GENI SE1 @0x00AC0000 (pogo)",         0x00AC0000, 0x100,   "dt-live+live-fdt(pogo keyboard ttyHS5)" },
  // { "QUP UART SE1 @0x00A9C000 (pogo)",     0x00A9C000, 0x100,   "live(pogo ttyHS5; also PCIe parf-debug-reg consumer)" },
  { "PERIPH WINDOWS DEFERRED (pending live decode verify)", 0, 0, "iter3.6-deferred" },
};

// [5d] UFS HC ?????ter3.30???sticky ????????bootmgr Check Condition ?????STATIC CONST REG_WINDOW mUfsHcWindow = {
  "UFS HC @0x01D84000", 0x01D84000, 0x100,
  "dt-live + DXE live (CaiHongUfsHc/UfsPassThruDxe active)"
};

STATIC UINT8  *mLogCursor;
STATIC UINT8  *mLogEnd;
STATIC UINTN   mLogTotal;
STATIC UINTN   mLine;
STATIC EFI_EVENT mEodEvent;
STATIC EFI_EVENT mRtbEvent;
STATIC EFI_EVENT mTimerEvent;
STATIC BOOLEAN   mFlushing;
STATIC UINTN     ExportBase;    // iter3.30 ???????????ee/???/????????
//
// 32 ?????????????????? Print ??%x ????????ARCH64 ??%x ??UINTN????//
STATIC
VOID
FmtHex32 (OUT CHAR16 *Out, IN UINT32 Value)
{
  CONST CHAR16 Hex[] = L"0123456789ABCDEF";
  UINTN i;
  Out[0] = L'0';
  Out[1] = L'x';
  for (i = 0; i < 8; i++) {
    Out[2 + i] = Hex[(Value >> ((7 - i) * 4)) & 0xF];
  }
  Out[10] = L'\0';
}

//
// 64 ??????????????ter3.16??ec ??????????????//
STATIC
VOID
FmtHex64 (OUT CHAR16 *Out, IN UINT64 Value)
{
  CONST CHAR16 Hex[] = L"0123456789ABCDEF";
  UINTN i;
  Out[0] = L'0';
  Out[1] = L'x';
  for (i = 0; i < 16; i++) {
    Out[2 + i] = Hex[(Value >> ((15 - i) * 4)) & 0xF];
  }
  Out[18] = L'\0';
}

STATIC
UINT32
Rd32 (IN UINTN Addr)
{
  return *(volatile UINT32 *)Addr;
}

//
// ????????????ASCII ?????//
STATIC
VOID
LogWrite (IN CONST VOID *Buf, IN UINTN Len)
{
  if (mLogCursor == NULL || mLogCursor + Len > mLogEnd) {
    return;
  }
  CopyMem(mLogCursor, Buf, Len);
  mLogCursor += Len;
  mLogTotal += Len;
}

STATIC
VOID
LogAscii (IN CONST CHAR8 *Str)
{
  LogWrite(Str, AsciiStrLen(Str));
}

STATIC
VOID
LogHex32 (IN UINT32 Value)
{
  CHAR8  Buf[12];
  CONST CHAR8 Hex[] = "0123456789ABCDEF";
  UINTN i;
  Buf[0] = '0'; Buf[1] = 'x';
  for (i = 0; i < 8; i++) {
    Buf[2 + i] = (CHAR8)Hex[(Value >> ((7 - i) * 4)) & 0xF];
  }
  Buf[10] = '\n';
  Buf[11] = '\0';
  LogWrite(Buf, 11);
}

//
// ????????? 34 ??? 1.6 ?????????????????????//
STATIC
VOID
PageMaybe (VOID)
{
  if (mLine < 34) {
    return;
  }
  mLine = 0;
  gBS->Stall(1600000);
  if (gST->ConOut != NULL) {
    gST->ConOut->ClearScreen(gST->ConOut);
  }
}

STATIC
VOID
Line (IN CONST CHAR16 *Text)
{
  if (gST->ConOut != NULL) {
    // OutputString ??String ?????const??EFI PI ????????????????    gST->ConOut->OutputString(gST->ConOut, (CHAR16 *)Text);
  }
  mLine++;
}

STATIC
VOID
Banner (IN CONST CHAR8 *Title)
{
  CHAR16 W[96];
  UINTN  i;
  W[0] = L'\0';
  StrCatS(W, sizeof(W) / sizeof(W[0]), L"=== ");
  for (i = 0; Title[i] != '\0' && i < 80; i++) {
    W[4 + i] = (CHAR16)Title[i];
  }
  W[4 + i] = L'\0';
  StrCatS(W, sizeof(W) / sizeof(W[0]), L" ===\n");
  Line(W);
  LogAscii("=== ");
  LogAscii(Title);
  LogAscii(" ===\n");
}

//
// iter3.31??????????????????????????????????????????????
//   ???????????????run#65 ???????????????????????//
STATIC
VOID
ShotTag (IN CONST CHAR8 *Tag)
{
  CHAR16 W[96];
  UINTN  i;
  W[0] = L'\0';
  StrCatS(W, sizeof(W) / sizeof(W[0]), L"---------- PHOTO: ");
  for (i = 0; Tag[i] != '\0' && i < 56; i++) {
    W[18 + i] = (CHAR16)Tag[i];
  }
  W[18 + i] = L'\0';
  StrCatS(W, sizeof(W) / sizeof(W[0]), L" ----------\n");
  Line(W);
  LogAscii("---- PHOTO: ");
  LogAscii(Tag);
  LogAscii(" ----\n");
}

//
// ????????????????????? 16 ??32 ????? ???????????512 ?????//
STATIC
VOID
DumpWindow (IN CONST REG_WINDOW *W)
{
  CHAR16 Addr[16];
  CHAR16 Val[16];
  CHAR16 Txt[96];
  UINT32 i;
  UINT32 Words = W->Len / 4;
  if (Words > 512) Words = 512;

  Banner(W->Name);
  LogAscii("evidence: ");
  LogAscii(W->Evidence);
  LogAscii("\n");
  for (i = 0; i < Words; i++) {
    UINT32 v = Rd32((UINTN)W->Base + i * 4);
    LogHex32(v);
    if (i < 16) {
      if ((i % 4) == 0) {
        FmtHex32(Addr, W->Base + i * 4);
        Txt[0] = L'\0';
        StrCatS(Txt, sizeof(Txt) / sizeof(Txt[0]), Addr);
        StrCatS(Txt, sizeof(Txt) / sizeof(Txt[0]), L":");
        Line(Txt);
      }
      FmtHex32(Val, v);
      Txt[0] = L'\0';
      StrCatS(Txt, sizeof(Txt) / sizeof(Txt[0]), L" ");
      StrCatS(Txt, sizeof(Txt) / sizeof(Txt[0]), Val);
      Line(Txt);
      if ((i % 4) == 3) {
        Line(L"\n");
      }
    }
  }
  LogAscii("\n");
  Line(L"\n");
  PageMaybe();
}

//
// PCIe ECAM ?????cieEnumerate?????????3.12 ????????????run#30 ???
//   halt??CAM+0x8 ???????????????????????????????????Werror
//   ?????????????????????????? git ??? 379610d?????2 PCIe
//   bring-up / XPU-SMMU ?????????????????//
//
// ??????????????emoryMapLib ???????? + ??? Display_Reserved/UEFI_Log????//
STATIC
CONST EFI_MEMORY_REGION_DESCRIPTOR *
FindRegion (IN CONST CHAR8 *Name)
{
  EFI_MEMORY_REGION_DESCRIPTOR *Desc;
  UINT8 Count, i;
  GetMemoryMap(&Desc, &Count);
  for (i = 0; i < Count; i++) {
    if (AsciiStriCmp(Desc[i].Name, Name) == 0) {
      return &Desc[i];
    }
  }
  return NULL;
}

//
// XSDT/RSDT ????????????iter3.21?????3c ??EndOfDxe ??????????// run#47 ????????3c ???????????cpiPlatform ????????? ABSENT ??// ?????cpiPlatform "start failed: 00000001" = EFI_REQUEST_UNLOAD_IMAGE
// ??iMultiPhase.h DXE_ERROR(1)??cpiPlatform.c L251 ??????????????
// DxeCore ???????????ndOfDxe ??????????????????????//
STATIC
VOID
ReportAcpiConfigTable (IN CONST CHAR16 *Tag)
{
  CHAR16  Tmp[96];
  CHAR16  Hex[24];
  VOID    *Cfg = NULL;
  EFI_ACPI_3_0_ROOT_SYSTEM_DESCRIPTION_POINTER  *Rsdp;
  EFI_ACPI_DESCRIPTION_HEADER  *Sdt;
  EFI_STATUS CSt;
  UINTN i, j, Entries;
  BOOLEAN IsXsdt;

  // run#52 root cause: mu_basecore AcpiTableProtocol.c L168/L175 publish
  // CONFIG TABLE entries as RSDP pointers (gEfiAcpi10TableGuid->Rsdp1,
  // gEfiAcpiTableGuid->Rsdp3) and Guid/Acpi.h aliases EFI_ACPI_20_TABLE_GUID
  // to EFI_ACPI_TABLE_GUID -- the entry is never a bare XSDT. Walking the
  // RSDP as XSDT read " PTR " bytes 4-7 as Length -> garbage pointers ->
  // Translation Fault deref at [3c@EoD]. shortcut: entries trusted after the
  // SDT signature/length gate; add memory-map containment only if a real
  // corrupt XSDT ever shows up.
  CSt = EfiGetSystemConfigurationTable(&gEfiAcpi20TableGuid, &Cfg);
  if (EFI_ERROR(CSt) || (Cfg == NULL)) {
    Cfg = NULL;
    CSt = EfiGetSystemConfigurationTable(&gEfiAcpi10TableGuid, &Cfg);
  }
  if (EFI_ERROR(CSt) || (Cfg == NULL)) {
    Line(L"  RSDP: ABSENT (tables not installed at this time)\n");
    LogAscii("RSDP ABSENT\n");
    return;
  }

  Rsdp = (EFI_ACPI_3_0_ROOT_SYSTEM_DESCRIPTION_POINTER *)Cfg;
  Sdt = NULL;
  IsXsdt = FALSE;
  if (Rsdp->Signature == SIGNATURE_64('R','S','D',' ','P','T','R',' ')) {
    if ((Rsdp->Revision >= 2) && (Rsdp->XsdtAddress != 0)) {
      Sdt = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)Rsdp->XsdtAddress;
      IsXsdt = TRUE;
    } else if (Rsdp->RsdtAddress != 0) {
      Sdt = (EFI_ACPI_DESCRIPTION_HEADER *)(UINTN)Rsdp->RsdtAddress;
    }
  } else if (CompareMem(Cfg, "XSDT", 4) == 0) {
    Sdt = (EFI_ACPI_DESCRIPTION_HEADER *)Cfg;
    IsXsdt = TRUE;
  } else {
    Line(L"  ACPI config entry: unrecognized (not RSDP/XSDT)\n");
    LogAscii("ACPI entry unrecognized\n");
    return;
  }

  if ((Sdt == NULL) ||
      (Sdt->Length < sizeof(EFI_ACPI_DESCRIPTION_HEADER)) ||
      (Sdt->Length > 0x1000) ||
      (Sdt->Signature != (IsXsdt ? SIGNATURE_32('X','S','D','T') : SIGNATURE_32('R','S','D','T')))) {
    Line(L"  XSDT/RSDT invalid (signature or length check failed)\n");
    LogAscii("SDT invalid\n");
    return;
  }

  Entries = (Sdt->Length - sizeof(EFI_ACPI_DESCRIPTION_HEADER)) / (IsXsdt ? 8 : 4);
  Tmp[0] = L'\0';
  StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Tag);
  StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), IsXsdt ? L" XSDT PRESENT entries=" : L" RSDT PRESENT entries=");
  FmtHex32(Hex, (UINT32)Entries);
  StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
  StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" (via RSDP)\n");
  Line(Tmp);
  LogAscii(IsXsdt ? "XSDT PRESENT entries=" : "RSDT PRESENT entries=");
  LogHex32((UINT32)Entries);
  for (i = 0; i < Entries && i < 16; i++) {
    UINTN Ptr;
    CHAR8 *Sig;
    CHAR8 SigZ[5];
    if (IsXsdt) {
      Ptr = (UINTN)(*(volatile UINT64 *)((UINT8 *)Sdt + sizeof(EFI_ACPI_DESCRIPTION_HEADER) + (i * 8)));
    } else {
      Ptr = (UINTN)(*(volatile UINT32 *)((UINT8 *)Sdt + sizeof(EFI_ACPI_DESCRIPTION_HEADER) + (i * 4)));
    }
    if ((Ptr == 0) || ((Ptr & 3) != 0)) { continue; }
    Sig = (CHAR8 *)Ptr;
    for (j = 0; j < 4; j++) {
      SigZ[j] = (Sig[j] >= 0x20 && Sig[j] < 0x7F) ? Sig[j] : '?';
    }
    SigZ[4] = '\0';
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"    [");
    FmtHex32(Hex, (UINT32)i);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex + 8);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"] ");
    for (j = 0; j < 4; j++) {
      Tmp[StrLen(Tmp)] = (CHAR16)SigZ[j];
      Tmp[StrLen(Tmp) + 1] = L'\0';
    }
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
    Line(Tmp);
    LogAscii("  entry ");
    LogAscii(SigZ);
    LogAscii("\n");
  }
}

//
// [3d] Windows ???????????un#53 BSOD 0xc0000017 ?????????AG ??????
// ?????????MAT/SMBIOS/ACPI ????? ??? RAM ??? + ??????????// ??? ISO ??boot.sdi/BCD ?????????????????SHA256 ?????????YDJ ???
// ?????????ramdisk ????????????????????AT ?????u ????????// 64K ????????emoryAttributesTable.c L613-631??????????????//
STATIC
VOID
ReportMemoryView (IN CONST CHAR16 *Tag)
{
  STATIC UINT8  mMemMapBuf[0x10000];   // 64KB ????????iter3.35?????????
  CHAR16  Tmp[96];
  CHAR16  Hex[24];
  UINTN   i, k;
  EFI_MEMORY_DESCRIPTOR *Walk;
  UINTN   Size = 0, Key = 0, DescSize = 0, Count;
  UINT32  Handle = 0;
  UINTN   Conv = 0, Bs = 0, Rt = 0, MaxFree = 0;
  BOOLEAN Mat = FALSE;

  Tmp[0] = L'\0';
  StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Tag);
  StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" CONFIG TABLES: ");
  FmtHex32(Hex, (UINT32)gST->NumberOfTableEntries);
  StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
  StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" entries\n");
  Line(Tmp);
  LogAscii("cfg tables=");
  LogHex32((UINT32)gST->NumberOfTableEntries);
  for (i = 0; i < gST->NumberOfTableEntries && i < 32; i++) {
    UINT32 D1 = gST->ConfigurationTable[i].VendorGuid.Data1;
    CONST CHAR8 *Name = "other";
    if (D1 == 0xDCFA911DU) { Name = "MAT"; Mat = TRUE; }
    else if (D1 == 0x8868E871U) { Name = "ACPI20"; }
    else if (D1 == 0xEB9D2D30U) { Name = "ACPI10"; }
    else if (D1 == 0xEB9D2D31U) { Name = "SMBIOS"; }
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  [");
    FmtHex32(Hex, (UINT32)i);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex + 8);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"] ");
    FmtHex32(Hex, D1);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" ");
    for (k = 0; Name[k] != '\0'; k++) {
      Tmp[StrLen(Tmp)] = (CHAR16)Name[k];
      Tmp[StrLen(Tmp) + 1] = L'\0';
    }
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
    Line(Tmp);
    LogAscii("  cfg ");
    LogAscii(Name);
    LogAscii("\n");
  }
  ShotTag("[3c] MAT state");
  Line(Mat ? L"  MAT: PRESENT\n" : L"  MAT: ABSENT (Win 24H2+ bootmgr/winload needs it!)\n");
  LogAscii(Mat ? "MAT PRESENT\n" : "MAT ABSENT\n");

  // iter3.35 ???????????NULL ??? + AllocatePool ??????????BUFFER_TOO_SMALL
  //   ??????????????????????????Count/DescSize ????????????run#65/70
  //   ??? conv/maxfree=3MB ??[3e]??56MB+476MB T=7??????????64KB ???????  //   ????????ootmgr ???????????? ? 40B ??8KB???????????? top-5 ???
  //   ??????+MB???????? [3e] ?????????0xc0000017 ??????????????????  Size = sizeof (mMemMapBuf);
  if (!EFI_ERROR (gBS->GetMemoryMap (&Size, (EFI_MEMORY_DESCRIPTOR *)mMemMapBuf,
                                     &Key, &DescSize, &Handle)) && (DescSize != 0)) {
    UINTN TopPg[5] = { 0, 0, 0, 0, 0 };
    UINT64 TopAd[5] = { 0, 0, 0, 0, 0 };
    Count = Size / DescSize;
    Walk  = (EFI_MEMORY_DESCRIPTOR *)mMemMapBuf;
    for (i = 0; i < Count; i++) {
      // Mu ???????????? case ?????un#55 ????????== ?????2b] ???????      UINTN Pages = (UINTN)Walk->NumberOfPages;
      if (Walk->Type == EfiConventionalMemory) {
        UINTN  n;
        UINT64 Pa = Walk->PhysicalStart;
        Conv += Pages;
        if (Pages > MaxFree) { MaxFree = Pages; }
        // top-5 descending insertion??????????????        for (n = 0; n < 5; n++) {
          if (Pages > TopPg[n]) {
            UINTN  t = TopPg[n];
            UINT64 a = TopAd[n];
            TopPg[n] = Pages;
            TopAd[n] = Pa;
            Pages = t;
            Pa    = a;
          }
        }
      } else if ((Walk->Type == EfiLoaderCode) || (Walk->Type == EfiLoaderData) ||
                 (Walk->Type == EfiBootServicesCode) || (Walk->Type == EfiBootServicesData)) {
        Bs += Pages;
      } else if ((Walk->Type == EfiRuntimeServicesCode) || (Walk->Type == EfiRuntimeServicesData)) {
        Rt += Pages;
      }
      Walk = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)Walk + DescSize);
    }
    ShotTag("[3d] RAM conv/maxfree");
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  RAM conv=");
    FmtHex32(Hex, (UINT32)(Conv / 256));
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"MB bs=");
    FmtHex32(Hex, (UINT32)(Bs / 256));
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"MB rt=");
    FmtHex32(Hex, (UINT32)(Rt / 256));
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"MB maxfree=");
    FmtHex32(Hex, (UINT32)(MaxFree / 256));
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"MB\n");
    Line(Tmp);
    LogAscii("  RAM conv="); LogHex32((UINT32)(Conv / 256));
    LogAscii(" bs=");        LogHex32((UINT32)(Bs / 256));
    LogAscii(" rt=");        LogHex32((UINT32)(Rt / 256));
    LogAscii(" maxfree=");   LogHex32((UINT32)(MaxFree / 256));
    LogAscii("\n");
    {
      CHAR16 Hex64[24];
      UINTN  n;
      for (n = 0; n < 5; n++) {
        if (TopPg[n] == 0) { break; }
        Tmp[0] = L'\0';
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  free#");
        Tmp[StrLen(Tmp)] = (CHAR16)('1' + n);
        Tmp[StrLen(Tmp) + 1] = L'\0';
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" A=");
        FmtHex64(Hex64, TopAd[n]);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex64);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" L=");
        FmtHex32(Hex, (UINT32)(TopPg[n] / 256));
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"MB\n");
        Line(Tmp);
        LogAscii("  free A="); LogHex32((UINT32)TopAd[n]);
        LogAscii(" L="); LogHex32((UINT32)(TopPg[n] / 256)); LogAscii("\n");
      }
    }
  }
}

//
// iter3.30????????tee ??ESP??iulia LogToFileDxe ????????????????//   CHDD ????????????????????????????caihong-log.txt?????????
//   ?????????????? bootmgr ???????????????????????flush ?????//   ??????2s ??????BDS ????????????+ EoD + RTB + EBS + ????????//   ?????? EodAcpiCheck/RtbMatCheck ?????un#63 ?????????????????//   C99 ????????????????//
STATIC
EFI_STATUS
FindEspVolume (OUT EFI_FILE_PROTOCOL **Root)
{
  EFI_STATUS                        Status;
  UINTN                             HandleCount, i, m;
  EFI_HANDLE                        *Handles = NULL;
  EFI_SIMPLE_FILE_SYSTEM_PROTOCOL   *Fs;
  EFI_FILE_PROTOCOL                 *RootDir, *File;
  CONST CHAR16                      *Markers[2] = {
    L"\\EFI\\BOOT\\BOOTAA64.EFI",
    L"\\EFI\\Microsoft\\Boot\\BCD"
  };

  *Root = NULL;
  Status = gBS->LocateHandleBuffer (ByProtocol, &gEfiSimpleFileSystemProtocolGuid,
                                    NULL, &HandleCount, &Handles);
  if (EFI_ERROR (Status)) { return Status; }

  for (i = 0; i < HandleCount; i++) {
    if (EFI_ERROR (gBS->HandleProtocol (Handles[i], &gEfiSimpleFileSystemProtocolGuid,
                                        (VOID **)&Fs))) {
      continue;
    }
    Status = Fs->OpenVolume (Fs, &RootDir);
    if (EFI_ERROR (Status)) { continue; }
    for (m = 0; m < 2; m++) {
      Status = RootDir->Open (RootDir, &File, (CHAR16 *)Markers[m], EFI_FILE_MODE_READ, 0);
      if (!EFI_ERROR (Status)) {
        File->Close (File);
        *Root = RootDir;
        gBS->FreePool (Handles);
        return EFI_SUCCESS;
      }
    }
    RootDir->Close (RootDir);
  }
  gBS->FreePool (Handles);
  return EFI_NOT_FOUND;
}

STATIC
VOID
FlushLogToFile (VOID)
{
  EFI_STATUS         Status;
  EFI_FILE_PROTOCOL  *Root, *File;
  UINTN              Length;

  if (mFlushing || ExportBase == 0 || mLogCursor == NULL || mLogTotal == 0) {
    return;
  }
  mFlushing = TRUE;
  Status = FindEspVolume (&Root);
  if (!EFI_ERROR (Status)) {
    Status = Root->Open (Root, &File, L"\\caihong-log.txt",
                         EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE | EFI_FILE_MODE_CREATE, 0);
    if (!EFI_ERROR (Status)) {
      File->SetPosition (File, 0);
      Length = mLogTotal;
      Status = File->Write (File, &Length, (VOID *)(UINTN)ExportBase);
      File->Flush (File);
      File->Close (File);
      LogAscii("log tee: flushed to ESP \\caihong-log.txt\n");
    }
    Root->Close (Root);
  }
  mFlushing = FALSE;
}

STATIC
VOID
EFIAPI
OnTimerFlush (IN EFI_EVENT Event, IN VOID *Context)
{
  (VOID)Event; (VOID)Context;
  FlushLogToFile ();
}

STATIC
VOID
EFIAPI
EodAcpiCheck (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  (VOID)Event; (VOID)Context;
  Line(L"\n== EndOfDxe ACPI re-check (post-dispatch ground truth) ==\n");
  LogAscii("== EoD ACPI recheck ==\n");
  ReportAcpiConfigTable(L"[3c@EoD]");
  ReportMemoryView(L"[3d@EoD]");
  FlushLogToFile ();
}

//
// ReadyToBoot ?????u ??? MAT ?????????CoreInitializeMemoryAttributesTable
// ????????RTB ?????????????MAT ?????????????MAX_ADDRESS ??????
// ??emoryAttributesTable.c L134 ?????????????????????????????// ????????indows ??????MAT ?????//
STATIC
VOID
EFIAPI
RtbMatCheck (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  UINTN i;
  (VOID)Event; (VOID)Context;
  Line(L"\n== ReadyToBoot: MAT final state ==\n");
  LogAscii("== RTB MAT final ==\n");
  ReportMemoryView(L"[3d@RTB]");
  for (i = 0; i < gST->NumberOfTableEntries; i++) {
    if ((gST->ConfigurationTable[i].VendorGuid.Data1 == 0xDCFA911DU) &&
        (gST->ConfigurationTable[i].VendorTable == (VOID *)(UINTN)MAX_ADDRESS)) {
      Line(L"  MAT placeholder=MAX_ADDRESS -> removing\n");
      LogAscii("MAT placeholder removed\n");
      (VOID)gBS->InstallConfigurationTable(&gEfiMemoryAttributesTableGuid, NULL);
      break;
    }
  }
  FlushLogToFile ();
}

EFI_STATUS
EFIAPI
CaiHongDiagEntry (IN EFI_HANDLE ImageHandle, IN EFI_SYSTEM_TABLE *SystemTable)
{
  EFI_STATUS                           Status;
  EFI_GRAPHICS_OUTPUT_PROTOCOL         *Gop;
  CONST EFI_MEMORY_REGION_DESCRIPTOR   *Disp;
  CONST EFI_MEMORY_REGION_DESCRIPTOR   *LogReg;
  EFI_MEMORY_REGION_DESCRIPTOR         *Desc;
  EFI_CONFIGURATION_ENTRY_DESCRIPTOR   *Cfg;
  UINT8                                Count, CfgCount, i;
  UINTN                                j;
  CHAR16                               Tmp[96];
  CHAR16                               Hex[24];

  (VOID)ImageHandle;
  (VOID)SystemTable;

  DEBUG_CODE_BEGIN();
  DEBUG((DEBUG_INFO, "CaiHongDiag %a entry\n", DIAG_VERSION));
  DEBUG_CODE_END();

  // ---------- 1. ??? + GOP ????????????????? ----------
  Banner("CaiHongDiag " DIAG_VERSION " (Mu-Silicium 3aa95a7)");
  Line(L"[1] DISPLAY / GOP SELF-CHECK\n");
  LogAscii("[1] DISPLAY / GOP SELF-CHECK\n");

  Status = gBS->LocateProtocol(&gEfiGraphicsOutputProtocolGuid, NULL, (VOID **)&Gop);
  if (!EFI_ERROR(Status) && Gop != NULL && Gop->Mode != NULL) {
    EFI_GRAPHICS_OUTPUT_MODE_INFORMATION *Info = Gop->Mode->Info;
    Line(L"  GOP: ALIVE\n");
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  mode: ");
    FmtHex32(Hex, Info->HorizontalResolution);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"x");
    FmtHex32(Hex, Info->VerticalResolution);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  stride=");
    FmtHex32(Hex, Info->PixelsPerScanLine);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
    Line(Tmp);
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  framebuffer base: ");
    FmtHex32(Hex, (UINT32)(UINTN)Gop->Mode->FrameBufferBase);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  size: ");
    FmtHex32(Hex, (UINT32)Gop->Mode->FrameBufferSize);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
    Line(Tmp);
    LogAscii("GOP ALIVE fb=");
    LogHex32((UINT32)(UINTN)Gop->Mode->FrameBufferBase);
  } else {
    Line(L"  GOP: NOT AVAILABLE (SimpleFbDxe/Display_Reserved chain broken)\n");
    LogAscii("GOP NOT AVAILABLE\n");
  }

  // ????????Display_Reserved ????????  Disp = FindRegion("Display_Reserved");
  if (Disp != NULL) {
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  MemoryMap Display_Reserved: ");
    FmtHex32(Hex, (UINT32)Disp->Address);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"/");
    FmtHex32(Hex, (UINT32)Disp->Length);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
    Line(Tmp);
    if (Gop != NULL && Gop->Mode != NULL &&
        (UINT32)(UINTN)Gop->Mode->FrameBufferBase == (UINT32)Disp->Address) {
      Line(L"  GOP framebuffer == Display_Reserved base: MATCH (splash region reused)\n");
    } else {
      Line(L"  GOP framebuffer != Display_Reserved base: MISMATCH (check SimpleFbDxe)\n");
    }
  } else {
    Line(L"  MemoryMap Display_Reserved: NOT FOUND (MemoryMapLib data error)\n");
  }
  Line(L"  expected (dt-live): 0xD5100000/0x02B00000; panel native 2120x3000 portrait\n");
  Line(L"  PCD FrameBuffer 3000x2120 (landscape presentation); cmdline vfb 640x400\n\n");
  PageMaybe();

  // ---------- 2. ????????????MemoryMapLib ??????????----------
  Banner("MEMORY MAP (our MemoryMapLib, runtime self-check)");
  Line(L"[2] MEMORY MAP TABLE\n");
  LogAscii("[2] MEMORY MAP TABLE\n");
  GetMemoryMap(&Desc, &Count);
  for (i = 0; i < Count; i++) {
    Tmp[0] = L'\0';
    for (j = 0; Desc[i].Name[j] != '\0' && j < 20; j++) {
      Tmp[j] = (CHAR16)Desc[i].Name[j];
    }
    while (j < 22) { Tmp[j] = L' '; j++; }
    Tmp[j++] = L' ';
    Tmp[j] = L'\0';
    FmtHex32(Hex, (UINT32)Desc[i].Address);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"/");
    FmtHex32(Hex, (UINT32)Desc[i].Length);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  hob=");
    FmtHex32(Hex, (UINT32)Desc[i].HobOption);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
    Line(Tmp);
    LogAscii("MEM ");
    LogAscii(Desc[i].Name);
    LogAscii(" ");
    LogHex32((UINT32)Desc[i].Address);
    LogHex32((UINT32)Desc[i].Length);
  }
  Line(L"\n");
  PageMaybe();

  // ---------- 2b. Sec ABL ????????+ x0 ???????????3.16??un#41 ?????----------
  //   run#41 ?????0=0xB5840000 x1=0x70 x2=0x7FFFFFFFFFFFFF saved=0x0????0 ??  //   ???????????ad2-os ??x0=FDT ????????ABL ?????????????????  //   ?????Sec ??? HOB?????????????????x0 ???????????64KB ???
  //   ??FDT ?????xD00DFEED??E?????????ABL ?????? FDT ??????????  //   ?????0 ??????????????????????????????????  {
    STATIC CONST EFI_GUID  mAblRegsGuid = {
      0x4d9b7e52, 0x8a31, 0x4f6c, { 0x9d, 0x2e, 0x5b, 0xc8, 0xa4, 0x17, 0x6f, 0x39 }
    };
    EFI_HOB_GUID_TYPE      *GuidHob;
    UINT64                 *Regs;
    EFI_MEMORY_DESCRIPTOR  *Map;
    EFI_MEMORY_DESCRIPTOR  *Walk;
    UINTN                  MapSize;
    UINTN                  MapKey;
    UINTN                  DescSize;
    UINT32                 MapHandle;
    UINT32                 Left;
    UINTN                  Window;
    UINT8                  *Win;
    UINTN                  Hit;

    Line(L"[2b] Sec ABL regs (iter3.18)\n");
    LogAscii("[2b] ABL regs\n");
    GuidHob = GetFirstGuidHob(&mAblRegsGuid);
    if ((GuidHob == NULL) ||
        (GuidHob->Header.HobLength < (sizeof(EFI_HOB_GUID_TYPE) + (5 * sizeof(UINT64))))) {
      Line(L"  abl-regs HOB: ABSENT\n");
      LogAscii("abl-regs HOB ABSENT\n");
    } else {
      Regs = (UINT64 *)(GuidHob + 1);
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  x0=");
      FmtHex64(Hex, Regs[0]);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" x1=");
      FmtHex64(Hex, Regs[1]);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  x2=");
      FmtHex64(Hex, Regs[2]);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" saved=");
      FmtHex64(Hex, Regs[3]);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      LogAscii("abl-regs HOB PRESENT\n");

      // ????????????iter3.17????????x0 ????????????????????      // ?????un#43 ????????64KB ??????????0 ????????? ??      // dump skipped????????????MMIO/???/????????????????????      Map     = NULL;
      MapSize = 0;
      Win     = NULL;
      Window  = 0;
      (VOID)gBS->GetMemoryMap(&MapSize, Map, &MapKey, &DescSize, &MapHandle);
      if (!EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, MapSize + (4 * DescSize), (VOID **)&Map))) {
        MapSize += 4 * DescSize;
        if (!EFI_ERROR(gBS->GetMemoryMap(&MapSize, Map, &MapKey, &DescSize, &MapHandle))) {
          Walk = Map;
          for (Left = (UINT32)(MapSize / DescSize); Left > 0; Left--) {
            UINTN  DStart = (UINTN)Walk->PhysicalStart;
            UINTN  DEnd   = DStart + (UINTN)EFI_PAGES_TO_SIZE((UINTN)Walk->NumberOfPages);
            if ((DStart <= (UINTN)Regs[0]) && ((UINTN)Regs[0] < DEnd)) {
              Tmp[0] = L'\0';
              StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  desc type=");
              FmtHex32(Hex, (UINT32)Walk->Type);
              StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
              StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" win=");
              FmtHex64(Hex, (UINT64)(DEnd - (UINTN)Regs[0]));
              StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
              StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
              Line(Tmp);
              if ((Walk->Type != EfiMemoryMappedIO) &&
                  (Walk->Type != EfiReservedMemoryType) &&
                  (Walk->Type != EfiUnusableMemory)) {
                Window = DEnd - (UINTN)Regs[0];
                // iter3.28??4KB ????????saved=0x0 ???????????????
                // ~6-10 ?????ernel_Slot ????????????????????256B??                if (Window > 0x100ULL) {
                  Window = 0x100ULL;
                }
                Win = (UINT8 *)(UINTN)Regs[0];
              }
              break;
            }
            Walk = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)Walk + DescSize);
          }
        }
        gBS->FreePool(Map);
      }
      if ((Win == NULL) || (Window < 64)) {
        Line(L"  x0 desc unusable: x0 dump skipped\n");
        LogAscii("x0 unusable\n");
      } else {
        for (i = 0; (i * 16) + 16 <= Window; i++) {
          Tmp[0] = L'\0';
          FmtHex64(Hex, Regs[0] + (i * 16));
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L": ");
          for (j = 0; j < 4; j++) {
            FmtHex32(Hex, *(volatile UINT32 *)(Win + (i * 16) + (j * 4)));
            StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
            StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" ");
          }
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
          Line(Tmp);
        }
        Hit = MAX_UINTN;
        for (i = 0; (i + 8) <= Window; i += 4) {
          if (((((UINT32)Win[i] << 24) | ((UINT32)Win[i + 1] << 16) |
                ((UINT32)Win[i + 2] << 8) | (UINT32)Win[i + 3])) == 0xD00DFEEDU) {
            Hit = i;
            break;
          }
        }
        Tmp[0] = L'\0';
        if (Hit == MAX_UINTN) {
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  x0 win FDT magic: none\n");
          LogAscii("x0 win magic none\n");
        } else {
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  FDT magic at x0+");
          FmtHex32(Hex, (UINT32)Hit);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" size=");
          FmtHex32(Hex, (((UINT32)Win[Hit + 4] << 24) | ((UINT32)Win[Hit + 5] << 16) |
                         ((UINT32)Win[Hit + 6] << 8) | (UINT32)Win[Hit + 7]));
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
          LogAscii("x0 FDT magic FOUND\n");
        }
        Line(Tmp);
      }

      // iter3.17 ???????????un#44 ??? halt ???????????0x81C00000
      // ??? AOP ???XPU ??????=????????? FAR=0x81C00000/
      // ESR=0x96000010??C=CaiHongDiag+0x28E8??19=0x81C00000????      // XBL_DT ?????0x81A00000/0x40000 ?????? uefi-gate???????????
      // ???????????????????????0=FDT ????????0 ??????
      // ??xB5840000??xB584A000?????EfiReservedMemoryType??esc type=0????      // DT ????????Android ??/sys/firmware/fdt??131738B ????????      // ??? ?AA???????????????????????????    }
    PageMaybe();
  }

  // ---------- 3. ???????????----------
  Banner("CONFIGURATION MAP (our ConfigurationMapLib)");
  Line(L"[3] CONFIGURATION MAP TABLE\n");
  LogAscii("[3] CONFIGURATION MAP TABLE\n");
  GetConfigurationMap(&Cfg, &CfgCount);
  for (i = 0; i < CfgCount; i++) {
    Tmp[0] = L'\0';
    for (j = 0; Cfg[i].Name[j] != '\0' && j < 30; j++) {
      Tmp[j] = (CHAR16)Cfg[i].Name[j];
    }
    while (j < 32) { Tmp[j] = L' '; j++; }
    Tmp[j++] = L'=';
    Tmp[j++] = L' ';
    Tmp[j] = L'\0';
    FmtHex32(Hex, (UINT32)Cfg[i].Value);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
    Line(Tmp);
    LogAscii("CFG ");
    LogAscii(Cfg[i].Name);
    LogAscii(" ");
    LogHex32((UINT32)Cfg[i].Value);
  }
  Line(L"\n");
  PageMaybe();

  // ---------- 3b. ACPI ?????????????3.9??? 1 ???????????? ----------
  //   ?????ocateProtocol + LocateHandleBuffer ???????????????????  //   ?????ter3.9???ABSENT????cpiTableDxe/AcpiPlatformDxe/AML ?????staged
  //   ??caihong.fdf/caihong.dsc ???????????stage1c ?3.4 ????????  //   ??1 ???????????? PRESENT + handle ????????????????  {
    EFI_STATUS AcpiSt;
    VOID *AcpiTableIf = NULL;
    EFI_HANDLE *AcpiHandles = NULL;
    UINTN AcpiHandleCount = 0;
    AcpiSt = gBS->LocateProtocol(&gEfiAcpiTableProtocolGuid, NULL, &AcpiTableIf);
    if (EFI_ERROR(AcpiSt) || AcpiTableIf == NULL) {
      Line(L"  [3b] ACPI table protocol: ABSENT (batch-1 embedding pre-staged, content gated)\n");
      LogAscii("[3b] ACPI table protocol ABSENT (pre-stage gated)\n");
    } else {
      AcpiSt = gBS->LocateHandleBuffer(ByProtocol, &gEfiAcpiTableProtocolGuid, NULL, &AcpiHandleCount, &AcpiHandles);
      Line(L"  [3b] ACPI table protocol: PRESENT (batch-1 embedding path OK)\n");
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  [3b] protocol handles: ");
      FmtHex32(Hex, (UINT32)AcpiHandleCount);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" (expect 1)\n");
      Line(Tmp);
      LogAscii("[3b] ACPI table protocol PRESENT handles=");
      LogHex32((UINT32)AcpiHandleCount);
      LogAscii("\n");
      if (AcpiHandles != NULL) { gBS->FreePool(AcpiHandles); }
    }
    (VOID)AcpiSt;
  }

  // ---------- 3c. RSDP/XSDT ?????ter3.20/3.21??----------
  //   ?????? = ????????cpiPlatform ????????BSENT ????????  //   ????? EndOfDxe ?????????????????  ReportAcpiConfigTable(L"[3c]");
  ReportMemoryView(L"[3d]");

  // ---------- 3e. ????????????iter3.31??un#65 [3d] conv=3MB ?????----------
  //   ?????>=1MB ????????MMIO ??????????????16 ???Type ???????  //   ??? GetMemoryMap ????????2]???????????Conv ?????????????  {
    EFI_MEMORY_DESCRIPTOR *LiveMap = NULL, *Walk;
    UINTN   LiveSize = 0, LiveKey = 0, LiveDescSize = 0, LiveCount, k;
    UINT32  LiveHandle = 0, Shown = 0;
    CHAR16  Hex64[24];
    ShotTag("[3e] LIVE MAP");
    Line(L"[3e] LIVE MEMORY MAP (rows >= 1MB, up to 16)\n");
    LogAscii("[3e] live map\n");
    (VOID)gBS->GetMemoryMap(&LiveSize, NULL, &LiveKey, &LiveDescSize, &LiveHandle);
    if ((LiveSize != 0) && (LiveDescSize != 0) &&
        !EFI_ERROR(gBS->AllocatePool(EfiBootServicesData, LiveSize + (4 * LiveDescSize), (VOID **)&LiveMap))) {
      LiveSize += 4 * LiveDescSize;
      if (!EFI_ERROR(gBS->GetMemoryMap(&LiveSize, LiveMap, &LiveKey, &LiveDescSize, &LiveHandle))) {
        LiveCount = LiveSize / LiveDescSize;
        Tmp[0] = L'\0';
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  descriptors: ");
        FmtHex32(Hex, (UINT32)LiveCount);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
        Line(Tmp);
        LogAscii("  descriptors=");
        LogHex32((UINT32)LiveCount);
        LogAscii("\n");
        for (k = 0; k < LiveCount && Shown < 16; k++) {
          UINT64 RowLen;
          Walk = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)LiveMap + k * LiveDescSize);
          if (Walk->NumberOfPages < 0x100) { continue; }   // >= 1MB (256 pages)
          RowLen = Walk->NumberOfPages << 12;
          Tmp[0] = L'\0';
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  T=");
          FmtHex32(Hex, Walk->Type);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" A=");
          FmtHex64(Hex64, Walk->PhysicalStart);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex64);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" L=");
          FmtHex64(Hex64, RowLen);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex64);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
          Line(Tmp);
          LogAscii("  row T=");
          LogHex32(Walk->Type);
          LogAscii(" A=");
          LogHex32((UINT32)Walk->PhysicalStart);
          LogAscii("\n");
          Shown++;
        }
      }
      gBS->FreePool(LiveMap);
    }
    PageMaybe();
  }
  // mu_basecore UefiLib ??EfiCreateEventEx??u ????????????? CreateEventEx??  // gBS->CreateEventEx per UefiSpec.h: (Type, NotifyTpl, NotifyFunction, NotifyContext, EventGroup, Event) - 6 args, no event name.
  (VOID)gBS->CreateEventEx(EVT_NOTIFY_SIGNAL, TPL_CALLBACK,
                           EodAcpiCheck, NULL,
                           &gEfiEndOfDxeEventGroupGuid, &mEodEvent);
  (VOID)gBS->CreateEventEx(EVT_NOTIFY_SIGNAL, TPL_CALLBACK,
                           RtbMatCheck, NULL,
                           &gEfiEventReadyToBootGuid, &mRtbEvent);
  // iter3.30 ??? tee??s ???????????+ EBS ????????????  (VOID)gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK,
                          OnTimerFlush, NULL, &mTimerEvent);
  (VOID)gBS->SetTimer (mTimerEvent, TimerPeriodic, 20000000ULL);
  // EBS flush ?????u ?????UefiEventGroupLib ?????  // gEfiEventExitBootServicesGuid??un#64 ???????????RTB flush + 2s
  // ???????????????????TB??BS ????????????????????
  // ---------- 4. ????????----------
  Disp = FindRegion("Display_Reserved");
  LogReg = FindRegion("UEFI_Log");
  ExportBase = 0;
  mLogCursor = NULL;
  mLogEnd = NULL;
  mLogTotal = 0;
  if (Disp != NULL && Disp->Length >= EXPORT_FB_OFFSET + EXPORT_FB_LIMIT) {
    ExportBase = (UINTN)Disp->Address + EXPORT_FB_OFFSET;
    mLogCursor = (UINT8 *)ExportBase;
    mLogEnd = (UINT8 *)(ExportBase + EXPORT_FB_LIMIT);
    LogAscii("CHDD v1 caihong-diag raw register dump\n");
    LogAscii("FD base 0xA7100000 size 0x400000 (uefi-gate)\n");
  } else {
    Line(L"  !! export region unavailable (Display_Reserved missing/too small)\n");
  }

  // ---------- 5. ???????????? ----------
  Banner("SAFE REGISTER WINDOWS");
  Line(L"[4] SAFE REGISTER DUMPS (GICD/GICR rd0 verified; rd1 live-verified run#30; rest deferred)\n");
  LogAscii("[4] SAFE REGISTER DUMPS\n");
  for (i = 0; i < sizeof(mSafeWindows) / sizeof(mSafeWindows[0]); i++) {
    DumpWindow(&mSafeWindows[i]);
  }

  // ---------- 6. PCIe ECAM ??? ??????? 3.12 ???????????????????????---------
  //   run#30??c807ff??????bus0 dev0 fn0 ?????? +0x0/+0x4 ?????FF
  //   ???????????????RC ??17CB:0113 ??vid:did???+0x8 ????????????
  //   ?????ynchronous Exception at CaiHongDiag+0x2A0C??cieEnumerate ??  //   Rd32(Addr+0x08)???X8=X22=0x60300008?? ECAM ??? 0x60300000+0x8????  //   ??ITS??un#21??x1714000C????????T/????????? ??DXE ????????  //   ?????????CIe ECAM ??DXE ??? MMIO ??????????????8 ???????  //   ???N ?????????????????????PCIe ??? = ??? 2 bring-up ??  //   ??CPI MCFG + PCIe ???/XPU ????????? ITS/SMMU ???????  Banner("PCIe ECAM enumeration DEFERRED (run#30 live fault)");
  Line(L"[5] PCIe ECAM @0x60300000 DEFERRED - partial decode: +0x0 ok, +0x8 sync exception (X8=0x60300008)\n");
  LogAscii("[5] PCIe ECAM deferred (run#30 live fault ECAM+0x8)\n");
  {
    // [5b] UFS ???????????un#58 BSOD 0xc0000085+Check Condition ??????
    // UfsHci.h UFS_HC_CAP_OFFSET=0x00??s64=BIT24??u_basecore UfsPassThruHci.c
    // L1779/L1821??AP ??As64 ??????????????????bootmgr ??>4GB ???
    // ???????????????CHECK CONDITION??????????????DMA ???????    // ?????????UfsPassThruDxe ?????? MMIO ???????AT ?????????????    UINT32 UfsCap = Rd32 (0x01D84000);
    ShotTag("[5b] UFS As64 verdict");
    Line(L"[5b] UFS HC CAP @0x01D84000\n");
    LogAscii("[5b] UFS HC CAP\n");
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  CAP=");
    FmtHex32(Hex, UfsCap);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]),
            (UfsCap & BIT24) != 0 ? L"  As64=1 (>4GB DMA capable)\n" : L"  As64=0 (>4GB DMA FORBIDDEN!)\n");
    Line(Tmp);
    LogAscii((UfsCap & BIT24) != 0 ? "  As64=1\n" : "  As64=0 FORBIDDEN\n");
  }
  {
    // [5c] SMMU ????????Sec ????????ter3.30????    //   run#62 ?????XE ?????apps_smmu??x15000000??????????????    //   ??SR EC=0x25 ISS DFSC=0x10??AR=0x10500890??????ec ??? SMMU ???
    //   ??????DXE MMIO ???????? detach ???????????PlatformSecLib ??    //   Sec ??? CHDD ?????????magic "CHSM"???????????RAM ?????    //   pre/post validSMRs??2CR[0]????????????????FS(0x60)/MDP(0x1c00)
    //   ??? S2CR ?????????????>4GB DMA ??SMMU ?????    //   iter3.31??tash ??? UEFI_Log ??0x81CE4000+0x8000??un#65 ?????    //   ?????Display_Reserved ?????Sec ??ClearFrameBuffer ZeroMem ??    //   ?????????? "stash ABSENT"????hotTag ??????????????    //   iter3.33??tash v2??0xC0 ???SD/USB/CAM/X480 post S2CR +
    //   BYPASSED/KEPT ??????Sec ????????per-stream BYPASS????un#68/69
    //   ??? S2CR TYPE=1 ???bypass??1????????? 900E??ter3.34 ????
    //   detach ?????????????????? 0/0???????????    UINTN   Stash = (LogReg != NULL) ? (UINTN)LogReg->Address + 0x8000 : 0;
    UINT32 *St;
    ShotTag("[5c] SMMU Sec stash");
    Line(L"[5c] SMMU state (Sec stash @UEFI_Log+0x8000; DXE MMIO faults)\n");
    LogAscii("[5c] SMMU Sec stash\n");
    if (Stash != 0 && *(volatile UINT32 *)(UINTN)Stash == 0x4D534843ULL) {
      St = (UINT32 *)(UINTN)Stash;
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  ID0=");
      FmtHex32(Hex, St[2]);   StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" NumSmrg=");
      FmtHex32(Hex, St[5] & 0xFF); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" NumCB=");
      FmtHex32(Hex, St[3] & 0xFF); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      LogAscii("  ID0="); LogHex32(St[2]);
      LogAscii(" NumSmrg="); LogHex32(St[5] & 0xFF);
      LogAscii(" NumCB="); LogHex32(St[3] & 0xFF); LogAscii("\n");
      // pre: St[6]=valid St[7]=S2CR0 St[8]=UFS St[9]=MDP??ost: 26/27/28/29
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  PRE  validSMRs=");
      FmtHex32(Hex, St[6]);  StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" S2CR0=");
      FmtHex32(Hex, St[7]);  StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" UFS=");
      FmtHex32(Hex, St[8]);  StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" MDP=");
      FmtHex32(Hex, St[9]);  StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  POST validSMRs=");
      FmtHex32(Hex, St[26]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" S2CR0=");
      FmtHex32(Hex, St[27]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" UFS=");
      FmtHex32(Hex, St[28]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" MDP=");
      FmtHex32(Hex, St[29]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      LogAscii("  PRE valid="); LogHex32(St[6]);
      LogAscii(" S2CR0="); LogHex32(St[7]);
      LogAscii(" UFS="); LogHex32(St[8]);
      LogAscii(" MDP="); LogHex32(St[9]); LogAscii("\n");
      LogAscii("  POST valid="); LogHex32(St[26]);
      LogAscii(" S2CR0="); LogHex32(St[27]);
      LogAscii(" UFS="); LogHex32(St[28]);
      LogAscii(" MDP="); LogHex32(St[29]); LogAscii("\n");
      // S2CR ????????=S2 ??? 1=BYPASS 2=FAULT??xFFFFFFFF?????? SMR
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  S2CR type: 0=S2 1=BYPASS 2=FAULT; UFS/MDP=FFFFFFFF means no SMR\n");
      Line(Tmp);
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  PRE SIDs:");
      for (i = 0; i < 8; i++) {
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" ");
        FmtHex32(Hex, St[10 + i]);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex + 2);
      }
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      LogAscii("  PRE SIDs:");
      for (i = 0; i < 8; i++) { LogAscii(" "); LogHex32(St[10 + i]); }
      LogAscii("\n");
      // iter3.33 (BYPASS) failed 900E; iter3.34 reverted Sec to detach.
      // These v2 fields now show BYPASSED=0 KEPT=0 and SD/USB/CAM/X480 =
      // FFFFFFFF (SMRs invalidated by detach) - regression evidence that
      // the stash writer ran and the post state equals the run#67 survivor.
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  POST BYPASSED=");
      FmtHex32(Hex, St[52]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" KEPT=");
      FmtHex32(Hex, St[53]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" SD=");
      FmtHex32(Hex, St[48]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" USB=");
      FmtHex32(Hex, St[49]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" CAM=");
      FmtHex32(Hex, St[50]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" X480=");
      FmtHex32(Hex, St[51]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      LogAscii("  POST BYPASSED="); LogHex32(St[52]);
      LogAscii(" KEPT="); LogHex32(St[53]);
      LogAscii(" SD="); LogHex32(St[48]);
      LogAscii(" USB="); LogHex32(St[49]);
      LogAscii(" CAM="); LogHex32(St[50]);
      LogAscii(" X480="); LogHex32(St[51]);
      LogAscii("\n");
      // iter3.37 ?????BL CB0??FS bank?????+ L1 ??????stash v3????      //   +0xE0 CR=St[56] TCR=St[57] TTBR0=St[58](lo)/St[59](hi)??0xDC
      //   FLAGS=St[55]??it0=CR bit1=TCR bit2/3=TTBR0lo/hi bit4=L1 sane
      //   bit5=walk?????ter3.39??0xF0 CB0off=St[60] / +0xF4 ?????????
      //   =St[61]??=CR 1=TCR 2/3=TTBR0 0xFF=???/ +0xF8 ???????????
      //   =St[62]??it0-5 = ??? 0x8000/0x10000/0x20000/0x40000/0x80000/
      //   0x100000 ??CR ?????it7 = ID1 ????????????
      //   +0x100 L1[i]??o=St[64+i*2] hi=St[65+i*2]??=0..63??      //   ??? L1[0..3] ??L1[32..35]????? ABL ?????GB block vs L2 ???
      //   ??>4GB ?????? identity ???iter3.40 ??????????      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  ID1=");
      FmtHex32(Hex, St[3]);    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" CB0off=");
      FmtHex32(Hex, St[60]);   StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" 1stFAULT=");
      FmtHex32(Hex, St[61]);   StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" MAP=");
      FmtHex32(Hex, St[62]);   StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      LogAscii("  ID1="); LogHex32(St[3]);
      LogAscii(" CB0off="); LogHex32(St[60]);
      LogAscii(" 1stFAULT="); LogHex32(St[61]);
      LogAscii(" MAP="); LogHex32(St[62]); LogAscii("\n");
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  CB0 CR=");
      FmtHex32(Hex, St[56]);   StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" TCR=");
      FmtHex32(Hex, St[57]);   StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" FLAGS=");
      FmtHex32(Hex, St[55]);   StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      {
        CHAR16 Hex64[24];
        UINTN  e;
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  CB0 TTBR0=");
        FmtHex64(Hex64, ((UINT64)St[59] << 32) | St[58]);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex64);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
        Line(Tmp);
        Tmp[0] = L'\0';
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  L1[0..3]");
        for (e = 0; e < 4; e++) {
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" ");
          FmtHex64(Hex64, ((UINT64)St[65 + e * 2] << 32) | St[64 + e * 2]);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex64);
        }
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
        if ((St[55] & 0x20) != 0) {
          Line(Tmp);
        } else {
          // iter3.40: walk skipped -> stash slots zeroed; do not print them
          // as if they were page-table entries (run#77 printed stale text).
          Line(L"  L1 walk SKIPPED (FLAGS bit4/5=0; L1 stash zeroed)\n");
        }
        Tmp[0] = L'\0';
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  L1[32..35]");
        for (e = 32; e < 36; e++) {
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" ");
          FmtHex64(Hex64, ((UINT64)St[65 + e * 2] << 32) | St[64 + e * 2]);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex64);
        }
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
        if ((St[55] & 0x20) != 0) {
          Line(Tmp);
        }
        LogAscii("  CB0 CR="); LogHex32(St[56]);
        LogAscii(" TCR="); LogHex32(St[57]); LogAscii("\n");
        LogAscii("  L1 dumped (64 entries)\n");
      }
      // ---- iter3.40 ?????MR/S2CR ????+ CB ??? + ??bank ??? ----
      //   St[192..207]=SMR[0..15]??t[208..223]=S2CR[0..15]??      //   St[224..239]=??4 ??0x1000 ??{CR,TCR,TTBR0lo,TTBR0hi}??      //   St[240..242]=M=1 ?????t[243..245]=TTBR0?? ?????      //   St[246]=??? bank ?????t[247..249]=??CR/TTBR0lo/hi??      //   St[250]=M=1 ?????t[251]=TTBR0?? ?????t[252]=NumCB??      {
        CHAR16 Hex64[24];
        CHAR16 Dig[2];
        UINTN  k, b;
        for (k = 0; k < 4; k++) {
          Tmp[0] = L'\0';
          if (k == 0) {
            StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  SMR[0..3]=");
          } else if (k == 1) {
            StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  SMR[4..7]=");
          } else if (k == 2) {
            StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  S2CR[0..3]=");
          } else {
            StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  S2CR[4..7]=");
          }
          for (b = 0; b < 4; b++) {
            StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" ");
            FmtHex32(Hex, St[192 + k * 4 + b]);
            StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
          }
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
          Line(Tmp);
        }
        for (b = 0; b < 4; b++) {
          Dig[0] = (CHAR16)(L'0' + b);
          Dig[1] = L'\0';
          Tmp[0] = L'\0';
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  BLK");
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Dig);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" CR=");
          FmtHex32(Hex, St[224 + b * 4 + 0]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" TCR=");
          FmtHex32(Hex, St[224 + b * 4 + 1]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" TTBR0=");
          FmtHex64(Hex64, ((UINT64)St[224 + b * 4 + 3] << 32) | St[224 + b * 4 + 2]);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex64);
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
          Line(Tmp);
        }
        Tmp[0] = L'\0';
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  MBANKS=");
        for (b = 0; b < 3; b++) {
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" ");
          FmtHex32(Hex, St[240 + b]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        }
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
        Line(Tmp);
        Tmp[0] = L'\0';
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  TBANKS=");
        for (b = 0; b < 3; b++) {
          StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" ");
          FmtHex32(Hex, St[243 + b]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        }
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
        Line(Tmp);
        Tmp[0] = L'\0';
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  ACTIVE bank=");
        FmtHex32(Hex, St[246]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" CR=");
        FmtHex32(Hex, St[247]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" TTBR0=");
        FmtHex64(Hex64, ((UINT64)St[249] << 32) | St[248]);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex64);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
        Line(Tmp);
        Tmp[0] = L'\0';
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  MCnt=");
        FmtHex32(Hex, St[250]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" TCnt=");
        FmtHex32(Hex, St[251]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" NumCb=");
        FmtHex32(Hex, St[252]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
        Line(Tmp);
        LogAscii("  [v4] SMR/S2CR/BLK/banks dumped (see log)\n");
      }
    } else {
      Line(L"  stash ABSENT (CHSM magic not found - Sec stash not written)\n");
      LogAscii("  stash ABSENT\n");
    }
  }
  {
    // [5d] UFS HC ?????????iter3.30???sticky ??????UECDL/UECDME/UECDB/
    //   UECRD ?????? bootmgr ??? ScsiDiskRead10: Check Condition ???????    //   ????????t-live??fshc@1d84000?? DXE ?????aiHongUfsHc ??    //   UfsPassThruDxe ??? MMIO ???????AT ?????????????    DumpWindow(&mUfsHcWindow);
    // iter3.31 ???????????????????????CaiHongUfsHc??S=0x20/
    //   IE=0x24/HCS=0x30/HCE=0x34?????????????FAT ???????????????????    //   IS!=0 ??sticky ?????ootmgr ??? UIC ??????????????    ShotTag("[5d] UFS sticky errors");
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  decode: IS=");
    FmtHex32(Hex, Rd32 (0x01D84000 + 0x20));
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" IE=");
    FmtHex32(Hex, Rd32 (0x01D84000 + 0x24));
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" HCS=");
    FmtHex32(Hex, Rd32 (0x01D84000 + 0x30));
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" HCE=");
    FmtHex32(Hex, Rd32 (0x01D84000 + 0x34));
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" (CaiHongUfsHc offsets)\n");
    Line(Tmp);
    LogAscii("  UFS decode IS=");
    LogHex32(Rd32 (0x01D84000 + 0x20));
    LogAscii(" IE=");
    LogHex32(Rd32 (0x01D84000 + 0x24));
    LogAscii(" HCS=");
    LogHex32(Rd32 (0x01D84000 + 0x30));
    LogAscii(" HCE=");
    LogHex32(Rd32 (0x01D84000 + 0x34));
    LogAscii("\n");
  }
  PageMaybe();

  // ---------- 7. ?????----------
  Banner("PERIPHERAL REGISTER WINDOWS");
  Line(L"[6] PERIPHERAL REGISTER DUMPS (deferred iter3.6 - pending live decode verify)\n");
  LogAscii("[6] PERIPHERAL REGISTER DUMPS\n");
  for (i = 0; i < sizeof(mPeriphWindows) / sizeof(mPeriphWindows[0]); i++) {
    DumpWindow(&mPeriphWindows[i]);
  }

  // ---------- 8. UEFI_Log ?????----------
  if (LogReg != NULL) {
    UINT8 *p = (UINT8 *)(UINTN)LogReg->Address;
    if (p != NULL) {
      CopyMem(p, "CHLG v1 caihong-diag summary\n", 29);
      Line(L"[7] summary also written to UEFI_Log @0x81CE4000 (magic CHLG)\n");
      LogAscii("summary written to UEFI_Log region\n");
    }
  }

  // ---------- 9. ????????????????????----------
  Banner("END");
  Line(L"[8] DIAGNOSTIC EXPORT LOCATIONS\n");
  if (ExportBase != 0) {
    Line(L"  full raw dump: Display_Reserved + 0x1C00000 = ");
    FmtHex32(Hex, (UINT32)ExportBase);
    Line(Hex);
    Line(L"  (magic CHDD, ");
    FmtHex32(Hex, (UINT32)mLogTotal);
    Line(Hex);
    Line(L" bytes)\n");
  }
  Line(L"  summary: UEFI_Log @0x81CE4000 (magic CHLG)\n");
  Line(L"  log tee: ESP \\caihong-log.txt (2s timer + EoD + RTB flush)\n");
  Line(L"  no input channel in v1 (USB host/XHCI, serial, touch = vendor binaries)\n");
  Line(L"  this driver is read-only; no register was written.\n");

  if (mLogCursor != NULL) {
    LogAscii("END\n");
  }
  FlushLogToFile ();

  return EFI_SUCCESS;
}
