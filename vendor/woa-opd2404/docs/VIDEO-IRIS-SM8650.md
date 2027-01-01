# Iris VPU 3.3（SM8650）硬件视频编解码 — OPD2404 移植记录

在 OnePlus Pad Pro（OPD2404，SM8650，Windows 11 ARM64 26H2）上把 Iris VPU 3.3（VIDC）跑起来的记录：
`QcomIris.sys`（KMD）+ `WinQcomIrisMft.dll`（Media Foundation 解码 / 编码 MFT）+ 本机 `vpu33_4v.mbn` 固件。

## 结果摘要（2027-01-01 实测）

| 项目 | 结果 |
|---|---|
| 驱动 | `QcomIris.sys`（2.6.5.1，约 142 KB 未签名）：`GET_INFO ok=1 state=2 init_rc=0 fw_rc=0`，fw `14:video-firmware.3.4-aca23f18…` |
| 绑定 | 软件设备节点 `ROOT\MEDIA\0000`（HWID `ROOT\QCOMIRIS`，class MEDIA）→ 无中断资源 → 驱动自动 `poll_mode=1`（`IRIS_IRQ_CONNECT=0xC0000001`） |
| 解码自检（`iris_verify.exe`） | `OPEN_SESSION ok=1 out=128x128`；`DECODE_H264 ok=1 status=0 out=128x128 crop=128x128 bytes=24576 depth=8 frames=1 irqs=8`；`NV12_VERIFY nonzero=24576/24576 y_avg=116 u0=166 v0=95 fnv=0xE9C2BDC5` |
| MFT 枚举 | `MFT_ENUM: H264=2 HEVC=2 VP9=2 AV1=2`（含本 MFT 的 decoder） |
| 系统级 MF 硬解 | `IMFSourceReader`（`MFCreateSourceReaderFromURL`）解 640×360 H.264 MP4：`400` 帧，`984 ms`；同期驱动日志 `IRIS_OPEN: slot=1 codec=0 640x360` → 确实是 QcomIris MFT 在解 |
| 硬编 H.264 | 640×360 NV12 ×30 帧 → `out_samples=30 bytes_out=191,076`；`H264_NAL: SPS=1 PPS=1 IDR=1 OTHER=29`；回解 `30` 帧（`first_y_avg=138`） |
| 硬编 HEVC | 640×360 NV12 ×30 帧 → `out_samples=30 bytes_out=206,750`；`HEVC_NAL: VPS=1 SPS=1 PPS=1 IDR=1 OTHER=29`；回解 `30` 帧 |
| 封 MP4 可播放 | 把硬编 H.264 裸流封成 MP4（`avcC` + 4 字节长度前缀）后用 SourceReader 解：`30` 帧 / `109 ms` |
| 注册表 | CLSID `{7A85501D-3C14-4F90-B217-5348454E4701}`（decoder）/ `{…-4702}`（encoder）→ `System32\WinQcomIrisMft.dll`；`MediaFoundation\Transforms\Categories` 下 decoder `d6c02d4b-…`、encoder `f79eac7d-…` |

### 补充验收（2027-01-01 03:1x 补测）

| 项目 | 结果 |
|---|---|
| D3D11VA 桥（`WinQcomIrisMft.dll` 导出 `QcomIrisD3d11VaCreateVideoDevice` / `…CreateVideoContext` / `…CreateOutputView` / `…ReleaseOutputView`；其 vtbl 与 `d3d11.h` 的 `ID3D11VideoDevice` / `ID3D11VideoDecoder` / `ID3D11VideoContext` 槽位对齐） | 设备报告 7 个 profile（H.264 VLD NoFGT/FGT、HEVC VLD Main/Main10、VP9 P0/10-bit P2、AV1 P0）；`CheckVideoDecoderFormat(NV12)=1`；config count=1（`ConfigBitstreamRaw=2`、`MinRenderTargetBuffCount=4`）；`CreateVideoDecoder` hr=0。H.264 640×360：30/30 AU 解出（首帧 640×384 stride 对齐、crop 640×360、NV12 depth 8、pixlen 368,640、nonzero 353,170、y_avg 138），32 ms；HEVC 640×360：30/30（pixlen 368,640、nonzero 368,539、y_avg 138），31 ms |
| 10-bit HEVC（P010 输入 → HEVC Main10） | 编码 `enc10`：30 帧 → `out_samples=30 bytes_out=662,235 elapsed_ms=125`，`HEVC_NAL: VPS=1 SPS=1 PPS=1 IDR=1 OTHER=29`；回解：`STREAM_CHANGE → 640x360 subtype 30313050-0010 (P010)`，`DEC_DONE frames=30`（110 ms） |
| 4K 3840×2160（30 帧；编码耗时含测试工具在 CPU 上现填合成帧） | 编 H.264：30 帧 2,288,338 B / 1,203 ms（≈25 fps）；编 HEVC：30 帧 1,752,757 B / 1,125 ms（≈27 fps）；解 H.264：30 帧 / 328 ms（≈91 fps）；解 HEVC：30 帧 / 563 ms（≈53 fps）；回解首帧 y_avg 138、非零 ≈8.29M/8.29M |
| 系统播放器 | 注册表 `.mp4 → WMP11.AssocFile.MP4` 指向 x86 legacy `wmplayer.exe`：Session 1 启动后 2 s 内进程即退出（对照组标准 H.264 `sample360.mp4` 同样如此，Application 日志无记录）→ WoA 上 legacy WMP 自身环境问题，与编解码无关。可播放性由 MF SourceReader（含封 MP4 后解 30 帧）与 D3D11VA 桥回解证实；ARM64 的 `Microsoft.ZuneMusic`（Media Player）包存在 |

## 硬件事实（从 OPD2404 stock DT 核对）

- `/soc/qcom,vidc@aa00000`：`qcom,sm8650-vidc-v2`，reg `0x0aa00000` len `0xf0000`，`interrupts = <0 174 4>`（SPI 174）
- `clock-controller@aaf0000`（VideoCC）、`rsc@17a00000`、`aop_cmd_db_region@81c60000`（0x20000）、`video_region@9bb00000`（8 MB）
- Apps SMMU `apps-smmu@15000000`：`non_secure_cb` SID **0x1940**、`non_secure_pixel_cb` SID **0x1947**（`iommus = <&apps_smmu 0x1940 0>, <&apps_smmu 0x1947 0>`）
- 以上与驱动常量（`QcomIris.c` / `Sm8650VideoCc.c`）逐项一致。

## 源码组成

- `SharkyWoA/QcomIris` @ `4e40ea7c817b02e9bc6623e0006168a5d631b88b`（KMD + MFT + IRIS 协议/SMMU 套件，AGPL-3.0）
- `deinthoedoka/TB710FU-WOA` `drivers/tb710iris/`（SM8650 VPU 3.3 覆盖层：`src/QcomIris.c`、`Sm8650VideoCc.c`、`IrisVpu33.c`、`IrisBuffers33.c`、`tools/iris_verify.c`、`install_iris.ps1`、`verify_iris.ps1`、`QcomIris.inf`、`build.sh`）
- `SharkyWoA/SM8550Kit`（`include/` 头文件）

## 固件：必须是「本机签名」的 `vpu33_4v.mbn`

SM8650 的 Iris 固件是 **vendor-signed**（主线 `sm8650.dtsi` 注释："IRIS firmware is signed by vendors, only enable on boards where the proper signed firmware is available"）。
实测：

- 先拿别家（Meizu M2381）的 `vpu33_4v.mbn`（2,241,128 B）→ 驱动日志 `IRIS_FW_LOAD: rc=0xFFFFFF9B scm_x0=0xFFCFFFBB`（`PAS_INIT_IMAGE` 被 TZ 拒），`state=1`
- 换 **OPD2404 自己的** `/vendor/firmware/vpu33_4v.mbn`（2,339,528 B，sha256 `2e65c42b2d5f0ee805c6271de42e4f924756814bb640ee6e94ec15b57a5109e5`）→ `IRIS_FW_LOAD: rc=0`，`state=2`，fw 版本 `14:video-firmware.3.4-…`

部署位置：`C:\Windows\System32\drivers\tb710iris\vpu33_4v.mbn`（源代码里写死的路径 `\??\C:\Windows\System32\drivers\tb710iris\vpu33_4v.mbn`）。

## 构建

环境：Ubuntu VM（clang-21 / lld-link-21 / llvm-dlltool-21 / llvm-readobj-21）+ llvm-mingw 20261117（ARM64X + i686）。

- **KMD**：按 `build.sh` §2 用 `clang --target=aarch64-pc-windows-msvc -ffreestanding …` 逐个编译 + `lld-link /DRIVER:WDM …`；需先用 `llvm-dlltool -m arm64` 从 `ntoskrnl.def` 生成 `ntoskrnl.lib`。产出 `QcomIris.sys` 142,336 B（sha256 `cc427b6e37ea868c0b547b07ff7f51a75c4e5f43edfffa1f727d99f3d15b97d1`，未签名）。
- **MFT**（按 upstream CI 配方）：
  - `aarch64-w64-mingw32-clang -marm64x -shared -O2 … mft/WinQcomIrisMft.c mft/WinQcomIrisMft.def -static-libgcc -Wl,--subsystem,windows -lkernel32 -o WinQcomIrisMft.dll`（192,512 B，ARM64X）
  - `i686-w64-mingw32-clang -shared … -Wl,--kill-at -Wl,--enable-stdcall-fixup … -o WinQcomIrisMft_x86.dll`（83,456 B）
- **iris_verify.exe**：用 `aarch64-w64-mingw32-clang -O2 -fno-builtin -nostartfiles -Wl,-e,mainCRTStartup -I<QcomIris>/kmd -I<QcomIris>/tools tools/iris_verify.c -lkernel32`。
- host tests（`build.sh` §1）：全 PASS（含 `sm8650_vpu33_host` 用真固件 MDT 自检 span=0x700000 meta=5404 segs=20、HFI Gen2 encoder AVC/HEVC、encoder MFT、d3d11va bridge、mmu_host 等）。

> 踩坑：先用 clang-21 + lld-link 编过纯 ARM64 的 freestanding DLL / exe（即使加了 `-funwind-tables` 生成 `.pdata`），在平板上 `LoadLibrary` 返回 `193`、运行 `0xC000007B`；改用 llvm-mingw（ARM64X / x86 + UCRT api-set）的产物后 `regsvr32` 返回 0、一切正常。原因未深究，复现时直接走 llvm-mingw。

## 安装

1. 拷贝 5 个文件到平板：`QcomIris.sys`、`QcomIris.inf`（上游 4e40ea7 的 INF，`DriverVer` 改为 `12/31/2026,2.6.5.1`）、`WinQcomIrisMft.dll`、`WinQcomIrisMft_x86.dll`、`vpu33_4v.mbn`。
2. 用本机已受信的测试证书（`CN=OPD2404-WoA-GPU-TestSign`）`Set-AuthenticodeSignature` 签 `QcomIris.sys` + 两个 MFT，再 `New-FileCatalog` 生成 `QcomIris.cat` 并签名。
3. `SetupDiCreateDeviceInfoW` 建 root 设备（class `MEDIA`、HardwareID `ROOT\QCOMIRIS`、FriendlyName "Qualcomm SM8650 Iris v3.3 Hardware Video Decoder & Encoder"）→ 实例 `ROOT\MEDIA\0000`。
4. `pnputil /add-driver QcomIris.inf`（oemXX.inf）+ `UpdateDriverForPlugAndPlayDevicesW(ROOT\QCOMIRIS, …)`。
5. `regsvr32` System32 的 ARM64X MFT + `SysWOW64\regsvr32.exe` 的 x86 MFT（`DllRegisterServer` 写 CLSID 的 InprocServer32 并 `MFTRegister` 到 `MFT_CATEGORY_VIDEO_DECODER` / `MFT_CATEGORY_VIDEO_ENCODER`，friendly name 是源码里的 "Qualcomm SM8550 Iris v3 Hardware Video Decoder/Encoder"）。

注意：

- `PnpLockdown=1` 下 `C:\Windows\System32\WinQcomIrisMft.dll` 不能被普通 Copy-Item 覆盖（拒绝访问）。更新 MFT 时把 INF 的 `DriverVer` 递增后重新 `pnputil /add-driver`，让安装器（SYSTEM）去覆盖。
- 驱动日志：`C:\Users\Public\tb710_iris.log`（`IRIS_SMMU` / `IRIS_IRQ_CONNECT` / `IRIS_FW_LOAD` / `IRIS_CORE_INIT` / `IRIS_OPEN: slot=1 codec=0|1 WxH` / `IRIS_CORE_DEINIT`）。
- ROOT 节点没有中断资源，驱动走 `poll_mode=1`（adaptive polling，空闲掉电 `IRIS_CORE_DEINIT: idle power-off ok`）。要中断驱动可在 caihong SSDT 里加一个 `Memory32Fixed` + `Interrupt(ResourceConsumer, Level, ActiveHigh, Exclusive) {174}` 的节点并把 HWID 加进 INF。

## 用户态测试工具（自写，本机验证用）

- `mf_iris_test.exe`（C，llvm-mingw，链接 `-lmfplat -lmfuuid -lmfreadwrite -lole32`）：
  - `enc h264|hevc <out> [w h frames]`：`CoCreateInstance` 本 encoder CLSID → `SetOutputType(H264/HEVC)` + `SetInputType(NV12)` → `ProcessInput`/`ProcessOutput` → 落 Annex-B；打印 SPS/PPS/IDR 统计
  - `dec h264|hevc <in> w h`：本 decoder CLSID，处理 `MF_E_TRANSFORM_STREAM_CHANGE`；HEVC 按 `first_slice_segment_in_pic_flag` 切成 AU 逐帧喂入
  - `sr <file.mp4>`：`IMFSourceReader`（`MFCreateSourceReaderFromURL`）→ `SetCurrentMediaType(NV12)` → 统计帧数 / 字节数 / 首帧非零数 / 耗时
- 测试素材：一份 640×360 H.264 MP4 样本（解码 400 帧），以及用本机 encoder 编出的 `enc_h264.264` / `enc_hevc.265`；`enc_h264.264` 用一段最小 MP4 封装脚本（`avcC` + 4 字节长度前缀 + `stbl` 单 chunk）封成 `enc_h264.mp4` 后经 SourceReader 解码 30 帧。

## 已知限制 / 待办

- 目前是 **poll_mode**（无中断）；4K 30 帧编 ≈25–27 fps / 解 ≈53–91 fps（含测试工具 CPU 合成帧开销，非严格基准）。
- 已验证 8-bit NV12 与 10-bit P010（HEVC Main10）编码，及 4K 3840×2160 编/解；D3D11VA 桥的零拷贝 `IMFDXGIBuffer` 纹理路径在设备上未单独跑（VM host 单测 `d3d11va_bridge_host` 通过；设备上验证的是桥的 COM 接口 + 内存输出 view）。
- 固件必须来自本机 Android 的 `/vendor/firmware/vpu33_4v.mbn`（不同厂商签名的不能过 TZ）。
- 驱动 / MFT 用本地测试证书签名（与 GPU / 触摸驱动相同的流程）。
- MFT 源码里的显示名为 "SM8550 Iris v3 …"（上游字符串，未改）。
