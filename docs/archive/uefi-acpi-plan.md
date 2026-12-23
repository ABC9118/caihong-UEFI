# caihong UEFI/ACPI 适配阶段 1 方案（本地草案）

> **已归档（2026-12-23 memory-bootstrap）**：阶段 1 初版方案，已被 `../stage2b-acpi-batch1.md` 批 1 落地与 iter3.20–3.22 实际进展取代；ACPI 安装链四坑定案见 `../PROJECT-STATE.md` §6 与 `../stage2-prep.md`。

> 状态：**阶段 1A/1B 初版已推送（`4447d76`、`b796a58`、`7d9f183`、`f9e0e75`、`2e2326d`）；`7d9f183`、`f9e0e75` 对应 Actions #4、`2e2326d` 均已由用户确认绿灯无报错；OnePlusOSS 官方源码审计见 [`upstream-source-audit.md`](../upstream-source-audit.md)；当前运行系统为 OPD2513/Android17 移植 system 与 ColorOS V17.0.0 vendor/odm/bootimage 混合基线，公开官方源码为 ColorOS16/6.1.118 旧基线；尚未刷写**。
> 日期：2026-12-18。
> 目标设备：一加平板 Pro `caihong`，SM8650 / Pineapple，Adreno 750v2，3000×2120 LCD，16GB，UFS。
> 阶段 1A 策展表：[`acpi-resource-map.md`](../acpi-resource-map.md)；自动解析：`acpi/resource-map.csv`、`acpi/memory-map.csv`。
> 双启动路线对比：[`boot-routes-comparison.md`](../boot-routes-comparison.md)；Gunyah G1/G2 证据：[`gunyah-route-evidence.md`](../gunyah-route-evidence.md)；G3 静态对照：[`gunyah-g3-static-analysis.md`](../gunyah-g3-static-analysis.md)；公开源码审计：[`upstream-source-audit.md`](../upstream-source-audit.md)；`boot_b/dtbo_b` 只读导出证据见信息库 `evidence/65-boot-dtbo-export.txt`。
> 本方案只定义只读调研、静态 ACPI、GitHub Actions 构建和真机测试门；任何刷写/分区/Windows 启动都必须另行明确授权。
> 证据优先级：本机 ADB/`/proc`/`/sys`/`/proc/device-tree`、已授权导出镜像与本地解析结果 > UEFI/真机枚举 > OnePlusOSS 官方源码；官方源码仅在本地缺失、难读或反编译成本高时补充。用户已确认无 ColorOS 17 开源源码，不再检索。

---

## 1. 推荐路线

### 1.1 总体判断

`caihong` 与红魔 9 Pro `rm9`、一加 Ace 5 `giulia` 同为 SM8650/Pineapple，CPU/GIC/UFS/PCIe/WCN7850 等平台资源高度同源，但设备形态、面板、触摸、音频、相机、PMIC 资源和启动链不同，不能直接刷入 `rm9` 或 `giulia` 镜像。

建议采用“**静态 ACPI 先行 + Mu-Silicium 诊断 UEFI 跟进 + 真机 PE 门控**”的路线：

1. 先把 `caihong` 的 DT/真机资源冻结成 ACPI 资源表和差异表。
2. 在 GitHub Actions 中做 ASL 编译、表校验和 Mu-Silicium 诊断镜像构建；本地不构建。
3. 第一阶段只追求 UEFI Shell / GOP 帧缓冲 / WinPE 诊断，不直接安装完整 Windows。
4. 只有在看门狗、温度、电池、GPT 保护、回滚和救砖路径验证后，才允许尝试 Windows 内核启动。
5. 驱动按“显示/触摸 → UFS → USB → Wi-Fi/BT → 音频 → 传感器/电源 → 相机”的顺序推进。

### 1.2 参考仓库复用边界

| 参考 | 可复用内容 | 不能直接照搬的内容 |
|---|---|---|
| `0Re0-8192/rm9-windows-arm64` | 同 SoC 已启动 Windows 的方法学；MuChain 平台初始化思路；UFS 写保护、看门狗、电池/温度、PCIe/WLAN、USB 链路、GPT 事故与安全教训 | 红魔手机专属偏移、Gunyah guest 假设、PMIC/触摸/电池参数、脚本和设备唯一数据 |
| `Stvev25/giulia-uefi-acpi` | Mu-Silicium + ACPI 工作流；MADT/FADT/GTDT 排错记录；GitHub Actions 矩阵；KEP/UID/FADT 诊断脚本 | `giulia` 的 DSDT、PCIe/UFS 映射、CPU MPIDR、KEP 补丁和未解决的内核挂起结论 |
| `DianKuang0120/giulia-acpi-archive` | SM8650 ACPI 表修复清单：GICC 长度、GICR stride、ITS 类型、GTDT NEL2、FADT 标志 | 从 SM8635 继承的具体表值和 `giulia` 专属 AML |
| `WOA-Project/windows_silicon_qcom_lanai` | 官方 SM8650/Lanai BSP 的驱动/组件命名、资源线索、NTDBG 调试文档 | 不完整的功能状态，不能作为 `caihong` 可启动 UEFI 或现成驱动包 |
| `SharkyWoA/SharkyWoA-sheng` | 平板 WOA 工程结构、UEFI/ACPI/驱动/安装器/Release 组织、GPT 保护和 Actions 思路 | SM8550/Adreno 740 的 ACPI、GPU 驱动和安装脚本不能直接用于 SM8650 |
| `OnePlusOSS/kernel_manifest` + `android_kernel_common_oneplus_sm8650`、`android_kernel_oneplus_sm8650`、`android_kernel_modules_and_devicetree_oneplus_sm8650` | 官方 `oneplus/sm8650_b_16.0.0_pad_pro` 分支、caihong overlay、PCIe/UART/SMMU/GIC/定时器等 Android 内核视角证据 | Android/Linux 源码不是 Windows ACPI/驱动；只做事实核对，不复制 GPL 源码或二进制 |
| `Osilvfe/out_tree_module`、`Lenovo-Yoga-Tab-Plus/linux-lapis` | `caihong` 同机 Linux DT、相机、面板、触摸、USB、音频等资源交叉验证 | Linux 驱动/DTSI 不是 Windows ACPI 或 Windows 驱动 |
| `Osilvfe/caihong-linux-rootfs`、`Osilvfe/linux@caihong-v7.3` | Linux rootfs/内核、DTS/defconfig、UFS/显示/触摸/USB/Gunyah 等硬件存在性旁证 | Linux 驱动和 DTS 不能替代 Windows ACPI/驱动；第三方状态未在本机复现 |
| `Axiang-dev/uefi-caihong` | Mu-Silicium `caihongPkg`、boot image 配置、BDS 菜单、`fastboot boot` 与二进制补丁方法学 | 专有原厂 `.efi` 未经许可不直接入库；其 UEFI 可进菜单不等于 Windows 可启动 |
| `yake1145141/caihong-uefi-bringup` | UEFI/ACPI 失败地图、硬件矩阵、ABL 内存图、恢复流程和 ACPI 补丁对照 | 第三方纸面/编译候选不能覆盖本机 DT 与 UEFI 门控；MADT/GICR/UART 等冲突需独立验证 |

参考来源：

- <https://github.com/0Re0-8192/rm9-windows-arm64>
- <https://github.com/Stvev25/giulia-uefi-acpi>
- <https://github.com/DianKuang0120/giulia-acpi-archive>
- <https://github.com/WOA-Project/windows_silicon_qcom_lanai>
- <https://github.com/SharkyWoA/SharkyWoA-sheng>
- <https://github.com/OnePlusOSS/kernel_manifest/blob/main/oneplus_pad_pro_b.xml>
- <https://github.com/OnePlusOSS/android_kernel_common_oneplus_sm8650>
- <https://github.com/OnePlusOSS/android_kernel_oneplus_sm8650>
- <https://github.com/OnePlusOSS/android_kernel_modules_and_devicetree_oneplus_sm8650>
- <https://github.com/Osilvfe/out_tree_module>
- <https://github.com/Lenovo-Yoga-Tab-Plus/linux-lapis>
- <https://github.com/Osilvfe/caihong-linux-rootfs>
- <https://github.com/Osilvfe/linux>
- <https://github.com/Axiang-dev/uefi-caihong>
- <https://github.com/yake1145141/caihong-uefi-bringup>

---

## 2. 本机已核实的 UEFI/ACPI 基础资源

以下为安卓 DT、`/proc/iomem`、sysfs 和只读 ADB 探测得到的证据；标注“候选”的项目仍需上游 DTS、UEFI 或真机启动日志确认。

> 2026-12-18 阶段 1A 后，本表为早期摘要；若与 [`acpi-resource-map.md`](../acpi-resource-map.md) 或 `evidence/64-dt-live-crosscheck.txt` 冲突，以策展表和真机交叉验证为准。重点修正：活动 SPMI 为 `c42d000`（`c432000` disabled）、PCIe0 `ranges` 已解码、DT SPI 到 GIC 硬件号按 +32 转换；GICR stride `0x40000` 已由 DT 原始字节闭合，ACPI/UEFI 层仍待验证。

| 子系统 | 已核实资源 | ACPI/UEFI 注意事项 |
|---|---|---|
| SoC | SM8650 / Pineapple，DT model 含 `caihong` | `OPD2513/OP6547L1` 是改写属性，不作为机型依据 |
| CPU | 2×A520 + 5×A720 + 1×X4；`cpu@0..7` DT reg 为 `0x000..0x700` | DT reg 不能直接等同于 MADT MPIDR；需对照上游 SM8650 DTS/PSCI/UEFI 启动日志 |
| GIC | GICD `0x17100000/0x10000`；GICR `0x17180000/0x200000`；PDC `0xb220000/0x10000` | DT `redistributor-stride` 已显式为 `0x40000`，8×`0x40000` 与 GICR 长度闭合；ACPI/UEFI 仍需验证 |
| ITS | `/soc/interrupt-controller@17100000/msi-controller@17140000`，基址 `0x17140000` | MADT ITS 结构必须是 GIC ITS，不是 MSI Frame；IORT/ITS 映射需与 PCIe 一起验证 |
| 定时器 | 架构定时器 `arm,armv8-timer` 19.2MHz；`/soc/timer@17420000` 为 `arm,armv7-timer-mem`，frame0 `0x17421000/0x1000` 启用，raw SPI 8/6（候选 GIC 40/38），其余 frame 多为 disabled；`gh-qtimer@17425000` raw IRQ10 | GTDT 需确认 NEL2、Always-On、memory-mapped frame 中断/flags，不能照抄 giulia 的 26 或第三方 GTDT |
| 内存 | `MemTotal 15,894,320 kB`；大量 Gunyah/TZ/ADSP/CDSP/MPSS/相机/GPU/显示保留区 | UEFI 内存地图必须排除 `no-map`；reusable 池早期也按保留处理 |
| CMA | `/proc/meminfo` CmaTotal `618,496 kB`、CmaFree `244 kB`；DT `linux,cma` 声明 32MiB | 口径差异未闭环，不能把 CMA 全当普通 RAM；debugfs CMA 节点当前为空 |
| Apps SMMU | `0x15000000/0x100000` | IORT/SMMU stream ID 需从 DT `stream-id`/`iommu` 节点逐项提取 |
| GPU SMMU | `3da0000.qcom,kgsl-smmu-v2`，`0x3da0000/0x40000` | 早期不做 GPU 驱动，只保留资源表 |
| GPU | Adreno 750v2，`3d00000.qcom,kgsl-3d0`，231–903MHz | Windows GPU 驱动属于后期阶段，不能用 SM8550 驱动直接替代 |
| 显示 | MDSS `0xae00000`；DSI PHY1 `0xae97500`；面板 `csot_nt36532_2120_3000_dual_dsc_144hz`，3000×2120 | 早期目标是 GOP framebuffer；DSI/DSC/面板初始化和背光需 UEFI 平台代码 |
| UFS | 控制器 `/soc/ufshc@1d84000`（`qcom,ufshc`），主寄存器 `0x1d84000/0x3000`；ICE `0x1d88000/0x8000`、HWKM `0x1d90000/0x9000`、MCQ `0x1da5000/0x2000` 与 `0x1da4000/0x10`；raw SPI 265→GIC 297；`qcom,iommu-dma=fastmap` | 六个 LUN；Windows 早期必须做安卓 LUN 写保护和 GPT 保护 |
| PCIe0 | 控制器 `qcom,pcie@1c00000`；候选 ECAM `0x60100000/0x100000`；中断原始单元含 `0x8c/0x95/0x96/0x97/0x98` | ECAM/ranges 需解析完整 DT `ranges` 并对照 Lanai/giulia；Wi-Fi 位于 PCIe0 `0000:01:00.0` |
| PCIe1 | 控制器 `qcom,pcie@1c08000`；候选 ECAM `0x40100000/0x100000`；中断原始单元含 `0x132/0x1b2/0x1b3/0x1b6/0x1b7` | 先记录，不假设 PCIe1 已接外设 |
| USB | `/soc/ssusb@a600000/dwc3@a600000`（`snps,dwc3`），DWC3 reg `0xa600000/0xd93c`，父 SSUSB reg `0xa600000/0x100000`；raw SPI 133→GIC 165，OTG/SuperSpeed/role switch/`qcom,iommu-dma=atomic` | 早期可用于 UEFI/Windows 调试和设备模式，需确认 PHY/role switch |
| Wi-Fi | PCIe `17CB:1107`，`qca_cld3_kiwi_v2`，WCN7850/FastConnect 7800 系列线索 | rm9 同 WCN7850 可参考，但中断/IOMMU/电源序列必须按 caihong 验证 |
| 蓝牙 | BT 5.4，`hamilton` 固件，A2DP/LHDC/LE Audio | 晚于 Wi-Fi，先做资源记录 |
| 音频 | WCD939x I2C `0x0e`；RX/TX/VA/WSA/WSA2 macro；6 路 AW882xx `0x34/0x35/0x37` | Mic 路由、amp enable GPIO、SWR port map 未闭环，不进入早期启动关键路径 |
| 相机 | CCI0 `0xac15000`；后摄 SC1320CS、前摄 SC820CS；EEPROM/执行器拓扑已记录 | 相机不是早期启动阻塞项；公开地址仍需授权后真机 CCI 探测 |
| PMIC/SPMI | 活动 SPMI 控制器为 `qcom,spmi@c42d000`（`0x0c42d000/0x4000` cnfg、`0x0c4c0000/0x10000` intr）；`c432000` disabled；PMIC 含 pmk8550/pm8550/pm8550vs/pm8550b/pm8550ve/pm8010/pmr735d | 电源、按键、电池、热、SPMI 中断和看门狗需要在 UEFI 平台层早期梳理 |
| TLMM/GPIO | `/soc/pinctrl@f000000`，compatible `qcom,pineapple-pinctrl`，reg `0xf000000/0x1000000`，raw SPI 208→GIC 240，phandle 197；保留 GPIO 36–39、74 | ACPI GPIO 控制器 HID/中断模型仍需 UEFI 枚举和 Windows 驱动验证，不能直接照抄第三方 `QCOM0C0C` |
| 热 | TSENS0 `0xc228000`、TSENS1 `0xc229000`、TSENS2 `0xc22a000`；TSENS1 raw SPI 507/641 对应 GIC 539/673 | Windows 无完整热管理前禁止无人值守运行 |
| 存储分区 | `sda` 483,540MiB、`sde` 3,960MiB、`sdf` 572MiB；A/B 槽位和 GPT GUID 已记录 | 任何分区调整前必须备份 GPT、关键槽位和 `userdata` |

---

## 3. 阶段 1 工作分解

### 1A. 只读资源冻结（当前可继续）

目标：把 UEFI/ACPI 所需资源从“日志摘要”升级为“可 diff 的结构化资源表”。

- [x] 只读导出 `/proc/device-tree`，解压 29,321 个文件并解析为 CSV/Markdown。
- [x] 提取 CPU/GIC/GICR/ITS/GTDT/SMMU/PCIe/UFS/MDSS/DSI/SPMI/TSENS/USB/I2C/CCI 等核心属性；`resource-map.csv` 共 8156 行。
- [x] 核对 PCIe0/1 DT `ranges` 与 ECAM 候选：PCIe0 启用，PCIe1 `status="disabled"`。
- [x] 真机 `/proc/interrupts` 验证 SPI→GIC ID `+32` 转换，覆盖 UFS、USB、TSENS、Gunyah、GPU、MDSS。
- [x] 确认 Gunyah VM、消息队列和静态 VM 内存布局；G3 已完成 `rm9`/QCOM 静态对照和 guest 资源矩阵，Windows guest 与原生 UEFI 路线仍不锁死。
- [x] 建立 `acpi/resource-map.csv`、`acpi/memory-map.csv` 和 `docs/acpi-resource-map.md`。
- [x] 只读导出 `boot_b` / `dtbo_b`；`dtbo_b` 为高通 QCDT，已提取 8 个 DTB 条目并记录 SHA256，证据见信息库 `evidence/65-boot-dtbo-export.txt`。
- [ ] 核对 GICR stride、ITS 类型、GTDT NEL2、FADT 标志与上游 SM8650/giulia 修复清单。
- [x] 提取 SMMU stream ID/IORT、SPMI/PMIC、电池、热、看门狗、电源键/音量键、触摸中断和 GPIO（2026-12-19 闭环：`docs/stage1a-sm8650-hardware-inventory.md` + `acpi/candidates/iort-candidate-fields.csv` 追加 QTB/GPU stream/ubwcp/cam/sde 行；1A 9/9）。

### 1B. 静态 ACPI 表骨架

目标：先在 GitHub Actions 中完成可编译、可校验的最小表集，不涉及刷写。

- [x] 建立 DSDT 初版空 `DefinitionBlock` 冒烟骨架与 `MADT/GTDT/FADT/MCFG` generic TDL 候选，并接入 GitHub Actions；后续 DSDT CPU/PCIe0 候选见下条。
- [x] 建立 `acpi/candidates/acpi-candidate-fields.csv` 与 `docs/acpi-stage-1b-candidates.md`，冻结候选字段、证据和验证门。
- [~] `MADT/APIC`：本地 TDL 已写 8 个 GICC 候选、GICD、GICR、GIC ITS；待 Actions 编译，并按 UEFI MADT dump 修正长度、UID、enabled、GICR 归属和 ITS 类型。
- [~] `GTDT`：本地 TDL 已写架构定时器 GSI 候选；Always-On 标志和 NEL2 必须以 caihong/UEFI/上游证据为准。
- [~] `FADT`：本地 TDL 已写修订 6、HW_REDUCED 候选和 276 字节主体；PSCI、`ARM_BOOT_ARCH`、电源/睡眠标志仍待 SMCCC/UEFI 验证。
- [~] `MCFG`：本地 TDL 仅写 PCIe0 segment 0/ECAM 候选；PCIe1 不加入，最终 bus/ECAM 必须由 UEFI/live PCIe 枚举确认。
- [~] `IORT`：已在 `acpi/candidates/iort-candidate-fields.csv` 整理 Apps SMMU、ITS、PCIe0 iommu/msi-map、USB/UFS/GPU 线索；节点类型、flags 和最终映射仍待 UEFI IORT dump。
- [~] `DSDT` 最小集：8 个 CPU 与 PCIe0 编译候选已随 `2e2326d` 推送；GIC/定时器由 MADT/GTDT 承担，SMMU 由 IORT 承担；UFS、USB、MDSS/GOP、SPMI/PMIC、电池/热仍待 HID/控制方法/UEFI 门控。
- [~] GitHub Actions 已编译 ASL/TDL 并上传 AML artifact；反编译结果和校验摘要仍待后续加入。

### 1C. Mu-Silicium 诊断 UEFI

目标：构建可下载但不自动刷写的诊断镜像。

- [~] 已形成 [`stage1c-uefi-diagnostic-plan.md`](./stage1c-uefi-diagnostic-plan.md) 与信息库 `evidence/73-stage1c-partition-lock-inventory.txt`；待在 `caihong-woa` 中建立 `uefi/caihongPkg` 覆盖层，不直接提交上游 Mu-Silicium 全量代码；参考边界见 [`upstream-source-audit.md`](../upstream-source-audit.md)。
- [ ] 先对照 `LanaiPkg`、`giuliaPkg`、`rm9`、`Axiang-dev/uefi-caihong` 与 `yake1145141/caihong-uefi-bringup` 的平台初始化，整理时钟、电源、PCIe、UFS、显示、USB、SPMI、看门狗差异。
- [ ] 第一版 UEFI 只做：串口/文件日志、GOP framebuffer、UEFI Shell、内存地图、PSCI/CPU 诊断、GIC/定时器诊断。
- [ ] GitHub Actions 官方源构建，上传 `Mu-caihong-*.img/.elf` 和构建日志；禁止本地或 VM 构建。
- [ ] 镜像命名和产物说明必须明确“未验证、禁止直接刷入”。
- [ ] 本机当前 `ro.boot.vbmeta.device_state=locked`、`ro.boot.flash.locked=1`、`ro.secure=1`、`ro.build.type=user`；`fastboot boot`、解锁和 bootloader 重启均属于阶段 2 授权门控，不能在阶段 1 提前执行。

### 1D. 真机 PE 门控

只有在用户明确授权、备份完成、救砖路径确认后进入。

- [ ] 备份 `sda/sde/sdf` GPT、`boot_a/b`、`init_boot_a/b`、`vendor_boot_a/b`、`dtbo_a/b`、`uefi_a/b`、`uefisecapp_a/b`、`uefivarstore`、`abl_a/b`、`xbl_a/b`、`hyp_a/b`、`pvmfw_a/b`、`vbmeta_*`、`vm-bootsys_a/b`；精确大小/扇区见信息库 `evidence/73-stage1c-partition-lock-inventory.txt`。
- [~] 阶段 2 备份、只读导出、A/B 测试与恢复命令草案见 [`stage2-readonly-backup-plan.md`](../stage2-readonly-backup-plan.md)；当前未执行，待单独授权。
- [ ] 确认当前活动槽位为 `_b`，测试只允许使用独立测试槽位或可回滚的 `boot_a`，不得覆盖日常 `_b`。
- [ ] 首次启动必须有人值守，准备 9008/EDL/Sahara 复位和长按电源恢复方案；第三方 OPD2404 恢复资料不能证明本机 ColorOS 17 基线存在可用 firehose。
- [ ] 先验证 UEFI Shell/GOP，再验证 WinPE；不直接安装完整 Windows。
- [ ] 每次启动采集串口/屏幕/USB/UEFI 日志，禁止无人值守运行。

### 1E. Windows 内核与驱动

- [ ] WinPE 可启动后再处理 `winload.efi`、KEP、BCD、MADT/FADT/IORT 和早期驱动。
- [ ] 显示/触摸优先；随后 UFS、USB、WCN7850、音频、电源/热、传感器。
- [ ] 相机、蓝牙、GPU 完整加速和 modem 不进入早期阻塞路径。
- [ ] 每个驱动必须有资源来源、ACPI/INF 差异、验证命令、回滚方案和已知限制。

---

## 4. 安全门与已知事故教训

1. **GPT 风险**：rm9 项目中 Windows 启动曾重写所有 LUN 的 GPT，最终需要 EDL 恢复。`caihong` 必须先做 GPT 备份、UFS 写保护和 GPT 守卫，不能直接让 Windows 访问安卓 LUN。
2. **电池/热风险**：rm9 曾因 Windows 挂起且无热管理导致电池鼓包；在看门狗、温度保护和自动恢复验证前，禁止无人值守启动 Windows。
3. **dump mode 不是 EDL**：rm9 经验显示看门狗复位后可能进入 Qualcomm memory dump mode（如 `19D2:0112`），需要 PC 端 Sahara 复位或长按电源；不能把它简单当作 9008。
4. **A/B 槽位风险**：rm9 的 `vendor_boot_a` 是被修改的 ext4 组件，覆盖后可能导致安卓 panic；`caihong` 必须先解析 ramdisk fstab 和槽位用途，不能照搬。
5. **Gunyah 假设需验证**：rm9 的 Windows 是 Gunyah guest，EL2 仍由 Gunyah 拥有并虚拟化 GIC/ITS；`caihong` 必须先确认自身启动链和 hypervisor 状态，不能直接复制其 UEFI/ACPI 运行模型。
6. **属性冲突**：`OPD2513/OP6547L1` 与本机 SM8650/Adreno 750v2/LCD 证据冲突，ACPI/驱动识别以 DT、总线 ID 和真机资源为准。
7. **构建策略**：所有构建/编译走 GitHub Actions；Actions 内使用官方源，不换镜像；仅下载 Release 资产等场景可使用镜像加速。

---

## 5. GitHub Actions 草案结构

后续推送并经确认后，可在 `caihong-woa` 中建立：

```text
.github/workflows/
  acpi-check.yml          # iasl 编译 ASL、校验 AML/检查和
  build-uefi.yml          # workflow_dispatch，Ubuntu 24.04，克隆 Mu-Silicium，构建 caihong 诊断镜像
  decompile-ref.yml      # 反编译参考 AML，输出差异文本
acpi/
  asl/                   # DSDT 等 ASL 源文件
  tdl/                   # MADT/GTDT/FADT/MCFG generic TDL 候选
  tools/                 # 表检查/修复/生成脚本
uefi/
  caihongPkg/            # 平台覆盖层、DSC/FDF、DXE 驱动和补丁
docs/
scripts/
```

第一版 workflow 只做静态检查和诊断镜像构建，不自动刷写、不创建 Release。

---

## 6. 建议的下一步只读命令

以下命令可在本地 Windows 直接执行；均为只读，不修改设备分区。

```powershell
$adb = 'C:\Users\ABC32\Downloads\tools\adb.exe'
& $adb devices -l
& $adb shell 'id; getprop ro.boot.slot_suffix; getprop ro.boot.flash.locked; getprop ro.boot.vbmeta.device_state; getprop ro.boot.verifiedbootstate; getprop ro.secure; getprop ro.build.type'
& $adb shell 'for d in /proc/device-tree/cpus/cpu@*; do printf "%s " "$d"; od -An -tx1 "$d/reg"; done'
& $adb shell 'find /proc/device-tree/soc -maxdepth 3 \( -iname "*its*" -o -iname "*pcie*" -o -iname "*ufshc*" -o -iname "*spmi*" -o -iname "*tsens*" \) -type d'
```

若需要导出 DTB 做离线解析，应在用户明确同意后执行；以下命令会在设备 `/sdcard` 生成临时 tar，随后 pull 到项目目录：

```powershell
$adb = 'C:\Users\ABC32\Downloads\tools\adb.exe'
& $adb shell 'su -c "tar -cf /sdcard/caihong-device-tree.tar /proc/device-tree"'
& $adb pull /sdcard/caihong-device-tree.tar "C:\Users\ABC32\caihong-woa-readonly\caihong-device-tree.tar"
& $adb shell 'rm -f /sdcard/caihong-device-tree.tar'
```

---

## 7. 等待用户决策的点

1. ~~是否批准进入 1A 只读 DTB/设备树导出与结构化资源表阶段？~~ 已完成 `/proc/device-tree` 只读导出、解析、真机交叉验证，以及 `boot_b/dtbo_b` 只读导出和 DTBO 提取。
2. ~~是否批准进入 **1B 静态 ACPI 骨架 + GitHub Actions 校验**？~~ 初版已推送；`7d9f183`、`f9e0e75`、`2e2326d` 均已推送，用户确认 `f9e0e75` Actions #4 与 `2e2326d` Actions 绿灯无报错。
3. 路线决策：**不锁死单一路线**；原生 Mu-Silicium/UEFI + ACPI 作为主线前置资产，Gunyah guest 路线已完成 G3 静态对照初稿，下一步是 G4 只读取证（需单独授权）和继续源码对照。
4. 后续是否允许在完成备份和救砖方案后，于独立 A/B 测试槽位进行 UEFI Shell/WinPE 真机测试？仍待明确授权；当前设备为 locked/user/verified，`fastboot boot` 与解锁路径必须先在阶段 2 门控中确认。
5. `caihong-woa` 当前保持私有，直到首个可验证 Release；如后续需要公开仓库，再单独确认。

在用户明确说“推”之前，本方案、新增探测日志、设备树解析结果和本地 ASL 草案只保留在本地，不提交、不推送。
