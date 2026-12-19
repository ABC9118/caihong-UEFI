# Stage 2+ 设备无关准备 inventory（2026-12-19）

> 背景：用户授权「提前为 UEFI 后面阶段做准备，真机测试暂缓」。本文档汇总同设备/同 SoC 开源参照工程的实证做法、移植就绪度、地址验证表与待裁决事项。**全部内容设备无关；需要真机的步骤均标注「待真机」。**
> 关联：`stage1c-cross-repo-audit.md`（F1–F10）、`stage1c-real-device-evidence.md` §Q、`PROJECT-STATE.md` §7。

## 0. 参照工程总览（本期新增两个同设备级参照）

| 工程 | 设备/SoC | 形态 | 对我们的价值 |
|---|---|---|---|
| **conasg/pad2-os**（`caihong`/OPD2403，SM8650P）| **同设备族**（我们 OPD2404 = Pad Pro/国际版 Pad 2；同 SM8650、同 3000×2120 面板）| 100% 开源零 blob UEFI Shelf 启动管理器 + Debian/OxygenOS 双活（uefi/src GPL-2.0、uefi/mu BSD）| **存储破局（开源 UFS 4.0 链）、SPMI observer 按键、文件式启动项存储、Android 原生回跳、RAM 容器交接**全套开源实现 |
| **shawude/oneplus13-sm8750-woa**（dodge）| SM8750 | Mu-Silicium 10 文件补丁全公开 + Win11 桌面实测 | USB Host 候选解（DWC3 强制）、AcpiTables.inf 最简模板、MADT 8-GICC 生成 |
| **zlj857857-alt/onepluspad-2pro-woa**（erhai）| SM8750（命名相近但**非本机**，差一档）| 闭源 UEFI + ErhaiPack 驱动套件 | 形态参照（RAM-boot 零刷写 + USB 驱动包 + 测试签名首启）|

pad2-os 独立印证我方纪律：**boot image header v4**（其 toml 注释：Android 16 GKI 前 ABL 收 v0、新 ABL 拒 v0 即时复位——与 run#8/12/16 教训同源）、**RAM-boot 优先**（「Always RAM-boot first before ever flashing boot_b」）、**SimpleFb 复用 splash**（USE_CUSTOM_DISPLAY_DRIVER=0）、**FD 0xA7100000/0x400000**（与 caihong.toml 完全一致）。

## 1. pad2-os 组成对照（同设备）

其 DXE 链（100% 开源，zero proprietary Qualcomm DXEs）：核心 13 件套 + CapsuleRuntimeDxe + **RealTimeClockRuntimeDxe**（= 我方 iter3.8 已补 ✓）+ Console 栈 + SimpleFbDxe + SMBIOS（自研 Pad2SmBiosTableLib）+ **RamManagerDxe（配自研 FdtRamManagerLib）** + **UfsPassThruDxe + ScsiBusDxe + ScsiDiskDxe** + DiskIo/Partition/Fat + BdsDxe；菜单 = BootManagerLib 补丁方式（patches/basecore-menu.patch、mu-menu.patch）。
差异（他们有我方无）：RamManagerDxe+FdtRamManagerLib、UFS/SCSI 三件、Pad2SmBiosTableLib、menu。差异（我方有他们无）：IortDtDxe、Shell/AcpiViewApp、CaiHongDiag 巡游、dp（已排除）、UsbBus/UsbKb/UsbMassStorage（惰性）。
其 APRIORI = 全链排序（giulia 式），DXE.inc 重复列出打包（与我方 iter3.3 后模式一致 ✓）。

## 2. 存储破局：开源 UFS 4.0 链（port-ready；审计 F7 修正）

**结论修正**：审计 F7 原判「内部存储 = 墙（UFS 厂商二进制）」——pad2-os 实证**全开源路径**；墙的性质从「无驱动」降为「平台 HC 适配器移植 + 链路启动待真机验证」。

组成（Mu_Basecore@pin `cfb93724` 已核实存在）：`UfsPassThruDxe` ✓（消费 `gEdkiiUfsHostControllerProtocolGuid` TO_START + `gEdkiiUfsHcPlatformProtocolGuid` SOMETIMES_CONSUMES）、`ScsiBusDxe` ✓、`ScsiDiskDxe` ✓；我方 FD 已在链：DiskIoDxe、PartitionDxe、Fat ✓。缺的平台件 = **UFS HC 平台适配器**（pad2-os `Pad2UfsHc.h`，~400 行）。

Pad2UfsHc 移植规格（关键行为）：
1. **MMIO bar**：UFS HCI `0x01D84000`（与我方 evidence/74 **完全一致** ✓），窗口 0x3000。
2. **GCC 时钟门**：`GCC_UFS_GDSC 0x00177004`（查 BIT31）、`GCC_UFS_AHB_CBCR 0x00177024`（清 HW_CTL bit1 显化 AHB）——**待我方策展 DT gcc 节点核对**（列为待核项）。
3. **SMMU bypass**：apps_smmu GR0 `0x15000000` ✓（与我方窗口表一致），UFS SID `0x60` ✓；搜索最高空闲 SMR slot（其实测 slot 106）；先 S2CR_TYPE_BYPASS 直写，失败回退 Qualcomm bypass_quirk CB 路径；**保留 Display MDSS SMR[4] 不动**；EBS 恢复原值。
4. **链路启动**：查 HCE/HCS；PreLinkStartup 清 UTRLRSR/UTMRLRSR Hibern8 位；仅 UTRLRDY=0 且 UCRDY=1 时发 UIC DME_HIBERNATE_EXIT(0x17)；**WakeFromPowerDown**：NOP OUT → 查 bCurrentPowerMode(0x33=PowerDown) → WLUN 0xD0 START STOP UNIT(PC=1) → 复查 0x11(Active)。
5. **硬件写守卫**：doorbell 写前拦截——只读 SCSI 白名单（TEST UNIT READY/INQUIRY/READ CAPACITY/READ(10/16)/REPORT LUNS/SYNCHRONIZE CACHE 等）；WRITE(10/16) 仅允许单次 4KiB `oplusreserve1`（allow_kpoc）——**我方 1C 只读纪律下不采用该写**。
6. **EBS quiesce**：doorbell 排空（轮询 UTRLDB/UTMRLDB）→ UTRLRSR=UTMRLRSR=0 → IE=0 → IS 清 → SMR 拆除（**注意：不回写 0 到 CBAR[Cb]——Qualcomm HYP 会 trap EL1 Stage-2 CBAR 写并报同步外部 abort**；SMR VALID=0 即断开）→ GCC AHB HW_CTL 恢复。
7. **GPT/ESP 发现**（Pad2StorageProbe）：镜像主备 GPT fail-closed 校验（Pad2Gpt.h）、强制所有 BlockIo media ReadOnly=TRUE、按最大 4KiB 物理 LUN 定主盘、ESP 按 `\EFI\PAD2\BOOT0.BIN` 或 `\EFI\Linux` 文件存在优选。

License 注意：pad2-os `uefi/src` 与 `uefi/mu/seed` 为 **GPL-2.0-only**（Pad2UfsHc.h/Pad2StorageProbe.h/Pad2Gpt.h/Pad2Keys.c/Pad2RamBoot.c 等），`uefi/mu` Mu 树部分 BSD。移植 = 用户裁决项（见 §9）。

## 3. 输入：SPMI observer 按键（只读总线命令）+ 触摸更正

**Pad2Keys.c 规格**（源自 SunUEFI EarlyKeys.c，GPL-2.0；**仅 EXT_READL 一字节命令，零 PMIC 写、零 IRQ/时钟/仲裁器初始化**）：
- 仲裁器地址：`ARB_CORE 0x0C400000`、`ARB_CFG 0x0C42D000`（= 我方 evidence/74 SPMI arb ✓）、`ARB_OBS 0x0C440000`。
- observer 通道 = `ARB_OBS + 0x20*APID`；命令字 `(1<<27)|((addr&0xFF)<<4)`；状态 +8（bit0 done，bit1-3 错误）；数据 +0x18。
- APID 搜索：`ARB_CORE+0x2000+4*I` 读 PPID 映射（(Map>>8)&0xFFF 匹配目标 PPID）且 `ARB_CFG+4*I` Owner 低 3 位 ==0（AP）。
- 按键寄存器：**PMK8550 PON** SID 0 / PPID 0x013，RT_STS `0x1310`：bit7 KPDPWR（电源）、bit6 RESIN（音量上）；**PM8550 GPIO6** SID 1 / PPID 0x18D，RT_STS `0x8D10` bit0 **低有效 = 音量下**。
- 极性（pad2 在设备实测确认）：caihong 与 SunUEFI piano 相反——RESIN=音量上、GPIO6=音量下。
- 前提：DT 描述该仲裁器（其 CH_BOOTINFO.KeysOk 检查）；我方策展 DT 有 pmic_glink/SPMI 节点族 ✓（待真机验证 observer 通道在 DXE 阶段可读——SPMI 仲裁器在 ABL 已活 ✓）。

**触摸更正（审计 F8 / 矩阵 V-INPUT-1 更正）**：主触摸 = **Novatek NT36532 in-cell（DSI）**——策展 DT 中 `qcom,mdss_dsi_panel_csot_nt36532_2120_3000_dual_dsc_144hz_vid` 节点 + SPI 总线侧 `nt36532@0` 承载 touchpanel 属性（display/panel-coords、tx-rx-num、pen-* 等）；stage1a 活体已证「touch novatek 全活体」。**Goodix GT9916S（Berlin，SPI cs0）= DT `status="disabled"`**（且带 qts trusted-touch pVM 配置——即使启用也涉 pVM 仲裁）。开源 UEFI 触摸驱动：三处参照均无（Renegade 仅 Synaptics SPMI；pad2-os UEFI 输入=按键；SunUEFI piano 触屏为其自研）。**近期输入 = SPMI 按键（本节）；触摸 = 阶段 2+ 项（in-cell DDIC 触摸无开源 UEFI 参照，难度高）。**

## 4. USB Host 候选（shawude DWC3 强制 + 内核 QSCRATCH 映射）

地址链（证据闭合）：DWC3 核心 `0x0A600000`（本机 DT `ssusb@a600000`，dr_mode=otg ✓；pad2-os 同）；**QSCRATCH = DWC3 基址 + 0xF8800**（OnePlusOSS sm8650 内核 `drivers/usb/dwc3/dwc3-msm-core.c`：`QSCRATCH_REG_OFFSET 0x000F8800`）→ pineapple QSCRATCH 基址 `0x0A6F8800`；`HS_PHY_CTRL = +0x10` → **`0x0A6F8810` = shawude sm8750 值**（同 IP 布局实证）；`CGCTL +0x28`、`USB30_MODE_SEL +0x210`。
shawude 手法（sm8750 真机验证 v35 起）：BDS/EBS 双时点读 GSNPSID(0xC120)/Cap/GCTL(0xC110)/GUSB2PHYCFG(0xC200)/HSCtrl → QSCRATCH_HS_PHY_CTRL 清 Device 强制 VBUS/SESSVLD 位 → GCTL `PRTCAPDIR[13:12]=1`（Host）+ 关时钟门控（bit0）→ DSDT `PNP0D10` → Windows 原生 USBXHCI.sys 接管。
**风险与纪律**：① pad2-os UEFI-BOOTLOADER-SPEC 明确警告——USB 会话启动需原厂认证 ADSP 固件（充电连接控制角色与供电），且「禁止把猜测的 QMP/regulator/QSCRATCH 写作为第二属主」；② 属 bring-up MMIO 写，**不进 1C 只读诊断固件**；③ 手机（dodge）与平板（caihong）OTG PHY/供电差异待真机。定位：批 3 实验项，先内核 DTS/驱动侧核对 QSCRATCH 偏移，再 UEFI 侧单点实验。

## 5. 变量存储结论（审计 F6 修正）

- 链上事实：`PcdEmuVariableNvModeEnable=TRUE` 经 SiliciumPkg.dsc.inc（L83）→ QcomPkg.dsc.inc → LanaiPkg.dsc.inc 链式生效 ✓；VariableRuntimeDxe.inf 消费该 PCD（SOMETIMES_CONSUMES）✓。
- 但 Mu_Basecore@pin 的 `MdeModulePkg/Universal/Variable/` 下**只有 MmVariablePei/Pei/RuntimeDxe**——无 EmuVariable FVB 提供方 → **无 NV 后端**：变量读 NOT_FOUND、写失败（与 pad2-os 同形态——其自述「does not implement runtime SetVariable」，启动项走自有文件存储）。
- 参考解：① pad2-os `Pad2BootStore`（ESP 双槽 64KiB 文件式启动项存储，`PAD2BST1` 魔数 + CRC32 + generation 计数，fail-closed 验证，GPL-2.0）；② SunUEFI persist 分区文件方案。
- 决策入批 1/2（文件式启动项管理可与菜单一同落地；UEFI 变量持久化需 NV 后端工程决策）。

## 6. 菜单/交接/Android 回跳参照（Pad2RamBoot + Sec 架构要点）

- **RAM 容器**：窗口 `0xA8000000–0xB8000000`，payload 偏移 `0x800000`，魔数 `PAD2EFI2/3`，header 12 段偏移/尺寸全校验。
- **Sec 阶段保 ABL FDT**（Pad2PreserveAblFdt）：读 ABL FDT 指针 → 校验 `0xD00DFEED` → CopyMem 到容器 saved-Fdt 区（容量 0x200000；保活原因：ABL 的 FDT 可能落在未来 DXE 堆内）+ handoff HOB（GUID `0x639ed802-c120-4af7-b1fa-1a8c83dcf652`）。
- **静默原则**：充电/报警/崩溃启动不扰动 ABL 屏幕（mPad2Quiet）；Pad2Stop 永远屏显死循环。
- **菜单渲染**：直接帧缓冲 `0xD5100000`（3000×2120——与我方 SimpleFb PCD **完全一致** ✓），自绘字体/货架图标；倒计时；音量选择、电源确认。
- **Android 原生回跳**：`oplusboot.mode` 解析（从保存的 ABL FDT /chosen bootargs **只读**提取；recovery/fastbootd 拒绝菜单直接回跳）→ 容器内 Android 内核 CopyMem 到 `0xA8000000` → 内存图/ExitBootServices 64 次重试循环 → 跳容器内核（Pad2JumpAndroid.S）。
- **高 DDR 调试区保留检查**：`0xAFE5C0000–0xAFE800000` 与 `0xAFE800000–0xB0000000` 必须 `EfiReservedMemoryType`（ramoops/memdump——与我方 MemoryMapLib 活体表纪律同源 ✓）。
- **Linux UKI 路径**：ESP 发现（Pad2StorageProbe）→ LoadFile2 initrd（厂商设备路径 `0x5568e427-…`）→ InstallConfigurationTable(FDT GUID) → LoadImage/StartImage。
- **追踪标记**：Pad2Mark(3..6) + Pad2Trace(0xA0–0xB7/0xE0/0xEF)——与「稳定布局捕获失败数据」规范一致（可参照我方 CHDD/CHLG 导出设计）。

## 7. ACPI 批 1 就绪检查单（iter3.9 已落地部分）

- **已就位（iter3.9，`997ef9a`+`30282f8`+`d2cf540`）**：`caihongPkg/AcpiTables/`（AcpiTables.inf + 5 骨架 AML：DSDT/MADT/FADT/GTDT/MCFG，CI acpi-check iasl 编译，签名校验 DSDT/APIC/FACP/GTDT/MCFG ✓）+ FDF/DSC 注释接线（shawude 式三行）+ CaiHongDiag **3b 页 ACPI 表协议自检验证器**（只读 LocateProtocol + LocateHandleBuffer 计数；当前预期 ABSENT，批 1 启用后应 PRESENT handles=1）。
- **启用门（stage1c §3.4 未解除）**：内容评审——① MADT GICC UID/flags（giulia 坑①，shawude 生成正确条目，双库印证）；② FADT `HW_REDUCED_ACPI`+PSCI 标志（坑②）；③ MADT GIC ITS 条目指向 `0x17140000`（坑③；注意我方 MMIO 证据 ITS 仅前 12 字节解码——MADT 描述与 MMIO 可解码性是两件事）；④ ECAM 基址交叉核对（giulia `0x60100000` vs 我方活体 `0x60300000`，以活体为准）。
- **TDL 候选表说明**：MADT/GTDT/FADT/MCFG 为 `iasl -G` 结构验证产物（generic 字段占位），内容字段须按 `acpi/candidates/*.csv` 填充；DSDT.asl 当前仅 8 CPU + PCI0 占位。
- **启用动作**（门控解除后）：取消 FDF 三行注释 + DSC 组件声明 → 构建 → 3b 页验证 PRESENT → 真机巡游不回归。

## 8. 可选移植参照（按需）

- **FdtRamManagerLib**（pad2-os，BSD）：从 ABL 保存的 FDT 解析 `/memory`+`/memreserve`+no-map `/reserved-memory`，SKU 无关。若我方未来需要 RamManager 的 HOB 行为（目前 MemoryMapLib 活体表已覆盖诊断需求），这是 RamManagerDxe 厂商 RamPartition 协议的**开源替代答案**。
- **Pad2SmBiosTableLib**：无厂商 Clock/ChipInfo/DDRInfo 协议的 SMBIOS 发布（我方 SmBiosTableDxe 目前打印厂商协议缺席——非致命；若要消除噪音可参照移植）。
- **Pad2DxeTrace/Pad2Markers**（Sec/basecore 注入追踪）：诊断增强参照（我方 FrameBufferSerialPortLib 面板通道已覆盖类似需求）。

## 9. License 裁决清单（用户裁决项）

| 件 | 来源 | 许可证 | 我方现状政策 | 建议 |
|---|---|---|---|---|
| UFS HC 适配器 + 存储探测 + GPT | pad2-os uefi/src | **GPL-2.0-only** | uefi/ 覆盖层 BSD-only | GPL 隔离组件（Renegade GPLDrivers 先例）或 BSD 重写 |
| SPMI observer 按键 | pad2-os seed（源自 SunUEFI EarlyKeys）| **GPL-2.0-only** | 同上 | 同上 |
| shawude Mu-Silicium 补丁 | shawude 仓库 | 仓库 LICENSE 未明示（Mu-Silicium 为 BSD-2-Clause-Patent；patch 衍生待核）| — | 移植前核对 |
| 菜单/回跳/容器 | pad2-os uefi/src | GPL-2.0-only | — | 阶段 2 菜单阶段再裁 |

## 10. 更新后批次计划（设备恢复后执行；每批一构建一真机，巡游不回归）

- **批 0** ✓ iter3.8 已落地（RTC/Capsule；run#23/25 形态）。
- **iter3.9** ✓ 本次（run#26）：ACPI 批 1 预 staged + 3b 验证页 + rd1 候选（iter3.8 起）+ ECAM 实验（iter3.8 起）。
- **批 1**（ACPI + 变量决策）：内容门控评审（§7 坑表）→ 取消注释启用 AcpiTables 接线 → 3b 页 PRESENT 验证；启动项存储决策（文件式 Pad2BootStore 模式 vs 变量后端工程）。
- **批 2**（存储 + 输入，license 裁决先行）：Pad2UfsHc 适配（GCC 地址 DT 核对）+ UfsPassThru/ScsiBus/ScsiDisk 激活 + SPMI 按键（若 license 通过）→ 最小菜单可用。
- **批 3**（USB Host 实验 + 触摸难项）：DWC3 强制方案 bring-up 构建（pad2-os ADSP 属主警告先行评估）；触摸 in-cell 无开源参照，单列难项。
- **全程**：RAM-boot 零刷写纪律不变（pad2-os/zlj/SunUEFI 三重印证）；Windows 侧 bring-up 全程有人值守（giulia/zlj 双警告：无电源/热管理长跑会毁坏硬件）。
