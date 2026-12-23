# tools/ref — 第三方参考件（仅参考，不构建）

2026-12-23 memory-bootstrap 自本地工作区收编（蓝图 Q9）；2026-12-23 公开化审计后 rm9 系 6 件移出（见下）。**仅作方法参考**；偏移/寄存器值按本机实测核对（严禁照搬纪律见 `docs/PROJECT-STATE.md` §2.6）。

## 来源与许可证

- `lanai_RawPLATIDs.md`、`lanai_NTDBG.md`：WOA-Project Lanai（SM8650）公开调试资料。

## 已移出（2026-12-23 公开化审计）

- rm9（`0Re0-8192/rm9-windows-arm64`）系 6 件：`MuChain.c`、`usbreplay_part.c`、`usbreplay_tables.inc`、`hidinstall.ps1`、`rm9hid_build.bat`、`boot-flow.md`。**移出原因：rm9 上游仓库无 LICENSE 文件（GitHub license 检测为空 = 保留所有权利），再分发授权不明，不随公开仓分发。** 本地副本留存于工作区 `工具/ref/`（仓外，本地独有，仅供研究）。我们对 rm9 方法学的引用（文档中的上游路径/仓库链接）不受影响。
- `lenovo-uefi/mu-p1-win11.bin`（联想 TB710FU 私有 FV，4 MiB）：更早批次（W1）已移除——第三方专有固件不随公开仓库分发；自 git 历史 `fd3dff3` 可恢复。

## 用途对照

- lanai_*：SM8650 平台调试参考（RawPLAT ID、NTDBG）。
- （rm9 系用途——MuChain/usbreplay：ESP run.cmd 控制面、设备模式 USB link、PHY 序列；hidinstall/rm9hid：HID 安装参考——现仅在工作区本地副本上查阅，文档引用一律指向 rm9 上游仓库路径。）

## 未收编（留在工作区 `工具/ref/`，仓外本地独有，严禁入库）

设备派生件（`caihong.dtb`、`dtb/`、`dsdt/`，含序列号风险）与采集脚本（`dev_*.sh`、`dt_probe*.sh`、`extract_ssdt.py`、`fdt2dts.ps1`）留在工作区 `工具/ref/`（仓外，本地独有），不入库。
