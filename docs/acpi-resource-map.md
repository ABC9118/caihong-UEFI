# caihong ACPI 资源策展表（阶段 1A）

> 状态：**本地草案，尚未提交/推送，尚未生成 ACPI AML，尚未刷写**。
> 日期：2026-12-18。
> 目标设备：一加平板 Pro `caihong`，SM8650 / Pineapple，Adreno 750v2，3000×2120，16GB，UFS。
> 本表只做只读资源冻结与 ACPI 映射准备；所有地址、中断和表值在 UEFI/真机启动日志验证前均不得视为最终 ACPI 实现。

## 0. 证据来源与可信度

| 来源 | 用途 | 可信度 |
|---|---|---|
| 真机 `/proc/device-tree` 只读导出 `caihong-device-tree.tar`（工作区 `未脱敏/设备树原始.tar`，仓外） | DT 节点、`reg/interrupts/ranges`、保留内存、兼容串 | 高，来自当前运行系统 |
| `scripts/parse_device_tree.py` | 生成 `release-repo/acpi/resource-map.csv`、`memory-map.csv`、`acpi-resource-map-auto.md` | 可复现解析结果；二进制解码仍需人工复核 |
| `evidence/63-uefi-acpi-resource-probe.txt` | 早期 ADB 只读探测、CPU/GIC/UFS/PCIe/CMA 原始输出 | 高，真机命令输出 |
| `evidence/64-dt-live-crosscheck.txt` | `/proc/interrupts`、`/proc/iomem`、`/proc/cmdline` 与 DT 交叉验证 | 高，真机命令输出；序列号已脱敏 |
| 公开参考仓库 `rm9`、`giulia`、`giulia-acpi-archive`、`lanai`、`sheng` | 方法学、ACPI 排错清单、工程结构 | 中，只能复用方法，不能照搬设备值 |

证据等级：

- **[真机交叉验证]**：DT 与当前内核 `/proc/interrupts` 或 `/proc/iomem` 一致。
- **[DT 已解析]**：来自 `/proc/device-tree`，但尚未由 UEFI/ACPI 或 Windows 启动验证。
- **[候选]**：由 DT、上游 SM8650 经验或参考仓库推断，必须继续验证。

---

## 1. 启动链与固件模型

### 1.1 已确认事实

- DT model：`Qualcomm Technologies, Inc. Pineapple MTP,caihong`。
- SoC：`ro.soc.model=SM8650`、`ro.board.platform=pineapple`。
- 当前 Android 槽位：`_b`；`ro.boot.flash.locked=1`、`ro.build.type=user`。2026-12-18 ADB 复核 `ro.boot.verifiedbootstate=green`，但 `/chosen/bootargs` 中 `oplusboot.verifiedbootstate=orange`，两者冲突，不能只凭单一来源下结论。
- ADB root 来自 `u:r:ksu:s0`，SELinux 仍为 Enforcing；本轮只做只读命令。
- `/proc/cmdline` 含 `kvm-arm.mode=protected`，并列出 `/vendor/vm-system/oemvm/boot`、`/vendor/vm-system/trustedvm/boot` 等固件路径。
- DT 存在 `/hypervisor/qcom,gunyah-vm`、`qcom,gh-watchdog`、`qcom,resource-manager-rpc@...`。

### 1.2 Gunyah / 虚拟化判断

| 项目 | 证据 | 结论 |
|---|---|---|
| Gunyah VM 节点 | `/hypervisor/qcom,gunyah-vm` compatible=`qcom,gunyah-vm`，`qcom,vmid=3`，`qcom,free-irq-start=960` | **[DT 已解析]** 当前 Android 运行环境包含 Gunyah VM 描述 |
| Resource Manager RPC | DT 中断原始单元 `928/929`；真机 `/proc/interrupts` 为 GICv3 `960/961`，名称 `gh_msgq_tx/rx` | **[真机交叉验证]** Gunyah 消息队列中断已被内核使用 |
| 静态 VM 保留内存 | `gunyah_hyp_region` 14MiB、`cpusys_vm_region` 4MiB、`oem_vm_region` 76MiB、`trust_ui_vm_region` 68MiB、`pvmfw_region` 1MiB | **[DT 已解析]** 存在多 VM/受保护 VM 内存布局 |
| Windows 运行模型 | `rm9` 的 Windows 运行在 Gunyah guest 中 | **不能直接套用**；`caihong` 尚未证明 Windows 必须走 Gunyah guest，也未证明可走原生 Mu-Silicium/UEFI 直启 |

**阶段 1A 结论**：`caihong` 的 Gunyah 生态比早期判断更明确，但这只说明启动/虚拟化链需要纳入方案，不能把 `rm9` 的 guest 模型直接当成 `caihong` 唯一路线。后续必须在“原生 UEFI/ACPI 直启”和“Gunyah guest Windows”之间做架构门控。

### 1.3 调试串口

- DT `chosen/stdout-path`：`/soc/qcom,qupv3_2_geni_se@8c0000/qcom,qup_uart@89c000:115200n8`。
- 本机解压 DT 中该节点存在且 `status="okay"`：`compatible="qcom,geni-debug-uart"`、`reg=<0x89c000 0x4000>`、`interrupts=<0 462 4>`；OnePlusOSS `sm8650_b_16.0.0_pad_pro` 的 `pineapple-qupv3.dtsi` 与之一致。
- `0xa94000` 在本机 DT 中是 `qcom,i2c-geni`/`qcom,spi-geni` 的 disabled 节点，不是调试 UART；第三方资料中的 `0xa94000/0x186` 不采纳。
- 这是 **[DT 已解析]** 的候选 SPCR/DBG2 串口；物理调试引脚、电平、时钟和 UEFI 阶段可用性仍需硬件/UEFI 日志确认。
- 当前 Android `console=ttynull`，因此不能仅凭 Android 控制台判断 UART 已在系统侧启用。

### 1.4 PSCI 注意事项

- 8 个 CPU 节点均声明 `enable-method="psci"`。
- 但导出的 `/proc/device-tree` 中没有根 `/psci` 节点；`/firmware` 下只有 `qcom_scm`、`qcom_smcinvoke`、`qtee_shmbridge`。
- 因此 ACPI FADT 中是否启用 PSCI、使用哪些 SMCCC 调用，不能只凭 DT 缺失节点下结论；需要 UEFI 启动日志、上游 SM8650 DTS 或真机 EL3/EL2 探测确认。

---

## 2. CPU、GIC 与定时器

### 2.1 CPU 与 MADT 候选

| CPU 节点 | DT `reg` 低 32 位 | cpu-map 位置 | 早期 CPU 类型 | ACPI 候选 |
|---|---:|---|---|---|
| `cpu@0` | `0x00000000` | cluster0/core0 | Cortex-A520 | GICC MPIDR 候选 `0x00000000` |
| `cpu@1` | `0x00000100` | cluster0/core1 | Cortex-A520 | GICC MPIDR 候选 `0x00000100` |
| `cpu@2` | `0x00000200` | cluster1/core0 | Cortex-A720 | GICC MPIDR 候选 `0x00000200` |
| `cpu@3` | `0x00000300` | cluster1/core1 | Cortex-A720 | GICC MPIDR 候选 `0x00000300` |
| `cpu@4` | `0x00000400` | cluster1/core2 | Cortex-A720 | GICC MPIDR 候选 `0x00000400` |
| `cpu@5` | `0x00000500` | cluster2/core0 | Cortex-A720 | GICC MPIDR 候选 `0x00000500` |
| `cpu@6` | `0x00000600` | cluster2/core1 | Cortex-A720 | GICC MPIDR 候选 `0x00000600` |
| `cpu@7` | `0x00000700` | cluster3/core0 | Cortex-X4 | GICC MPIDR 候选 `0x00000700` |

说明：

- ARM64 DT CPU 节点的 `reg` 通常就是 MPIDR，因此上表可作为 MADT GICC `MPIDR` 的高可信候选；但最终仍需 UEFI/ACPI 启动日志或 `MPIDR_EL1` 真机读取确认。
- `cpu-map` 中 cluster3/core0 的 `cpu` phandle 在导出属性中为空，不能只靠 cpu-map 自动生成拓扑；需结合 `cpu@7` 与早期 `/proc/cpuinfo`。
- MADT 中 GICC 长度、UID、enabled 位和 MPIDR 必须按 `giulia-acpi-archive` 的排错清单复核，不能照抄其他 SM8650 设备。

### 2.2 GICv3 / ITS / PDC

| 资源 | DT 地址/大小 | 真机交叉验证 | ACPI 候选 |
|---|---|---|---|
| GICD | `0x17100000 / 0x10000` | `/proc/iomem`：`17100000-1710ffff : GICD` | MADT GICD |
| GICR | `0x17180000 / 0x200000` | `/proc/iomem`：`17180000-1737ffff : GICR` | MADT GICR |
| ITS | `0x17140000 / 0x20000`，节点 `msi-controller@17140000` | 内核已使用 ITS-MSI（如 `pci0_wlan_*`） | MADT GIC ITS，类型必须正确 |
| PDC | `0xb220000 / 0x10000`，另有 `0x174000f0/0x64` | 待补 `/proc/iomem` 定向复核 | 早期不进最小 MADT，先记录 |

**GICR stride 已在 DT 中显式出现，但仍需 UEFI 验证**：`redistributor-stride` 原始长度为 8 字节，按大端 u64 解码为 `0x40000`；8 个 CPU × `0x40000 = 0x200000`，与 GICR 段长度闭合。ACPI MADT GICR 结构不直接保存 stride，最终仍需 UEFI MADT dump、GICR 映射和 Windows 启动日志确认。

### 2.3 中断号转换规则

当前 GICv3 内核中，DT SPI 原始单元 `N` 与 `/proc/interrupts` 的 GIC 硬件号满足 **GIC ID = N + 32**（已由多个设备验证）：

| 设备 | DT 原始 SPI | 真机 GICv3 号 | 名称 |
|---|---:|---:|---|
| UFS | `265` (`0x109`) | `297` | `ufshcd` |
| USB DWC3 | `133` (`0x85`) | `165` | `dwc3` |
| TSENS1 | `507` (`0x1fb`) | `539` | `c229000.tsens1` |
| TSENS1 | `641` (`0x281`) | `673` | `c229000.tsens1` |
| Gunyah RM | `928/929` | `960/961` | `gh_msgq_tx/rx` |
| GPU | `300` (`0x12c`) | `332` | `kgsl_3d0_irq` |
| MDSS | `83` (`0x53`) | `115` | `msm_drm` |

注意：

- 上表只适用于 DT `interrupts` 第一单元为 `0` 的 SPI。
- PPI、MSI、GPIO 中断不能套用同一公式；PCIe MSI 由 ITS 分配，例如 Wi-Fi 使用 `ITS-MSI 524288+`。
- ACPI GSI 编号必须在生成 MADT/DSDT/IORT 时按最终 GIC 模型重新计算，不能直接复制 DT 原始值。

### 2.4 架构定时器

- DT 节点：`/soc/timer`，compatible=`arm,armv8-timer`，`clock-frequency=19200000`。
- DT 中断原始单元包含 `13/14/11/12`，flags 含 `0xff08`；真机 `/proc/interrupts` 可见 `GICv3 27 arch_timer` 与 `GICv3 38 arch_mem_timer`。
- ACPI GTDT 必须确认：非安全物理定时器、虚拟定时器、Always-On 标志、NEL2 与中断号；不能照抄 `giulia` 的具体值。

---

## 3. 内存与保留区

### 3.1 `/memory` 原始区域

以下为 DT `/memory/reg` 解码结果，**不是 UEFI 内存地图**；UEFI 阶段必须以固件 `GetMemoryMap` 为准。

| Base | Size | End |
|---|---:|---:|
| `0x816e0000` | `0x00320000` | `0x81a00000` |
| `0x81cf5000` | `0x0000b000` | `0x81d00000` |
| `0x81f20000` | `0x00580000` | `0x824a0000` |
| `0xd8800000` | `0x00000000` | `0xd8800000` |
| `0xe1bb0000` | `0x1dc50000` | `0xff800000` |
| `0xffe00000` | `0x00200000` | `0x100000000` |
| `0x880000000` | `0x02f70000` | `0x8af700000` |
| `0x8b0000000` | `0x05f00000` | `0x8b5f00000` |
| `0xa00000000` | `0x200000000` | `0xc00000000` |
| `0x8c0000000` | `0x140000000` | `0xa00000000` |
| `0x82800000` | `0x02000000` | `0x84800000` |
| `0x84a00000` | `0x16600000` | `0x9b000000` |
| `0xa3180000` | `0x31ca3000` | `0xd4e23000` |
| `0xd5100000` | `0x02f00000` | `0xd8000000` |

### 3.2 关键 reserved-memory

完整 70 条记录（14 条 `/memory`、41 条 named reserved-memory、15 条 size-only）见 `release-repo/acpi/memory-map.csv`。阶段 1A 重点如下：

| 保留区 | Base | Size | 说明 |
|---|---:|---:|---|
| `gunyah_hyp_region@80000000` | `0x80000000` | `0x00e00000`（14MiB） | Gunyah hypervisor 静态内存 |
| `cpusys_vm_region@80e00000` | `0x80e00000` | `0x00400000`（4MiB） | CPU 子系统 VM |
| `pvmfw_region@0x824a0000` | `0x824a0000` | `0x00100000`（1MiB） | protected VM firmware |
| `smem@81d00000` | `0x81d00000` | `0x00200000`（2MiB） | Shared Memory |
| `qdss_region@82800000` | `0x82800000` | `0x02000000`（32MiB） | QDSS/调试 |
| `qlink_region@84800000` | `0x84800000` | `0x00200000`（2MiB） | QLink |
| `oem_vm_region@f7c00000` | `0xf7c00000` | `0x04c00000`（76MiB） | OEM VM |
| `trust_ui_vm_region@f3800000` | `0xf3800000` | `0x04400000`（68MiB） | Trust UI VM |
| `splash_region@d5100000` | `0xd5100000` | `0x02b00000`（43MiB） | 开机画面 |
| `tz_merged_region@d8000000` | `0xd8000000` | `0x00800000`（8MiB） | TZ 合并保留区 |
| `linux,cma` | 动态 | `0x02000000`（32MiB） | DT 声明的 CMA |
| `qseecom_region` | 动态 | `0x01400000`（20MiB） | QSEECom |
| `cnss_wlan_region` | 动态 | `0x02000000`（32MiB） | WLAN 固件/共享内存 |
| `non_secure_display_region` | 动态 | `0x0a400000`（164MiB） | 非安全显示内存 |
| `secure_cdsp_region` | 动态 | `0x04800000`（72MiB） | CDSP 安全保留 |

### 3.3 CMA 口径差异

- DT `linux,cma`：`size=0x02000000`，即 32MiB。
- 真机 `/proc/meminfo`：`CmaTotal=618,496 kB`（约 604MiB），`CmaFree=244 kB`。
- `/proc/cmdline` 未直接出现 `cma=`，但存在 bootconfig/厂商参数，不能排除运行时调整。
- 结论：**[未闭环]** 不能把 DT 32MiB 或 `/proc/meminfo` 604MiB 任一方直接当作 Windows UEFI 内存地图；UEFI 阶段需读取固件内存地图和 CMA 实际分配。

---

## 4. PCIe、UFS、USB 与 Wi-Fi

### 4.1 PCIe0（当前启用）

| 项目 | 证据 |
|---|---|
| 控制器 | `/soc/qcom,pcie@1c00000`，compatible=`qcom,pci-msm`，DT 中无 `status="disabled"` |
| 控制器寄存器 | `0x1c00000/0x3000`、`0x1c06000/0x2000`、`0x60000000/0xf1d`、`0x60000f20/0xa8`、`0x60001000/0x1000`、`0x60100000/0x100000`、`0x1d07000/0x7000` |
| ECAM 候选 | `0x60100000 / 0x100000`（1MiB）；DT 已解析，live `/proc/iomem` 未直接列出 ECAM 段，仍需 UEFI/PCIe 枚举确认 |
| 32-bit MEM window | DT `ranges` 解码：child `0x60200000` → CPU `0x60200000`，size `0x00100000`（1MiB） |
| 64-bit prefetchable window | child `0x60300000` → CPU `0x60300000`，size `0x03d00000`（61MiB，结束于 `0x64000000`） |
| 真机 iomem | `60300000-63ffffff : qcom,pcie@1c00000`，并列出 `0000:00:00.0` 于 `0x60300000` |
| 平台中断 | DT 原始 SPI `140/149/150/151/152`；真机可见 GICv3 `172 int_global_int`（对应 raw140），其余 raw 单元未在定向输出中以同名出现，需完整 `/proc/interrupts`/驱动日志复核 |
| Wi-Fi | `0000:01:00.0`，PCI ID `17CB:1107`，驱动 `qca_cld3_kiwi_v2`，公网资料对应 WCN7850/FastConnect 7800 线索；MSI 由 ITS 分配，名称为 `pci0_wlan_*` |

### 4.2 PCIe1（当前禁用）

- 节点：`/soc/qcom,pcie@1c08000`，`status="disabled"`。
- ECAM 候选：`0x40100000 / 0x100000`。
- DT ranges：32-bit MEM `0x40200000/0x100000`；64-bit prefetchable `0x40300000/0x1fd00000`（约 509MiB，结束于 `0x60000000`）。
- 平台中断原始单元：`306/434/435/438/439`；因控制器禁用，当前不应进入最小 MCFG/DSDT。

### 4.3 UFS

| 项目 | 证据 |
|---|---|
| 控制器 | `/soc/ufshc@1d84000`，compatible=`qcom,ufshc`，`status="ok"` |
| 主寄存器 | `0x1d84000/0x3000`（`ufs_mem`） |
| ICE/HWKM/MCQ | `0x1d88000/0x8000`、`0x1d90000/0x9000`、`0x1da5000/0x2000`、`0x1da4000/0x10` |
| 中断 | DT raw SPI `265` → 真机 GICv3 `297 ufshcd` |
| IOMMU | `qcom,iommu-dma="fastmap"` |
| 存储 | SK hynix `HN8T274EJKX130` rev `A304`，六个 LUN `sda-sdf`；`sda14=userdata` 约 457.8GiB |
| 安全要求 | Windows 早期必须做安卓 LUN 写保护、GPT 备份和 GPT 守卫；rm9 曾发生 GPT 重写事故 |

### 4.4 USB

- 父节点 `/soc/ssusb@a600000`，compatible=`qcom,dwc-usb3-msm`。
- DWC3 子节点 `/soc/ssusb@a600000/usb@a600000`：
  - `reg=0xa600000/0xd93c`；
  - DT raw SPI `133` → 真机 GICv3 `165 dwc3`；
  - `dr_mode="otg"`、`maximum-speed="super-speed"`；
  - `usb-role-switch`、`qcom,iommu-dma="atomic"`、`qcom,use-eusb2-phy`。
- 真机 `/proc/iomem` 列出 `0a60c100-0a60d93b : a600000.dwc3 dwc3@a600000`。
- PMIC 侧 eUSB2 repeater 位于 `pm8550b@7` 的 `0xfd00` 节点；早期可作为 UEFI 调试/设备模式候选，但不进入完整 USB 驱动阶段。

---

## 5. 显示、GPU、PMIC 与热

### 5.1 显示

- MDSS：`/soc/qcom,mdss_mdp@ae00000`，compatible=`qcom,sde-kms`；主 reg `0xae00000/0x84000`，另有 `0xaeb0000`、`0xaf80000` 等段；DT raw SPI `83` → 真机 GICv3 `115 msm_drm`。
- DSI：`qcom,mdss_dsi_ctrl0@ae94000`、`ctrl1@ae96000`、PHY0 `ae95500`、PHY1 `ae97500`。
- 面板：`csot_nt36532_2120_3000_dual_dsc_144hz_vid`，3000×2120，支持 30/48/50/60/90/120/144Hz；`/proc/cmdline` 同样指定该面板。
- 触摸：`novatek,nf_nt36532`。
- 早期 UEFI 目标是 GOP framebuffer；DSI/DSC/面板初始化、背光和触摸不进入第一版静态 ACPI 最小集。

### 5.2 GPU

- GPU 节点：`/soc/qcom,kgsl-3d0@3d00000`，compatible=`qcom,adreno-gpu-gen7-9-1`；主 reg `0x3d00000/0x40000`；DT raw SPI `300` → 真机 GICv3 `332 kgsl_3d0_irq`。
- GPU SMMU 存在两个相关节点：
  - `/soc/kgsl-smmu@3da0000`：`qcom,qsmmu-v500` / `qcom,adreno-smmu`，reg `0x3da0000/0x40000`；
  - `/soc/qcom,kgsl-iommu@3da0000`：`qcom,kgsl-smmu-v2`，reg `0x3da0000/0x40000`。
- GPU 完整 Windows 驱动属于后期阶段；阶段 1A 只冻结资源，不做驱动适配。

### 5.3 SPMI / PMIC

**重要修正**：早期基线中提到的 `qcom,spmi@c432000` 在当前 DT 中为 `status="disabled"`；活动控制器是 `qcom,spmi@c42d000`。

| 项目 | 证据 |
|---|---|
| 活动 SPMI 控制器 | `/soc/qcom,spmi@c42d000`，compatible=`qcom,spmi-pmic-arb`，`status="ok"` |
| 真机 iomem | `0c42d000-0c430fff : spmi-0 cnfg`、`0c4c0000-0c4cffff : spmi-0 intr` |
| 禁用控制器 | `/soc/qcom,spmi@c432000`，`status="disabled"` |
| PMIC 列表 | `pmk8550@0`、`pm8550@1`、`pm8550vs@2/3/4/6`、`pm8550b@7`、`pm8550ve@8`、`pm8010@c/d`、`pmr735d@a` |
| 早期关键功能 | PMK8550 电源键/复位/RTC/VADC；PM8550 GPIO/温度/LED；PM8550B BCL/eUSB2/haptics；PM8550VE/VS 电源轨；PMR735D 电源/充电相关资源 |

PMIC、电池、充电、按键、RTC、看门狗和 SPMI 中断仍需在阶段 1B/1C 继续展开；Windows 无完整热/电池保护前禁止无人值守运行。

### 5.4 热

- TSENS0：`0xc228000`；TSENS1：`0xc229000`；TSENS2：`0xc22a000`。
- TSENS1 DT raw SPI `507/641` → 真机 GICv3 `539/673`。
- `/proc/iomem` 同时列出三个 TSENS 控制器的 `0x1fe` 寄存器窗口。
- PMIC 温度告警、VADC、电池温度和看门狗复位路径尚未闭环；这是 Windows 真机启动前的安全门之一。

---

## 6. ACPI 表映射候选

| ACPI 表 | 阶段 1A 输入 | 当前状态 |
|---|---|---|
| `RSDP/XSDT` | 由 UEFI 固件提供；静态 ACPI 骨架阶段先做表内容和校验 | 未生成 |
| `MADT/APIC` | 8 个 GICC 候选 MPIDR、GICD `0x17100000`、GICR `0x17180000`、ITS `0x17140000`、PDC 暂不进最小集 | 候选已冻结，GICR stride/ITS 类型待验证 |
| `GTDT` | ARMv8 定时器 19.2MHz、真机 arch_timer GIC27、DT PPI 单元 | 中断/NEL2/AO 标志待验证 |
| `FADT` | `HW_REDUCED_ACPI`、ARM boot architecture、PSCI 候选；无 legacy PM block | PSCI 节点缺失，需 UEFI/SMCCC 验证 |
| `MCFG` | PCIe0 ECAM `0x60100000/0x100000`；PCIe1 disabled | 仅 PCIe0 候选，需枚举验证 |
| `IORT` | Apps SMMU `0x15000000`、GPU SMMU `0x3da0000`、ITS、PCIe root complex | stream ID/映射未提取完，暂不生成最终表 |
| `DSDT/SSDT` | 8 个 CPU 候选、PCIe0 候选；UFS/USB/MDSS/SPMI/热仍待门控 | 已有编译候选，未验证可启动 |
| `SPCR/DBG2` | UART `0x89c000/0x4000`、SPI 462、`qcom,geni-debug-uart`，本机节点 okay；`0xa94000` 为 disabled I2C/SPI | 物理 UART/UEFI 可用性、时钟和寄存器宽度待验证 |
| `BGRT` | 开机画面保留区 `splash_region` | 后期可选，不进最小启动集 |

---

## 7. 阶段 1A 完成项与未闭环项

### 7.1 已完成

- [x] 只读导出 `/proc/device-tree` 到 `caihong-device-tree.tar` 并解压。
- [x] 编写可复现解析脚本 `scripts/parse_device_tree.py`。
- [x] 生成 `release-repo/acpi/resource-map.csv`（8156 条属性）。
- [x] 生成 `release-repo/acpi/memory-map.csv`（`/memory` 与 reserved-memory）。
- [x] 生成 `release-repo/docs/acpi-resource-map-auto.md` 自动摘要。
- [x] 用真机 `/proc/interrupts`、`/proc/iomem`、`/proc/cmdline` 交叉验证关键资源，保存为 `evidence/64-dt-live-crosscheck.txt`。
- [x] 修正活动 SPMI 控制器为 `c42d000`，确认 `c432000` disabled。
- [x] 确认 Gunyah VM/消息队列/静态 VM 内存布局，但不把 `rm9` guest 模型直接套用。
- [x] 形成本人工策展资源表。

### 7.2 进入 1B 前仍需处理

1. ~~从 `boot_b` / `dtbo_b` 只读导出 DTB~~：已获授权并完成 `boot_b`/`dtbo_b` 只读导出；`dtbo_b` 为高通 QCDT，已提取 8 个 DTB 条目，证据见信息库 `evidence/65-boot-dtbo-export.txt`。
2. 对照上游 SM8650 DTS 与 `giulia-acpi-archive` 确认 GICR stride、ITS 类型、GTDT NEL2、FADT 标志；当前 DT 已给出 GICR stride `0x40000` 和 ITS compatible，但 UEFI/ACPI 层仍需验证。
3. 提取 Apps/GPU SMMU stream ID、PCIe root complex 映射和 IORT 所需数据。
4. 确认 `caihong` 的启动模型：原生 Mu-Silicium/UEFI 直启、Gunyah guest，还是先做 UEFI Shell 诊断再决定。
5. 补齐 PMIC/电池/充电/热/看门狗/电源键/音量键/触摸中断与 GPIO。
6. 闭环 CMA 口径差异、PCIe0 ECAM live 状态、PSCI 缺失节点和 `OPD2513` 属性冲突。

### 7.3 阶段 1B 当前进展

- `acpi/asl/DSDT.asl` 已从空骨架推进为 8 个 CPU 与 PCIe0 最小 ASL 候选（本地未提交）；MADT/GTDT/FADT/MCFG 已迁移到 `acpi/tdl/`，以 generic TDL 候选形式写入并随 `f9e0e75` 推送。
- `.github/workflows/acpi-check.yml` 已在 GitHub Actions 官方 `ubuntu-latest` 源安装 `acpica-tools`，执行 CSV 校验、`iasl` 编译 ASL、`iasl -G` 编译 TDL 和 AML artifact 上传；`7d9f183` 已由用户确认绿灯，`f9e0e75` 对应 Actions #4 已由用户反馈完成，最终状态以 Actions 页面为准。
- 已新增 `acpi/candidates/acpi-candidate-fields.csv`、`acpi/candidates/iort-candidate-fields.csv` 与 `docs/acpi-stage-1b-candidates.md`，把候选字段、证据和 UEFI 验证门结构化。
- 本地静态宽度校验通过：MADT 760 字节、GTDT 96 字节、FADT 276 字节、MCFG 60 字节；DSDT 仅做括号/CPU/窗口粗检；这些都不是 `iasl` 编译结果，最终仍以 GitHub Actions 为准。
- 第一版仍不生成可刷写 UEFI，不碰分区，不创建 Release；DSDT/TDL 候选不是可启动 ACPI 表。

---

## 8. 安全边界

- 本轮所有 ADB 操作均为只读：`cat`、`ls`、`tar` 打包 `/proc/device-tree` 到 `/sdcard` 后 pull，并删除设备端临时 tar。
- 未执行任何 `boot_a/b`、`vendor_boot_a/b`、`dtbo_a/b`、`uefi_a/b`、`userdata`、GPT 或分区写操作。
- 任何真机刷写、测试槽位切换、Windows PE 启动、GPT/UFS 写操作都必须先备份、给方案、等待明确授权，并准备 9008/EDL/Sahara/长按电源恢复路径。
