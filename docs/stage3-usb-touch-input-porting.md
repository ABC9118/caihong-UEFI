# 阶段 3：USB / 触摸 / 无输入操作模型 —— 移植清单（caihong）

> 依据（直接读源码，同 SM8650）：`0Re0-8192/rm9-windows-arm64`
> - `docs/boot-flow.md`、`src/muchain/usbreplay_part.c`（+ `usbreplay_tables.inc`）、`drivers/rm9hid/rm9hid.inf`、`guest/hidinstall.ps1`、`tools/pc-link`。
> 目标：把 rm9 在 SM8650 上验证过的 USB/触摸/无输入打法，落到 caihong。**标注 可离线 / 需设备**。

## A. 最重要的认知：rm9 根本不用键盘/触摸来操作 Windows
rm9 整套 Windows 交互靠两样，**都不需要 USB host 输入**：
1. **ESP 上的 `run.cmd` 自动执行环**：一个开机自启服务每启挂载 ESP 为 `S:` 并跑 `S:\rm9\run.cmd`。ESP 是 FAT，**在 Android 里几秒就能改** → 这就是实验回路。`run.cmd` 每步留 flag 文件 + `shutdown /r`，首装需多次重启。（boot-flow.md §Windows stage）
2. **设备模式 USB link 连 PC**：`tools/pc-link/rm9link.py` 走 Windows 暴露的一个 USB function（VID 1209）+ PC 侧 UsbDk，做 ping/exec/put/get/reboot。等于把设备当 U 盘/串口用，**从 PC 远程操作 Windows**。
→ **对我们的意义**：整机 Windows 起来后，即便 USB host 键鼠、触摸都还没通，也能用「ESP run.cmd + 设备模式 link」驱动与调试。**这直接解决了之前纠结的“没输入没法操作”——优先做 run.cmd 自启 + 设备模式 link，而不是死磕 host 键鼠。**（可离线：现在就能设计 run.cmd 骨架 + 服务；需设备：验证自启。）
- A/B 槽设计（boot-flow.md §Slots）：slot_a=一次性 UEFI 启动器→跑 Windows，跑完自动回 slot_b Android。caihong 可仿此做「进 Windows 失败/结束即回 Android」的可逆开关。**caihong 是单 boot 分区还是 A/B 需设备确认**。
  - ⚠️ 血泪：`vendor_boot_a` 是 ext4 改件（经 slot_b ramdisk fstab 挂载），**覆盖它会让 Android panic 循环**；动 slot_a 分区前读 ramdisk fstab。

### A.1 ✅ 已实现（无输入控制平面，本轮落地）
不碰键盘/触摸即可驱动整机 Windows，全部走 **FAT ESP** 作控制面（比 rm9 更简单：用 `SetupComplete.cmd` 首启自装，无需离线改 hive/建服务）：
- **镜像侧钩子**：`SetupComplete.cmd`（DISM 应用后首启以 SYSTEM 运行，早于 OOBE，无需登录）→ `mountvol S: /S` 挂 ESP、把 `C:\caihong\stage3\` 铺到 `S:\caihong\`、建 **ONSTART SYSTEM 计划任务 `CaiHongLoop`**（每开单调 `C:\caihong\loop.cmd`→`S:\caihong\run.cmd`）、并立即跑一次。
- **控制面文件**：`scripts/stage3-esp-bootstrap/caihong/`（`run.cmd` 分发器 + `recon.cmd` 全量体检 + `gpu.cmd` 显卡深挖 + `README.md`）。指令/日志全在 ESP：`skip.txt`=总停、`stage.txt`=选阶段、`reboot.txt`=跑完重启一次（默认不自动重启，杜绝 boot 循环）、`logs\*.done`。
- **构建集成**：`tools/winbuild/make-image.ps1` 步骤 **4c** 已把以上烘进镜像（与 4b 的 SanPolicy 一起）；已建好的裸卷可用 `tools/winbuild/bake-windows-safety.ps1 -WinVol W -PackageDir <ESP>\caihong` 在 PE 里补。
- **首个 recon 直接回两大未知**：① **Adreno 750 是否枚举/有无驱动/硬件 ID/问题码**（GPU 专项的入口事实）；② **每块盘 Offline/ReadOnly 态 + 分区 GPT 类型/unique GUID**（验证 SanPolicy 生效 + 定 `CH_UFS_WP_LUN_MASK` + GUID 冲突排查）。
- 仍需设备确认：`mountvol S: /S` 是否真命中 ESP（取决于 bcdboot 把哪个卷标为 system）；SetupComplete 在本盘首启是否如期触发；回 Android 的引导切换（§A/B 槽）。

## B. USB（SM8650 寄存器映射直接可用）
usbreplay_part.c 用的是 **SM8650 公共基址**，caihong 大概率一致：
- DWC3 core `U=0x0A600000`（len 0x100000）；QSCRATCH `Q=0x0A6F8800`；eUSB2 PHY `H=0x088E3000`；QMP SS PHY `S=0x088E8000`；EUD detect `0x0C278000`。
- GCC 时钟/复位：usb30_prim GDSC `GCC+0x39004`、usb3_phy GDSC `GCC+0x50018`、phy_aux/comaux/pipe `GCC+0x39060/64/68`、eUSB2 PHY BCR `GCC+0x12000`、USB3/DP PHY BCR `GCC+0x50000/50008`；TCSR clkref `0x01FF1108/0x01FF1118`。
- **VBUS/session 的关键招（这正是我们卡“VBUS 在 ADSP-UCSI”的解）**：QSCRATCH 里**软件强制** `HS_PHY_CTRL = UTMI_OTG_VBUS_VALID | SESSVLD_SEL`（`Q+0x10 = 0x10100000`）、`SS_PHY_CTRL`（`Q+0x30 = 0x01000000`）、`U+0xF820C=0x80000000`（glue）→ **不等 ADSP 给 VBUS，直接 override**。设备模式用这套起 gadget。
- rm9 也读 UCSI 连接态（`RtrConnStatus` 经 ADSP glink `mMgD`）做观测，但**初始化不依赖它**。

### B.0 ✅ 已实现（iter3.47，CI 编过）：`CaiHongUsbPhy` DXE 驱动
`uefi/caihongPkg/Drivers/CaiHongUsbPhy/`（已入 `DXE.inc`+`caihong.dsc`）：驱动入口重放 **rm9 `UsbPhyPrep`** —— usb30/usb3phy GDSC、TCSR clkref、phy aux/comaux/pipe、eUSB2 BCR 脉冲 + `mUrEusb2` 表(28)、USB3/DP BCR 脉冲、`mUrQmp` 表(176)、轮询 QMP `PCS_STATUS(S+0x1C14)` 归 0。基址/偏移全用上面 SM8650 公共值；**EUD detect `0x0C278000` 已跳过**（该区未在 MemoryMapLib 映射，避免未映射写触发外部 abort）。
- 作用 = **把 USB PHY 按 Android 方式拉起来留给 Windows**，是 B1（设备模式 link）与 B2（host 键鼠）的共同前置。属**骨架**：首启须真机核 `PCS_STATUS`/时序，再决定是否需要 EUD 位与 host 切换。

### B1. 设备模式（PC link，先做，风险低）
复刻 `UsbReplay()`：eUSB2 + QMP PHY 上电/BCR/初始化（表 `mUrEusb2/mUrQmp` 见下）→ dwc3 soft reset → core init → `set_prtcap(DEVICE)`（`GCTL U+0xC110=0x00102000`）→ QSCRATCH VBUS override → `DCFG`(U+0xC700)/`DEVTEN`(U+0xC708)/`DALEPENA`(U+0xC720) → `DCTL.RUN_STOP`(U+0xC704=0x80F00000)。成功判据：`GEVNTCOUNT0(U+0xC40C)>0` / `DSTS(U+0xC70C)` 变化 / PC 出现枚举。
- **`mUrEusb2` / `mUrQmp` = SM8650 PHY 初始化寄存器序列**，从 `usbreplay_tables.inc` 取——同 SoC，caihong **大概率可原样复用**（需设备核对 PCS_STATUS `S+0x1C14` 归 0）。
- ⚠️ 但 rm9 这套是**设备模式 gadget**（连 PC 调试）。它不是 host 键鼠。

### B2. 主机模式（外接键鼠/U盘，后做）
- 硬件支持 host（`data_role: host [device]` 已证）；需要：`set_prtcap(HOST)` + ID→host + **用 B1 同款 QSCRATCH override 把 VBUS 拉成 source 供电**（Axiang 则用 `UsbPwrCtrlDxe`+`GLinkDxe`+`UCDxe` 走 ADSP 拿真 VBUS/角色）。
- 起了 host 控制器后，EDK2 **`XhciDxe`（MdeModulePkg）+ `UsbBusDxe`+`UsbKbDxe`+`UsbMassStorageDxe`** 我们 DXE 链已列（stage1c 审计 F 表），能枚举键鼠。
- **缺的只是「dwc3 切 host + VBUS source」这一段**——需抓 caihong 的 host 上电序列（Android ftrace：插一个 OTG hub/键鼠时 dwc3 在 host 态的 MMIO 写），再照 usbreplay 回放。
→ 顺序：**先设备模式 link 打通（能操作 Windows）→ 需要真键鼠时再做 host**。

## C. 触摸（rm9 = VHF 根枚举驱动，源码不外发）
rm9hid 模型（`drivers/rm9hid/rm9hid.inf` + `guest/hidinstall.ps1`）：
- `rm9hid.sys` 是**自写 VHF（Virtual HID Framework）内核驱动**，根枚举设备 `ROOT\RM9HID`（Class=System `{4d36e97d-…}`，WDF1.31），把真实触控数据注入成 Windows HID 触摸屏。**驱动 .sys 源码 rm9 没放**（属作者代码），但**安装 harness 完整**：`hidinstall.ps1` 用 SetupDiCreateDeviceInfo 建 `ROOT\RM9HID` + 设硬件 ID + `pnputil /add-driver` + `UpdateDriverForPlugAndPlayDevicesW('ROOT\RM9HID', rm9hid.inf)`。
- 触控数据来源：muchain 里「ADSP 起来**之前** probe 触控」、`drivers/rm9io`（user-mode 读 MMIO）、`drivers/rm9irq`（SPI→ISR）→ 组合把控制器读数喂给 VHF 报告。

### C1. caihong 触控两条路
- **路线甲（贴近 rm9）**：自写一个 caihong VHF 触控 .sys + 对应 root-enumerate 安装脚本。**工作量大**（要懂触控协议 + 写内核驱动），但不依赖触控芯片是否有 Windows 官方驱动。
- **路线乙（若触控 IC 是 HID-over-I2C/SPI 标准设备）**：固件加 **ACPI I2C/SPI 控制器 + 触控 `_HID`/`_CID` + I2CSerialBus 资源 + 中断（仿 rm9 的 `RM9I0001`）**，让**通用 Windows HID-over-I2C 驱动**直接绑 → 少写/不写 .sys。前提：caihong 触控 IC 支持 HID 描述符 + 我们有能上电的 I2C/SPI 主机驱动（我方固件当前**无 I2C 驱动**，需补；Axiang 用高通 `I2CDxe`/`SPIDxe` 二进制）。
- **先决**：caihong 到底是哪颗触控 IC、走 I2C 还是 SPI、RESET/INT 的 GPIO——**需设备**（Android DTS 里 `&qupv3_se?_i2c` 下的 touch 节点 / `/sys/bus/i2c/devices`）。定完才能选甲/乙。

## D. 需设备才能填的空（回来按此顺序抓）
1. A/B 槽现状 + `vendor_boot`/ramdisk fstab（可逆启动器设计）。
2. Android ftrace 抓：插 OTG 后 dwc3 **host** 态 MMIO 序列（B2）；`mUrEusb2/mUrQmp` 核对（B1）。
3. 触控 IC 型号/总线/GPIO（选 C1 路线）。
4. caihong UFS LUN 拓扑（哪几号 LUN、各 LUN GPT、GUID 是否冲突）→ 定 `CH_UFS_WP_LUN_MASK` + SanPolicy 验证（见 stage3-peripheral-bringup-plan §3）。
5. GH 看门狗 SMC 是否可用（iter3.46 EBS ping 后读屏/日志确认）。

## E. 可离线继续做（不需设备）
- 起草 `run.cmd` + ESP 自启服务骨架（A 的无输入操作环）——仿 rm9 `guest/esp_run_*`。
- 起草设备模式 USB link（B1）的固件驱动模块骨架（复用上面基址 + QSCRATCH VBUS override，PHY 表待设备核对）+ PC 侧 rm9link 式脚本。
- 触控路线乙的 ACPI I2C/触控 `_HID` 描述模板（IC 定了再填 `_CID`/中断）。
- **GPU 真加速**（另见 stage3-peripheral-bringup-plan §0.1 更新）：Turnip/freedreno 仅 Linux/Android；Windows 无公开 Adreno 750 驱动；唯一线索是 8 Gen 3 平板「已驱动 GPU」的社媒帖——需核实其作者/方法/是否泄露的骁龙 X 系 A7xx Windows 驱动可移植。

## F. 内核调试命脉：UEFI USB + WinDbg NET（task 3，驱动开发的先决）
所有外设驱动迭代都要靠内核调试。Lanai `docs/NTDBG.md` 给的 SM8650 方法是 **WinDbg NET 过 USB**：`bcdedit /store <ESP>\BCD /dbgsettings NET BUSPARAMS:1 KEY:1.2.3.4 HOSTIP:169.254.255.255 PORT:50000 NODHCP` + `/set {default} debug on`，"Windows 用固件的 USB 协议调试"。落地拆解：

- **两条通道，选其一先做**：
  1. **设备模式（推荐先做）**：Windows 用 EDK2 的 **`UsbKd`（USB Kernel Debug）**，把平板当 USB 网卡/调试器 function 暴露给 PC，PC 端 WinDbg NET 直连。依赖：固件 DWC3 处于 **device/gadget 模式** + `UsbKdDxe`/`KdUsb` + 网络栈。**rm9 的 rm9link 就是这个思路**（device function + PC UsbDk）。→ 接上 B1。
  2. **主机模式**：平板当 host，插一个 **USB 转以太网 dongle**（AX88772/RTL8153 等 EDK2 已支持的 CDC-NCM），固件 XHCI+NIC 栈提供 NET，Windows 用 EDK2 network→KD NET。依赖：`XhciDxe` + host 态 dwc3 + NIC。→ 接上 B2。
- **固件侧还缺的件**：
  - device 模式：把 `CaiHongUsbPhy` 之后加 **DWC3 gadget 运行**（rm9 `UsbReplay` 那套 DCFG/DEVTEN/RUN + VBUS override），并链入 **`UsbKdDxe`/`UsbMassStorage`**（Mu/MdeModulePkg 有 `NetworkPkg`、`MdeModulePkg/.../UsbKd`？实际 EDK2 有 `SecurityPkg`? KD USB 在 `MdeModulePkg/Bus/Usb/UsbKd`? 需确认存在性）+ `DpcDxe`/网络栈（`NetworkPkg`）。
  - host 模式：链入 **`XhciDxe`（MdeModulePkg）** + host 态切换序列（待 Android ftrace）+ NIC（CDC-NCM `UsbCdcNcm`/`NetworkPkg/...`）。
  - **ACPI/DT 需描述 dwc3 节点 + QSCRATCH**，且 **别在 EBS 后把 PHY/GDSC 关掉**（CaiHongUfsHc 的 quiesce 只管 UFS，不碰 USB，OK）。
- **顺序建议**：先 device 模式（不依赖外接 dongle，PC 用 UsbDk），因为 rm9 已验证；打通 = 拿到 `{default} debug on` + `/dbgsettings NET` 后 WinDbg 连上 = 正式进入驱动开发节奏。
- **主机侧**：PC 装 **UsbDk**（rm9 `tools/pc-link` 用）或 Windows 自带，把平板 USB 当网卡；WinDbg X 里 Configure Kernel Debug → Net → 对上 KEY/PORT。

## G. 本轮落地状态
- **CaiHongUsbPhy**：iter3.47 上线即崩（真机 `Synchronous Exception`，见 H 的 XPU 结论）→ **iter3.48 已下线**，源码保留，改走 SMC/安全时钟服务再上。
- **A 节控制平面 + recon.ps1**：已实现（无输入操作环 + 全量缺口抓取）。
- **驱动编写 CI 化**：`build-drivers.yml` 已能在 Actions 装 WDK 编出 `probe.sys`（KMDF ARM64 闭环打通）。

## H. caihong 实机 DTB 外设映射（2026-12-21 root adb 实测，/proc/device-tree + /proc/bus/input）
这些是**补 ACPI 设备节点的真值来源**（PE 和整机 Windows 都靠 ACPI 才能枚举外设）：

| 外设 | 实机节点 / 证据 | 关键地址/属性 | 备注 |
|---|---|---|---|
| **USB** | `soc/ssusb@a600000` compat `qcom,dwc-usb3-msm` | 0x0A600000（与 CaiHongUfsHc 同区，已在 MemoryMapLib "USB"） | 节点存在；Windows 侧用**自己的** dwc3/xhci 驱动，不受 UEFI XPU 限制 |
| **蓝牙** | `soc/bt_kiwi` compat `qcom,kiwi` | `qcom,bt-reset-gpio`、`qcom,bt-sw-ctrl-gpio`、`mpm_wake_set_gpios`、`mboxes`、`pinctrl-0` | **真实 bring-up 数据齐全**，是移植 QCOM BT 驱动的现成料 |
| **显示/DPU** | `qcom,mdss_mdp@ae00000`、`qcom,sde_rscc@af20000`、`qcom,mdss_dsi_ctrl0@ae94000`/`ctrl1@ae96000`、`dsi_phy0@ae95500`/`phy1@ae97500`、`oplus,dsi-display-dev` | DPU/DSI 全套 | GOP/面板时序来源；CSOT NT35652 |
| **音频** | input `pineapple-mtp-snd-card`、`soc/usb_audio_qmi_dev` | sound card = pineapple-mtp (WCD codec) | 移植 AudioReach/WCD 时的设备名参照 |
| **按键** | input `pmic_pwrkey`(event1)、`pmic_resin`(event2)、`gpio-keys`(event0) | 与 `CaiHongSpmiKeys` 的 PON KPDPWR/RESIN **完全对上** | 证实 SPMI 按键路线正确 |
| **触摸** | input `touchpanel`(event6/7) 路径 = `soc/ac0000.qcom,qupv3_1_geni_se/a90000.spi/spi_master/spi0/spi0.0` | **走 SPI**（GENI SE1 qupv3_1@0xac0000，SPI 引擎 0xa90000），非 I2C；`touchpanel_pen`/`OnePlus Pencil` 同总线 | 大概率 **HID-over-SPI** 触控；待 `spi0.0` 的 IC 名（Goodix/Syna/Focal…）定驱动路线 |
| **音频 codec** | i2c `13-000e wcd939x-i2c`、`4/7-003x aw882xx_smartpa` | **WCD9395** codec + **AW882xx** 功放 | AudioReach 移植的设备名/总线参照 |
| **GPU** | Android 有 `kgsl`（touchpanel handler 可见） | Adreno 750 在 Android=kgsl | Windows 侧仍需移植 A7xx Windows 驱动（小新线/骁龙X） |
| **相机CCI** | `qcom,cci0@ac15000`/`cci1@ac16000`/`cci2@ac17000` | — | 相机已去掉，仅记录 |
| **I2C/GENI** | `qcom,qupv3_1_geni_se@ac0000`、`qupv3_2_geni_se@8c0000`、`qupv3_i2c_geni_se@9c0000` | GENI 串口引擎 | 触摸/BT 走这些 I2C/UART |

**⚠️ XPU 关键结论（iter3.47 崩溃根因）**：caihong 的 **TrustZone/XPU 锁住 GCC(`clock-controller@100000`)、TCSR clkref、USB PHY 寄存器**，非安全 EL1 从 DXE 直接写 → 同步异常。rm9 红魔允许此类写，**配方不可照搬**。→ UEFI 侧要碰这些必须走 **SMC/QSEE 安全时钟服务**，或干脆让 **Windows 驱动自己经 SCM 配时钟**（推荐：外设 bring-up 交给 Windows 驱动，UEFI 只负责引导，别在 DXE 裸写外设时钟）。

**触摸待办**：已确认走 **SPI**（qupv3_1@0xac0000 → a90000.spi → spi0.0），非 I2C。下一步读 `spi0.0` 的 vendor/IC 名（Goodix/Synaptics/Focal/NT…）→ 决定 **HID-over-SPI**（若有标准 HID 描述符，走通用驱动+ACPI SPI 节点）还是 **VHF 桥**（rm9hid 式自制驱动）。注意：Windows 侧要能枚举，需 DSDT 里加 **SPI 控制器 + 触控从设备 `_ADR`/CS + 中断 GPIO**。


