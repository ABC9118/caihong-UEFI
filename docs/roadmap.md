# caihong WOA 适配路线图

## 阶段 0：只读硬件基线（首轮已完成）

目标：在不修改设备的前提下，建立可复核的硬件与分区基线。

- [x] 设备身份、SoC、CPU/GIC、内存、GPU 基线
- [x] 显示、触摸、输入、传感器、音频、USB、Wi-Fi/BT、相机初步资源表
- [x] UFS/GPT/A-B 分区与关键 GUID 记录
- [x] 公开同 SoC/同机型参考仓库摸底
- [x] 私有信息库 `caihong-woa-info` 归档
- [x] `/proc/device-tree` 只读导出、结构化解析与真机中断/iomem 交叉验证
- [x] `boot_b/dtbo_b` 只读导出；高通 DTBO 8 个条目已提取并记录 SHA256

退出条件：硬件资源表、分区风险表、公开参考来源和未闭环项形成可评审文档。

## 阶段 1：UEFI/ACPI 方案研究（进行中）

目标：确定 SM8650/Pineapple 平台 UEFI 与 ACPI 复用边界，不直接刷写。

- [x] 对比 `WOA-Project/windows_silicon_qcom_lanai`、SM8650 参考工程与 `caihong` DT
- [x] 整理 CPU MPIDR、GIC、定时器、内存映射、SMMU、MDSS、UFS、USB、PCIe、I2C/CCI 资源
- [x] 形成 ACPI 表清单与差异表：`docs/acpi-resource-map.md`
- [x] 明确哪些资源可复用、哪些必须重写、哪些不能用于早期 bring-up
- [x] 输出 UEFI 构建方案与 GitHub Actions 工作流草案
- [x] 完成原生 Mu-Silicium/UEFI 与 Gunyah guest 两条路线对比：`docs/boot-routes-comparison.md`
- [x] 建立最小 ASL 编译冒烟骨架与 `acpi-check.yml`
- [ ] 阶段 1B：把空 `DefinitionBlock` 骨架替换为更完整的最小 MADT/GTDT/FADT/MCFG/DSDT
- [ ] 阶段 1C：Mu-Silicium 诊断 UEFI 覆盖层与 GitHub Actions 构建方案
- [ ] Gunyah guest 路线 G1/G2 只读盘点：版本、VM 配置、RM RPC、内存/中断/PCIe 归属

退出条件：方案文档经用户确认；没有本地构建，没有刷写。

## 阶段 2：最小启动验证方案

目标：在有人值守、可救砖的前提下，验证 UEFI/Windows 最小启动路径。

- [ ] 备份关键分区与 GPT
- [ ] 准备可复制执行的只读导出命令
- [ ] 设计不破坏安卓 A/B 槽位的测试方案
- [ ] 明确 9008/EDL 救砖路径与回滚命令
- [ ] GitHub Actions 构建 UEFI/ACPI 测试资产
- [ ] 真机串口/屏幕/USB 日志采集方案

退出条件：用户明确授权后才允许任何刷写或启动测试。

## 阶段 3：基础外设适配

优先级按 Windows 启动与可用性排序：

1. 显示与触摸
2. UFS/存储
3. USB/Type-C
4. Wi-Fi/蓝牙
5. 音频
6. 传感器、电源、按键
7. 相机（后置，非早期阻塞项）

每个子系统必须包含：资源来源、ACPI/驱动差异、验证命令、回滚方案和已知限制。

## 阶段 4：安装器与 Release

- [ ] 分区方案与备份/恢复脚本
- [ ] Windows ARM64 镜像安装流程
- [ ] 驱动包与 INF 打包
- [ ] GitHub Actions 自动构建与 Release
- [ ] 酷安/社区发布说明与风险提示

## 禁止事项

- 未获明确授权前不刷写、不分区、不压缩 `userdata`。
- 不在本地或 VM 执行构建。
- 不把不同 SoC/GPU 的驱动当作可直接移植资产。
- 不把公开 Linux 驱动地址直接视为 Windows ACPI 已验证资源。
