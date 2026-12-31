/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 */

// caihong（OnePlus Pad Pro / SM8650 / pineapple）只读诊断驱动 —— 阶段 1C 迭代 2。
//
// 设计约束（uefi/caihongPkg/README.md「已知缺口」）：
//   v1 开源固件无输入通道——无 USB 主机控制器初始化（厂商 XhciDxe 二进制专属）、
//   无物理串口驱动（0x89c000 是 GENI qcom,qup_uart 非 16550）、无触摸驱动。
//   因此本驱动 depex=TRUE 开机自动运行，不依赖 Shell/键盘。
//
// 输出通道：
//   1) ConOut 文本（GraphicsConsole→GOP；分页自动轮播，每 34 行停 1.6 秒）；
//   2) 完整原始寄存器导出 → Display_Reserved 尾部（偏移 0x1C00000；44MB 区内、
//      可见帧缓冲 25.2MB 之后），magic "CHDD"；
//   3) 摘要 → UEFI_Log 区（0x81CE4000，botloader_mem，dt-live），magic "CHLG"。
//
// 只读 MMIO，不写任何寄存器。窗口表纪律（迭代 3.6 起，真机证据 evidence §N）：
//   只导出「DT/cmdline 逐字地址 AND DXE 阶段活体解码已验证」的双证窗口。
//   dt-live 基址不保证 DXE 阶段可解码——run#21 ITS @0x17140000 前 12 字节
//   可读、+0xC 同步外部异常（ESR EC=0x25/ISS=0x10，FAR=0x1714000C）实证。
//   未验证窗口注释保留在表内，待逐个活体验证后分批加回。
// 迭代 3.8（交叉比对审计）：GICR rd1 @0x171C0000 按 giulia 同 SoC 硬件表
//   stride 0x40000 恢复为活体候选（候选未验证，halt 即证据）；ECAM 枚举恢复
//   为活体实验（基址内核活体验证，DXE 解码未验证）。
// 迭代 3.11（run#29 真机）：RamManagerDxe 重纳入暴露上游 ManageRam 失败路径
//   缺陷（未初始化局部指针 FreePool → DxeCore Pool.c(730) ASSERT）——我方移植
//   版 FdtRamManagerLib 出参入口初始化 NULL 修复；MemoryMapLib 9 新行真机通过
//   PEI 校验（内存图 dump 实证）。
// 迭代 3.12（run#30 真机）：ECAM 活体实验 halt（ECAM+0x8 同步异常，X8=0x60300008，
//   窗口部分解码）→ 按双证纪律移出默认巡游（§6 调用注释）；GICR rd1 候选活体
//   验证通过转正；RamManagerDxe 优雅 NOT_FOUND + 派发继续活体确认。
// 页面顺序：GOP/内存表/配置表（RAM 数据，绝对安全）+ ACPI 协议自检（3b）→
// 安全段已验证寄存器（GICD/GICR rd0 + rd1 活体验证）→ ECAM 移出巡游标记页
// （run#30 故障证据）→ USB 地面真值页（iter3.51 新增，只读，批 #157）→
// 暂缓标记页（外设段）→ 结束页 + CHDD/CHLG 导出。
//
// 寄存器基址来自 1A 静态提取 + 2026-12-19 活体修正（adb root 只读验证）：
//   PCIe ECAM = 0x60300000（/proc/iomem: 60300000-63ffffff qcom,pcie@1c00000；
//     bus0@60300000=17CB:0113 RC 桥，bus1@60400000=cnss 17CB:1107）——1A 候选 0x60100000 作废；
//   BT UART = SE2/0x898000（ttyHS0，BT HAL fd 11 -> /dev/ttyHS0 实证）；
//   SE1/0xa9c000 = pogo 键盘（ttyHS5，DT tty-name-string 实证）；0x89c000 = 控制台（stdout-path）。

#include <Uefi.h>
#include <Library/UefiDriverEntryPoint.h>
#include <Library/UefiLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/PrintLib.h>
#include <Library/DebugLib.h>
#include <Protocol/GraphicsOutput.h>
#include <Protocol/AcpiTable.h>
#include <Protocol/SimpleFileSystem.h>

//
// 上游板级库头（Mu-Silicium 树内：SiliciumPkg/Include/Library/MemoryMapLib.h、
// Silicon/Qualcomm/QcomPkg/Include/Library/ConfigurationMapLib.h）经包 Include
// 路径解析。MemoryMapLib.h 拉 PiPei.h/ArmLib.h——在 DXE 模块中包含安全
// （Pi.h 类型共用；PEI 专属声明与 DXE 不冲突）。
//
#include <Library/MemoryMapLib.h>
#include <Library/ConfigurationMapLib.h>
#include <Library/HobLib.h>
#include <Guid/Acpi.h>
#include <Guid/EventGroup.h>
#include <Guid/MemoryAttributesTable.h>
#include <IndustryStandard/Acpi.h>

//
// U1 PHY 回放表（rm9 同 SoC 实证轨迹逐字提取；出处与 DT 对账记录在
// UsbReplayTables.h 头注释）。依赖 Uefi.h 的 UINT32，置于系统 include 之后。
//
#include "UsbReplayTables.h"

#define DIAG_VERSION  "3.6-stage3-iter3.55-rpmhprobe"

// CH_USB_WRITE_PROBES_ENABLE gates the [6w]/[6x]/[6y] USB write probes
// (write-adjudication no-op writes, U1 data-path-only PHY replay, Path A RPMH
// no-op writes). Default 0 = read-only ground-truth probes only. The U1 PHY
// replay ([6x]) writes QMP/eUSB2/QSCRATCH data-path registers but skips the
// GCC/TCSR clock steps (TrustZone-locked), so the writes do not latch
// (VERDICT: PCS-SILENT, ~110/176 QMP writes DROPPED) and the USB subsystem is
// left half-initialized -- prime suspect for the pre-shell
// WHEA_UNCORRECTABLE_ERROR (0x124) crashes on PE boots. Set to 1 ONLY for
// deliberate USB PHY bring-up test FDs (fastboot boot, RAM-only, never flash).
#define CH_USB_WRITE_PROBES_ENABLE  0

//
// Path A RPMH 探针（iter3.55）：AArch64 CurrentEL 读出（CurrentEl.S，
// MRS CurrentEL）。返回原始寄存器值；[3:2]=当前 EL（0b01=EL1 raw 0x4，
// 0b10=EL2 raw 0x8）。裁决语义见 [6y] 段。C 侧声明惯例同 PlatformSec.c
// 的 extern UINT32 ChProbeRead32（ASM_PFX 在 AARCH64 为裸符号）。
//
extern UINTN CaiHongReadCurrentEl (VOID);

//
// 导出区（证据 dt-live）：
//   Display_Reserved 0xD5100000/0x02B00000（splash 区，SimpleFbDxe 按名定位）
//   UEFI_Log         0x81CE4000/0x00010000（botloader_mem）
// 可见帧缓冲 = 3000*2120*4 = 0x183D800（≈25.2MB）；导出起点取 0x1C00000（28MB），
// 上限 12MB，不触碰可见帧缓冲。
//
#define EXPORT_FB_OFFSET   0x1C00000
#define EXPORT_FB_LIMIT    0xC00000

typedef struct {
  CONST CHAR8  *Name;
  UINT32       Base;
  UINT32       Len;
  CONST CHAR8  *Evidence;
} REG_WINDOW;

// 安全段（始终导出）
STATIC CONST REG_WINDOW mSafeWindows[] = {
  // GICv3（evidence/06 + stage1a §3；distributor/redistributor/ITS 基址 dt-live）
  { "GICD distributor @0x17100000",        0x17100000, 0x200,   "dt-live" },
  { "GICR rd0 @0x17180000",                0x17180000, 0x40,    "dt-live" },
  // GICR rd1 @0x171C0000 —— 迭代 3.8 恢复为活体候选（交叉比对证据：giulia
  //   同 SoC 硬件表 GICR stride 0x40000 × 8 CPU = 0x200000 = 活体区域大小；
  //   iter3.5 删除的 0x171A0000 为 stride 0x20000 误推断，run#20 halt 实证）。
  //   迭代 3.12：run#30（0c807ff）真机活体验证通过——0x171C0000/0x171C0004/
  //   0x171C0010/0x171C0014 全部解码（word1=0x47000070 与 rd0 IIDR 同值），
  //   无异常——候选转正（双证：giulia 硬件表 stride 0x40000 + 本机活体解码）。
  { "GICR rd1 @0x171C0000 (live-verified)", 0x171C0000, 0x40,   "giulia stride 0x40000 + run#30 live decode verified" },
  // iter3.71 V2M probe —— 决定性实验：sheng(能开 Win 的 SM8550) MADT 带 GICv2m
  //   frame @0x17110000（SPI_BASE 0x320/COUNT 0x20/flags1），我们照抄后 #121
  //   PE 反而更早死（winload 段）；本机 DT 无 v2m 声明、Android iomem 无 V2M 行。
  //   若本行读取 hang=硬件无 v2m → 即 #121 死因（HAL 探 0x17110000 总线异常），
  //   下轮 MADT 撤 0x0D 条目（GICR 保留）；若读出值存活 → 看语义（count/base 按
  //   GIC-700 TRIF 页重排）。APSS_HM 0x17000000/0x2000000 已映射，页面级安全。
  { "GICV2M @0x17110000 (iter3.71 probe)",   0x17110000, 0x40,   "sheng MADT 0x0D; SM8650 existence UNTESTED - halt here = v2m absent" },
  // iter3.74 GICR discovery 逐帧探针——#124 定案：MADT 只要含 0x0E(GICR) 条目就
  //   转圈前死（v2m 无罪：#124 无 v2m 仍死；#114 无 GICR 到转圈）。HAL 按发现窗
  //   0x17180000+0x200000 步进 0x40000 遍历 RD0..RD7（run#19 前科：未解码 RD 帧
  //   =同步外部异常）。本六窗替 HAL 先踩雷：固件死在 rdN 行=N 号 RD 不存在/
  //   未上电（则撤 GICR 条目，中断改走它法）；全活=GICR 杀手在 HAL 语义层，
  //   转 #114 原表回基线。
  { "GICR rd2 @0x17200000", 0x17200000, 0x40, "discovery walk probe" },
  { "GICR rd3 @0x17240000", 0x17240000, 0x40, "discovery walk probe" },
  { "GICR rd4 @0x17280000", 0x17280000, 0x40, "discovery walk probe" },
  { "GICR rd5 @0x172C0000", 0x172C0000, 0x40, "discovery walk probe" },
  { "GICR rd6 @0x17300000", 0x17300000, 0x40, "discovery walk probe" },
  { "GICR rd7 @0x17340000", 0x17340000, 0x40, "discovery walk probe" },
  // GICR rd1 @0x171A0000 —— 迭代 3.5 移除（真机证据 evidence §M）：
  // 该窗口是 stride 0x20000 推断候选（非 DT 逐字地址）。run#19 真机读
  // 0x171A0000 触发同步外部异常（Synchronous Exception at CaiHongDiag+0x27D0，
  // 调用栈全在 CaiHongDiag.pdb 内，X8=0x171A0000；rd0 @0x17180000 读取正常
  // ——同一 MMIO 映射下 rd1 帧设备端不解码）。yake 同设备硬件验证代码只访问
  // 当前 CPU 的 rd0 帧（PcdGicRedistributorsBase+0x14）。窗口表纪律：
  // 只导出 DT/cmdline 逐字地址，stride 推断帧须先活体验证。
  //
  // 迭代 3.6 窗口表纪律（真机证据 evidence §N，run#21）：
  //   dt-live 基址 ≠ DXE 阶段可解码。ITS @0x17140000 是 DT 逐字地址，但真机
  //   只解码前 12 字节（0x17140000..0x1714000B 读出 0x80000000/0x47000070/
  //   0x0003E731），第 4 字 0x1714000C 触发同步外部异常（ESR 0x96000010
  //   EC=0x25/ISS=0x10，FAR=0x1714000C，PC=CaiHongDiag+0x27D0 dump 循环，
  //   调用栈全在 CaiHongDiag.pdb）。以下窗口一律移出默认巡游，待逐个活体
  //   验证后分批加回（每批一次重启验证）：
  //   { "ITS @0x17140000",                     0x17140000, 0x100,   "dt-live" },
  //   // SMMUv500（stage1a §3.1）
  //   { "apps-smmu @0x15000000",               0x15000000, 0x100,   "dt-live" },
  //   { "apps-smmu TCU @0x151FE000",           0x151FE000, 0x40,    "dt-live" },
  //   { "kgsl-smmu @0x3DA0000",                0x03DA0000, 0x100,   "dt-live" },
  //   { "ubwcp-smmu @0x179A0000",              0x179A0000, 0x100,   "dt-live" },
  //   // TLMM（evidence/74 raw；逐引脚偏移表待内核交叉核对——只导出原始窗口）
  //   { "TLMM @0x0F000000 (raw 0x400)",        0x0F000000, 0x400,   "dt-live(per-pin offsets uefi-gate)" },
  //   // PCIe0 控制器寄存器（stage1a §8；ECAM 单独枚举）
  //   { "PCIe0 parf @0x01C00000",              0x01C00000, 0x100,   "dt-live" },
  //   { "PCIe0 phy @0x01C06000",               0x01C06000, 0x100,   "dt-live" },
  //   { "PCIe0 pcie_sm @0x01D07000",           0x01D07000, 0x100,   "dt-live(cmdline pci-msm-drv.pcie_sm_regs)" },
  { "ITS/SMMU/TLMM/PCIe-ctrl DEFERRED (ECAM restored iter3.8)", 0, 0, "iter3.8-deferred" },
};

// 外设段（ABL/前序阶段已为 splash/枚举上电；读取风险由顺序设计兜底）
// 迭代 3.6：整段移出默认巡游（同 §N 纪律——dt-live 不保证 DXE 可解码，
// ITS 已实证）。活体验证后分批加回。
STATIC CONST REG_WINDOW mPeriphWindows[] = {
  // // MDSS/DSI（stage1a §4.2；display 诊断核心）
  // { "MDP @0x0AE00000",                     0x0AE00000, 0x200,   "dt-live" },
  // { "MDSS VBIF @0x0AEB0000",               0x0AEB0000, 0x100,   "dt-live" },
  // { "MDSS regdma @0x0AF80000",             0x0AF80000, 0x100,   "dt-live" },
  // { "IPCC @0x04000000",                    0x04000000, 0x100,   "dt-live(mdss reg-names ipcc_reg)" },
  // { "DSI ctrl0 @0x0AE94000",               0x0AE94000, 0x200,   "dt-live" },
  // { "DSI ctrl1 @0x0AE96000",               0x0AE96000, 0x200,   "dt-live" },
  // { "DSI phy0 @0x0AE95500",                0x0AE95500, 0x100,   "dt-live" },
  // { "DSI phy0 aux @0x0AE94200",            0x0AE94200, 0xA0,    "dt-live(phy reg-names second window)" },
  // { "DSI phy1 @0x0AE97500",                0x0AE97500, 0x100,   "dt-live" },
  // { "DSI phy1 aux @0x0AE96200",            0x0AE96200, 0xA0,    "dt-live(phy reg-names second window)" },
  // // USB（SSUSB/dwc3 同基 0xa600000，dt-live）
  // { "SSUSB/dwc3 @0x0A600000",              0x0A600000, 0x100,   "dt-live" },
  // // UFS（dt-live，evidence/74）
  // { "UFS @0x01D84000",                     0x01D84000, 0x100,   "dt-live" },
  // // SPMI arb（dt-live）
  // { "SPMI arb @0x0C42D000",                0x0C42D000, 0x100,   "dt-live" },
  // // UART（活体定论 2026-12-19：BT=ttyHS0=SE2/0x898000；pogo=ttyHS5=SE1/0xa9c000；控制台=ttyMSM0=0x89c000）
  // { "GENI SE2 @0x008C0000",                0x008C0000, 0x100,   "dt-live+live-fdt(BT UART ttyHS0)" },
  // { "QUP UART SE2 @0x00898000 (BT)",       0x00898000, 0x100,   "live(BT ttyHS0; BT HAL fd 11 -> /dev/ttyHS0)" },
  // { "QUP UART SE2 @0x0089C000 (console)",  0x0089C000, 0x100,   "live(qcom,geni-debug-uart; stdout-path ttyMSM0 115200n8)" },
  // { "GENI SE1 @0x00AC0000 (pogo)",         0x00AC0000, 0x100,   "dt-live+live-fdt(pogo keyboard ttyHS5)" },
  // { "QUP UART SE1 @0x00A9C000 (pogo)",     0x00A9C000, 0x100,   "live(pogo ttyHS5; also PCIe parf-debug-reg consumer)" },
  { "PERIPH WINDOWS DEFERRED (pending live decode verify)", 0, 0, "iter3.6-deferred" },
};

//
// iter3.51（预工作批 #157）USB 只读地面真值窗口。纪律同 mSafeWindows：
//   DT 逐字地址（参考资料/设备树/实时导出-20261218 + adb live fdt 双源）+
//   Android 活体 sysfs 健康（mode=peripheral/speed=super-speed/udc=configured/
//   gcc_usb30_prim_gdsc + gcc_usb3_phy_gdsc=enabled/IRQ 340=GSIV 0xA5）+
//   MemoryMapLib 三区已映射（USB 0x0A600000/0x200000 含 QSCRATCH 0x0A6F8800；
//   PERIPH_SS 0x08800000/0x100000 含 eUSB2/QMP）。EUD 0x0C278000 未映射=
//   窗口表不含（同 rm9 跳过；补 MemoryMapLib 条目属另批）。全段只读零写
//   （XPU 墙纪律：CaiHongUsbPhy iter3.47 崩溃根因=写 GDSC/TCSR/PHY）。
//
STATIC CONST REG_WINDOW mUsbWindows[] = {
  { "DWC3 core 0x0A60C110/0x100 (GCTL area)",            0x0A60C110, 0x100, "s23urs-verified base + dt-live dwc3 reg" },
  { "DWC3 USB2/3 PHY cfg 0x0A60C200/0x100",              0x0A60C200, 0x100, "dt-live+shawude (offset unverified)" },
  { "QSCRATCH 0x0A6F8800 (HS_PHY_CTRL@+0x10/SS@+0x30)", 0x0A6F8800, 0x100, "rm9-usbreplay+dt(tcsr_dyn_en_dis@0x01FC6000)" },
  { "eUSB2 HS PHY @0x088E3000/0x154",                   0x088E3000, 0x154, "dt-live(eusb2_phy_base)+rm9-mUrEusb2" },
  { "QMP SS PHY @0x088E8000/0x100",                     0x088E8000, 0x100, "dt-live+rm9-mUrQmp" },
  { "QMP PCS_STATUS @0x088E9C14 (rm9 poll point)",      0x088E9C14, 0x4,   "rm9-usbreplay S+0x1C14" },
  { "ssusb TCSR dyn-en @0x01FC6000/0x4",                0x01FC6000, 0x4,   "dt-live(reg-names tcsr_dyn_en_dis)" },
};

//
// iter3.51 拍板③候选（EUD 活体验证独立实验批，未进默认巡游——iter3.6 双证
//   纪律「未验证窗口注释保留」）：
//   DT 逐字=hsphy reg 第三段 eud_detect_reg 0x0C278000/4（dt-live）；
//   映射覆盖=MemoryMapLib AOSS 行 0x0B000000/0x4000000（0x0C278000 落在其内
//   ——CaiHongUsbPhy iter3.47 注释「that region is not mapped yet」已过时，
//   2026-12-28 核对修正）；DXE 阶段可解码性=未验证（run#21 ITS/ECAM 同类
//   风险：读未解码窗口=同步外部异常=整机挂死，非进程崩溃）。活体实验=解
//   注释下行→fastboot boot→读数裁决（读出≠0xFFFFFFFF=AOSS 覆盖成立/EUD
//   位可消费；挂死=XPU/未解码→回退注释态）。实验=用户窗口+拍板，禁无人值守。
// { "EUD detect @0x0C278000 (CANDIDATE iter3.6-gated)", 0x0C278000, 0x4, "dt-live(eud_detect_reg)+AOSS-row-cover; DXE decode UNVERIFIED" },
// [5d] UFS HC 窗口（iter3.30）：sticky 错误码保留 bootmgr Check Condition 现场。
STATIC CONST REG_WINDOW mUfsHcWindow = {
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
STATIC UINTN     ExportBase;    // iter3.30 提升至文件级（tee/回调/巡游共用）
STATIC CHAR16    mLogName[32];
STATIC UINTN     mLogSeq;

//
// 32 位十六进制格式化（不依赖 Print 的 %x 位宽行为，AARCH64 上 %x 为 UINTN）。
//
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
// 64 位十六进制格式化（iter3.16，Sec 寄存器携带页用）。
//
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

#if CH_USB_WRITE_PROBES_ENABLE
STATIC
VOID
Wr32 (IN UINTN Addr, IN UINT32 Value)
{
  *(volatile UINT32 *)Addr = Value;
}
#endif

//
// U1/U2 写裁决探针目标表（no-op 写：把刚读到的原值写回）。
// 顺序=最可能可写在前、最可能 TrustZone 锁死（QMP/eUSB2 PHY）在后。
// GCC(0x00100000)/TCSR clkref(0x01F00000+) 已证实锁死（iter3.47 崩溃），不入表。
//
STATIC CONST struct {
  CONST CHAR8 *Name;
  UINT32       Addr;
} mUsbWriteTests[] = {
  { "QSCRATCH_base",   0x0A6F8800 },
  { "QSCRATCH_HS_PHY", 0x0A6F8810 },
  { "QSCRATCH_SS_PHY", 0x0A6F8830 },
  { "DWC3_GCTL",       0x0A60C110 },
  { "DWC3_DCTL",       0x0A60C704 },
  { "QMP_base",        0x088E8000 },
  { "eUSB2_base",      0x088E3000 },
};

//
// iter3.55 [6y] Path A RPMH 探针目标表。地址 = DT 实时导出 20261218 reg
// 字节逐字解码（2026-12-30 复核）：soc/rsc@17a00000 三 DRV 各 0x10000；
// reserved-memory：aop_cmd_db_region 0x81C60000/0x20000、
// aop_tme_uefi_merged_region 0x81C80000/0x740000、
// xbl_aop_merged_region 0x81A00000/0x260000（均 no-map 保留 RAM）。
// RSC 只读不写：RSC TCS 寄存器含状态/清除语义，no-op 写回原值亦可能
// 有副作用（W1C 清状态位），证据链不需要它冒险。保留 RAM 区读+no-op 写
// （写回原值 = 零状态改变）；若页表未映射则同步异常，上屏末行定位区域。
//
// 顺序 = 置信度高到低：UEFI_Log 0x81CE4000 本就在 TME 区内且被本驱动写
// （阳性实证）-> cmd-db/xbl_aop 相邻保留区 -> RSC MMIO 最不确定（0x17 段
// 有 GICD 先例但 RSC 未验证）。异常即终止执行，不确定项放最后，冻结时
// 已获取信息保留最多。
STATIC CONST struct {
  CONST CHAR8 *Name;
  UINT32       Addr;
  BOOLEAN      Write;
} mYProbeTargets[] = {
  { "aop tme-uefi",   0x81C80000, TRUE  },
  { "aop cmd-db",     0x81C60000, TRUE  },
  { "xbl_aop merged", 0x81A00000, TRUE  },
  { "RSC drv-0",      0x17A00000, FALSE },
  { "RSC drv-1",      0x17A10000, FALSE },
  { "RSC drv-2",      0x17A20000, FALSE },
};

//
// 内存导出区写入（ASCII 行）。
//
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

STATIC
VOID
LogHex64 (IN UINT64 Value)
{
  CHAR8  Buf[20];
  CONST CHAR8 Hex[] = "0123456789ABCDEF";
  UINTN i;
  Buf[0] = '0'; Buf[1] = 'x';
  for (i = 0; i < 16; i++) {
    Buf[2 + i] = (CHAR8)Hex[(Value >> ((15 - i) * 4)) & 0xF];
  }
  Buf[18] = '\n';
  Buf[19] = '\0';
  LogWrite(Buf, 19);
}

//
// 32 位十六进制、不带换行（[6x] 回放逐写日志行拼接用；LogHex32 自带换行）。
//
#if CH_USB_WRITE_PROBES_ENABLE
STATIC
VOID
LogHex32N (IN UINT32 Value)
{
  CHAR8       Buf[10];
  CONST CHAR8 Hex[] = "0123456789ABCDEF";
  UINTN       i;
  Buf[0] = '0';
  Buf[1] = 'x';
  for (i = 0; i < 8; i++) {
    Buf[2 + i] = (CHAR8)Hex[(Value >> ((7 - i) * 4)) & 0xF];
  }
  LogWrite(Buf, 10);
}
#endif

//
// 屏幕分页：每 34 行停 1.6 秒（自动轮播，无需输入）。
//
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
    // OutputString 的 String 参数非 const（UEFI PI 规范），此处仅读取。
    gST->ConOut->OutputString(gST->ConOut, (CHAR16 *)Text);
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
// iter3.31：拍照目标标记——在每个裁决行前打印醒目横线行，用户拍照取证
//   无需再猜哪屏是关键（run#65 反馈：照片里找裁决行太费劲）。
//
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
// 导出寄存器窗口：屏幕摘要（前 16 个 32 位字）+ 内存全量（至多 512 字）。
//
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
// PCIe ECAM 枚举（PcieEnumerate）——迭代 3.12 起从本文件移除：run#30 活体
//   halt（ECAM+0x8 同步异常，窗口部分解码）后按双证纪律门控实验；-Werror
//   下未用静态函数不可编译。函数全文见 git 历史 379610d（阶段 2 PCIe
//   bring-up / XPU-SMMU 映射调查时回取复用）。
//
//
// 按名查内存映射区（MemoryMapLib 运行时自检 + 定位 Display_Reserved/UEFI_Log）。
//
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
// XSDT/RSDT 配置表直查打印（iter3.21：内联 3c 与 EndOfDxe 回调共用）。
// run#47 裁决：内联 3c 跑在派发阶段（AcpiPlatform 尚未启动）→ ABSENT 属
// 时序；AcpiPlatform "start failed: 00000001" = EFI_REQUEST_UNLOAD_IMAGE
// （PiMultiPhase.h DXE_ERROR(1)，AcpiPlatform.c L251 成功自卸载返回值，
// DxeCore 打印系误报）。EndOfDxe 时点复查才是表安装地面真值。
//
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
// [3d] Windows 内存视图预检（run#53 BSOD 0xc0000017 排查，证据 §AG 修正）：
// 配置表清单（MAT/SMBIOS/ACPI 在否）+ 可用 RAM 总量 + 最大空闲块。
// 官方 ISO 版 boot.sdi/BCD 与已部署桩逐字节一致（SHA256 实证）——BYDJ 介质
// 即场验正品，ramdisk 报错定案在固件侧内存视图：MAT 缺失（Mu 运行时镜像
// 64K 对齐闸门，MemoryAttributesTable.c L613-631）或连续分配失败。
//
STATIC
VOID
ReportMemoryView (IN CONST CHAR16 *Tag)
{
  STATIC UINT8  mMemMapBuf[0x10000];   // 64KB 静态缓冲（iter3.35，见下注释）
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

  // iter3.35 重写：旧实现用 NULL 首调 + AllocatePool 二调——首调 BUFFER_TOO_SMALL
  //   与池分配改变地图之间的描述符增长使 Count/DescSize 依赖首调返回值，run#65/70
  //   两轮 conv/maxfree=3MB 与 [3e]（656MB+476MB T=7）矛盾。现改 64KB 静态缓冲
  //   单次调用（bootmgr 时代描述符数百级 × 40B ≈ 8KB，足够），并新增 top-5 空闲
  //   块（地址+MB）行——与 [3e] 逐行可对账，0xc0000017 的尺寸/连续性判据闭合。
  Size = sizeof (mMemMapBuf);
  if (!EFI_ERROR (gBS->GetMemoryMap (&Size, (EFI_MEMORY_DESCRIPTOR *)mMemMapBuf,
                                     &Key, &DescSize, &Handle)) && (DescSize != 0)) {
    UINTN TopPg[5] = { 0, 0, 0, 0, 0 };
    UINT64 TopAd[5] = { 0, 0, 0, 0, 0 };
    Count = Size / DescSize;
    Walk  = (EFI_MEMORY_DESCRIPTOR *)mMemMapBuf;
    for (i = 0; i < Count; i++) {
      // Mu 树内存类型不可作 case 标签（run#55 实证），用 == 比较（[2b] 同法）。
      UINTN Pages = (UINTN)Walk->NumberOfPages;
      if (Walk->Type == EfiConventionalMemory) {
        UINTN  n;
        UINT64 Pa = Walk->PhysicalStart;
        Conv += Pages;
        if (Pages > MaxFree) { MaxFree = Pages; }
        // top-5 descending insertion（不改描述符本体）
        for (n = 0; n < 5; n++) {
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
        LogAscii("  free A="); LogHex64(TopAd[n]);   // audit C15：TopAd 可 >4GB，LogHex32 截断
        LogAscii(" L="); LogHex32((UINT32)(TopPg[n] / 256)); LogAscii("\n");
      }
    }
  }
}

//
// iter3.30：巡游日志 tee 到 ESP（giulia LogToFileDxe 同款思路，适配本模块
//   CHDD 缓冲）。此后巡游地面真值可脱机读取（每次启动的
//   \caihong-log-NNN.txt），不再依赖拍照；蓝屏/黑屏后的 bootmgr 时代文本也
//   保留在屏幕上最后一次 flush 为止。
//   触发点：2s 定时器（BDS 连盘后增量落盘）+ EoD + RTB + EBS + 巡游结束。
//   定义置于 EodAcpiCheck/RtbMatCheck 之前（run#63 构建教训：回调先引用，
//   C99 禁止隐式函数声明）。
//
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
    if (mLogSeq == 0) {
      // One numbered log per boot, never the legacy fixed-name file.  A
      // previous boot may have left any fixed-name tail behind; a fresh name
      // makes that stale data unreachable from this session's log.
      for (mLogSeq = 1; mLogSeq < 1000; mLogSeq++) {
        EFI_FILE_PROTOCOL *Probe = NULL;
        UnicodeSPrint (mLogName, sizeof (mLogName),
                       L"\\caihong-log-%03d.txt", mLogSeq);
        Status = Root->Open (Root, &Probe, mLogName, EFI_FILE_MODE_READ, 0);
        if (Status == EFI_NOT_FOUND) {
          break;
        }
        if (!EFI_ERROR (Status)) {
          Probe->Close (Probe);
        }
      }
      if (mLogSeq >= 1000) {
        mLogName[0] = L'\0';
      }
    }

    // Reuse this boot's numbered file across timer/EoD/RTB snapshots, but only
    // after deleting and recreating it.  FAT refuses Delete() on a file
    // opened read-only (EFI_WRITE_PROTECTED), and EFI_WARN_DELETE_FAILURE is a
    // warning rather than an EFI_ERROR.  Therefore: delete with READ|WRITE,
    // require exactly EFI_SUCCESS, and move to the next fresh name if delete
    // cannot be proved.  This also removes a shorter snapshot's old tail.
    while (mLogSeq > 0 && mLogSeq < 1000) {
      UnicodeSPrint (mLogName, sizeof (mLogName),
                     L"\\caihong-log-%03d.txt", mLogSeq);
      Status = Root->Open (Root, &File, mLogName,
                           EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE, 0);
      if (!EFI_ERROR (Status)) {
        Status = File->Delete (File);
        if (Status != EFI_SUCCESS) {
          // Never delete another boot's file while looking for a fresh name.
          UINTN Next;
          for (Next = mLogSeq + 1; Next < 1000; Next++) {
            EFI_FILE_PROTOCOL *Probe = NULL;
            UnicodeSPrint (mLogName, sizeof (mLogName),
                           L"\\caihong-log-%03d.txt", Next);
            Status = Root->Open (Root, &Probe, mLogName,
                                 EFI_FILE_MODE_READ, 0);
            if (Status == EFI_NOT_FOUND) {
              mLogSeq = Next;
              break;
            }
            if (!EFI_ERROR (Status)) {
              Probe->Close (Probe);
            }
          }
          if (Next >= 1000) {
            mLogSeq = 0;
          }
          continue;
        }
      } else if (Status != EFI_NOT_FOUND) {
        mLogSeq = 0;
        break;
      }
      Status = Root->Open (Root, &File, mLogName,
                           EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE |
                           EFI_FILE_MODE_CREATE, 0);
      if (EFI_ERROR (Status)) {
        mLogSeq = 0;
        break;
      }

      File->SetPosition (File, 0);
      Length = mLogTotal;
      Status = File->Write (File, &Length, (VOID *)(UINTN)ExportBase);

      // iter3.50: append the CaiHongDebugLib console ring (Log_Buffer @0xA7605000,
      //   magic "CHLB") so the boot trace (driver loads / errors / EBS) is in the file.
      {
        volatile UINT32 *H = (volatile UINT32 *)(UINTN)0xA7605000ULL;
        if (H[0] == 0x43484C42U) {                 // CHLB
          UINT32  head = H[1], dsize = H[3];
          if (dsize > 0 && dsize <= 0x7FF0) {
            UINTN   n = (head <= dsize) ? head : dsize;
            CHAR8  *tmp = NULL;
            if (!EFI_ERROR (gBS->AllocatePool (EfiBootServicesData, n + 32, (VOID **)&tmp))) {
              // audit C16：标记串实为 26 字节（旧码按 24 拷贝→标记截断且
              // 越界读 2 字节环数据）。环数据从 base 读（非 Head）：回绕后
              // 仅保留最新 head 字节、满冻态 head=0 时仅输出标记——已知保真
              // 限（环语义 H[2] 未核实，暂不改）。
              CopyMem (tmp, "\n===== CONSOLE RING =====\n", 26);
              CopyMem (tmp + 26, (VOID *)(UINTN)(0xA7605000ULL + 16), n);
              File->SetPosition (File, mLogTotal);
              Length = n + 26;
              File->Write (File, &Length, tmp);
              gBS->FreePool (tmp);
            }
          }
        }
      }

      File->Flush (File);
      File->Close (File);
      LogAscii("log tee: flushed to ESP ");
      LogAscii("\\caihong-log-NNN.txt (one fresh numbered file per boot)\n");
      break;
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
// ReadyToBoot 时点＝Mu 构建 MAT 的正确时刻（CoreInitializeMemoryAttributesTable
// 注册的就是 RTB 回调）。此时判定 MAT 最终状态；若发现 MAX_ADDRESS 占位指针
// （MemoryAttributesTable.c L134 先装占位再建实表，中途弃建即成假指针）
// 直接删除，Windows 回退无 MAT 路径。
//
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

  // ---------- 1. 横幅 + GOP 自检（显示诊断第一问） ----------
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
    LogHex64((UINTN)Gop->Mode->FrameBufferBase);   // audit C15：64 位地址日志侧不截断
  } else {
    Line(L"  GOP: NOT AVAILABLE (SimpleFbDxe/Display_Reserved chain broken)\n");
    LogAscii("GOP NOT AVAILABLE\n");
  }

  // 与内存映射 Display_Reserved 区交叉核对
  Disp = FindRegion("Display_Reserved");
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

  // ---------- 2. 内存映射表全量（MemoryMapLib 运行时自检） ----------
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
    LogHex64(Desc[i].Address);   // audit C15：日志侧与屏幕侧 FmtHex64 对齐，不截断
    LogHex64(Desc[i].Length);
  }
  Line(L"\n");
  PageMaybe();

  // ---------- 2b. Sec ABL 寄存器携带 + x0 窗口转储（迭代 3.16，run#41 裁决） ----------
  //   run#41 活体：x0=0xB5840000 x1=0x70 x2=0x7FFFFFFFFFFFFF saved=0x0——x0 被
  //   魔数守卫拒绝（pad2-os 的 x0=FDT 约定对本机 ABL 不成立，或存在偏移）。
  //   本页读 Sec 携带 HOB，运行时映射核验后转储 x0 原始字，并扫描 64KB 窗口
  //   找 FDT 魔数（0xD00DFEED，BE）——裁决 ABL 是否传了 FDT 与真实位置。
  //   只读；x0 不在常规内存描述符内则跳过转储（双证纪律）。
  {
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

      // 运行时映射核验（iter3.17）：取包含 x0 的描述符，窗口截断到描述符
      // 末尾（run#43 实证：整窗 64KB 要求过严——x0 恰落分配边界 →
      // dump skipped，未取到字节）；MMIO/保留/不可用类型跳过并打印类型。
      Map     = NULL;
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
                // iter3.28：64KB 全量转储在 saved=0x0 现状下无信息量且刷屏
                // ~6-10 分钟（Kernel_Slot 回收后守卫放行所致），封顶 256B。
                if (Window > 0x100ULL) {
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

      // iter3.17 后备扫描已删（run#44 活体 halt 裁决）：硬编码 0x81C00000
      // 实为 AOP 区（XPU 保护；读=同步外部异常 FAR=0x81C00000/
      // ESR=0x96000010，PC=CaiHongDiag+0x28E8，X19=0x81C00000）。
      // XBL_DT 真实值 0x81A00000/0x40000 且本表标 uefi-gate——未活体验证
      // 禁扫（双证纪律，违例已裁决）。x0=FDT 假设终结：x0 跨轮漂移
      // （0xB5840000→0xB584A000）且落 EfiReservedMemoryType（desc type=0）。
      // DT 输入源改走 Android 侧 /sys/firmware/fdt（1131738B 活体已取，
      // 证据 §AA）——本页保留仅作寄存器事实存档。
    }
    PageMaybe();
  }

  // ---------- 3. 配置映射表全量 ----------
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

  // ---------- 3b. ACPI 表协议自检（迭代 3.9：批 1 嵌入路径验证器） ----------
  //   只读：LocateProtocol + LocateHandleBuffer 计数，不消费任何表内容。
  //   预期（iter3.9）：ABSENT——AcpiTableDxe/AcpiPlatformDxe/AML 接线预 staged
  //   于 caihong.fdf/caihong.dsc 注释（内容门控 stage1c §3.4 未解除）；
  //   批 1 启用后此处应打印 PRESENT + handle 数（验证嵌入路径）。
  {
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

  // ---------- 3c. RSDP/XSDT 直查（iter3.20/3.21） ----------
  //   内联时点 = 派发阶段（AcpiPlatform 尚未启动，ABSENT 属时序）；
  //   真值看 EndOfDxe 回调复查（下方注册）。
  ReportAcpiConfigTable(L"[3c]");
  ReportMemoryView(L"[3d]");

  // ---------- 3e. 活体内存图转储（iter3.31：run#65 [3d] conv=3MB 之谜） ----------
  //   只打印 >=1MB 的行（跳过 MMIO 与分配碎片），至多 16 行；Type 用数值。
  //   活体 GetMemoryMap 与静态表（[2]）的差异＝高段 Conv 是否真的进了图。
  {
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
          LogHex64(Walk->PhysicalStart);   // audit C15：64 位物理地址不截断
          LogAscii("\n");
          Shown++;
        }
      }
      gBS->FreePool(LiveMap);
    }
    PageMaybe();
  }
  // mu_basecore UefiLib 无 EfiCreateEventEx（Mu 裁剪）——用原生 CreateEventEx。
  // gBS->CreateEventEx per UefiSpec.h: (Type, NotifyTpl, NotifyFunction, NotifyContext, EventGroup, Event) - 6 args, no event name.
  (VOID)gBS->CreateEventEx(EVT_NOTIFY_SIGNAL, TPL_CALLBACK,
                           EodAcpiCheck, NULL,
                           &gEfiEndOfDxeEventGroupGuid, &mEodEvent);
  (VOID)gBS->CreateEventEx(EVT_NOTIFY_SIGNAL, TPL_CALLBACK,
                           RtbMatCheck, NULL,
                           &gEfiEventReadyToBootGuid, &mRtbEvent);
  // iter3.30 日志 tee：2s 定时器增量落盘 + EBS 最后一次落盘。
  (VOID)gBS->CreateEvent (EVT_TIMER | EVT_NOTIFY_SIGNAL, TPL_CALLBACK,
                          OnTimerFlush, NULL, &mTimerEvent);
  (VOID)gBS->SetTimer (mTimerEvent, TimerPeriodic, 20000000ULL);
  // EBS flush 省略：Mu 裁剪的 UefiEventGroupLib 未定义
  // gEfiEventExitBootServicesGuid（run#64 链接错误），且 RTB flush + 2s
  // 定时器已覆盖全部日志——RTB→EBS 之间本模块无新输出，冗余。

  // ---------- 4. 定位导出区 ----------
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

  // ---------- 4b. iter3.62: 活体内存图早量打印（0x50 storport 内存图假设）----------
  //   目的：Windows 拿到的 MAT 高段（>=4GB，DT 视图为 0x880000000..0xC00000000
  //   ≈34-48GiB）里 EfiConventionalMemory 是否真实/完整。打印点必须在寄存器
  //   大 dump 之前，否则 24KB ring 装不下 MEMORY MAP 段（#110 实证缺失）。
  {
    STATIC EFI_MEMORY_DESCRIPTOR  mDiagMap[1024];
    EFI_MEMORY_DESCRIPTOR  *D;
    UINTN  Size, DescSize, Count, N, ConvPages, ConvHiPages;
    UINTN  Key;
    UINT32 MapHandle;
    Size = sizeof (mDiagMap);
    Key = 0; MapHandle = 0; DescSize = 0;
    if (!EFI_ERROR (gBS->GetMemoryMap (&Size, mDiagMap, &Key, &DescSize, &MapHandle)) && DescSize > 0) {
      Count = Size / DescSize;
      ConvPages = 0; ConvHiPages = 0;
      LogAscii("== MEMMAP live entries=");
      LogHex32 ((UINT32)Count);
      LogAscii("\n");
      for (N = 0; N < Count; N++) {
        D = (EFI_MEMORY_DESCRIPTOR *)((UINT8 *)mDiagMap + N * DescSize);
        if (D->Type == EfiConventionalMemory) {
          ConvPages += (UINTN)D->NumberOfPages;
          if (D->PhysicalStart >= 0x100000000ULL) {
            ConvHiPages += (UINTN)D->NumberOfPages;
          }
        }
        // 只落盘：conv 全部 + 高段（>=4GB）任意类型，控制体积。
        if ((D->Type == EfiConventionalMemory) || (D->PhysicalStart >= 0x100000000ULL)) {
          LogAscii("MM ");
          LogHex64 (D->PhysicalStart);
          LogAscii(" P");
          LogHex32 ((UINT32)D->NumberOfPages);
          LogAscii(" T");
          LogHex32 ((UINT32)D->Type);
        }
      }
      LogAscii("== MEMMAP conv total pages=");
      LogHex32 ((UINT32)ConvPages);
      LogAscii(" hi=");
      LogHex32 ((UINT32)ConvHiPages);
      LogAscii("\n");
    } else {
      LogAscii("== MEMMAP GetMemoryMap FAILED\n");
    }
  }

  // ---------- 5. 安全段寄存器导出 ----------
  Banner("SAFE REGISTER WINDOWS");
  Line(L"[4] SAFE REGISTER DUMPS (GICD/GICR rd0 verified; rd1 live-verified run#30; rest deferred)\n");
  LogAscii("[4] SAFE REGISTER DUMPS\n");
  for (i = 0; i < sizeof(mSafeWindows) / sizeof(mSafeWindows[0]); i++) {
    DumpWindow(&mSafeWindows[i]);
  }

  // ---------- 6. PCIe ECAM 枚举 —— 迭代 3.12 起移出默认巡游（活体故障证据）----------
  //   run#30（0c807ff）真机：bus0 dev0 fn0 配置空间 +0x0/+0x4 读出非 FF
  //   （部分解码——预期 RC 桥 17CB:0113 的 vid:did），+0x8 读取触发同步外部
  //   异常：Synchronous Exception at CaiHongDiag+0x2A0C（PcieEnumerate 内
  //   Rd32(Addr+0x08)），X8=X22=0x60300008（= ECAM 基址 0x60300000+0x8）。
  //   与 ITS（run#21，0x1714000C）同类：「DT/内核活体基址 ≠ DXE 阶段可解码
  //   窗口」——PCIe ECAM 的 DXE 阶段 MMIO 映射只部分解码（前 8 字节）。
  //   按 §N 双证纪律整实验移出默认巡游；PCIe 枚举 = 阶段 2 bring-up 项
  //   （ACPI MCFG + PCIe 链路/XPU 映射调查，与 ITS/SMMU 同批）。
  Banner("PCIe ECAM enumeration DEFERRED (run#30 live fault)");
  Line(L"[5] PCIe ECAM @0x60300000 DEFERRED - partial decode: +0x0 ok, +0x8 sync exception (X8=0x60300008)\n");
  LogAscii("[5] PCIe ECAM deferred (run#30 live fault ECAM+0x8)\n");
  {
    // [5b] UFS 控制器能力位（run#58 BSOD 0xc0000085+Check Condition 排查）：
    // UfsHci.h UFS_HC_CAP_OFFSET=0x00，As64=BIT24。mu_basecore UfsPassThruHci.c
    // L1779/L1821：CAP 无 As64 时驱动只保护描述符缓冲，bootmgr 的 >4GB 数据
    // 缓冲不受限 → 设备侧 CHECK CONDITION。本行直接判定高段 DMA 可行性。
    // 窗口安全性：UfsPassThruDxe 全程活体 MMIO 该基址（FAT 挂载成功即证）。
    UINT32 UfsCap = Rd32 (0x01D84000);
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
    // [5c] SMMU 地面真值＝Sec 阶段快照（iter3.30）。
    //   run#62 实证：DXE 阶段读 apps_smmu（0x15000000）触发同步外部异常
    //   （ESR EC=0x25 ISS DFSC=0x10，FAR=0x10500890）——Sec 之后 SMMU 时钟
    //   被门控，DXE MMIO 不可读。故 detach 前后快照由板级 PlatformSecLib 在
    //   Sec 写入 CHDD 导出区顶部（magic "CHSM"），此处只打印 RAM 快照：
    //   pre/post validSMRs、S2CR[0]（未命中流默认项）、UFS(0x60)/MDP(0x1c00)
    //   各自 S2CR 类型——直接裁决 >4GB DMA 的 SMMU 嫌疑。
    //   iter3.31：stash 迁至 UEFI_Log 区 0x81CE4000+0x8000（run#65 根因：
    //   原址在 Display_Reserved 内，被 Sec 的 ClearFrameBuffer ZeroMem 抹
    //   掉——照片报 "stash ABSENT"）。ShotTag 拍照标记同批上线。
    //   iter3.33：stash v2（+0xC0 块：SD/USB/CAM/X480 post S2CR +
    //   BYPASSED/KEPT 计数）；Sec 端曾试外科 per-stream BYPASS——run#68/69
    //   实证 S2CR TYPE=1 非全bypass（S1走零页表）→ 900E，iter3.34 回退
    //   detach 语义；计数打印保留，预期 0/0（回归证据）。
    UINTN   Stash = (LogReg != NULL) ? (UINTN)LogReg->Address + 0x8000 : 0;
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
      // pre: St[6]=valid St[7]=S2CR0 St[8]=UFS St[9]=MDP；post: 26/27/28/29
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
      // S2CR 类型解码：0=S2 翻译 1=BYPASS 2=FAULT；0xFFFFFFFF＝无该流 SMR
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
      // iter3.37 探针：ABL CB0（UFS bank）配置 + L1 表走查（stash v3）。
      //   +0xE0 CR=St[56] TCR=St[57] TTBR0=St[58](lo)/St[59](hi)；+0xDC
      //   FLAGS=St[55]（bit0=CR bit1=TCR bit2/3=TTBR0lo/hi bit4=L1 sane
      //   bit5=walk完）；iter3.39：+0xF0 CB0off=St[60] / +0xF4 首故障寄存器
      //   =St[61]（0=CR 1=TCR 2/3=TTBR0 0xFF=无）/ +0xF8 候选可响应位图
      //   =St[62]（bit0-5 = 偏移 0x8000/0x10000/0x20000/0x40000/0x80000/
      //   0x100000 的 CR 可读，bit7 = ID1 派生偏移可读）；
      //   +0x100 L1[i]：lo=St[64+i*2] hi=St[65+i*2]，i=0..63。
      //   打印 L1[0..3] 与 L1[32..35]——判 ABL 粒度（1GB block vs L2 表）
      //   与 >4GB 是否已有 identity 项，iter3.40 据此打补丁。
      Tmp[0] = L'\0';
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
      // ---- iter3.40 新增：SMR/S2CR 原值 + CB 头块 + 全 bank 扫描 ----
      //   St[192..207]=SMR[0..15]，St[208..223]=S2CR[0..15]，
      //   St[224..239]=前 4 个 0x1000 块 {CR,TCR,TTBR0lo,TTBR0hi}，
      //   St[240..242]=M=1 位图，St[243..245]=TTBR0≠0 位图，
      //   St[246]=活跃 bank 索引，St[247..249]=其 CR/TTBR0lo/hi，
      //   St[250]=M=1 计数，St[251]=TTBR0≠0 计数，St[252]=NumCB。
      {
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
      // iter3.78 +0x400 块：UFS coherent identity（sheng g735 配方）结果。
      //   St[256]=CR0 pre, St[257]=CR0 post, St[258]=Cb, St[259]=Slot(|0x10000
      //   =新建 SMR), St[260]=S2CR post, St[261]=GFSR, St[262]=flags
      //   (bit1=槽, bit0=CB, bit2=已编程, bit3=CR0 被我们置位, bit4=SMR 新建)。
      //   期望：flags=0xF 或 0x1F，CR0 post bit0/bit4/bit5=1，S2CR post=Cb。
      {
        Tmp[0] = L'\0';
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  COH CR0pre=");
        FmtHex32(Hex, St[256]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" CR0post=");
        FmtHex32(Hex, St[257]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" Cb=");
        FmtHex32(Hex, St[258]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" Slot=");
        FmtHex32(Hex, St[259]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" S2CR=");
        FmtHex32(Hex, St[260]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" GFSR=");
        FmtHex32(Hex, St[261]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" flags=");
        FmtHex32(Hex, St[262]); StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
        Line(Tmp);
        LogAscii("  COH CR0pre="); LogHex32(St[256]);
        LogAscii(" CR0post=");     LogHex32(St[257]);
        LogAscii(" Cb=");          LogHex32(St[258]);
        LogAscii(" Slot=");        LogHex32(St[259]);
        LogAscii(" S2CR=");        LogHex32(St[260]);
        LogAscii(" GFSR=");        LogHex32(St[261]);
        LogAscii(" flags=");       LogHex32(St[262]);
        LogAscii("\n");
      }
    } else {
      Line(L"  stash ABSENT (CHSM magic not found - Sec stash not written)\n");
      LogAscii("  stash ABSENT\n");
    }
  }
  {
    // [5d] UFS HC 寄存器窗口（iter3.30）：sticky 错误码（UECDL/UECDME/UECDB/
    //   UECRD 等）保留 bootmgr 时代 ScsiDiskRead10: Check Condition 的现场。
    //   窗口双证：dt-live（ufshc@1d84000）+ DXE 活体（CaiHongUfsHc 与
    //   UfsPassThruDxe 全程 MMIO 该基址，FAT 挂载成功即证）。
    DumpWindow(&mUfsHcWindow);
    // iter3.31 解码行：偏移取自本机活体工作的 CaiHongUfsHc（IS=0x20/
    //   IE=0x24/HCS=0x30/HCE=0x34——该驱动已跑通 FAT 挂载，偏移即地面真值）。
    //   IS!=0 即 sticky 中断（bootmgr 时代 UIC 错误的直接物证）。
    ShotTag("[5d] UFS sticky errors");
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

  // ---------- 6. USB 只读地面真值（iter3.51，预工作批 #157）----------
  //   窗口双证：DT 逐字地址（实时导出-20261218/live-fdt）+ Android 活体 sysfs
  //   （mode=peripheral/speed=super-speed/udc=configured/GDSC enabled/IRQ 340
  //   GSIV 0xA5）+ MemoryMapLib 已映射（USB 区含 QSCRATCH；PERIPH_SS 含双 PHY）。
  //   EUD 0x0C278000 未映射=不加（同 rm9 跳过）。全段只读，零写（XPU 墙纪律：
  //   CaiHongUsbPhy iter3.47 崩溃根因=写 GDSC/TCSR/PHY；只读不受影响）。
  Banner("USB DWC3/PHY REGISTER WINDOWS (read-only ground truth)");
  Line(L"[6] USB GROUND TRUTH (ssusb/dwc3/QSCRATCH/eUSB2/QMP; read-only)\n");
  LogAscii("[6] USB GROUND TRUTH\n");
  for (i = 0; i < sizeof(mUsbWindows) / sizeof(mUsbWindows[0]); i++) {
    DumpWindow(&mUsbWindows[i]);
  }
  {
    // [6a] DWC3 核心裁决行（iter3.52 地址修正 + s23urs 已验证偏移）：
    //   根因：iter3.51 把 DWC3 窗口基址误写成 0x0A6C1xx（漏一个 0），落在 USB 区
    //   0x0A600000-0x0A700000 之外的低端受保护内存 → 同步外部异常 → 整机卡死
    //   （用户拍照 20261230：Synchronous Exception at 0x199CB6C，卡在 [6] 窗口1）。
    //   正确基址 0x0A600000（s23urs_seq.h S23URS_PA_DWC3 / URS_MIGRATION_PLAN），
    //   GCTL=0x0A60C110、DCTL=0x0A60C704、DSTS=0x0A60C70C 取自可正常工作的
    //   WoA 驱动 s23urs.c（同款高通 USB IP）。丢弃未经证实的 GSNPSID@0xC120/
    //   GSTS@0xC160（仅见于调研草稿，s23urs 用 DSTS@0xC70C 取状态，无 GSTS）。
    //   0xFFFFFFFF=窗口未解码（域未上电/XPU）；能读出有效值=域已上电，U1/U2 解冻。
    UINT32 Gctl   = Rd32 (0x0A60C110);
    UINT32 Dctl   = Rd32 (0x0A60C704);
    UINT32 Dsts   = Rd32 (0x0A60C70C);
    UINT32 Prtcap = (Gctl >> 12) & 0x3U;
    ShotTag("[6a] DWC3 GCTL/DCTL/DSTS verdict (s23urs-verified offsets)");
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  GCTL=");
    FmtHex32(Hex, Gctl);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  PRTCAPDIR=");
    FmtHex32(Hex, Prtcap);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]),
            (Gctl == 0xFFFFFFFFU) ? L"  WINDOW-UNDECODED (domain off/XPU)\n"
                                  : L"  (0=Device 1=Host 2=OTG; live baseline=Device)\n");
    Line(Tmp);
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  DCTL=");
    FmtHex32(Hex, Dctl);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  (DWC3 device control; s23urs@0x0A60C704)\n");
    Line(Tmp);
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  DSTS=");
    FmtHex32(Hex, Dsts);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  (DWC3 device status; s23urs@0x0A60C70C)\n");
    Line(Tmp);
    LogAscii("  USB6a GCTL="); LogHex32(Gctl);
    LogAscii(" PRTCAPDIR="); LogHex32(Prtcap);
    LogAscii(" DCTL="); LogHex32(Dctl);
    LogAscii(" DSTS="); LogHex32(Dsts);
    LogAscii("\n");
  }
  PageMaybe();

  // ---------- 6w. WRITE ADJUDICATION（U1/U2 可行性，no-op 写，用户值守）----------
  //   no-op 写=把刚读到的原值写回：零状态改变，但触发 TrustZone 写检查。
  //   不异常=写路径放行（可写）；异常=锁死（同 iter3.47）。每测先上屏再写，
  //   卡死时最后一行即被锁寄存器（用户拍照）。GCC/TCSR 已证实锁死，不测。
#if CH_USB_WRITE_PROBES_ENABLE
  Banner("USB WRITE ADJUDICATION (no-op write tests)");
  Line(L"[6w] WRITE ADJUDICATION (no-op: write orig back; fault=TZ-locked)\n");
  LogAscii("[6w] WRITE ADJUDICATION\n");
  for (i = 0; i < sizeof(mUsbWriteTests) / sizeof(mUsbWriteTests[0]); i++) {
    UINT32 Orig;
    UINT32 Rb;
    CHAR16 NameW[48];
    UINTN  k;
    Orig = Rd32 (mUsbWriteTests[i].Addr);
    NameW[0] = L'\0';
    for (k = 0; mUsbWriteTests[i].Name[k] != '\0' && k < 40; k++) {
      NameW[k] = (CHAR16)mUsbWriteTests[i].Name[k];
    }
    NameW[k] = L'\0';
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  [6w] TEST ");
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), NameW);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" @");
    FmtHex32(Hex, mUsbWriteTests[i].Addr);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" orig=");
    FmtHex32(Hex, Orig);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  writing orig back...\n");
    Line(Tmp);
    LogAscii("  [6w] TEST ");
    LogAscii(mUsbWriteTests[i].Name);
    LogAscii(" @");
    LogHex32(mUsbWriteTests[i].Addr);
    LogAscii(" orig=");
    LogHex32(Orig);
    LogAscii(" writing orig back...\n");
    Wr32 (mUsbWriteTests[i].Addr, Orig);
    Rb = Rd32 (mUsbWriteTests[i].Addr);
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"    -> readback=");
    FmtHex32(Hex, Rb);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]),
            (Rb == Orig) ? L"  WRITE-OK (no TZ fault)\n"
                         : L"  VALUE-CHANGED?!\n");
    Line(Tmp);
    LogAscii("    -> readback=");
    LogHex32(Rb);
    LogAscii((Rb == Orig) ? " WRITE-OK\n" : " VALUE-CHANGED?!\n");
  }
  Line(L"\n");

  // ---------- 6x. U1 PHY REPLAY（data-path-only 写序列，用户值守） ----------
  //   回放 = 安卓开机 PHY 初始化序列（rm9 同 SoC 实证轨迹，UsbReplayTables.h
  //   逐字提取）：eUSB2 28 对 + QMP 176 对（中段 165 对 = 本机 DT
  //   qcom,qmp-phy-init-seq 逐字，2026-12-30 对账全等）+ QSCRATCH HS_PHY_CTRL
  //   rm9 设备模式值 0x10100000。GCC/TCSR 时钟步骤与 BCR 复位脉冲已证实锁死
  //   （iter3.47），全部跳过 = "data-path-only 回放"。冻结取证：每写先上屏
  //   再写，卡死时最后一行 = 正在写的寄存器；每写后读回，不符 = DROPPED 行。
  //   PCS_STATUS@QMP+0x1C14 = 链路锁定观测点（rm9 语义 bit0=0 ready；但序列前
  //   默认样式 0x86868686 bit0 亦为 0，故裁决 = "较默认值改变 且 bit0=0"）。
  {
    UINTN  n;
    UINTN  t;
    UINT32 St;
    UINT32 PrePcs;
    UINT32 PreHs;
    UINT32 PreSs;
    UINT32 Rb;

    Banner("USB PHY REPLAY U1 (data-path-only, GCC/TCSR skipped)");
    Line(L"[6x] U1 PHY REPLAY: eUSB2(28)+QMP(176)+QSCRATCH; GCC/TCSR/BCR skipped (TZ-locked)\n");
    LogAscii("[6x] U1 PHY REPLAY (data-path-only)\n");

    PreHs  = Rd32 (0x0A6F8810U);
    PreSs  = Rd32 (0x0A6F8830U);
    PrePcs = Rd32 (0x088E9C14U);
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  baseline HS_PHY_CTRL=");
    FmtHex32(Hex, PreHs);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" SS_PHY_CTRL=");
    FmtHex32(Hex, PreSs);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" PCS=");
    FmtHex32(Hex, PrePcs);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
    Line(Tmp);
    LogAscii("  baseline HS=");
    LogHex32N(PreHs);
    LogAscii(" SS=");
    LogHex32N(PreSs);
    LogAscii(" PCS=");
    LogHex32N(PrePcs);
    LogAscii("\n");

    // E1: eUSB2 HS PHY 表（rm9 顺序，28 写，基址 0x088E3000）
    Line(L"[6x] E1: eUSB2 table replay (28 writes)...\n");
    LogAscii("[6x] E1 eUSB2 replay (28)\n");
    for (n = 0; n < sizeof(mUrEusb2Replay) / sizeof(mUrEusb2Replay[0]); n++) {
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  [6x] E1 eUSB2 +");
      FmtHex32(Hex, mUrEusb2Replay[n][0]);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" <= ");
      FmtHex32(Hex, mUrEusb2Replay[n][1]);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      LogAscii("  [6x] E1 eUSB2 +");
      LogHex32N(mUrEusb2Replay[n][0]);
      LogAscii(" <= ");
      LogHex32N(mUrEusb2Replay[n][1]);
      LogAscii("\n");
      Wr32 (0x088E3000U + mUrEusb2Replay[n][0], mUrEusb2Replay[n][1]);
      Rb = Rd32 (0x088E3000U + mUrEusb2Replay[n][0]);
      if (Rb != mUrEusb2Replay[n][1]) {
        Line(L"    [6x] DROPPED? readback mismatch\n");
        LogAscii("    [6x] DROPPED? rb=");
        LogHex32N(Rb);
        LogAscii("\n");
      }
    }
    gBS->Stall (400);
    PageMaybe ();

    // E2: QMP SS PHY 表（rm9 顺序，176 写，基址 0x088E8000；中段 165 = DT 逐字）
    Line(L"[6x] E2: QMP table replay (176 writes)...\n");
    LogAscii("[6x] E2 QMP replay (176)\n");
    for (n = 0; n < sizeof(mUrQmpReplay) / sizeof(mUrQmpReplay[0]); n++) {
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  [6x] E2 QMP +");
      FmtHex32(Hex, mUrQmpReplay[n][0]);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" <= ");
      FmtHex32(Hex, mUrQmpReplay[n][1]);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      LogAscii("  [6x] E2 QMP +");
      LogHex32N(mUrQmpReplay[n][0]);
      LogAscii(" <= ");
      LogHex32N(mUrQmpReplay[n][1]);
      LogAscii("\n");
      Wr32 (0x088E8000U + mUrQmpReplay[n][0], mUrQmpReplay[n][1]);
      Rb = Rd32 (0x088E8000U + mUrQmpReplay[n][0]);
      if (Rb != mUrQmpReplay[n][1]) {
        Line(L"    [6x] DROPPED? readback mismatch\n");
        LogAscii("    [6x] DROPPED? rb=");
        LogHex32N(Rb);
        LogAscii("\n");
      }
    }
    PageMaybe ();

    // E3: QSCRATCH HS_PHY_CTRL <- rm9 设备模式值（解码文档 §3：U1 直接可用）
    Line(L"[6x] E3: QSCRATCH HS_PHY_CTRL <- 0x10100000 (rm9 device-mode)...\n");
    LogAscii("[6x] E3 QSCRATCH HS_PHY_CTRL <- rm9 device-mode 0x10100000\n");
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  [6x] E3 HS_PHY_CTRL orig=");
    FmtHex32(Hex, PreHs);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  writing 0x10100000...\n");
    Line(Tmp);
    LogAscii("  [6x] E3 HS_PHY_CTRL orig=");
    LogHex32N(PreHs);
    LogAscii(" writing 0x10100000\n");
    Wr32 (0x0A6F8810U, 0x10100000U);
    Rb = Rd32 (0x0A6F8810U);
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"    -> readback=");
    FmtHex32(Hex, Rb);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]),
            (Rb == 0x10100000U) ? L"  WRITE-OK\n" : L"  MISMATCH?!\n");
    Line(Tmp);
    LogAscii("    -> readback=");
    LogHex32N(Rb);
    LogAscii((Rb == 0x10100000U) ? " WRITE-OK\n" : " MISMATCH?!\n");

    // E4: PCS_STATUS 轮询（rm9：bit0=0 ready；30 x 20ms；早退 = 较默认值改变且 ready）
    Line(L"[6x] E4: PCS_STATUS poll (QMP+0x1C14, 30x20ms)...\n");
    LogAscii("[6x] E4 PCS_STATUS poll (30x20ms)\n");
    for (t = 0; t < 30; t++) {
      St = Rd32 (0x088E9C14U);
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  [6x] E4 poll ");
      FmtHex32(Hex, (UINT32)t);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" PCS=");
      FmtHex32(Hex, St);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      LogAscii("  [6x] E4 poll ");
      LogHex32N((UINT32)t);
      LogAscii(" PCS=");
      LogHex32N(St);
      LogAscii("\n");
      if ((St != PrePcs) && ((St & 1U) == 0U)) {
        break;
      }
      gBS->Stall (20000);
    }

    // 裁决 + 副作用汇总
    ShotTag("U1 PHY REPLAY verdict");
    St = Rd32 (0x088E9C14U);
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  PCS final=");
    FmtHex32(Hex, St);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" baseline=");
    FmtHex32(Hex, PrePcs);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" bit0=");
    FmtHex32(Hex, St & 1U);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
    Line(Tmp);
    LogAscii("  PCS final=");
    LogHex32N(St);
    LogAscii(" baseline=");
    LogHex32N(PrePcs);
    LogAscii(" bit0=");
    LogHex32N(St & 1U);
    LogAscii("\n");
    if ((St != PrePcs) && ((St & 1U) == 0U)) {
      Line(L"  VERDICT: PCS-RESPONSIVE+READY (data-path-only replay locked SS PHY)\n");
      LogAscii("  VERDICT: PCS-RESPONSIVE+READY\n");
    } else if (St != PrePcs) {
      Line(L"  VERDICT: PCS-RESPONSIVE (bit0=1 busy/other, link not settled)\n");
      LogAscii("  VERDICT: PCS-RESPONSIVE-BUSY\n");
    } else {
      Line(L"  VERDICT: PCS-SILENT (no lock; clock-enable or reset-write gap suspect)\n");
      LogAscii("  VERDICT: PCS-SILENT\n");
    }

    // 副作用检查：DWC3 应未被触碰；关键寄存器终值登记
    {
      UINT32 Gctl2;
      UINT32 Dsts2;
      UINT32 Eu54;
      UINT32 Eu134;
      UINT32 Hs2;
      UINT32 Ss2;
      Gctl2 = Rd32 (0x0A60C110U);
      Dsts2 = Rd32 (0x0A60C70CU);
      Eu54  = Rd32 (0x088E3054U);
      Eu134 = Rd32 (0x088E3134U);
      Hs2   = Rd32 (0x0A6F8810U);
      Ss2   = Rd32 (0x0A6F8830U);
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  summary DWC3 GCTL=");
      FmtHex32(Hex, Gctl2);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" DSTS=");
      FmtHex32(Hex, Dsts2);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" (side-effect check)\n");
      Line(Tmp);
      LogAscii("  summary DWC3 GCTL=");
      LogHex32N(Gctl2);
      LogAscii(" DSTS=");
      LogHex32N(Dsts2);
      LogAscii("\n");
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  summary eUSB2 +0x54=");
      FmtHex32(Hex, Eu54);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" +0x134=");
      FmtHex32(Hex, Eu134);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  summary QSCRATCH HS=");
      FmtHex32(Hex, Hs2);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), Hex);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" SS=");
      FmtHex32(Hex, Ss2);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      LogAscii("  summary eUSB2 +0x54=");
      LogHex32N(Eu54);
      LogAscii(" +0x134=");
      LogHex32N(Eu134);
      LogAscii(" QSCRATCH HS=");
      LogHex32N(Hs2);
      LogAscii(" SS=");
      LogHex32N(Ss2);
      LogAscii("\n");
    }
  }

  // ---------- 6y. Path A RPMH 探针（CurrentEL 裁决 + RSC/cmd-db/TME 活性，用户值守） ----------
  //   背景（DT 实时导出 20261218 裁决，2026-12-30）：sm8650 USB PHY 时钟无
  //   RPMH/TME 路径——soc 下 30+ 个 qcom,gdsc@ GCC 直写节点（安卓内核直接
  //   写），rsc@17a00000 的 rpmh-regulator-* 均为 PMIC 稳压器。故本节不指望
  //   救活 UEFI 原生 PHY init，价值 = 证据链补全 + EL 模型裁决：
  //   (1) CurrentEL（MRS，CurrentEl.S）：DXE=EL1 => GCC 墙为 EL1 专属，
  //       Windows 内核（EL2）可直写 GCC => Path B（Windows 侧 PHY 驱动，
  //       rm9 配方逐字）可行；DXE=EL2 => 墙非 EL 基，Path B 存疑。
  //   (2) 保留 RAM 区读+no-op 写（写回原值；TME 区有 UEFI_Log 0x81CE4000
  //       阳性对照）；RSC 三 DRV 只读（TCS 状态寄存器不写）。
  //   每项先上屏再读/写，冻结取证同 [6w]；不写 GCC/TCSR（已知锁死）。
  {
    UINTN         El;
    UINTN         ElVal;
    UINTN         y;
    UINTN         w;
    UINT32        V[4];
    UINT32        Rb;
    CONST CHAR16 *ElTxt;
    CONST CHAR8  *ElTxtA;

    Banner("PATH A RPMH PROBE (CurrentEL + RSC/cmd-db/TME)");
    Line(L"[6y] PATH A RPMH PROBE: CurrentEL + RSC/cmd-db/TME adjudication\n");
    LogAscii("[6y] PATH A RPMH PROBE\n");

    // (1) CurrentEL 决定性测量（MRS；CurrentEl.S）
    El    = CaiHongReadCurrentEl ();
    ElVal = (El >> 2) & 0x3;
    if (ElVal == 1) {
      ElTxt  = L"EL1 (GCC wall = EL1-specific)";
      ElTxtA = "EL1 (GCC wall = EL1-specific)";
    } else if (ElVal == 2) {
      ElTxt  = L"EL2 (GCC wall NOT EL-based)";
      ElTxtA = "EL2 (GCC wall NOT EL-based)";
    } else {
      ElTxt  = L"EL?(unexpected raw value)";
      ElTxtA = "EL?(unexpected raw value)";
    }
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  [6y] CurrentEL raw=");
    FmtHex32(Hex, (UINT32)El);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  = ");
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), ElTxt);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
    Line(Tmp);
    LogAscii("  [6y] CurrentEL raw=");
    LogHex32N((UINT32)El);
    LogAscii("  = ");
    LogAscii(ElTxtA);
    LogAscii("\n");

    // 阳性对照：QSCRATCH HS_PHY_CTRL（[6w] 已证可读可写）——探针机制活性
    Rb = Rd32 (0x0A6F8810U);
    Tmp[0] = L'\0';
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  [6y] CTRL QSCRATCH HS_PHY_CTRL=");
    FmtHex32(Hex, Rb);
    StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  (probe-alive control)\n");
    Line(Tmp);
    LogAscii("  [6y] CTRL QSCRATCH HS_PHY_CTRL=");
    LogHex32N(Rb);
    LogAscii(" (probe-alive control)\n");

    // (2) 各区域：4 字读（先上屏再读 = 冻结取证）；Write=TRUE 加 no-op 写
    for (y = 0; y < sizeof(mYProbeTargets) / sizeof(mYProbeTargets[0]); y++) {
      CHAR16 NameW[48];
      UINTN  k;
      NameW[0] = L'\0';
      for (k = 0; mYProbeTargets[y].Name[k] != '\0' && k < 40; k++) {
        NameW[k] = (CHAR16)mYProbeTargets[y].Name[k];
      }
      NameW[k] = L'\0';
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"  [6y] READ ");
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), NameW);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" @");
      FmtHex32(Hex, mYProbeTargets[y].Addr);
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]),
              mYProbeTargets[y].Write ? L" + no-op write...\n" : L" (read-only)\n");
      Line(Tmp);
      LogAscii("  [6y] READ ");
      LogAscii(mYProbeTargets[y].Name);
      LogAscii(" @");
      LogHex32(mYProbeTargets[y].Addr);
      LogAscii(mYProbeTargets[y].Write ? " + no-op write\n" : " (read-only)\n");

      for (w = 0; w < 4; w++) {
        V[w] = Rd32 (mYProbeTargets[y].Addr + (UINTN)w * 4);
      }
      Tmp[0] = L'\0';
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"    [6y]   w0..w3 =");
      for (w = 0; w < 4; w++) {
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L" ");
        FmtHex32(Hex, V[w]);
      }
      StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"\n");
      Line(Tmp);
      LogAscii("    [6y]   w0..w3 =");
      for (w = 0; w < 4; w++) {
        LogAscii(" ");
        LogHex32N(V[w]);
      }
      LogAscii("\n");

      if (mYProbeTargets[y].Write) {
        Tmp[0] = L'\0';
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"    [6y]   no-op write w0 back (orig)...");
        Line(Tmp);
        LogAscii("    [6y]   no-op write w0 back (orig)... ");
        Wr32 (mYProbeTargets[y].Addr, V[0]);
        Rb = Rd32 (mYProbeTargets[y].Addr);
        Tmp[0] = L'\0';
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]), L"    [6y]   -> readback=");
        FmtHex32(Hex, Rb);
        StrCatS(Tmp, sizeof(Tmp) / sizeof(Tmp[0]),
                (Rb == V[0]) ? L"  WRITE-OK\n" : L"  VALUE-CHANGED?!\n");
        Line(Tmp);
        LogAscii("    [6y]   -> readback=");
        LogHex32N(Rb);
        LogAscii((Rb == V[0]) ? " WRITE-OK\n" : " VALUE-CHANGED?!\n");
      }
    }
    gBS->Stall (400);
    PageMaybe ();

    // 裁决（拍照标记 + EL 结论复述；区域可达性 = 上方各 READ 行全部出现）
    ShotTag("RPMH PROBE verdict");
    if (ElVal == 1) {
      Line(L"  VERDICT: DXE=EL1 => GCC wall EL1-specific (Android kernel EL2 writes fine)\n");
      Line(L"  Path B viable: Windows kernel (EL2) runs rm9 GCC recipe verbatim\n");
      LogAscii("  VERDICT: DXE=EL1 => GCC wall EL1-specific\n");
      LogAscii("  Path B viable: Win kernel (EL2) rm9 recipe verbatim\n");
    } else if (ElVal == 2) {
      Line(L"  VERDICT: DXE=EL2 => wall NOT EL-based => Path B suspect\n");
      Line(L"  (Android kernel also EL2-NS yet writes GCC: look for XPU master config)\n");
      LogAscii("  VERDICT: DXE=EL2 => wall NOT EL-based => Path B suspect\n");
    } else {
      Line(L"  VERDICT: CurrentEL unexpected raw value -- inspect raw line above\n");
      LogAscii("  VERDICT: CurrentEL unexpected\n");
    }
    Line(L"  (all [6y] READ lines printed = regions accessible from DXE; fault = last line)\n");
    LogAscii("  (all READ lines printed = accessible; fault = last line on screen)\n");
  }

  // ---------- 7. 外设段 ----------
#else
  Line(L"[6w]/[6x]/[6y] USB write probes SKIPPED (CH_USB_WRITE_PROBES_ENABLE=0); read-only only.\n");
  LogAscii("[6w]/[6x]/[6y] USB write probes SKIPPED (write probes disabled)\n");
#endif
  Banner("PERIPHERAL REGISTER WINDOWS");
  Line(L"[7] PERIPHERAL REGISTER DUMPS (deferred iter3.6 - pending live decode verify)\n");
  LogAscii("[7] PERIPHERAL REGISTER DUMPS\n");
  for (i = 0; i < sizeof(mPeriphWindows) / sizeof(mPeriphWindows[0]); i++) {
    DumpWindow(&mPeriphWindows[i]);
  }

  // ---------- 8. UEFI_Log 区摘要 ----------
  if (LogReg != NULL) {
    UINT8 *p = (UINT8 *)(UINTN)LogReg->Address;
    if (p != NULL) {
      CopyMem(p, "CHLG v1 caihong-diag summary\n", 29);
      Line(L"[8] summary also written to UEFI_Log @0x81CE4000 (magic CHLG)\n");
      LogAscii("summary written to UEFI_Log region\n");
    }
  }

  // ---------- 9. 结束页（停留，不自动翻页） ----------
  Banner("END");
  Line(L"[9] DIAGNOSTIC EXPORT LOCATIONS\n");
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
  Line(L"  log tee: ESP \\caihong-log-NNN.txt (new file per boot; 2s timer + EoD + RTB flush)\n");
  Line(L"  no input channel in v1 (USB host/XHCI, serial, touch = vendor binaries)\n");
#if CH_USB_WRITE_PROBES_ENABLE
  Line(L"  [6w]/[6x]/[6y] wrote regs (adjudication+replay+RPMH-probe no-op); RAM-only.\n");
#else
  Line(L"  [6w]/[6x]/[6y] write probes DISABLED (CH_USB_WRITE_PROBES_ENABLE=0); read-only ground truth only.\n");
#endif

  // Keep the write-probe tables referenced in both guard states: with
  // CH_USB_WRITE_PROBES_ENABLE=0 their only users ([6w]/[6x]/[6y]) compile
  // out above, and these casts suppress -Wunused-const-variable warnings.
  (VOID)&mUsbWriteTests;
  (VOID)&mUrEusb2Replay;
  (VOID)&mUrQmpReplay;
  (VOID)&mYProbeTargets;

  if (mLogCursor != NULL) {
    LogAscii("END\n");
  }
  FlushLogToFile ();

  return EFI_SUCCESS;
}
