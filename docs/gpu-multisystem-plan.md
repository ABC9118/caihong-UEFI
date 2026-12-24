# caihong（一加平板 Pro）GPU 与多系统一体化方案
## —— 现阶段难易评估、优先级重排与近阶段目标

> 版本：2026-12-23 · 设备：OnePlus Pad Pro（`caihong` / OPD2513，SM8650 / Pineapple，Adreno 750，16 GB，3000×2120）
> 参考：联想拯救者 Y900（TB522FU / `mojito`，SM8750P，`oxygen-pure/TB522FU-UEFI`）、一加平板 2 Pro（`erhai`，SM8750，ErhaiPack）、联想小新 Pad Pro GT（TB710FU，SM8650）、小米平板 6S Pro（`sheng`，SM8550，SharkyWoA）
> 收编注（2026-12-23 memory-bootstrap）：本文自本地草稿区收编入库（原 `GitHub仓库克隆/docs/caihong-GPU与多系统一体化方案.md`，已删）。**已被后续进展超越处**：① 附录 A 触摸驱动版本已前进到 1.1.0.0（`9614eba`，TLMM bit-bang）；② §0.4 与 §4.3-L2 的「sde dd 被静默丢弃」「合体 BOOT 必须走 EDL」已被 2026-12-23 晚实测推翻（sde 可 dd 写，详见 `combined-boot-menu-plan.md` §1 与 PROJECT-STATE §7 #69）；③ 触摸线现状以 `PROJECT-STATE.md` §7 #68/#71 与 `input-device-analysis.md` 为准；④ 文中 `caihong-多系统菜单实施方案.md` 引用已改为 `combined-boot-menu-plan.md`（文内已改）。

---

## 0. 结论（TL;DR）

1. **输入（P1）已交付**：`caihongkeys.sys`（SPMI 只读轮询电源/音量±）+ `caihongkeys.exe`（SendInput）实机可用；遗留小问题：OSK 拉起报 err=740（UIAccess），需换启动方式。
2. **触摸（P2）原路线被 XPU 证伪，已改道 bit-bang，但改道后仍未证明可行**。SM8650 的一加固件把 GCC/QUP 时钟寄存器锁在 TrustZone/XPU 后面：UEFI 写 GCC 曾触发 Synchronous External Abort（`DXE.inc` iter3.48）；Windows 侧共试 **3 次全部把设备打进 900E（Qualcomm DLOAD / crashdump 模式）**——第 3 次（1.1.0.0）已**完全不碰 GCC/SE4/SMMU**，只做 TLMM GPIO48–51 bit-bang，仍然 900E。而且这次 `C:\Windows\caihongtouch.log`、服务键 `Phase/LogCreateSt`、`System32\drivers\caihongtouch.sys` **三者都不存在**（但 `oem2.inf` 已生成、按键日志是本次开机写的）→ **无法证明崩在我们的寄存器代码里**，也可能是“设备启动/装包路径本身”就崩。触摸线降级为“先做能扛 900E 的双通道打点（C: + ESP 的 X:）再定论”，把**多系统菜单提到前面**（详见 `combined-boot-menu-plan.md`）。
3. **GPU 是第二条主线**：同 SoC（SM8650 + Adreno 750）存在**带源码的 WDDM 驱动**（联想小新包 `tb710gpu / Adreno750`，绑定 `ACPI\QCOM0750`，自管 KGSL-SMMU，不需要 IORT）；我们缺的是 **UEFI 侧 GPU 初始化（本机 zap 的 PAS/PIL 认证 + 动态加载 `GPU0` SSDT）** 与 **一次“只读探针”**（确认 caihong 上 GPUCC/GCC 等寄存器是否也会被 XPU 拦）。先探针、后启用。
4. **多系统一体化（已提升为当前第一优先，方案见 `combined-boot-menu-plan.md`）**：本机 `boot_a/boot_b/uefi_a/uefi_b/abl_a/abl_b` 全在 **UFS boot LUN（`sde`）**，Android 侧 `dd` 写入会被静默丢弃 → 只能 fastboot/EDL 写；但设备 **已解锁**、且**已有原厂整分区备份** `镜像/boot-dtb-20261220/boot_b.img`（工作区仓外；201,326,592 B，`ANDROID!` v4，`kernel_size=35,899,904`），当前活动槽 = `_b`。因此走 **mojito 式“合体 BOOT”刷 `boot_b`**（原厂内核只改第一条指令 → 选择器 → 请求页/3 秒按键 → Android stext 或 BootShim→FD），一次 fastboot 之后彻底摆脱电脑；回滚 = `fastboot flash boot_b <原厂镜像>`，**不需要 EDL**。同时抄联想小新：把易变资产（ACPI 覆盖表、菜单、驱动、证书）放到 ESP 当文件，后续迭代只拷文件不重刷。
5. **冻结/不做**：Windows 或 UEFI 里 raw-WRITE GCC/QUP 时钟、QUPFirmware 触摸上电（同一堵 XPU 墙）、SPMI 写类外设（shawude 同款墙）；Fedora/Linux、相机、NPU 等列为远期观察项。

---

## 1. 当前状态盘点（2026-12-23 实测）

### 1.1 P1 按键 —— 完成 ✅

| 项 | 状态 |
|---|---|
| `caihongkeys.sys`（内核，WDM，ARM64，测试签名） | 轮询 SPMI 仲裁器 observer：`arb ver=0x70010000`、`PON apid=533`、`GPIO6 apid=559`；读到 VOL-/VOL+/PWR 三键（含长按） |
| `caihongkeys.exe`（用户态 helper） | 短按/长按映射：PWR=Enter/Esc、VOL+=Shift+Tab/Backspace、VOL-=Tab/Down；日志 `C:\caihong\keys\caihongkeys-helper.log` |
| 开机自启 | `C:\...\Startup\ca.cmd`（+ 所有用户 StartUp 副本），内部 `sc start caihongkeys`；`C:\caihong\keys\caihongkeys.ini` 可改键位 |
| 遗留 | ① `osk.exe` 启动报 **err=740**（osk 带 uiAccess 清单，CreateProcess 直启被拒）→ 改 `ShellExecute`/经 explorer 或任务计划拉起；② RTC 复位到 2024，需登录脚本 `date/time` 修正（已做） |

### 1.2 Windows 会话现状（能做什么 / 不能做什么）

- ✅ 进 Administrator 桌面、按键可操作、自动关机/重启脚本可控。
- ✅ 配置系统恢复：`C:\Users\Administrator\ntuser.dat` 曾损坏（User Profiles Service 1509/1510/1508），已用 `C:\Users\Default\NTUSER.DAT` 模板替换（旧 hive 存 `_old_hives_20261223\`）；`ProfileList` 键已还原并 `State=0`。
- ⚠️ 显示：**无 GPU 驱动，处于基本显示（UEFI GOP 帧缓冲）**；刷新率/亮度/省电都没有。
- ⚠️ 输入：只有按键（Tab/Enter/方向等），没有触摸、没有鼠标、没有软键盘（OSK 740）。
- ⚠️ 时钟：每次冷启动 RTC 回到 2024-04-01，脚本里 `date 2026/12/24` + `time 12:00:00` 临时顶住（否则测试证书 `NotBefore=2026-12-23` 校验失败 → `0x800b0101`）。
- ⚠️ 外设：Wi-Fi/BT、电池、音频、USB、相机均未做。

### 1.3 触摸（P2）为什么停住 —— 三次 900E 的事实链

**900E 是什么**：高通设备在 SoC 固件级崩溃时进入的 **DLOAD / crashdump（QDSS Diagnostics）** 状态（USB `VID_05C6&PID_900E`，与 9008 EDL 同族），不是普通 Windows 蓝屏；`boot` 分区未受影响，长按电源即可回到 Android。

**三次实测**：
1. **驱动 1.0.0.2（未分段）**：`pnputil /install` 触发设备启动 → 驱动映射 SE4（0xA90000）并写 GCC `0x52020`/`0x52008`/`0x183c8` 等 → 设备进入 900E；`C:\ca_log.txt` 因崩溃前未落盘无本次记录；helper 日志显示崩溃发生在 helper 启动之后。
2. **驱动 1.0.0.3（分段 + 每步 `ZwFlushBuffersFile`）**：仍 900E；且 **`C:\Windows\caihongtouch.log` 完全没有生成**——连第一段 `BU S0 enter` 都没落盘。说明要么 `ZwCreateFile/ZwWriteFile` 这条路径在崩溃前没走通（代码里未判错），要么崩溃发生在更早。
3. **驱动 1.1.0.0（bit-bang T0 探针，零 GCC/SE4/SMMU）**：仍 900E，且三条证据通道**全部为空**——`C:\Windows\caihongtouch.log` 不存在、服务键 `HKLM\SYSTEM\CurrentControlSet\Services\caihongtouch` 里没有 `Phase/LogCreateSt/LogWriteSt`、`System32\drivers\` 里没有新的 `caihongtouch.sys`（只有旧的 `.off`）；与此同时 `Windows\INF\oem2.inf` 已生成、`caihongkeys.log` 是本次开机写的、用户配置目录有本次登录痕迹 → **系统确实起来了、装包动作确实发生了，但没有任何证据表明我们的驱动代码执行到了能落盘的地方**。
   → 结论修正：**不能把三次 900E 都归因于“写 GCC/TLMM 触发 XPU”**。第 3 次至少说明崩溃点在我们寄存器操作之前（驱动未加载 / PnP-ACPI 资源阶段 / HID 绑定阶段），或者日志通道本身没走通。
   → 必须先做**能扛住 900E 的打点**（同时写 `C:\Windows\caihongtouch.log` 与 ESP 上的 `X:\caihongtouch.log`，FAT 元数据几乎即时落盘；并在 `DriverEntry`、`AddDevice`、`IRP_MN_START_DEVICE` 转发前后、每一个 TLMM 写之前各打一条），脚本侧在 `pnputil` 前后也打点到 X:。**一次开机即可二选一**：驱动根本没跑 vs 某个 TLMM 写触发。

**根因指向（有据）**：`release-repo/uefi/caihongPkg/Include/DXE.inc`（iter3.48）记录 `CaiHongUsbPhy` 被禁用原因：“direct DXE write to GCC/TCSR clock + QMP/eUSB2 PHY regs triggers a **Synchronous External Abort** on caihong (TrustZone/XPU locks these from non-secure EL1; rm9's RedMagic allowed it, **OnePlus does not**)”。这与 SharkyWoA 在小米 `sheng`（SM8550）上能从 Windows 写 GCC 投票形成对照：**同一段移植在 SM8550 成立，在 SM8650 一加不成立**。CaiHongUfsHc 在 UEFI 里**读** GCC（`0x177004/0x177024`）没问题，说明是“写/特定寄存器”被锁。

### 1.4 GPU 现状

- `acpi/asl/SSDT_gpu.asl` 已写好（CI 可编译，**未接入** `AcpiTables.inf`）：`Device(GPU0)`，`_HID "QCOM0750"`、`_CID "TB710GPU"`、`_CLS` 显示类；`_CRS` = MDSS `0x0AE00000/0x200000` + KGSL `0x03D00000/0x40000` + 中断 `0x14C`(332，GPU SPI300+32) 与 `0x73`(115，MDSS SPI83+32)。
- 驱动来源：**联想小新包 `tb710gpu / Adreno750`**（同 SM8650）：`Adreno750.inf` 绑 `ACPI\QCOM0750`/`ACPI\TB710GPU`；WDDM 2.7，freedreno/Mesa 血统，**自己 MapIo 固定 PA 并配置 KGSL SMMU CB0/CB2，不需要 ACPI IORT**；固件 `gmu_gen70900.bin`/`gen70900.fw`/`p34100.bin`（分析记录：caihong 的 Android `/vendor` 里有同名文件）。
- 缺口：① UEFI GPU 初始化（参考 mojito：本机 zap 走 SCM **PAS_INIT_IMAGE → AUTH_AND_RESET → MEM_SETUP**，成功后才动态安装 `GPU0` SSDT；否则不暴露设备，避免 Code 10）；② caihong 本机 zap 文件名/路径确认（Android 侧 `adb` 可列）；③ **XPU 探针**：该驱动会自写 GPUCC/GCC 时钟与 GMU——caihong 上是否会被 XPU 拦，必须先只读/小步验证。

---

## 2. 四个参考工程各能给什么

| 参考 | 平台 | 能借的 | 不能照搬的 |
|---|---|---|---|
| **联想 Y900 `TB522FU-UEFI`（mojito）** | SM8750P / Adreno 830 | ① **触摸 `mojito_touch`：TLMM GPIO48–51 bit-bang SPI**（纯 TLMM，绕开 QUP/GCC）；② Windows GPU 全套：UEFI PAS/PIL 加载本机 zap → 动态 `GPU0` SSDT → `qcom_gpu`（WDDM 3.1）+ 刷新率工具；③ **合体 BOOT**：`boot_a` 原厂内核入口改跳转 → 3 秒选择器（framebuffer + 音量键/电源）→ Android/UEFI；请求页 4 KiB 控默认；④ 按键 HID、USB link、ADSP 电池、WCN 等 WOA 驱动栈与阶段文档 | GPU 驱动是 Adreno 830 的 `qcom_gpu`（非 A750）；`qcom_gpu.sys`/UMD 不随仓库分发；合体 BOOT 需 EDL 写 `boot_a`（LUN4） |
| **一加平板 2 Pro `erhai`（ErhaiPack）** | SM8750 | WOA 驱动包的组织方式（`01_core`：btn/touch/smmu/wlan/bl；`02_suite`：gpu/audio/batt/bt/cam/npu/sensors；`firmware`）；包内**自带 `qcom_smmu.sys`** 与独立 `erhai_touch.sys`（284 KB，和我们 `caihongtouch` 同量级）；`INSTALL_WIN11.cmd` 的安装编排 | 全是 SM8750/Adreno 830 二进制；touch 是它本机上电方式，不解决 XPU |
| **联想小新 Pad Pro GT（TB710FU）** | SM8650 / Adreno 750 | **同 SoC**：`Adreno750` WDDM 驱动（含 `hw.c/ddi.c/…` 源码）、`QcomIris`、`tb710pep`、GPU GMU 固件同名存在；`tb710gpu` 的 12 档 P-State（231–903 MHz）与 caihong DT 频表一致 | 触摸 `tb710touch` 同样假定“UEFI 已把 SE4 上电”，在一加不可用；驱动二进制分散在多个补丁包里、版本多，必须对齐最新 `.sys` |
| **小米平板 6S Pro `sheng`（SharkyWoA）** | SM8550 / Adreno 740 | `NovatekTouch`（GENI SPI + `geni_vote_clocks` + `sm8550_gpio_cfg` + `SmmuBypass.h`）——**方法参考**；证明“Windows 驱动里自点 SE4”在允许写 GCC 的平台可行 | 它写 GCC/RCG/SMMU 在 SM8650 一加会触发 XPU（已证伪） |

---

## 3. 难易度与优先级重评（2026-12-23）

| # | 事项 | 现状 | 难度（新） | 风险 | 依赖 | 优先级 |
|---|---|---|---|---|---|---|
| A | **触摸：TLMM GPIO bit-bang SPI** | 驱动/固件/协议已移植（`caihongtouch` 1.1.0.0 = T0 探针），只换“传输层” | **中**（原“中低”上调） | **未定**：caihong 上**没有任何“从非安全态写 TLMM 引脚寄存器”的成功先例**（`caihongkeys` 只读 SPMI；`caihongtouch` 从未成功启动；UEFI 侧对 TLMM 也只做了只读导出）。且 1.1.0.0 的 900E 里三条证据通道全空 → 崩溃点可能在我们寄存器代码之前 | 先做 ESP 双通道打点定位（1 次开机即可二选一） | **P1（先让位给多系统）** |
| B | **GPU：UEFI ZAP/PAS + `GPU0` SSDT + `Adreno750`** | SSDT 已写好；驱动/源码在联想包；UEFI init 未写 | **中高** | 中高：GPU 驱动会自写 GPUCC/GCC（可能 XPU）；SCM PAS 在 Mu UEFI 下需验证；面板时序要换 caihong | A 之后的第二步（或与 A 的 T1 并行离线准备） | **P0（并行准备）/ P1（动手）** |
| C | 多系统 L1：ESP 菜单收口 + Windows 内重启回 Android + 崩溃回退 | ESP 已有 simple-init 菜单；现状靠 `fastboot boot` | **低** | 低（不写系统分区） | 无 | **P1** |
| D | 体验小件：OSK 740、RTC、自动登录、按键键位/长按标定 | 大部分就绪 | **低** | 低 | 无 | **P1** |
| E | 多系统 L2：合体 BOOT（写 `boot_a`、请求页、3 秒选择器） | 参考 mojito 方案完整 | **中高** | 高（写引导分区；需 EDL LUN4 回写与备份；OTA 兼容） | 先有 EDL 备份/恢复演练 | **P2** |
| F | Wi-Fi/BT（WCN）、电池/ADSP、音频、相机、USB Host | 未做 | 高 | 高（ADSP 加载、PCIe/WCN 链路、固件来源） | 参照 mojito 的 WOA 栈，工作量大 | **P3**（GPU/触摸之后） |
| G | Fedora / Linux 多系统 | 社区有 caihong Linux 端口痕迹 | 高 | 中高 | 单独工程 | 观察项 |

**排序理由**：触摸是“每天必须有输入”的卡点，bit-bang 改动面小且不碰 XPU 区；GPU 收益大但前置未知（XPU/SCM）→ 先离线准备与探针，与触摸并行；多系统先做零风险的一层，合体 BOOT 必须等 EDL 兜底。

---

## 4. 三条主线的具体方案

### 4.1 触摸：TLMM GPIO bit-bang SPI（`caihongtouch` v2）

**原理**：完全照 `mojito_touch.c` 的 `ConfigPins / BbXfer / PinOut / PinIn`——把 GPIO48–51 配成普通 GPIO 输出/输入，用软件翻转 CLK/MOSI/CS，读 MISO；**不映射 `0xA90000`（SE4）、不写 GCC、不碰 SMMU、不做 DMA**（用静态/内存缓冲即可）。

**引脚与寄存器**（TLMM 基址 `0x0F000000`，`GPIO_CFG = base + pin*0x1000`，`GPIO_IN_OUT = +0x04`；bit0=IN、bit1=OUT、CFG：`pull[1:0] | func<<2 | drv<<6 | OE(bit9)`）：

| 引脚 | 作用 | 配置（mojito 实测值，可直接用） |
|---|---|---|
| GPIO48 | MISO（输入） | CFG = `0x081`（input，drv2，pull-down），OE=0 |
| GPIO49 | MOSI（输出） | CFG = `0x281`（OE=1，drv2，pull-down） |
| GPIO50 | CLK（输出） | CFG = `0x381`（OE=1，drv6，pull-down） |
| GPIO51 | CS（输出，空闲高） | CFG = `0x303`（OE=1，drv4，pull-up），IN_OUT 初值 bit1=1 |
| GPIO161 | RESX（维持现驱动 GPIO 输出复位脉冲） | 现有 `caihongtouch` 已写 `0x200` + OUT 翻转 |
| GPIO162 | INT（可选） | input pull-up `0x03`；若要中断：`INTR_CFG=0x31B`（下降沿、raw、APSS、使能），`INTR_STATUS=+0x0C` 读后写 0 清 |

**保留的现有资产**：`caihongtouch.c` 的 NT36532 协议与固件（本机 `FW_NT36532_HUAXING.img` 已换）、`NvtBootAndFlash`、事件帧解析（108/122 字节口径按 caihong 现状）、HID 描述符与坐标（3000×2120 已改）、`TouchThread` 的看门狗恢复（0xFD/0xFE）。
**删除/替换**：`TouchBringUpSe4`（GCC 投票/RCG/TLMM func/SMMU）整体删除；`SeRd/SeWr/GeniSpiXfer/SeReinit` 换成 `BbXfer/NvtSetPage/...`；不再 `MmMapIoSpaceEx(0xA90000)`、不再映射 `0x15000000`。

**执行顺序（每步独立验收，随时可回退）**：

| 步骤 | 内容 | 通过标准 |
|---|---|---|
| **T0** | 先证明“驱动能启动 + 能写日志 + 能碰 TLMM”：只做 pin config、`BbXfer` 读一次芯片 ID，**不写固件**，日志写入 `C:\Windows\caihongtouch.log`（写法沿用已证明可落盘的 `caihongkeys` 模式：`ZwCreateFile → ZwWriteFile → ZwFlushBuffersFile`，失败要记错误码） | 设备进桌面无 900E；日志出现（哪怕 ID=0xFF/0x00） |
| **T1** | GPIO162 下降沿中断或保持 4–8 ms 轮询 + `NvtSetPage/NvtReadAddr` 读状态；确认 PIO 时序 | 能稳定读出非 0xFF 的响应 |
| **T2** | 固件下载（`NvtBootAndFlash` 走 bit-bang）、ID/固件版本日志 | 日志出现 `NT36532 OK id=… fw=0x…` |
| **T3** | 事件帧读取（EVENT_BUF 108/122 字节口径）+ HID 报告提交；坐标校准 | 设备管理器出现 HID 触摸；手指滑动/点击有效；`FrameBad` 低；无 900E |

**性能预估**：bit-bang 约数百 kHz–1 MHz 级；固件 250 KB 级约需数秒（一次性），事件帧 ~8 ms 一次可接受。

**2026-12-24 真机取证收口（v1.2.0.0 T0' 已落码，CI 构建待推送批准）**：
- **T0 崩溃根因（坐实，非 XPU 写墙）**：`caihongtouch.c` bit-bang 的 GPIO48-51 基址误用 `0x0F030000`（= DT 节点基址 0x0F000000+48×0x1000，落在 TLMM **全局/中断聚合 tile**）。SM8650 的 pin 寄存器文件是独立 tile：**pin 页 = 0x0F100000 + pin×0x1000**——四份工作参考一致（tb710touch 的 GPIO161=0x0F1A1000/GPIO162=0x0F1A2000 常量、mojito_touch `TLMM_PA(n)`、Sharky `TouchBoard.h TB_TLMM_BASE`、本仓 caihongprobe PE 读值），内核 pinctrl-msm.c 注释 "TLMM tiles" 同架构。GPIO161/162 常量原本就正确（0x0F1A1000/0x0F1A2000），只有 48-51 块在移植时混入了节点基址。T0 日志死在 g161/g162 映射行之后、pin 读回之前 = `TouchBbPrepare` 第一次 BbWr（写全局 tile）即崩。
- **真机证据链**（设备时钟 2026-12-25 04:01 那班，adb 只读 + ntfs-3g ro 挂 sda17/ESP）：`C:\Windows\caihongtouch.log` 66B = `T0 enter…` + `T0 g161=1 g162=1`（逐级 flush，硬崩幸存）→ 崩溃于 pin 写区间；同刻 `DumpStack.log.tmp` 更新（bugcheck 机已启动）；hive 证 stale binding（`Services\caihongtouch Owners=oem0.inf`、Enum NVT36532 Service 指向旧包、DriverStore 双包并存）；setupapi 证 12-22 Code 12/0xC0000018 真实存在 + 12-23 证书有效期导入失败（0x800B0101）；LogConf 解码证部署固件 TSC1 _CRS = mem 0xA90000 + IRQ 0x185 形状正确、NVT36532 ConfigFlags=0（ACPI 健康；QCOM8054\4 是 12-22 时代残留死条目，无 Service/Driver 绑定）。
- **v1.2.0.0 改动**：①基址修复 0x0F030000→0x0F130000；②`TouchBbPrepare` 逐写分写标记 `bb t1..t9`（每次 `ZwFlushBuffersFile`）+ CFG/IO 读回（写落地证明）；③复位脉冲后 `bb t10`；④INF DriverVer 1.2.0.0。
- **部署链改造**（ca11.cmd/puttouch.sh/gettouch.sh）：装前 purge 旧 caihongtouch DriverStore 包（扫描 `Windows\INF\oem*.inf` 内容）+ del 旧 `caihongtouch.sys*` + `sc delete`；装后 md5 校验 staged vs deployed sys；ESP 通道 `X:\caihong\touch-deploy.txt/touch-log.txt/ca_log.txt`（FAT32 硬崩幸存）；时钟钉住（防 0x800B0101 类）；gettouch.sh 加 ESP vfat 只读回收。
- **T0' 判读**：日志到 `bb t9` + `T0 raw:` 非全 FF + `T0 chipid ok=1` = 运输层通 → T1 解固件下载闸门（一行）；死在 t2..t8 之间 = 该 pin 页写仍被拦 → 转 UEFI 侧 pin mux 指示（给 UEFI 对线会话）；`t1` 后即死 = 映射问题。
- **ACPI/UEFI 边界**：本轮**不需要 UEFI 改动**——bit-bang 只写 pin tile（0x0F130000-0x0F133000）+ GPIO161/162 页，全在已验证可读的 TLMM tile 内；仓库内 SSDT_input 已是修复后形态（70b5fd7）且部署固件 ACPI 健康。若 T0' 证伪 pin tile 可写性，再发 UEFI 指示。

### 4.2 GPU（Adreno 750，`ACPI\QCOM0750`）

| 步骤 | 内容 | 通过标准 |
|---|---|---|
| **G0** | ① `adb` 列 caihong Android `/vendor/firmware`、`/vendor/etc` 里 `*zap*`、`gmu*`、`gen70900*` 清单；② Windows 只读探针（`tb710gpuprobe` 思路，只读不写）：GMU (`0x3D6A000` 级)、GPUCC (`0x3D90000` 级)、KGSL (`0x3D00000`) 能否读、读回 chipid | 列出本机 zap 文件名与大小；探针不崩、能读到合理 chipid |
| **G1** | UEFI 新增 GPU 初始化模块（照 `MojitoGpuInit.c`）：从 ESP `\fw\` 读本机 zap → SCM `PAS_INIT_IMAGE → AUTH_AND_RESET → MEM_SETUP` → 成功才 `InstallTable(SSDT_gpu)` 暴露 `GPU0`（`QCOM0750`、`_CRS` 按已写好的 `SSDT_gpu.asl`）；失败则不暴露设备 | UEFI 日志 PAS 成功；Windows 设备树出现 `ACPI\QCOM0750` |
| **G2** | 部署 `Adreno750` 包（KMD+UMD+`adreno750\{gmu_gen70900.bin, gen70900_zap.mbn, gen70900_sqe.fw}`，重签测试证书）；观察 `ACPI\QCOM0750` Status | Status=OK；`qcom_gpu`/`Adreno750` 服务 Running；DWM 起、分辨率正常 |
| **G3** | 换 caihong 面板时序、亮度/背光、掉电恢复；回归桌面稳定性 | 连续使用无 TDR/WHEA；亮度可调 |

**必须预先想清楚的 3 个风险**：① 该驱动自写 GPUCC/GCC——若 SM8650 一加同样 XPU 锁定，GPU 会和触摸原路线一样撞墙（所以 G0 探针先行，且任何写入测试都单独做、带 flush 日志）；② SCM PAS 在 Mu UEFI 里是否可用/需要参数（mojito 已有可借鉴的 patch 与文档）；③ 驱动来自 tb710（竖屏 3000×2120 不同面板），`disp.c` 时序要改。

### 4.3 多系统一体化

**现状**：Android 默认从 `boot_a` 正常启动；Windows/UEFI 靠 PC 上 `fastboot boot Mu-caihong-*.img` 引导（需要电脑）。ESP 上已有 `simpleinit.uefi.cfg`（`boot.default = windows`、15 s 超时）。

**目标形态（参考 mojito，但分两级落地）**：

- **L1（零刷写，近期）**
  1. ESP simple-init 菜单：默认项/超时/音量键选择；“回 Android”成为一等选项（或默认 Android、按键进 UEFI）。
  2. Android 侧一键“重启到 Windows”：`adb reboot bootloader && fastboot boot img` 封装脚本（PC 端），或研究 ABL 下 `fastboot boot` 的免 PC 触发（需评估）。
  3. Windows 侧一键“重启回 Android”：`shutdown /r` 后在 UEFI 菜单选 Android；配套 `bootstatuspolicy ignoreallfailures + recoveryenabled No`（已设）防崩溃循环。
- **L2（中高难，需 EDL 兜底）**：照 mojito 的**合体 BOOT**：`boot_a` 原厂 Android 内核入口改一条跳转 → 选择器画在 ABL framebuffer → 3 s 内音量键选 Android/UEFI，电源确认；请求页 4 KiB 控制默认目标；写入必须走 **EDL（LUN4）** 并回读校验；保留 AVB/OTA/Recovery 路径。
  **前置**：确认 caihong 的 9008 EDL + firehose programmer 可用、完整备份 `boot_a`/GPT/关键分区并演练回写；在此之前不做任何写 `boot_a` 的操作。
- **L3（远期观察）**：Fedora/Linux 多系统（mojito 在 SM8750 已验证；caihong 有社区 Linux 端口，单独立项）。

---

## 5. 近阶段目标（Definition of Done）

### Goal-1（第一优先）「触摸点起来」——TLMM bit-bang 版 `caihongtouch` v2
- [ ] T0：驱动启动即可写 `C:\Windows\caihongtouch.log`（失败要记录 `ZwCreateFile/ZwWriteFile` 的错误码），只做 GPIO48–51 配置 + bit-bang 读 ID
- [ ] T1：能稳定读出芯片响应（非 0xFF）
- [ ] T2：bit-bang 下载固件成功，日志 `NT36532 OK id=…`
- [ ] T3：HID 触摸上报，手指点击/滑动可用；全程无 900E
- 停止条件：若 T0 都不崩但读不到 ID，检查引脚初值/极性/速率与供电（是否要为触摸 IC 的 LDO 上电，需另查）。

### Goal-2「GPU0 出现」——探针 + UEFI ZAP + 驱动
- [ ] G0：确认 caihong 本机 zap 文件（名称/大小/sha256）；Windows 只读探针报告 GPU/GMU/GPUCC 可读性与 chipid
- [ ] G1：UEFI 通过 SCM PAS 认证并 reset GPU，动态暴露 `ACPI\QCOM0750`
- [ ] G2：`Adreno750` 驱动 OK、服务 Running、DWM 正常
- 停止条件：若写入 GPUCC/GCC 触发 XPU（同 900E 类），记录证据并停止该驱动路线，转评估其它 GPU 驱动版本/请求 UEFI 侧协助。

### Goal-3「双系统体验收口」（与 1/2 并行，低风险）
- [ ] L1 ESP 菜单完善 + Windows 内重启回 Android + 安卓侧一键进 Windows 脚本
- [ ] 修 `osk.exe` err=740（ShellExecute/explorer 方式），OSK 可由按键操作
- [ ] 文档化当前“进 Windows / 回 Android / 救回 900E”的操作卡（`docs/` 或桌面 txt）

### 明确不做（本阶段）
- Windows/UEFI raw 写 GCC/QUP/TCSR 的 QUP-SE4 上电与触摸路线（已证伪，冻结）
- 任何写 `boot_a`/GPT 的合体 BOOT（等 Goal-3 之后、EDL 预案完成再启动）
- Fedora/Linux、相机、NPU、声学（远期）

---

## 6. 风险与红线（教训清单）

1. **900E 不是蓝屏**：高通 DLOAD dump；`boot` 未改，长按电源回 Android；不按 EDL 处理。
2. **XPU 墙（已证实的部分）**：GCC/TCSR 时钟与 USB PHY 寄存器写 → UEFI 里 Synchronous External Abort（`DXE.inc` iter3.48）；SPMI 写类（shawude 同款）。**未证实的部分**：TLMM 引脚寄存器写是否也被锁——caihong 至今没有成功先例，1.1.0.0 的 900E 也不能归因于此（日志通道全空）。任何“新驱动要碰某组外设寄存器”前，先做**只读**或带 **ESP(FAT) 双通道落盘**的分段验证，一次开机钉死触发点。
3. **900E 的取证代价很高**：崩溃前 C: 上的 NTFS 写入（`ca_log.txt`、注册表值）可能整批丢失，只有显式 `ZwFlushBuffersFile` 且落在可靠介质上的标记才可信；`Minidump` 也不会写（不是普通蓝屏）。所以**先建可靠打点通道，再做任何硬件写实验**。
3. **离线改注册表 hive**：脏 hive（`Sequence1 != Sequence2`）必须保留 `*.LOG1/LOG2` 重放，否则 `0xC000014C → 0x74 BAD_SYSTEM_CONFIG_INFO`。本机已还原；改 hive 只能在 Windows 内用 `reg`/注册表 API 做（`ca12+` 用 `reg copy/delete/add` 修 `ProfileList`、用默认模板替换 `ntuser.dat` 已验证有效）。
4. **RTC 回到 2024**：测试证书（2026–2029）会报 `0x800b0101`；登录脚本必须先 `date/time`；正式方案做 UEFI RTC 或 Windows 时间同步。
5. **测试签名/证书**：每次 CI 生成一次性证书，必须 `certutil -addstore -f Root/TrustedPublisher` 后 `pnputil`。
6. **用户配置**：`C:\Users\TEMP*` 是临时配置会话的遗迹；ca 脚本检测 `USERPROFILE` 含 `\TEMP` 时只修配置不装驱动（已做）。
7. **不要用 `shutdown /s /t N` 依赖脚本末尾**：自动关机尽量放在脚本开头（已做），否则 pnputil 等步骤卡住就不会关机。

---

## 7. 待确认 / 需要准备

1. caihong Android 侧 `/vendor/firmware`、`/vendor/etc` 里 zap/gmu 文件名清单（`adb` 可列，我方可代查）。
2. 联想小新包 `tb710gpu/Adreno750`（KMD+UMD+固件）路径确认在手（之前分析已有）。
3. **EDL/9008 能力**：caihong 的 firehose programmer 是否可用、是否能做 `boot_a` 备份与回写演练 —— 决定 L2 合体 BOOT 何时启动。
4. 是否同意触摸改走 TLMM bit-bang（本文即按此建议；不需要改 UEFI、不刷任何分区）。

---

## 附录 A：证据索引

| 内容 | 位置 |
|---|---|
| P1 按键源码/构建 | `release-repo/scripts/stage3-drivers/keys/`（`caihongkeys.c`、`caihongkeys-helper.c`、`caihongkeys.ini`、`ca10..ca15.cmd`、`build*.bat`） |
| 触摸驱动源码 | `release-repo/scripts/stage3-drivers/touch/caihongtouch.c`（v1.0.0.3，含分段 `BU` 标记） |
| UEFI XPU 记录 | `release-repo/uefi/caihongPkg/Include/DXE.inc`（iter3.48 `CaiHongUsbPhy` 注释）；`Drivers/CaiHongUfsHc/CaiHongUfsHc.c`（GCC 只读） |
| ACPI 触摸/GPU | `release-repo/acpi/asl/SSDT_input.asl`（TSC1 独占 SE4）、`SSDT_gpu.asl`（未接入）、`docs/stage4-gpu-bringup-prep.md` |
| 联想小新包分析 | `lenovo-tb710fu-package-analysis.md`（本仓库 docs/） |
| 输入设备评估 | `input-device-analysis.md`（本仓库 docs/） |
| mojito 触摸 bit-bang | `TB522FU-UEFI/repro/woa/touch-hid/src/mojito_touch.c`（`ConfigPins/BbXfer`）及 `README.md` |
| mojito GPU | `TB522FU-UEFI/repro/woa/gpu/README.md`、`repro/uefi/stages/woa-acpi202-gpu-display.md`、`woa-acpi208-gpu-zap.md` |
| mojito 合体 BOOT | `TB522FU-UEFI/README.md`、`docs/设计说明.md` |
| erhai 驱动包 | `ErhaiPack/drivers/{01_core,02_suite}`（`pkg_touch/erhai_touch.sys`、`pkg_smmu/qcom_smmu.sys`、`pkg_gpu`…） |

## 附录 B：TLMM bit-bang 速查（来自 mojito 实测）

```
CFG  = base + pin*0x1000 + 0x00   // pull[1:0] | func<<2 | drv[2:0]<<6 | OE<<9
IO   = base + pin*0x1000 + 0x04   // bit0=IN(读) bit1=OUT(写)
INTR_CFG = +0x08 ; INTR_STATUS = +0x0C

GPIO48 MISO : CFG=0x081 (input, drv2)
GPIO49 MOSI : CFG=0x281 (out, drv2)
GPIO50 CLK  : CFG=0x381 (out, drv6)
GPIO51 CS   : CFG=0x303 (out, drv4, pull-up)，空闲高
GPIO162 IRQ : CFG=0x03 (input pull-up) + INTR_CFG=0x31B (下降沿/raw/APSS/enable)

BbXfer: CS=0 → for each byte MSB first: MOSI=bit → CLK=1 → 采样 MISO → CLK=0 → CS=1
```
