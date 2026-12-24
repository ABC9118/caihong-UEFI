# CI（GitHub Actions）

> 2026-12-23 工作流整理批（W1–W5）建立本页。所有 workflow 位于 `.github/workflows/`。
> 进度与最新 run 状态一律以 `PROJECT-STATE.md` §0/§7 为准。

## 清单

| workflow | 触发 | runner | 产物（artifact） | 保留期 |
|---|---|---|---|---|
| build-uefi | dispatch（target=DEBUG/RELEASE，默认 DEBUG） | ubuntu-24.04 | `Mu-caihong-diagnostic-<sha>-<target>.img/.fd` + sha256 + buildlog | 30d |
| build-combined-boot | dispatch（uefi_run_id / uefi_target / default_system） | ubuntu-24.04 | `caihong-combined-boot-<sha>`（5 变体 img+json+sha256） | 30d |
| build-drivers | dispatch + push（`scripts/stage3-drivers/**`） | windows-latest | `probe-arm64` / `caihongtouch-arm64` / `caihongprobe-arm64` / `caihongkeys-arm64` | 30d |
| build-windows-image | dispatch（ms_url 必填；**windows_total_gb 整数 GB 默认 150（v2 刻录模型：esp 1GB+windows total−1GB，从 userdata 刻录）**；skip_oobe/strict_drivers/zstd/segment 输入；精简配置=仓库固定 `config/tiny11.json`） | ubuntu-24.04（主）+ ubuntu-24.04-arm（sparseflash 原生静态编译子任务；amd64 runner multiarch arm64 源 404 不可用） | `caihong-winimg-segments-<tag>`（sparse+zstd 分段+manifest）/ `caihong-winimg-tools-<tag>`（legacy loose 工具）/ `caihong-winimg-reports-<tag>`（build-manifest+partition-layout+trim/bake 报告）/ **`caihong-winimg-winflash-<tag>`（winflash.zip：flash-windows.ps1+merge.ps1+zstd.exe+adb/fastboot+device-tools）** / **`caihong-winimg-androidflash-<tag>`（androidflash.zip：flash-android.sh+device-tools+adb）**（device-tools=aarch64 静态：sparseflash/gptwrite/mkfs.fat/mkntfs/ntfsfix[+mkfs.f2fs best-effort]） | 30d |
| release-windows-package | dispatch（winimg_run_id 必填；release_tag/prerelease 可选） | ubuntu-24.04 | GitHub Release（assets=winflash.zip+androidflash.zip+segments+侧车+manifest+partition-layout+build-manifest；notes 自动生成） | 长期（Release） |
| build-simpleinit | dispatch（ref，默认钉 `3d66a6e78d51`） | ubuntu-22.04 | `simpleinit-aarch64-<sha>`（SimpleInitMain.efi / KernelFdtDxe.efi + sha256） | 30d |
| build-acpi | dispatch + push（`acpi/asl/**`） | ubuntu-24.04 | `dsdt-caihong`（`DSDT_caihong_candidate_out.aml`） | 30d |
| acpi-check | push main（`acpi/**`）+ PR + dispatch | ubuntu-24.04 | `caihong-acpi-aml-smoke` | 14d |

## 依赖链

- `build-combined-boot` ← `build-uefi`：经 `gh run download` 取最近一次成功的 build-uefi 产物（workflow 需 `actions: read`）；可经 `uefi_run_id` 输入手动指定。
- `build-windows-image` ← `build-drivers`：经 `gh run download` 取最近一次成功 run 的 `caihongkeys-arm64` 产物（驱动 staging；缺失=警告不停，strict_drivers 输入切停）。
- `release-windows-package` ← `build-windows-image`：手动 dispatch 输入 winimg_run_id，经 `gh run download` 取产物打 Release（**不做链式触发**——用户 2026-12-24 裁定本期范围；ci.md 政策 1 不变）。
- build-drivers 产物经用户手动注入 boot.wim/ESP（非自动部署）。
- build-simpleinit 产物按 `tools/menu/README.md` 部署到 ESP。

## 政策（约定）

1. **触发**：廉价验证（acpi-check）path 过滤 + PR 自动；重量构建（UEFI / 合体 boot / 驱动 / SimpleInit / 候选 DSDT）手动 dispatch。跨产物依赖一律 `gh run download` + `actions: read`，不接力触发。
2. **runner 钉版**：ubuntu 系钉 `ubuntu-24.04`（build-simpleinit 例外钉 22.04——上游 simple-init 工具链兼容，文件内有注释，勿升）；Windows 系 `windows-latest`。
3. **依赖安装**：只用 Ubuntu 官方软件源（PROJECT-STATE §2.3），不换镜像；可 apt 获得的工具不从源码编译。**唯一例外（2026-12-24 裁定）**：设备端 aarch64 **静态**工具件（gptwrite/mkfs.fat/mkntfs/ntfsfix[/mkfs.f2fs]）amd64 runner 无法经 apt 安装（multiarch arm64 索引 404，run 51542246781 实证）→ Ubuntu 官方 deb-src 取源码交叉静态编译，类比 sparseflash 既有例外；源码获取仍走官方源。
4. **artifact 命名**：对齐产物文件名（`caihong-<组件>-<arch>`；历史例外：`Mu-caihong-diagnostic-*`、`dsdt-caihong`、`simpleinit-aarch64-*`、`caihong-combined-boot-*`）。
5. **保留期**：构建产物 30d；冒烟/检查 14d（acpi-check）。
6. **一次性 job**：使命完成即删除（fv-analyze、probe-driver-runner 于 2026-12-23 删除）；历史在 git，需要时自历史恢复。
7. **共享脚本**：驱动签名/打包逻辑统一在 `scripts/stage3-drivers/sign-package.ps1`（throwaway 测试证书 + sys/exe 签名 + 可选 inf catalog + 附加文件复制），不在 workflow 内 inline 复制。

## 已移除（2026-12-23 整理）

- `fv-analyze.yml` — 一次性联想 TB710FU FV 分析，结论已入 `docs/lenovo-tb710fu-package-analysis.md`；输入 blob `tools/ref/lenovo-uefi/mu-p1-win11.bin` 同批移除（第三方专有固件不入公开仓，自 git 历史 `fd3dff3` 可恢复）。
- `probe-driver-runner.yml` — 一次性 runner 工具链探针，build-drivers 打通后使命完成（文件内注释自声明"Delete once build-drivers.yml works"）。
