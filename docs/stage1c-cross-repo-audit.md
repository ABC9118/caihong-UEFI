# Stage 1C 交叉比对自查报告（对标 Windows-on-ARM 适配仓库）

> 日期：2026-12-19 · 范围：caihong 诊断 UEFI（Mu-Silicium `3aa95a72` pin，SM8650/pineapple，OnePlus Pad Pro OPD2513）· 方法：模块级组成对照 + 架构级对照 + run#23 BUILDLOG GenFfs 地面真值（43 文件）· 结论先行：**当前 1C 诊断固件组成未发现问题；端到端启动缺口全部已知、已量化、且均有同 SoC 工作参照解法。**

## 0. 结论（TL;DR）

1. **无新 bug。** 我们的 FD 组成 = Mu-Silicium 工作平台（vayu，SM8550，同 pin `3aa95a72`）**开源子集的严格子集** + 诊断驱动；两个排除（RamManagerDxe、dpDynamicCommand）经对照验证为**正确**——vayu 包含它们是连同其厂商二进制协议发布方一起，我们树内无发布方，排除是唯一自洽选择。
2. **两个廉价开源补项**（零厂商依赖、vayu/Exynos 平台在用）：`RealTimeClockRuntimeDxe`（缺）、`CapsuleRuntimeDxe`（缺，次要）。
3. **ACPI 嵌入接线两头已预置**（FDF L63-67 注释块 + `acpi/` 骨架 + CI acpi-check），缺中间件 `caihongPkg/AcpiTables.inf`；同 SoC 参照（giulia）给出精确接线与三张坑表（MADT GICC UID/flags、FADT HW_REDUCED_ACPI/PSCI、ITS 条目）。
4. **三堵跨项目同墙**（我们与 SunUEFI/Renegade 一样撞）：UEFI 阶段 USB Host（无厂商 USB init）、内部存储（UFS 厂商二进制）、触摸（Mu-Silicium 树内无开源 Goodix 驱动）。最可行参照形态 = **SunUEFI 合体 BOOT 链**（原厂内核管存储/选择器附加）与 **giulia 的 MuChain 清单**（同 SoC 全工作 rm9 的 UEFI 侧 bring-up 列表）。
5. **GICR stride 修正**：giulia 硬件表给 stride `0x40000` × 8 CPU = `0x200000` = 活体区域大小（吻合！）→ 我们 iter3.5 删除的 rd1 候选 `0x171A0000`（stride 0x20000 推断）确实错；**正确 rd1 候选 = `0x171C0000`**（仍须活体验证后按双证纪律加回）。
6. 本轮**只审计不改码**；批次建议见 §6。

## 1. 对照仓库与方法

| 仓库 | 基 | SoC | 状态 | 对照价值 |
|---|---|---|---|---|
| **Project-Silicium/Mu-Silicium**（`Platforms/Xiaomi/vayuPkg`，SM8550）|  ours（同 pin `3aa95a72`）| SM8550 | 工作平台（DXE.inc/FDF/DSC 全量对照）| **黄金对照**：同 base 同 pin 的开源子集范式 |
| **Stvev25/giulia-uefi-acpi**（+ DianKuang0120/giulia-acpi-archive）| Mu-Silicium | **SM8650（同 SoC）** | Mu UEFI ✓ → WinPE ✓ → Win11 内核启动 hang ✗ | 同 SoC WoA 进行时；ACPI 接线/坑表/转移清单 |
| **0Re0-8192/rm9-windows-arm64**（RedMagic 9 Pro）| Mu 系 | **SM8650（同 SoC）** | **全功能 Windows 工作** | 北极星：UEFI 侧 bring-up 完整清单 |
| **edk2-porting/edk2-msm**（Renegade）| EDK2 直移植 | 20+ SoC | 多设备工作 | 开源触摸驱动（Synaptics）、boot menu、mass-storage 安装路径、per-device AML |
| **slwyts/Project-SunUEFI**（小米平板 8 Pro，SM8750）| Mu-Silicium | SM8750 | Linux 端到端 ✓ / WoA 未启动 | 最新社区形态：合体 BOOT 链、UEFI 内 fastboot 服务、persist 分区文件变量存储、UEFI 触摸可用 |
| WOA-Project/mu_andromeda_platforms | Mu | SM8350（Surface Duo）| 历史源头 | Mu-Silicium 的祖先，不单独对照 |

方法：① 模块级对照（vayu DXE.inc/FDF/DSC vs 我们的 DXE.inc/APRIORI.inc/FDF/DSC，以 run#23 BUILDLOG GenFfs 43 条为地面真值）；② 架构级对照（启动链/显示/变量/ACPI/IORT/输入/存储/USB/调试通道）；③ 同 SoC 参照转移（giulia/rm9 的实证结论直接映射到我们的门控项）。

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
| USB 主机 | XhciDxe 等厂商 init | 无（开源三件惰性）| F7 同墙 |
| Shell/AcpiViewApp | 无 | 有（诊断价值）| 我们更全 |
| 诊断巡游/导出 | 无 | **CaiHongDiag 独有** | 我们的增量 |

## 4. 架构级对照

| 维度 | Renegade(edk2-msm) | Mu-Silicium 平台（vayu）| SunUEFI（SM8750）| 我们（1C）|
|---|---|---|---|---|
| 启动链 | fastboot boot .img（boot header 包装）| BootShim+mkbootimg v4 | **合体 BOOT**：选择器附加在原厂内核后（绕 ABL recovery-pvmfw 限制、保 Android）| BootShim+mkbootimg v4 ✓（同 Mu-Silicium）|
| 刷写风险 | 可 flash 分区 | 可 flash | 合体链免刷 UEFI | **RAM 零写入**（fastboot boot 只读迭代，最安全）|
| 显示 | vendor/SimpleFb | vendor 或 SimpleFb | SimpleFb 类 + 面板全初始化（Linux 侧）| SimpleFb 复用 splash ✓ |
| 变量存储 | 厂商分区 | 厂商 EnvDxe 等 | **persist 分区独立文件**（无 SPI flash 设备的参考解法）| VariableRuntimeDxe 无后端（不持久）|
| ACPI | per-device AML 嵌入 | AcpiTables RuleOverride 嵌入 | （Mu 系同款）| 门控中（FDF 注释预置 + acpi/ 骨架）|
| 输入 | 开源 Synaptics 触摸 + 音量键 | 厂商 Buttons/触摸 | **UEFI 触摸可用**；UEFI USB Host ❌（同墙）| 无（v1 范围外）|
| 存储 | 厂商 UFS + GPL BootSlot | 厂商 UFS/Sdcc | 合体链（原厂内核管存储）+ UEFI 分区只读 | 无内部存储路径 |
| 调试通道 | 串口 | 串口 | **UEFI 内 fastboot gadget 服务**（日志/截图/分区读/启动请求，无屏调试）| **巡游屏显 + CHDD/CHLG + 帧缓冲串口**（独有）|

## 5. 发现清单

- **F1 [确认·无问题]** 1C 诊断组成 = 工作平台开源子集的严格子集 + 诊断增量；43 文件地面真值与 FDF 完全一致；APRIORI/DXE 重复列出模式符合上游 giulia 惯例。
- **F2 [确认·排除正确]** RamManagerDxe（vayu 含它因有其厂商发布方）、dp（派发末期缺协议 ASSERT）排除经对照验证自洽。
- **F3 [缺口·门控中] ACPI 子系统**：Windows 硬需求。接线参考 = vayu `AcpiTableDxe + AcpiPlatformDxe + RuleOverride=ACPITABLE <pkg>/AcpiTables.inf`（Common.fdf.inc 的 USER_DEFINED.ACPITABLE Rule 已随 SiliciumPkg/Common.fdf.inc 引入 ✓）。我们缺：`caihongPkg/AcpiTables.inf`（注释引用但未创建）+ AML 编译嵌入步骤（giulia 用 iasl + `gen_acpi_data.py` 生成 AcpiTablesData.c）。**坑表（giulia 实证，必须进 candidates 评审）**：① 继承 MADT 的 GICC 全 UID=1/flags=0（未启用）→ 我们的 MADT 候选须逐项核对 UID/enabled；② FADT 需 `HW_REDUCED_ACPI`+PSCI 标志（`0x00030000`/`0x0002`），继承表常 hand-edit 错误；③ MADT GIC ITS 条目指向 `0x17140000`——giulia 移除 ITS 实验中性，但**参考设备（Lenovo TB321FU，同 SM8650 出厂 Windows）MADT 带 ITS**；注意我们的 MMIO 证据显示 ITS 在 DXE 阶段仅解码前 12 字节（§N）——MADT 描述与 MMIO 可解码性是两件事，嵌入决策按 §3.4 门控；④ ECAM 基址交叉核对：giulia 给 PCIe0 ECAM `0x60100000`，我们活体 /proc/iomem 为 `0x60300000`（DSDT.asl 已用 0x60300000 ✓）——以活体为准，DT 侧再核对。
- **F4 [缺口·廉价] RTC 缺失**：`EmbeddedPkg/RealTimeClockRuntimeDxe`（RAM 后端，开源零依赖，vayu 与全部 Exynos 平台在用）→ 批 0 顺手补。
- **F5 [缺口·次要] CapsuleRuntimeDxe 缺失**（vayu 有）→ 批 0 可选。
- **F6 [缺口·架构] 变量存储无后端**：参考解 = SunUEFI persist 分区独立文件（无 SPI flash 设备的现成方案）；首启可走 fallback `\EFI\BOOT\BOOTAA64.EFI` 路径（非硬阻塞）；Windows bcdboot/bcdedit 写 NVRAM 的场景需要它 → 批 1 决策。
- **F7 [墙·战略] 存储 + USB Host**：UFS HC `0x1D84000`（策展 DT 别名 ufshc1 ✓，giulia 表一致）；开源树无 pineapple UFS 驱动候选；UEFI USB Host 需厂商 USB init（SunUEFI 证实 SM8750 亦不可用——跨项目同墙）。**最可行参照 = SunUEFI 合体 BOOT 链**（选择器附加于原厂内核之后，存储/触摸等由原厂内核驱动管，UEFI 只做选择与交接）→ 批 3 战略评估。
- **F8 [缺口·重要] 输入链**：策展 DT 实证本设备触摸 IC = **Goodix Berlin**（`qupv3_1_geni_se@ac0000/spi@a90000/goodix-berlin@0`，属性 `goodix,config-name`/`goodix,firmware-name`）；面板 = CSOT NT36532 2120×3000 dual DSC 144Hz（与我们 SimpleFb PCD 3000×2120 一致 ✓ 显示路径自洽）。开源 UEFI 触摸驱动：Mu-Silicium 树内无（厂商二进制）、Renegade 仅有 Synaptics → Goodix Berlin 需从 Linux goodix 驱动移植或走厂商二进制政策裁决；ButtonsDxe 为厂商二进制。
- **F9 [文档卫生]** FDF L73 注释引用的 `caihong-device-tree-redacted.tar` 在 **info 库根**存在 ✓（非 release-repo 根——注释表述已够用但可加库名指针）；`caihongPkg/AcpiTables.inf` 被注释引用但未创建（预置时补）；`acpi/asl/DSDT.asl` 当前仅 8 CPU + PCI0（设计如此，非问题）。
- **F10 [观察项]** IortDtDxe 在链但无 DTB 时惰性（与 IORT 门控一致，无需动作）；**GICR stride 修正**：giulia 硬件表 stride `0x40000` × 8 CPU = `0x200000` = 活体 GICR 区域大小 → iter3.5 删除的 rd1@0x171A0000（stride 0x20000 推断）确认错误，**rd1 正确候选 = 0x171C0000**（仍须活体双证后加回）；FvSimpleFileSystemDxe 缺失与 Mu-Silicium 平台持平（需要时廉价补）。

## 6. 建议批次计划（设备恢复后执行；每批一次构建 + 一次真机，巡游不回归）

- **批 0（开源零依赖，可与窗口加回同车）**：RealTimeClockRuntimeDxe、CapsuleRuntimeDxe、（可选）FvSimpleFileSystemDxe；预置 AcpiTableDxe+AcpiPlatformDxe（无 AML 时惰性，不改变行为）。
- **批 1（ACPI + 变量）**：创建 `caihongPkg/AcpiTables.inf` + iasl 编译 + AML 嵌入（按 §3.4 门控解除条件：MADT GICC UID/flags、FADT 标志、ITS 条目、ECAM 基址逐项过 giulia 坑表）；变量存储方案决策（SunUEFI persist 文件 vs 厂商 EnvDxe 政策裁决）。
- **批 2（输入）**：Goodix Berlin 触摸驱动移植评估（Linux goodix → EDK2 HID 触摸）或政策裁决；ButtonsDxe 同裁决。
- **批 3（存储/USB 战略）**：合体 BOOT 链评估（SunUEFI 模式）vs 厂商二进制政策局部开闸（UFSDxe/Xhci/UsbfnDwc3）vs 开源 UFS 移植（无现成候选）。
- **全程参照**：giulia 的 MuChain 转移清单（PCIe0+WLAN 上电、UFS 写保护、ADSP pmic_glink 电池数据、触摸探测、**Gunyah 看门狗跨 ExitBootServices 保活**——rm9 全工作印证）与 `LogToFileDxe`（giulia：UEFI 日志写 ESP 文件，优于我们 CHLG 内存区方案，供阶段 2 参考）。

## 7. 风险与纪律重申

- **安全**：giulia 明确警告——无电源/热管理的 Windows 运行已毁坏过同类硬件（电池鼓包、GPT 被改写）。我们的 FD 同样无 PMIC/thermal（厂商墙），Windows 侧 bring-up 全程须有人值守、不可无人长跑。
- **纪律**：双证窗口纪律（§N）继续适用于所有寄存器窗口加回；ACPI 嵌入继续遵守 §3.4 门控（真机 UEFI dump 或骨架评审通过前不嵌可启动表）；RAM 零写入纪律使我们在迭代安全性上优于 giulia（他们 flash boot_a，我们 fastboot boot）。

## 8. 附：对照仓库速查

- Mu-Silicium（同 pin）：`Platforms/Xiaomi/vayuPkg/{Include/DXE.inc, vayu.fdf, vayu.dsc}`、`SiliciumPkg/Extra.fdf.inc`、`SiliciumPkg/Common.fdf.inc`（Rule 定义，含 ACPITABLE RuleOverride）、`QcomPkg/Drivers/` 仅 2 个开源驱动（IortDtDxe、DisplayReEnablerDxe）。
- giulia（同 SoC）：`drivers/`（AcpiTablesDxe/PsciDiagDxe/FdtDxe/LogToFileDxe）、`dslv/`、`tools/`（fix_uid/fix_fadt/strip_its/patch_kep/gen_acpi_data）、`ref/Lenovo-TB321FU-DSDT.aml`（同 SoC 出厂 Windows 参考表）、硬件表（GICD 0x17100000/GICR 0x17180000 stride 0x40000/ITS 0x17140000/SMMU 0x15000000/UFS 0x1D84000/MDSS 0x0AE00000/UART 0x898000/PCIe0 ECAM 0x60100000）。
- SunUEFI：README（合体 BOOT、UEFI fastboot 服务、persist NVRAM 文件、UEFI 触摸 ✓/USB Host ❌）。
- Renegade：wiki 安装指南（mass-storage UAS 安装路径）、开源 SynapticsTCMDxe/Rmi4Dxe、BootSlotDxe（GPL）。
- rm9（0Re0-8192）：同 SoC 全工作 Windows 的 UEFI 侧 bring-up 清单来源（经 giulia README 转述）。
