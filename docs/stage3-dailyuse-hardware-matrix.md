# 阶段 3/4：Windows“日用”硬件总矩阵（caihong / SM8650）

> 目标（用户）：不只是追平 rm9，**音频 / 蓝牙 / 相机 要修好**；**GPU 晚点但仍要**（以后可自写驱动）；**基带/modem 不需要**。
> 依据：rm9（同 SM8650，已做到：存储全 LUN / GOP 显示无 GPU / 触摸 HID / SPMI 键 / 电池热 / USB host+device / Wi‑Fi；**未做 GPU·音频·蓝牙·相机·modem**）；WoA-Project `windows_silicon_qcom_*`（含 Lanai=SM8650）现状。
> 本轮取证结论（C）：**WoA 的 Lanai/waipio/kona/lahaina 每个 BSP README 都写「Currently non functional → consider everything」**、Resources 空 → **SM8650 级无公开可用的 GPU/音频/蓝牙/相机 Windows 驱动**。这些是 **驱动来源问题（阶段4+）**，不是固件问题。

## 0. 分层现实
- **固件/bring-up 层**（我方能控、多数 rm9 已证）：boot、存储安全、按键、GOP 显示、USB PHY、ACPI、看门狗、可逆启动 —— 阶段3。
- **Windows 驱动层**（受高通/生态制约）：GPU、音频、蓝牙、相机、传感器、真调频 —— 阶段4+，**先决是拿到/改出对应 Windows 驱动**（骁龙 X/8cx FFU 泄露或移植，或自写）。
- **共同前置（无论哪个外设）**：① ESP `run.cmd` 无输入控制平面（已做）② 设备模式 USB link 连 PC（CaiHongUsbPhy 已铺 PHY，link 待做）③ **内核调试 NTDBG**（WoA Lanai `docs/NTDBG.md`）—— 迭代驱动靠这三样。

## 1. 逐子系统矩阵
| 子系统 | 日用必要 | 现状 | rm9 | 拦路 | 阶段 | recon/summary 会告诉我们 |
|---|---|---|---|---|---|---|
| 引导/BCD | 必须 | 阶段2 PE 已通；整机待定 | 有 | KEP 26300 semester（见 boot-plan §2.6） | 3 | 进没进桌面 / 登录界面 |
| 存储 UFS | 必须 | 已开；SanPolicy=4 已烘；WP 钩子就绪 | 有(全 LUN) | LUN 拓扑 dump 定 WP 掩码 | 3 | 各盘 IsOffline/ReadOnly + 分区 GPT GUID |
| 电源/音量键 | 必要 | 已实现(CaiHongSpmiKeys) | 有 | 验 ConIn→bootmgr | 2/3 | — |
| 显示 GOP | 必要(出画面) | 已在出图 | 有(CPU渲染) | 面板 NT35652 分辨率核对 | 3 | 当前显示驱动=固件 GOP？ |
| 触摸 | 必要 | 无 | 有(VHF RM9HID) | 定触控 IC/总线 + 路线甲/乙 | 4 | Display/HID/触控设备 枚举 + 问题码 |
| **Wi‑Fi (WCN7850)** | 必要 | 无 | **有**(PCIe) | PCIe/MCFG/IORT + Qcom 驱动 | 4 | NIC/WiFi-ctrl 枚举、PCIe 设备数 |
| **音频 (WCD/ADSP)** | **要求** | 无 | **无** | **需高通 Windows 音频驱动（WCD9385+AudioReach/WSA）**，SM8650 无公开 | 4+ | SoundDevice/Audio-PnP 枚举、是否有驱动 |
| **蓝牙 (WCN7850/UART)** | **要求** | 无 | **无** | 与 Wi‑Fi 同芯片；需高通 BT 驱动 + 固件载波 | 4+ | Bluetooth PnP 枚举 |
| **相机 (IPU/CCI/传感器)** | **要求** | 无 | **无** | **最难**：高通 Windows camera 栈(IPU 固件+CCI+sensor driver)，SM8650 无公开 | 4+ | Camera/ISP 枚举 |
| 传感器(IMU等) | 加分 | 无 | 无 | 驱动 + ACPI | 4+ | Sensor 类枚举 |
| **GPU (Adreno 750)** | 想要(可晚) | 无 | **无** | **无公开 A7xx Windows 驱动**；小新线索待核；可能自写 | 4+/后 | GPU 枚举 + 有无驱动 + PnP ID |
| 电池/热 | 必要 | 无(仅精简 DSDT) | 有(ACPI+ADSP) | pmic_glink 电池 + TSENS + DSDT | 4 | Battery/Thermal 是否有值 |
| CPU 调频 | 加分 | 无 | 软 governor | Win PPM 不加载→需 driver | 4 | — |
| modem/基带 | **不需要** | — | — | **排除** | — | — |
| USB host 键鼠 | 加分 | PHY 已铺(CaiHongUsbPhy) | 有 | dwc3 host 序列 + 已有 XhciDxe | 4 | USB-ctrl/kbd/mouse 枚举 |
| 可逆回 Android | 安全 | 设计未定 | A/B 槽 | 单/双 boot、BCD | 3 | 现 boot 布局 |

## 2. 对“音频/蓝牙/相机要修好”的诚实评估
- 三项和 GPU 同属**驱动来源**卡点：SM8650 无公开 Windows 版高通驱动；rm9 也没做。可行路径只有：
  1. **提取/移植**：从**已出 Windows 的高通设备 FFU**（骁龙 X 系笔记本、8cx/Surface）扒对应 Windows 驱动，改 INF/硬件 ID/固件依赖，往 caihong 移植。音频/相机栈跨 SoC 差异大，风险高；蓝牙(WCN 系列)相对最可能成。
  2. **社区推进**：盯 WoA-Project Lanai BSP 是否开始有功能项（现全 "non-functional"）。
  3. **自写**：GPU（用户已接受“以后自写”）；相机/音频自写不现实。
- **结论排序（按可行性）**：蓝牙（同 Wi‑Fi 芯片，最可能）> 音频（有 FFU 驱动可试）> GPU（无公开驱动，靠小新线索/自写）> 相机（最难，栈最重）。
- 但**前提是先有一个能进桌面、能自动跑 run.cmd、能连 PC 内核调试的 Windows**——所以阶段3（boot+存储+控制平面）照旧是地基，先把 recon 环跑起来拿到设备枚举，才能判断每项到底缺驱动还是缺枚举。

## 3. 可离线继续做（不需设备）
- ✅ **recon 扩展**（本轮，A）：一次首启抓全上面所有分类 → `summary.txt` 直接给“日用缺口”。
- ✅ 本矩阵（B）。
- ✅ **设备模式 USB link 骨架**（接 CaiHongUsbPhy：dwc3 gadget + VID 1209 function + PC 端 rm9link 式脚本）——驱动/GPU 迭代的关键通道。
- ⏳ **NTDBG 内核调试**接入方案（WoA Lanai docs/NTDBG.md：过 USB function 或串口），为写/调驱动铺路。
- ⏳ ACPI（IORT/MCFG/ITS/battery/thermal）为 Wi‑Fi/音频/相机的设备描述预备（值待 dump）。
- ⏳ 顺着“联想小新 8 Gen 3 驱动 GPU”找作者/仓库/所用驱动包（C 的后续）。
