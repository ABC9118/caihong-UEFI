# caihong ACPI 工作区

本目录保存 `caihong`（SM8650 / Pineapple）Windows on ARM 适配的 ACPI 前置资产。

## 目录

- `asl/`：最小 ASL 编译冒烟骨架。当前空 `DefinitionBlock` 只用于验证 GitHub Actions 与 `iasl` 流水线，**不是可启动 ACPI 表**。
- `resource-map.csv`：阶段 1A 从真机 `/proc/device-tree` 解析出的 DT 属性快照，共 8156 行。
- `memory-map.csv`：`/memory` 与 `reserved-memory` 解码快照。

## 边界

- 本地不安装/运行 `iasl`，所有编译在 GitHub Actions 的 `ubuntu-latest` 上使用官方 `acpica-tools` 包完成。
- 骨架阶段不生成可刷写 UEFI，不修改分区，不创建 Release。
- MADT/GTDT/FADT/MCFG 的最终字段必须结合上游 SM8650 DTS、参考 ACPI 表、UEFI 启动日志和真机枚举结果确认。
- 设备树解析脚本与原始取证记录位于私有信息库 `caihong-woa-info`：
  - `scripts/parse_device_tree.py`
  - `63-uefi-acpi-resource-probe.txt`
  - `64-dt-live-crosscheck.txt`
  - `65-boot-dtbo-export.txt`

## CI

`.github/workflows/acpi-check.yml` 会：

1. 校验 CSV 快照非空；
2. 使用 `iasl` 编译 `acpi/asl/*.asl`；
3. 上传生成的 AML 作为 Actions artifact。
