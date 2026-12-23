# caihong ACPI 工作区

本目录保存 `caihong`（SM8650 / Pineapple）Windows on ARM 适配的 ACPI 前置资产。

## 目录

- `asl/DSDT.asl`：ASL 编译候选；当前包含 8 个 CPU 与 PCIe0 最小设备占位，**不是可启动 DSDT**。
- `tdl/`：MADT/GTDT/FADT/MCFG 的 generic TDL 编译候选，使用 `iasl -G` 编译；只用于验证表结构、字段宽度和 CI，**不是可启动 ACPI 表**。
- `resource-map.csv`：阶段 1A 从真机 `/proc/device-tree` 解析出的 DT 属性快照，共 8156 行。
- `memory-map.csv`：`/memory` 与 `reserved-memory` 解码快照，共 70 行（14 条 `/memory`、41 条 named reserved-memory、15 条 size-only）。
- `candidates/acpi-candidate-fields.csv`：阶段 1B 候选 ACPI 字段表，记录候选值、证据、状态和 UEFI 验证门；不是最终 AML。
- `candidates/iort-candidate-fields.csv`：IORT/SMMU/ITS/PCIe 映射候选表，记录 Apps SMMU、PCIe0 iommu/msi-map、USB/UFS/GPU SMMU 线索；不是最终 IORT。
- 人类可读说明：[`../docs/acpi-stage-1b-candidates.md`](../docs/acpi-stage-1b-candidates.md)。

## 边界

- 本地不安装/运行 `iasl`，所有编译在 GitHub Actions 的 `ubuntu-latest` 上使用官方 `acpica-tools` 包完成。
- 骨架阶段不生成可刷写 UEFI，不修改分区，不创建 Release。
- MADT/GTDT/FADT/MCFG 的最终字段必须结合上游 SM8650 DTS、参考 ACPI 表、UEFI 启动日志和真机枚举结果确认。
- 设备树解析脚本与原始取证记录位于私有信息库 `caihong-info`（GitHub：`ABC9118/caihong-info`）：
  - `scripts/parse_device_tree.py`
  - `evidence/63-uefi-acpi-resource-probe.txt`
  - `evidence/64-dt-live-crosscheck.txt`
  - `evidence/65-boot-dtbo-export.txt`

## CI

`.github/workflows/acpi-check.yml` 会：

1. 校验 CSV 快照非空；
2. 使用 `iasl` 编译 `acpi/asl/*.asl`；
3. 使用 `iasl -G` 编译 `acpi/tdl/*.tdl`；
4. 上传生成的 AML 作为 Actions artifact。
