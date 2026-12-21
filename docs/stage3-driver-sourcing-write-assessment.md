# 阶段 4：外设驱动 —— 移植 vs 自写 评估（caihong / SM8650）

> 用户目标：音频/蓝牙/相机必须修好；GPU 仍要（可晚/可自写）；modem 不需要。
> 依据（一手）：rm9 `drivers/{rm9hid,dbgcap,rm9io,rm9irq}`（**已自写 KMDF 驱动**，见 `rm9hid/build.bat`、`dbgcap/smc.asm`）；WoA `windows_silicon_qcom_lanai/docs/NTDBG.md`（**WinDbg NET over USB** 调试法）+ `RawPLATIDs.md`（pineapple=SM8650 有 audio/camera/gpu/kiwi‑bt/sde 各节点）。

## 0. 驱动开发闭环（已确认可行的工装）
- **构建**：VS2022 + WDK `10.0.26100` + KMDF `1.31`（+ VHF 用于 HID）。rm9 直接用 `cl /kernel … /DKMDF…` + `link /DRIVER:WDM /SUBSYSTEM:NATIVE /ENTRY:FxDriverEntry … /MACHINE:ARM64` 出 `.sys`，**不需要 VS 工程**。我们照抄这套即可自建编译环境（主机侧）。
- **签名/加载**：无 EV 证书 → **测试签名**：`bcdedit /set {default} testsigning on`（固件 SecureBoot 已关，满足 NTDBG 前提）。
- **部署**：经 ESP 控制平面 `run.cmd` → `pnputil /add-driver` + `UpdateDriverForPlugAndPlayDevices`（rm9hid 的 `hidinstall.ps1` 即此法），root-enumerate 一个 `ROOT\CHxx` 设备挂自制驱动。
- **调试（关键前置）**：`bcdedit /store BCD /dbgsettings NET BUSPARAMS:1 KEY:… PORT:50000 NODHCP` + `{default} debug on` → **WinDbg 过 USB 内核调试**，而 **USB 走的是 UEFI 的 XHCI 栈**（NTDBG 明说"Windows will use said UEFI's USB protocol"）→ 所以 **CaiHongUsbPhy + 主机态 XhciDxe 一旦通，才谈得上正经调驱动**。粗调可先靠 ESP run.cmd 收日志。
- **别被看门狗咬**：开发期内核挂死很常见 → 用一个 Windows 侧小驱动经 **SMC 续 Gunyah WDT**（rm9 `dbgcap/smc.asm`：GH_WDT_PING）。这跟固件 iter3.46 的 EBS ping 配套（EBS 给首段，运行期驱动接力）。

## 1. 逐子系统：架构 / 移植来源 / 自写代价 / 结论
判据：Windows 侧要么(a)**移植高通现成 Windows 驱动**（来自已出 Windows 的高通设备 FFU：骁龙 X 系笔记本、8cx/Surface），要么(b)**自写**。自写可行性看"该功能的 Windows 驱动模型有多重"。

| 子系统 | Windows 驱动形态 | 移植来源 | 自写代价 | 结论/优先级 |
|---|---|---|---|---|
| **蓝牙** | 标准 **HCI**（QCOM BT / btfm 类），跑在 WCN kiwi/7850 上，经 UART/glink 传输 | 骁龙 X/8cx FFU 的 `qcusbtcmd`/BT 驱动 + 固件 | 中：HCI 层可自写，但**固件下载+传输 bring-up 依赖高通** | **最可行（P1）**。rm9 已让同芯片 Wi‑Fi 跑通→传输/供电/时钟已在 |
| **音频** | 类驱动 + **AudioReach/SLAC 图** + ADSP(LPASS/q6/GPR) + WCD9385 codec | 骁龙 X FFU audio 包 + ADSP 固件 | 高：音频栈 + DSP RPC，几乎不可能纯自写 | **P2 移植**。先让 ADSP 起来 + 挂 FFU 的 audio class 驱动 |
| **GPU** | **WDDM**（qgx KMD + IR3 UMD/编译器 + D3D） | 骁龙 X 系 **Adreno Windows 驱动（同为 gen7/IR3 ISA，最可能适配 750）**；或某泄露包 | **极大**：命令提交/微码/D3D/WDDM，**不建议自写**；只能移植/换 HW ID/固件 | **P3 移植尝试**（你已接受"以后自写"，但现实是移植更靠谱）。小新那条线=疑似有可用包，需核实 |
| **相机** | Qualcomm Camera（IPU 固件 + CCI/I2C + sensor + IQ HAL + KS/MFT） | 骁龙 X FFU camera 栈（重，绑 SoC 固件） | 极高：HAL+ISP 固件+sensor 驱动链 | **P4 最难，纯移植且未必成**；自写不现实 |
| 显示 GOP→基础桌面 | 固件 GOP + Win 基础显示 | 已有 | — | 先这个出画面 |
| 传感器 | 高通 SLPI/QMI + sensor driver | FFU | 高 | 加分，最后 |

## 2. GPU 专章（用户最在意，但要晚做）
- **现实**：SM8650 的 Adreno 750 **无公开 Windows 驱动**；WoA Lanai BSP 全 "non-functional"。唯一公开 Windows 侧 Adreno 是**骁龙 X 系**（X Elite/Plus 的 GPU，IR3 **gen7**，与 750 同代 ISA）。
- **移植论**（最靠谱）：取骁龙 X 的 Windows Adreno 包（KMD `qgx` + UMD + GL/Vulkan），改 **INF 硬件 ID** 绑到 caihong 的 GPU（ACPI `_HID`/PCIe 设备，需 DSDT 加 GPU 节点 + IORT/SMMU 正确），并换/喂对应 GPU 固件（microcode）。风险：X 系 GPU 的电源域/时钟/寄存器基址与 750 不同，UMD 可能按 SoC 分支 → 未必直接跑，但比自写可行得多。
- **自写论**（远期）：IR3 有开源（Mesa/freedreno 的 turnip）作**语义参考**，但那是 Linux/Android 的 Vulkan，**不能搬到 Windows WDDM**；自写 Windows WDDM UMD=重造 Mesa 量级，**不现实**，除非只做极薄的 D3D 软件转发（那就等于没 GPU）。→ 结论：**GPU = 移植优先，自写基本排除**；小新线若坐实则可能拿到现成 750 包。
- **前置**：GPU 驱动调试强依赖 WinDbg-over-USB（§0）→ 又回到"先打通 UEFI USB host"。

## 3. 依赖链与推进顺序
```
UEFI USB host 通 (CaiHongUsbPhy + XhciDxe + dwc3 host 切换/供电)
   → WinDbg NET 内核调试可用
      → 逐个外设：先 root-enumerate 占位设备 + 自制小驱动验证加载/签名/SMC 通道
         → 蓝牙(移植 QCOM BT) → 音频(挂 FFU audio class + ADSP) → GPU(移植 qgx) → 相机(移植 camera)
```
配套：固件侧需给每个外设补 **ACPI 设备节点 + 中断(IORT/ITS) + 时钟/电源(RPMh)** 描述（DSDT），这些是**我能离线先写模板、值待设备 dump** 的部分。

## 4. 我现在可离线继续做（不需设备）
1. 搭**主机驱动工装**：一个 `tools/drv/` 最小 KMDF ARM64 hello-driver + `build.bat`（照 rm9hid）+ 测试签名 + 经 run.cmd 安装的端到端脚本 —— 证明我们的"写驱动"闭环能跑通，先做个 `ROOT\CHPROBE` 假设备（不碰真硬件，纯验签名/加载/部署链）。
2. 写 **WinDbg-over-USB 启用**的 BCD/固件侧要点 + host 端配置清单（据 NTDBG）。
3. 起草**每个外设的 ACPI 设备模板**（GPU/BT/Audio/Camera 的 `_HID/_CID` + `_CRS` I2C/GPIO/中断），值留占位，等 recon/dump 填。
4. 深挖**骁龙 X 的 Adreno/Audio/BT Windows 驱动包结构**（哪些 .sys/.dll/firmware、INF 里的 HW IDs），为移植定位替换点；并再试找小新来源。

## 5. 一句话诚实评估
**四个外设全是"驱动来源"问题，不是固件问题**：能自写的只有"薄控制类"（如 WDT/探针/HID 桥，rm9 已示范）；GPU/音频/相机**必须靠移植高通 Windows 包**（最可能来自骁龙 X/8cx FFU），蓝牙介于两者之间。**先打通 UEFI USB→WinDbg 这条开发命脉**，其余按 蓝>音>GPU>相 攻。
