# 联想小新 TB710FU 资料包 · 全量分析

分析对象：工作区 `厂商\联想小新\`（仓外本地独有；12 个文件，703.4 MB）
解压工作区：`%TEMP%\qwenwork\patches\p1..p11`（90 个文件）、`%TEMP%\woa-all\woa-drivers`（2734 个文件，370.9 MB，已排除 wdk-26100 的 7243 项）
时间：2026-12-21 · 目标机型对照：caihong（OnePlus Pad Pro OPD2513 / SM8650 / 16 GB LPDDR5X / 3000×2120 144 Hz）

> 说明：本包作者的原机是 Lenovo 小新 Pad Pro GT（TB710FU，同 SM8650，面板 3200×2000）。文档里所有数值都是**他那台机器**的实测值；本项目一律按「机制可复用、数值必须换成本机真值」处理。
> 另外：本项目仓库文档提到的 `acpi/ref/Lenovo-TB321FU-WOA-DISK0-To-EMMC-*.img`（4.28 GB）**不在本机**，只在原作者路径里；本机存在的只有已提取出来的 `acpi/ref/Lenovo-TB321FU-DSDT.dsl`。

---

## 1. 文件清单

| # | 文件 | 大小 | 内容 | 性质 |
|---|---|---|---|---|
| 1 | `1.windows usb键鼠不能用请下载到平板后执行.zip` | 35,759 | USB Host 修复（tb710batt v1.0.0.12） | 含驱动二进制+脚本 |
| 2 | `2.幽灵按键修复.zip` | 14,339 | tb710keys v1.0.0.7 | 同上 |
| 3 | `3.内存速率修复.zip` | 1,157,333 | tb710cpu v1.2.0 + **UEFI 镜像** | 含驱动+固件 |
| 4 | `4.WIFI异常断连修复.zip` | 17,852 | tb710wcn v1.0.0.4 | 同上 |
| 5 | `5.触控优化-全局视频硬解-GPU调度优化.zip` | 8,413,195 | Adreno750 + QcomIris + tb710touch + Firefox 配置 | 含 4 个驱动源码/二进制 |
| 6 | `6.蓝牙驱动导致开机加载较长时间修复.zip` | 38,403 | tb710bt | 同上 |
| 7 | `7.30-144hz五挡刷新率修复.zip` | 123,002 | Adreno750 KMD | 同上 |
| 8 | `8.自动亮度与平滑调光修复.zip` | 144,471 | tb710sensors + Adreno750 | 同上 |
| 9 | `9.充电触控断触修复.zip` | 135,888 | tb710touch v1.0.0.5+ | 同上 |
| 10 | `10.原生CPU调频与GPU占用率修复.zip` | 11,641,484 | tb710pep + Adreno750 + **UEFI 镜像** + Vulkan 两个 DLL（37 MB） | 最大 |
| 11 | `11.CPU与GPU调度流畅度深度优化补丁.zip` | 289,495 | tb710pep/tb710touch/Adreno750/tb710boost.exe | 收尾 |
| — | `woa初版驱动.zip` | 715,530,683 | 全部驱动源码 + 工具链 + 5 个上游参考工程 + WDK | 资料主体 |

补丁包内**没有截图/视频**（早期文档里提到的 PNG 证据实际不存在于这批 zip 中）。

---

## 2. 十条最重要发现（按对本项目的价值排序）

1. **`mu-p1-win11.bin` 是一个 4 MB 的 UEFI 固件卷（FV），不是磁盘镜像。**
   证据：`0x98` 处 `_FVH`、含 `DxeCore`、ARM64 机器码、PE 段名 `.text/.rdata/.pdata/.reloc`。它是作者自己编的 Mu-Silicium UEFI 镜像，放在平板的 **`EFI\WOA\mu-p1-win11.bin`**（卷标 WOA 的分区）里，补丁脚本直接覆盖这个文件来改 UEFI 行为（p3 改 SMBIOS Type 17 MT/s、p10 加 PPTT），并自动备份为 `.bak-pre-ddr`。
   两个副本内容不同：p3 = `EE45094A56F0857FF04A0508C4442FB0DCAE21D16413558F8A35D1BB671CDA54`（文件 MD5 `C07E72…`），p10 = `75EEEE15EC9ABA8CF21FBFF4E5B330BC87491BEBA33D22167A7E636EC80F6851`（MD5 `2852C7…`）。
   **对我们的意义**：作者用「换 UEFI 文件」而不是重刷分区的方式迭代固件，这正对应我们 Actions 出 `.img` + `fastboot boot` 的路线；也说明这个镜像里可能有 TB710FU 的 ACPI/触控上电实现，值得在 CI 上用 `uefi-firmware-parser`+`iasl` 拆一遍（本地不装 iasl，按项目规矩走 CI）。
2. **触摸根因基本锁定：参考驱动完全不开时钟。** `tb710touch.c` 里出现过的物理常量只有 `0x00A90000`（GENI SE4）、`0x0F1A1000`（TLMM GPIO161）、`0x0F1A2000`（GPIO162）——**没有任何 GCC / RPMh / CX-MX / 复位相关写操作**，只做 `SeReinit` 配 SE 自身寄存器（如 `SE_WR(0x48, (sclkDiv<<4)|1)`）。也就是说它**假定 UEFI 已经把 QUP1 SE4 的时钟/引脚复用打开**。TB710FU 能通是因为作者的 UEFI 里做了这件事（联想 DSDT 里那个 `GPNT36532` 节点就是 UEFI 侧触控的证据）。我们 caihong 的 UEFI 从没碰过 SE4 → 驱动读到的是未上电的 SE → 触摸自然无反应，也不会崩。
   正确做法（下一步）：在 caihong UEFI 里用 **QUPFirmware 协议**（XBL/ABL 提供，不受我们已知的 XPU 时钟锁限制）把 SPI SE4 取到并配置为 master，TLMM 配 CS/SCLK/MOSI/MISO + GPIO161 复位，且 **ExitBootServices 时不关掉**；Windows 侧直接沿用已移植好的 `caihongtouch.sys`。
3. **RPMh TCS 基址有了实测值**：`tb710cpu.c` 使用 `0x17D90000 / 0x17D91000 / 0x17D92000 / 0x17D93000 / 0x17D94000`（APPS RPMh 的 DRVC/DRV2 区），补丁 3/11 靠它做「CMD-DB + DRV2 TCS」直接给 MC0/SH0 投票拉 DDR 到 4224 MHz（8448 MT/s）。这是 SM8650 平台通用的地址，可作为我们以后写 PEP/DDR 调频的起点（仍需在 caihong 上验证）。
4. **WCN7850 的 MBI 地址与本机完全一致**：`tb710wcn.c` 里出现 `0x17110040`（+ 设备 ID `17CB`），与我们 caihong 的 PCIe `01:00.0 17cb:1107` + MBI `0x17110040` 相同 → 说明 Wi-Fi/BT 那条路的**寄存器层移植成本很低**，主要工作在 INF（MSI 重映射/桥）与固件目录。
5. **`upstream-ref/oneplus-open-windows` 是同类项目的完整工程文档**，比联想包更有方法论价值（OnePlus Open，SM8550/Adreno740）。其中：
   - `docs/DISPLAY.md`：MDSS/MDP 基址 `0x0AE00000`（hw id `0x90000001`）、VIG0/VIG1 在 MDP `+0x5000/+0x7000`、CTL0 `+0x16000`（flush 位 VIG0=0/VIG1=1/CTL=17）、**apps SMMU 基址 `0x15000000`，SMR4→CB4，CB4 `SCTLR=0xE0` 旁路**；它的做法是自己给 CB4 建 stage-1 页表（2–4 GiB 用 1 GiB 块恒等映射保住 boot framebuffer，然后开翻译），再把 DWM 的 BO 逐页映射进 IOVA `0x10000000 + n*32 MB`，出错就回退到拷贝路径。这套「接管 CB + 恒等映射」的思路正好回答我们「Adreno/显示要真跑起来必须先过 SMMU」的问题。
   - GPU DCVS：GMU 只在收到 **HFI 30** 投票时改频；档位 index 1..8 = **124.8…615 MHz**；GMU core 窗口 `0x03D6A000`；有自检（220 MHz 来回）与失败即关闭策略。
   - 120 Hz：bootloader 把面板留在 120 Hz，靠 INTF1 帧计数 `+0x0AC` 对 19.2 MHz 计数 `+0x214` 实测刷新率；>655.35 MHz 的时序必须用 **EDID DisplayID 1.3 Type I**（基础 EDID DTD 表达不了）。
   - 另有 `OpenPanelBl`（背光，含 `mdp_probe.c`/`cb4_probe.c` 只读探针）、`OpenUsbHost`、`OpenCpuPerf`（EPSS 调频，空闲 307/499/595 MHz）、`OpenWcnSleepClk`（**WCN 睡眠时钟**——我们 Wi-Fi 大概率也要踩）、`OpenChargerKeeper`（GLINK/SMEM 充电信道，69 KB driver.c）、`OpenBtTransport`+`OpenBtUart.asl`（UART 蓝牙）、`OpenAudio`（AudioReach portcls）、`goodix/`（Go 写的 GT9966 协议）、`turnip-wddm`、`topazgpu-opt2`。
   - `docs/TOUCH.md` 的教训值得抄：**校验和错的帧要「丢弃并继续轮询」，不能当致命错误**；启动准入不要一次性闭锁（否则一次观测失败就永久拒绝）；`RESP_DATA`（`0x17A20D44`）是历史值不能当基线判据；「会话中止后 RPMh 供电票没释放（PMIC 状态 `0xC7`）」是它没解决掉的坑。
6. **`wcn7850/` 是完整 Wi-Fi 固件目录**：`wlanfw20.mbn` 6,094,912 B、`regdb.bin`、20+ 个 `bdwlan*.e??/.elf` 板级 BD 文件（含 `bdwlan_wcn785x_2p0_ncm825_*.elf` 各国/regdomain 变体）、`qcwlanhmt8380.inf`（91 KB 原版 INF）、`qcwlanhmt8380.cab`/`qcwlanhmt_ext8380.cab`，以及 **`patch_qcwlan.py`（17.5 KB）**——脚本化改 INF 的做法可直接复用（我们做 caihong 版时不必手工改 91 KB INF）。
7. **`upstream-ref/UEFI-sheng/AcpiTables/SSDT_Sheng.asl` 的设备表**（同一代高通，纯 `Memory32Fixed`+`Interrupt` 风格、无 `_CRS` 资源依赖）：`QCOM0740`（GPU）、`NVTK3653`（触控）、`NANO8030`、`QCOM7850`（WCN）、`SHNG0001/2/3/4/5/6/7/8/9`、`QCOM85B0`；出现的基址 `0x60000000`、`0x00898000`（= 我们 caihong 的 BT UART 基址！）、`0x008C0000`。注意 `SHNG0008` 就是 Iris/VPU 一类节点（与我们 `QcomIris` 的 `TB710VPU/SHNG0008` 命名同源）。**结论**：这类节点全部走「设备只声明寄存器+中断，驱动自己直连硬件」的路子，不需要高通的 SPI/GPIO 类驱动——与我们的 `SSDT_input`/`SSDT_gpu` 设计一致。
8. **GPU 驱动有 5 个不同版本在流传**（p5 226,816 / p7 231,424 / p8 232,960 / p10 237,056 / p11 242,176 字节，INF 都是 `ACPI\QCOM0750`+`ACPI\TB710GPU`）→ 想复现作者最终效果必须按顺序取**最后一个**（p11）而不是初版包里的 `tb710gpu`；同理 `tb710touch.sys`：初版 274,432（p5）→ 278,528（p9/p11）。**源码与二进制不同步**（包内源码 = 初版），所以读源码 + 比对 INF 版本号才知道差了什么。
9. **`tb710gpu` 的固件文件命名规律**：`gmu_gen70900.bin`（78,588 B）、`p34100.bin`（78,588 B，两处同尺寸不同名 → 同一份 GMU 固件）、`gen70900.fw`（840,280 B，完整 microcode）。三者都在我们 caihong 的 Android 侧找到了同名文件（`/vendor/etc`/`/vendor/firmware`）→ GPU 那一步不用改固件。
10. **工具链也在包里**：`wdk-arm64/`（`lib/ntoskrnl.lib`、`hidclass.lib` + `include/*.h`）、`win-ssh/`（OpenSSH-ARM64 + 安装脚本，**没输入设备时远程调试的关键**——建议我们下一版 PE 直接把 OpenSSH 烤进 boot.wim，这样就能用电脑敲命令而不是靠屏幕拍照）、以及 `s23-windows-11`（SM8550 的 Windows 工程，含 `s23touch/s23keys` 与 tb710touch 同源、`SSDT_Sheng.asl`）。

---

## 3. 11 个补丁逐条解析

### 补丁 1 — Windows USB 键鼠不能用（tb710fu-usb-host-fix-20261212，13 文件）
- **现象**：打完电池驱动后 USB Host 口失效，键鼠不能用。
- **根因（作者原文要点）**：`tb710batt` 的 PM8550B Charger 初始化写 GPIO Dump Mode(0x7C8)、DP/DM 放电(0x7CC=0x03)、Pull-Kick(0x7D0=0x03)、Discharge(0x7D4=0x01) 后，把 **eUSB2 Reposition(0x7FD)** 按 `bq256xx_charger_reusable_init` 清零——而 Windows WoA 的 PCIe/USB Host 路由依赖 eUSB2 repeater 保持复位态，清 0 后 HS USB 枚举失败。
- **修复**：新增 `PMIB_eusb2_repeater = 0x15E8`，在 `HmsApplicationPowerOn()` 末尾写 `0xA5 → bit[3:2]=0` 保持复位（不动 bit4）。
- **脚本链**：`FIX_USB.bat` → `fix_usb.ps1`（停服务→替换→`pnputil /enum-devices /class USB` 核对；自动装 `devpapi/DevCon.exe`）。
- **对 caihong**：机制通用（**任何写 PMIC charger 的驱动都不能碰 eUSB2 repeater**）。注意我们的 UEFI 侧也没有 USB Host（`CaiHongUsbPhy` 因 XPU 撤销），所以这条要等到 Windows 侧 USB Host 打通才用得上；但「0x7FD 禁区」这条现在就要写进我们的 battery 驱动设计约束。

### 补丁 2 — 幽灵音量条（tb710keys v1.0.0.7）
- **根因**：电源键实例 `ACPI\TB710001` 与音量键实例 `ROOT\TB710KEYS` 两个轮询线程**无锁并发**访问同一 SPMI Observer 通道，且 ACPI 实例多余轮询 PM8550 GPIO6；冲突时 PON 的 **0x10** 串入 GPIO6 读数 → 误判音量加。
- **修复**：① SPMI Observer 读取加全局自旋锁串行化；② ACPI 实例不再读 GPIO6；③ 校验 GPIO6 `RT_STS` 高 7 位保留位，丢弃 0x10 等异常值；④ 日志偏移改原子递增。免重启生效。
- **对 caihong**：机制通用（我们 UEFI 已有 `CaiHongSpmiKeys` 识别 PON APID=533 / GPIO6 APID=559）。做按键/电池时：**多实例必须加锁 + 校验保留位**。

### 补丁 3 — 内存速率与 DDR 动态调频（tb710cpu v1.2.0 + UEFI 镜像）
- **根因**：① Mu-Silicium 的 `DDRInfoDxe` 返回内存**时钟频率** 2739 MHz，`SmBiosTableLib` 未按 DDR 规范 ×2 换算 MT/s 就写 SMBIOS Type 17 → 任务管理器显示 2739；`MaxSpeed` 只取频表最后一项（未判启用槽）→ 异常显示 3。② UEFI 交接后硬件停在标称 2736 MHz（5472 MT/s），Windows 侧无 PEP/BWMON，`tb710cpu.sys` 只调 CPU/L3 不调内存 → 带宽卡在 26–28 GB/s。
- **修复**：`tb710cpu.sys v1.2.0` 新增 **SM8650 CMD-DB + APPS RPMh RSC DRV2（TCS 2）** 对 MC0/SH0 动态调频（空闲/息屏回落，负载拉满 4224 MHz = 8448 MT/s），与 TSENS 温控/省电/息屏联动；实测单线程内存拷贝 28.5→38.4 GB/s、6 线程 26.3→43.1 GB/s。同时替换 `EFI\WOA\mu-p1-win11.bin`：`SmBiosTableLib` 遍历全部启用频点并正确换算 MT/s。
- **文件**：`tb710cpu.sys` SHA256 `084C43807E9A8FC2A360941A2299F4A9F60EC888ABAB344F2B2F5B1994D18ADA`；`mu-p1-win11.bin` SHA256 `EE45094A…CDA54`；`fix_ddr.ps1` 有 `-Restore` 回滚。
- **对 caihong（已核实）**：**我们的 SMBIOS 修复方向与此完全一致**——iter3.51 的 `CaiHongSmBiosTableLib` 已写 `Speed=ConfiguredMemoryClockSpeed=8448`（DT `ddr-freq-table` 最高 `0x407400`=4,225,024 kHz → ×2），正好避开了作者踩过的 ×2 坑。后续若要动态调频，可参考它的 RPMh RSC/DRV2/TCS 组合，但**基址/位域必须按 caihong 实测重建**。
### 补丁 4 — Wi-Fi 异常断连（tb710wcn v1.0.0.4）
- **根因**：WoA 平板 Wi-Fi 频繁掉线源于三层叠加——ACPI DSDT 未描述 WCN 专属供电器件；`QCWLAN` 参数表 `S0IdleInGlobalPM=True`（强制 PCIe S0 低功耗，与 WM/WCW 链路电源管理策略冲突）；注册表 `PciAsyncEnumerate=1` 异步枚举竞态 + `AllowPortPowerManagement=1` 端口独立挂起。
- **修复**：`fix_wifi.ps1` 直接改 `.inf` 参数表（`S0Idle=FALSE`、`D3Cold=FALSE`、`Aspm=Disabled`、`PciAsyncEnumerate=0`），再改注册表（`DisableDynamicPstate=1`、电源管理处理器关端口节能、`NdisImPlatformOXMI=1`），并 `Set-NetAdapterPowerManagement -AllowComputerToTurnOffDevice Disabled`。
- **文件**：`tb710wcn.inf`/`sys`、`FIX_WIFI.bat`、`ROLLBACK_WIFI.bat`、`README.txt`。
- **对 caihong**：机制 100% 适用（同 WCN7850）。前提是先有 `tb710wcn` 那层「ACPI→PCI 资源重定向 + MSI 重映射桥」；caihong 侧还需核对 MBI（已确认同为 `0x17110040`）与供电时序（无 WCN 独立电源轨 → 必须关 ASPM/D3Cold）。

### 补丁 5 — 触控优化 + 全局视频硬解 + GPU 调度（含 4 个驱动）
- **根因**：只有 Chromium 系走“DWM 原生 GPU 缓冲零拷贝”（`DdiSwapBuffers` 直接 `HMENU` 提交、绕开 BLT 与 `DXGKCB_GDD_UPDATECONTENT` 软绘），Firefox 等仍慢；全局视频播放无硬件解码（SM8650 的 Venus 被标成 `VPU3.3`，`QcomIris` 与安卓侧同代）。
- **修复**：① `drivers/Adreno750/` 新 KMD（`Adreno750.sys` 226,816 B）+ UMD `adreno740_d3d11umd.dll`（12,251,648 B）/ x86（7,959,040 B）；② `drivers/QcomIris/`：`QcomIris.sys` 140,800 B、固件 **`vpu33_4v.mbn` 2,339,528 B**、MFT 包装 `WinQcomIrisMft.dll`(193,944)/x86(84,888)，ACPI 走 `TB710VPU`/`SHNG0008`，注册进 `ksthumb` 全局生效；③ `drivers/tb710touch/` 274,432 B 同步更新；④ `firefox/firefox.cfg` + `autoconfig.js` 给 Firefox 开 WebRender/GPU 路径。
- **对 caihong**：先确认本机有无 Venus/VPU 节点（我们尚未验证，属于「视频硬解」这条独立线）；UMD/KMD 是联想机型适配过的版本，移植时需要把面板/时钟常量换掉。

### 补丁 6 — 蓝牙导致开机加载时间长（tb710bt）
- **根因**：`BTHUSB` 固件下载同步阻塞：`Wmimssvc`/`bthport` 要等 `hmtbtfw20.tlv`（约 2 MB）下载完，冷启动 `DriverEntry` 占 31.8 s。
- **修复**：`fix_bt.ps1` 16 KB 把固件下载改**异步**（`DriverEntry` 立即返回）+ **固件内容哈希缓存**（比对哈希，一致则跳过）→ 加载时间降到 11.4 s；`tb710bt.inf/sys`（88,064 B）。
- **对 caihong**：同样适用。注意 caihong 的 BT 挂在 **UART `0x00898000`**（与 UEFI-sheng 里出现的 `0x00898000` 一致）、GIC SPI `0x1CD`=461 → INTID 493、唤醒 GPIO27；驱动需把 UART 基址/中点改掉，其余流程同源。

### 补丁 7 — 30–144 Hz 五档刷新率（Adreno750 KMD）
- **根因（作者原话）**：旧版 `_SetDisplayMode` 切刷新率只换 Timing ID、不重建 `MDPConfig`，`MDPConfig` 内嵌的 DSI v2.8 流控与时序参数仍是上一档 → 切到 30/48 Hz 后 DSI 时序不匹配，表现为黑屏/卡死。
- **修复**：切模式时按目标 Timing ID 重建 `MDPConfig` 的 DSI 时序与 v2.8 流控；INTF 撕裂遥测走 `INTF+0x40`、TE 配置 `+0x1C8`；引入双缓冲时序 + 5 档（30/60/90/120/144）；`SetVSync` 从 1 ms 定时器改成按面板帧间隔，空闲 640 唤醒/秒降到 60。
- **对 caihong**：这套「改档必须重建 DSI 时序」的教训直接适用，且我们的档位更多（7 档 30/48/50/60/90/120/144）、参数不同（`htotal=1738`、`vtotal=2356@120Hz`、bitclk 1,254,876,800）。

### 补丁 8 — 自动亮度与平滑调光（tb710sensors + Adreno750）
- **根因**：ALS 上报 HID 描述符 `Logical Minimum` 用了 0，Windows 传感器子系统不接受 → 自动亮度整条功能不启用；亮度写路径只有 8 档 → 调光生硬、低亮度跳变。
- **修复**：① HID 描述符改 `Logical Minimum=1`，环境光 lux 上报对齐 12-bit（0–4095）；② 在已运行的 Adreno750 GPU 驱动里把 **DCS 0x51** 封装为带版本/互锁原子操作的 DPC+Timer 异步队列，平滑过渡 + 12-bit（0–4095）细腻调光。
- **对 caihong**：**背光机制完全不同**——caihong 用 **KTZ8866（I2C，i2c-12/14 @0x11，最大值 2047）**，不是 TB710 的 SY7758（GPIO 位敲，GPIO40/41/56/57 → TLMM `0x0F128000/0x0F129000/0x0F138000/0x0F139000`）；而 DCS 0x51 是**面板内部**亮度命令，caihong 面板走 DSC/命令模式，需要实测确认是否可用。另外 12-bit 要改成 2047（11-bit）刻度。

### 补丁 9 — 充电时断触（tb710touch v1.0.0.5）
- **根因**：旧版不监听 AC/DC 电源状态，从未下发原厂**充电抗干扰主机命令**（`EVENT_MAP_HOST_CMD 0x50 ← 0x53/0x51`）；也没有过滤 NT36532 的 `DATA_PROTOCOL (id=30)` 非坐标状态帧，充电噪声触发这类帧时按“手指消失”处理 → 跳点/断触。
- **修复**：① 监听 `GUID_ACDC_POWER_SOURCE`，在开机/插拔充电器/亮屏唤醒/固件重载时自动下发 `0x53`（AC 抗干扰开）/`0x51`（DC 关）并校验固件清零应答（`rb=0x00`）；按下期间用无阻塞快速写入；② 跳过 `id=30` 状态帧但不释放已按住手指（保留 `0xFF`/id=31 正常抬手）；③ WDT/ESD 恢复判定对齐原厂 Linux 驱动：6 字节全 `0x77` 连续 ≥3 帧、全 `0xFD/0xFE` 连续 >10 帧、`0xFE` 触发前先清零 ACI 错误寄存器 **`0x1FB605 ← 0xA5`**。
- **对 caihong**：这类噪声处理与 NT36532 同源，**可直接照搬**（同 IC、同 SE4/GPIO）；但寄存器 `0x1FB605`、命令语义要在我们触控真正跑通后复测。

### 补丁 10 — 原生 CPU 调频与 GPU 占用率修复（tb710pep + UEFI 镜像 + Vulkan）
- **根因**：① 任务管理器“GPU 3D 占用率”恒为 0：Mu-Silicium 开源 UEFI 的 **ACPI PPTT 缺失**，且 `tb710cpu.sys` 的 Frequency Node 不是 Windows 原生 PEP 后端；② 第三方 Vulkan 运行时不认自制驱动。
- **修复**：① 新驱动 **`tb710pep.sys`（28,160 B，ACPI\QCOM0750 + PEP 后端，FxPPM 原生频率管理）**，替换 `tb710cpu.sys` 的调度层；② 更新 `EFI\WOA\mu-p1-win11.bin`（作者称 “UEFI dbg112”）**补上 PPTT 表**；③ 以 MIT 开源 Vulkan 驱动 **freedreno 为基**，用 **VKD3D** 作 Direct3D 后端适配，产出 `vulkan_freedreno.dll`（ARM64，24,315,904 B）与 `vulkan_freedreno_x86.dll`（13,047,808 B，WoW 用）。
- **文件**：`fix_pep_gpu.ps1`（25 KB）、`FIX_PEP_GPU.bat`、`ROLLBACK_PEP_GPU.bat`、`mu-p1-win11.bin`（p10 版 SHA256 `75EEEE15…6851`）。
- **对 caihong（重要）**：这直接对应我们日志里 **SMBIOS Type4 `Failed to get Cluster 3 Speeds` / PPTT 缺失** 那条线。我们已用 `CaiHongSmBiosTableLib` 填了 Type1/4/17；**PPTT 仍需新增**，且 CPU 频点表要用本机 EPSS 值重建（本机 A720m 最高 3148.8 MHz，TB710 只有 2956.8）。另外这个包说明社区路线里 **Vulkan 走 freedreno/VKD3D** 是可行路径，值得记进阶段计划。

### 补丁 11 — CPU 与 GPU 调度深度优化（tb710pep + Adreno750 + tb710boost.exe）
- **实测背景**：作者反编译 GPU 固件 `gen70900.fw` 与 GMU 微码 `p34100.bin`/`gmu_gen70900.bin`，确认 SM8650 的 GMU 固件原生支持 **12 档 GPU P-State（P0–P11）**；Windows 原生 `Adreno750.inf` 在 `833 / 845 / 864 / 882 / 903 MHz` 处触发 **DVFS RSC fault**，被迫回退到 “1000 MHz 档位自动降权”。
- **修复**：① **HeteroScale**：11 档 SM8650 CPU 频率拓扑（`250mV/460mV` 低压域）+ EPSS 频率表 + **CPU+GPU 双路 GPU 忙时联动 boost**；② GPU P-State 表：解锁 **231–903 MHz 12 档原生频点**（P0–P11），DVFS RSC 故障规避 + DVFS 全档延迟遥测 `gmu_log.txt`；③ 独立后台进程 **`tb710boost.exe`（11,264 B）** 常驻监听窗口输入消息队列，检测到触摸/键鼠即把 CPU/DDR 投票拉高；④ `Adreno750.sys` 升至 242,176 B（v1.0.0.16）、`tb710pep.sys` 38,400 B。
- **对 caihong**：**12 档 231–903 MHz 与本机 DT 的 GPU 频表完全一致**（实测 231/300/400/450/533/618/700/780/840/903，`max_clock_freq=903000000`）——这条几乎可以照搬；但 EPSS 档位、`833/845/864/882/903 触发 DVFS RSC fault` 的具体规避是**他机台的 speedbin 行为**，我们本机 A720m 顶到 3148.8 说明 bin 不同，必须重建。

---

## 4. `woa初版驱动.zip` 内部结构（19 个顶层目录）

| 目录 | 规模 | 绑定硬件 ID | 对本机的可用性 |
|---|---|---|---|
| `tb710touch` | 51,213 B `.c` + 1,275,054 B 固件数组 + 20,659 B `wdm_arm64.h` | `ACPI\NVT36532` | **已移植**为 `caihongtouch`（改 3000×2120、换本机 `FW_NT36532_HUAXING.img`、改 ID/日志名）。缺的是 UEFI 侧 SE4 上电 |
| `tb710gpu` | `hw.c` 226 KB、`disp.c` 139 KB、`msm.c` 135 KB、`ddi.c` 101 KB、`a740_sched.c` 28 KB + `gmu_gen70900.bin`/`p34100.bin`/`gen70900.fw` | `ACPI\QCOM0750`、`ACPI\TB710GPU` | 阶段 4 主体；`disp.c` 面板时序必须整体换成 caihong 真值 |
| `tb710keys` / `tb710keys-helper` | 65,011 B `.c` / 8,395 B | `ROOT\TB710KEYS`、`ACPI\TB710001` | 可移植（SPMI Observer 机制 + 加锁 + 保留位校验）；caihong 的 APID 已实测（PON 533 / GPIO6 559） |
| `tb710cpu` | 33,581 B `.c` | （devgen 设备实例） | RPMh 通道地址可参考，频点表要重做 |
| `tb710bl` | 27,652 B `.c`（TLMM GPIO40/41/56/57 位敲 SY7758） | — | **不适用**：caihong 是 KTZ8866 I2C@0x11，需新写 |
| `tb710batt` | 116,438 B `.c` + `tb710_ipcrtr_imu.h` 24 KB + `NOTES.md` 11 KB | `ROOT\TB710BATT` | 走 GLINK/IPCRTR+SMEM；补丁 1 的 eUSB2 禁区务必遵守；SMEM/IPCC 数值需本机核对 |
| `tb710wcn` | 42,156 B `.c` | `ACPI\TBI0001`、`ACPI\VEN_TBI&DEV_0001` | Wi-Fi 桥层（ACPI→PCI 资源重定向 + MUI）；MBI 与本机一致 |
| `tb710sensors` | 50,378 B `.c` + 44,541 B `frpc.h` + `sensors_fs/`（ADSP 传感器注册表 `lanai_*` json） | `ROOT\TB710SENSORS` | ADSP FastRPC + HID；`lanai` 与本机 `lanai` 平台名一致，参考价值高 |
| `tb710face` | 27 KB svc + 27 KB cp + `onnxruntime_c_api.h` | — | Face Hello，P3 |
| `tb710cam` | 29 KB `.c` + `camss_*_sm8650.h`（40 KB/35 KB/34 KB 寄存器与传感器表） | `ROOT\TB710CAM` | CAMSS 寄存器表是 SM8650 的，可参考；传感器表要换 |
| `tb710lid` | 21,098 B `.c` | `ROOT\TB710LID` | 本机暂无霍尔（需再查） |
| `tb710audio` | 仅 1 个文件 | — | 信息量低（另有 oneplus 的 OpenAudio 更完整） |
| `tb710gpuprobe` | 11,546 B `.c` | — | **只读 GPU 探针**，正是我们缺的工具（用于确认 GMEM/CU/寄存器拓扑后再动 KMD） |
| `wcn7850` | `wlanfw20.mbn` 6 MB、20+ BD 文件、`qcwlanhmt8380.inf/.cab`、**`patch_qcwlan.py`** | — | 脚本化改 INF 的做法可直接复用 |
| `win-ssh` | OpenSSH-ARM64 + 安装脚本 | — | **建议下一版 PE 直接烤进 boot.wim**，摆脱“只能拍照读结论” |
| `wdk-arm64` / `wdk-26100` | 导入库 + 头文件 / 完整 WDK（7,243 项） | — | 已在 CI 里等价实现（`build-drivers.yml`） |
| `upstream-ref` | 5 个上游工程（见第 2 节第 5 条） | — | 方法论价值最高 |

---

## 5. 与 caihong 本机真值对照（照搬会错的地方）

| 项 | TB710FU（包内） | caihong（本机实测） | 处理 |
|---|---|---|---|
| 面板 | 3200×2000，`htotal=589`、`vtotal=2260@120Hz` | **3000×2120**，双 DSI 各 1500，DSC，`htotal=1738`、`vtotal=2356@120Hz`，7 档 30/48/50/60/90/120/144，bitclk 1,254,876,800 | 驱动/ACPI 全换 |
| 背光 | SY7758，GPIO 位敲（TLMM 0x0F128000 等） | **KTZ8866**，I2C `i2c-12/14` @0x11，最大 2047 | 新写驱动 |
| 触控 IC | NT36532，SE4 `0xA90000`、IRQ GPIO162、reset GPIO161、SID `0xA3`、12 MHz | **完全相同**，但固件名 `0X21N2NI9N19`、fw 源 `/odm/firmware/tp/23926/FW_NT36532_HUAXING.img`（`FwUp` 头 0x50 + 250,016 B） | 已照此改好 |
| 坐标映射 | 10 倍超采样 32000×20000 | 30000×21200（物理 250.0×177.0 mm） | 已改 |
| CPU 频点 | EPSS DOM3 上限 2956.8 | **A720m 上限 3148.8**、A720 2956.8、X4 3302.4、A520 2265.6 | 表必须重建 |
| DDR | 8448 MT/s（LPDDR5X 4224 MHz） | 同（DT 频表最高 4,225,024 kHz） | 已写入 SMBIOS |
| GPU | Adreno750，12 档 231–903，chipid `0x43051401` | **完全相同** | 高价值，可沿用固件/频率表 |
| BT UART | （同代） | `0x00898000`，GIC SPI 461 → INTID 493，唤醒 GPIO27 | 基址与 UEFI-sheng 一致 |
| Wi-Fi | WCN7850，`17cb:1107`，MBI `0x17110040` | **完全相同** | 机制可直接迁 |
| UEFI 交接 | 作者 UEFI 已把 SE4/时钟/引脚准备好 | 我们 UEFI 从不碰 SE4 | GENI 路线硬缺口（该路线已冻结）；**bit-bang 路线无此依赖**（2026-12-25 注记） |

---

## 6. 据此更新后的行动优先级

**P0（触摸链路，一个动作）**
**（时代注记 2026-12-25：本条为 GENI/SE4 路线前提，该路线已冻结；现役 bit-bang 路线不需要任何 UEFI 改动——见 input-device-analysis §3.2 末更新块与 gpu-multisystem-plan §4.1。）**
1. 在 caihong UEFI 里用 **QUPFirmware 协议**取得并配置 SPI SE4（master、12 MHz、CS0），配 TLMM：SPI 四线 + GPIO161 输出复位 + GPIO162 输入，**ExitBootServices 后保持**；再进 PE 复测 `caihongtouch.sys`。依据：`tb710touch.c` 全程不写时钟（只 `0xA90000`/`0xF1A1000`/`0xF1A2000`）。
2. 顺手把 `OpenSSH-ARM64` 烤进 boot.wim（`win-ssh/`），彻底摆脱“靠拍照取数据”。

**P1**
3. **PPTT** 加入 ACPI 表集（补丁 10 的做法），并核对 Type4/Type17 显示（SMBIOS 已在 iter3.51 修）。
4. GPU 侧先做**只读探针**（照 `tb710gpuprobe.c` 11.5 KB 改），确认 GMEM/CU/寄存器窗口后再动 `Adreno750`。
5. USB Host：参考 `oneplus-open-windows/drivers/usb/OpenUsbHost` + 补丁 1 的 eUSB2 禁区约束。

**P2**
6. Wi-Fi/BT：`tb710wcn`+`patch_qcwlan.py`+`wcn7850/` 固件目录，BT 用 `tb710bt`/`OpenBtTransport`，并预留 `OpenWcnSleepClk`（睡眠时钟）这条坑。
7. 背光：新写 KTZ8866 I2C 驱动（可参考 `OpenPanelBl` 的探针+注册结构）。

**P3**：传感器（`tb710sensors` + `lanai_*` 注册表 + 补丁 8 的 HID 1-based 教训）、充电抗干扰（补丁 9）、刷新率切换（补丁 7）、VPU 硬解（先验证本机有无 Venus）、Face Hello、调度优化（补丁 11）。

---

## 7. 未验证 / 风险

- `mu-p1-win11.bin` 的具体 FFS 内容没拆（需要 CI 上 `uefi-firmware-parser` + `iasl`）；如果里面含 TB710FU 的 DSDT/触控上电代码，价值最高，优先拆。
  > 注（2026-12-23）：仓库样本 `tools/ref/lenovo-uefi/mu-p1-win11.bin` 与一次性 CI job `fv-analyze` 已移除（第三方专有固件不随公开仓库分发；自 git 历史 `fd3dff3` 可恢复）。设备 ESP 上的同名文件不受影响。
- 包内**源码 = 初版，二进制 = 最新版**（Adreno750.sys 有 5 个尺寸、tb710touch.sys 有 2 个），任何“照源码改”的结论都要与对应补丁 `.sys` 的版本号交叉核对。
- 所有寄存器/偏移（`0x17D9xxxx`、`0x15E8`、`0x1FB605`、`0x17A20D44` 等）来自作者机型，**在 caihong 上未验证**，写入类操作必须先只读探针（存储变砖防线的一部分）。
- SE4 上电的具体写法（QUPFirmware 调用序列、XPU 是否放行）尚需在 UEFI 里实测；若无 QUPFirmware 协议实例可用，则退到直接 GCC 寄存器写并验证不被 XPU 拦。
