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
差异（他们有我方无）：UFS/SCSI 三件（**其自身也 inert——树内无 HC 适配器发布方**）、Pad2SmBiosTableLib、menu；~~RamManagerDxe+FdtRamManagerLib~~ → **iter3.10 已移植入链**。差异（我方有他们无）：IortDtDxe、Shell/AcpiViewApp、CaiHongDiag 巡游、dp（已排除）、UsbBus/UsbKb/UsbMassStorage（惰性）。
其 APRIORI = 全链排序（giulia 式），DXE.inc 重复列出打包（与我方 iter3.3 后模式一致 ✓）。

## 2. 存储破局：开源 UFS 4.0 链（port-ready；审计 F7 修正）

**结论修正（iter3.10 再修正）**：审计 F7 原判「内部存储 = 墙（UFS 厂商二进制）」；pad2-os 比对显示上游开源栈（UfsPassThruDxe/ScsiBus/ScsiDisk/DiskIo/Partition/Fat）在我方 pin 树全部存在、可打包，但 **pad2-os 自身并无 UFS HC 平台适配器模块**（gEdkiiUfsHcPlatformProtocol 无发布方——其 DXE.inc 列的 UfsPassThru 栈实际 **inert**）。其**实证工作的存储路径 = 菜单驱动内 raw MMIO 探针**（Pad2StorageProbe + Pad2UfsHc.h 寄存器图 + Pad2Gpt.h，GPL）。墙的性质从「无驱动」降为「**HC 适配器自写（BSD 新代码，地址事实引用）+ 真机链路验证**」。

组成（Mu_Basecore@pin 已核实存在）：`UfsPassThruDxe` ✓（消费 `gEdkiiUfsHostControllerProtocolGuid` TO_START + `gEdkiiUfsHcPlatformProtocolGuid` SOMETIMES_CONSUMES）、`ScsiBusDxe` ✓、`ScsiDiskDxe` ✓；我方 FD 已在链：DiskIoDxe、PartitionDxe、Fat ✓。**缺的平台件 = UFS HC 适配器驱动（自写 BSD）**——pad2-os 的 `Pad2UfsHc.h`（~400 行，GPL）仅作**寄存器图/行为规格引用**（地址与行为见下），不移植其 GPL 代码。

Pad2UfsHc 移植规格（关键行为）：
1. **MMIO bar**：UFS HCI `0x01D84000`（与我方 evidence/74 **完全一致** ✓），窗口 0x3000。
2. **GCC 时钟门**：`GCC_UFS_GDSC 0x00177004`（查 BIT31）、`GCC_UFS_AHB_CBCR 0x00177024`（清 HW_CTL bit1 显化 AHB）——**待我方策展 DT gcc 节点核对**（列为待核项）。
3. **SMMU bypass**：apps_smmu GR0 `0x15000000` ✓（与我方窗口表一致），UFS SID `0x60` ✓；搜索最高空闲 SMR slot（其实测 slot 106）；先 S2CR_TYPE_BYPASS 直写，失败回退 Qualcomm bypass_quirk CB 路径；**保留 Display MDSS SMR[4] 不动**；EBS 恢复原值。
4. **链路启动**：查 HCE/HCS；PreLinkStartup 清 UTRLRSR/UTMRLRSR Hibern8 位；仅 UTRLRDY=0 且 UCRDY=1 时发 UIC DME_HIBERNATE_EXIT(0x17)；**WakeFromPowerDown**：NOP OUT → 查 bCurrentPowerMode(0x33=PowerDown) → WLUN 0xD0 START STOP UNIT(PC=1) → 复查 0x11(Active)。
5. **硬件写守卫**：doorbell 写前拦截——只读 SCSI 白名单（TEST UNIT READY/INQUIRY/READ CAPACITY/READ(10/16)/REPORT LUNS/SYNCHRONIZE CACHE 等）；WRITE(10/16) 仅允许单次 4KiB `oplusreserve1`（allow_kpoc）——**我方 1C 只读纪律下不采用该写**。
6. **EBS quiesce**：doorbell 排空（轮询 UTRLDB/UTMRLDB）→ UTRLRSR=UTMRLRSR=0 → IE=0 → IS 清 → SMR 拆除（**注意：不回写 0 到 CBAR[Cb]——Qualcomm HYP 会 trap EL1 Stage-2 CBAR 写并报同步外部 abort**；SMR VALID=0 即断开）→ GCC AHB HW_CTL 恢复。
7. **GPT/ESP 发现**（Pad2StorageProbe）：镜像主备 GPT fail-closed 校验（Pad2Gpt.h）、强制所有 BlockIo media ReadOnly=TRUE、按最大 4KiB 物理 LUN 定主盘、ESP 按 `\EFI\PAD2\BOOT0.BIN` 或 `\EFI\Linux` 文件存在优选。

License 注意（iter3.10 按文件头 SPDX 精化）：**GPL-2.0-only** = Pad2UfsHc.h、Pad2StorageProbe.h、Pad2Keys.c、Pad2RamBoot.c、Pad2ManagedMenu.h、Pad2PowerActions.h（menu/storage/keys 主体）；**BSD-2-Clause-Patent** = FdtRamManagerLib、Sec（含 FDT 保存）、Pad2SmBiosTableLib、GraphicsConsole 缩放补丁、Pad2BootStore/BootSelection/LoadOption/Gpt/JumpAndroid/KpocFlag/ConsoleScale 头。仓库无根 LICENSE。策略：我方覆盖层 BSD-only → **引用事实/规格，自写 BSD 实现**（见 §10 批 2）。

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
- **启用门（stage1c §3.4 未解除）**：内容评审——① MADT GICC UID/flags（giulia 坑①，shawude 生成正确条目，双库印证）；② FADT `HW_REDUCED_ACPI`+PSCI 标志（坑②）；③ MADT GIC ITS 条目指向 `0x17140000`（坑③；注意我方 MMIO 证据 ITS 仅前 12 字节解码——MADT 描述与 MMIO 可解码性是两件事）；④ ECAM 基址交叉核对（giulia `0x60100000` vs 我方活体 `0x60300000`，以活体为准）。**run#30 活体更新**：ECAM 0x60300000 窗口 DXE 阶段仅部分解码（+0x0/+0x4 可读，+0x8 同步异常）——MADT/MCFG 描述与 MMIO 可解码性再次分离（同 ITS 教训）；PCIe 枚举纳入阶段 2 bring-up（XPU/SMMU 映射调查）。
- **TDL 候选表说明**：MADT/GTDT/FADT/MCFG 为 `iasl -G` 结构验证产物（generic 字段占位），内容字段须按 `acpi/candidates/*.csv` 填充；DSDT.asl 当前仅 8 CPU + PCI0 占位。
- **启用动作**（门控解除后）：取消 FDF 三行注释 + DSC 组件声明 → 构建 → 3b 页验证 PRESENT → 真机巡游不回归。

## 8. 可选移植参照（按需）

- **FdtRamManagerLib**（pad2-os，BSD）——**iter3.10 已移植入链**（`caihongPkg/Library/FdtRamManagerLib/`，handoff GUID 0x639ed802 保持一致）：从 ABL 保存的 FDT 解析 `/memory`+`/memreserve`+no-map `/reserved-memory`，SKU 无关。配合 RamManagerDxe 重纳入（DSC RamManagerLib 库覆盖）；无 Sec handoff HOB 时优雅 NOT_FOUND（1C 行为不变），阶段 2 Sec FDT 保存后自动激活。**iter3.11 注**：上游 RamManager.c ManageRam 失败路径对未初始化局部指针 FreePool（run#29 真机 Pool.c(730) ASSERT）——我方移植版已修（Out 参数入口初始化 NULL，evidence §T）；**参照工程未暴露的失败路径必须真机验证**。
- **Pad2SmBiosTableLib**：无厂商 Clock/ChipInfo/DDRInfo 协议的 SMBIOS 发布（我方 SmBiosTableDxe 目前打印厂商协议缺席——非致命；若要消除噪音可参照移植）。
- **Pad2DxeTrace/Pad2Markers**（Sec/basecore 注入追踪）：诊断增强参照（我方 FrameBufferSerialPortLib 面板通道已覆盖类似需求）。

## 9. License 裁决清单（用户裁决项）

| 件 | 来源 | 许可证（文件头 SPDX）| 我方现状政策 | iter3.10 决议 |
|---|---|---|---|---|
| FdtRamManagerLib / Sec（FDT 保存+handoff）/ Pad2SmBiosTableLib / GraphicsConsole×3 缩放 / BootStore·Gpt·LoadOption·JumpAndroid·KpocFlag·ConsoleScale 头 | pad2-os uefi/mu + seed（BSD 文件）| **BSD-2-Clause-Patent** | 覆盖层 BSD-only ✓ 兼容 | FdtRamManagerLib **已移植**（iter3.10）；Sec/缩放等按批移植 |
| UFS HC 适配器寄存器图（Pad2UfsHc.h）/ 存储探针（Pad2StorageProbe.h）/ SPMI 按键（Pad2Keys.c）/ 菜单主体（Pad2RamBoot.c、Pad2ManagedMenu.h、Pad2PowerActions.h）| pad2-os uefi/src + seed（GPL 文件）| **GPL-2.0-only** | 覆盖层 BSD-only | **不移植代码**；引用寄存器/地址/行为事实，**自写 BSD 实现**（批 2）|
| shawude Mu-Silicium 补丁 | shawude 仓库 | 仓库 LICENSE 未明示（Mu-Silicium 为 BSD-2-Clause-Patent；patch 衍生待核）| — | 批 3 移植前核对 |
| 仓库整体 | pad2-os | **无根 LICENSE**（按文件头 SPDX 执行）| — | 引用事实不受影响；代码移植按上表 |

## 10. 更新后批次计划（设备恢复后执行；每批一构建一真机，巡游不回归）

- **iter3.10** ✓（run#29）：MemoryMapLib 补 9 行 DT carved 区（HYP 0xE00000 三证）+ RamManagerDxe 重纳入 + FdtRamManagerLib 移植（BSD）+ DSC 库覆盖 + APRIORI 排序 + FDF 打包。
- **iter3.11** ✓（run#30）：FdtRamManagerLib Out 参数初始化（上游 ManageRam 失败路径缺陷修复，真机 Pool.c(730) ASSERT 消除）。
- **iter3.12** ✓（run#32 `d311451`）：ECAM 活体实验门控（run#30 部分解码故障）+ rd1 转正——**真机轮 5 巡游 [1]-[8] 完整闭合 + Bds 干净终态（证据 §V）→ 1C 诊断固件 v1 功能完整闭合**。
- **iter3.13** ✓（**run#38 构建闭合 `38844f5`**；构建裁决四轮：run#33 GenFds 0011 Sec GUID 碰撞→板级 Sec 重命名 CaiHongSec/6F1A4B32；run#34 keys inf 令牌误用（DEC 令牌 gEfiSimpleTextInProtocolGuid）；run#35 SecMain VOID 函数 return Status（Mu 约定）；run#37 ChKeysStop 死代码（-Werror,-Wunused-function）+ keys 队列降级 EFI_INPUT_KEY（构建 pin SimpleTextIn.h 为 UEFI 2.0 最小版，无 EFI_KEY_DATA——属 SimpleTextInEx 域））：批 2 设备无关落地——CaiHongUfsHc 适配器 + CaiHongSpmiKeys + 板级 Sec（FDT 保存+handoff HOB）+ 存储栈/按键接线（**GenFfs 51 = 43 DRIVER + 6 APP + CaiHongSec(SECURITY_CORE) + DXE_CORE；UfsPassThru/ScsiBus/ScsiDisk 全链打包**）+ UefiScsiLib MdePkg 映射裁决 + MemoryMapLib +3 SPMI 行（证据 §W）。img 712704B（v4+gzip）sha256 aec72b9c…9f7e；fd 4194304B sha256 4da6d3a4…c5c。**run#38 真机失败→run#39 修复闭合**：板级 Sec 停于 `Decompress GetInfo Failed - Invalid Parameter`——链 DSC 对 `SiliciumPkg/Sec/Sec.inf` 的 `NULL|LzmaCustomDecompressLib` 强制链接按键控路径、不随板级路径迁移→LZMA 构造器丢失→handler 表空（审计 F16）；板级 DSC 复制同形键控块，run#39（`5a6d5c7`）静态全绿（BUILD_REPORT 构造器 449ms 入链、Sec TE 0xfeac 恢复上游等大、GenFfs 51 组成不变）。img 720896B sha256 e45f7151…af973；fd sha256 4318ef4c…5f84。**iter3.14（run#39 真机轮裁决）**：LZMA 修复真机验证通过（DxeCore 加载+派发 ✓）；CaiHongUfsHc 翻译错误 halt（FAR=0x177004=GCC_UFS_GDSC 未映射——MemoryMapLib 补 `GCC 0x00100000/0x200000` + `UFS 0x01D80000/0x40000` 两行，pad2-os 同设备实证值）；RamManagerDxe invalid saved FDT→Compromised Data 优雅降级确认；Sec 增 x0/x1/x2/saved 原始值打印（preserve 早于串口初始化的盲区修复）裁决 FDT 寄存器位置。批 2 剩余 = 真机 bring-up 验证（UFS 链路/SMMU slot/SPMI 探针/RamManager 自动激活/Sec FDT 保存日志）。
- **iter3.15** ✓（run#40 活体轮 6 裁决，证据 §X）：全程零 halt、首到 Bds `Booting Internal Storage`；**UFS 唤醒链活体全通**（GDSC/AHB/HCE·HCS/SMMU bypass/NOP/查询/SSU/复核 0x11/协议安装 ✓）——`start Not Found` 唯一来源=ConnectController 时序（APRIORI 内 UfsPassThru 后派发），修复=NOT_FOUND 良性化、控制器在线、绑定延至 CoreAllDriversConnected/Bds ConnectAll；**SPMI 仲裁器 DXE 可读 + APID 扫描通（PON=533/GPIO6=559，XPU 风险解除）**——`start Invalid Parameter` 唯一根因=`CreateEvent(EVT_NOTIFY_WAIT, NULL notify)` 违反规范，修复=no-op 通知桩。**run#41 构建闭合**（head `5dfd2c6`）：GenFfs 51、六 GUID 全在包、error 0；img 720896B sha256 `daa06bbdbc478b7e23cf6a1f4b37134f943238b89f7e010a4e2ebcb6e63a14c1`、fd sha256 `5b9705810db77313d73a7d2f3e78c55e9c7f4745929da9eca273d5cff5673f65`。待活体：UfsPassThru 绑定→ExtScsiPassThru→ScsiDisk BlockIo→FAT/ESP；按键采样事件；Sec 早期屏 x0/x1/x2 值（拍不到则 iter3.16 改 HOB 携带+巡游打印）。
- **iter3.16** ✓（run#41 活体轮 7 裁决，证据 §Y）：**存储读链活体闭合**（`start Success` + 全链绑定 + `Installed Fat filesystem`×8——Windows 轨道最大门清除；MODE SENSE Target Failure=设备侧常见拒绝；写路径待探针）；**按键干净启动实证**；**Sec x0=0xB5840000 魔数拒绝——x0=FDT 约定不成立**→ Sec 独立 HOB（4d9b7e52）携带 x0/x1/x2/saved + CaiHongDiag [2b] 页（运行时映射核验后 x0 窗口 64B 转储 + 64KB 魔数扫描）；版本串 2.6-stage1c-iter3.16。**run#42 失败**（`EFI_HOB_GENERIC_HEADER` 字段名 `HobLength` 误写 `Length`）→ `33e4047` 修复 → **run#43 构建闭合**：GenFfs 51、error 0；img 720896B sha256 `3ca49a4d95c141d8d105db37e47cb190c7dceb871737c5e0ab3ae02f514d0891`、fd sha256 `5c95443fa9dc6043c533821cf99be33f392c8a26087fbb094d517af10e51a857`。待活体（run#43 镜像）：[2b] 页 x0 转储 + 魔数扫描结果裁决 FDT 位置。
- **iter3.17** ✓（run#43 活体轮 8 裁决，证据 §Z）：全程复验干净（start Success/FAT×8/keys 无报错/巡游闭合）；**[2b] 首活**——x0=0xB5840000 跨轮稳定无魔数、x1/x2 跨轮变化 → **pad2 x0=FDT 约定终结**；守卫整窗 64KB 过严致 skip → 修复=包含描述符窗口截断+类型打印+**XBL_DT 0x81C00000/1MB 后备魔数扫描**；版本串 2.7-stage1c-iter3.17。**run#44 构建闭合**（head `d8cac94`）：GenFfs 51、error 0；img 720896B sha256 `c778fc102e336fc47388e1339133c7963c6c56c494d3a98d59d5e54ef4534191`、fd sha256 `31b0bf96374b31b5fb18477e4c1e57c0cf5fe35b62d7432b56abd20ab9627cae`。待活体：[2b] desc type/截断窗口转储 + XBL_DT 后备扫描结果裁决 FDT 原位。
- **分区落地（2026-12-20，设备线）**：sda（512GB SKU，472.2GiB，4KiB 扇区，32 条表，无尾部空闲）——root adb sgdisk 缩 userdata 457.8→306.8GiB、尾部追加 **esp 1GiB(EF00) + msr 16MiB(E88A24C8) + windows 149.7GiB(0700)**；验证：`sgdisk -v` 无问题、盘 GUID/表结构/首末可用扇区保留、**前 13 分区主备数组逐字节一致**；PC 备份 `sda-gpt-backup-20261220\`（sgdisk .bak + 头尾 raw 64KiB×2 + SHA256）；`fastboot -w` 重建 f2fs（mkfs.f2fs 1.16 userdata 314204MB ✓ metadata ✓）；**Android 成功首启**（boot_completed=1、/data 307G 挂载、by-name esp/msr/windows 链接就位）。副作用（预期）：KernelSU 管理器/授权随 /data 重置——需重装恢复 root；回滚=sgdisk -l 原表 + fastboot -w。ESP 暂为 raw，WinPE 准备期格式化。
- **iter3.18** ✓（run#44 活体轮 9 裁决，证据 §AA）：x0=FDT 假设终结（跨轮漂移+落保留堆 desc type=0）；iter3.17 后备扫描违例 halt（硬编码 0x81C00000 实为 AOP/XPU 保护——表侧 XBL_DT=0x81A00000 一直正确，diag 侧抄错地址+扫 uefi-gate 区，双证纪律违例已裁决）→ 删除扫描留墓碑；副产品 AOP 读异常转正活体证据。**批 1 输入就绪**：Android /sys/firmware/fdt 活体 DTB 1131738B（sha b4cc451e，PC fdt-20261220\live.fdt）——ACPI 内容生成（MADT/GICC/GTDT/IORT/SPCR…）自此有权威原料。版本串 2.8-stage1c-iter3.18。
- **iter3.19（批 1 ACPI 内容嵌入，门控解除）** ✓：四表真实内容入库并接线——**DSDT**（CI iasl 编译 686B：CPU0-7 ACPI0007 UID=index；UFS0 QCOM24A5 0x1D84000/0x1C000 GSI 0x129 DEV0 _ADR 0x08（三值全部出厂表实证，giulia 的 0xE9/0x10 系错）；SMMU PNP0C02 0x15000000/0x1000000；UART QCOM8056 0x89C000/0x4000 GSI 0x1EE；**PCI/MCFG 有意排除**——ECAM 未上电（run#30 实证），随 MuChain PCIe0 上电序列再启用）；**MADT/FACP/GTDT** node 按 edk2 Acpi65.h 权威 packed 布局生成（GICC80：Flags=Enabled@12、GICR=17180000+n×40000@60、MPIDR@68；GICD：GicId@4/Base@8/SVB@16/Ver3@20；FACP：Flags=0x101000(HW_REDUCED|HEADLESS)@112、ARM_BOOT_ARCH=0x0001(PSCI-SMC，DT method=smc 实证；giulia 的 0x0002=HVC 系错)@129、Minor5@131；GTDT rev3：GSI 29/30/27/28 level-high）——**偏移纠错记**：初版按记忆写 Flags@116/GICC 旧序，经 iasl 反汇编+edk2 头文件对撞发现 FADT 实际 packed 偏移（BootArch@109 起算）全部 -4/-5，已按 Acpi65.h 结构体重写并字段级复核；三表 checksum 全过，acpi-check 反汇编验证通过。接线：FDF 三行取消注释 + DSC [Components] 加 AcpiTables.inf（AcpiTableDxe/AcpiPlatformDxe 由链 L495-496 声明）；AcpiTables.inf 二进制=DSDT/MADT/FADT/GTDT。版本串 2.9-stage2-iter3.19。预期真机：**[3b] 页翻转 PRESENT** + 巡游后 Bds 行为不变（无 ESP 引导项仍终态 Failed-to-Find-OS，属预期——PE 上线后才见分晓）。
- **iter3.20** ✓（run#46 活体轮 11 裁决，证据 §AC）：3b 翻转 PRESENT ✓ 但 **AcpiPlatform start failed: Aborted**——根因 = `PcdAcpiTableStorageFile` 未设（上游 AcpiPlatform.c 按该 GUID 在 FV 定位 FREEFORM 存储文件；vayu/giulia 无此 PCD 记录，giulia 走自研嵌入路线）。修复：DSC 设 PCD = AcpiTables FILE_GUID（packed 字节序）；AcpiTableDxe 侧确认自动 FACS 分配 + FADT.Dsdt/XDsdt 补丁 + 重校验（源码逐行）；**新增 [3c] 页 XSDT/RSDT 直查 + 逐条签名**（教训入规：验证器查配置表非协议）；生成表头 off-by-one 修正重生成（OemId@10/TableId@16/…，三表头字段全对）。版本串 3.0-stage2-iter3.20。预期 run#47 真机：**[3c] XSDT PRESENT entries=4（FACP/DSDT/APIC/GTDT）**。
- **iter3.21** ✓（run#47 活体轮 12 裁决，证据 §AD）：run#47 打印 `AcpiPlatform start failed: 00000001` 经源码对撞识破 = **EFI_REQUEST_UNLOAD_IMAGE（DXE_ERROR(1)）成功自卸载路径**（对比 run#46 Aborted=找不到文件，PCD 修复已生效）；`[3c] RSDP ABSENT` 为派发时序假象（3c 跑在 AcpiPlatform 之前）。修复：3c 抽共享函数 + **EndOfDxe 回调复查**（真值页 `[3c@EoD]`，预期 entries=3 APIC/FACP/GTDT——DSDT 依规范不入 XSDT、经 FADT.Dsdt 引用）。版本串 3.1-stage2-iter3.21。
- **iter3.22** ✓（构建红×2 修复，证据 §AE）：run#49（994f214）`EfiCreateEventEx` 未声明＝Mu 裁剪 UefiLib（f1b0df1 改原生 gBS->CreateEventEx）；run#50（f1b0df1）`too many arguments, expected 6, have 7`＝误把 UefiLib 包装的 7 参形状套到原生成员函数。**UefiSpec.h 实证原型** `EFI_CREATE_EVENT_EX(Type, NotifyTpl, NotifyFunction, NotifyContext, EventGroup, Event)`：6 参、Type 在首、GUID 第 5、无事件名。修复＝按头文件重排 + 丢事件名；版本串 3.1-stage2-iter3.22。**run#51（b49323e，RELEASE）构建绿＝release 路径编译验证**；**run#52（b49323e，DEBUG）＝活体轮 13 产物**。
- **活体轮派发纪律（iter3.22 补）**：build-uefi 的 `target` 输入**默认 RELEASE**，派发时必须显式传 `inputs.target=DEBUG`（活体轮产物必须是 DEBUG——RELEASE 下 SerialPortLib=Null，无面板输出通道，巡游不可见；证据 L107 轮次 2 已裁决，非回归）。
- **iter3.23** ✓（run#52 活体轮 13 裁决，证据 §AF）：iter3.22 全链绿（[3b] PRESENT、AcpiPlatform 00000001 成功自卸载、巡游闭合、晚派发正常）；**新崩溃＝我方代码**——[3c@EoD] 把配置表目次当裸 XSDT 行走，而 Mu AcpiTableDxe 发布的是 **RSDP**（AcpiTableProtocol.c L168/L175；Guid/Acpi.h：ACPI20/ACPI 表 GUID 同值）→ Length 读 `" PTR "` → 越界垃圾指针 deref → EoD 确定性 Translation Fault halt。修复＝RSDP→XSDT/RSDT 双路解析 + SDT 签名/长度闸门 + 目次指针验后解引用（mu 的 RSDP.Signature 为 UINT64，须 SIGNATURE_64 比较）；版本串 3.1-stage2-iter3.23。run#53（DEBUG）验收点：[3c@EoD] entries+逐条签名 + Bds 枚举 ESP → WinPE。
- **run#53 活体轮 14（证据 §AG）＝重大里程碑 + PE 侧新拦路**：iter3.23 零崩溃；**Bds 枚举 ESP → bootmgfw.efi → bootmgr 运行 → Windows Recovery BSOD `0xc0000017`（ramdisk 内存不足）**——UEFI 侧全链首次打通到 Windows 加载器。**"桩 sdi 太小"归因已证伪**（官方 ISO 版 sdi/BCD 与已部署逐字节一致＝场验正品；ramdisk 大小不取自 NTFS BS）→ 定案方向＝**固件侧内存视图**，头号嫌疑 **MAT 缺失**（Mu 运行时镜像 64K 对齐闸门 MemoryAttributesTable.c L613-631；Win 28000 强依赖）。**iter3.24** 新增 [3d] 探针（配置表清单+MAT 判定+RAM conv/bs/rt/maxfree 统计，派发期+EoD 双时点）。run#54（DEBUG）验收点：**[3d@EoD] 与 [3c@EoD] 两页务必拍到**；随后按判定走 MAT 修复线（若 ABSENT：查哪个运行时镜像破坏 64K 对齐）或连续分配线（若 PRESENT 且 RAM 充足）。
- **iter3.26 ＝ BSOD 0xc0000017 定案修复（UEFI 侧，非 PE 侧）**：/proc/iomem 实测本机为 SM8650 双段内存——低段 0x80000000-0xFFFFFFFF + **高段 0x880000000-0xBFFFFFFFF（16GB 机）**；我们表里可用常规内存只有 DXE_Heap **440MB**（0x1BA00000，此前误读成 7.4GB——单位错），高段 14GB 因 `FdtRamManagerLib invalid saved FDT`（saved=0x0，1C 无 handoff）从未进入内存图 → bootmgr 建 ramdisk 必然"内存不足"。**PE 无罪**（sdi/BCD 与官方 ISO 逐字节一致，场验可启动）。修复＝MemoryMapLib 新增 5 条 iomem-live 实证 Conv 区（OS_LowMem/OS_LowMem_Top/OS_HighMem_Lo/Mid/Hi，避开 iomem 非 RAM 空洞）≈ **暴露 ~14.5GB**；同时修正 Ramoops/MemDump 地址转录笔误 **0xAFE→0xBFE**（原值落在新高段区内，不修必触发 PEI 校验器重叠 halt；修正后与 OS_HighMem_Hi 尾端精确邻接 0xBFE5C0000）。版本串 3.1-stage2-iter3.26。run#58 验收：PE spinner/桌面，或蓝屏时按"定格拍照法"（临时改名 ESP bootmgfw.efi → Bds 停在 Failed-to-Find-OS 屏）拍 [3d@RTB] 页读 conv/maxfree。
- **iter3.27**（run#58 活体轮 17 判读，证据 §AI）：iter3.26 生效——**0xc0000017 消失**，[3d@EoD] 实拍 `conv=0x3946MB maxfree=0x3946MB`；错误推进为 **0xc0000085 + ScsiDiskRead10 Check Condition**（bootmgr 把 wim DMA 进高段 ramdisk 缓冲时设备报错）。源码排查＝UFS 驱动 PRDT 64 位填法正确、但数据缓冲不受 CAP_64ADDR 保护 → 候选＝控制器无 As64 或 ABL 残留 SMMU 窗口。本批＝**[5b] UFS HC CAP/As64 直读行**（下一轮照片裁决）+ **低段回收 Kernel_Slot/TZ_Tail 共 +540MB**（低段最大连续块 698MB，重叠自检=0）。预案：As64=1→SMMU 流重配；As64=0→高段转 Unusable+换小 wim PE。版本串 3.1-stage2-iter3.27。
- **iter3.28**（参考仓库定案批，用户指示"能一起修就不要分开"）：**上游实拉定案**——DSC 链 `LanaiPkg.dsc.inc L75` 把 PlatformSecLib 绑到 Lanai 实例，其 SMMU detach 跳过表是 **SM8350 的 0x1Cxx MDP 流**，对 SM8650 无效＝连显示流也被 detach（run#59 花屏定案候选：用户确认非反光、蓝屏前页持续存在）；同代 Waipio/Palima 平台正确用 {0x2800,0x2801,0x2803,0x2804,0x2C01}。本批四合一：①新建板级 `caihongPkg/Library/PlatformSecLib`（Waipio 流表，无 .S 依赖）+ DSC Sec.inf 块内重绑；②[5c] 行直读 apps_smmu GR0.ID0+SMR valid 计数（裁决 detach 是否执行/存续→SMMU 理论终审）；③x0 窗口转储封顶 256B（run#59 起 64KB 全量刷屏 6-10 分钟，Kernel_Slot 回收后守卫放行的副作用）；④文档。版本串 3.1-stage2-iter3.28。run#60 验收：花屏应消失；[5b] As64 + [5c] validSMRs 两行定 DMA 路线；蓝屏若仍在→按 As64/SMMU 结果走 Unusable+小 wim 或流修复线。
- **iter3.25**（run#56 活体轮 15 判读后）：[3d] 派发期 MAT ABSENT＝**符合 Mu 时序**（表在 ReadyToBoot 才建，派发期判定无裁决力）；RAM 行照片反光不可信（conv 出现 0x3/0x3EB/0x1D30 互斥读法）→ **免费定案手段＝热重启回 Android 后读 CHLG/CHDD 内存导出**（UEFI_Log@0x81CE4000 + Display_Reserved+0x1C00000，含完整 [3d@EoD] 文本）。新增 **ReadyToBoot 回调 [3d@RTB]**（Mu 建表同刻之后跑）：MAT 最终状态判定 + MAX_ADDRESS 占位指针发现即删除（InstallConfigurationTable NULL 重装，防假 MAT 毒化 bootmgr/winload）。版本串 3.1-stage2-iter3.25。
- **PE 部署完成（2026-12-20 设备线）**：BYDJ PE V4.0.3 已灌入 ESP(sda15)——**4Kn 原生 FAT32**（node 手写镜像：内核拒 512B-BPB"FAT-fs: logical sector size too small"→ 重生成 4096B 扇区/1 扇区簇/FSInfo@1/备份@6，vfat 挂载实证 OK）；ESP 内容 = efi\(bootaa64×2+microsoft\bcd+cipolicies) + boot\(boot.sdi+fonts+resources) + bootmgr.efi + sources\boot.wim(907MB)；设备临时文件已清。**下一步真机（run#48 或 run#47）**：Bds 应枚举 ESP `\EFI\BOOT\BOOTAA64.EFI` → bootmgfw → KEP(Bromine 命中) → WinPE 内核——[3c@EoD] 页同时给 ACPI 真值。
- **BYDJ PE V4.0.3 裁决（用户工具已验）**：boot.wim 950MB **ARM64** ✓（wimlib 实测 Architecture=ARM64，Win11 Enterprise 基）；**winload 10.0.28000.1450 命中链上 KEP 现有 Bromine semester（.text+0x4D0，shellcode 落位安全）——无需 giulia 式 26300 补丁**；KEP 已确认经链 DSC `BdsDxe.inf { NULL|KernelErrataPatcherLib }` 编入我方 BdsDxe ✓；ISO 桩含完整引导结构（bootaa64.efi×2/bootmgfw.efi/BCD/boot.sdi/fonts）。部署方案：ESP(FAT32) 放 efi\+boot\+bootmgr.efi+sources\boot.wim（950MB 装入 1GiB 紧凑可行，备选 boot.wim 挪 windows 分区改 BCD 指向）。
- **run#45 构建闭合**（head `f50641f`）：GenFfs 51、error 0；img 720896B sha256 `534cbe8165873dc928d81c5db69e14b50ac31fb32016bd42e14d3e7cb790b205`、fd sha256 `2f645833bfdfd1cefb14312d219b6e1b1afa13d1a6b3e9ad058807e9ddada0b5`。DTB 首批提取（fdtparse）：GICD 0x17100000/0x10000 + GICR 0x17180000/0x200000 + ITS 0x17140000/0x20000（arm,gic-v3/-its）✓、`/soc/psci arm,psci-1.0 method=smc` ✓、arch timer `/soc/timer arm,armv8-timer`（无 reg，系统中断）✓、reserved-memory 56 区全量在包（gunyah_hyp 0x80000000+0xE00000 四证闭环、xbl_aop_merged 0x81A00000+0x260000 罩住 XBL_DT/AOP——run#44 halt 地址即此区）；注：表内 Adsp_Mhi 行 2MB vs DTB 128KB（过保留无害，批 1 顺手修）；PCIe 控制器节点待深挖（pdc 外未匹配到 pci@ 命名）→ **修正边界后已深挖**（见下）。
- **批 1 进行中（2026-12-20 晚）**：giulia 双仓库浅克隆取参考（`acpi/ref/`：Lenovo TB321FU-DSDT.aml 19746B 出厂 Windows 权威参考 + giulia APIC/FACP/GTDT 仅存档）+ `docs/fdt/`（5115 节点全量事实；**ABL DTB 头 size 字段互换 quirk**——解析必须 off_strings 定界）。**giulia 表质量裁决（二进制直解）**：① APIC/GTDT **非规范**（GICD base 偏移错位、64 位字段字节序混乱）——印证其 README"手工编辑表"、其内核挂起相关，不可照搬；② FACP flags 实为 0x00300000（bit20 HW_REDUCED+bit21 SLEEP_LEGACY；README 误称 bit16，其 fix→0x00030000 反错），我方按规范 HW_REDUCED(bit20)+HEAD_LESS(bit22)=0x00500000、ARM_BOOT_ARCH=0x0002(PSCI)；③ 可用事实：UFS _HID=**QCOM24A5**（0x1D84000/0x15000）、GPIO QCOM2501、UART **QCOM1A16**@0x89C000/0x4000、SMMU PNP0C02 0x15000000/0x1000000、CPU 容器 ACPI0007 UID=index _STA=0x0B、**ECAM PCI0=0x60100000**（与我们 DTB reg cell 吻合——"活体 0x60300000 冲突"结案：那是内存窗口非 ECAM）；④ IRQ 其文混乱（SPI 直写），我方按规范 GSI=SPI+32（UFS 265→0x129）。本机 DTB 新证：RC0 /soc/qcom,pcie@1c00000 qcom,pci-msm domain0（reg 含 0x60000000/0xf1d+0x60100000/0x100000+pcie_sm 0x1d07000/0x7000）、RC1 @1c08000 domain1 0x40000000、UFS 中断 <0 0x109 4>、GPU SPI 0x12c、timer PPI 13/14/11/12→GSI 29/30/27/28。**acpi-check 工作流已扩展**：iasl -d 反汇编 `acpi/ref/*.aml` → .dsl 入产物（下轮取 Lenovo DSDT 文本作生成蓝本）。
- **分区阶段门（用户决策点，pad2-os 一手文档实证 INSTALL §4-§5/SAFETY Rule 0-6）**：GPT 重写=离线 `gpt-linux.py` 式流程（备份 sda 双 GPT → 缩 userdata（≥16GiB 下限）→ 末尾追加新分区+ESP → root ADB dd 写入 + SHA-256 回读 → `fastboot -w` → OxygenOS 首启验证）；只动 LUN0（sda），sdb–sdf 禁写；**EDL 非安全网（烧断 secure boot，禁 EDL 工具）**；**fastboot 必须 USB 2.0 线/集线器**（USB3 崩 ABL 进 dump mode）；`fastboot boot` 每冷启动至多一次（Keymaster SET_ROT 闩）；刷 boot 后须启动一次 OxygenOS（slot-successful）；不重锁 bootloader；OTA 前查 ARB。
- **iter3.11（可选，纯诊断增强）**：GraphicsConsole×3 缩放（BSD，提升 Bds 文本在 3000×2120 上的可读性；诊断页自绘不受影响）；CaiHongDiag 内存表自检页自动反映新增行（表驱动，无需改代码）。
- **批 1**（ACPI，门控未解除）：**决议：维持 §3.4 门控**——骨架 AML 为 generic 占位，无真机 UEFI dump 前嵌入无意义；giulia/shawude 坑表四项已录入 §7，设备恢复后评审一次完成 → 取消注释 → 3b 页 PRESENT 验证。
- **批 2**（存储 + 输入 + 内存地基；**我方决议：自写 BSD 适配器路线**）：① BSD UFS HC 适配器（寄存器图事实引用 Pad2UfsHc.h；GCC 0x00177004/0x00177024 待 DT 核对）→ 激活上游 UfsPassThru/ScsiBus/ScsiDisk/Fat；② BSD SPMI observer 按键驱动（地址/极性事实引用 Pad2Keys）；③ Sec FDT 保存 + handoff HOB（BSD，移植其 Sec 子集）→ RamManagerDxe/FdtRamManagerLib 自动激活；④ 高 DDR 保留行已在 iter3.10 表内。**不移植 GPL 代码**（Renegade GPLDrivers 先例备而不用）。
- **批 3**（USB Host 实验 + 菜单）：DWC3 强制（shawude 手法，bring-up 构建；pad2-os ADSP 属主警告先行评估）；自绘 BSD 菜单（参照其 Shelf 架构——我方 CaiHongDiag 帧缓冲渲染即菜单内核）；**PCIe ECAM/XPU 部分解码调查**（run#30 活体故障：ECAM+0x8 同步异常，与 ITS/SMMU 同批）；触摸 in-cell 无开源参照，单列难项。
- **全程**：RAM-boot 零刷写纪律不变（pad2-os/zlj/SunUEFI 三重印证）；Windows 侧 bring-up 全程有人值守（giulia/zlj 双警告：无电源/热管理长跑会毁坏硬件）。
