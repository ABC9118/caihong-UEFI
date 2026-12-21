# caihong 实机外设/存储事实（root adb 实测 2026-12-21）

> 全部来自真机 `/proc/device-tree`、`/sys`、`sgdisk --print`、`/proc/bus/input`。这是补 ACPI、定写保护、选驱动路线的权威原料。

## 1. UFS 存储拓扑（6 个 LUN）
| LUN | 块设备 | 容量 | 内容 | Windows 会写? | 写保护 |
|---|---|---|---|---|---|
| 0 | **sda** | 476 GB | super(sda13) userdata(sda14) **esp(sda15)** **windows(sda17)** persist metadata keystore | **是（系统盘）** | **不可锁** |
| 1 | sdb | 8 MB | 小配置 | 否 | 可锁 |
| 2 | sdc | 8 MB | 小配置 | 否 | 可锁 |
| 3 | sdd | 32 MB | cdt/ddr/工程 | 否 | 可锁 |
| 4 | **sde** | 3.9 GB | **Android 启动链**：uefi/aop/tz/hyp/modem/bluetooth/abl/dsp/keymaster/**boot_a**/dtbo/vbmeta/vendor_boot/recovery | 否 | **锁这个** |
| 5 | sdf | 572 MB | oplusreserve/param/non-hyp | 否 | 可锁 |

- **磁盘 GUID（sgdisk --print）全部唯一、无重复** → **caihong 没有 rm9 那个"跨 LUN 共享 GUID 触发 storufs 重写 GPT"的变砖条件**。
- 结论：**`CH_UFS_WP_LUN_MASK = 0x10`（锁 LUN4 启动链）** 安全且关键（Windows 在 LUN0，不碰 LUN4）；更保守可 `0x3E`（LUN1–5）。**分层防护**：① SanPolicy=4（已烘进镜像，主防线）② fPowerOnWPEn LUN4（iter3.46 EBS 钩子，掩码待此值启用）③ 首启前 dd 备份各 LUN GPT 头尾。
- 扇区大小 4096（UFS 4K）。

## 2. 输入设备
- **触控 = Novatek NT36532**（`modalias=spi:nf_nt36532`，`of_compat=novatek,nf_nt36532`），挂 **SPI**：`soc/ac0000.qcom,qupv3_1_geni_se → a90000.spi → spi0.0`。
  - Novatek 是**私有协议**（非标准 HID）→ 走 **VHF 桥驱动**（rm9hid 式自制 .sys），不是 HID-over-SPI 通用驱动。
  - 还有 `touchpanel_pen` / `OnePlus Pencil`（手写笔，同 SPI 总线）。
  - **实机节点全值**（fdt.dts `nt36532@0`）：SPI **max-freq 12 MHz**（0xb71b00）、CS0；**IRQ=GPIO162**（0xa2，flag 0x2002）、**reset=GPIO161**（0xa1）、**CS=GPIO51**（0x33）；pinctrl phandle 0x5c0/0x5c1；**分辨率 2120×3000**（display-coords 0x848×0xbb8）、**10 点**（max-num-support 0x0a）、tx-rx 60×40、支持手写笔（pen）。→ 写 VHF 驱动 + ACPI SPI 从设备节点的全部原料齐了。
- **按键**：`pmic_pwrkey`(event1) / `pmic_resin`(event2) / `gpio-keys`(event0) —— 与 `CaiHongSpmiKeys`（PMK8550 PON KPDPWR/RESIN）**完全对上**，真机 APID 已找到（PON=533 GPIO6=559）。
- **蓝牙**：`soc/bt_kiwi` compat `qcom,kiwi`，带 `qcom,bt-reset-gpio`/`qcom,bt-sw-ctrl-gpio`/`mpm_wake_set_gpios`/`mboxes`/`pinctrl`。移植目标 `_HID=QCOM8073`（见 Lenovo DSDT）。
- **音频**：codec **WCD9395**（i2c `13-000e wcd939x-i2c`）+ **AW882xx** 功放（i2c-4/7）；声卡名 `pineapple-mtp-snd-card`；`usb_audio_qmi_dev`。

## 3. 显示 / GPU / USB 控制器（ACPI 用真值）
- **USB**：`soc/ssusb@a600000` compat `qcom,dwc-usb3-msm`（dwc3@0xA600000 + QSCRATCH@0xA6F8800）。
- **显示/DPU**：`mdss_mdp@ae00000`、`sde_rscc@af20000`、`mdss_dsi_ctrl0@ae94000`/`ctrl1@ae96000`、`mdss_dsi_phy0@ae95500`/`phy1@ae97500`、`oplus,dsi-display-dev`。面板 CSOT NT35652 2120×3000 dual-DSI/dual-DSC。
- **GENI 串口引擎**：`qupv3_1_geni_se@ac0000`（SPI/UART 用）、`qupv3_2_geni_se@8c0000`、`qupv3_i2c_geni_se@9c0000`。
- **相机 CCI**（已去掉，仅记录）：`cci0@ac15000`/`cci1@ac16000`/`cci2@ac17000`。
- **GPU**：Android 侧 kgsl 存在（touchpanel handler 可见）；DT 里 GPU 节点名待再查（`pineapple-gpu.dts`）；Windows 绑定目标 `_HID=QCOM8075`（Lenovo DSDT）。

## 4. 高通 Windows 驱动 _HID 对照（来自同芯片 Lenovo TB321FU DSDT，已 iasl 验证）
`UFS0=QCOM24A5` `PEP0=QCOM8051` `CLKC=QCOM8050`(时钟,经SCM非裸MMIO) `GIO0=QCOM8055`(TLMM) `QGP1/2=QCOM8052`(GENI SE) `I2C=QCOM8053` **`SPI4=QCOM8054`(触控总线,reg 0xA90000/IRQ 0x185)** `UR=QCOM8056`(UART) **`BTH0=QCOM8073`(蓝牙)** `SPMI=QCOM8058` `GPIO=QCOM8065` **`GPU0=QCOM8075`(class 0x03)**。
- **XPU 关键**：caihong 的 TrustZone 锁 GCC/TCSR 时钟寄存器（iter3.47 DXE 裸写崩）；但 **Windows 靠 QCOM8050 时钟驱动经 SCM 配时钟，不受此限** → 外设 bring-up 交给 Windows 驱动，UEFI 别裸写外设时钟。

## 5. 待补（下次设备在线）
- DTBO 分区里触控/面板更细的 GPIO（reset/IRQ 号）——`/dev/block/by-name/dtbo_a=sde17`，可 dd 出来 dtc 解。
- GPU DT 节点的确切 reg/IRQ/GMU/SMMU SID。
- BT 的 UART 具体走哪个 GENI SE + 固件下载路径。
