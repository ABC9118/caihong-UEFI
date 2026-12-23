# memory-bootstrap 整理报告（2026-12-23）

> 范围：`caihong-woa`（`release-repo/`）、`caihong-woa-info`（仓根 `caihong-woa-readonly/`）、本地工作区。`caihong-uefi` 按用户指示排除（不动、不审计）。
> 方法：memory-bootstrap skill 三阶段（全量盘点 → 蓝图确认 → 分批执行）。蓝图经用户逐项确认（Q1–Q12 全批）；用户口头补充：MEMORY GitHub 网络口径 = **优先代理**；执行 + 推送已授权（「执行，可推GitHub」）。
> 基线：下次整理走 tidy-up（稳态维护），不再用本 skill。

## 1. 盘点结论（阶段一）

- **仓库映射**：仓根 = `caihong-woa-info` clone（origin main）；`release-repo/` = `caihong-woa`；`GitHub仓库克隆/` = gitignore 草稿区（非独立仓库）；`caihong-uefi/` = 嵌套公开仓 clone（排除）。
- **推送态**：`caihong-woa` 本地 main = origin/main = `ee7ef6b`（fetch 核实）；`caihong-woa-info` 本地 main = origin/main = `5b7a05b`（本壳 GCM 凭据失效，fetch/push 被拒，按本地引用 + §0 文档记录执行）。
- **恢复层**：`release-repo/docs/PROJECT-STATE.md` 存在（376 行，记录至 12-22 晚 #68）。
- **过期/stale**：PROJECT-STATE §0 表（HEAD/CI）、§4.3 前沿、§1.2 `gitw.sh`「未入库」（实际已跟踪）、§35 乱码块 + 编号缺陷（35 撞号、缺 40）；MASTER-PLAN 顶部 HEAD 引用；根 README 状态行；roadmap / uefi-acpi-plan / stage1c-uefi-diagnostic-plan 被取代。
- **重复冲突**：MEMORY 与仓库 §6/§7 大面积重复（已指针化）；MEMORY「MADT 带 GICR 必早死」措辞 vs 仓库 #52–54 精确定案（按仓库口径指针化）；MEMORY「先直连后代理」vs §1.1（用户裁定：优先代理，两处已同步）；草稿区 6 文件与仓库版逐字节相同、2 篇 unique 新分析仅存于 gitignore 草稿区（丢失风险，已收编）。
- **敏感**：info 仓 `scripts/parse_device_tree.py` 仍直通 bootargs（私有库 CSV 泄漏 = §4.1 安全债，不在本批）；`fdt-20261220/live.fdt` 与 `sda-gpt-backup-20261220/` 含序列号/GPT GUID（已 gitignore，严禁入库）；batch1 证据脱敏扫描通过（无 serial/bootargs，"serial" 命中均为 `msm_geni_serial` 驱动名噪声）；公开仓 caihong-uefi 未审计（按用户指示排除）。

## 2. 执行记录（阶段三）

- **Batch M（记忆批，memory 工具）**：MEMORY.md 10233→8589B（99.9%→83.9%）；USER.md 4085→3719B（11 条纪律全保留、逐条带核对日期）；仓库事实条目全文指针化（Mu/EDK2 铁律、ACPI 四坑、存储定案、MMIO 双证、构建通病、1C 纪律 → release-repo 文档指针）；新增「仓库指针」块与「工具教训」条目；5 份 daily 不动。
- **Batch D2（info 仓）**：证据 77–81 拍平入库（b1–b4 + 固件日志 c8fd0ed）+ 采集脚本 `scripts/collect-20261221-b1..b4.sh`；README 证据索引 + 本地仅存目录政策；DEVICE-BASELINE 指针注；.gitignore 本地仅存目录扩容 + 乱码注释修复；MANIFEST 全量重算 170 条（全部跟踪文件除自身；修复历史遗留 11 文件未覆盖）+ 自校验 0 不匹配。提交 `ccc3fd9`（本地 main；推送被凭据拒绝，见 §3）。
- **Batch D1（release-repo）**：PROJECT-STATE 全量刷新（§0/§1.1/§1.2/§4.3/§7 回填 #69–#72；§35 乱码块忠实重写 + 重构标注；编号归位 35–40；文内「第 N 条」引用修正 2 处；§6 补 DSC 键控块坑）；MASTER-PLAN 状态注记 + 链接；3 份被取代计划移 `docs/archive/` + 横幅 + 全链改链（build-uefi.yml、根 README、MASTER-PLAN、gunyah-g3、upstream×2、roadmap 自指、uefi-acpi-plan 9 处相对链接）；新建 `docs/README.md` Diátaxis 索引；根 README 状态刷新 + 索引；草稿区 2 篇 12-23 新分析收编（`input-device-analysis.md`、`gpu-multisystem-plan.md`，含收编注 + 内部引用修正 + 被取代处标注）；rm9 参考代码 + 公开 KB 共 8 件收编 `tools/ref/`（许可证出处见该目录 README）；stage4 文档 `GpioInterrupt`→`GpioInt` 宏名修正。
- **Batch W（工作区）**：草稿区 8 个重复/过期文档 + 2 个已收编草稿副本 + 3 个 harness 临时 .c + 空 staging 目录 `evidence/20261221-batch1/`，经 `GitHub仓库克隆/bootstrap-backup-20261223/` 备份后 host_safe_delete（回收站可恢复）。

## 3. 验证（skill Verification）

- **记忆**：容量 MEMORY 99.9%→83.9%、USER 99.8%→90.8%（规则全保留已达保真下限）；状态类残留 0（进度/待办全部归口 PROJECT-STATE）；仓库内容副本 0（只剩一句话摘要 + 指针）；每条带「核对日期: 2026-12-23」。
- **文档**：D1/D2 各自单提交、diff 可整体 revert；`docs/README.md` 索引与文件清单一致；archive 移动后全库扫描陈旧引用 0 处；PROJECT-STATE §0 与 git/CI 一致（CI 行注明不轮询口径）。
- **推送**：`caihong-woa` 已推 main（远端 SHA 核实见 git log）；`caihong-woa-info` 推送被本壳凭据拒绝（`Invalid username or token`），本地 main=`ccc3fd9` 已就绪、远端仍 `5b7a05b`，待重新认证后推送（如实报告，不谎报）。

## 4. 相邻事项（不在本批，单独排期）

- §4.1 `parse_device_tree.py` bootargs 正则脱敏 → 重跑 → 覆盖发布库 CSV（只手改会在下次重跑再泄漏）；如需去历史考虑改写 `4447d76` 后 blob（强推须用户单独同意）。
- §4.2 info 仓 `.gitattributes` 行尾归一（本轮 .gitignore 重写顺带修复了注释乱码；LF/CRLF 漂移根治待做）。
- §4.7 两库 LICENSE（`tools/ref` 收编的 rm9 参考件许可证兼容性评估并入此项）。
- info 仓 GCM/github 凭据重新认证（推送通道恢复）。
- 草稿区 `drivers/` 构建产物、`Mu-*-DEBUG.fd/img` ×12、`.qoder-input-images`（约 300 张照片）等 harness/CI 产物留草稿区原位（gitignore 内），未动。

## 5. 偏差说明

- skill 默认的 chore 分支 + gh PR 路径降级为「单提交直推 main」：本壳 gh 未登录无法开 PR，且用户授权「可推GitHub」；提交均可 revert。
- PROJECT-STATE §35 乱码块按「菜单回滚」节 + combined-boot 计划 + tools/menu README 忠实重写并标注重构；编号归位（35 撞号、缺 40）为编辑性修复，历史决策内容未改。
- MANIFEST 覆盖口径修正：原 151 条遗漏 11 个后提交文件（`.git-cfg-empty`、`gitw.sh`、8 个 dtbo `*.parsed.txt`），按证据库原则「MANIFEST 重算」恢复为全部跟踪文件除自身（170 条）。
