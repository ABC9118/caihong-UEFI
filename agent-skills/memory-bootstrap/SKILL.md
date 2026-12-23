---
name: qwenwork-extension-986c5-memory-bootstrap-986c52a-1288ed5c73
description: 一次性迁移：把某个项目的全部记忆与文档整理成 memory-rules 定义的标准结构。首次对齐、仓库大改或接手旧项目时使用。全量盘点、建结构、批量归档；完成后回到 tidy-up 做稳态维护。
version: 1.0.0
---

# 迁移对齐（记忆 + 项目文档 → 标准结构）

前提：目标结构与写入纪律以 memory-rules skill 为准，本 skill 只管"怎么搬过去"。

## 阶段一：全量盘点（只读）
1. 记忆：MEMORY.md / USER.md / memory/*.md 通读，逐条记判定四项（错层/时效/重复冲突/敏感）。
2. 文档：git 仓库内全部 md（含子目录、README）——
   - 最后更新时间用 git log 取，不信文件系统 mtime（clone/切分支会刷新）；
   - stale 信号：文档长期未动但其描述的代码文件近期有改动 → 高置信过期候选。
3. git 现状核实：工作区干净、待整理提交已在远端（origin 比对）。不满足 → 先备份到输出目录再本地整理。
4. 结构现状：恢复层（PROJECT-STATE.md 或等价进度约定）是否存在；docs/ 实际分类与目标结构差距。

## 阶段二：迁移设计（出蓝图，等确认）
5. 落位表：每条记忆的去处（项目文档 / daily / MEMORY / 删除）。
6. 指针化：记忆中的仓库文档内容副本 → 替换为指针（远端 URL/路径/分支/哪个文档管什么 + 核对日期）。
7. 文档归位：按 Diátaxis 四象限（教程/操作指南/参考/解释）盘点分类；混合页标拆分、
   重复标合并；归档目录只建实际用得到的，禁止空目录套壳。
8. 进度载体：已有进度类文件收编为恢复层，不新开记忆条目承载状态。
9. 蓝图 = 完整「现状 → 去处」映射表 + 执行批次划分（每批一个可 revert 单元：
   记忆一批、文档一批，文档各自单独 git 提交）。用户确认蓝图才进阶段三。

## 阶段三：执行（按批次，不新增范围）
10. 记忆批：memory 工具落地；敏感值只脱敏不搬运。
11. 文档批：在 chore/memory-bootstrap-YYYYMMDD 分支执行，gh 开 PR 供评审；
    用户不要 PR 时降级为单提交 + 汇报。删除一律 host_safe_delete。
12. 报告落盘 docs/archive/bootstrap-report-YYYYMMDD.md（或 PR 描述），作为下次整理基线。

## 边界与 Pitfalls
- 只整理用户自己的仓库；vendor/、node_modules/、生成物跳过。
- submodule / linked worktree（如 x86 内核仓结构）先确认工作树归属再动 git。
- 仓库自带 AGENTS.md/CONTRIBUTING 的文档约定优先于本 skill 默认。
- 蓝图未确认不得批量执行；某批失败即停，不带病进下一批。
- 迁移是一次性动作：跑完后的日常维护走 tidy-up，不用本 skill。

## Verification
- 记忆：容量前后对比；状态类残留为 0；仓库内容副本为 0（只剩指针）；每条带核对日期。
- 文档：PR/提交 diff 可整体 revert；索引/README 与文件清单一致；
  抽查 2-3 个被拆分/合并页面的链接可达。
- 蓝图完成度：映射表逐项勾对，无跳项。
