# caihong 诊断 UEFI — DXE 模块清单（阶段 1C 骨架）
#
# 全部为 Mu-Silicium/Mu_Basecore 树内开源模块（BSD-2-Clause-Patent）。
# 显示链路：USE_CUSTOM_DISPLAY_DRIVER=0 -> SiliciumPkg SimpleFbDxe
#   （GOP 覆盖 Display_Reserved 帧缓冲区，不重新初始化面板；
#   面板/MDSS/DSI 初始化为厂商二进制专属，见 README「已知缺口」）。
# USB：仅开源主机栈（UsbBus/UsbKb/UsbMassStorage）；XHCI 控制器初始化
#   （厂商 XhciDxe/UsbInitDxe）未包含，v1 真机上 USB 键盘预期不可用。
# Shell：Mu_Basecore 的 ShellPkg 为精简核心（无内置 Level 命令集），
#   诊断能力由 AcpiViewApp 与 dp 动态命令补足。

  INF MdeModulePkg/Universal/DevicePathDxe/DevicePathDxe.inf

  INF MdeModulePkg/Universal/Disk/DiskIoDxe/DiskIoDxe.inf
  INF MdeModulePkg/Universal/Disk/PartitionDxe/PartitionDxe.inf
  INF MdeModulePkg/Universal/Disk/UnicodeCollation/EnglishDxe/EnglishDxe.inf

  INF FatPkg/EnhancedFatDxe/Fat.inf

  INF MdeModulePkg/Universal/BdsDxe/BdsDxe.inf

  # HiiDatabase：DXE.inc 链外由 SiliciumPkg/Extra.fdf.inc 引入的
  # SetupBrowserDxe/BootManagerMenuApp/MsBootPolicy 依赖 HII 数据库协议；
  # 上游 giulia APRIORI 同样包含它（开源子集补齐）。
  INF MdeModulePkg/Universal/HiiDatabaseDxe/HiiDatabaseDxe.inf
  # 软件单调计数器（VariableRuntimeDxe 运行时服务需要，纯开源实现）
  INF EmbeddedPkg/EmbeddedMonotonicCounter/EmbeddedMonotonicCounter.inf

  INF EmbeddedPkg/SimpleTextInOutSerial/SimpleTextInOutSerial.inf
  INF MdeModulePkg/Universal/PrintDxe/PrintDxe.inf
  INF MdeModulePkg/Universal/Console/ConPlatformDxe/ConPlatformDxe.inf
  INF MdeModulePkg/Universal/Console/ConSplitterDxe/ConSplitterDxe.inf
  INF MdeModulePkg/Universal/Console/GraphicsConsoleDxe/GraphicsConsoleDxe.inf

  # GOP（帧缓冲来自 MemoryMapLib 的 Display_Reserved 区域）
  INF SiliciumPkg/Drivers/SimpleFbDxe/SimpleFbDxe.inf

  # 开源 USB 主机栈（无厂商 XHCI/PHY 初始化时为 inert）
  INF MdeModulePkg/Bus/Usb/UsbBusDxe/UsbBusDxe.inf
  INF MdeModulePkg/Bus/Usb/UsbKbDxe/UsbKbDxe.inf
  INF MdeModulePkg/Bus/Usb/UsbMassStorageDxe/UsbMassStorageDxe.inf

  # 诊断接口：UEFI Shell + ACPI 查看 + 设备路径树
  INF ShellPkg/Application/Shell/Shell.inf
  INF ShellPkg/Application/AcpiViewApp/AcpiViewApp.inf
  INF ShellPkg/DynamicCommand/DpDynamicCommand/DpDynamicCommand.inf
