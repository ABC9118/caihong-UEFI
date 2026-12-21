# stage3-drivers — 自制 Windows 驱动工装（caihong）

配套评估文档：`docs/stage3-driver-sourcing-write-assessment.md`。
结论一句话：**薄控制类驱动可自写**（探针 / HID 桥 / WDT 续命），**GPU/音频/相机主要靠移植高通 Windows 包**（骁龙 X/8cx FFU），**蓝牙居中**。本目录先把"能自写并部署"这条闭环坐实。

## 0. 本机现状（已查）
这台主机装了 **VS 2026 Community + SDK 10.0.26100 + signtool**，但 **没装 WDK**（无 `…\Include\10.0.26100.0\km`、无 `ntoskrnl.lib`/`WdfDriverEntry.lib`/`vhfkm.lib`），**也没装 VS 的 ARM64 生成工具**。→ 现在**编不了 .sys**。先装：
1. **Windows Driver Kit (WDK) 10.0.26100.0**（含 km 头 + KMDF 1.31 库）。
2. VS Installer → 桌面开发 C++ → 勾 **“MSVC ARM64 生成工具” + “用于 ARM64 的 C++ 地址清理器/ATL”**（提供 `vcvarsamd64_arm64.bat`）。
3. 之后 `build.bat` 才能出 `out\probe.sys`。

## 1. 文件
- `probe/probe.c`   最小 KMDF（DriverEntry + WdfDeviceCreate + D0 打日志）。证明 write→sign→load→deploy。
- `probe/probe.inf` root-enumerate `ROOT\CHPROBE`，System 类，KMDF 1.31（照 rm9 rm9hid.inf 形状）。
- `probe/build.bat` 照 rm9 `rm9hid/build.bat` 的 raw `cl/link` ARM64 法，自动探测 VS2022/2026 的 `vcvarsamd64_arm64`，缺 WDK 会明确报错。
- `probe/install-probe.ps1` 在 Windows 内建 `ROOT\CHPROBE` 设备 + `pnputil` 装驱动（照 rm9 hidinstall）。
- ESP 侧 `run.cmd` 已加 **stage 02 = probe**：把 `probe.sys/.inf/.cat/install-probe.ps1` 放到 ESP 的 `caihong\drv\`，改 `stage.txt`=02 → 设备首启即自动装探针并把状态写 `logs\probe.txt`。

## 2. 端到端闭环（装好 WDK 后）
```
主机:  cd scripts/stage3-drivers/probe && build.bat        -> out\probe.sys
       new-self-signed cert + signtool sign /n CHER...     -> out\probe.cat
       复制 probe.sys/.inf/.cat/install-probe.ps1 到 ESP\caihong\drv\
设备(自动): stage.txt=02 首启 -> install-probe.ps1 -> ROOT\CHPROBE 变 OK
验证:      Android 读 ESP logs\probe.txt -> 设备状态 OK = 闭环打通
调试:      (需 UEFI USB host 通) bcdedit /dbgsettings NET ... ; WinDbg NET 连上
```

## 3. 每个真实外设怎么落这个骨架
- **蓝牙(P1)**：`ROOT\CHBT` 或真实 `ACPI\QCOMxxxx` 挂移植的 QCOM BT 驱动；先占位设备验加载。
- **音频(P2)**：挂 ADSP + FFU 的 audio class 驱动；自写只做薄 PnP stub。
- **GPU(P3)**：DSDT 加 GPU 设备节点 + 移植骁龙 X 的 Adreno 包改 INF 硬件 ID；先 `ROOT\CHGPU` 占位验签名。
- **相机(P4)**：同上，移植 camera 栈，最难。
每个都复用同一套：本工装先通，再逐个把占位设备换成真硬件 ID + 真驱动。

> 注意：SMC(Gunyah 看门狗续命)在 MSVC ARM64 **不能内联**，需像 rm9 那样单独 `smc.asm` 汇编进 driver——留到写真实 WDT keep-alive 驱动时加。
