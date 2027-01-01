# WoA 驱动测试顺序（OPD2404：PE → 完整 Windows 11）

> 建立：2027-01-01（驱动测试分支 `codex/woa-driver-test`）。上游 vendor 锚点
> `ycccx/oneplus-pad-pro-woa` main `18d94fc`。
> 用途：把「PE 测 USB → 修触摸 → 测驱动补丁 → 启完整 Windows 11 → 重测驱动」
> 这条顺序固化成可执行清单，每个阶段只写入口、判据、证据和回滚。

## 0. 总览

| 阶段 | 环境 | 做什么 | 入口 | 本分支角色 |
|---|---|---|---|---|
| 1 PE-USB | WinPE | USB 线 harness（USB 线批次） | USB 线自己的脚本 | 只记约束（见 §1） |
| 2 PE-TOUCH | WinPE | `caihongtouch` live 包 | `pe-touch-live.ps1` | `scripts/stage3-drivers/touch` |
| 3 PE-DRV | WinPE | WCN7850 Wi-Fi（loader + 桥 + qcwlan）、Adreno750 KMD（补丁 0001–0011） | `deploy-wifi-uefi.ps1` / `pe-wifi-live.ps1` / `pe-gpu-live.ps1` | `scripts/stage3-drivers/{wifi,gpu}` |
| 4 FULL | 完整 Win11 | BCD 默认项切回 Windows | `pe-boot-transition-runbook.md` | — |
| 5 RETEST | 完整 Win11 | GPU 能力/刷新率、Wi-Fi 关联、蓝牙、视频、音频 | `vendor/woa-opd2404/tools/gpu_probes/` + 上游 docs | `vendor/woa-opd2404` |

顺序不是随意排的：**GPU harness 绑定 `ACPI\QCOM0750`，正是 `caihongusbphy` /
`caihongprobe` 借用的 `SSDT_gpu` 节点**（`scripts/stage3-drivers/gpu/README.md`「节点冲突」），
所以 USB 线必须先测完；反过来 USB 线测完就要等阶段 3 结束，把 usbphy 装回来才能再用。

## 1. 阶段 1：PE 测 USB

- 归属：USB 线。它自己的 harness 不在本分支，本文件不重复它的步骤与判据。
- 本分支相关的两条约束：
  1. 阶段 3 的 `pe-gpu-live.ps1` 会 purge `caihongusbphy` / `caihongprobe` 两个包，并用
     `-DisableUsbphy` 把 `usbphy-live` 的 ESP 脚本改名（`.disabled`），使后续 PE 启动的
     dispatcher 不再装回 usbphy。**只允许在阶段 3 用 `-DisableUsbphy`**。
  2. 想在阶段 2（触摸）继续跑 USB 线，就别提前改名；阶段 3 结束要恢复 USB 线时，
     重装 usbphy 包 + 把 `.disabled` 改回原名。

## 2. 阶段 2：触摸

包 = 触摸线 CI 产物（`caihongtouch.sys` / `.inf` / `.cat` + 同批次
`caihongtouch-test.cer`）加本分支的 `pe-touch-live.ps1` / `pe-touch-watch.ps1`，
平铺在 `%ESP%\caihong\touch-live\`（证书必须与 sys 同一次 CI 构建，见
`scripts/stage3-drivers/touch/README.md`）。

```cmd
powershell -NoProfile -ExecutionPolicy Bypass -File S:\caihong\touch-live\pe-touch-live.ps1
```

也可以把 `pe-touch-boot.cmd` 接进 `winpeshl.ini` 的 `[LaunchApps]`（`wpeinit.exe` 之后）。
脚本每次启动做：安装包 → 重启 PnP 节点 `ACPI\NVT36532\0` → 把驱动日志快照回同一 FAT 目录。

- 判据 / 版本状态机：`scripts/stage3-drivers/touch/README.md`（当前批次 v1.4.0.x + 遥测）。
- 证据：`run.txt`、`driver-live.txt`、`pe-touch-watch.ps1` 的轮询快照。
- 回滚：`pnputil /delete-driver oemNN.inf /uninstall`（NN 见 `run.txt`）——完整 Windows 侧另有
  `scripts/stage3-drivers/touch/README.md` 的「收/回滚」两段。

## 3. 阶段 3：ycccx 驱动补丁（PE 内）

### 3.1 一次性准备（主机）

| 产物 | 来源 workflow | 落点 |
|---|---|---|
| `wifi-opd2404`（`bridge\tb710wcn.*`、`qcwlan\qcwlanhmt8380.*`、`caihong-woa-wifi-test.cer`） | `build-woa-drivers`（wifi-drivers job） | `%ESP%\caihong\wifi-live\` |
| `woa-wifi-opd2404`（`PcieWifiLoader.efi` + `WCN7850.aml`） | `build-woa-wifi` | `%ESP%\caihong\wifi-live\uefi\` |
| `gpu-opd2404`（`Adreno750.sys/.inf/.cat`、`caihong-woa-gpu-test.cer`） | `build-woa-drivers`（gpu-driver job） | `%ESP%\caihong\gpu-live\` |
| harness 脚本 `deploy-wifi-uefi.ps1` / `pe-wifi-live.ps1` / `pe-gpu-live.ps1` / `pe-gpu-boot.cmd` | 本分支 `scripts/stage3-drivers/` | 与各自包同目录 |

ESP 余量约 48 MB：loader 32 KB + aml 615 B + qcwlan 解包约 15 MB + GPU 包（几百 KB）。
别再塞第二个 WIM。

### 3.2 Wi-Fi 引导链（UEFI，一次性，之后每次启动都生效）

PE（或完整 Windows）内：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File S:\caihong\wifi-live\deploy-wifi-uefi.ps1
```

脚本把 `PcieWifiLoader.efi` + `WCN7850.aml` 落到 `%ESP%\EFI\CAIHONG\PCIE\`（默认生成
`SKIP_QMP` 开关，对齐上游已验证配置），把原版 `BOOTAA64.EFI` / `bootmgfw.efi` 备份成
`.wbak`，复制 `bootmgfw_win.efi` 作为链式目标，再把两个 BDS 可见路径换成 loader。

- 生效条件：重启一次。验证 `%ESP%\EFI\CAIHONG\PCIE\PCIE_WIFI.LOG` 出现且含
  `linkup=1` 与 `InstallAcpiTable`。
- 回滚：`deploy-wifi-uefi.ps1 -Rollback`。
- 注意：flash-app 的 ESP 格式化链会重刷 ESP，之后要重跑本步。

### 3.3 PE 内 Wi-Fi 驱动

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File S:\caihong\wifi-live\pe-wifi-live.ps1
# 可选：-Ssid <名称> -Passphrase <密码>   或   -ProfileXml <路径>
```

- 硬判据：`pnputil` 两包 exit=0；`ACPI\TBI0001` 无 ProblemCode；
  `PCI\VEN_17CB&DEV_1107` 绑定 `Qualcomm FastConnect 7800`；`sc query qcwlan` = RUNNING；
  `bridge-log.txt` 中断向量计数增长。
- WinPE 可能没有 WLAN autoconfig 栈：`netsh` 关联是 best-effort，**关联/DHCP/ping 以阶段 5
  的完整 Windows 结果为准**。
- 证据：`run.txt`、`bridge-log.txt`、`setupapi-*.log`。

### 3.4 PE 内 GPU KMD（补丁 0001–0011 版）

`gpu-live` 包放 ESP 后，PE 内运行（`pe-gpu-boot.cmd` 是同一命令的 winpeshl stub）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File S:\caihong\gpu-live\pe-gpu-live.ps1 -DisableUsbphy
```

- 硬判据：`pnputil /add-driver` exit=0；`ACPI\QCOM0750` 绑定无 ProblemCode；
  `sc query Adreno750` = RUNNING；驱动日志（`C:\Users\Public\adreno750.log`，harness 用
  `subst C:` 到 ramdisk 目录回收成 `driver-log.txt`）出现；跑完系统没蓝屏。
- **PE 证据上限**：WinPE 没有 `dxgmms2`/D3D 栈，WDDM KMD 在 PE 里证明不了面板初始化、
  扫描输出、GravityMark、以及 0011 的 DFPS 刷新率切换。这些全部留到阶段 5。
- 回滚：`pnputil /delete-driver oemNN.inf /uninstall`（NN 见 `run.txt` 的 enum-drivers 段），
  并按 §1 把 usbphy 恢复。

### 3.5 阶段 3 的收尾

PE 里两包都通过后，把 PE 从默认启动项撤下来再进阶段 4；顺手登记要带进完整 Windows 的证据：
`wifi-live/run.txt`、`bridge-log.txt`、`gpu-live/run.txt`、`driver-log.txt`。

## 4. 阶段 4：启动完整 Windows 11

- 操作：按 `docs/pe-boot-transition-runbook.md` 把 BCD 默认项切回 Windows loader（或直接用
  Boot Manager 菜单选 Windows 条目），重启进系统。
- 前置：UEFI 必须是高段内存修复后的固件（本分支默认 highmem，`4ad6e40e6c` 起）。否则 GPU
  补丁加载后约 15 秒 `0x124 (P1=0x11)` Arm SEA 蓝屏（上游 README 已实证）。
- Wi-Fi 引导链若已在 §3.2 部署，`PcieWifiLoader.efi` 会照常把引导链到 `bootmgfw_win.efi`，
  不需要撤。
- 若完整 Windows 进不去：按 runbook 的回滚段把 PE 条目恢复，把 BCD/WIM 现场留下来再排查。

## 5. 阶段 5：完整 Windows 内重测驱动

| 子系统 | 测什么 | 判据 | 入口 |
|---|---|---|---|
| GPU 绑定 | `ACPI\QCOM0750` 状态 | `CM_PROB_NONE` / D3D Status: Enabled / Feature Levels `12_1`–`1_0_CORE` / WDDM 2.7 | 设备管理器；`vendor/woa-opd2404/docs/FINDINGS.md` |
| D3D11 呈现/绘制 | flip/blt/FLIP_SEQUENTIAL/R10G10B10A2/边框/缩放；顶点缓冲四边形 | 离屏 RT 与窗口 backbuffer 回读一致 | `vendor/woa-opd2404/tools/gpu_probes/{present_test,draw_probe}.cpp` |
| Vulkan 呈现 | swapchain 连续 present | 无 `VK_ERROR_DEVICE_LOST`（补丁 0010） | `tools/gpu_probes/vk_probe.cpp` |
| OpenGL (WGL) | ICD `adreno740_ogl.dll` | `glClear` + `SwapBuffers` 无错上屏 | `tools/gpu_probes/gl_probe.cpp` |
| 刷新率 7 档 | 30/48/50/60/90/120/144 双向切换 | `refresh_probe` 切档并回读一致；画面正常；`testufo.com/refreshrate` 实测与档位一致（**补丁 0011 的验收项**） | `tools/gpu_probes/refresh_probe.cpp` |
| 基准 | GravityMark 1.90 ARM64 | D3D11 ≈ 3,150 / Vulkan ≈ 3,929（1600×900 Temporal AA） | 上游 README §验证结果 |
| Wi-Fi | 关联 WPA2-PSK → DHCP → ping 网关/外网 | 0% 丢失；`WLAN` 网卡存在 | `pe-wifi-live.ps1` 的 netsh 段（24H2 位置门控：`netsh wlan show networks` 会被拒，`add profile` + 自动关联不受影响） |
| 蓝牙 | 设置 → 蓝牙 → 添加设备可扫描；手机发起配对弹 PIN 窗 | HCI `0x042C` → Simple Pairing Complete 0x00；服务节点枚举 | 上游 `docs/BLUETOOTH-WCN7850.md`（`tb710bt` 二进制不随上游发布） |
| 视频编解码 | Iris VPU 3.3 `QcomIris.sys` + MFT | H.264/HEVC 硬解硬编、P010 10-bit、D3D11VA 桥、4K | 上游 `docs/VIDEO-IRIS-SM8650.md`（二进制不随上游发布） |
| 音频 | 尚未实施 | — | 上游 `docs/AUDIO-SM8650.md`（M0 硬件采集） |

**探针二进制**：`build-woa-probes` workflow 把 `vendor/woa-opd2404/tools/gpu_probes/` 编成
ARM64 exe（artifact `gpu-probes-arm64`：`DrawProbe.exe` / `VkProbe.exe` / `GlProbe.exe` /
`PresentTest.exe` / `RefreshProbe.exe`）。拷到完整 Windows 任意目录后：
`powershell -NoProfile -ExecutionPolicy Bypass -File .\run-probes.ps1`（加 `-IncludeRefresh`
才会跑刷新率探测，它会切档并在末尾恢复 120 Hz，需有人盯着屏幕）。结果落在
`probe-results\summary.txt` 与各 `*.log`（探针默认写 `C:\Users\Public\*.log`）。

**UMD 前提**：本分支 CI 的 `gpu-opd2404` 是 **KMD-only**（给 PE 用，不含 UMD）。完整 Windows
里要出图还需要 UMD + 固件：`adreno740_d3d11umd.dll`、`vulkan_freedreno.dll`、`adreno740_ogl.dll`、
`freedreno_icd.{aarch64,x86}.json`、`gmu_gen70900.bin` / `gen70900_zap.mbn` / `gen70900_sqe.fw`
（含 x86 变体）。第三方二进制不在本仓库；主机参考包在
`参考资料/厂商参考-联想小新/woa初版驱动/woa-drivers/tb710gpu/pkg/`。

**ACL 陷阱**：若出现「进程能起但内置 UWP 全部秒崩 + AppModel `0x80070057` + 蓝牙不能扫描/配对
不弹窗 + ShellExperienceHost 崩在 `Windows.UI.Xaml`」，先查系统盘 ACL
（`icacls C:\Windows`），根因与修复见 `vendor/woa-opd2404/docs/BLUETOOTH-WCN7850.md` §3–§4。

**gpu_probes 编译**：需要 clang + WDK `um` 头与导入库；**子系统版本必须写 `6.02`**，写 `10.00`
会 `0xC000007B`。完整参数见 `vendor/woa-opd2404/tools/gpu_probes/README.md`。

## 6. 证据回收清单

| 阶段 | 证据 | 位置 |
|---|---|---|
| 2 | touch `run.txt`、`driver-live.txt`、watcher 快照 | `%ESP%\caihong\touch-live\` |
| 3.2 | `PCIE_WIFI.LOG`（`linkup=1`、`InstallAcpiTable`）、`deploy-log.txt` | `%ESP%\EFI\CAIHONG\PCIE\`、`%ESP%\caihong\wifi-live\` |
| 3.3 | `run.txt`、`bridge-log.txt`、`setupapi-*.log` | `%ESP%\caihong\wifi-live\` |
| 3.4 | `run.txt`、`driver-log.txt`、`setupapi.dev.log` 副本 | `%ESP%\caihong\gpu-live\` |
| 5 | 探针输出、GravityMark 分数与耗时、刷新率回读、netsh/ping 输出 | 主机留档 |

## 7. 一页速查

```
[PE]  1 USB 线 harness（结束时记录结果，别用 -DisableUsbphy）
[PE]  2 pe-touch-live.ps1                               → 触摸判据
[PE]  3 deploy-wifi-uefi.ps1 → 重启 → PCIE_WIFI.LOG linkup=1
[PE]     pe-wifi-live.ps1                               → 两包 exit=0 / qcwlan RUNNING
[PE]     pe-gpu-live.ps1 -DisableUsbphy                 → ACPI\QCOM0750 无 ProblemCode / Adreno750 RUNNING
[FULL] 4 BCD 默认项切回 Windows → 重启
[FULL] 5 GPU 探针 + 刷新率 7 档 + GravityMark；Wi-Fi 关联/ping；蓝牙/视频按上游 docs
```

## 参考

- `scripts/stage3-drivers/{touch,wifi,gpu}/README.md` — 三个 harness 的细节与判据
- `docs/pe-boot-transition-runbook.md` — PE ↔ Windows 默认启动切换与回滚
- `vendor/woa-opd2404/UPSTREAM-README.md` — 上游进度总表（已实现/未实现）
- `vendor/woa-opd2404/docs/*.md` — 上游分级实测记录
