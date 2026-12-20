# Stage 3 — Windows on caihong（OnePlus Pad Pro / SM8650）：参考地图与计划

> 2026-12-20 建立。阶段 2 门（WinPE bootmgr 跑通）未关闭前，本文档只做准备，不上真机。
> 纪律：多参考别人，少重复造轮子（用户指令）。

## 0. 状态门

- 阶段 2 门：bootmgr 完成（0xc0000085 / Check Condition 解决）。iter3.30 的 [5c] Sec 快照 + [5d] UFS sticky 错误码 + ESP 日志 tee 是关门的证据工具。
- 本文所有结论来自公开仓库交叉核查（2026-12-20），非推测。

## 1. 参考地图（谁做到了哪一步）

| 项目 | 设备 / SoC | 状态 | 我们取什么 |
|---|---|---|---|
| `0Re0-8192/rm9-windows-arm64` | RedMagic 9 Pro / **SM8650** | **Windows 11 ARM64 全工作**（Gunyah EL2 保留，Windows 为 EL1 guest） | MuChain 硬件 bring-up 清单（PCIe0/WLAN/RPMh/SPMI/UFS 写保护/看门狗续命/电池交接/触摸探测）、安全教训、ESP run.cmd 分阶段实验环、PC-link、NTFS 外部读取取日志、dbgcap 守卫 |
| `DianKuang0120/giulia-acpi-archive` + `Stvev25/giulia-uefi-acpi` | 一加 Ace 5 / **SM8650** | BYDJ PE 起到 cmd；内核挂起 | 手写 DSDT（UFS+PCIe+SMMU）、表工具（fix_uid/strip_its/trim_apic/fix_fadt/patch_kep）、**Lenovo TB321FU DSDT（SM8650 Windows 出厂表）**、LogToFileDxe 模式、MADT/FADT 陷阱清单 |
| `SharkyWoA` 组织 | 小米平板 6S Pro (sheng) / SM8550 | Windows 全功能 + 自研驱动全家桶 | **QcomWcn7850（与我们同款 WiFi 芯片）**、QcomUsb（DWC3）、QcomPower（电池+GPIO 键）、NovatekTouch、QcomAudio、QcomIris、GptGuard、SM8550Kit 交叉构建链、UEFI-sheng（Mu-Silicium+ACPI） |
| `Axiang-dev/uefi-caihong` | **本机 caihong / OPD2404** | BDS 菜单 + 音量键导航 | Plan B：9 个厂商二进制补丁（VcsDxe/RscDxe 打桩、ClockDxe、SPMIDxe、PmicDxeLa 假电池、**UFSDxe Sleep/Wake**、ButtonsDxe 电源键映 ENTER）——若纯 Mu UFS 路线 stall 时的备选 |
| `WOA-Project/windows_silicon_qcom_lanai` | SM8650 BSP 笔记 | 文档 | NTDBG over USB 内核调试 |
| 主线 linux `sm8650.dtsi` | — | — | SID 全谱系（§AJ 已归档：UFS=0x60、MDP=0x1c00、SD=0x540、USB=0x40、CAM=0x800） |

## 2. 驱动清单与来源（caihong = SM8650）

| 功能 | 方案 | 来源 |
|---|---|---|
| 存储 UFS | UEFI 侧 Mu UfsPassThru ✓（阶段 2 已用）；Windows 侧：**Qualcomm 8cx Gen3 / Lenovo TB321FU（SM8650 Windows 出厂）驱动包 donor**（rm9 的 drivers/ 仅 dbgcap/hid/io/irq，其存储由固件侧+厂商驱动包解决）；GPT 安全用 GptGuard | WOA 驱动包；SharkyWoA/GptGuard |
| 显示 | **GOP 帧缓冲软件渲染桌面（rm9 配方，无需 GPU 驱动）**；Adreno 750 KMD 无公开（Sharky 的 Adreno740-KMD 属 SM8550）——GPU 推迟，日常走 RDP/headless | rm9 README Status 表 |
| WiFi / BT | **WCN7850 经 PCIe** —— SharkyWoA/QcomWcn7850（同款芯片直接移植候选）+ rm9 docs/wifi-bringup.md（PCIe 上电序；rm9 的 ITS workaround 因 Gunyah 虚拟化，我们裸金属更简单） | SharkyWoA/QcomWcn7850 |
| USB | DWC3 设备/主机 —— SharkyWoA/QcomUsb（SM8550，寄存器族兼容） | SharkyWoA/QcomUsb |
| 输入 | 触摸 HID（rm9 启动时探测）；电源/音量键走 SPMI PMIC（Sharky QcomPower GPIO 键；rm9 SPMI 读法）——**UEFI 侧 CaiHongSpmiKeys 已能读键**（阶段 2 输入通道） | rm9；SharkyWoA/QcomPower |
| 电池/热 | ACPI 电池 + ADSP pmic_glink（rm9）或 Sharky QcomPower PM8550 miniport；TSENS 温度；**dbgcap 式看门狗+温度守卫为无人值守硬前提**（rm9 电池肿胀事故） | rm9 drivers/dbgcap |
| 音频/相机/传感器/modem | 推迟 | — |
| GPU | 推迟（GOP 软件渲染够用） | — |

## 3. ACPI 计划（批 2）

- **Donor 表**：Lenovo TB321FU DSDT（已取 refs/TB321FU-DSDT.aml，SM8650 Windows 出厂表——最权威）、giulia DSDT_full_ufs_pcie.asl（已取）、rm9 生成器（mk_mcfg / mk_madt_its / mk_iort_msi / add_pcie / add_battery / add_thermal / add_irq）、sharky UEFI-sheng 表。
- **已知陷阱（giulia 实证）**：
  - MADT 全部 GICC UID=1 且 flags=0（未启用）→ **Windows 复位进 900E diag**（fix_uid.py 修 UID=index）——与我们 run#61 症状同型，注意区分；
  - FADT 需 HW_REDUCED_ACPI(bit16)+PSCI(bit1)=0x00030000/0x0002（fix_fadt.py）；
  - winload 26300+ 的 KEP semester 补丁：ShellCodeOffset 用 `.text+0x208`（patch_kep.py）；
  - ITS 表项可删（strip_its.py）；CPU 数可裁剪（trim_apic.py）。
  - **`LanaiPkg.dsc.inc HAS_ACTLR_EL1_UNIMPLEMENTED_ERRATA` 必须=0**（我们 pinned Mu 3aa95a7 现为 1＝从 SM8635 继承的错误值——KernelErrataPatcher 会把内核里所有 `mrs actlr_el1` 改成 `mov #0`，ACTLR bit6 SMP 位被强制 0 → 次级核不启用 → 多核转圈死；giulia 多核成功 3 次后不稳定即此因）。阶段 3 必改（PE 阶段无影响）；同族另两个 inherited errata（AMCNTENSET0_EL0、GIC_V3_WITHOUT_IRM）一并审计。
- **我们的 MADT/FADT 审计**：待办——本地查 Lanai 嵌入表的 GICC UID/FADT 位（不依赖真机）。
- IORT/SMMU 描述：rm9 mk_iort_msi.py；giulia 记录过未处理的 SMMU context fault（SID 0x1c00）——iter3.30 的 [5c] Sec 快照给地面真值。

## 4. 安全约束（BINDING，来自 rm9 safety-lessons.md 全文）

1. **无看门狗续命+电池温度截止（48°C/10s 回 Android）不得无人值守跑 Windows**（rm9 电池肿胀实录）。
2. **任何网络之前先中和 Windows Update**（rm9：WU 换内核→变砖，需离线回滚 WinSxS）。
3. 看门狗咬死后进 **DLOAD 转储模式（900E / 19D2:0112）**，需 PC 端 Sahara 复位；勿当 EDL 处理。
4. 首次跑 Windows 前存基镜像，每次变更后存差分（NTFS 日志一致性）。
5. Windows 内不发 ITS 变更命令、不读未知物理地址；boot-start 驱动不写盘；ETW 写环形文件。
6. "fastboot 不枚举 = USB 口坏"（换口解决，非线材）。
7. Windows 的"关机"实际是重启回 Android（无真正断电）——恢复路径要按此设计。

## 5. 部署管线（PE → Windows）

1. PE 启动（阶段 2 门）→ ESP `\caihong-log.txt` tee 已在 iter3.30。
2. 分区布局（giulia 先例）：ESP(BYDJPE) 2GB / Windows NTFS 85.8GB —— 我方已有 148GiB Windows 分区 + ESP。
3. PE 内 apply install.wim（wimlib/imagex）→ bcdboot → 驱动注入（主机侧 DISM 离线注入 + test-signing / nointegritychecks）。
4. ESP 上分阶段 run.cmd 实验环（FAT 可从 Android adb 秒改）——rm9 模式。
5. PC 链路：USB function 模式（rm9 rm9link VID 1209 + UsbDk）或 NTDBG over USB（WOA-Project lanai NTDBG.md）。
6. 日志收集：外部读 NTFS（rm9 tools/windows-image；注意崩溃后日志志未重放的坑）。

## 6. 待解答（adb 回 Android 后收集）

- 触摸 IC 型号（/sys/class/input 或 firmware 名）、WiFi 芯片确认 WCN7850、PMIC 型号（PM8550/PMI8550?）、面板型号（背光 DSDT）、电量计。
- 注：设备当前在 bootloader，adb 采集顺延。

## 7. 立即下一步（关阶段 2 门）

- run#65 照片裁决：[5c] Sec 快照 PRE/POST（validSMRs、S2CR0 类型、UFS 0x60 / MDP 0x1c00 的 S2CR）、[5d] UFS sticky 错误码。
- 若 SMMU 干净（POST validSMRs=0、S2CR0=BYPASS）且 As64=1 而 Check Condition 依旧 → **iter3.31 = giulia 配方：高段 Conv 撤出，ramdisk 被迫落 <4GB**（giulia 同 PE 同 SoC 已实证可行）。
