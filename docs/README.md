# caihong-woa docs 索引

> 2026-12-23 memory-bootstrap 建索引（Diátaxis 四象限归类）。**进度与前沿一律以 `PROJECT-STATE.md` §0/§4.3 为准**；总计划与边界见 `MASTER-PLAN-2026-12-21.md`。

## 恢复层与总计划

- `PROJECT-STATE.md` — 进度交接/恢复层（每次汇报前更新；环境约束、项目铁律、踩坑 §6、变更日志 §7）
- `MASTER-PLAN-2026-12-21.md` — 总计划（目标/边界/优先级；顶部附 2026-12-23 状态注记）
- `combined-boot-menu-plan.md` — 多系统菜单/合体 boot 实施方案（mojito 式，M0–M3 里程碑）
- `菜单蓝图-2026-12-23.md` — 菜单线蓝图（目标=SunUEFI 架构；三仓对照+缺口 G1–G8+参考仓 URL §2.6；**SimpleInit 撤销→Mu 原生 BDS BootManagerMenu**；R0 关闭；R0–R5，2026-12-23）
- `caihong-单菜单定案.md` — 单菜单定案记录（2026-12-22 定案；2026-12-23 增补 §8.2 语义与裁定 + 晚 SimpleInit 撤销/BDS 路线裁定，tools/menu 真源设计依据）
- `forensics-2026-12-24-live.md` — 2026-12-24 adb 活体只读取证批（SimpleInit R0 机制闭合 + 部署合体 boot_b 布局字节级破译 + G4/G5 ACPI/FvNameGuid 闭合 + stock BDS/ESP/BCD 活体事实；脱敏，原始件在工作区未脱敏/）
- `r1-bds-bootoption-eval.md` — R1 评估：Mu BDS 启动选项枚举与条目注册机制（2026-12-24 闭合；BmEnumerate 语义/RefreshAll 调和/平台钩子/注册先例/BDS 挂点全图；源件 pin 与用途见 info `evidence/84`）
- `r3-bds-bootmanager-impl.md` — R3 落码记录（批 #102，2026-12-24：Mu 原生 BDS BootManagerMenu 启用=平台库 fork+RefreshAllBootOptions 钩子+CaiHongSetDefault 动作薄应用（CHSB 请求页双槽写）+CaiHongSpmiKeys R3 输入集成（KeypadDevicePath 改绑+STIEx+ConIn 事件信令）+PCD 审计集显式化；用户拍板 8 项；设计稿在工作区 UEFI/）
- `handoff-2026-12-24-pause.md` — 暂停交接备忘（2026-12-24；零上下文恢复包：git 快照/已闭合战线/R3 设计输入与拍板点/判据②解锁/环境陷阱/恢复第一步；恢复点=R3 设计）

## 操作指南（how-to）

- `ci.md` — CI 清单与政策（workflow 触发/产物/依赖链/保留期约定）
- `stage1d-flash-package-prep.md` — 刷写包准备/EDL 门控（阶段 1D）
- `stage2-prep.md` — 阶段 2 准备（ACPI 嵌入接线 iter3.20–3.22 裁决）
- `stage2b-acpi-batch1.md` — ACPI 批 1（MADT/FADT/GTDT staged + 补丁脚本 + 审计工具）
- `stage2-readonly-backup-plan.md` — 只读备份计划
- `stage3-install-boot-plan.md` — Windows 安装/首启（刷写授权门）
- `stage3-image-pipeline-blueprint.md` — Windows 镜像流水线蓝图（v1 定案 + **v2 刻录模型 §13–§17**：windows_total_gb 输入/从 userdata 收缩刻录 esp+windows/gptwrite 修补器/双刷入脚本契约/5 产物/release 手动编排）
- `windows-install-guide.md` — Windows 镜像安装指南（**v0.2，2026-12-24**：v2 刻录模型；警告 14 条红线/分区 GB 数学/ GitHub Actions 用法（build+release dispatch、ISO 24h 直链官方页获取法）/ISO 自定义/boot 镜像上传位置/产物 5 件/安卓两阶段+Windows fastboot 双方案/过渡启动 BCD 重定向/验证门/回滚表/v2 边界）
- `uefi-windows-deploy-guide.md` — flash-app Windows 部署路径的 UEFI 侧修改指导（2027-01-01：efivars 运行时结论 / ESP 枚举 / UKI 回落冲突 / 可选 Windows 文件条目）
- `pe-boot-transition-runbook.md` — Windows 默认启动切 WinPE 的完整操作手册（2026-12-28：ESP/BCD/WIM 备份、ARM64 启动卷与多卷陷阱、默认项切换、PE 条目 `0x25000031` 内存残留清理、`fastboot boot` 诊断启动、PE/驱动/触摸三级验收、故障判读与回滚）
- `woa-driver-test-sequence.md` — WoA 驱动测试顺序（2027-01-01：PE 测 USB → 触摸 → ycccx 驱动补丁（Wi-Fi/GPU）→ 完整 Windows 11 → 重测驱动；每阶段入口、判据、证据、回滚，含节点冲突与 UMD 前提）
- `win-drivers-injection.md` — Windows 驱动无输入注入方案（2027-01-02：`install-drivers.ps1 -Auto` + SetupComplete/RunOnce/SYSTEM 计划任务 + manifest 驱动的 `inject-drivers.ps1`、验证/重试/幂等/结果 JSON）
- `touch-rapid-tap-investigation.md` — 触摸快速连点丢点排查（2027-01-01：v1.4.0.29→1.4.0.37 逐版真机数据；结论=驱动旧帧过滤与门控盲区已修，剩余为固件 INT 空帧，驱动侧杠杆已试尽）
- `winimg-R6-bake-netfix-2026-12-25.md` — winimg 首启进桌面净解 bake 规范（2026-12-25 实机验证达成桌面；R6 姿势=state7/flag3 跳 specialize+Setup\CmdLine→oc.cmd+活体激活 Administrator+Winlogon 自动登录+unattend 兜底+ESP boot.wim hold；§3 配方/§4 验证门/§8 CI 集成检查单；**脱敏版，原始含 GUID/序列号件在工作区根与 flash 取证区**）
- `stage3-peripheral-bringup-plan.md` — 外设 bring-up 路线
- `stage3-uefi-options.md` — UEFI 路线选项
- `stage3-windows-plan.md` — Windows 侧计划（参考地图/ACPI 批 2/批 3）
- `stage3-usb-touch-input-porting.md` — USB/触摸/无输入操作模型（rm9 移植清单）
- `stage4-driver-porting-acpi.md` — 阶段 4 驱动/ACPI 移植
- `stage4-gpu-bringup-prep.md` — GPU bring-up 准备
- `input-device-analysis.md` — 输入设备四路线评估（2026-12-23 收编；含实施路线图）
- `gpu-multisystem-plan.md` — GPU 与多系统一体化（2026-12-23 收编；优先级重排 + 近阶段目标）
- 子目录 README：`../scripts/stage3-esp-bootstrap/README.md`、`../scripts/stage3-drivers/README.md`、`../scripts/tools/storage-guard/README.md`、`../tools/menu/README.md`

## 参考（reference）

- `hardware-baseline.md` — 硬件基线（活体修正后）
- `stage1a-sm8650-hardware-inventory.md` — 阶段 1A 硬件清单（PMIC/面板/触摸/BT/音频/pogo…）
- `stage1c-real-device-evidence.md` — 1C 真机证据（活体轮 1 + iter 裁决）
- `stage1c-cross-repo-audit.md` — 跨仓库对照审计（vayu/giulia/rm9/shawude/erhai…）
- `stage3-caihong-device-facts.md` — 设备事实速查
- `stage3-dailyuse-hardware-matrix.md` — 日用硬件矩阵
- `acpi-resource-map.md` / `acpi-resource-map-auto.md` — ACPI 资源映射（策展版 / 自动生成版）
- `acpi-stage-1b-candidates.md` — 阶段 1B 候选字段表
- `upstream-source-audit.md` — 公开源码审计（OnePlusOSS/Osilvfe/Axiang/yake…）
- `verification-matrix.md` — 验证矩阵（A–G 组闭合状态）
- `lenovo-tb710fu-package-analysis.md` — 联想小新 TB710FU 驱动包全量分析
- `fdt/facts-run45.md` — run45 FDT 事实（+ `fdtfacts.js` 解析器）
- `device-adb-20261220/`、`device-adb-20261221/`、`device-fastboot-getvar-20261220.txt` — 设备侧采集快照
- `winimg-R1-R6-full-arc-archive-2026-12-25.md` — 合并镜像→Windows 桌面全程事实留档（2026-12-25；boot#1–#5 轮次+R1–R6 推送取证+UEFI 非回归环对照+死路清单+工件清单与 md5 锚点+未尽事项；**脱敏版，原始件在工作区根与 flash 取证区**）

## 解释（explanation）

- `boot-routes-comparison.md` — 原生 UEFI vs Gunyah guest 双路线对比
- `gunyah-route-evidence.md` / `gunyah-g3-static-analysis.md` — Gunyah 路线证据 / G3 静态对照
- `stage3-driver-sourcing-write-assessment.md` — 驱动来源与可写性评估

## 归档（`archive/`，被取代仅作历史索引）

- `archive/roadmap.md` — 旧路线图（被 MASTER-PLAN 取代）
- `archive/uefi-acpi-plan.md` — 阶段 1 初版方案（被 stage2b/iter3.20+ 取代）
- `archive/stage1c-uefi-diagnostic-plan.md` — 1C 诊断草案（已执行完毕）
- `archive/bootstrap-report-20261223.md` — memory-bootstrap 整理报告（本次）
