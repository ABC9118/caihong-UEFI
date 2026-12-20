# Stage 1C 交叉比对自查报告（对标 Windows-on-ARM 适配仓库）

> 日期：2026-12-19 · 范围：caihong 诊断 UEFI（Mu-Silicium `3aa95a72` pin，SM8650/pineapple，设备原型号 **OPD2404** OnePlus Pad Pro / 国际版 OnePlus Pad 2，运行系统属性 OPD2513 为移植镜像残留）· 方法：模块级组成对照 + 架构级对照 + run#23 BUILDLOG GenFfs 地面真值（43 文件）· 结论先行：**当前 1C 诊断固件组成未发现问题；端到端启动缺口全部已知、已量化、且均有同 SoC 工作参照解法；USB Host 墙出现首个开源候选解法（shawude DWC3 强制 Host）。**

## 0. 结论（TL;DR）

1. **无新 bug。** 我们的 FD 组成 = Mu-Silicium 工作平台（vayu，SM8550，同 pin `3aa95a72`）**开源子集的严格子集** + 诊断驱动；两个排除（RamManagerDxe、dpDynamicCommand）经对照验证为**正确**——vayu 包含它们是连同其厂商二进制协议发布方一起，我们树内无发布方，排除是唯一自洽选择。
2. **两个廉价开源补项**（零厂商依赖、vayu/Exynos 平台在用）：`RealTimeClockRuntimeDxe`（缺）、`CapsuleRuntimeDxe`（缺，次要）。
3. **ACPI 嵌入接线两头已预置**（FDF L63-67 注释块 + `acpi/` 骨架 + CI acpi-check），中间件 `caihongPkg/AcpiTables/AcpiTables.inf` **已 iter3.9 预 staged**（shawude 式 USER_DEFINED+[Binaries] ASL + 5 骨架 AML，CI iasl 编译、签名校验通过、AML 强制跟踪；FDF/DSC 注释接线 + 诊断 3b 协议自检验证页；启用 = §3.4 门控解除后取消注释）；现成模板有两个：vayu 的 `RuleOverride = ACPITABLE` 式与 shawude 的 `USER_DEFINED + [Binaries] ASL|*.aml` 式（更简单）。同 SoC 参照（giulia）给出三张坑表（MADT GICC UID/flags、FADT HW_REDUCED_ACPI/PSCI、ITS 条目）。
4. **USB Host 墙出现开源候选解**：shawude（SM8750）在 BDS/EBS 强制 DWC3 Host 模式（GCTL[13:12]=1 + QSCRATCH_HS_PHY_CTRL 清 Device 强制位）+ DSDT `PNP0D10`，Windows 原生 USBXHCI 接管——DWC3 基址 `0x0A600000` 与本机 DT 一致；**pineapple QSCRATCH 地址链已闭合**（内核 `dwc3-msm-core.c` `QSCRATCH_REG_OFFSET=0xF8800` → QSCRATCH `0x0A6F8800`，HS_PHY_CTRL `0x0A6F8810` = shawude sm8750 值，同 IP 布局）。属 bring-up 阶段 MMIO 写，不适用 1C 只读纪律；pad2-os 警告 USB 会话启动需认证 ADSP 固件、禁猜测 QSCRATCH 写作第二属主。
5. **GICR stride 修正**：giulia 硬件表 stride `0x40000` × 8 CPU = `0x200000` = 活体区域大小 → iter3.5 删除的 rd1@`0x171A0000`（stride 0x20000 推断）确认错误，**正确 rd1 候选 = `0x171C0000`**（仍须活体验证后按双证纪律加回）。
6. **触摸 IC 实证更正**（iter3.9）：主触摸 = **Novatek NT36532 in-cell**（DSI；stage1a 活体「novatek 全活体」已证）；**Goodix Berlin GT9916S = DT `status=disabled`**（qts trusted-touch pVM 配置——初稿误判为激活，已纠正）。原记录：**Goodix Berlin**（`qupv3_1_geni_se@ac0000/spi@a90000/goodix-berlin@0`）；面板 CSOT NT36532 2120×3000 与 SimpleFb PCD 自洽。Mu-Silicium 树内无开源触摸驱动；shawude 的 Synaptics S3910（SPMI）在 UEFI 阶段撞 SPMI XPU 墙（FAR `0x0C58A008`）放弃——我们的 Goodix 在 SPI 总线上，墙型不同但仍无现成开源驱动。
7. **型号闭环**：用户 2026-12-19 确认原型号 OPD2404；`OPD2513/OP6547L1` 属性为移植系统残留（与 DT/SoC/Adreno 750v2/LCD 证据冲突，文档早已以此为准）。
8. 本轮审计后**已按批 0 落地 iter3.8**（RTC/Capsule 两个开源驱动 + GICR rd1@0x171C0000 活体候选 + ECAM 活体实验，run#25 构建成功，证据 §Q）；**iter3.9**（`997ef9a`/`30282f8`/`d2cf540` 修复 3b 裸 FreePool 编译错误，run#28 构建中）：ACPI 批 1 预 staged（AcpiTables.inf + 5 骨架 AML + 注释接线 + 3b 协议自检验证页）+ pad2-os 同设备参照转移（开源 UFS 链/SPMI 按键/文件式启动项存储/回跳架构，详见 `docs/stage2-prep.md`）；其余批次建议见 §6。

## 1. 对照仓库与方法

| 仓库 | 基 | SoC/设备 | 状态 | 对照价值 |
|---|---|---|---|---|
| **Project-Silicium/Mu-Silicium**（`Platforms/Xiaomi/vayuPkg`）| 同 pin `3aa95a72` | SM8550 vayu | 工作平台 | **黄金对照**：同 base 同 pin 的开源子集范式（DXE.inc/FDF/DSC 全量） |
| **Stvev25/giulia-uefi-acpi**（+ DianKuang0120/giulia-acpi-archive）| Mu-Silicium | **SM8650 giulia（OnePlus Ace 5/13R）** | Mu UEFI ✓ → WinPE ✓ → Win11 内核启动 hang ✗ | **同 SoC** WoA 进行时；ACPI 接线/坑表/转移清单；硬件地址表（GICD/GICR/ITS/SMMU/UFS/MDSS 与本机逐一吻合）|
| **0Re0-8192/rm9-windows-arm64**（RedMagic 9 Pro）| Mu 系 | **SM8650** | **全功能 Windows 工作** | 北极星：UEFI 侧 bring-up 完整清单（经 giulia README 转述）|
| **shawude/oneplus13-sm8750-woa** | Mu-Silicium 补丁 | SM8750 dodge（OnePlus 13）| **Win11 桌面 ✓（8 核全开、15.1GB 内存识别）；USB OTG Host ✓（v35，DWC3 强制）；触摸 ✗（S3910 SPMI XPU 墙）** | **开源补丁全公开**（10 文件 patch + ACPI 套件 + 生成脚本）；RAM-boot 形态同我们 |
| **zlj857857-alt/onepluspad-2pro-woa**（ErhaiPack，代号 erhai）| Mu-Silicium（README 自述）| SM8750「一加平板 2 Pro」（3392×2400/Adreno 830——**比本机新一代，非同设备**）| Win11 ARM64 可用（GPU D3D11/Vulkan/视频硬解；触摸/传感器/背光 ✓；USB Host 扩展 ✓）| 方法论对照：RAM-boot UEFI 零刷写 + USB 驱动包 + 测试签名首启导入 + 保 Android 双活；UEFI 本体闭源 |
| **edk2-porting/edk2-msm**（Renegade）| EDK2 直移植 | 20+ SoC | 多设备工作 | 开源触摸（Synaptics TCM/RMI4）、boot menu、mass-storage 安装路径、per-device AML |
| **slwyts/Project-SunUEFI**（piano）| Mu-Silicium | SM8750 小米平板 8 Pro | Linux 端到端 ✓ / WoA 未启动 | 合体 BOOT 链、UEFI 内 fastboot 服务、persist 分区文件变量存储、UEFI 触摸可用 / USB Host ❌（同墙）|
| WOA-Project/mu_andromeda_platforms | Mu | SM8350（Surface Duo）| 历史源头 | Mu-Silicium 祖先，不单独对照 |
| **conasg/pad2-os**（Shelf 启动管理器，代号 caihong）| Mu-Silicium（uefi/mu，BSD）+ 自研 uefi/src | **SM8650P caihong（OPD2403——与本机同代同族；用户设备 OPD2404）** | **100% 开源零 blob**（uefi/src GPL-2.0-only + uefi/mu BSD）；Shelf 启动菜单/存储/按键/回跳全工作 | **同设备最高价值参照**：UFS 寄存器图/探针规格（Pad2UfsHc.h——**其 UfsPassThru 栈无 HC 适配器发布方=inert**；地址与我 evidence/74 全吻合）、SPMI observer 只读按键（地址表+极性设备实测）、ESP 文件式启动项存储（Pad2BootStore）、Android 原生回跳、RAM 容器交接；FD 布局/v4 头/RAM-boot 纪律与我方一致（独立印证）；转移清单+license 裁决见 `docs/stage2-prep.md` |

方法：① 模块级对照（vayu DXE.inc/FDF/DSC vs 我们的 DXE.inc/APRIORI.inc/FDF/DSC，以 run#23 BUILDLOG GenFfs 43 条为地面真值）；② 架构级对照（启动链/显示/变量/ACPI/IORT/输入/存储/USB/调试通道）；③ 同 SoC 参照转移（giulia/rm9/shawude 的实证结论直接映射到我们的门控项）。

## 2. 我们的 FD 实际组成（run#23 地面真值，43 文件 = 35 DRIVER + 6 APP + DXE_CORE + SEC）

- **APRIORI 排序 + DXE.inc 打包**（iter3.3 教训：APRIORI 只排序不打包，DXE.inc 重复列出）：Pcd、ReportStatusCodeRouter、StatusCodeHandler、RuntimeDxe、ArmCpuDxe、ArmGicDxe、Metronome、TimerDxe、ResetSystemRuntimeDxe、VariableRuntimeDxe、WatchdogTimerDxe、SecurityStubDxe、DevicePathDxe、DiskIoDxe、PartitionDxe、EnglishDxe、Fat、BdsDxe、HiiDatabaseDxe、EmbeddedMonotonicCounter、SimpleTextInOutSerial、PrintDxe、ConPlatformDxe、ConSplitterDxe、GraphicsConsoleDxe、SimpleFbDxe、UsbBusDxe、UsbKbDxe、UsbMassStorageDxe、Shell(app)、AcpiViewApp(app)。
- **FDF 直列**：SmbiosDxe、SmBiosTableDxe、IortDtDxe、CaiHongDiag（诊断巡游+CHDD/CHLG 导出，独有）。
- **Extra 链**（`QcomPkg/Extra.fdf.inc` → `SiliciumPkg/Extra.fdf.inc`）：BootGraphicsResourceTableDxe、SetupBrowserDxe、BootManagerMenuApp、MsBootPolicy、UFPLoader、ufpdevicefw、MassStorage(app)。
- **注释预置（门控中）**：AcpiTableDxe/AcpiPlatformDxe/`RuleOverride = ACPITABLE caihongPkg/AcpiTables.inf`（FDF L63-67）、DtPlatformDxe+DTB freeform（L72-79）、RamManagerDxe（L49-57 排除注记）、dp（L71-73 排除注记）。
- **DSC**：`USE_CUSTOM_DISPLAY_DRIVER=0`（SimpleFb 开源路径 ✓ 与 Mu-Silicium 官方分支一致）、SimpleFb PCD 3000×2120×32（与活体 GOP 模式一致 ✓）、MemoryMapLib/ConfigurationMapLib 板级覆盖 ✓、Shell 三库类。

## 3. 模块级对照（vs vayu 同 pin 工作平台）

| 类别 | vayu（工作） | 我们 | 判定 |
|---|---|---|---|
| 核心 13 件套（Pcd/StatusCode×2/Runtime/Cpu/Gic/Metronome/Timer/Reset/Variable/Watchdog/SecurityStub）| ✓ | ✓ | 一致 |
| 控制台栈 ConPlatform/ConSplitter/GraphicsConsole | ✓ | ✓ | 一致（BootManagerMenu 可渲染）|
| DiskIo/Partition/Fat/EnglishDxe | ✓ | ✓ | 一致（文件系统栈齐）|
| 显示 | vendor DisplayDxe（`USE_CUSTOM_DISPLAY_DRIVER=1`）或 SimpleFbDxe（=0）| SimpleFbDxe（=0）| **一致**——我们走官方开源分支 |
| SMBIOS | SmbiosDxe+SmBiosTableDxe（FDF 直列）| 同（已验证加载 ✓）| 一致 |
| **RTC** | `EmbeddedPkg/RealTimeClockRuntimeDxe` ✓ | **缺** | **F4 廉价补项** |
| CapsuleRuntimeDxe | ✓ | 缺 | F5 次要 |
| RamManagerDxe | ✓（连同厂商 Clock/DDR/Env 发布方）| 排除（无发布方）| **排除正确**（iter3.4 实证）|
| ACPI | AcpiTableDxe+AcpiPlatformDxe+`RuleOverride ACPITABLE` AML | 注释预置（门控 §3.4）| F3 |
| IORT | 无 IortDtDxe | 有（无 DTB 时惰性）| F10 观察项 |
| 厂商 Binaries/（Scm/Tz/Env/ChipInfo/Smem/ULog/Npa/CmdDb/Rpmh/CPR/Pdc/DALSYS/Clock/HALIOMMU/HWIO/Gpi/I2C/SPMI/Sdcc/UFS/TLMM/PlatformInfo/Buttons/Pmic/Charger/UsbPwrCtrl/Adc/Tsens/Limits/DDRInfo/UsbfnDwc3/UsbMsd/UsbDevice/UsbConfig/Hash/Cipher/Rng/PIL/ShmBridge）| ✓（vayu 含）| **全部不含**（政策墙 §2.6）| 已知缺口 = F6/F7/F8 的根因 |
| 触摸 | 厂商二进制（Mu-Silicium 树内**无开源触摸驱动**）| 无 | F8 |
| USB 主机 | XhciDxe 等厂商 init | 无（开源三件惰性）| F7 同墙（现有候选解 §5-F7）|
| Shell/AcpiViewApp | 无 | 有（诊断价值）| 我们更全 |
| 诊断巡游/导出 | 无 | **CaiHongDiag 独有** | 我们的增量 |

## 4. 架构级对照

| 维度 | Renegade(edk2-msm) | Mu-Silicium 平台（vayu）| SunUEFI（SM8750）| shawude（SM8750 dodge）| zlj/ErhaiPack（SM8750 erhai）| 我们（1C）|
|---|---|---|---|---|---|---|
| 启动链 | fastboot boot .img | BootShim+mkbootimg v4 | 合体 BOOT（选择器附加原厂内核后）| fastboot boot .img | **fastboot boot erhai-uefi-v21.img** | BootShim+mkbootimg v4 ✓ |
| 刷写风险 | 可 flash 分区 | 可 flash | 合体链免刷 UEFI | RAM-boot | **RAM-boot 零刷写（与我们的纪律一致）** | **RAM 零写入**（最安全迭代）|
| 显示 | vendor/SimpleFb | vendor 或 SimpleFb | SimpleFb 类 + 面板全初始化（Linux 侧）| SimpleFb（Logo 补丁）| 帧缓冲初始化 ✓ | SimpleFb 复用 splash ✓ |
| 变量存储 | 厂商分区 | 厂商 EnvDxe 等 | persist 分区独立文件 | （同 Mu-Silicium）| 闭源 | VariableRuntimeDxe 无后端（不持久）|
| ACPI | per-device AML 嵌入 | AcpiTables RuleOverride 嵌入 | Mu 系同款 | **AcpiTables.inf（USER_DEFINED+[Binaries] ASL）+ gen_acpi.py** | 闭源 | 门控中（FDF 注释预置 + acpi/ 骨架 + CI acpi-check）|
| 输入 | 开源 Synaptics 触摸 + 音量键 | 厂商 Buttons/触摸 | **UEFI 触摸可用**；USB Host ❌ | 触摸 ✗（S3910 SPMI XPU 墙）；USB OTG 扩展 ✓ | 触摸 ✓、传感器 9 路 ✓；USB Host 扩展 ✓ | 无（v1 范围外）|
| 存储 | 厂商 UFS + GPL BootSlot | 厂商 UFS/Sdcc | 合体链（原厂内核管存储）+ UEFI 分区只读 | UFS（WinPE 安装到 UFS 分区——UEFI 侧存储栈细节未公开）| UFS（Windows 装第二分区；UEFI 闭源）| 无内部存储路径 |
| USB | 厂商 | 厂商 | gadget fastboot 服务 | **DWC3 强制 Host（开源补丁！）** | 扩展 ✓（闭源）| 无（候选解见 F7）|
| 调试通道 | 串口 | 串口 | UEFI 内 fastboot gadget 服务 | 串口/面板 | 闭源 | **巡游屏显 + CHDD/CHLG + 帧缓冲串口**（独有）|
| GPU/Windows 侧 | WOA-Drivers | — | Mesa Turnip/Zink | BYDJ PE | **ErhaiPack（qcom_gpu.sys+a830_umd+Mesa Turnip/Zink+VPU35）** | 未开始（阶段 2+）|

## 5. 发现清单

- **F1 [确认·无问题]** 1C 诊断组成 = 工作平台开源子集的严格子集 + 诊断增量；43 文件地面真值与 FDF 完全一致；APRIORI/DXE 重复列出模式符合上游 giulia 惯例。
- **F2 [确认·排除正确]** RamManagerDxe（vayu 含它因有其厂商发布方）、dp（派发末期缺协议 ASSERT）排除经对照验证自洽。
- **F3 [缺口·门控中] ACPI 子系统**：Windows 硬需求。接线参考双模板：① vayu `AcpiTableDxe + AcpiPlatformDxe + RuleOverride=ACPITABLE <pkg>/AcpiTables.inf`（Common.fdf.inc 的 USER_DEFINED.ACPITABLE Rule 已随 include 引入 ✓）；② **shawude `AcpiTables.inf`（USER_DEFINED + `[Binaries] ASL|DSDT.aml/APIC.aml/FACP.aml/GTDT.aml`，345 字节 INF，最简）**。iter3.9 已预 staged：`caihongPkg/AcpiTables/AcpiTables.inf`（shawude 式 USER_DEFINED+[Binaries] ASL）+ 5 骨架 AML（CI iasl 编译、签名校验通过、AML 强制跟踪）+ FDF/DSC 注释接线 + 诊断 3b 协议自检验证页；启用 = §3.4 门控解除后取消注释。**坑表（giulia + shawude 双重实证，必须进 candidates 评审）**：① MADT GICC 全 UID=1/flags=0（未启用）——giulia 继承表即此坑，shawude 直接生成 8 GICC 正确条目；我们的 MADT TDL 候选须逐项核对 UID/enabled；② FADT 需 `HW_REDUCED_ACPI`+PSCI（`0x00030000`/`0x0002`），继承表常 hand-edit 错误；③ MADT GIC ITS 条目指向 `0x17140000`——giulia 移除实验中性，参考设备（Lenovo TB321FU，同 SM8650 出厂 Windows）MADT 带 ITS；注意我们的 MMIO 证据显示 ITS 在 DXE 阶段仅解码前 12 字节（§N）——MADT 描述与 MMIO 可解码性是两件事，嵌入决策按 §3.4 门控；④ ECAM 基址交叉核对：giulia 给 PCIe0 ECAM `0x60100000`，我们活体 /proc/iomem 为 `0x60300000`（DSDT.asl 已用 0x60300000 ✓）——以活体为准。
- **F4 [缺口·廉价] RTC 缺失**：`EmbeddedPkg/RealTimeClockRuntimeDxe`（RAM 后端，开源零依赖，vayu 与全部 Exynos 平台在用；库类链映射 `RealTimeClockLib=SiliciumNullPkg Null` 实现——vayu 同 pin 范式，EFI_TIME 读时间能力以 Null 库为限，真机确认）→ 批 0 顺手补（**iter3.8 已落实**）。
- **F5 [缺口·次要] CapsuleRuntimeDxe 缺失**（vayu 有）→ 批 0 可选。
- **F6 [缺口·架构] 变量存储**（iter3.9 修正）：链上 `PcdEmuVariableNvModeEnable=TRUE`（SiliciumPkg.dsc.inc L83 经 LanaiPkg→QcomPkg include 链生效）但 Mu_Basecore@pin 无 EmuVariable FVB 提供方（Variable/ 目录仅 MmVariablePei/Pei/RuntimeDxe）→ 无 NV 后端：读 NOT_FOUND、写失败（pad2-os 同形态，其自述不实现 runtime SetVariable）。参考解：pad2-os Pad2BootStore（ESP 双槽 64KiB 文件式启动项存储，PAD2BST1+CRC32+generation，fail-closed 校验）/ SunUEFI persist 分区文件。首启 fallback `\EFI\BOOT\BOOTAA64.EFI` 可绕开（非硬阻塞）→ 批 1/2 决策。详见 stage2-prep §5。
- **F7 [墙→port-ready/候选] 存储 + USB Host**（iter3.9 修正，pad2-os 同设备实证）：
  - **USB Host 候选开源解（新）**：shawude SM8750 补丁——BDS 与 EBS 两个时点读 DWC3 寄存器（`GSNPSID 0xC120`/`GCTL 0xC110`/`GUSB2PHYCFG 0xC200`/`GUSB3PIPECTL 0xC2C0`，基址 `0x0A600000` **与本机 DT `a600000.dwc3` 一致** ✓），QSCRATCH_HS_PHY_CTRL（SM8750 `0x0A6F8810`；pineapple 同址 `0x0A6F8810` ✓ 已闭合）清 Device 强制 VBUS/SESSVLD 位，GCTL `PRTCAPDIR[13:12]=1`（Host）+ 关时钟门控，DSDT 加 `PNP0D10` 节点 → Windows 原生 USBXHCI.sys 接管。注意事项：属 bring-up 阶段 MMIO 写（不适用 1C 只读纪律）；SM8750→pineapple 寄存器映射需 DT 验证（QSCRATCH 基址不同）；shawude 已在真机验证可行（v35 起 USB 扩展可用）。**本机 DT 证据**：策展 DT 含 `ssusb@a600000`（reg `0xa600000/0xd93c`，`dr_mode=otg`）、`hsphy@88e3000`、`ssphy@88e8000`——DWC3 核心基址与 shawude 方案完全同址 ✓；**QSCRATCH 地址链已闭合**（iter3.9）：内核 `dwc3-msm-core.c` `QSCRATCH_REG_OFFSET=0xF8800` → pineapple QSCRATCH 基址 `0x0A6F8800`、`HS_PHY_CTRL=0x0A6F8810`（= shawude sm8750 值，同 IP 布局；CGCTL +0x28/USB30_MODE_SEL +0x210 同推）。pad2-os 警告：USB 会话启动需认证 ADSP 固件、禁猜测 QSCRATCH 写作第二属主 → bring-up 实验项，不进 1C。详见 stage2-prep §4。
  - **内部存储 = 上游栈在链 + 适配器自写**（iter3.10 更正）：UfsPassThruDxe/ScsiBusDxe/ScsiDiskDxe 在 Mu_Basecore@pin **存在** ✓（消费 gEdkiiUfsHostControllerProtocol TO_START + gEdkiiUfsHcPlatform SOMETIMES_CONSUMES）+ 我方已在链的 DiskIo/Partition/Fat。**更正**：pad2-os 树内并无 HC 适配器模块（gEdkiiUfsHcPlatformProtocol 无发布方——其 DXE.inc 列的 UfsPassThru 栈实际 inert）；其**实证工作路径 = 菜单驱动内 raw MMIO 探针**（Pad2StorageProbe，GPL）。我方批 2 策略 = **自写 BSD HC 适配器**激活上游栈（寄存器图事实引用 pad2-os Pad2UfsHc.h：UFS MMIO 0x01D84000 ✓ 与我 evidence/74 一致、GCC_UFS_GDSC 0x00177004、GCC_UFS_AHB_CBCR 0x00177024、SMMU GR0 0x15000000 ✓、UFS SID 0x60 ✓、SMR bypass slot 搜索（SM8650 实测 slot 106）、Display SMR[4] 不动、WLUN 0xD0 唤醒、doorbell 写守卫、EBS quiesce 注意 CBAR 写 HYP trap）+ 可选 GPL 探针参照。墙的性质从「无驱动」降为「适配器自写（BSD 新代码）+ 真机验证」。详见 stage2-prep §2。
  - **最可行参照 = SunUEFI 合体 BOOT 链**（选择器附加于原厂内核之后，存储/触摸归原厂内核驱动管，UEFI 只做选择与交接）→ 批 3 战略评估。
- **F8 [缺口·重要] 输入链**（iter3.9 更正）：主触摸 = **Novatek NT36532 in-cell**（DSI；stage1a 活体「novatek 全活体」已证；策展 DT 中 CSOT nt36532 面板节点 + SPI 侧 nt36532@0 承载 touchpanel 属性）。**Goodix Berlin GT9916S = DT `status=disabled`**（qts trusted-touch pVM 配置）——初稿误判为激活，已纠正。原记录触摸 IC = **Goodix Berlin**（`qupv3_1_geni_se@ac0000/spi@a90000/goodix-berlin@0`，属性 `goodix,config-name`/`goodix,firmware-name`）；面板 = CSOT NT36532 2120×3000 dual DSC 144Hz（与 SimpleFb PCD 3000×2120 自洽 ✓）。开源 UEFI 触摸驱动：Mu-Silicium 树内无（厂商二进制）、Renegade 仅 Synaptics（不可移植到 Goodix）；shawude 的 S3910（SPMI）墙记录（QUP1 SE4 `FIFO_IF_DISABLE=1` GPI-only + UEFI SPMI XPU fault `FAR 0x0C58A008`）提示**SPMI 类触摸在 UEFI 阶段的风险**——我们的 Goodix 在 **SPI** 总线上（控制器不同，墙型不同，但同样无现成驱动）。ButtonsDxe 为厂商二进制。**近期输入 = SPMI observer 按键**（pad2-os Pad2Keys：ARB_CORE 0x0C400000/ARB_CFG 0x0C42D000/ARB_OBS 0x0C440000；PMK8550 PON SID0 PPID 0x013 RT_STS 0x1310 bit7 电源/bit6 RESIN=音量上；PM8550 GPIO6 SID1 PPID 0x18D RT_STS 0x8D10 bit0 低有效=音量下；仅 EXT_READL 一字节命令、零 PMIC 写；observer 通道 = ARB_OBS + 0x20×APID；caihong 极性 pad2 设备实测）——port-ready，GPL-2.0（源自 SunUEFI EarlyKeys）。in-cell DDIC 触摸驱动无开源 UEFI 参照 = 阶段 2+ 难项。详见 stage2-prep §3。
- **F9 [文档卫生]** FDF L73 注释引用的 `caihong-device-tree-redacted.tar` 在 info 库根 ✓（存在）；`caihongPkg/AcpiTables.inf` 被注释引用但未创建（预置时补）；`acpi/asl/DSDT.asl` 当前仅 8 CPU + PCI0（设计如此，非问题）。
- **F10 [观察项]** IortDtDxe 在链但无 DTB 时惰性（与 IORT 门控一致，无需动作）；**GICR stride 修正**：giulia 硬件表 stride `0x40000` × 8 CPU = `0x200000` = 活体 GICR 区域大小 → iter3.5 删除的 rd1@`0x171A0000`（stride 0x20000 推断）确认错误，**rd1 正确候选 = `0x171C0000`**（仍须活体双证后加回）；FvSimpleFileSystemDxe **不在 Mu_Basecore 裁剪树内**（raw 404 + Mu-Silicium 代码搜索为空；Renegade 全量 EDK2 才有）——非"廉价补"项，iter3.8 已从批 0 剔除。
- **F11 [确认·表完善+重纳入] iter3.10（pad2-os UEFI 树逐行比对，证据 §S）**：① MemoryMapLib 补 9 行 DT 固定地址 carved 区（cpusys_vm 4M@0x80E00000/adsp_mhi 2M@0x81F00000/global_sync 1M/tz_stat 1M/qdss 32M/mpss_dsm 73M/mpss_dsm_2 8M 全 dt-live no-map 零重叠 + ramoops/mem_dump 高 DDR dt-candidate）；**HYP 0xE00000 三证**（本机 DT + giulia 同 SoC 表 + 活体表）——pad2-os 的 0x1200000 对本机错误（大 4MB 且与 DT cpusys_vm_region 重叠）；② RamManagerDxe 重纳入 + 开源 FdtRamManagerLib（BSD 移植，DSC RamManagerLib 库覆盖）——优雅降级源码验证（无 handoff HOB→EFI_NOT_FOUND→ManageRam 释放缓冲返回、无内存图副作用、DXE 派发继续），1C 行为与 iter3.4 排除时一致，阶段 2 Sec FDT 保存后自动激活；③ UFS nuance 更正：pad2-os 树内无 HC 适配器模块（其 UfsPassThru 栈 inert，实证路径=raw MMIO 探针 GPL）→ 批 2 改自写 BSD 适配器；④ 其余库层表（ConfigurationMapLib 逐值一致；EnableMultiCoreFvDecompression 我方 0 = yake 活体配方 vs 其 1，维持 0）；栈 PCD/SimpleFb/FD 布局/v4+gzip 全部一致。
- **F12 [真机实证·已修] iter3.10→3.11**：run#29 真机（6a92373）RamManagerDxe 派发命中上游 ManageRam 失败路径缺陷——`EFI_MEMORY_RANGE *MemoryRange` 未初始化局部 + FdtRamManagerLib 失败路径不写 Out → cleanup `FreePool(垃圾)` → DxeCore `ASSERT Pool.c(730)` halt（真机抓拍屏 2；诊断巡游未开始）。pad2-os 同源码不暴露（其 Sec 恒提供 handoff HOB，GetUsableMemoryRanges 恒成功）——**参照工程的「优雅降级」需经失败路径真机验证，其工程从未走过该路径**。修复：我方 FdtRamManagerLib 入口 `*Range=NULL;*RangeCount=0`（iter3.11 `0c807ff`，run#30 构建成功）。附：iter3.10 MemoryMapLib 9 新行真机通过 PEI 校验（屏 1 内存图 dump 实证）。
- **F13 [真机实证·已门控] iter3.12**：run#30（0c807ff）ECAM 活体实验 halt——bus0 dev0 fn0 配置空间 +0x0/+0x4 部分解码（非 FF，预期 RC 桥 17CB:0113），`Rd32(ECAM+0x8)` 同步外部异常（PC=CaiHongDiag+0x2A0C，X8=X22=0x60300008）——与 ITS（run#21）同类「活体基址 ≠ DXE 可解码窗口」。处置：ECAM 枚举按双证纪律移出默认巡游（实验门控；枚举函数移除——git 历史 `379610d` 可回取；run#31 因 -Werror unused-function 构建失败，run#32 重建）；PCIe ECAM 的 DXE 阶段 MMIO/XPU 部分解码机制 = 阶段 2 bring-up 调查项（与 ITS/SMMU 同批）。同轮活体成果：RamManagerDxe 优雅 NOT_FOUND 派发继续（F12 修复实证）；GICR rd1 候选转正（全字解码）；3b ABSENT 按设计；RTC 驱动活体；MemoryMapLib 9 新行 hob=1 在场。
- **F15 [批 2 落地] iter3.13（run#33 构建中）**：设备无关三件套入链——① CaiHongUfsHc（BSD 新写；HC/平台协议 + 控制器 DP；GCC/SMMU/唤醒/EBS 序列事实引用 Pad2UfsHc.h；不实现 doorbell 写守卫——bring-up 需写）；② CaiHongSpmiKeys（BSD 新写；observer 只读 EXT_READL；首读探针失败=惰性）；③ 板级 Sec（上游基座 + x0/x1/x2 捕获 + FDT 保存 + handoff HOB 0x639ed802——RamManagerDxe 自动激活前提）。接线：DXE.inc/APRIORI/DSC（+5 [Components] + UefiScsiLib|MdePkg 映射——**UefiScsiLib 实现在 MdePkg/Library（mu_basecore 保留），初查 MdeModulePkg 404 为子树错误**）/FDF（Sec 替换）。MemoryMapLib +3 SPMI 行。组成对照结论更新：pad2-os 存储栈 inert 是因其无适配器（**非偏移映射问题**——edk2 UfsHci.h 与 pad2 映射逐字一致，无需翻译层）。**run#33 GenFds 0011**（板级 Sec 与上游 Sec 同 BaseName+FILE_GUID 不允许共存）→ 板级 Sec 重命名 CaiHongSec + 新 GUID 6F1A4B32，run#34 重建。**run#38 真机失败→run#39 修复**（F16）：板级 Sec 停于 `Decompress GetInfo Failed - Invalid Parameter`——链上 DSC 对上游 Sec 路径的 `NULL|LzmaCustomDecompressLib` 模块级强制链接不随路径迁移，板级 Sec 失去 LZMA 构造器→handler 表空；板级 DSC 复制同形键控块后 run#39 闭合（Sec TE 0xdeac→0xfeac 恢复上游等大）。真机验证点见证据 §W。
- **F14 [真机闭合] iter3.12 run#32（d311451）**：巡游 [1]-[8] 完整闭合（ECAM 门控页不 halt、rd1 转正窗口再验证、CHDD/CHLG 导出宣布、read-only 声明页）；Bds 链干净运行至 v1 设计终态屏 `Failed to Find an Operating System!`——良性 Not Found 链全可解释：RamManager（无 handoff HOB，F12 修复）、BGRT（AcpiTable 协议 ABSENT=3b 门控必然镜像）、SetupKeypad（无 STI 输入通道）、MsBootPolicy（无 USB 主机初始化）。**1C 诊断固件 v1 功能完整闭合**；下一阶段 = 批 2（stage2-prep §10：自写 BSD UFS HC 适配器 + SPMI 按键 + Sec FDT 保存）。
- **F16 [构建裁决·纪律] iter3.13（run#38 真机→run#39 修复）**：**链上 DSC 的模块级库强制链接（`NULL|lib.inf`）按 INF 路径键控**——板级复制/分叉上游模块（Sec）后，键控绑定不随新路径迁移，模块 inf 未列的库（其构造器负责注册 guided-section handler）静默丢失。静态定位手段：BUILD_REPORT 库列表 diff（d311451 Sec 段有 `LzmaCustomDecompressLib + LzmaDecompressLibConstructor`、38844f5 CaiHongSec 段无）+ TE 尺寸差（整 0x2000=8KB=LzmaDec 代码量）+ FD 字节级验证排除 GenFds 产物问题（guided section 合法：EE4E5898/dataOff 0x18/attr 1/alone 头 props 0x5d dict 16MB）。**纪律：板级复制上游模块路径时，必须同步复制链 DSC 中所有键控到该路径的 `<LibraryClasses>` 块**（本次 = `SiliciumPkg/Sec/Sec.inf { NULL|MdeModulePkg/Library/LzmaCustomDecompressLib/LzmaCustomDecompressLib.inf }` → `caihongPkg/Sec/Sec.inf` 同形块）。

- **F17 [纪律违例·自审] iter3.17（run#44 真机 halt → iter3.18 修复）**：[2b] 后备扫描把 XBL_DT 地址**抄自照片误读**硬编码 0x81C00000——表内真实值 XBL_DT=0x81A00000/0x40000、0x81C00000=AOP（且两行均标 `uefi-gate` 未活体验证）。读 AOP → 同步外部异常 halt（FAR=0x81C00000/ESR=0x96000010/PC=CaiHongDiag+0x28E8）。**双重违例**：① 未对照 MemoryMapLib 源码核对地址（源码即权威，照片只是显示）；② 扫描了标 uefi-gate 的窗口（§N 纪律：未活体验证禁扫）。修复=删除扫描留墓碑；副产品=AOP XPU 保护转正活体证据。**纪律重申：diag 代码里任何硬编码地址必须从表源码 grep 取值，新增窗口扫描必须先过 uefi-gate 检查——违例即 halt 一轮。**

## 6. 建议批次计划（设备恢复后执行；每批一次构建 + 一次真机，巡游不回归）

- **批 0（开源零依赖）**：RealTimeClockRuntimeDxe、CapsuleRuntimeDxe（**iter3.8 已落实这两项**；FvSimpleFileSystemDxe 核实不在裁剪树，剔除）；预置 AcpiTableDxe+AcpiPlatformDxe（无 AML 时惰性）；创建 `caihongPkg/AcpiTables.inf` 骨架（shawude 模板）。
- **批 1（ACPI + 变量）**：AML 嵌入（按 §3.4 门控解除条件：MADT GICC UID/flags、FADT 标志、ITS 条目、ECAM 基址逐项过坑表）；变量存储方案决策（SunUEFI persist 文件 vs 厂商 EnvDxe 政策裁决）。
- **批 2（输入）**：SPMI observer 按键移植（pad2-os 只读方案，地址表+极性实测；GPL-2.0 license 裁决先行）→ 最小菜单输入；触摸（NT36532 in-cell，无开源 UEFI 参照）单列阶段 2+ 难项；ButtonsDxe 同裁决。
- **批 3（存储/USB 战略）**：合体 BOOT 链评估（SunUEFI 模式）vs 厂商二进制政策局部开闸（UFSDxe/Xhci/UsbfnDwc3）vs 开源 UFS 移植（无现成候选）；**USB Host 可先行验证 shawude DWC3 强制方案**（pineapple QSCRATCH 地址链已闭合 0x0A6F8800/0x0A6F8810 + EBS 时点写入 + PNP0D10 DSDT 节点——注意这是 bring-up 行为，须在专门的 bring-up 构建中做，不进 1C 只读诊断固件；pad2-os 警告 USB 会话需认证 ADSP 固件、禁猜测 QSCRATCH 写作第二属主）。
- **全程参照**：giulia 的 MuChain 转移清单（PCIe0+WLAN 上电、UFS 写保护、ADSP pmic_glink 电池数据、触摸探测、**Gunyah 看门狗跨 ExitBootServices 保活**——rm9 全工作印证）与 `LogToFileDxe`（giulia：UEFI 日志写 ESP 文件，优于我们 CHDD/CHLG 内存区方案，供阶段 2 参考）；shawude 的 WinPE 首启自动导入测试签名证书 + 驱动套件安装流程（zlj ErhaiPack 同款）。

## 7. 风险与纪律重申

- **安全**：giulia 明确警告——无电源/热管理的 Windows 运行已毁坏过同类硬件（电池鼓包、GPT 被改写）；zlj 的已知限制含「持续高负载 3D 场景可能黑屏或整机硬复位，触发条件仍在排查」。我们的 FD 同样无 PMIC/thermal（厂商墙），Windows 侧 bring-up 全程须有人值守、不可无人长跑。
- **纪律**：双证窗口纪律（§N）继续适用于所有寄存器窗口加回；ACPI 嵌入继续遵守 §3.4 门控；RAM 零写入/快速启动形态使我们与 shawude/zlj/SunUEFI 的主流实践一致（均 RAM-boot 保 Android），迭代安全性优于 flash 形态（giulia flash boot_a）。
- **命名纪律**：zlj 库名「onepluspad-2pro」与 erhai（SM8750/Adreno 830/3392×2400）和本机（caihong/OPD2404/SM8650/Adreno 750/3000×2120）差一档硬件代际——**repo 命名不作机型依据**（与 PROJECT-STATE §1 规则一致）；shawude 的 dodge = OnePlus 13 手机，同样仅作方法参照。

## 8. 附：对照仓库速查

- Mu-Silicium（同 pin）：`Platforms/Xiaomi/vayuPkg/{Include/DXE.inc, vayu.fdf, vayu.dsc}`、`SiliciumPkg/Extra.fdf.inc`、`SiliciumPkg/Common.fdf.inc`（Rule 定义，含 ACPITABLE RuleOverride）、`QcomPkg/Drivers/` 仅 2 个开源驱动（IortDtDxe、DisplayReEnablerDxe）。
- giulia（同 SoC）：`drivers/`（AcpiTablesDxe/PsciDiagDxe/FdtDxe/LogToFileDxe）、`dslv/`、`tools/`（fix_uid/fix_fadt/strip_its/patch_kep/gen_acpi_data）、`ref/Lenovo-TB321FU-DSDT.aml`（同 SoC 出厂 Windows 参考表）、硬件表（GICD 0x17100000/GICR 0x17180000 stride 0x40000/ITS 0x17140000/SMMU 0x15000000/UFS 0x1D84000/MDSS 0x0AE00000/UART 0x898000/PCIe0 ECAM 0x60100000）。
- shawude（SM8750）：`patches/mu-silicium-dodge-woa.patch`（156KB，10 文件：dodgePkg APRIORI/DXE/MemoryMapLib/dsc/fdf + PakalaPkg.dsc.inc + PlatformBootManager.c/.inf（DWC3 Host 强制）+ BootLogo.bmp + SiliciumPkg BootManager.c）、`acpi/dodge/`（DSDT/APIC/FACP/GTDT .aml + AcpiTables.inf）、`scripts/gen_sm8750_acpi.py`（8 Oryon 6+2 + USB0 PNP0D10 @0x0A600000 IRQ 0xA5）、`images/Mu-dodge-WOA-v35-usb-host.img`、`winpe-esp-template/`。
- zlj/ErhaiPack（erhai，SM8750）：`docs/{ARCHITECTURE,FAQ,INSTALL}.md`（RAM-boot 零刷写架构、GPU 栈 D3D11/Vulkan/Turnip/Zink、VPU35、首启测试签名导入、USB 安装流程）、`CHANGELOG.md`（已知限制：3D 高负载硬复位排查中、驱动版本须配套）。
- SunUEFI：README（合体 BOOT、UEFI fastboot 服务、persist NVRAM 文件、UEFI 触摸 ✓/USB Host ❌）。
- Renegade：wiki 安装指南（mass-storage UAS 安装路径）、开源 SynapticsTCMDxe/Rmi4Dxe、BootSlotDxe（GPL）。
- rm9（0Re0-8192）：同 SoC 全工作 Windows 的 UEFI 侧 bring-up 清单来源（经 giulia README 转述）。

## 9. 本轮追加（2026-12-19，用户指定两库 + 型号声明）

- **型号闭环**：用户声明设备原型号 **OPD2404**（OnePlus Pad Pro / 国际版 OnePlus Pad 2）。与既有 DT/SoC 证据链（`Pineapple MTP,caihong`、SM8650、Adreno 750v2、LCD、UFS/PCIe/MDSS 地址）完全一致；`OPD2513/OP6547L1` 属性 = 移植系统镜像残留。证据文档 §A 头、`upstream-source-audit.md`、`hardware-baseline.md`、info 库 `DEVICE-BASELINE.md` 已同步更正/闭环标注。
- **shawude/oneplus13-sm8750-woa 要点**：Mu-Silicium 补丁 10 文件全公开；8 核 Oryon 全开（WHEA 0x124 已解）；Win11 桌面实测（BYDJ PE 26100.1742，15.1GB 内存识别）；USB OTG Host 强制（v35，DWC3 GCTL + QSCRATCH + PNP0D10）；触摸 S3910 因 QUP1 SE4 GPI-only + SPMI XPU 墙放弃；ACPI 套件 + 生成脚本全公开；`fastboot boot` RAM 形态。
- **zlj857857-alt/onepluspad-2pro-woa（ErhaiPack）要点**：代号 erhai，SM8750/Adreno 830/3392×2400（比本机新一代）；UEFI 镜像 `erhai-uefi-v21.img` 闭源但架构公开（XBL→ABL→fastboot boot 内存运行、零分区写入、Android 可正常回退）；Windows 11 装第二分区（FAT32 ESP + NTFS），WinPE 首启自动导入测试签名证书 + 安装 ErhaiPack 驱动套件（qcom_gpu.sys + a830_umd + Mesa Turnip/Zink + VPU35）；触摸/传感器/背光/USB 扩展可用；相机/外接显示/磁吸键盘充电未适配；3D 高负载硬复位排查中。
- **conasg/pad2-os 要点（iter3.9 新增，同设备最高价值）**：100% 开源零 blob Shelf 启动管理器（uefi/src GPL-2.0-only + uefi/mu BSD）。存储实证路径 = 菜单内 raw MMIO 探针（Pad2StorageProbe，GPL；寄存器图 Pad2UfsHc.h：UFS MMIO 0x01D84000 ✓、GCC_UFS_GDSC 0x00177004/AHB_CBCR 0x00177024、SMMU GR0 0x15000000 ✓、UFS SID 0x60 ✓、SMR bypass slot 搜索（SM8650 实测 slot 106）、Display SMR[4] 不动、WLUN 0xD0 唤醒、doorbell 写守卫、EBS quiesce 注意 CBAR 写 HYP trap）——**其 UfsPassThru 栈无 HC 适配器发布方=inert，我方批 2 自写 BSD 适配器**；SPMI observer 只读按键（ARB_CORE 0x0C400000/ARB_CFG 0x0C42D000/ARB_OBS 0x0C440000，PON SID0/PPID 0x013 RT_STS 0x1310 bit7 电源/bit6 RESIN=音量上，GPIO6 SID1/PPID 0x18D RT_STS 0x8D10 bit0 低有效=音量下，仅 EXT_READL 零 PMIC 写，极性设备实测）；ESP 文件式启动项存储 Pad2BootStore（PAD2BST1+CRC32 双槽 fail-closed，自述不实现 runtime SetVariable）；Android 原生回跳（oplusboot.mode 只读解析 + 容器内核 CopyMem + ExitBootServices 64 次重试）；RAM 容器 0xA8000000-0xB8000000 魔数 PAD2EFI2/3；Sec 保存 ABL FDT（0xD00DFEED 校验）+ handoff HOB；高 DDR 调试区 0xAFE5C0000/0xAFE800000 保留检查。其 toml FD 0xA7100000/0x400000 + v4 头 + RAM-boot 优先纪律与我方一致（独立印证）；菜单=BootManagerLib 补丁方式、输入=按键非触摸。转移清单与 license 裁决见 `docs/stage2-prep.md`。
- **两库对本项目的直接转移**：① AcpiTables.inf 最简模板（F3）；② USB Host 强制方案（F7 候选）；③ MADT 8 GICC 正确生成参照（F3 坑表①双库印证）；④ WinPE 首启 + 测试签名 + 驱动套件的安装链形态（批 3 参考）；⑤ RAM-boot 零刷写纪律得到三个独立项目（shawude/zlj/SunUEFI）共同验证——我们的形态选择正确。
