# vendor/woa-opd2404 — ycccx 驱动 vendor 文件（驱动测试分支专用）

来源仓库: https://github.com/ycccx/oneplus-pad-pro-woa
vendor 版本锚点: `a6610308a2e87711b3525ebc6bcf9d39a2181a38`（main，2026-12-31）
用途: OPD2404（SM8650 / OnePlus Pad Pro）WoA 驱动测试床。上游仍在适配其它硬件的驱动，本目录随上游增量重新 vendor。

## 内容

| 路径 | 说明 | 构建方式 |
|---|---|---|
| `patches/gpu/0001-0010` | TB710 GPU 内核驱动补丁（目标仓库 deinthoedoka/TB710FU-WOA 的 `drivers/tb710gpu/src/`） | Windows + WDK：克隆目标仓库后 `git am` 十个补丁；不进 CI |
| `tools/wcn7850_pcie_loader/` | WCN7850 Wi-Fi PCIe0 上电 + ACPI 安装 + 链式引导 UEFI 应用源码与 SSDT | CI：`build-woa-wifi.yml` 产出 `PcieWifiLoader.efi` + `WCN7850.aml` |
| `docs/FINDINGS.md`、`docs/WIFI-WCN7850.md` | 上游实测记录（内存图/WHEA、Wi-Fi bring-up 过程与结果） | 文档 |

## 要点

- GPU 补丁 0001-0004 为 OPD2404 面板/DFPS/背光参数（ktz8866），0005-0010 为通用修复；产物 `tb710gpu.sys` 需测试签名安装，且依赖高段内存图固件（`codex/woa-highmem-fix` 的 PIL_Reserved 收缩）才能稳定运行。
- `PcieWifiLoader.efi` 为 OPD2404 专属参数（TLMM pin tile `0x0F100000`、GPIO/PHY/电源轨表取自本机 DT）；移植其它机型须替换参数并核对 TLMM tile 基址，详见其 README 的踩坑记录。
- Windows 侧驱动（`tb710wcn` 中断桥、打补丁的 `qcwlanhmt8380`）为第三方/高通专有文件，不在本仓库；获取路径与安装脚本见 `tools/wcn7850_pcie_loader/README.md` 与 `windows/install_and_verify.ps1`。
- 本目录文件为上游逐字拷贝，请勿本地修改；改动先回上游，再重新 vendor 并更新锚点。

## 致谢

- ycccx（oneplus-pad-pro-woa）：GPU 补丁、PCIe Wi-Fi loader、SSDT、实测文档
- deinthoedoka/TB710FU-WOA：TB710 GPU / tb710wcn 驱动源码树（补丁目标仓库）
- WOA-Project/Qualcomm-Reference-Drivers：qcwlanhmt8380 原始 cab
