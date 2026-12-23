# AGENTS.md — caihong-woa agent 接手指南

> 本文件给接续开发的 AI agent（不限 harness），人类合作者也可读。
> 2026-12-23 建立。用户可能切换不同智能体接续本项目——**接手第一件事就是读本文件**。

## 0. 必须安装的三个 skill（未安装 = 必须先安装）

本仓 `agent-skills/` 内置三个 QwenWork skill 的逐字节副本（出处、安装法与再分发声明见 `agent-skills/README.md`）。**它们不会随任何 harness 默认安装**；若你的 harness 未安装以下三个，必须先安装（整目录复制到 harness skills 目录）再开展工作：

1. **`memory-rules` — 本仓记忆规范（强制）**：写任何记忆前必读。落层判定（任务状态→项目文档、临时决策→daily、稳定口径→MEMORY/USER）；仓库事实只存指针（正文事实以仓库文档为唯一事实源）；容量红线（MEMORY.md >85% 先合并）；每条带「核对日期」；密钥/token 永不入记忆。
2. **`memory-bootstrap`** — 一次性迁移：首次对齐或仓库大改后，把记忆与文档整理成 memory-rules 标准结构（出蓝图→用户确认→分批执行）。
3. **`tidy-up`** — 稳态维护：记忆 ≥85% 或周期巡检；两段式（审计报告→用户确认→小批执行）；结构问题转 memory-bootstrap。

## 1. 仓库定位与安全边界

- 一加平板 Pro（代号 `caihong`，SM8650 / Pineapple）Windows on ARM 适配；当前阶段 3 进行中，**未到可日用 Release**。
- 公开仓库。**禁止**把私有证据（设备序列号、GPT GUID、未脱敏采集原文）拖进本仓——它们在私有仓 caihong-info（GitHub：`ABC9118/caihong-info`；证据链 01→81）与工作区分类目录。
- 安全原则（README 有详版）：不修改安卓分区、不刷写 boot/vendor_boot/dtbo/uefi/vbmeta；不压缩 userdata、不新建 Windows 分区（须用户明确授权+评审+备份）；不无人值守真机测试；**一切构建走 GitHub Actions**（政策见 `docs/ci.md`），禁止本地/VM 构建；Actions 内只用 Ubuntu 官方源。

## 2. 如何阅读本仓库

1. 先读 `docs/PROJECT-STATE.md` §0（HEAD/CI/阶段快照）与 §4.3（当前前沿）——进度交接层。
2. `docs/README.md`（Diátaxis 索引）按主题找文档；`docs/ci.md` 看 6 个 workflow 的触发/产物/依赖与政策。
3. 证据事实源在私有仓 caihong-info 的 `evidence/` 编号链（只追加不重排）；本仓 docs 引用均带 `evidence/NN-` 前缀。
4. 设备基线：`docs/hardware-baseline.md` + info 仓 `DEVICE-BASELINE.md`。

## 3. 如何编辑本仓库

- **拍板门控**：推送/整理/搬移/批量执行须用户明示「推送」「执行」后才做，否则只留本地。
- 提交纪律：commit 后验证退出码再 push；subject 单行无内嵌双引号（或拆分多个 `-m`）；每批单提交、可整体 revert。
- 进度同步：批次结果先更新 `docs/PROJECT-STATE.md` §7（编号递增），随该批提交。
- 文档政策：Diátaxis 分类入 `docs/README.md` 索引；被取代文档移 `docs/archive/` 并加横幅+全链改链；**历史条目（含旧绝对路径）按日志忠实原则不改写**，新布局用对照表说明。
- 链接验收：相对链接改完必扫，旧路径 0 命中才算完。

## 4. 记忆如何使用（memory-rules 为规范）

- 落层：任务进度/待办/卡点 → `docs/PROJECT-STATE.md`（项目文档层）；会话临时决策/新坑 → daily；稳定口径/偏好/踩坑定案 → MEMORY/USER。
- 仓库事实只存指针：正文事实以仓库文档为唯一事实源，记忆只存「哪个文档管什么 + 路径/分支 + 核对日期」。
- 容量红线：MEMORY.md >85% 或 ~200 行先合并再新增；每条带「核对日期： YYYY-MM-DD」。
- 密钥/token/密码永不写入任何记忆层或仓库文件。

## 5. 工作区布局（2026-12-23 重组后）

工作区根（本地 Windows 工作区，示例 `C:\Users\<you>\caihong-woa-readonly`）= 纯工作区（非 git 仓），地图与旧→新路径对照见根 `README.md`：

- `仓库/caihong-woa` = 本仓（GitHub：`ABC9118/caihong-UEFI`；本地标签沿用旧名）；`仓库/caihong-woa-info` = 私有证据仓（GitHub：`ABC9118/caihong-info`，本地标签沿用旧名）。
- `未脱敏/ 回滚/ 厂商/ 镜像/ 工具/` = 工作区根分类目录（仓外、本地独有，严禁入库）。
- 历史文档中的旧绝对路径 = 重组前布局快照（忠实不改），对照表在工作区根 README.md。

## 6. 交接清单（接手时按序）

1. 读本文件 → 2. 确认/安装 §0 三个 skill → 3. 读 `docs/PROJECT-STATE.md` §0/§4.3 与 §7 最近批次 → 4. 读 `docs/README.md` 索引 → 5. 核实两仓 git 状态与远端一致 → 6. 向用户汇报当前前沿与待裁定事项。
