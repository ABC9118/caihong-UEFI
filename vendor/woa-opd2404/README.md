# vendor/woa-opd2404 — ycccx 驱动 vendor 文件（驱动测试分支专用）

来源仓库: https://github.com/ycccx/oneplus-pad-pro-woa
vendor 版本锚点: `18d94fc1b2042dfd953cf54240da4e9ccffaad0a`（main，2026-12-31）
用途: OPD2404（SM8650 / OnePlus Pad Pro）WoA 驱动测试床。上游仍在适配其它硬件的驱动，本目录随上游增量重新 vendor。
目录内文件均为上游逐字拷贝（唯一例外 = 本 README）；上游总说明见 `UPSTREAM-README.md`。

## 内容

| 路径 | 说明 | 构建方式 |
|---|---|---|
| `patches/gpu/0001-0011` | TB710 GPU 内核驱动补丁（目标仓库 deinthoedoka/TB710FU-WOA 的 `drivers/tb710gpu/src/`，基线 `8fa14c359f61d23d89373e99fcbf7c0a1309e008`） | CI：`build-woa-drivers.yml` 克隆目标仓库后 `git am` 全部补丁再编 `Adreno750.sys`（2027-01-01 本地复核 11 个补丁在固定基线上零冲突） |
| `patches/uefi/0001` | caihong-UEFI 高段内存恢复参考补丁（`MemoryMapLib.c` `OS_HighMem_*` → `Conv`） | 已由本仓 `codex/woa-highmem-fix` 等价实现，此处仅作出处留档 |
| `tools/wcn7850_pcie_loader/` | WCN7850 Wi-Fi PCIe0 上电 + ACPI 安装 + 链式引导 UEFI 应用源码与 SSDT | CI：`build-woa-wifi.yml` 产出 `PcieWifiLoader.efi` + `WCN7850.aml` |
| `tools/gpu_probes/` | GPU 能力自研验证程序源码（D3D11 呈现/绘制、Vulkan、OpenGL、刷新率） | 不在 CI；需 clang + WDK `um` 头与导入库，编译要点见其中 README（子系统版本必须 `6.02`） |
| `docs/FINDINGS.md`、`docs/WIFI-WCN7850.md`、`docs/BLUETOOTH-WCN7850.md`、`docs/VIDEO-IRIS-SM8650.md`、`docs/AUDIO-SM8650.md` | 上游实测记录（内存图/WHEA、GPU 补丁根因、Wi-Fi / 蓝牙 bring-up、Iris 视频编解码、音频可行性） | 文档 |

## 要点

- GPU 补丁 0001-0004 为 OPD2404 面板/DFPS/背光（ktz8866）参数，0011 为 DFPS 刷新率切换修复（7 档 30–144 Hz 双向切换），0005-0010 为通用修复；产物 `Adreno750.sys` 需测试签名安装，且依赖高段内存图固件（本仓 `4ad6e40e6c` 起的 highmem 默认）才能稳定运行。
- `PcieWifiLoader.efi` 为 OPD2404 专属参数（TLMM pin tile `0x0F100000`、GPIO/PHY/电源轨表取自本机 DT）；移植其它机型须替换参数并核对 TLMM tile 基址，详见其 README 的踩坑记录。
- Windows 侧驱动（`tb710wcn` 中断桥、打补丁的 `qcwlanhmt8380`）为第三方/高通专有文件，不在本仓库；获取路径与安装脚本见 `tools/wcn7850_pcie_loader/README.md` 与 `windows/install_and_verify.ps1`。
- 蓝牙 / 视频 / 音频：上游只有文档与结论（`tb710bt` 过滤驱动源码、`QcomIris.sys`/`WinQcomIrisMft.dll` 二进制、`vpu33_4v.mbn` 均不随上游发布），本仓只 vendor 文档，不含这些二进制。
- 许可以目录区分：根 `LICENSE`（MIT，原创工具/脚本/文档）、`patches/gpu/LICENSE`（AGPL-3.0-only，派生自 TB710FU-WOA）、`patches/uefi/LICENSE`（BSD-2-Clause-Patent）、`tools/wcn7850_pcie_loader/efi_min.h`（BSD-2-Clause-Patent，EDK2 头衍生）。再分发时保留这些文件。
- 本目录文件为上游逐字拷贝，请勿本地修改；改动先回上游，再重新 vendor 并更新锚点。

## 致谢

- ycccx（oneplus-pad-pro-woa）：GPU 补丁、PCIe Wi-Fi loader、SSDT、gpu_probes、实测文档
- deinthoedoka/TB710FU-WOA：TB710 GPU / tb710wcn 驱动源码树（补丁目标仓库）
- WOA-Project/Qualcomm-Reference-Drivers：qcwlanhmt8380 原始 cab
