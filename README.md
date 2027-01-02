# caihong-woa

一加平板 Pro（内部代号 `caihong`，SM8650 / Pineapple）Windows on ARM 适配项目与正式发布仓库（GitHub：`ABC9118/caihong-UEFI`）。

> **Agent 接手续开发：先读 `AGENTS.md`**（如何阅读/编辑本仓、记忆使用规范、三个必须安装的 skill）。用户可能切换不同智能体接续本项目——`AGENTS.md` 是交接入口。

> 当前状态：**阶段 3 进行中**——UEFI/ACPI 源码与构建链（`uefi/` + `.github/workflows/` 构建 workflow 群）、ACPI 表与候选（`acpi/`）、WinPE/Windows ARM64 驱动与注入脚本（`scripts/`）、合体 boot 工具链（`tools/combined-boot/` + `vendor/boot/` 原厂备份）均已入库；合体 boot v7 融合选择器（pre-kernel 图形选择页 + 请求页 CHSB2 持久化 + UEFI 自研图形菜单）已真机闭合（Android/UEFI 双启动实证；CI 合体产物口径=仅 default-android 单件发布）；完整 Windows 已在真机进桌面（Administrator 自登录）。**仍未到可日用 Release**（Wi-Fi/BT、音频、GPU 加速未完成；UEFI 图形菜单/固件设置入口、中文显示、Fastboot 服务在规划）；不要把本仓库当前内容视为可发布 WOA 方案。

> **引用与署名**：引用、移植或基于本项目的内容（代码、数据、图片、结论）时，请在文档、说明页或发布页注明来源并链接回本仓库；再分发代码时，请保留各文件原有的版权和许可证声明。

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

## 路线与口径声明（2026-12-27 用户裁定）

> 声明体例参照 [Project SunUEFI](https://github.com/slwyts/Project-SunUEFI) 的公开 README 实践（合体 BOOT 架构形态互参；本仓为 WoA 线独立实现）。

- **合体 boot 与菜单线**：v7 融合选择器已真机闭合（pre-kernel 图形选择页 / 请求页 CHSB2 三写者持久化 / UEFI 自研图形菜单 CaiHongBootMenu 黑底体系）。CI 合体产物口径=仅 default-android 单件发布，其余构建变体作回归覆盖不导出。
- **菜单路线**：UEFI 菜单层=Mu 原生自研图形菜单应用（CaiHongBootMenu，BSD）。BigfootACA/simple-init 集成路线已于 2026-12-23 用户裁定撤销（许可与公有 BSD 仓冲突 + 真机崩溃取证 + 路线价值被自研覆盖），其 CI workflow 闲置保留作取证参照。
- **Linux / macOS：只留入口，不实装**。固件侧=标准 UEFI Boot#### 枚举 + 通用 LoadOption chainload（ESP 上任意 UEFI 启动器即出条目）；不做专项扫描注册、安装器、分区与启动语义实装。既有 Linux 适配工作（其他仓库路线）已转型为本口径。macOS 同机社区移植（UniXNU caihong 线）已近成熟，本项目为消费方姿态，通用 chainload 不阻拦其 payload 形态。
- **输入：按键。** 不做触摸适配（UEFI 阶段触摸不接通）；选择页与菜单全部键控（音量导航、电源确认、双音量返回）。
- **暂搁（未立项）**：UEFI 图形菜单/固件设置入口（入口位置评估中——倾向 UEFI 菜单侧工具页，不进开机选择页）、UEFI 菜单中文显示（随 simple-init 不做，按条件口径倾向不做；字模子集路线留档）。
- **明确不做**：触摸适配（只用按键）；UEFI Fastboot 后台调试服务（SunUEFI 对照评估候选已撤销——不采纳其刷写/擦除分区形态，只读裁剪形态亦不做）；原厂分区改写与新建分区类安装器形态（SunUEFI 的内部 ESP+root+Android 助手方案不采纳）；Linux/macOS 固件侧实装。
- **SunUEFI 对照评估（2026-12-27 闭合，暂停）**：无合并项——simple-init（架构冲突：其条目=config 声明式，与我方通用 Boot#### 枚举口径正面冲突，加 GPL-3.0 许可与 12-22 真机崩溃史）、触摸、Linux 侧全部（主线内核/BSP/桌面/安装助手/独立分区）、macOS/UniXNU 侧（消费方姿态）、平台预处理（piano/SM8750 定制）均不合并、不做；其余参照项暂搁。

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
- [从装 Windows 到进桌面：全流程与踩坑复现（2027-01-02）](docs/windows-install-desktop-20270102.md) — 分区/写卷/ESP+BCD/Setup 状态机/oc.cmd/驱动注入，含所有踩过的坑与代码
- [适配总计划](docs/MASTER-PLAN-2026-12-21.md)
- [合体 boot/多系统菜单方案](docs/combined-boot-menu-plan.md)
- [硬件摘要](docs/hardware-baseline.md)
- 被取代文档在 [docs/archive/](docs/archive/)（仅作历史索引）

## 许可证与第三方成分

- 本仓库：**BSD-2-Clause-Patent**（见 `LICENSE`）。
- `uefi/`：基于 Project Mu / Mu-Silicium（**BSD-2-Clause**，上游 `Project-Silicium/Mu-Silicium`，钉 commit `cfb93724`），衍生部分同样以 BSD-2-Clause-Patent 发布。
- `BigfootACA/simple-init`（**GPL-3.0**）：菜单线历史参照（集成路线 2026-12-23 用户裁定撤销）；`build-simpleinit.yml` 闲置保留作崩溃取证（#82），其构建物二进制不随本仓库分发。
- `tools/ref/lanai_*`：WOA-Project Lanai 公开调试资料（出处见 `tools/ref/README.md`）。
- rm9（`0Re0-8192/rm9-windows-arm64`）参考件因上游仓库无许可证文件、再分发授权不明，**未随本仓库分发**（本地工作区 `工具/ref/` 留存仅供研究）。
- `vendor/boot/` 原厂基线与 `acpi/ref/` 参考 AML 为第三方专有件，公开处置待裁定（见 `docs/PROJECT-STATE.md` §4）。

## 免责声明

本项目仅用于技术研究与兼容性探索。刷写、分区调整和驱动安装存在变砖、数据丢失和保修影响风险；任何 Release 资产均应在明确设备型号、分区布局和救砖方案后使用。
