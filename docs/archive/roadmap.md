# caihong WOA 适配路线图

> **已归档（2026-12-23 memory-bootstrap）**：本路线图被 `../MASTER-PLAN-2026-12-21.md` 取代（优先级与推进顺序以总计划及 `../PROJECT-STATE.md` §0/§4.3 为准），仅作历史与证据索引保留。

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
- [x] 建立最小 ASL 编译冒烟骨架与 `acpi-check.yml`；`7d9f183` 已由用户确认 Actions 构建成功
- [x] 阶段 1B 候选字段表：`acpi/candidates/acpi-candidate-fields.csv`、`acpi/candidates/iort-candidate-fields.csv` 与 `docs/acpi-stage-1b-candidates.md`（已随 `f9e0e75` 推送）
- [x] 阶段 1B：MADT/GTDT/FADT/MCFG generic TDL 编译候选已随 `f9e0e75` 推送；用户反馈 Actions #4 已完成，最终编译状态以 Actions 页面为准
- [x] 阶段 1B：DSDT 已写入 8 个 CPU 与 PCIe0 最小 ASL 候选并随 `2e2326d` 推送，用户确认 Actions 绿灯无报错；完整 UFS/USB/MDSS/SPMI/热设备 AML 与 UEFI/真机门控后的表值修正仍待完成
- [x] 公开源码首轮审计：`docs/upstream-source-audit.md`，覆盖 `Osilvfe/caihong-linux-rootfs`、`Osilvfe/linux@caihong-v7.3`、`Axiang-dev/uefi-caihong`、`yake1145141/caihong-uefi-bringup` 等来源（本地提交 `a41d781` 待网络恢复后推送）
- [x] OnePlusOSS 官方源码首轮审计：`kernel_manifest/oneplus_pad_pro_b.xml` 锁定 `oneplus/sm8650_b_16.0.0_pad_pro` 三个官方仓库；已核对 caihong overlay、UART `0x89c000`、PCIe0 窗口/映射、Apps/GPU SMMU（本地提交 `a41d781` 待网络恢复后推送）
- [x] 运行系统版本错配取证：当前为 OPD2513/Android17 移植 system + ColorOS V17.0.0 vendor/odm/bootimage，公开官方 b 分支为 ColorOS16/内核 6.1.118 基线；用户已确认无 ColorOS17 开源源码，不再检索；官方源码仅作本地证据缺失时的补充，当前实机 DT/分区证据优先（详见 `docs/upstream-source-audit.md`）
- [~] 阶段 1C：已完成只读分区/锁状态、关键 DT 节点、USB/显示/UFS/热 sysfs 取证（信息库 `73`–`76`）与 `./stage1c-uefi-diagnostic-plan.md`（同目录归档）草案；待建立 `uefi/caihongPkg` 骨架与 `build-uefi.yml`。参考上游 `Project-Silicium/Mu-Silicium/giuliaPkg`、`Axiang-dev/uefi-caihong` 与 `yake1145141/caihong-uefi-bringup`，但不直接复制专有二进制或第三方 AML；当前设备 locked，`fastboot boot` 不得提前假设可用
- [x] Gunyah guest 路线 G1/G2 只读盘点：RM RPC、运行时模块、VM 状态、secured 配置、内存/分区/资源借用，见 `docs/gunyah-route-evidence.md`
- [x] Gunyah G3 静态对照初稿：`docs/gunyah-g3-static-analysis.md`，已形成 P1/P2 启动路径、guest 资源矩阵与 G4 取证门（已随 `f9e0e75` 推送）
- [ ] Gunyah G4：在单独授权下做 fastboot/分区只读取证，闭环 secured loader、RM 协议、`vm-bootsys` 镜像格式与资源授权

退出条件：方案文档经用户确认；没有本地构建，没有刷写。

## 阶段 2：最小启动验证方案

目标：在有人值守、可救砖的前提下，验证 UEFI/Windows 最小启动路径。

- [~] 备份关键分区与 GPT：命令草案见 `docs/stage2-readonly-backup-plan.md`，尚未执行，待阶段 2 授权
- [~] 准备可复制执行的只读导出命令：已起草 ADB/`dd`/`adb pull`/SHA256/GPT 首尾扇区命令，实际执行待授权
- [~] 设计不破坏安卓 A/B 槽位的测试方案：优先 `fastboot boot` RAM 启动，备选非活动槽 `_a`；不得覆盖日常 `_b`
- [ ] 明确 9008/EDL 救砖路径与回滚命令：fastboot 逐分区回滚模板已起草；当前 ColorOS 17 基线 firehose/EDL 可用性未确认
- [ ] GitHub Actions 构建 UEFI/ACPI 测试资产：待阶段 1C 建立 `uefi/caihongPkg` 与 `build-uefi.yml`
- [ ] 真机串口/屏幕/USB 日志采集方案：待 UEFI 诊断镜像和物理串口/GOP 门控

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
