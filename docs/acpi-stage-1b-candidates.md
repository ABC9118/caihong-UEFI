# caihong 阶段 1B ACPI 候选字段表

> 状态：**MADT/GTDT/FADT/MCFG TDL 与 IORT 候选已随 `f9e0e75` 推送；DSDT CPU/PCIe0 最小候选为本地未提交更新；所有候选仍不是可启动 ACPI 表**。
> 日期：2026-12-18。
> 机器可读表：[`../acpi/candidates/acpi-candidate-fields.csv`](../acpi/candidates/acpi-candidate-fields.csv)。
> 上游证据：[`acpi-resource-map.md`](./acpi-resource-map.md)、[`acpi/resource-map.csv`](../acpi/resource-map.csv)、[`acpi/memory-map.csv`](../acpi/memory-map.csv)。

## 1. 目的与边界

阶段 1B 不直接把 DT 值翻译成可启动 AML，而是先把每个 ACPI 字段拆成：

- 候选值；
- 证据来源；
- 可信度；
- 当前状态；
- 进入 ASL 生成前必须通过的验证门。

当前 `acpi/asl/DSDT.asl` 已包含 8 个 CPU 与 PCIe0 最小 ASL 候选；MADT/GTDT/FADT/MCFG 已在 `acpi/tdl/` 中写成 generic TDL 候选，由 GitHub Actions 使用 `iasl -G` 编译。这些文件只验证表结构、字段宽度、CI 和 artifact 输出，不代表 DSDT/MADT/GTDT/FADT/MCFG 已可用于 Windows 启动。

状态口径：

| 状态 | 含义 |
|---|---|
| `dt-live` | DT 与当前真机 `/proc/iomem`、`/proc/interrupts` 或 ADB 属性一致 |
| `dt-candidate` | 来自 DT/真机资源，但尚未由 UEFI/ACPI 表或 Windows 启动验证 |
| `uefi-gate` | 必须等待 UEFI 日志、ACPI dump、SMCCC/PSCI 或 PCIe 枚举确认 |
| `excluded` | 当前阶段明确不进入最小表集 |
| `evidence-conflict` | 多个真机来源冲突，不能择一写成最终值 |

## 2. 本轮新增/修正的关键候选

### 2.1 GICR stride 已在 DT 中显式出现

`/soc/interrupt-controller@17100000/redistributor-stride` 原始长度为 8 字节，按大端 u64 解码为 `0x00040000`。

- GICR 基址：`0x17180000`；
- GICR 长度：`0x200000`；
- `#redistributor-regions = 1`；
- 8 个 CPU × `0x40000 = 0x200000`，与 GICR 段长度闭合。

因此 `0x40000` 从“参考候选”升级为 **DT 高可信候选**。但 ACPI MADT GICR 结构本身不直接保存 stride，最终仍需 UEFI MADT dump、GICR 映射和 Windows 启动日志确认。

### 2.2 架构定时器候选

`/soc/timer` 提供：

- `compatible = arm,armv8-timer`；
- `clock-frequency = 19200000`；
- `always-on` 空属性；
- 四个 PPI 单元：`13/14/11/12`，flags=`0xff08`。

按 GICv3 PPI 到 INTID 的候选换算（`INTID = 16 + PPI`）：

| 定时器 | DT PPI | 候选 GSI/INTID | 状态 |
|---|---:|---:|---|
| Secure EL1 physical | 13 | 29 | `dt-candidate` |
| Non-secure EL1 physical | 14 | 30 | `dt-candidate` |
| Virtual | 11 | 27 | `dt-live`，`/proc/interrupts` 可见 `GICv3 27 arch_timer` |
| EL2 | 12 | 28 | `dt-candidate`，受 Gunyah/UEFI 路线影响 |

`always-on` 只能作为 GTDT Always-On 标志的候选证据，不能直接等同于 ACPI GTDT 标志位；必须对照 ACPI 规范和参考 UEFI 表确认位定义。

### 2.3 PCIe0 的 IORT/MSI 映射已可结构化

PCIe0 节点 `/soc/qcom,pcie@1c00000` 中：

- `linux,pci-domain = 0`；
- ECAM/`conf`：`0x60100000 / 0x100000`；
- 32-bit MEM window：`0x60200000 / 0x100000`；
- 64-bit prefetchable window：`0x60300000 / 0x03d00000`；
- `iommu-map` 指向 phandle `82`，已映射到 `/soc/apps-smmu@15000000`；
- `msi-map` 指向 phandle `91`，已映射到 `/soc/interrupt-controller@17100000/msi-controller@17140000`；
- PCIe0 SMMU/MSI stream 候选为 `0x1400/0x1401`。

PCIe1 在 DT 中为 `status="disabled"`，第一版 MCFG/IORT 不加入。

上述映射已结构化到 [`../acpi/candidates/iort-candidate-fields.csv`](../acpi/candidates/iort-candidate-fields.csv)。DT 的 `iommu-map`/`msi-map` 只证明 Linux DT 视图中的 phandle 与 stream/MSI 映射，不能直接等同于 ACPI IORT 节点类型、ITS ID 或 SMMU flags。

### 2.4 启动状态属性冲突

2026-12-18 真机 ADB 复核：

- `getprop ro.boot.verifiedbootstate = green`；
- `/chosen/bootargs` 中 `oplusboot.verifiedbootstate=orange`。

该冲突不是 ACPI 字段，但说明不能只凭 cmdline 或单一属性判断启动链状态。后续 UEFI/Android 槽位和 AVB 状态需要交叉记录。

## 3. 各表当前进入状态

| ACPI 表 | 已冻结候选 | 仍缺的关键门 | 下一步 |
|---|---|---|---|
| MADT | 8 个 MPIDR、GICD/GICR/ITS、GICR stride；`acpi/tdl/MADT.tdl`；本机 DT 与官方 pineapple DT 均支持 GICR `0x17180000/0x200000`、stride `0x40000` | UEFI MADT dump、GICC UID/flags、ITS ID、GICR_TYPER | 先由 Actions 编译 TDL，再按 UEFI dump 修正；不采用第三方三 GICR 基址模板 |
| GTDT | 19.2MHz、PPI/INTID 候选、always-on 线索；`acpi/tdl/GTDT.tdl`；DT 另有 `timer@17420000`/frame0 `0x17421000` 候选 | GTDT 标志位、NEL2、安全/虚拟定时器归属、memory-mapped frame 是否进入 GTDT | 先由 Actions 编译最小 GTDT，再按 DT/UEFI 补标志/子表 |
| FADT | 修订 6、HW_REDUCED 候选、无 legacy PM 证据；`acpi/tdl/FADT.tdl` | PSCI conduit、ARM_BOOT_ARCH、SCI/电源标志 | 先由 Actions 编译 276 字节候选体，再按 SMCCC 修正 |
| MCFG | PCIe0 segment 0、ECAM `0x60100000`、窗口 `0x60200000/0x100000` 与 `0x60300000/0x3d00000`、PCIe1 排除；`acpi/tdl/MCFG.tdl`；官方 `pineapple-pcie.dtsi` 与本机一致 | UEFI MCFG、live PCIe 枚举、bus number | 先由 Actions 编译 PCIe0 候选，再与 IORT 联调 |
| IORT | Apps SMMU `0x15000000`、PCIe0 stream/MSI map `0x1400/0x1401`、GPU SMMU `0x3da0000` 占位；官方 `msm-arm-smmu-pineapple.dtsi` 已核对 | 全量 stream ID、SMMU 模型、ITS 映射、IORT 节点 flags | 从 DT 批量提取并与参考 IORT 对比，再由 UEFI 表门控 |
| SPCR/DBG2 | 本机 `/chosen/stdout-path` 为 UART `0x89c000`、115200n8；本机节点 `status=okay`、`reg=0x89c000/0x4000`、`interrupts=0 462 4`；OnePlusOSS b 分支 `pineapple-qupv3.dtsi` 一致；`0xa94000` 是 disabled I2C/SPI | UEFI 可用性、寄存器宽度、时钟、物理串口/引脚 | DT 地址/中断归属已闭环；仍需 UEFI Shell 串口日志验证，不把 Linux DT 直接当 SPCR/DBG2 |
| DSDT | 8 个 CPU 与 PCIe0 最小 ASL 候选，已随 `2e2326d` 推送 | UFS/USB/MDSS/SPMI/热、CPU `_MAT`/电源方法、PCIe `_PRT`/资源 | 先由 Actions 编译，再按 UEFI DSDT/PCIe 枚举修正 |
| 内存地图 | DT `/memory` 与 reserved-memory 快照 | UEFI `GetMemoryMap` | 不把 Android DT 内存图直接当 Windows 内存图 |

## 3.1 本地 TDL 候选文件

- `acpi/tdl/MADT.tdl`：8 个 GICC 候选、GICD、GICR、ITS；MPIDR 来自 DT `reg`，仍需 `MPIDR_EL1`/UEFI MADT 确认。
- `acpi/tdl/GTDT.tdl`：安全/非安全 EL1、虚拟和 EL2 定时器 GSI 候选；标志位保持保守零值。
- `acpi/tdl/FADT.tdl`：ACPI 6 修订、HW_REDUCED 候选和 276 字节 FADT 主体；PSCI/ARM_BOOT_ARCH 未锁定。
- `acpi/tdl/MCFG.tdl`：仅 PCIe0 segment 0、ECAM `0x60100000` 和 bus 0–255 候选；PCIe1 不加入。

这些文件使用 `iasl -G` generic TDL 模式，先验证字段宽度、公共头、长度/校验和与 CI artifact；generic 模式不会替代 UEFI 固件表、Windows 启动枚举或真机 ACPI dump。

### 3.2 IORT 候选字段

[`../acpi/candidates/iort-candidate-fields.csv`](../acpi/candidates/iort-candidate-fields.csv) 已记录：

- Apps SMMU `0x15000000/0x100000`、TCU `0x151fe000/0x40`、phandle 82；
- GIC ITS `0x17140000/0x20000`、phandle 91，ITS ID 仍待 UEFI/MADT 闭环；
- PCIe0 segment 0、RID `0x0000/0x0100` 到 SMMU stream `0x1400/0x1401` 与 ITS MSI `0x1400/0x1401`；
- USB `0x40`、UFS `0x60`、GPU SMMU `0x3da0000` 等附属候选；
- PCIe1 因 `status="disabled"` 被排除在第一版 IORT/MCFG 之外。

`qcom,qsmmu-v500` 到标准 IORT SMMU 节点类型的映射、SMMU/ITS flags、PCIe RC 内存属性和 named component 是否进入 IORT，均必须等待 UEFI IORT dump、参考 SM8650 表和真机 PCIe/SMMU 枚举。

### 3.3 DSDT 最小 ASL 候选

`acpi/asl/DSDT.asl` 已从空骨架推进为编译候选：

- `\_SB.CPU0..CPU7`：`_HID=ACPI0007`、`_UID=0..7`、`_STA=0xF`，UID 与 MADT GICC 候选对齐；
- `\_SB.PCI0`：`_HID=PNP0A08`、`_CID=PNP0A03`、`_UID=0`，`_CRS` 包含 bus 0–255、32-bit MEM `0x60200000/0x100000` 和 64-bit prefetchable 候选窗口 `0x60300000/0x03d00000`；
- UFS、USB、MDSS/GOP、SPMI/PMIC、热和电池暂不写入，避免在 HID、控制方法和资源门未闭环时制造伪完整 AML。

该 DSDT 只用于 Actions 语法/AML 编译和后续 diff；`_CRS`、CPU `_STA`、PCIe 资源和最终设备拓扑均不能视为 Windows 可启动配置。

## 4. 进入 ASL 生成前的最小验证门

1. **UEFI 诊断输出**：MADT、GTDT、FADT、MCFG、IORT、SPCR/DBG2 的固件 dump 或参考 SM8650 平台表。
2. **CPU/GIC 闭环**：`MPIDR_EL1`、GICC UID/enabled、GICR stride、ITS ID/类型。
3. **定时器闭环**：GTDT 标志、NEL2、非安全物理/虚拟定时器 GSI。
4. **PSCI 闭环**：CPU `enable-method=psci` 与实际 SMCCC/HVC/SMC conduit 一致。
5. **PCIe/IORT 闭环**：PCIe0 ECAM 可枚举、root complex segment/bus、SMMU stream ID、ITS MSI 映射。
6. **内存闭环**：UEFI 内存地图与 DT reserved-memory 差异，尤其 Gunyah、CMA、显示和安全 VM 保留区。
7. **安全闭环**：热、看门狗、电池/电源、GPT/UFS 写保护和救砖路径；未完成前不允许无人值守 Windows 启动。

## 5. 禁止事项

- 不把 `rm9`、`giulia`、`lanai` 或 `sheng` 的具体 AML/地址直接复制到 `caihong`。
- 不把最小 DSDT/TDL 编译候选宣称为可启动 ACPI。
- 不在本地运行 `iasl` 或构建 UEFI；编译和构建继续走 GitHub Actions。
- 不因为 DT 中存在某个节点就认定 Windows 驱动或 UEFI 平台代码已可用。
