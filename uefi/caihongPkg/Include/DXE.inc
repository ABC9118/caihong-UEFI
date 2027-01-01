# caihong 诊断 UEFI — DXE 模块清单（阶段 1C 骨架）
#
# 全部为 Mu-Silicium/Mu_Basecore 树内开源模块（BSD-2-Clause-Patent）。
# 显示链路：USE_CUSTOM_DISPLAY_DRIVER=0 -> SiliciumPkg SimpleFbDxe
#   （GOP 覆盖 Display_Reserved 帧缓冲区，不重新初始化面板；
#   面板/MDSS/DSI 初始化为厂商二进制专属，见 README「已知缺口」）。
# USB：仅开源主机栈（UsbBus/UsbKb/UsbMassStorage）；XHCI 控制器初始化
#   （厂商 XhciDxe/UsbInitDxe）未包含，v1 真机上 USB 键盘预期不可用。
# Shell：Mu_Basecore 的 ShellPkg 为精简核心（无内置 Level 命令集），
# 诊断能力由 AcpiViewApp 补足。dp 动态命令迭代 3.7 起排除（真机证据
# evidence §O：派发末期 ASSERT [dpDynamicCommand] AutoGen.c(380)
# Status=Not Found——缺协议依赖，与 RamManagerDxe 同类；v1 无输入通道
# Shell 本身不可达，dp 对诊断零价值却阻塞 Bds 链）。
# 迭代 3.8（交叉比对审计批 0）：补 RealTimeClockRuntimeDxe（库类链
#   RealTimeClockLib=SiliciumNullPkg Null 实现，与 vayu 同 pin 范式一致）
#   与 CapsuleRuntimeDxe（DxeCapsuleLibNull）——开源零厂商依赖、vayu 在用；
#   FvSimpleFileSystemDxe 经核实不在 Mu_Basecore 裁剪树（Mu-Silicium 亦不带），
#   不补。
# 迭代 3.13（阶段 2 批 2，设备无关）：开源 UFS/SCSI 存储栈（CaiHongUfsHc
#   适配器 + UfsPassThru/ScsiBus/ScsiDisk）+ CaiHongSpmiKeys（SPMI observer
#   只读按键）+ 板级 Sec（FDT 保存）入链——详见 evidence §W。

  INF MdeModulePkg/Universal/DevicePathDxe/DevicePathDxe.inf

  INF MdeModulePkg/Universal/Disk/DiskIoDxe/DiskIoDxe.inf
  INF MdeModulePkg/Universal/Disk/PartitionDxe/PartitionDxe.inf
  INF MdeModulePkg/Universal/Disk/UnicodeCollation/EnglishDxe/EnglishDxe.inf

  INF FatPkg/EnhancedFatDxe/Fat.inf

  # 开源 UFS/SCSI 存储栈 + SPMI 按键（阶段 2 批 2；pad2-os 同设备组成
  # 镜像）：适配器在前（发布 HC 平台协议），上游栈随派发/连接绑定。
  INF caihongPkg/Drivers/CaiHongUfsHc/CaiHongUfsHc.inf
  INF MdeModulePkg/Bus/Ufs/UfsPassThruDxe/UfsPassThruDxe.inf
  INF MdeModulePkg/Bus/Scsi/ScsiBusDxe/ScsiBusDxe.inf
  INF MdeModulePkg/Bus/Scsi/ScsiDiskDxe/ScsiDiskDxe.inf
  INF caihongPkg/Drivers/CaiHongSpmiKeys/CaiHongSpmiKeys.inf

  # iter3.47 CaiHongUsbPhy DISABLED (iter3.48): direct DXE write to GCC/TCSR clock +
  #   QMP/eUSB2 PHY regs triggers a Synchronous External Abort on caihong (TrustZone/XPU
  #   locks these from non-secure EL1; rm9's RedMagic allowed it, OnePlus does not).
  #   Source kept at Drivers/CaiHongUsbPhy/ for a proper rewrite via the secure clock
  #   service (SMC/QSEE) or an XPU-unlock path - NOT raw MMIO from DXE.
  # INF caihongPkg/Drivers/CaiHongUsbPhy/CaiHongUsbPhy.inf

  # iter3.43：把 SEC 扫描到的 ABL live DTB（gFdtHobGuid HOB）发布为
  #   gFdtTableGuid 配置表，供 Windows Gunyah RM / clock / power 驱动读取
  #   per-boot capid（giulia 同 SoC 实证，run#80 黑屏候选根因）。
  INF caihongPkg/Drivers/FdtDxe/FdtDxe.inf

  # USB A-route: start ADSP through the device's own PIL implementation.
  # The two PEs and uefipil.cfg are byte-identical files extracted from the
  # stock OPD2404 stock_pl2.bin; provenance is in Binaries/PROVENANCE.md.
  INF caihongPkg/Binaries/QcomPkg/Drivers/PILProxyDxe/PILProxyDxe.inf
  INF caihongPkg/Binaries/QcomPkg/Drivers/PILDxe/PILDxe.inf
  INF caihongPkg/Drivers/CaiHongAdspPilDxe/CaiHongAdspPilDxe.inf

  INF MdeModulePkg/Universal/BdsDxe/BdsDxe.inf

  # HiiDatabase：DXE.inc 链外由 SiliciumPkg/Extra.fdf.inc 引入的
  # SetupBrowserDxe/BootManagerMenuApp/MsBootPolicy 依赖 HII 数据库协议；
  # 上游 giulia APRIORI 同样包含它（开源子集补齐）。
  INF MdeModulePkg/Universal/HiiDatabaseDxe/HiiDatabaseDxe.inf
  # 软件单调计数器（VariableRuntimeDxe 运行时服务需要，纯开源实现）
  INF EmbeddedPkg/EmbeddedMonotonicCounter/EmbeddedMonotonicCounter.inf

  INF EmbeddedPkg/SimpleTextInOutSerial/SimpleTextInOutSerial.inf
  # RTC（审计批 0 补项；RealTimeClockLib 链上映射 SiliciumNullPkg Null 实现，
  #   EFI_TIME 读时间能力以 Null 库为限——Windows bring-up 需要 RTC arch 协议成员）
  INF EmbeddedPkg/RealTimeClockRuntimeDxe/RealTimeClockRuntimeDxe.inf
  INF MdeModulePkg/Universal/PrintDxe/PrintDxe.inf
  INF MdeModulePkg/Universal/Console/ConPlatformDxe/ConPlatformDxe.inf
  INF MdeModulePkg/Universal/Console/ConSplitterDxe/ConSplitterDxe.inf
  INF MdeModulePkg/Universal/Console/GraphicsConsoleDxe/GraphicsConsoleDxe.inf

  # GOP（帧缓冲来自 MemoryMapLib 的 Display_Reserved 区域）
  INF SiliciumPkg/Drivers/SimpleFbDxe/SimpleFbDxe.inf

  # 迭代 3.3：APRIORI 核心集必须在本文件再列一遍。
# Mu 的 APRIORI 段只做 DXE 派发排序，GenFds 不把其中的 INF 打包进 FV
# （run#16 构建日志 GenFfs 直方图 = DRIVER x25 + APPLICATION x6 +
# SECURITY_CORE x1，无 EFI_FV_FILETYPE_DXE_CORE —— DxeMain 被编译链接
# 却从未进 FV，Sec 的 LoadDxeCoreFromFv 因此报 Not Found）。上游 giulia
# 的 DXE.inc 同样在 APRIORI.inc 之外重复列出这些模块。
  INF MdeModulePkg/Core/Dxe/DxeMain.inf
  INF MdeModulePkg/Universal/PCD/Dxe/Pcd.inf

  INF MdeModulePkg/Universal/ReportStatusCodeRouter/RuntimeDxe/ReportStatusCodeRouterRuntimeDxe.inf
  INF MdeModulePkg/Universal/StatusCodeHandler/RuntimeDxe/StatusCodeHandlerRuntimeDxe.inf
  INF MdeModulePkg/Core/RuntimeDxe/RuntimeDxe.inf
  INF ArmPkg/Drivers/CpuDxe/CpuDxe.inf
  INF ArmPkg/Drivers/ArmGicDxe/ArmGicDxe.inf
  INF EmbeddedPkg/MetronomeDxe/MetronomeDxe.inf
  INF ArmPkg/Drivers/TimerDxe/TimerDxe.inf

  INF MdeModulePkg/Universal/ResetSystemRuntimeDxe/ResetSystemRuntimeDxe.inf
  # Capsule（审计批 0 补项；链上 CapsuleLib=DxeCapsuleLibNull，vayu 同款）
  INF MdeModulePkg/Universal/CapsuleRuntimeDxe/CapsuleRuntimeDxe.inf
  INF MdeModulePkg/Universal/Variable/RuntimeDxe/VariableRuntimeDxe.inf
  INF MdeModulePkg/Universal/WatchdogTimerDxe/WatchdogTimer.inf
  INF MdeModulePkg/Universal/SecurityStubDxe/SecurityStubDxe.inf

  # 开源 USB 主机栈（无厂商 XHCI/PHY 初始化时为 inert）
  INF MdeModulePkg/Bus/Usb/UsbBusDxe/UsbBusDxe.inf
  INF MdeModulePkg/Bus/Usb/UsbKbDxe/UsbKbDxe.inf
  INF MdeModulePkg/Bus/Usb/UsbMassStorageDxe/UsbMassStorageDxe.inf

  # 诊断接口：UEFI Shell + ACPI 查看 + 设备路径树
  INF ShellPkg/Application/Shell/Shell.inf
  INF ShellPkg/Application/AcpiViewApp/AcpiViewApp.inf
  # 迭代 3.7 排除（evidence §O）：dp 派发末期缺协议 ASSERT 阻塞 Bds；
  # v1 无输入通道 Shell 不可达，dp 零诊断价值。
#INF ShellPkg/DynamicCommand/DpDynamicCommand/DpDynamicCommand.inf
