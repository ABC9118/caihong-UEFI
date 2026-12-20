# caihong 现成 UEFI 方案评估：能否直接/少量修改启动 Windows

> 2026-12-20，阶段 2 关门前夜的路线评估。结论先行：**没有任何仓库拥有"caihong + Windows 已实证"的现成镜像**；最接近"少量修改即启动 Windows PE"的是 giulia（同 SoC，PE 已实证到 cmd）的配方清单，而"同设备现成 UEFI 已跑通"的是 Axiang-dev/uefi-caihong（厂商二进制链，BDS 活体验证）。两者都不是可直接刷的 Windows 镜像——但 Axiang 链值得做并行对照实验。

## 0. 结论速览

| 路线 | 设备/SoC | 现状 | 到 Windows PE 的距离 | 可控性 |
|---|---|---|---|---|
| A. 我们（纯 Mu-Silicium） | caihong / SM8650 | 巡游全通、FAT×7、bootmgr 起、wim DMA 处 Check Condition（0xc0000085） | 差最后 1-2 个固件裁决项（S2CR[0] bypass 已入 iter3.31；<4GB 图候选） | 全源码，最高 |
| B. Axiang-dev/uefi-caihong（厂商二进制链） | **caihong / SM8650（同设备）** | **BDS 菜单活体通过**（音量键导航/电源键确认），Internal Storage 可见 | 部署 BYDJ PE ESP + 菜单引导，理论可达 bootmgr；Windows 端未测 | 闭源厂商 FD，仅 9 个二进制补丁 |
| C. giulia 板移植（Stvev25 + DianKuang 归档） | giulia（Ace 5）/ SM8650 | **BYDJ PE 26H1 已实证到 cmd.exe**；完整 Win11 安装成功但内核早期挂起 | 配方可直接搬（内存图/ACPI/errata/日志），板级差异要改 | 全源码（其归档） |
| D. rm9（RedMagic 9 Pro） | SM8650 | **Windows 11 完整工作**（Gunyah EL2 guest 架构） | 架构不同（保留 Gunyah+Android 基座），不选；其 MuChain/驱动/安全教训全收 | 开源 |
| E. SharkyWoA/UEFI-sheng | sheng（小米平板 6S Pro）/ SM8550 | Windows 全功能 + 驱动全家桶 | SoC 差一代，UEFI 不直接复用；驱动套件（WCN7850 同款！）是阶段 3 donor | 开源 |

## 1. 路线 B 详评（Axiang-dev/uefi-caihong——同设备）

**证据**（其 docs/HANDOFF.md + README，2026-10-22）：
- UEFI 完整跑到 BDS 启动菜单并上机验证：`Internal Storage / USB Storage / PXE Path / Ram Storage / Power Off / Exit`，音量键移动、电源键确认。
- 厂商二进制驱动 + 9 个补丁：VcsDxe/RscDxe 打桩、ClockDxe×2 跳 DCDDisableDependencies、SPMIDxe 防崩、PmicDxeLa×2 假电池、**UFSDxe Sleep→Wakeup（认内部存储）**、ButtonsDxe×2 电源键映 ENTER。
- 面板：CSOT NT35652，2120×3000，**dual-DSI + dual-DSC**（DPU 需 slice_per_pkt=2）。
- 构建：Mu-Silicium fork + build_uefi.py，RELEASE/DEBUG 产物均有，GitHub Actions 自动构建。

**内存图（决定性）**：其 MemoryMapLib **全部压在 4GB 以下**——HYP/RSRV0/XBL_DT/AOP/UEFI_Log/SMEM/PvmFw/PIL_Reserved/DBI_Dump(NoHob Conv)/FD_Reserved/UEFI_FD_Reserved/**Kernel 0xA8000000 Reserv**/**DXE_Heap 0xB8000000 Conv 440MB**/Display_Reserved/TZApps(全 436MB Reserv)/IMEM——**无高段行**。这正是 giulia 实测能起 BYDJ PE 的图配方（bootmgr ramdisk 被迫落 <4GB）。

**改造为 Windows PE 启动**：① 取其 RELEASE 镜像 `fastboot boot`；② 内部存储 ESP 部署 BYDJ PE（bootmgfw+BCD+boot.wim）；③ BDS 菜单选 Internal Storage。理论路径直通 bootmgr。

**差距/风险**：
- 项目目标是 UniXNU/iOS，**Windows 路径从未验证**；
- 闭源厂商 FD：内存图/MAT/SMMU 细节不可改——若 bootmgr 需要更多低段连续内存或撞 SMMU，无解药（他们没做 SMMU detach，厂商链的 SMMU 行为未知）；
- 构建依赖其 Windows 工具链与 Binaries 提取流程（Device-Binaries 参考上游）。

**结论**：**最强"现成 UEFI 跑通"候选，值得并行对照实验（用户可测：其 RELEASE 镜像 + BYDJ PE ESP）**，但不替代路线 A——Windows 端未验证且不可控。

## 2. 路线 C 详评（giulia——同 SoC，PE 已实证）

**证据**（DianKuang0120/giulia-acpi-archive 存档说明 + Stvev25/giulia-uefi-acpi README）：
- BYDJ PE 26H1 起到 cmd.exe；Windows 11 Pro 26300 完整安装成功（wimlib apply 15.9GB 到 85.8GB NTFS）；**内核早期挂起未解**（无 ntbtlog、无 minidump、USB 不再枚举）。
- 已定位根因/修复：
  1. **多核死锁**：`LanaiPkg.dsc.inc` 的 `HAS_ACTLR_EL1_UNIMPLEMENTED_ERRATA` 必须为 **0**（从 SM8635 Palawan 继承的 1 是错的——errata 补丁把内核里所有 `mrs actlr_el1` 改成 `mov #0`，bit6 SMP 位被强制 0，次级核不启用 → 多核转圈死）。**我们 pinned Mu（3aa95a7）该值也是 1——阶段 3 必改**（对 PE 阶段无影响）。
  2. MADT 7 处错误：GICC UID 全 1 + flags=0（未修正→复位进 900E diag）、FADT 需 HW_REDUCED+PSCI 位、ITS 表项可删、CPU 数可裁。
  3. KEP semester 补丁：winload 26300+ 需 ShellCodeOffset=.text+0x208（patch_kep.py）。
- 其可搬资产：DSDT_full_ufs_pcie.asl（CPUs+UFS+PCIe RC+SMMU）、APIC/FACP/GTDT 修正表、AcpiTablesDxe（直装表，绕过自卸载的 AcpiPlatformDxe）、LogToFileDxe、FdtDxe、fix_uid/strip_its/trim_apic/fix_fadt/patch_kep 工具、Lenovo TB321FU DSDT（SM8650 Windows 出厂表）。
- 未解：15 秒桌面 OLED 断电黑屏（疑 TZ/PMIC 侧，UEFI 侧不可见）——**任何 Windows 无人值守运行的硬约束**。

**搬到 caihong 的改动**：板名/DTB/面板序列（caihong 是 CSOT NT35652 dual-DSI，giulia 面板不同——显示初始化段需换序列或维持我们现有 GOP 路线）、按键（我们已有 CaiHongSpmiKeys）、WiFi/PCIe（阶段 3）。

**结论**：**"少量修改即可启动 Windows PE"的最强定义者——但修改落在我们自己的 caihongPkg（内存图 <4GB + ACPI 表 + errata=0），不是换仓库**。giulia 给的是配方清单。

## 3. 我们当前的位置与建议

**阶段 2（PE，进行中）**：
- iter3.31 已入：S2CR[0] 条件 BYPASS、Sec stash（UEFI_Log 区）、[3e] 活体图转储、[5d] UFS 解码、ShotTag 拍照标记。
- 待裁决（按证据顺序）：① [5c] 快照 PRE/POST（S2CR0 类型/UFS/MDP S2CR/validSMRs）；② [3e] 高段 Conv 是否在活体图里；③ 若两者都干净而 Check Condition 依旧 → **iter3.32 = giulia 配方：高段 Conv 撤出（<4GB 图）**。
- 对照实验（可选，用户可测）：Axiang-dev RELEASE 镜像 + BYDJ PE ESP → 若其菜单能起到 bootmgr 时代，证明"厂商链+<4GB 图"可行，为我们提供旁证。

**阶段 3（Windows 内核，阶段 2 关门后）**：
- **必改**：`HAS_ACTLR_EL1_UNIMPLEMENTED_ERRATA=0`（我们 pinned Mu 现为 1，多核死锁根因）；审计同族另两个 inherited errata（AMCNTENSET0_EL0、GIC_V3_WITHOUT_IRM）。
- MADT GICC UID/FADT 位/ITS（giulia 工具链）；IORT/SMMU 表（rm9 mk_iort_msi）；KEP semester 补丁。
- MuChain 式 bring-up（rm9）：PCIe0+RPMh+WLAN 上电、UFS LUN1-4 写保护、pmic_glink 电池→ACPI、触摸探测、**看门狗续命跨 EBS**。
- dbgcap 式守卫（看门狗+48°C 截止）为无人值守硬前提；Windows Update 中和；DLOAD 转储模式 PC 端 Sahara 复位。
- 驱动 donor：SharkyWoA 套件（QcomWcn7850 同款芯片、QcomUsb DWC3、QcomPower 键/电池、NovatekTouch、GptGuard、SM8550Kit 交叉构建链）；存储用 Qualcomm 8cx/TB321FU 驱动包。

## 4. 安全绑定（rm9 事故 + giulia 黑屏）

1. 无看门狗续命+电池温度截止（48°C/10s 回 Android）**不得**无人值守跑 Windows（rm9 电池肿胀实录）。
2. 15 秒 OLED 断电黑屏（giulia 未解，疑 TZ/PMIC）——Windows 长时间运行前必须有对策或明示风险。
3. 任何网络之前中和 Windows Update（rm9：WU 换内核→变砖）。
4. DLOAD 转储模式（900E/19D2:0112）≠ EDL；恢复需 PC 端 Sahara 复位。
5. 基镜像备份 + 每次变更差分备份；NTFS 崩溃后日志志未重放。
