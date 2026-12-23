# agent-skills — vendored QwenWork skills（agent 协作工具链）

2026-12-23 用户裁定入库。三个 skill 是 QwenWork 宿主内置 skill 的**逐字节副本**（frontmatter 中的 harness 注册名保持原样）。

## 为什么放在仓库里

这三个 skill **不会随任何 harness 默认安装**。接手续开发本项目的 agent（用户可能切换不同 harness/智能体）必须先安装它们，本仓的记忆与整理纪律才能成立。**未安装 = 必须安装**。

## 清单与用途

| skill | 版本 | 用途 | 强制？ |
|---|---|---|---|
| `memory-rules` | 2.1.0 | 记忆写入纪律与分层落位（状态→项目文档、临时→daily、稳定→MEMORY；仓库事实只存指针；容量红线；每条带核对日期；密钥永不入记忆） | **强制——本仓记忆规范，写任何记忆前必读** |
| `memory-bootstrap` | 1.0.0 | 一次性迁移：首次对齐或仓库大改后，把记忆与文档整理成 memory-rules 定义的标准结构（出蓝图→用户确认→分批执行） | 首次接手或仓库大改后必须运行一次 |
| `tidy-up` | 3.0.0 | 稳态维护：记忆占用 ≥85% 或周期巡检；两段式（审计报告→用户确认→小批执行），结构问题转 memory-bootstrap | 日常维护 |

## 安装法（harness 通用）

1. 把本目录对应子目录（`memory-rules/`、`memory-bootstrap/`、`tidy-up/`，各含一个 `SKILL.md`）**整体复制**到所用 harness 的 skills 目录（QwenWork：个人 skills 目录，`{name}/SKILL.md` 结构）。
2. 按 harness 的方式加载调用（QwenWork：skill 工具按名加载）。
3. 安装验证：能加载 `memory-rules` 并按其「落层判定」写一条记忆试验。

## harness 差异提示

- 副本写作时面向 QwenWork 宿主（引用 `host_safe_delete`、`qw-builtin_memory` 等宿主工具名）。在其他 harness 接续时用等价物替换（回收站删除替代 `rm`；自有记忆工具替代 memory 工具）——**纪律本身不变**。
- tidy-up 源目录里的 `.SKILL.md.bak`（宿主噪音）未收录。
- 三 skill 互相引用（tidy-up/memory-bootstrap 以 memory-rules 为前提），安装时三个都要装。

## 出处与再分发声明

- 三个 `SKILL.md` 为 QwenWork 宿主内置 skill 的逐字节副本（2026-12-23 vendored），原文版权归属 QwenWork 项目；本目录副本仅作本仓库 agent 协作规范载体随仓库分发。
- 副本不含任何密钥/token/设备标识（vendoring 前已逐文件核对）。
- 若 harness 官方要求撤下，通知即移除（不影响仓库其余内容）。
