# tools/ref — 第三方参考件（仅参考，不构建）

2026-12-23 memory-bootstrap 自本地工作区（info 仓 gitignore 的 `tools/ref/`）收编（蓝图 Q9）。**仅作方法参考**；偏移/寄存器值按本机实测核对（严禁照搬纪律见 `docs/PROJECT-STATE.md` §2.6）。

## 来源与许可证（⚠ 公开发布前必须评估，关联 PROJECT-STATE §4.7 LICENSE 待办）

- `MuChain.c`、`usbreplay_part.c`、`usbreplay_tables.inc`、`hidinstall.ps1`、`rm9hid_build.bat`：rm9-windows-arm64（`0Re0-8192`）参考实现（设备模式 USB link、SPMI 按键、HID 安装）。rm9 仓库许可证待核（疑似 GPL 系列）→ **caihong-woa 公开发布前必须确认许可证兼容性**。
- `boot-flow.md`：rm9 启动流程文档（公开仓库文档）。
- `lanai_RawPLATIDs.md`、`lanai_NTDBG.md`：WOA-Project Lanai（SM8650）公开调试资料。
- `lenovo-uefi/mu-p1-win11.bin`（联想 TB710FU 私有 FV，4 MiB）：**已于 2026-12-23 移除**——第三方专有固件不随公开仓库分发；需要时自 git 历史 `fd3dff3` 取回。配套一次性分析 job `fv-analyze` 同步移除，分析结论见 `docs/lenovo-tb710fu-package-analysis.md`。

## 用途对照

- MuChain/usbreplay：`docs/stage3-usb-touch-input-porting.md` §A/§B 引用（ESP run.cmd 控制面、设备模式 link、PHY 序列）。
- hidinstall/rm9hid：rm9 HID 安装参考（`scripts/stage3-drivers/` 移植链）。
- lanai_*：SM8650 平台调试参考（RawPLAT ID、NTDBG）。

## 未收编（留在 info 仓工作区本地，gitignore）

设备派生件（`caihong.dtb`、`dtb/`、`dsdt/`，含序列号风险）与采集脚本（`dev_*.sh`、`dt_probe*.sh`、`extract_ssdt.py`、`fdt2dts.ps1`）留在 caihong-woa-info 工作区本地 `tools/ref/`，不入库。
