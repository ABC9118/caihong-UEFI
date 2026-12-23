# caihong-woa

一加平板 Pro（内部代号 `caihong`，SM8650 / Pineapple）Windows on ARM 适配项目与正式发布仓库。

> 当前状态：**阶段 3 进行中**——UEFI/ACPI 源码与构建链（`uefi/` + `.github/workflows/`）、ACPI 表与候选（`acpi/`）、WinPE 驱动与注入脚本（`scripts/`）、合体 boot 工具链（`tools/combined-boot/` + `vendor/boot/` 原厂备份）均已入库；完整 Windows 已在真机进桌面（Administrator 自登录），输入/触控/合体切换/GPU 移植多线推进中。**仍未到可日用 Release**（Wi-Fi/BT、音频、GPU 加速未完成）；不要把本仓库当前内容视为可发布 WOA 方案。

## 目标设备

- 设备：一加平板 Pro
- 内部代号：`caihong`
- SoC：Qualcomm SM8650 / Pineapple
- GPU：Adreno 750v2
- 屏幕：3000×2120 LCD，`csot_nt36532_2120_3000_dual_dsc_144hz`
- 内存：16GB 级 LPDDR5X 配置
- 存储：SK hynix UFS `HN8T274EJKX130`

## 仓库定位

本仓库用于正式 WOA 工程交付：

- 硬件基线与适配路线图
- UEFI/ACPI 研究与源码（后续加入）
- Windows ARM64 驱动与 INF（后续加入）
- 安装/分区方案与脚本（必须先评审、备份并获得明确授权）
- GitHub Actions 构建流程与 Release 资产

原始 ADB 日志、设备树输出、GPT 原始记录和厂商相机小文件保存在私有信息库 `caihong-woa-info`，不直接放入本公开/发布仓库。

## 安全原则

1. 不修改安卓分区，不刷写 `boot/vendor_boot/dtbo/uefi/vbmeta` 等分区。
2. 不压缩 `userdata`，不新建 Windows 分区，除非用户明确授权并完成备份/方案评审。
3. 不无人值守测试 UEFI/Windows；首次真机启动必须有人值守并准备 9008/救砖路径。
4. 所有构建/编译走 GitHub Actions，禁止本地或 VM 自行构建。
5. GitHub Actions 内使用官方源，不换镜像；仅下载 Release 资产等场景可使用镜像加速。

## 当前文档

- [进度与交接备忘（PROJECT-STATE）](docs/PROJECT-STATE.md) — 当前状态、环境约束、项目铁律、待办；接续开发先读这份
- [文档索引（Diátaxis 分类）](docs/README.md)
- [适配路线图（已归档）](docs/archive/roadmap.md)
- [硬件摘要](docs/hardware-baseline.md)

## 免责声明

本项目仅用于技术研究与兼容性探索。刷写、分区调整和驱动安装存在变砖、数据丢失和保修影响风险；任何 Release 资产均应在明确设备型号、分区布局和救砖方案后使用。
