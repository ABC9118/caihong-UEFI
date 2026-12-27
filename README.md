# caihong-woa

一加平板 Pro（内部代号 `caihong`，SM8650 / Pineapple）Windows on ARM 适配项目与正式发布仓库（GitHub：`ABC9118/caihong-UEFI`）。

> **Agent 接手续开发：先读 `AGENTS.md`**（如何阅读/编辑本仓、记忆使用规范、三个必须安装的 skill）。用户可能切换不同智能体接续本项目——`AGENTS.md` 是交接入口。

> 当前状态：**阶段 3 进行中**——UEFI/ACPI 源码与构建链（`uefi/` + `.github/workflows/` 6 个 workflow）、ACPI 表与候选（`acpi/`）、WinPE/Windows ARM64 驱动与注入脚本（`scripts/`）、合体 boot 工具链（`tools/combined-boot/` + `vendor/boot/` 原厂备份）均已入库；合体 boot 请求页 Android→Windows 冷切换已真机实证，selector v5 待真机四判据；完整 Windows 已在真机进桌面（Administrator 自登录）。**仍未到可日用 Release**（Wi-Fi/BT、音频、GPU 加速未完成）；不要把本仓库当前内容视为可发布 WOA 方案。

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

- 硬件基线与适配路线图（`docs/hardware-baseline.md`、`docs/MASTER-PLAN-2026-12-21.md`）
- UEFI/ACPI 研究与源码（`uefi/` Mu-Silicium 钉 commit + `caihongPkg/`、`acpi/` ASL/TDL 候选与参考 AML）
- Windows ARM64 驱动与 INF（`scripts/stage3-drivers/`，CI 构建/签名/产物）
- 合体 boot 工具链与原厂基线（`tools/combined-boot/`、`vendor/boot/`）
- 安装/分区方案与脚本（必须先评审、备份并获得明确授权）
- GitHub Actions 构建流程与 Release 资产（政策见 `docs/ci.md`）
- agent 协作规范：`AGENTS.md`（交接入口）+ `agent-skills/`（三个必装 skill 的 vendored 副本）

原始 ADB 日志、设备树输出、GPT 原始记录和厂商相机小文件保存在私有信息库 `caihong-info`（GitHub：`ABC9118/caihong-info`），不直接放入本公开/发布仓库。

## 安全原则

1. 不修改安卓分区，不刷写 `boot/vendor_boot/dtbo/uefi/vbmeta` 等分区。
2. 不压缩 `userdata`，不新建 Windows 分区，除非用户明确授权并完成备份/方案评审。
3. 不无人值守测试 UEFI/Windows；首次真机启动必须有人值守并准备 9008/救砖路径。
4. 所有构建/编译走 GitHub Actions，禁止本地或 VM 自行构建。
5. GitHub Actions 内使用官方源，不换镜像；仅下载 Release 资产等场景可使用镜像加速。

## 当前文档

- [AGENTS.md](AGENTS.md) — agent 接手指南（**先读**）
- [进度与交接备忘（PROJECT-STATE）](docs/PROJECT-STATE.md) — 当前状态、环境约束、项目铁律、踩坑 §6、变更日志 §7
- [文档索引（Diátaxis 分类）](docs/README.md)
- [CI 清单与政策](docs/ci.md)
- [适配总计划](docs/MASTER-PLAN-2026-12-21.md)
- [合体 boot/多系统菜单方案](docs/combined-boot-menu-plan.md)
- [硬件摘要](docs/hardware-baseline.md)
- 被取代文档在 [docs/archive/](docs/archive/)（仅作历史索引）

## 许可证与第三方成分

- 本仓库：**BSD-2-Clause-Patent**（见 `LICENSE`）。
- `uefi/`：基于 Project Mu / Mu-Silicium（**BSD-2-Clause**，上游 `Project-Silicium/Mu-Silicium`，钉 commit `cfb93724`），衍生部分同样以 BSD-2-Clause-Patent 发布。
- CI 构建期克隆 `BigfootACA/simple-init`（**LGPL-3.0**）——仅构建使用，其二进制不随本仓库分发。
- 启动菜单参照SunUEFI，此处为原仓库链接https://github.com/slwyts/Project-SunUEFI
- `tools/ref/lanai_*`：WOA-Project Lanai 公开调试资料（出处见 `tools/ref/README.md`）。
- rm9（`0Re0-8192/rm9-windows-arm64`）参考件因上游仓库无许可证文件、再分发授权不明，**未随本仓库分发**（本地工作区 `工具/ref/` 留存仅供研究）。
- `vendor/boot/` 原厂基线与 `acpi/ref/` 参考 AML 为第三方专有件，公开处置待裁定（见 `docs/PROJECT-STATE.md` §4）。

## 免责声明

本项目仅用于技术研究与兼容性探索。刷写、分区调整和驱动安装存在变砖、数据丢失和保修影响风险；任何 Release 资产均应在明确设备型号、分区布局和救砖方案后使用。
