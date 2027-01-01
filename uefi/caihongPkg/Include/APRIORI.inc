# caihong 诊断 UEFI — APRIORI DXE（阶段 1C 骨架）
#
# 除 USB A-route 为启动 ADSP 而引入的最小 Qualcomm PIL 文件集外，只含开源
# 模块。该文件集的来源与哈希见 Binaries/PROVENANCE.md。其他厂商驱动
# （EnvDxe/SmemDxe/ClockDxe/PmicDxe/UFSDxe/DisplayDxe/XhciDxe/ButtonsDxe
# 等）仍未复制、未打包。缺失厂商初始化对运行时的影响见
# uefi/caihongPkg/README.md「已知缺口」。
#
# 排序参照上游 giuliaPkg/Include/APRIORI.inc 的开源子集。

APRIORI DXE {
  INF MdeModulePkg/Core/Dxe/DxeMain.inf
  INF MdeModulePkg/Universal/PCD/Dxe/Pcd.inf
  # iter3.51 (P0): IortDtDxe dropped. Its only job is patching DT node
  # /soc/iort/NAMEDNODE_UFS_95MEM (CacheCoherency=1) in the XBL DT; caihong's
  # live DT (and the 1065-byte XBL FDT) has no such node -> "Failed to Find UFS
  # IORT Node!" + image start failed (Aborted) every boot. No functional loss.

  INF MdeModulePkg/Universal/ReportStatusCodeRouter/RuntimeDxe/ReportStatusCodeRouterRuntimeDxe.inf
  INF MdeModulePkg/Universal/StatusCodeHandler/RuntimeDxe/StatusCodeHandlerRuntimeDxe.inf
  INF MdeModulePkg/Core/RuntimeDxe/RuntimeDxe.inf
  INF ArmPkg/Drivers/CpuDxe/CpuDxe.inf
  INF ArmPkg/Drivers/ArmGicDxe/ArmGicDxe.inf
  INF EmbeddedPkg/MetronomeDxe/MetronomeDxe.inf
  INF ArmPkg/Drivers/TimerDxe/TimerDxe.inf

  INF MdeModulePkg/Universal/ResetSystemRuntimeDxe/ResetSystemRuntimeDxe.inf
  INF MdeModulePkg/Universal/Variable/RuntimeDxe/VariableRuntimeDxe.inf
  INF MdeModulePkg/Universal/WatchdogTimerDxe/WatchdogTimer.inf
  INF MdeModulePkg/Universal/SecurityStubDxe/SecurityStubDxe.inf

  # RAM Manager（迭代 3.10 重纳入；排序参照 pad2-os APRIORI 同位置——内存
  # 重映射先于 SMBIOS/显示/控制台；FDF 直列打包，DXE.inc 不重复列出）
  INF SiliciumPkg/Drivers/RamManagerDxe/RamManagerDxe.inf

  # 存储栈派发优先（pad2-os APRIORI 同序）：适配器发布 HC 协议后，
  # UfsPassThru/ScsiBus/ScsiDisk 早绑定（Bds ConnectAll 兜底）。
  INF caihongPkg/Drivers/CaiHongUfsHc/CaiHongUfsHc.inf
  INF MdeModulePkg/Bus/Ufs/UfsPassThruDxe/UfsPassThruDxe.inf
  INF MdeModulePkg/Bus/Scsi/ScsiBusDxe/ScsiBusDxe.inf
  INF MdeModulePkg/Bus/Scsi/ScsiDiskDxe/ScsiDiskDxe.inf

  # USB A-route：先发布原厂 PIL 代理服务，再由原厂 PILDxe 接收
  # FULL_ADSP 请求；触发驱动只在 ReadyToBoot 调用，不参与早期派发。
  INF caihongPkg/Binaries/QcomPkg/Drivers/PILProxyDxe/PILProxyDxe.inf
  INF caihongPkg/Binaries/QcomPkg/Drivers/PILDxe/PILDxe.inf
  INF caihongPkg/Drivers/CaiHongAdspPilDxe/CaiHongAdspPilDxe.inf
}
