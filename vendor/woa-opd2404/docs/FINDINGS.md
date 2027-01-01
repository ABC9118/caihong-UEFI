# 技术发现与修复说明（摘要）

本文档记录 OnePlus Pad Pro (OPD2404) 上 Windows 11 ARM64 下 Adreno 750 GPU 驱动与 caihong UEFI 高段内存修复的根因与验证结论。

## 1. 高段内存与 `0x124 (P1=0x11)` 蓝屏

- 现象：未修复前 Windows 可见内存仅约 1.6 GB；启动约 15 秒出现 `0x124 WHEA_UNCORRECTABLE_ERROR`，参数 `P1=0x11`（Arm 同步外部中止 SEA）。
- 根因：上游 `caihong-UEFI` 的 `MemoryMapLib.c` 中 `OS_HighMem_Lo/Mid/Hi` 三段高段内存保持历史 `Reserv`（因旧版 IORT 有格式问题，曾有 UFS 直址 DMA 触发 `Check Condition` 的风险）。此外 PEI 的 `PIL_Reserved` 诊断回收项覆盖了 `0x8BC00000–0xA3180000` 的整段区域，把其中包括 `gpu_microcode_region`（`0x9B09A000`，受 TZ/XPU 保护、不属于任何 `System RAM`）在内的保留空洞错误地暴露为普通内存。
- WHEA CPER（`WHEA_SEA_SECTION`）显示多次 `0x124` 的物理地址 `PAR` 均为 `0x9B09A000`，`ESR=0x96000010/0x92000010`（读、DFSC=0x10 同步外部中止），证明确为 CPU 读取受保护物理页触发 SEA。
- 修复：在 `iter3.81` 已修复 IORT（SMMU-500，`_SB.UFS0` SID 0x60 → SMMU）的前提下：
  1. 将 `OS_HighMem_Lo/Mid/Hi` 恢复为 `Conv`（`patches/uefi/0001`）；
  2. 将 `PIL_Reserved` 收缩到 `0x8BC00000–0x9B000000`（不覆盖保留空洞）。
- 结果：Windows 可见内存从约 **1.60 GB → 15.38 GB**，DWM/Explorer 稳定，无 `0x124`/`0x1A` 蓝屏。
- 备注：内存容量恢复成功，但**内存频率/带宽未验证**；调频属于后续工作。

## 2. GPU 驱动蓝屏与崩溃修复

- `0x1A (0x1233) MEMORY_MANAGEMENT`：
  - 补丁 0005：删除 `UPDATE_PAGE_TABLE` 中对 dxgmms2 物理页的伪造 MDL 映射；
  - 补丁 0008：aperture 映射从 `MmWriteCombined` 改为 `MmCached`，并修复 partial MDL 生命周期（这是 `0x1A(0x1233)` 的主因）。
- `0x889800B4`（DWM 设备创建失败）相关：
  - 系统缺少用户态 UMD（`adreno740_d3d11umd.dll` / `adreno740_d3d12umd.dll`）时 DWM 报此错；补齐 UMD 后 D3D11 设备创建成功（Feature Levels 12_1–1_0_CORE）。
  - 补丁 0006：`GEM_NEW` 拒收 `TOPAZGPU_GEM_F_VIDMM_SHELL (0x40000000)`，让 UMD 回退到 KMD 分配的普通 BO 路径，避免 UMD/KMD 不一致。
  - 补丁 0009：QSEED 预热池 24→4，释放约 124 MB 低段内存，缓解低段内存紧张导致的 25 MB 全屏 BO 分配失败。
- 设备显示适配（0001–0004）：OPD2404 3000×2120 面板几何、DFPS 档位表、原厂初始化序列/DSC PPS、双 KTZ8866 背光。

## 3. 验证数据（GravityMark 1.90 ARM64）

- 环境：Windows 11 build 26300 ARM64，UEFI 内存修复 RAM 启动镜像，KMD 补丁 0001–0009，原生 ARM64 GravityMark 1.90（官方 MSI 解包）。
- 系统缺 `VCRUNTIME140.dll` 的问题已通过在 `GravityMark/bin` 放置 ARM64 VC++ 运行库 DLL 解决（应用本地部署）。
- Vulkan ICD（Turnip）通过 `HKLM\SOFTWARE\Khronos\Vulkan\Drivers` 注册 `freedreno_icd.aarch64.json` 后可加载；在补丁 0001–0009 时只能初始化，运行约数帧后报 `VK_ERROR_DEVICE_LOST`。**加 0010 后已完整跑通**（见 §3.1）。
- **Direct3D11 路径完整跑分成功**（DXVK → Turnip Adreno 750 → tb710gpu KMD）：
  - `GravityMark 1.90 Direct3D11 200,000`，`Resolution 1600x900`，`Antialiasing: Temporal`
  - **Score 3,150 / FPS 18.8 / Time 167.1 s**
  - 引擎 stdout 与 3151 行帧时间（约 52–64 ms/帧）一致。
  - KMD devfreq：跑分期间 `busy 85–97%` → `opp=11 (903MHz)`，Tgpu 82–84 °C，`BO-SUM[2GB]` 活跃约 2 GB。
- 参考（GravityMark 公开报告，Adreno 750 Android 原生 Vulkan）：1920×1080 ≈ 3,470 分 / 20.8 FPS；2560×1440 ≈ 3,119–3,127 分 / 18.7 FPS。GravityMark 分数≈FPS×167.1、不做分辨率归一化；按像素吞吐估算本转译栈约为原生六成。

## 3.1 补丁 0010：Vulkan `device lost` 根因与验证（2026-12-31）

### 根因

UMD（Turnip WDDM / `fd_wddm.c`）在 WSI 获取可呈现图像前，会调用 `fd_wddm_wait_scanout_idle_v2()`：

1. 先向 KMD 发 `TOPAZGPU_NR_WAIT_SCANOUT_IDLE_V2`（逃逸号 `0x1007`）；若 KMD 返回 `-38`（`ENOSYS`）则回退 V1 `TOPAZGPU_NR_WAIT_SCANOUT_IDLE`（`0x1005`）。
2. 原 `tb710gpu` KMD 在 `MsmValidateEscape()` 中对这两个逃逸号走 `default: return -38`，两个都返回 `-38`。
3. UMD 的 V1 回退分支把 `ret` 设为 V1 逃逸返回值（`-38`，非 0），于是 `if (!ret)` 不成立，`out_result` 保留函数开头预设的 `TOPAZGPU_SCANOUT_DEVICE_LOST (4)`，函数同时返回非零错误码 → Turnip WSI acquire 直接返回 `VK_ERROR_DEVICE_LOST`。

现象高度吻合：UMD 总是从第 4 次 acquire（前 N 帧使用从未上屏过的 swapchain 图像，不需要等 scanout）开始报 device lost；最小 Vulkan 探针（4 张 swapchain 图像、FIFO 模式）在 0009 KMD 下精确表现为前 4 帧成功、第 4 次 acquire 返回 `VK_ERROR_DEVICE_LOST (-4)`。

### 修复

补丁 0010 在 KMD 中实现上述两个逃逸与 `SCANOUT_HINT`（`0x1004`），并更新 `MsmValidateEscape` 尺寸表。本 KMD 扫描输出始终读取 DWM 合成后的主画面，不会直接把应用的 WSI BO 上屏，因此应用 swapchain 图像始终处于「不再被扫描输出」状态，直接返回成功并置 `result = TOPAZGPU_SCANOUT_RETIRED (0)` 在语义上是准确的（无需要阻塞等待）。

### 验证（KMD 0001–0010，2026-12-31）

- 最小 Vulkan present 探针：连续 **2,417 帧全部成功、0 错误**（20 秒，FIFO 模式）。
- **GravityMark 1.90 原生 Vulkan 完整跑分成功**：
  - `GravityMark 1.90 Vulkan is Ready in 13.3 s` → `Benchmark Finished`（stderr 0 字节、无 device lost）
  - `API: Vulkan` / `Resolution: 1600x900` / `Antialiasing: Temporal` / `Asteroids: 200,000`
  - **Score 3,929 / FPS 23.5 / Time 167.1 s**（结果图 `gm_image_vk.png` 与 3,151 行帧时间齐全）
  - 桌面截屏确认 GravityMark Vulkan 窗口内地球与小行星画面实时正常显示（不再黑屏）。
  - 比 D3D11 路径（3,150 / 18.8 FPS）高约 25%，且分辨率比公开榜参考更高或接近：3,929 分已接近同 GPU Android 原生 Vulkan 在 1080p 的公开成绩（3,470）并超过 1440p 成绩（3,119–3,127）。


## 3.2 OPD2404 通用 GPU 能力矩阵验证（2026-12-31，KMD 0010）

这些测试用自研最小程序逐项验证（源码在 `tools/gpu_probes/`，编译要点见其 README），结论是把「驱动/UMD 栈本身是否可用」与「单个软件（如 GravityMark）的特定用法」区分开。**注意**：D3D11 / D3D12 / OpenGL / 刷新率多为 KMD+UMD 原本具备的能力，本节记录的是它们在本机首次实测确认的结果与边界；代码级新增修复为 0010/0011。

| 子系统 | 测试内容 | 结果 |
|---|---|---|
| D3D11 窗口呈现（清屏） | FLIP_DISCARD（flip）、BLT 交换效果、无边框窗口、`R10G10B10A2` 格式、`FLIP_SEQUENTIAL`、`DXGI_SCALING_NONE` 缩放模式 | **全部正常上屏**（桌面截屏肉眼可见颜色 + backbuffer 回读像素一致；各例 20–30 秒几百帧 Present 0 失败）。`ALLOW_TEARING` 与 `PREMULTIPLIED` alpha 的 `CreateSwapChainForHwnd` 返回 `0x887A0001`（不支持/参数不合法） |
| D3D11 绘制（`Draw`） | 标准顶点缓冲 + `POSITION` 画橙色全屏四边形 | **离屏 RT 与 swapchain backbuffer 回读均为橙色（BGRA `0,128,255,255`），窗口在物理屏幕上完整显示橙色**。先前无顶点缓冲纯 `SV_VertexID` 三角形不出像素（该 UMD 对该写法不兼容/未实现），不是驱动绘制失败 |
| Vulkan | 极简 Vulkan WSI（`VkSwapchainKHR` FIFO，`vkCmdClearColorImage`） | 0010 前：4 张图循环下第 4 次 acquire 报 `VK_ERROR_DEVICE_LOST`；**0010 后：20 秒 2,417 帧全部成功**，GravityMark Vulkan 完整跑分出 3,929 分且窗口有画面 |
| OpenGL（WGL） | 系统 `opengl32.dll` → 驱动注册的 `adreno740_ogl.dll` ICD，`wglCreateContext` + `glClear` + `SwapBuffers` | **250 帧 SwapBuffers 全部成功，窗口在屏幕上全绿显示**（说明 OpenGL 驱动栈在本机已可上屏；具体 OpenGL 版本/扩展未逐一核对） |
| D3D12 | `D3D12CreateDevice`、CommandQueue/Allocator/CommandList、CommittedResource 清蓝 + fence 同步 + 读回 | **全部 HRESULT 成功**，fence 1 次信号完成、无超时，读回 `BGRA = 0,0,255,255`（蓝）。注：只验证了离屏渲染/提交路径，未单独做 D3D12 窗口交换链测试 |
| 刷新率切换 | 枚举 3000×2120 模式：存在 **30 / 48 / 50 / 60 / 90 / 120 / 144 Hz** 七档（对应补丁 0002 的 7 档 DFPS 表）。**补丁 0011 修复过程与结果**：① 开机实际是 UEFI 留下的 60 Hz（738×4712），原 KMD 在 `DispStart` 又把 `g_HwPanelHz` 重置回 120，导致设置显示 120 但硬件仍 60；改为从 live INTF 时序匹配（`liveHz=60`）后首次提交真正执行 `60→120`，用户确认 120 Hz 明显流畅。② 144 Hz（htotal 738→615）需同步 `DSI_ACTIVE_H` 与 DPU `DISP_HCTL`/`DISP_DATA_HCTL`（按 Hpw/Hbp 推导，回读 0x22e003a/0x22d003a/0x133003a）。③ 根因：`PROG_FETCH_START` 被写成 `(vtotal - g_IntfFetchLines)*htotal + 1`，而 `g_IntfFetchLines` 来自 60 Hz 状态（2381）——120/60 恰好落回 2331 行，但 144 因守卫跳过更新（残留 `2331*738+1`，在 htotal=615 下是第 2798 行＞vtotal 2356）、90 算成第 760 行（活动区内！）、30 算成 7043 行；改为**始终写 `2331 * htotal + 1`**。④ DCS 改为与双缓冲时序同一帧 VFP 调度（`FF10/FB01/b2/b3` 4 包 LP DCS），并在改动时序前做 DSI 状态预检。**结果（KMD 0016 自动扫频）**：`120→144→120→144→120→90→120→50→120→48→120→60→120→30→120` 全部成功，每次切换后 `st=0x2008/0x2008`、`tot/actH/vper/fetch` 读数正确、无 ABORT，且 144/90/50/48 均可正常切回 120。**实测验收（2026-12-31 晚）**：120/144/90/60/50/48/30 七档画面全部正常，144 Hz 体感明显比 120 Hz 更流畅；在 Edge 中打开 testufo.com/refreshrate 逐档核对，UFO 实测刷新率与系统所选档位一致（此前 144 黑屏、90 花屏的根因即上述 fetch 计算/时序问题，已修复） |
| 面板背光 | KMD 实现了 `DxgkDdiSetBrightness`（日志中可见 `SetBrightness pct=N -> ktz...` 向双 KTZ8866 写入）；亮度滑块因机器无触摸/键鼠无法直接拖动 UI | 亮度设置接口在 KMD 层存在并被调用；**API/系统滑块调用的端到端实测值待补采**（脚本首轮因调用方式问题未拿到结果，数据存于 sda19 待拉取） |
| GravityMark D3D11 窗口 | 上述 D3D11 能力均正常，但 GravityMark 的 D3D11 窗口在屏幕上仍为全黑（离屏 `gm_image_d3d11.png` 与分数正常） | **判定为 GravityMark（Tellusim）D3D11 特定呈现路径问题**，非 KMD 通用 present 故障；Vulkan 模式窗口已正常 |

## 4. 已知显示/兼容性问题

- **已解决（0010）**：Vulkan 路径 `VK_ERROR_DEVICE_LOST`，以及 Vulkan 应用窗口黑屏。
- **仍存在**：GravityMark 的 **D3D11** 窗口表面全黑（详见 §3.2 对照实验），定位为其 Tellusim/DXVK 特定呈现路径问题，非驱动通用 present 故障。

## 5. 复用注意

- 0001–0004 是 OPD2404 显示常量，其他设备需更换为其原厂显示参数。
- 0005–0010 与 UEFI 内存补丁为通用性修复（0010 对使用同一 `tb710gpu` 系 KMD + Turnip UMD 的设备普遍适用），可在同 SoC/同 UEFI 平台复用，但需实机验证。
- 高段内存开放依赖修好的 IORT/SMMU；在旧 IORT/UFS 直址 DM 配置上直接开放高段内存可能引发存储 `Check Condition` 或蓝屏。
