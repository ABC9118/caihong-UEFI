##
#
#  Copyright (c) 2011 - 2022, ARM Limited. All rights reserved.
#  Copyright (c) 2014, Linaro Limited. All rights reserved.
#  Copyright (c) 2015 - 2020, Intel Corporation. All rights reserved.
#  Copyright (c) 2018, Bingxing Wang. All rights reserved.
#  Copyright (c) 2026, caihong-woa project. All rights reserved.
#
#  SPDX-License-Identifier: BSD-2-Clause-Patent
#
#  caihong（OnePlus Pad Pro，SM8650/Pineapple）诊断 UEFI 板级 DSC。
#  阶段 1C 骨架：只含开源模块；所有值带证据状态标注。
#  结构参考上游 Mu-Silicium giuliaPkg（同 SoC）与 BSD 许可边界，
#  不复制任何厂商专有二进制（详见 uefi/README.md）。
#
##

[Defines]
  PLATFORM_NAME                  = caihong
  PLATFORM_GUID                  = 42282B94-45A1-4AA6-A007-79EBE49FB54F
  PLATFORM_VERSION               = 0.1
  DSC_SPECIFICATION              = 0x00010005
  OUTPUT_DIRECTORY               = Build/caihongPkg
  SUPPORTED_ARCHITECTURES        = AARCH64
  BUILD_TARGETS                  = RELEASE|DEBUG
  SKUID_IDENTIFIER               = DEFAULT
  FLASH_DEFINITION               = caihongPkg/caihong.fdf
  USE_CUSTOM_DISPLAY_DRIVER      = 0

  #
  # 0 = SM8650-AA
  # 1 = SM8650-Q-AA
  # 2 = SM8650-AB
  # 3 = SM8650-Q-AB
  # 4 = SM8650-AC
  #
  # 本机 SoC 变体未确认（dt-candidate）；与上游 giulia 同取 2。
  #
  SOC_TYPE                       = 2

!include LanaiPkg/LanaiPkg.dsc.inc

[Defines]
  #
  # iter3.42 (run#79 真机裁决 + giulia 同 SoC 实证)：SM8650 无 ACTLR_EL1 errata。
  #   LanaiPkg.dsc.inc 从 SM8635/Lahaina 表集继承了 HAS_ACTLR_EL1_UNIMPLEMENTED_ERRATA=1，
  #   该 errata 把 winload/kernel 里每条 `mrs x?, actlr_el1` 改写成 `mov x?, #0`。
  #   ACTLR_EL1 bit6 是 Cortex-A720/X4 的 SMP 使能位——强制读 0 会让次级核在无 SMP
  #   状态下启动，Windows 一开多核就挂（run#79 正卡在 winload 末条 "Lock Capsule
  #   Interface" 之后，即内核起第二核处）。giulia（同款 SM8650，PE→cmd）设 0；本树
  #   所有新平台（Kaanapali/SM8750/Moorea/Napali）均为 0，仅 SM8635 家族为 1。
  #   必须在 !include 之后覆盖（后声明者生效）。
  #
  HAS_ACTLR_EL1_UNIMPLEMENTED_ERRATA = 0

[PcdsFixedAtBuild]
  #
  # ACPI 静态表存储文件 = caihongPkg/AcpiTables FILE_GUID（iter3.20）：
  # run#46 裁决——上游 AcpiPlatform.c L189 按本 PCD 的 GUID 在 FV 中定位
  # FREEFORM 文件（ACPITABLE Rule 产物），未设置时默认 GUID 找不到文件 →
  # 入口 EFI_ABORTED（表未安装）。字节序 = EFI_GUID packed（Data1 LE）。
  #
  gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiTableStorageFile|{ 0xC8, 0xA2, 0xE4, 0xB7, 0x15, 0x9F, 0x6B, 0x4E, 0x8A, 0x2D, 0x3C, 0x9F, 0x0E, 0x51, 0xD4, 0x7C }

  #
  # DDR Memory — dt-live（evidence/04 /memory reg；约 16GB）
  #
  gArmTokenSpaceGuid.PcdSystemMemoryBase|0x80000000

  #
  # UEFI Stack — uefi-gate 候选（giulia 布局，本机 DT 未确认）
  #
  gArmPlatformTokenSpaceGuid.PcdCPUCoresStackBase|0xA760D000
  gArmPlatformTokenSpaceGuid.PcdCPUCorePrimaryStackSize|0x40000

  #
  # SMBIOS — 中性诊断字符串，不冒充原厂标识
  #
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemManufacturer|"caihong-woa"
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemRetailModel|"caihong diagnostic"
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemModel|"caihong diagnostic"
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemRetailSku|"diagnostic"
  gSiliciumPkgTokenSpaceGuid.PcdSmbiosSystemBoardModel|"diagnostic"

  #
  # Simple Frame Buffer — 面板分辨率 dt-lite
  # （csot_nt36532_2120_3000_dual_dsc_144hz，evidence/76、docs/hardware-baseline.md）
  #
  gSiliciumPkgTokenSpaceGuid.PcdFrameBufferWidth|3000
  gSiliciumPkgTokenSpaceGuid.PcdFrameBufferHeight|2120
  gSiliciumPkgTokenSpaceGuid.PcdFrameBufferColorDepth|32

  #
  # Platform PEI
  #
  gQcomPkgTokenSpaceGuid.PcdPlatformType|"LA"

  #
  # R3 菜单线（批 #102，2026-12-24；拍板①-⑧见 docs/r3-bds-bootmanager-impl.md
  #   与工作区 UEFI/R3-design-*.md）：下列 PCD 显式写链默认值 = 审计闭合。
  #   G4 ACPI 三件套活体已证无 OEM 校验（#85 forensics §4④）→ 保真对齐
  #   非功能必需（维持 R1 评估裁定）；值与链上默认逐字一致
  #   （LanaiPkg.dsc.inc L34-35、QcomPkg.dsc.inc L19、SiliciumPkg.dsc.inc
  #   L83/L89-91/L102——注意 PcdPlatformBootTimeOut 令牌空间是
  #   gEfiMdePkgTokenSpaceGuid，其余是 gEfiMdeModulePkgTokenSpaceGuid）。
  #
  gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemId|"QCOM  "
  gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemTableId|0x20202049414E414C
  gEfiMdeModulePkgTokenSpaceGuid.PcdAcpiDefaultOemRevision|0x00008650
  gEfiMdePkgTokenSpaceGuid.PcdPlatformBootTimeOut|3
  # GUI 批（2026-12-26）：菜单应用交换 = stock BootManagerMenuApp
  #   （0xDC5BC2EE-F267-954D-B1D5-F81B2039D11D，文本网格）→ CaiHongBootMenu
  #   （6F4E2A1C-3B5D-4E9A-8C1F-2B3D4E5F6071，GOP 自绘图形菜单；动作条目
  #   经 EfiBootManagerBoot 透明派发，CHSB2 只读信息行）。三条入口
  #   （PriorityBoot 音量上 / UnableToBoot 回落 / Boot#### 菜单项）全部经
  #   MsBootOptionsLibGetBootManagerMenu 消费本 PCD 自动重定向。
  #   stock 文本菜单应用仍驻 FD = 回滚形态（本行还原即回）。
  #   拍板⑤审计闭合模式沿用：显式写 = 防漂移；字节序 = packed LE。
  gEfiMdeModulePkgTokenSpaceGuid.PcdBootManagerMenuFile|{ 0x1C, 0x2A, 0x4E, 0x6F, 0x5D, 0x3B, 0x9A, 0x4E, 0x8C, 0x1F, 0x2B, 0x3D, 0x4E, 0x5F, 0x60, 0x71 }
  gEfiMdeModulePkgTokenSpaceGuid.PcdBootManagerInBootOrder|FALSE
  gEfiMdeModulePkgTokenSpaceGuid.PcdConInConnectOnDemand|TRUE
  gEfiMdeModulePkgTokenSpaceGuid.PcdEmuVariableNvModeEnable|TRUE
  # PE 模式（#157 staged）：PcdChPeModeTest=1 → MemoryMapLib 高段三行 Conv
  #   （PE ramdisk >4GB 连续块可落，#135 死结解除；run#85 同图形态）；=0 产品
  #   默认（iter3.75 Reserv 维持，完整 Windows storufs 直址）。仅诊断 FD 变体
  #   经 build-uefi.yml pe_mode 输入程序化翻 TRUE（前后打印审计）；本行
  #   FALSE = 审计闭合（拍板模式沿用 R3/GUI 批显式写链先例）。
  gCaihongPkgTokenSpaceGuid.PcdChPeModeTest|FALSE

[LibraryClasses]
  #
  # 板级内存/配置映射（本库自带，值见 MemoryMapLib.c / ConfigurationMapLib.c）
  #
  MemoryMapLib|caihongPkg/Library/MemoryMapLib/MemoryMapLib.inf
  ConfigurationMapLib|caihongPkg/Library/ConfigurationMapLib/ConfigurationMapLib.inf
  # UFS/SCSI 栈依赖（ScsiBusDxe/ScsiDiskDxe 消费 UefiScsiLib；mu_basecore
  # MdePkg 树保留该库——pad2-os DSC 同映射，直映射无需移植）。
  UefiScsiLib|MdePkg/Library/UefiScsiLib/UefiScsiLib.inf
  # SMBIOS 板级覆盖（iter3.51，P0）：QcomPkg SmBiosTableLib 依赖私有 Clock/DDRInfo/
  # ChipInfo 协议（本开源构建无厂商 DXE → Not Found，Type1/4/17 全缺）；本库用
  # caihong 真值直填：Family SM8650-AB、Type4 Max/Current 3302MHz、Type17 LPDDR5 8448MT/s。
  SmBiosTableLib|caihongPkg/Library/CaiHongSmBiosTableLib/CaiHongSmBiosTableLib.inf
  # RfsProtectionLib no-op（iter3.52，P1 降噪）：Qcom 版构造器每 boot 报
  # "PrepareRfsProtection: Failed to Locate SCM Protocol!"（缺私有 SCM 协议；无 modem 需求）。
  RfsProtectionLib|caihongPkg/Library/CaiHongRfsProtectionLib/CaiHongRfsProtectionLib.inf
  # RamManagerLib 板级覆盖（iter3.10）：开源 FdtRamManagerLib（BSD，移植自
  # conasg/pad2-os 同设备工程）——GetUsableMemoryRanges 从 ABL 保存的 FDT
  # 发现 RAM，替代厂商 RamManagerLib（其实现消费无开源发布方的 RAM Partition
  # Protocol，run#17 活体 ASSERT 根源）。无 Sec handoff HOB 时（1C 现状）
  # RamManagerDxe 入口优雅返回 EFI_NOT_FOUND（RamManager.c ManageRam：
  # cleanup 释放缓冲、无内存图副作用、DXE 派发继续）——1C 行为与 iter3.4
  # 排除时一致；阶段 2 Sec FDT 保存后自动激活全功能发现。
  RamManagerLib|caihongPkg/Library/FdtRamManagerLib/FdtRamManagerLib.inf

  # 注：LZMA 解压 scratch 修复不走板级 NULL| 库覆盖（重复 NULL 绑定会把 vendor
  # 库的 ExtractGuidedSectionLib 依赖相位失配地注入 DXE 模块——run#15 PrintDxe
  # 链接 PrePiExtractGuidedSectionLib 报 HobLib 符号未定义即此故）。改为构建时
  # 直接修补 Mu_Basecore 子模块的上游 LzmaDecompress.c（见 uefi/scripts/build.sh
  # 的 cp 步骤与 uefi/scripts/patched/LzmaDecompress.c，yake 0003 同源修复）。

  #
  # UEFI Shell（Mu_Basecore 的 ShellPkg 为精简核心；命令集受限，
  # 诊断命令靠 AcpiViewApp 与 dp 动态命令补足）
  #
  ShellLib|ShellPkg/Library/UefiShellLib/UefiShellLib.inf
  ShellCommandLib|ShellPkg/Library/UefiShellCommandLib/UefiShellCommandLib.inf
  HandleParsingLib|ShellPkg/Library/UefiHandleParsingLib/UefiHandleParsingLib.inf
  AcpiViewCommandLib|ShellPkg/Library/UefiShellAcpiViewCommandLib/UefiShellAcpiViewCommandLib.inf

  # iter3.50 (A): buffered DebugLib -> mirrors console into Log_Buffer ring @0xA7605000
  #   so the boot trace is readable via adb (\caihong-log.txt) instead of photos.
  #   GLOBAL change (every module links it). STAGED/OFF by default to keep the working
  #   PE build green. To activate: uncomment the next line, build, fastboot-boot-test.
  DebugLib|caihongPkg/Library/CaiHongDebugLib/CaiHongDebugLib.inf

  # R3 菜单线（批 #102）：fork Silicium BootManagerLib → 板级覆盖
  #   PlatformBootManagerLib（DSC 键控覆盖同 MemoryMapLib 等先例模式）。
  #   保留 stock BDS 行为 + 安装 EDKII_PLATFORM_BOOT_MANAGER_PROTOCOL
  #   （RefreshAllBootOptions 钩子注册 Android/Windows-default 动作条目
  #   + Linux UKI 文件条目）+ 替换 UnableToBoot 为菜单回落。
  #   覆盖对象 = 全构建（仅 BdsDxe 消费该库类）。
  PlatformBootManagerLib|caihongPkg/Library/CaiHongPlatformBootManagerLib/CaiHongPlatformBootManagerLib.inf

[Components]
  # 板级模块全部来自上游 include 链：
  #   LanaiPkg.dsc.inc -> QcomPkg.dsc.inc -> SiliciumPkg.dsc.inc
  # 链上 [Components] 已覆盖 APRIORI/DXE/FDF 引用的全部开源模块
  # （DxeCore/Pcd/Cpu/Gic/Timer/Console/Disk/Fat/Bds/Smbios/RamManager/
  #   SimpleFb/MassStorage/UFLoader 等，含 HiiDatabaseDxe、
  #   EmbeddedMonotonicCounter、SetupBrowserDxe、BootManagerMenuApp）。
  # Mu 构建规则：FDF 引用的 INF 必须在 DSC [Components] 列出（否则 GenFds
  #   报 F001 "NOT found in DSC file"）。Shell 三件套是本板级为诊断能力
  #   自上游链之外新增的模块，必须在此显式声明。
  # 注意：DSC [Components] 条目是裸路径，不带 FDF 式的 "INF" 前缀
  #   （带前缀会被当作路径字面量 "INF" 而解析失败）。
  ShellPkg/Application/Shell/Shell.inf
  ShellPkg/Application/AcpiViewApp/AcpiViewApp.inf
  ShellPkg/DynamicCommand/DpDynamicCommand/DpDynamicCommand.inf
  # 只读诊断驱动（迭代 2）：开机自动运行（depex TRUE，FV 末尾），
  # GOP/内存表/配置表自检 + GIC/SMMU/PCIe ECAM/TLMM/MDSS/DSI/USB/UFS/SPMI/UART
  # 只读导出；屏幕分页轮游 + 内存区原始导出（详见该模块头注释）。
  caihongPkg/Applications/CaiHongDiag/CaiHongDiag.inf
  # R3 菜单线（批 #102）：默认系统设置薄应用（FV 驻留 UEFI_APPLICATION）——
  #   BDS 菜单动作条目（CATEGORY_APP，不进默认启动序列）选中后写合体
  #   boot 请求页 CHSB（boot_a/boot_b 双槽，扇区 73608 起 4KiB，三重门控
  #   + 回读校验）+ 暖重置。M4 = UEFI 侧 UFS 写活体验证载体。
  #   详见 docs/r3-bds-bootmanager-impl.md §3。
  caihongPkg/Applications/CaiHongSetDefault/CaiHongSetDefault.inf
  # GUI 批（2026-12-26）：图形启动菜单应用（GOP 自绘，卡片列表 + 超时进度
  #   条 + 键导航 + CHSB2 只读信息行；动作条目透明派发；无 GOP = 文本回落）。
  #   经 PcdBootManagerMenuFile 交换接管三条菜单入口（见 [PcdsFixedAtBuild]）。
  caihongPkg/Applications/CaiHongBootMenu/CaiHongBootMenu.inf
  # 阶段 2 批 2（设备无关准备，run#33 起）：开源 UFS/SCSI 存储栈 + SPMI
  # 按键 + 板级 Sec（ABL FDT 保存 + handoff HOB）。5 个上游模块在
  # Mu_Basecore pin（cfb93724）存在且可构建（UfsPassThru.h 为模块本地
  # 自包含头；ScsiBus/ScsiDisk 的 [Protocols] 令牌全由 MdePkg.dec 声明），
  # 链上 [Components] 未列（无 Silicium 平台用 UFS），按 Shell 三件套同模式
  # 显式声明。UefiScsiLib 消费见 [LibraryClasses] 映射。
  MdeModulePkg/Bus/Ufs/UfsPassThruDxe/UfsPassThruDxe.inf
  MdeModulePkg/Bus/Scsi/ScsiBusDxe/ScsiBusDxe.inf
  MdeModulePkg/Bus/Scsi/ScsiDiskDxe/ScsiDiskDxe.inf
  caihongPkg/Drivers/CaiHongUfsHc/CaiHongUfsHc.inf
  caihongPkg/Drivers/CaiHongSpmiKeys/CaiHongSpmiKeys.inf
  caihongPkg/Drivers/FdtDxe/FdtDxe.inf
  # USB A-route: stock PIL implementation plus the board-side slot and
  # partition bridge. See Binaries/PROVENANCE.md for exact extraction offsets.
  caihongPkg/Binaries/QcomPkg/Drivers/PILProxyDxe/PILProxyDxe.inf
  caihongPkg/Binaries/QcomPkg/Drivers/PILDxe/PILDxe.inf
  caihongPkg/Drivers/CaiHongAdspPilDxe/CaiHongAdspPilDxe.inf
  # iter3.48: CaiHongUsbPhy disabled (Synchronous Exception on XPU-locked clock regs; see DXE.inc note)
  # caihongPkg/Drivers/CaiHongUsbPhy/CaiHongUsbPhy.inf
  caihongPkg/Sec/Sec.inf
  # 板级 Sec 的 LZMA 强制链接（上游 SiliciumPkg.dsc.inc [Components] 同机制）：
  #   SiliciumPkg/Sec/Sec.inf { <LibraryClasses>
  #     NULL|MdeModulePkg/Library/LzmaCustomDecompressLib/LzmaCustomDecompressLib.inf }
  # 链上块键控上游 Sec 路径——板级 Sec 换路径后键不匹配，NULL| 强制链接丢失
  # → LzmaDecompressLibConstructor 不运行 → handler 表空 → Sec 停于 DecompressFirstFv
  # （run#38 真机实证：Decompress GetInfo Failed - Invalid Parameter）。
  caihongPkg/Sec/Sec.inf {
    <LibraryClasses>
      NULL|MdeModulePkg/Library/LzmaCustomDecompressLib/LzmaCustomDecompressLib.inf
      # iter3.30 重绑板级实例（run#62 后的定案）：
      #   - 跳过表改回 Lanai 原表 {0x1C00,0x1C01,0x1C04,0x1C06}——主线
      #     sm8650.dtsi 实证 0x1c00=MDP 显示流（Waipio 0x28xx 在 SM8650
      #     上一个都不存在，iter3.28 移植错误＝run#61 花屏/900E 根因）；
      #     上游 giuliaPkg 亦原样绑定 Lanai 共享实例。
      #   - 新增 Sec 阶段 SMMU 快照（detach 前后 validSMRs/S2CR 类型/
      #     UFS 0x60 与 MDP 0x1c00 的 S2CR）写入 CHDD 导出区顶部
      #     （magic CHSM）——run#62 实证 DXE 读 SMMU 寄存器总线异常，
      #     地面真值只能在 Sec 采集，DXE 只打印快照（[5c]）。
      PlatformSecLib|caihongPkg/Library/PlatformSecLib/PlatformSecLib.inf
  }
  #
  # 静态 ACPI 候选表（acpi/tdl、acpi/asl）按 stage1c 方案 §3.4 门控：
  # 取得真机 UEFI dump 之前不嵌入、不伪装成可启动 ACPI。
  #
  caihongPkg/AcpiTables/AcpiTables.inf
  # 批 1 启用（iter3.19）：真实表内容（live.fdt 事实 + Lenovo TB321FU 出厂参考），
  # 门控解除记录见 docs/stage2-prep.md §10；AcpiTableDxe/AcpiPlatformDxe 由链
  # SiliciumPkg.dsc.inc L495-496 声明，无需板级重复声明。
