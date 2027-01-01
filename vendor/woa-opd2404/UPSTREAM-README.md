# OnePlus Pad Pro (OPD2404) Windows on ARM 驱动补丁

一加平板 Pro（OnePlus Pad Pro，OPD2404，骁龙 8 Gen 3 / Adreno 750）在 Windows 11 ARM64 上的板级驱动修复补丁、工具与排障记录。本仓库的内容分四部分（见「本仓库包含」），先看目前已经在实机上跑通的进度：

## 已取得的进展

截至 2027-01-01，均为本机 OPD2404 实机验证（其他设备复用前需自行验证）：

| 子系统 | 状态 | 进展 |
|---|---|---|
| 启动 | ✅ | caihong UEFI（`fastboot boot` RAM 镜像）启动 Windows 11 ARM64 26H2 到桌面 |
| 内存 | ✅ | UEFI 高段内存修复（`patches/uefi/0001`）：可见内存 **1.60 GB → 15.38 GB**（空闲 12.68 GB） |
| GPU / 显示 | ✅ | Adreno 750 WDDM KMD（`patches/gpu/0001`–`0011`）：D3D11 / Vulkan / OpenGL / D3D12（离屏）可用，3000×2120 原生输出，**7 档刷新率 30–144 Hz** 实测可切；GravityMark **D3D11 3,150 / Vulkan 3,929** |
| Wi‑Fi | ✅ | WCN7850（PCIe0）：自研 UEFI loader 上电 + `tb710wcn` 中断桥 + 补丁版 `qcwlanhmt8380` → 自动关联 WPA2‑PSK、DHCP、上网正常 |
| 蓝牙 | ✅ | WCN7850（UART）：`tb710bt` → 设置 → 蓝牙 →「添加设备」可扫描；手机发起配对弹出原生「为设备配对」确认窗，确认后配对成功并枚举服务 |
| 触控 | 🟡 可用 | 上游 caihong-UEFI 的 `caihongtouch`；仍偶发丢点 / 滑动断触，取证见 [caihong-UEFI issue #2](https://github.com/ABC9118/caihong-UEFI/issues/2) |
| 视频硬解 / 硬编 | ✅ | Iris VPU 3.3：`QcomIris.sys`（ROOT\QCOMIRIS 软节点，poll_mode）+ `WinQcomIrisMft.dll`（Media Foundation 解码/编码 MFT，ARM64X + x86）。`iris_verify` H.264 128×128 解码自检通过；MF SourceReader 硬解 640×360×400 帧；H.264 / HEVC 硬件编码 30 帧并可回解；详见 [`docs/VIDEO-IRIS-SM8650.md`](docs/VIDEO-IRIS-SM8650.md) |
| 音频 | 🔬 M0 硬件采集完成（未实施） | 本机为 WCD939x + 6×AW88261（I²S1，TLMM gpio121–124，ACF 8 通道）；同 SoC 的 Lenovo TB710FU 有开源音频实现；caihong UEFI 不启动 ADSP，路线 A（Windows 驱动内 SCM/PAS 自启）已有公开 SM8550 实测代码可照；M0 数据与里程碑见 [`docs/AUDIO-SM8650.md`](docs/AUDIO-SM8650.md) |
| 传感器 / 电池 / PEP / 摄像头 / 指纹 | ❌ 未开始 | — |

另外一项通用修复：本机曾出现「整盘 ACL 被洗成 `Everyone:FC` → AppContainer 读 `System32` 被拒 `0x80070005` → 全部 UWP / Toast / DevicesFlow 瘫痪（表现为蓝牙不能扫描、配对不弹窗）」。定位过程与修复见 [`docs/BLUETOOTH-WCN7850.md`](docs/BLUETOOTH-WCN7850.md)：任何「内置 UWP 全部秒崩 + AppModel `0x80070057` + ShellExperienceHost 崩在 `Windows.UI.Xaml`」的 Windows 机器，都可以先 `icacls` 查一眼系统盘 ACL。

## 本仓库包含（四部分）

1. **Adreno 750 GPU KMD 补丁**（`patches/gpu/0001`–`0011`，基于 [deinthoedoka/TB710FU-WOA](https://github.com/deinthoedoka/TB710FU-WOA) 的 `tb710gpu` 驱动）
2. **caihong UEFI 高段内存修复**（`patches/uefi/0001`，基于 [ABC9118/caihong-UEFI](https://github.com/ABC9118/caihong-UEFI) 的 `MemoryMapLib`）
3. **WCN7850 Wi‑Fi bring-up**（`tools/wcn7850_pcie_loader/` + `docs/WIFI-WCN7850.md`：自研 UEFI loader 完成 PCIe0 上电 + ACPI MCFG/SSDT 安装 + 链入 Windows；Windows 侧配合 `tb710wcn` 中断桥与补丁版 `qcwlanhmt8380` 驱动跑通 Wi‑Fi）
4. **WCN7850 蓝牙 bring-up**（`docs/BLUETOOTH-WCN7850.md`：`tb710bt` BTHX 下层过滤驱动 + BthMini/BthPort 带起控制器 → 设置「添加设备」可扫描；手机发起配对弹原生「为设备配对」PIN 窗，确认后 HCI `0x042C` → Simple Pairing Complete 0x00；并记录中途挡路的「整盘 ACL 被洗成 Everyone:FC → UWP/AppContainer 0x80070005」根因与修复）

> 状态：Alpha / 研究性补丁。其他设备复用前需自行验证。

---

## 验证结果（2026-12-30/31 实测）

| 项目 | 结果 |
|---|---|
| 系统 | Windows 11 专业中文版 10.0.26300 build 26300（ARM64） |
| 平台 | caihong UEFI（RAM 启动镜像，`fastboot boot`）+ `tb710gpu` KMD（补丁 0001–0011） |
| GPU | Qualcomm Adreno 750：`CM_PROB_NONE` / `D3D Status: Enabled` / Feature Levels `12_1`–`1_0_CORE` / WDDM 2.7 |
| 内存 | 可见内存 **1.60 GB → 15.38 GB**（空闲 12.68 GB，原高段 12.6 GB 恢复可用） |
| 桌面 | DWM / Explorer / LogonUI 均由 Adreno 750 渲染并扫描输出（3000×2120 原生） |
| 基准（D3D11） | **GravityMark 1.90（ARM64 原生官方包）Direct3D11：Score 3,150 / FPS 18.8 / 167.1 s**（1600×900，Temporal AA，200,000 asteroids） |
| 基准（Vulkan） | **同版本 GravityMark Vulkan 原生路径（补丁 0010）：Score 3,929 / FPS 23.5 / 167.1 s**（1600×900，Temporal AA，200,000 asteroids），且窗口内画面正常上屏显示 |
| GPU 负载证据 | 跑分期间 KMD devfreq `busy=85–97%`，频率升至最高档 **903 MHz**（opp=11），Tgpu 82–84 °C，活跃 BO 约 2 GB |

### 关于 GravityMark 3,150 分的水平

- GravityMark 的 Score ≈ 平均 FPS × 167.1，**不随分辨率自动归一化**，因此不同分辨率的分数不能直接对比。
- 公开排行榜上同 GPU（Adreno 750）Android 原生 Vulkan 报告：1920×1080 ≈ 20.8 FPS / 3,470 分（Galaxy S24 Ultra）；2560×1440 ≈ 18.7 FPS / 3,119–3,127 分（Galaxy S24 / Xiaomi 14）。
- 本次是在 Windows 上经 **Direct3D11 → DXVK → Turnip Vulkan → 自研 `tb710gpu` KMD** 多层转译栈跑出 1600×900 @ 18.8 FPS。按像素吞吐折算，约为 Adreno 750 原生 Android Vulkan 驱动的 **六成左右**；作为首版可工作的 **D3D11 转译栈 + 全新 KMD**，这属于合理且有继续优化空间的水平（优化方向：Vulkan 原生路径、KMD/UMD 性能调优）。

### 已知问题 / 限制

- 需与 UEFI 内存修复一起使用；仅安装 GPU 驱动补丁而使用未修复 UEFI 时，启动约 15 秒会 `0x124 (P1=0x11)`（Arm SEA，见下文）蓝屏。
- 上述 UEFI 内存修复**只恢复内存容量，不保证内存/GPU 频率与带宽正常**（频率属于后续工作）。
- Vulkan 原生路径在补丁 **0010** 后已完整跑通并在窗口内正常显示；3,929 分高于 D3D11 路径的 3,150 分（原生 Vulkan 少了 DXVK 转译层开销），接近公开榜 Android 原生 Vulkan 在更高分辨率下的水平。
- 残余已知问题：GravityMark **D3D11** 窗口表面在屏幕上仍为黑色（离屏截图与计分正常）。自研最小 D3D11 测试表明窗口呈现本身正常，定位为 GravityMark/Tellusim D3D11 特定呈现路径问题。

### 其他已实测确认的 GPU 能力（KMD 0010，2026-12-31）

| 能力 | 实测结果 |
|---|---|
| D3D11 绘制与上屏 | flip/blt/borderless/R10G10B10A2/FLIP_SEQUENTIAL/SCALING_NONE 均正常；顶点缓冲 `Draw()` 四边形在离屏 RT 和窗口内都正确出图（橙色上屏） |
| Vulkan 上屏 | 极简 Vulkan swapchain 连续 2,417 帧全成功；GravityMark Vulkan 窗口实时显示 |
| OpenGL (WGL) | `adreno740_ogl.dll` ICD 可用，glClear/SwapBuffers 250 帧无错并上屏（绿窗口） |
| D3D12（离屏） | 设备/队列/命令表/fence/clear/读回全部成功（蓝像素正确） |
| 刷新率切换 | 3000×2120 下 30/48/50/60/90/120/144 Hz 档位齐全。**控件层已修复（补丁 0011）**：① 原 KMD 把 UEFI 留下的 60 Hz 时序误报为 120，首次提交 120 时没有真正切频（`DispStart` 重置 `g_HwPanelHz`）；② 144 Hz（htotal 738→615）漏改 `DSI_ACTIVE_H`/DPU `DISP_HCTL`/`DISP_DATA_HCTL`；③ `PROG_FETCH_START` 按 vtotal 相对公式错算（144 仍停在 `2331*738+1`→越界，90/30 算成 760/7043 行），导致 DPU 停帧、DSI 视频引擎停摆（`STATUS0 0x2008→0x2000`）和 90 Hz 花屏/黑屏；④ DCS 与双缓冲时序未同帧调度。修复后自动扫频日志（KMD 0016）**7 档双向切换全部成功**：每次 `HW DFPS switch` 后 `st=0x2008/0x2008`、`tot/actH/vper/fetch` 回读正确、无 abort；**已实测验收（2026-12-31 晚）：7 档画面全部正常，144 Hz 体感比 120 Hz 更流畅；并在 Edge 中打开 testufo.com/refreshrate 逐档核对，UFO 实测刷新率与所选档位一致** |
| Wi‑Fi（WCN7850，2026-12-31） | 自研 UEFI `PcieWifiLoader.efi` 点亮 PCIe0（`ltssm=0x111 linkup=1`）→ Windows 枚举出 `ACPI\PNP0A08`、`17CB:0113`(RC)、`17CB:1107`(WCN7850) → `tb710wcn` 中断桥 OK（GICv3‑MBI SPI 800..815，中断计数持续增长）→ `qcwlanhmt8380`（补丁版）驱动 RUNNING、出现 `WLAN` 网卡 → 自动关联 WPA2‑PSK AP、DHCP 取址、ping 网关/外网 0% 丢失；Edge（`--no-sandbox --disable-gpu`）可正常打开网页 |
| 蓝牙（WCN7850 UART，2027-01-01） | `tb710bt` 1.0.0.12（BTHX lower filter；caps `MaxAclTransferInSize=1025 / ScoSupport=2 / MaxScoChannels=1` 过 `BthMini` 26100.9444 强校验）→ 固件 `hmtbtfw20.tlv` + `hmtnv20.bin` 下载、`HCI_Reset` OK、controller READY → 修好整盘 ACL（`C:\Windows` 继承恢复 + split 资源包 ACL）后：设置 → 蓝牙 →「添加设备」→ DevicesFlow 扫描列表出现周围设备（HCI `0x0401` Inquiry ×3、`0x200C` LE Scan、`0x3E` LE Adv Report ~3300 条）；手机发起配对 → 原生「为设备配对」PIN 窗 → 点「是」→ HCI `0x042C User Confirmation Request Reply` → `0x36 Simple Pairing Complete status=0x00` → Link Key → 服务节点（Avrcp / Object Push / PAN NAP / Phonebook PSE）枚举 |
| 视频编解码（Iris VPU 3.3，2027-01-01） | `QcomIris.sys`（SM8650 VPU 3.3 KMD，ROOT\QCOMIRIS 软节点 → poll_mode）+ `WinQcomIrisMft.dll`（MF 解码/编码 MFT，ARM64X + x86）+ OPD2404 原机 `vpu33_4v.mbn`（vendor-signed）。`GET_INFO state=2 fw_rc=0`（fw `14:video-firmware.3.4-…`）；`iris_verify`：`DECODE_H264 ok=1 128x128 bytes=24576 depth=8`，`NV12_VERIFY nonzero=24576/24576 y_avg=116`，`MFT_ENUM H264=2 HEVC=2 VP9=2 AV1=2`；MF SourceReader 硬解 640×360 H.264 MP4 400 帧/984 ms（驱动日志 `IRIS_OPEN 640x360`）；硬编 H.264 30 帧 191,076 B（SPS/PPS/IDR 各 1）→ 回解 30 帧；硬编 HEVC 30 帧 206,750 B（VPS/SPS/PPS/IDR）→ 回解 30 帧；编出的 H.264 封 MP4 后 SourceReader 解 30 帧/109 ms；补测：D3D11VA 桥（`QcomIrisD3d11Va*` vtbl）H.264/HEVC 各 30/30 帧（31–32 ms）；P010 10-bit HEVC 编 30 帧并回解（P010 输出）；4K 3840×2160 30 帧 编 ≈25–27 fps / 解 ≈53–91 fps |

上述验证使用的最小测试程序源码与编译踩坑说明在 **`tools/gpu_probes/`**（子系统版本必须写 `6.02`，写 `10.00` 会 `0xC000007B`）。
- 驱动为**本地测试签名**（自签证书）；正式分发/日常使用请使用自签名安装流程或自行处理签名。
- Wi‑Fi 相关：`tb710wcn` 与 `qcwlanhmt8380` 驱动为第三方/高通专有文件（不在本仓库），需从上游获取并按 `tools/wcn7850_pcie_loader/README.md` 打补丁/测试签名安装；本机 loader 跳过了 AOP QMP 的 `wlan_pdc`（不影响链路与驱动，仅未设 AOP 休眠角）；本机 Win11 24H2 上 `netsh wlan show networks`/`WlanScan` 被位置权限门控拒绝（不影响 `add profile`/自动关联/上网）；Edge 默认启动网页白屏，需加 `--no-sandbox --disable-gpu`（Edge 沙箱/环境问题，与 Wi‑Fi/网络无关）。
- 仅在本机 OPD2404 + 当前版本 caihong UEFI + 对应 UMD 组合上验证。

---

## 仓库内容

```
patches/gpu/     tb710gpu 驱动补丁 0001–0011（git am 可用）
patches/uefi/    caihong-UEFI 内存修复补丁 0001（git am 可用）
docs/FINDINGS.md 根因分析、修复说明与验证记录
docs/WIFI-WCN7850.md  WCN7850 Wi-Fi bring-up 记录（硬件事实/踩坑/验证）
docs/BLUETOOTH-WCN7850.md  WCN7850 蓝牙 bring-up 记录（驱动/固件/UWP-ACL 排障/验证）
docs/VIDEO-IRIS-SM8650.md  Iris VPU 3.3 硬件视频编解码（QcomIris KMD + MF MFT）移植记录与验证
docs/AUDIO-SM8650.md  音频可行性评估（硬件事实 / ADSP 缺口 / 路线与里程碑，未实施）
tools/gpu_probes/      GPU 能力自测程序（Vulkan/D3D11/OpenGL/D3D12/刷新率）
tools/wcn7850_pcie_loader/  PCIe0 上电 loader（UEFI 应用）+ WCN7850 SSDT 源码 + Windows 安装/验证脚本
```

### patches/gpu（tb710gpu）

| 编号 | 内容 | 类别 |
|---|---|---|
| 0001 | OPD2404 面板几何适配 3000×2120 | 设备显示常量 |
| 0002 | OPD2404 7 档 DFPS 表 + 2-packet DCS select | 设备显示 |
| 0003 | OPD2404 原厂 panel init 序列与 DSC PPS | 设备显示 |
| 0004 | 背光切换为双 KTZ8866（匹配 OPD2404 硬件） | 设备显示 |
| 0005 | 删除 `UPDATE_PAGE_TABLE` 中伪造 MDL 映射（修复 `0x1A(0x1233)`） | **通用修复** |
| 0006 | `GEM_NEW` 拒绝 `TOPAZGPU_GEM_F_VIDMM_SHELL` 标记，避免 UMD 走虚假 shell BO 路径 | **通用修复** |
| 0007 | 扩大 GPU crash dump 缓冲区与 IB1 窗口，便于故障分析 | 诊断增强 |
| 0008 | Aperture 映射由 `MmWriteCombined` 改为 `MmCached`（修复 `0x1A(0x1233)` 缓存冲突） | **通用修复** |
| 0009 | QSEED 预热池 24 → 4 槽位，释放约 124 MB 低段物理内存 | **通用优化** |
| 0010 | 实现 `WAIT_SCANOUT_IDLE`（`0x1005`）/ `WAIT_SCANOUT_IDLE_V2`（`0x1007`）与 `SCANOUT_HINT`（`0x1004`）逃逸，修复 Vulkan WSI acquire 返回 `VK_ERROR_DEVICE_LOST` | **通用修复** |
| 0011 | 修复 DFPS 刷新率切换：识别 UEFI 实际 60 Hz 开机时序、144 Hz 的 DSI/DPU 水平时序与 `PROG_FETCH_START`（固定 VFP 首行 2331）、同帧 DCS + 时序双缓冲、DCS 前状态检查（7 档 120/144/90/60/50/48/30 双向切换） | **设备显示/通用修复** |

### patches/uefi（caihong-UEFI）

| 编号 | 内容 | 类别 |
|---|---|---|
| 0001 | `MemoryMapLib.c`：将 `OS_HighMem_Lo/Mid/Hi` 由 `Reserv` 改回 `Conv`（基于已修好的 IORT/SMMU） | **通用（同 UEFI 平台需按板验证）** |

### tools/wcn7850_pcie_loader（WCN7850 Wi‑Fi）

- `pcie_wifi_loader.c` / `pcie_tables.h` / `efi_min.h`：自研 UEFI 应用（零 CRT、无 EDK2 库依赖），完成 SM8650 PCIe0 KEEP 上电（TLMM pin tile `0x0F100000`、RPMh 轨、SM/PHY 序列、PERST、DBI）、SMMU SID `0x1401` bypass、EP MSI 预置 `0x17110040`，经 `EFI_ACPI_TABLE_PROTOCOL` 安装自建 MCFG + SSDT，然后链式启动 `bootmgfw_win.efi`；
- `wcn_ssdt.asl`：`\_SB.PCI0` / `\_SB.RES0` / `\_SB.WIRQ`（`ACPI\TBI0001`，SPI 800..815）SSDT 源码（`iasl` 编译为 `WCN7850.aml` 放 ESP）；
- `windows/install_and_verify.ps1`：Windows 侧签名/安装 `tb710wcn` + 补丁版 `qcwlanhmt8380` 与验证（脱敏通用版）；
- 细节、踩坑（TLMM pin tile 硬锁 / BDS 短路径 / QMP `wlan_pdc` 跳过）与实测日志见 [`docs/WIFI-WCN7850.md`](docs/WIFI-WCN7850.md)。

---

## 应用补丁

### GPU 驱动（tb710gpu）

```bash
git clone https://github.com/deinthoedoka/TB710FU-WOA.git tb710fu-woa
cd tb710fu-woa
git checkout -b my-gpu main
git am /path/to/patches/gpu/*.patch
```

### UEFI（caihong-UEFI）

```bash
git clone https://github.com/ABC9118/caihong-UEFI.git caihong-uefi
cd caihong-uefi
git am /path/to/patches/uefi/*.patch
```

> 注意：本仓库只提供源码补丁，**不包含**任何固件镜像、签名证书、微软/高通专有二进制。
> 参考实现还使用了 SharkyWoA 生态的 UMD（`adreno740_d3d11umd.dll`，含 DXVK）与 Mesa Turnip（`vulkan_freedreno.dll`）——这些不属于本仓库，请遵循各自的上游许可与来源获取。

---

## 可复用性 / 移植说明

- **设备专用部分（0001–0004）**：面板几何、刷新率表、init/DSC 与背光芯片配置是 OPD2404 专属常量；移植到其他平板/手机需替换为对应设备的原厂显示参数。
- **通用 GPU 修复（0005–0010）**：针对 `tb710gpu` KMD 的内存管理与调度/资源/逃逸路径问题（0010 对任何使用 Turnip WSI 的 SM8650/SM8550 平板都是必要项，只要其 KMD 同样未实现这些逃逸），理论上适用于同源代码派生（其他使用 `tb710gpu` 的 Snapdragon 8 Gen 3 WoA 设备），建议按补丁逐个评审。
- **UEFI 内存补丁**：适用于使用 `caihong-UEFI` 且 IORT/SMMU 已修好的设备；修改高段内存暴露前务必确认 UFS/IORT 路径正常，否则可能触发存储 `Check Condition` 或 `0x124` 蓝屏。**内存频率/带宽未验证**。
- **WCN7850 Wi‑Fi（`tools/wcn7850_pcie_loader/`）**：loader 是 OPD2404 专属参数（TLMM pin tile `0x0F100000`、GPIO 94/95/96/16/17、电源轨在各机 cmd‑db 名、PHY/SM 表、SMMU SID/门铃地址）——移植到其他 SM8650 平板需换成该机 DT 参数，并**先核对 TLMM pin tile 基址**（写错会 SoC 硬锁 → `900E`）；`tb710wcn`/`qcwlanhmt8380` 是上游第三方驱动，按各自许可获取与签名。
- **WCN7850 蓝牙（`docs/BLUETOOTH-WCN7850.md`）**：`tb710bt` 只是挂在 BthMini 之下的 BTHX lower filter，改动点为 BTHX 能力字段（`MaxAclTransferInSize=1025 / ScoSupport=2 / MaxScoChannels=1`，为过 `BthMini.sys` 26100.9444 的强校验）与 INF `AddService` flags=0；驱动源码未随本仓库发布。该文档 §3–§4 的「整盘 ACL 被洗成 Everyone:FC → AppContainer 0x80070005 → 所有 UWP/Toast/DevicesFlow 瘫痪」不是 OPD2404 专属问题：凡遇到「进程能起但内置 UWP 全部秒崩 + AppModel 0x80070057 + ShellExperienceHost 崩在 Windows.UI.Xaml」的 Windows 机器，都可以先 `icacls` 看一眼系统盘 ACL。

---

## 致谢与来源

- [deinthoedoka/TB710FU-WOA](https://github.com/deinthoedoka/TB710FU-WOA) — `tb710gpu` 驱动及 WoA 平台参考
- [ABC9118/caihong-UEFI](https://github.com/ABC9118/caihong-UEFI) — caihong UEFI（含 IORT 修复）
- [WOA-Project/Qualcomm-Reference-Drivers](https://github.com/WOA-Project/Qualcomm-Reference-Drivers) — `qcwlanhmt8380` WLAN 驱动包来源（经 TB710FU-WOA 的 `patch_qcwlan.py` 打补丁）
- SharkyWoA 生态 / Mesa Turnip / DXVK — UMD 与 Vulkan 驱动栈
- Tellusim GravityMark 1.90 — 原生 ARM64 基准

## 许可与免责声明

本仓库采用**分目录许可**（整体 SPDX：`MIT AND AGPL-3.0-only AND BSD-2-Clause-Patent`）：

| 路径 | 许可 | 说明 |
|---|---|---|
| 其余原创内容（`tools/gpu_probes/`、`tools/wcn7850_pcie_loader/` 下除 `efi_min.h` 外的源码/脚本、`docs/`、`README.md`） | MIT（见根目录 [`LICENSE`](LICENSE)） | 本项目原创补丁、探针、PCIe/Wi-Fi loader 与文档 |
| `patches/gpu/` | AGPL-3.0-only（见 [`patches/gpu/LICENSE`](patches/gpu/LICENSE)） | 基于 [TB710FU-WOA](https://github.com/deinthoedoka/TB710FU-WOA) `drivers/tb710gpu`（AGPL-3.0）的衍生补丁，必须遵循上游 AGPL-3.0 |
| `patches/uefi/` | BSD-2-Clause-Patent（见 [`patches/uefi/LICENSE`](patches/uefi/LICENSE)） | 基于 [caihong-UEFI](https://github.com/ABC9118/caihong-UEFI)（BSD-2-Clause-Patent）的衍生补丁 |
| `tools/wcn7850_pcie_loader/efi_min.h` | BSD-2-Clause-Patent | 由 EDK2 头文件（`UefiSpec.h` 等）自动生成 |

本仓库仅包含补丁文本、原创源码与文档，按“现状”提供，不附带任何明示或暗示担保；使用风险自负。补丁所基于的上游代码版权归其各自作者所有，并遵循其各自许可证。第三方二进制（`adreno740_d3d11umd.dll`、`vulkan_freedreno.dll`、`qcwlanhmt8380`、`tb710wcn` 等）不在本仓库中，请按各自许可获取与使用。若您是相关代码作者并希望调整署名/内容，请提出 issue。
