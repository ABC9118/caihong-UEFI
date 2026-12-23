# stage 1C 真机验证证据（adb root 只读，2026-12-19）

> 状态：**活体验证轮次 1 完成**。设备原型号 **OPD2404**（OnePlus Pad Pro / 国际版 OnePlus Pad 2 / SM8650 / pineapple；2026-12-19 用户确认——运行系统属性 `OPD2513/OP6547L1` 为移植镜像残留，不作机型依据，冲突闭环见 `upstream-source-audit.md`），ColorOS 17.0.2.300(CN01)，Android 17，`ro.boot.flash.locked=1`、`ro.boot.vbmeta.device_state=locked`、`ro.boot.verifiedbootstate=green`、`ro.build.type=user`、`ro.debuggable=0`；**adb 会话为 root（KSU 提权）**，serial `REDACTED_SERIAL`（原始值见私有仓 caihong-info 证据 01）。全部命令只读；无任何写入/刷写。adb：`<platform-tools>`（adb/fastboot 经 PATH）。
> 意义：把 1A/1B 的 dt-candidate / uefi-gate 项大面积升级为 **dt-live**；修正了 3 处 1A 候选错误（ECAM 基址、BT UART 归属、UFS IRQ 号）；为迭代 2.1 驱动修正与 fastboot boot RAM 测试提供地面真值。

## A. 显示（优先级 1）

| 项 | 活体值 | 证据命令 |
|---|---|---|
| 面板兼容串 | `qcom,mdss_dsi_panel_csot_nt36532_2120_3000_dual_dsc_144hz_vid`，PanelID-0x00488000 | `/proc/cmdline`（`msm_drm.dsi_display0=...`）|
| 触摸绑定 | `touch_panel0=0:novatek,nf_nt36532:`、`oplus_bsp_tp_custom.dsi_display0=...:novatek,nf_nt36532` | 同上 |
| 逻辑方向 | 面板原生 2120×3000（竖屏）；系统逻辑 **3000×2120 横屏**（installOrientation ROTATION_270；viewport logicalFrame 3000×2120）→ **1C PCD 3000×2120 横屏决策正确** | `dumpsys display` |
| 刷新率 | supportedRefreshRates [144,120,90,72,60,50,48,45,40,36,30]；DFPS 列表 [120,144,90,60,50,48,30]；当前 50Hz render | `dumpsys display` / `dumpsys SurfaceFlinger` |
| DRM 连接 | card0-DSI-1 **status=connected**，modes `3000x2120x{120,30,48,50,60,90,144}vid`；sde-crtc-0..5（6 个）；card0-DP-1、Virtual-1/2 | `/sys/class/drm/` |
| 面板时序（live FDT） | clockrate **0x4acbe680=1254876800** ✓；per-DSI 1500×2120（0x5dc×0x848）；hpw 20/hbp 100/hfp 118/vpw 2/vfp 26/vbp 208；DSC slice 750×20、8bpp、v1.2、1 encoder；traffic non_burst_sync_event；制造 csot-novatek；物理 250×177mm；peak 540nits | 活体 FDT `/sys/firmware/fdt` |
| ESD/error-flag | dmesg 每 ~2s `dsi_display_status_check_error_flag` first read master=0 slave=0（机制活体）| `dmesg` |
| 面板 GPIO（live FDT fixup 后） | reset=**GPIO133**（0x85）、error-flag=**GPIO86**（0x56）、error-flag-slave=**GPIO43**（0x2b）| 活体 FDT |
| 背光 | `bl_ctrl_external` + `oplus,bl-use-ktz8866-ic-ctrl`（KTZ8866 外部 IC 控光）✓；`/sys/class/backlight/panel0-backlight` 绑定 **mdss_mdp**（MDP 框架），max_brightness **2047**（11bit PWM）；KTZ8866×2 在 i2c@a88000/@a98000 addr 0x11（活体节点存在）| 活体 FDT + sysfs |
| 帧缓冲 | **无 /sys/class/graphics（无 fb0）**——内核纯 DRM；`video=vfb:640x400,bpp=32,memsize=3072000` 在 cmdline 但未注册 legacy fb；无 /sys/firmware/efi（DT 启动）| sysfs 探测 |
| UEFI 侧（1C 关） | GOP=SimpleFbDxe 复用 Display_Reserved 0xD5100000/0x2B00000 —— **活体 splash 区确认**（`/proc/iomem` d5100000-d7bfffff reserved；live FDT `splash_region` label=`cont_splash_region` reg=0xd5100000/0x2b00000）| iomem + FDT |

## B. 触摸（优先级 2）

| 项 | 活体值 |
|---|---|
| 主触摸 | **novatek nf_nt36532 status=okay**，SPI0（qupv3_1 SE1 0xac0000/spi@a90000，spi0.0）；IRQ=**GPIO162**（interrupts [0xa2 0x2002]）；rst=**GPIO161**；cs=**GPIO51**；10 指（max-num-support 0xa）；坐标 21200×30000（panel-coords 2120×3000×10）；spi-max 12MHz；fw 名 `0X21N2NI9N19`；**noflash（FW 内嵌 DT firmware-data-0）**；incell；pen 支持；external name FA261 |
| 输入设备 | event6=touchpanel（ABS_X max 21199/ABS_Y max 29999/10 指 slot max 9）；event8=touchpanel_pen（独立笔设备）；event7=touchpanel_kpd；Handlers 含 touch_boost_cpufreq/kgsl/oplus_keyevent_notifier |
| goodix GT9916S | **活体 status=disabled**（本 SKU 未 probe；goodix_ts 模块 loaded 但无设备）；与 novatek 同 GPIO（161/162/51）互斥变体结构活体验证 ✓ |
| Trusted Touch | goodix 节点带 qts 属性活体：`qts,trusted-touch-mode="vm_mode"`、`qts,touch-environment="pvm"`、`qts,trusted-touch-type="primary"`、spi-irq 0x256(598)、io-bases 0xa90000/0x1000、**vm-gpio-list=[48,49,50,51,161,162]** ✓ 与 1A 一致 |
| TP 驱动日志 | dmesg `[TP0]touchpanel: irq gpio is 0`（TP0 活体循环检查）|

## C. 蓝牙 / WLAN（优先级 3）

| 项 | 活体值 |
|---|---|
| BT 栈 | State **ON**；`bluetooth.fwversion=BTFW.HAMILTON.2.0.1-00265-PATCHZ-1.62251.12.95457.2` ✓；`persist.vendor.qcom.bluetooth.soc=hamilton`；`vendor.bluetooth-1-1-qti` 服务 running；`hci_uart`+`btqca`(0.1) 模块 loaded，`hci_uart_qca` 驱动已绑定 |
| **BT UART（活体定论）** | **ttyHS0 = qupv3_2 SE2 (0x8c0000) / uart@898000**（phandle 0x43f）——BT HAL（pid 1787, user bluetooth）**fd 11 → /dev/ttyHS0** 实证；该节点 4 态 pinctrl（default/active/sleep/**shutdown**=BT 固件下载特征）、wakeup GPIO27。**1A 的 "SE1/a9c000 候选" 作废**（SE1/a9c000=ttyHS5=pogo 键盘）|
| WLAN/BT combo | PCIe **0000:01:00.0 = 17CB:1107** class 0x028000，driver **cnss_pci**，OF 路径 `qcom,pcie@1c00000/pcie0_rp/cnss_pci0` ✓；`0000:00:00.0 = 17CB:0113`（class 0x060400 RC 桥，无驱动，pcie-msm 平台管理）；ECAM 活体 bus0@**0x60300000**、bus1@0x60400000 |
| cnss-kiwi | bt-en=**GPIO17**、wlan-en=**GPIO16**、sw-ctrl=GPIO18、wlan-sw-ctrl=GPIO19 ✓ 全活体；supported-ids [0x1107]；memory-region→cnss_wlan_region（2MB 池）；iommu-group → geometry **[0x98000000 0x18010000]**、dma-pool [0x98000000 0x18000000]、msi 0x1000、fastmap/coherent；reg smmu_iova_ipa 0xb0000000/0x10000 |
| WLAN | wlan0+p2p0+wifi-aware0 up；cnss-daemon/wifi_hal_legacy/wificond running；`wlan.driver.status=ok`；ko=qca_cld3_wlan.ko；fw path cmdline `.../vendor/firmware/wlan/qca_cld/kiwi_v2`；QSPA wlan enabled |
| 固件文件 | `/vendor/firmware/wlan/qca_cld/kiwi_v2/` 仅 WCNSS_qcom_cfg.ini + wlan_mac.bin（BTFW 在 firmware_mnt/persist 分区，cmdline firmware_class.path 多路径）|

## D. 按键

| 通道 | 活体值 |
|---|---|
| 电源 | event1 `pmic_pwrkey`（pmk8550 pon_hlos@1300:pwrkey，code **116** BE-int）✓ |
| 音量上 | event2 `pmic_resin`（code **115**）✓ |
| 音量下 | event0 `gpio-keys` → `//soc/gpio_keys/vol_up` 节点（**DT 节点名 "vol_up" 是命名误导**）：gpios=[pm8550-gpio phandle 0x57f, **GPIO6**, flags 1]，linux,code=**114 (KEY_VOLUMEDOWN)**，debounce 15ms，wakeup ✓ |
| bark | event3 `pmic_pwrkey_resin_bark` ✓ |
| pogo 唤醒 | event4 `pogo_wakeup`（virtual，Vendor 8286 Product 8002，KEY_POWER+oem 028e/028f）✓ |
| 触觉 | event5 `qcom-hv-haptics`（pm8550b）✓ |
| Pencil | event11 `OnePlus Pencil`（uhid 330a:0001，BLE 已连接，MAC 78:6c:ab:a4:9b:b8）✓ |

## E. 内存映射（uefi-gate → 活体对照）

- **/proc/iomem 活体关键区**：`d5100000-d7bfffff reserved`（=Display_Reserved/splash ✓）、`15000000 apps-smmu`、`17100000 GICD`、`17180000-1737ffff GICR`（**0x200000 = 16 帧**，rd stride 0x20000 ✓）、`179a0000 ubwcp-smmu`、`03da0000 kgsl-smmu`、`0f000000 pinctrl(TLMM)`、`0c42d000 spmi-0 cnfg`+`0c4c0000 intr`、`1d840000 ufs_mem`（+ice/hwkm/mcq×2）、`0a60c100 dwc3`、`89c000 qup_uart se_phys`（控制台）、`ac0000 qupv3_1`、`8c0000 qupv3_2`、`60300000-63ffffff qcom,pcie@1c00000`（ECAM；bus0 子项 00:00.0、PCI Bus 0000:01 子项 01:00.0 cnss）、`a8010000-a9c0ffff Kernel code`、`aa040000 Kernel data`、initrd `b6a4b000-b7ffedd4`。
- **/memory 活体 reg**（与 iomem 逐一吻合）：低区 816e0000/0x320000、81cf5000/0xb000、81f20000/0x580000、e1bb0000/0x1dc50000、ffe00000/0x200000、82800000/0x2000000、84a00000/0x16600000、a3180000/0x31ca3000、d5100000/0x2f00000；高区 **0x880000000/0x2f700000、0x8b0000000/0x5f00000**（16GB，DRAM 主体在 0x880000000+）。
- **reserved-memory 活体全表**（= UEFI 不得踩区 + MemoryMapLib 回填材料）：gunyah_hyp 0x80000000/0xE00000 ✓、cpusys_vm 0x80e00000/0x400000（**新**）、xbl_aop_merged 0x81a00000/0x260000（我们拆成 XBL_DT+XBL_Ramdump 两段）、aop_cmd_db 0x81c60000/0x20000（**新**）、aop_tme_uefi_merged 0x81c80000/0x74000（**新**）、chipinfo 0x81cf4000/0x1000（**新，紧邻 UEFI_Log**）、smem 0x81d00000/0x200000 ✓（hwlocks 2,3）、adsp_mhi 0x81f00000/0x20000（**新**）、pvmfw 0x824a0000/0x100000 ✓、global_sync 0x82600000/0x100000（**新**）、tz_stat 0x82700000/0x100000（**新**）、qdss 0x82800000/0x2000000、qlink_logging 0x84800000/0x200000 ✓、mpss_dsm 0x86b00000/0x4900000(disabled)、q6_mpss_dtb 0x9b000000/0x80000、ipa_fw 0x9b080000/0x10000、ipa_gsi 0x9b090000/0xa000、gpu_microcode 0x9b09a000/0x2000 ✓、lost_reg_mem 0x9b09c000/0x4000、spss 0x9b0a0000/0x1e0000 ✓、spu×2、camera 0x9b300000/0x800000（**新**）、video 0x9bb00000/0x80000、cvp 0x9c300000/0x700000、cdsp 0x9ca00000/0x1400000、q6_cdsp_dtb 0x9de00000、q6_adsp_dtb 0x9de80000、adspslpi 0x9df00000/0x5280000、tz_merged 0xd8000000/0x800000、hwfence-shmem 0xd4e23000/0x2dd000、trust_ui_vm 0xf3800000/0x4400000、oem_vm 0xf7c00000/0x4c00000、llcc_lpi 0xff800000/0x600000、qseecom 池 0x1400000、qseecom_ta 0x1000000、qmc_dma 0x1000000、non_secure_display 池 0xa400000、vm_comm_mem 0x400000、va_md 0x1000000、sp 0x1000000、cdsp_eva 0x400000、adsp_heap 0xc00000、secure_cdsp 0x4800000、linux,cma 0x2000000、debug_kinfo 0x1000、ramoops 0x240000（pmsg 0x200000+console 0x40000）、mem_dump 0x1800000、**cnss_wlan_region 0x2000000（可重用池）**、**splash_region label=cont_splash_region 0xd5100000/0x2b00000** ✓✓、**botloader_mem@0x81CE4000 label=bootloader_log_mem 0x10000** ✓✓（=我们的 UEFI_Log）、**device_info_mem@0xA4F00000 label=dump_device_info_mem 0x8000**（**新**）、demura_region_0/1（reg=0 占位）。
- **注意**：内核 iomem **没有** 0xA7000000-0xA7FFF000（FD_Reserved/UEFI_FD/Info_Blk/MMU_PageTables/Log_Buffer/UEFI_Stack/SEC_Heap/Sched_Heap/FV_Region/UEFI_RESV）——这些是 UEFI 侧 giulia 布局约定（内核启动时 ABL 已释放），**UEFI 地面真值只能靠 fastboot boot 诊断固件的自检页 + CHDD/CHLG 导出回填**（fastboot 测试第 2/3 页即打印我们的表）。

## F. IORT / SMMU（1B 候选 → 活体确认）

- **PCIe0 iommu-map（活体）**：`[0x0 0x52 0x1400 0x1, 0x100 0x52 0x1401 0x1]` → RID 0x0→stream **0x1400**、RID 0x100→**0x1401**，SMMU=apps(phandle 0x52) ✓ 与 1B CSV 一致。
- **PCIe1 iommu-map**：`[0x0 0x52 0x1480 0x1, 0x100 0x52 0x1481 0x1]` → 0x1480/0x1481（RP 虽 disabled，stream 已保留）。
- **设备 stream（活体 iommus 属性）**：UFS=**0x60**（apps-smmU）、DWC3=**0x40**、SDE unsec CB=**0x1c00**(2 ctx)、SDE sec CB=**0x1c01**(vmid 0xa)、cam IFE=**0x800**(32ctx)、JPEG=**0x18a0**(64ctx)、ICP=**0x1800/0x1820/0x1840/0x1880/0x18c0**(5 CB)、CDM=**0x1860**、CRE=**0x18e0**。
- **QTB 活体表（10 个）**：kgsl gpu_qtb@3de8000 stream **0x0-0x3ff**；ubwcp_qtb@179e8000 **0x0-0x2**；apps-smmu 下 8 个：anoc_1@16f1000 **0x0-0x3ff**、anoc_2@171a000 **0x400-0x7ff**、cam_hf@17d2000 **0x800-0xbff**、nsp@7d3000 **0xc00-0xfff**、lpass@7b3000 **0x1000-0x13ff**、**pcie@16cd000 0x1400-0x17ff**（opt-out-tbu-halting）、sf@17d1000 **0x1800-0x1bff**、mdp_hf@17d0000 **0x1c00-0x1fff**。apps-smmu `qcom,handoff-smrs=[0x1c00 0x2]`。
- **SMMU 实例基址活体**：apps 0x15000000/0x100000 + TCU 0x151fe000/0x40 ✓；kgsl 0x3da0000/0x40000 + TCU 0x3de6000/0x40（256KB 基窗）；ubwcp 0x179a0000/0x10000 ✓。
- **IOMMU geometry 活体**：cnss_pci0 组 [0x98000000 0x18010000]；GENI SE（qupv3_1/qupv3_2）与 sdhci 几何 [0x40000000 0x10000000]；UFS dma-pool [0x1000 0xfffff000]；DWC3 pool [0x90000000 0x60000000]；SDE unsec pool [0xd50a0000 0xd7c00000 0x283f0000]；cam ife/jpeg/cdm/cre pool [0x100000 0xffe00000]；cam icp pool [0xf9500000 0x6a00000]。

## G. 其它硬件（优先级 4+）

- **UFS**：ufshc@1d84000 status ok；reg 5 窗口活体一致（ufs_mem 0x1d84000/0x3000、ice 0x1d88000/0x8000、hwkm 0x1d90000/0x9000、mcq_sqd 0x1da5000/0x2000、mcq_vs 0x1da4000/0x10）；**IRQ 活体 = 0x109(265)**（1A/CSV 记的 0x129 有误，修正）；reset-gpio=**GPIO210**（新）；lanes 2；prime 0x80/silver 0xf；interconnect ufs-ddr/cpu-ufs。
- **USB**：dwc3@a600000 reg 0xa600000/0xd93c、IRQ 0x85(133)、stream **0x40**、dr_mode otg、super-speed、usb-role-switch ✓。
- **SPMI**：spmi-0 cnfg 0xc42d000-0xc42d0fff + intr 0xc4c0000 ✓（pmk8550@0、pm8550b@7、pm8550、pm8010 等在其上）。
- **TLMM**：pinctrl@f000000（1MB）活体；Q2SPI pinctrl pins=gpio21/22/23（SE13）；wcd939x_reset=gpio107；pogo_power=gpio100。
- **pogo folio（活体全量）**：`tty-name-string="ttyHS5"` ✓✓；uart-tx-en=**GPIO14**、uart-wake=**GPIO137**、pogo 电源=**GPIO100**；键盘名 "OPPO Pad 3 Pro Keyboard|OnePlus Pad Pro Keyboard|OnePlus Pad Smart Keyboard"；触摸板 2764×1630（touchpad-xy-max [0xacc 0x65e]）、分辨率 23。
- **GPU**：kgsl-3d0 status ok；reg 7 窗口（0x3d00000/0x40000、0x3d61000/0x3000、0x3d50000/0x1000、0x3d9e000/0x2000、0x10900000/0x8000、0x10048000/0x8000、0x10b05000/0x1000）；gpuclk 当前 231MHz；gpu-mempools×6；Adreno 750。
- **音频**：wcd939x_i2c@e 在 i2c@a8c000（bus 13）活体；aw882xx smartPA×3（addr 0x34/0x35/0x37，qupv3_i2c SE 0x9c0000 bus）；sc8547 svooc（bus 10/11）+ sc8547a + cp；pencil 无线充 @0x41；ktz8866×2（bus 11/12? i2c@a88000、i2c@a98000 addr 0x11）。
- **Q2SPI**：q2spi@894000（qupv3_2 子节点）**活体 status=disabled**——HLOS 不用（启动期 XBL/ABL 使用后关闭）→ Q2SPI=启动闪存接口结论闭合。
- **NFC**：nq@28 在 i2c bus 11（a80000）设备存在（11-0028），但 **nqnci 模块未加载**（NFC 驱动未起）——待迭代 3 评估。
- **其它活体**：vidc@aa00000 okay；hvc0-63 = Gunyah pVM 控制台 64 个；`console=ttynull`（无内核串口控制台）；`kvm-arm.mode=protected`；bootconfig 在用；`oplusboot.prjname=23927`。

## 修正清单（对 1A/1B 文档）

1. **PCIe ECAM 基址 0x60100000 → 0x60300000**（/proc/iomem 活体；bus0@60300000=17CB:0113 RC 桥，bus1@60400000=cnss 17CB:1107）。驱动已修（迭代 2.1）。
2. **BT UART：SE1/a9c000 → SE2/0x898000（ttyHS0）**（BT HAL fd 实证 + 4 态 pinctrl shutdown 特征）。驱动已修。
3. **UFS IRQ 0x129(297) → 0x109(265)**（live FDT interrupts=[0x0 0x109 0x4]）。
4. **QTB 表**：活体 10 个（apps 8 + gpu + ubwcp），与 1A §3.2 的 9 个（apps 8 + gpu）+ ubwcp 逐值一致；活体树无 mdp_sf/wb/rot/video QTB（1A 亦未列）。
5. **gpio_keys 节点名 "vol_up" 实为 VOL DOWN**（GPIO6/code 114）——DT 命名误导，以 linux,code 与输入系统为准。
6. **pogo**：ttyHS5 + GPIO14(tx-en)/GPIO137(wake)/GPIO100(power)。
7. **goodix 本 SKU 活体 disabled**（非"变体未定"）。
8. **NFC nqnci 未加载**（硬件在，驱未起）。
9. **UFS reset GPIO210**、面板 reset GPIO133/err 86/43、触摸 162/161/51、cnss 17/16/18/19 —— 全部 fixup 后活体值与 1A 提取一致（1A 的 fixup 数值语义解释正确）。

## H. fastboot RAM 启动轮次 1（2026-12-19，非破坏）

- 设备活体状态：`fastboot getvar` → **`unlocked:yes`**（bootloader 实际已解锁；Android props locked/green 与 cmdline orange 的矛盾以 fastboot 变量为准）、`current-slot: b`、`partition-type:uefi_a=raw`、max-download-size 768MB。
- `fastboot boot <raw FD>`：宿主 fastboot 37.0.1 自动包装（"creating boot image - 4196352 bytes"），ABL 接受（Sending OKAY / Booting OKAY），**约 6 秒退回 fastboot 界面**——与第三方 bringup 日志（yake1145141 B26）记录的 v1 头镜像行为一致：**本机 ABL 只接受 Android boot image v4 头**。
- 结论：raw FD 直接 fastboot boot 在本机 ABL 上不可行（自动包装出低版本头）；须 Mu 原生 BootShim+mkbootimg v4 包装（迭代 2.2，run#10 验证）。BootShim 会把 FD 复制到 0xA7100000 再跳转，顺带解决位置相关 FD 的加载地址问题。
- 副作用排查：botloader_log 驱动虽绑定（`/sys/bus/platform/drivers/bootloader_log`），但**无可读数据节点**，CHDD/CHLG 无法从 Android 侧回读——屏幕巡游是唯一观察通道（设计如此）。
- V-FLASH-1 **闭合**：locked 属性为误报（fastboot 变量 unlocked=yes），fastboot boot 放行；剩余风险是 FD 执行后的显示输出（GOP）与人因读屏。

## I. fastboot RAM 启动轮次（2026-12-19，里程碑）

- **轮次 1（raw FD，宿主 fastboot 自动包装）**：ABL 接受但约 6 秒退回 fastboot 界面——宿主包装出低版本头，本机 ABL 只认 v4（§H 已记）。
- **轮次 2（迭代 2.2 BootShim+mkbootimg v4 包装 RELEASE .img，run#10 产物）**：`Sending 'boot.img' OKAY / Booting OKAY`；fastboot/adb 会话消失（USB 控制器被接管/重枚举）；屏幕退回 fastboot UI 无其他变化——FD 链执行但 RELEASE 无面板输出（RELEASE 下 SerialPortLib=Null，GOP/ConOut 通道未证实）。
- **轮次 3（run#11 DEBUG 包装 .img，FrameBufferSerialPortLib 面板日志通道）**：**屏幕成功输出**（用户照片）：
  ```
  Project Silicon for caihong-woa caihong diagnostic
  Firmware Version 4.0 Build at 05:50:14 on Dec 19 2026
  "PIL_Reserved" (0x8BC00000) and "gpu_microcode" (0x9B09A000) Overlap!
  ```
  **意义**：BootShim 跳转 → FD 入口 → SecMain → PEI（MemoryInitPei）全链活体打通；DEBUG 面板日志通道（LocateMemoryRegionByName("Display_Reserved") 直接写 0xD5100000，不经 GOP）活体证实；SMBIOS/平台名字符串活体输出。
- **死因精确**：PEI 内存表校验器（SiliciumPkg `MemoryInitPeiLib` 的 `ValidateMemoryMap`：按地址排序后检查 RAM 区（≥PcdSystemMemoryBase）重叠）在我们表的 `PIL_Reserved 0x8BC00000/0x17580000`（ABL 时代粗粒度）与 `gpu_microcode 0x9B09A000`（内核 DT 在 PIL 内部的 HLOS 时代细 carved 区）重叠处 halt（CpuDeadLoop）。
- **修复（迭代 3.1，`d0e6398`，run#12 DEBUG 验证中）**：MemoryMapLib 删除 gpu_microcode 条目（细区不单列原则——UEFI 时代只有粗 PIL）；其余 RAM 区逐对不相交（已扫），MMIO 区被校验器跳过。
- **下一预期**：run#12 DEBUG 镜像启动后面板日志滚过校验器 → MMU 配置 → DxeCore → 驱动派发（含 CaiHongDiag 入口 DEBUG 行）→ RELEASE 则输出干净巡游。

## J. DxeCore 加载失败轮（2026-12-19，迭代 3.2 修复）

- **现象**（run#11/12 DEBUG 镜像，屏幕）：`Project Silicon for caihong-woa caihong diagnostic` / `Firmware Version 4.0 Build at ...` / `Failed to load DXE Core from any FV`（PeilessSec.c:235 的 DEBUG_ERROR）——内存表校验器已过、PEI 完成、DXE 交接失败。
- **根因链**（yake 0003 补丁注释 + Mu 源码交叉验证）：GenFds 对 4MB FVMAIN_COMPACT 以 **16MB 字典** LZMA 压缩；原生 LzmaCustomDecompressLib 的 scratch 固定 **64KB**；LzmaDecode 经 ISzAlloc 从 scratch 分配字典 → SZ_ERROR_MEM → LzmaUefiDecompress 报 RETURN_INVALID_PARAMETER → FfsProcessSection 转 **EFI_NOT_FOUND** → PeilessSec 的 DecompressFvs 解压不出内层 FVMAIN → LoadDxeCoreFromFv 找不到 DxeCore。giulia 3MB FD 字典小、原生可跑（上游未暴露）；本机 4MB FD（Shell+应用）必触发。
- **修复**（迭代 3.2，run#14/15 两轮试错后定稿为 3.2b）：① ~~vendor LzmaCustomDecompressLib 进 overlay + DSC NULL| 覆盖~~（run#14 UTF-16 事故排除后，run#15 证明板级 NULL| 覆盖会把 vendor 库的 ExtractGuidedSectionLib 依赖相位失配注入 DXE 模块——PrintDxe 链接 PEI 的 PrePiExtractGuidedSectionLib 报 HobLib 符号未定义——已撤销）；② **定稿方案**：build.sh 构建时 cp 修补版 LzmaDecompress.c（`uefi/scripts/patched/`，scratch = MAX(64KB, 流内字典+1MB)，yake 0003 同机制）覆盖 Mu_Basecore 子模块钉住文件；③ ConfigurationMapLib `EnableMultiCoreFvDecompression` 1→0（yake 同设备工作配方，保留）。
- 交叉验证（yake B11.3）：SimpleFbDxe 不初始化 MDSS，只包装 bootloader 已初始化的 framebuffer 为 GOP——与我们的显示链假设一致。
- 过程记录：迭代 3.2 首次构建（run#14）被 Mu OverrideValidation PreBuild 插件拒绝——vendor 上游文件经 PowerShell `git show >` 抓取为 UTF-16LE（PS 重定向默认编码），Python 校验器按 UTF-8 读入报 UnicodeDecodeError；19 个文件全部转 UTF-8 无 BOM 后重建（run#15）。 vendor 上游文件的正确抓取方式：curl -o 或 .NET 显式字节流，落地验证首字节。

## K. DxeCore 未打包轮（2026-12-19，迭代 3.3 修复）

- **现象**（run#12/16 DEBUG 镜像）：迭代 3.2b LZMA scratch 修复后，屏幕仍停在 `Failed to load DXE Core from any FV`。
- **关键反证**：Sec.c 的失败路径是先打印 `Failed to Decompress FV!` 并提前 return；屏幕出现的是 DxeCore 行 → **DecompressFirstFv 返回成功，LZMA guided 解压链路在真机正常工作**。§J 把 scratch 缺陷当作阻塞死因的叙述被本轮纠正——scratch 修复保留为保险（FVMAIN 增大后字典可能变大），但它不是阻塞点（run#12 无修复时也走到同一行）。
- **根因（构建日志静态审计，不依赖真机）**：run#16 日志 GenFfs 调用直方图 = `EFI_FV_FILETYPE_DRIVER x25 + APPLICATION x6 + SECURITY_CORE x1`，**无 `EFI_FV_FILETYPE_DXE_CORE`**——DxeMain.inf 被编译链接（日志 L1852-1953）但从未打包进 FvMain。Mu 的 FDF 语义：**APRIORI 段只做 DXE 派发排序，GenFds 不把其中 INF 打包进 FV**；上游 giulia 的 DXE.inc 在 APRIORI.inc 之外把同一批模块再列一遍（其 DXE.inc 头两行即 DxeMain/Pcd）。我们的 DXE.inc 只列了"其余"模块，APRIORI 集 13 个（DxeMain/Pcd/ReportStatusCodeRouter/StatusCodeHandler/RuntimeDxe/CpuDxe/ArmGicDxe/Metronome/TimerDxe/ResetSystem/Variable/Watchdog/SecurityStub）全部漏打包；25 个 GenFfs DRIVER 恰好 = DXE.inc(17)+FDF 正文(4)+Extra 链(4)，与"仅缺 APRIORI 集"完全吻合。
- **修复（迭代 3.3，`441623c`，run#17/18 双绿）**：DXE.inc 按 giulia 同序补齐 13 个 APRIORI 核心模块；DSC 无需改（include 链 [Components] 已声明，giulia 同链构建为证）。run#17 DEBUG（50459101783）与 run#18 RELEASE（50459796965）构建日志 GenFfs 直方图均含 `EFI_FV_FILETYPE_DXE_CORE x1`（GenFfs -g D6A2CB7F），DRIVER 由 25→37（+12 驱动 +1 核心 = 补齐的 13 模块）；FVMAIN DEBUG 3.73MB/RELEASE 2.9MB，FD 均恰 4MiB。产物：DEBUG .img 700416B sha256 `fe47ee514052c14ece16fc9d9acb9763eaa5d41d556ed79d51c279aefe3f9f33`、RELEASE .img 573440B sha256 `3dcdfb336244c20a7515e5a6652c33c728511cf8d5a474f126a3ddb7039b668e`（均 v4 头+gzip，宿主侧校验通过）。LZMA guided 段保留（真机已证可解压）；yake 的"FVMAIN 不压缩"配方是其 Mu-Qcom fork 树对 Decode 失败的应答（其 B18证据链在 fork 树上取得），我机无此症状，不迁移。
- **审计技术沉淀**：GenFfs `-t` 直方图 = FV 内容静态审计法；"APRIORI 引用但 FV 正文未列" = 漏打包高危信号。

## L. DXE 派发活体 + RamManagerDxe 排除轮（2026-12-19，迭代 3.4）

- **run#17 DEBUG .img 真机启动（迭代 3.3 修复后，用户照片）**：`FV Hob 0xA7100000-0xA74FFFFF`（外层 FD）+ **`FV2 Hob 0xD216C000-0xD2526FFF`**（LZMA 解压后的内层 FvMain 发布于 DXE Heap，3.73MB 与构建报告吻合）+ FV_IMAGE 文件 GUID 9E21FD93；**DxeCore 进入，DXE 派发生行**：按 APRIORI 顺序加载 Pcd(Pedxe)/ReportStatusCodeRouter/StatusCodeHandler/RuntimeDxe/ArmCpuDxe/ArmGicDxe/Metronome/ArmTimer/ResetSystem/Variable/Watchdog/SecurityStub/DevicePath/HiiDatabase/MonotonicCounter/SimpleTextInSerial/Print——迭代 3.3 的 13 模块补齐在真机生效；另有 "Successfully Enabled UFS Cache Coherency"（QcomPkg 库构造器通过行）。
- **halt**：`Failed to Locate RAM Partition Protocol!` → `ASSERT_EFI_ERROR (Status = Not Found)` → `ASSERT [RamManagerDxe] AutoGen.c(346)` 死循环。
- **根因**：RamManagerDxe 入口 ManageRam → RamManagerLib 的 GetRamPartitions → `LocateProtocol(gEfiRamPartitionProtocolGuid)`；该协议由厂商 EnvDxe/SmemDxe 发布（ABL InfoBlk 交接数据），**开源树内零发布方**（GitHub code search 全树仅协议头/RamManagerLib 实现/库 inf/dec GUID 声明 4 处命中，无 InstallProtocolInterface 发布者）。
- **移除安全性审计**：RamManagerLib 消费者全树唯一 = RamManagerDxe（Samsung/MediaTek 为各自实现，SiliciumNullPkg 提供 Null 库供不用它的平台）；FV 内其它模块零依赖。yake 同设备硬件验证 FDF 本就不含 RamManagerDxe（giulia 含它是因为其构建带厂商 Binaries/）。
- **修复（迭代 3.4，`92dba02`，run#19 验证中）**：caihong.fdf 移除 RamManagerDxe（FDF 内留注释说明）。下一预期：越过 RamManager 继续派发（SimpleFb/GOP、控制台、CaiHongDiag 入口、巡游），或暴露下一个厂商协议依赖（迭代法）。

## M. GICR rd1 halt 轮（2026-12-19，迭代 3.5）

- **run#19（50463412777，head `92dba02`，DEBUG .img）真机启动**（fastboot boot RAM 零写入，用户侧执行）：诊断驱动入口活体确认，巡游第 1–3 页通过（GOP ALIVE + 帧缓冲 MATCH + 内存/配置表打印）；**第 4 页寄存器 dump 在 GICR rd1 @0x171A0000 首字读取处 halt**。
- **异常证据**（用户照片）：`Synchronous Exception at 0x00000000D1AC17D0`（= CaiHongDiag+0x27D0，dump 循环读指令）；X8=0x171A0000（rd1 帧基址）；ESR EC=0x25/ISS=0x10（同步外部异常，数据读）；调用栈 CaiHongDiag.pdb ×3（+0x27D0/+0x2854/+0x21BC）→ DxeCore 派发帧。rd0 三行已打印、rd1 段头已打印 → halt 点精确。
- **根因**：rd1 窗口是「stride 推断」候选（0x17180000+0x20000），非 DT/cmdline 逐字地址；16 帧 GICR 区（0x200000）中仅当前 CPU 帧 rd0 被前序阶段使能，其余帧 DXE 阶段不解码。
- **修复（迭代 3.5，`cb18749`，run#21 构建）**：窗口表删除 rd1 条目（注释保留含证据）。窗口表纪律首次明确：**只导出 DT/cmdline 逐字地址**。

## N. ITS 部分解码轮（2026-12-19，迭代 3.6）

- **run#21（50466623001，head `cb18749`，DEBUG .img）真机启动**（用户侧，6 张照片）：版本 banner `CaiHongDiag 2.2-stage1c-iter3.5` ✓；第 1 页 `GOP: ALIVE` + `framebuffer 0xD5100000 MATCH` ✓；第 2/3 页内存/配置全表打印 ✓；第 4 页 `GICD @0x17100000` 16 字读通 ✓、`GICR rd0 @0x17180000` 16 字读通 ✓（rd1 移除生效），随后 **`ITS @0x17140000` 仅打出 3 个字后 halt**。
- **异常证据**：已打印行 `0x17140000: 0x80000000 0x47000070 0x0003E731`（3/4 字）；**FAR=0x1714000C**（ITS 段第 4 字）；ESR 0x96000010（EC=0x25 数据 abort / ISS=0x10 同步外部异常）；PC 同一 dump 循环 0xD1AC17D0；X23=0x3E731（最后成功读值）；调用栈 CaiHongDiag.pdb ×3 → DxeCore。
- **关键结论**：ITS @0x17140000 是 **DT 逐字地址**（§E iomem `17140000 its`），但真机只解码前 12 字节（0x17140000..0x1714000B），+0xC 起同步外部异常。且 0x47000070 同时出现在 GICD+4/GICR rd0+4/ITS+4——疑似厂商自定义 periph-id 别名，非标准 GICv3 ITS 寄存器面。**dt-live ≠ DXE 阶段可解码**。
- **修复（迭代 3.6，`62a8417`，run#22 `50468583659` DEBUG 构建中）**：窗口表纪律收紧为**双证窗口**（DT/cmdline 逐字基址 **且** DXE 活体解码已验证）。第 4 页仅保留 GICD/GICR rd0（run#21 双证齐）；ITS/SMMU×2（apps TCU）/kgsl/ubwcp/TLMM/PCIe ctrl×3 全部注释移出默认巡游（表内留 `iter3.6-deferred` 哨兵行，屏显 deferred 标记）；第 5 页 PCIe ECAM 枚举暂缓（Android /proc/iomem 证据不外推到 UEFI 阶段）；第 6 页外设段整段暂缓。`PcieEnumerate` 包 `#if 0` 保留待恢复。DIAG_VERSION → 2.3。
- **下一预期**：run#22 DEBUG .img 真机启动应走完 8 页巡游（GOP/内存表/配置表/已验证寄存器/暂缓标记×2/摘要 + CHDD·CHLG 导出/END），闭合 CHDD/CHLG 导出验证；寄存器窗口按「一批一验证」节奏在后续迭代分批加回。

## O. 巡游全闭合轮 + Bds 末期 halt（2026-12-19，迭代 3.7）

- **run#22（50468583659，head `62a8417`，DEBUG .img，sha256 与 CI 产物一致）真机自举**：巡游 **8 页全部走完，无 ASSERT、无异常**——
  - banner `CaiHongDiag 2.3-stage1c-iter3.6` ✓；第 1 页 `GOP: ALIVE` + `framebuffer 0xD5100000 MATCH` ✓
  - 第 2/3 页内存表/配置表全打印 ✓
  - 第 4 页 GICD 16 字 + GICR rd0 16 字读通 ✓ + `ITS/SMMU/TLMM/PCIe DEFERRED` 哨兵 ✓（双证纪律生效）
  - 第 5/6 页 ECAM/外设 deferred 标记 ✓
  - 第 7 页 `summary also written to UEFI_Log @0x81CE4000 (magic CHLG)` ✓
  - 第 8 页 END + 导出位置：**`full raw dump: Display_Reserved + 0x1C00000 = 0xD6D00000 (magic CHDD, 0x000008A6 bytes)`** + CHLG @0x81CE4000 + `this driver is read-only; no register was written.` ✓
  - **stage1C 诊断固件证据目标达成：巡游 + CHDD/CHLG 双导出全闭合。**
- **巡游后 halt（Bds 阶段，run#22 新证据）**：DXE 派发继续 → `BdslIxe.efi` 加载 → `PrepareRfsProtection: Failed to Locate SCM Protocol! Status = Not Found`（RfsProtectionLib 构造器，QcomPkg/Library/RfsProtectionLib；LocateProtocol 失败仅打印后返回 SUCCESS，**非致命**）→ `dpDynamic...` 加载 → **`ASSERT_EFI_ERROR (Status = Not Found)` / `ASSERT [dpDynamicCommand] AutoGen.c(380)` / `Status: 0x0000000E`** 死循环。
- **dp 根因类**（源审计 @ microsoft/mu_basecore `cfb93724a06f`）：DpDynamicCommand 为 DEPEX=TRUE 的 DXE_DRIVER，`DpCommandInitialize` 在 `InstallProtocolInterface(gEfiShellDynamicCommandProtocolGuid)` 后 `ASSERT_EFI_ERROR`；镜像内构造路径存在缺协议依赖（Not Found 0xE）。**v1 无输入通道**（USB 主机栈未初始化、Shell 不可达），`dp` 命令零诊断价值，却 halt Bds 链——与 RamManagerDxe 同类的「依赖未满足」排除法。
- **修复（迭代 3.7，`f524954`，run#23 `50471012950` DEBUG 构建成功）**：DXE.inc 注释排除 DpDynamicCommand（本地 .inc，无需子模块补丁）。run#23 静态校验：.img sha256 与 CI 产物一致、`ANDROID!` v4 头、gzip@4096 解压 4194416B（4MiB FD+112B BootShim）；构建日志 GenFfs 直方图 **DRIVER×35（run#22 为 36，dp 打包行 0）**/APPLICATION×6/DXE_CORE×1/SECURITY_CORE×1；DpDynamicCommand 仅编译不打包；RamManagerDxe 仍缺席；CaiHongDiag GenFfs DRIVER 行在。
- **静态审计（run#23 下一预期）**：dp 之后的派发尾 = BootGraphicsResourceTableDxe + SetupBrowserDxe（均标准 MdeModulePkg，无厂商协议消费）；Bds 侧 PlatformBootManager.c（QcomPkg）全 benign（BeforeConsole/AfterConsole/UnableToBoot 均 no-op 或 DummyNotify 事件；Rfs 警告非致命）；UsbBus/UsbKb/UsbMassStorage 三个 USB 驱动 depex 不满足（无 Xhci 主机栈）天然惰性。**预期：派发链走通 → Bds → 无启动项 → BootManagerMenuApp 或复位落 fastboot，无 ASSERT。**
- **后续窗口加回批次（待设备恢复，双证纪律）**：批 1 = ECAM 枚举（bus0 RC 桥 17CB:0113 活体核对）；批 2 = ITS（先 12 字探测再定窗口）；批 3 = SMMU×2/kgsl/ubwcp；批 4 = TLMM/PCIe ctrl；批 5 = 外设段（MDSS/DSI 优先）。每批一次重启验证。

## P. 交叉比对自查（2026-12-19，对标 Windows-on-ARM 适配仓库）

对照 Mu-Silicium vayu（同 pin 黄金对照）、giulia（SM8650 同 SoC WoA 进行时）、rm9（同 SoC 全工作）、Renegade/edk2-msm、SunUEFI（SM8750）后的自查结论（全文 `docs/stage1c-cross-repo-audit.md`）：
- **1C 诊断组成无问题**：FD 组成（run#23 GenFfs 地面真值 43 文件）= 工作平台开源子集的严格子集 + 诊断独有增量；RamManagerDxe/dp 排除经对照验证正确。
- **新缺口量化**：RTC（`RealTimeClockRuntimeDxe` 缺，廉价开源补项）、CapsuleRuntimeDxe（次要）、ACPI 嵌入接线（两头预置缺中间件 AcpiTables.inf；giulia 坑表：MADT GICC UID/flags、FADT HW_REDUCED/PSCI、ITS 条目、ECAM 基址 0x60100000 vs 活体 0x60300000）、变量存储后端（SunUEFI persist 文件方案参照）。
- **GICR stride 修正**：giulia 硬件表 stride 0x40000 × 8 CPU = 0x200000 = 活体区域大小 → rd1 正确候选 **0x171C0000**（iter3.5 删除的 0x171A0000 推断确认错误；仍须活体验证后加回）。
- **触摸 IC 实证**（策展 DT）：Goodix Berlin（`qupv3_1_geni_se@ac0000/spi@a90000/goodix-berlin@0`）；面板 CSOT NT36532 2120×3000 与 SimpleFb PCD 自洽。
- **三堵跨项目同墙**：UEFI USB Host、内部存储（UFS 厂商二进制）、开源 Goodix 触摸驱动缺失 → 参照解：SunUEFI 合体 BOOT 链 / giulia MuChain 清单 / Renegade 开源 Synaptics（不可直接移植）。
- **安全警告**（giulia 实证）：无电源/热管理的 Windows 运行会毁坏硬件（电池鼓包），bring-up 全程须有人值守。

## Q. 迭代 3.8（交叉比对审计批 0 + 活体候选恢复，2026-12-19，run#24 构建中）

- **组成变更**（纯开源、零厂商依赖、vayu 同 pin 范式一致；库类/[Components] 链 SiliciumPkg.dsc.inc L328/L335/L419/L432 已声明映射，板级 DSC 无需改动）：
  - DXE.inc + `EmbeddedPkg/RealTimeClockRuntimeDxe`（RealTimeClockLib 链上映射 SiliciumNullPkg Null 实现——EFI_TIME 读时间能力以 Null 库为限；Windows bring-up 需要 RTC arch 协议成员）
  - DXE.inc + `MdeModulePkg/Universal/CapsuleRuntimeDxe`（CapsuleLib=DxeCapsuleLibNull）
  - FvSimpleFileSystemDxe 核实**不在 Mu_Basecore 裁剪树**（raw 404 + Mu-Silicium 代码搜索为空；Renegade 全量 EDK2 才有），剔除。
- **巡游实验项**（真机下一轮验证；基线 = run#23 .img 已交付，iter3.8 为实验构建）：
  - GICR rd1 @**0x171C0000** 活体候选（giulia 同 SoC 硬件表 stride `0x40000` × 8 CPU = `0x200000` = 活体区域大小；iter3.5 删除的 `0x171A0000` 为 stride 0x20000 误推断，run#20 halt 实证）。预期：rd1 四行打印 + 巡游继续 = 候选验证通过；若 halt 于 rd1 首字 = 候选证伪（下一轮移除）。
  - ECAM 枚举恢复为活体实验（基址 `0x60300000` 内核 /proc/iomem 活体验证；DXE 解码未验证）。预期：bus0 打印 RC 桥 17CB:0113、bus1 打印 combo 17CB:1107；若 halt = ECAM DXE 阶段不解码（同 §N ITS 教训）。
- **静态预期**：GenFfs 直方图 DRIVER 35→37；RamManagerDxe/dp 仍缺席；巡游 banner `2.4-stage1c-iter3.8`。

## R. 设备无关阶段准备（2026-12-19，iter3.9 + stage2-prep）

用户授权真机暂缓期间的设备无关准备；全文 `docs/stage2-prep.md`。要点：
- **同设备参照**：`conasg/pad2-os`（caihong/OPD2403/SM8650P，OnePlus Pad 2；100% 开源零 blob）——开源 UFS 4.0 链（Pad2UfsHc 平台适配器 + 标准 UfsPassThruDxe/ScsiBus/ScsiDisk，地址与我 evidence/74 全吻合）、SPMI observer 只读按键（地址表+极性设备实测）、ESP 文件式启动项存储、Android 原生回跳、RAM 容器 0xA8000000-0xB8000000；其 toml FD 布局/v4 头/RAM-boot 纪律与我方一致（独立印证）。
- **iter3.9（`997ef9a`/`30282f8`/`d2cf540`；run#26 因 3b 裸 FreePool 未声明构建失败→`gBS->FreePool` 修复，run#27 误派旧 head 已取消，**run#28 构建成功**）**：ACPI 批 1 预 staged——`caihongPkg/AcpiTables/`（AcpiTables.inf + 5 骨架 AML，CI iasl 编译、签名校验通过）+ FDF/DSC 注释接线 + CaiHongDiag 3b 页 ACPI 表协议自检验证器（只读）。构建地面真值：GenFfs 45 文件 = 37 DRIVER（CaiHongDiag GUID 097A288F 在列）+ 6 APP + SEC + DXE_CORE；RamManagerDxe/DpDynamicCommand 仅编译不打包（GenFfs=0，FD 组成与 run#25 一致）；.img 688128B = boot v4 头 + gzip 压缩 FD（sha256 `a84a695364cca55b88e99094f008c5d48ff679c3d2fde1c94107d92dbedd9643`，与 CI sha256 文件一致）；.fd 4194304B（sha256 `66740c8316e888fcbc0eb2dfd811c359933c6d6df81d21471eb75b9fb3ef5d0d`）；3b 页预期 ABSENT（§3.4 门控未解除）。
- **审计更正**：F6 变量存储（emu PCD 链式生效但无 NV FVB 提供方→读 NOT_FOUND/写失败；pad2-os 同形态，参考解=Pad2BootStore 文件式/SunUEFI persist 文件）；F7 存储（开源 UFS 全链 port-ready，墙降级为适配器移植+license 裁决）；F8 触摸更正（主触摸=NT36532 in-cell 活体已证；Goodix GT9916S DT disabled+trusted-touch pVM）。
- **USB Host 候选地址链闭合**：DWC3 0x0A600000（本机 DT ✓）+ 内核 `QSCRATCH_REG_OFFSET=0xF8800` → QSCRATCH 0x0A6F8800 / HS_PHY_CTRL 0x0A6F8810 = shawude sm8750 值（同 IP 布局）。

## S. pad2-os UEFI 树逐行比对 + iter3.10（2026-12-19，同设备深对照）

用户要求参照 pad2-os 的 UEFI 查错。克隆其 `uefi/mu`（BSD）+ `uefi/src`（GPL）覆盖层（仓库无根 LICENSE，按文件头 SPDX）逐项比对：
- **1C 组成无错误确认**。其 DXE.inc = 核心 13 件套 + RTC/Capsule + Console + SimpleFb + SMBIOS（Pad2SmBiosTableLib）+ RamManagerDxe（FdtRamManagerLib）+ UFS/SCSI/DiskIo/Partition/Fat + Bds；无 Shell/dp/USB 主机/IORT/ACPI——与我方排除项一一互证。
- **MemoryMapLib 逐行 diff**：HYP 我方 0xE00000 = 本机 DT（evidence/25 reg=80000000/e00000）= giulia 同 SoC 表——**三重证实**；pad2-os 误作 0x1200000（大 4MB 且与 DT `cpusys_vm_region@80e00000` 重叠，其表对本机有错）。我方表缺 9 个 DT 固定地址 carved 区（cpusys_vm 4M@0x80E00000、adsp_mhi 2M@0x81F00000、global_sync 1M@0x82600000、tz_stat 1M@0x82700000、qdss 32M@0x82800000、mpss_dsm 73M@0x86B00000、mpss_dsm_2 8M@0x8B400000，全 no-map 零重叠；高 DDR ramoops 0x240000/mem_dump 0x1800000 为 size dt-live + 地址内核放置 dt-candidate）→ **iter3.10 已补齐**。
- **RamManagerDxe 谜团解开**：他们纳入它 + 自研开源 FdtRamManagerLib（BSD；GetUsableMemoryRanges 从 ABL FDT 发现 RAM，替代厂商 RamManagerLib 的 RamPartition 协议消费）。源码验证优雅降级：无 handoff HOB → EFI_NOT_FOUND → ManageRam cleanup 返回（RamManager.c L198-230：释放缓冲、无内存图副作用、DXE 派发继续）→ **iter3.10 重纳入 RamManagerDxe + 移植 FdtRamManagerLib**（handoff GUID 0x639ed802 保持一致，阶段 2 Sec FDT 保存对接后自动激活）；1C 行为与 iter3.4 排除时一致。
- **UFS 重要更正**：其树内**无 UFS HC 平台适配器模块**（gEdkiiUfsHcPlatformProtocol 无发布方）——DXE.inc 列的 UfsPassThruDxe/ScsiBus/ScsiDisk 实际 **inert**；pad2-os 实证工作的存储路径 = 菜单驱动内 raw MMIO 探针（Pad2StorageProbe，GPL；寄存器图 Pad2UfsHc.h）。我方批 2 策略调整为**自写 BSD HC 适配器**激活上游栈（地址事实引用 Pad2UfsHc.h）+ 可选 GPL 探针参照。
- **Sec 源码确认**：Pad2PreserveAblFdt（0xD00DFEED 校验 + 容器 CopyMem + 容量/对齐守卫）+ handoff HOB + Pad2Mark/Trace；giulia 补丁亦示「publish bootloader-provided device tree」——FDT 保存为同设备/同 SoC 双工程共识。
- **basecore 补丁清单**（basecore-menu.patch 16 文件 + mu-menu.patch 5 文件）：PrePiLib AllocateCodePages、DxeMain/Dispatcher 全文件替换（注入 Pad2DxeTrace）、GraphicsConsole ×3 缩放（BSD）、BootManagerLib/BootManagerMenuApp 替换（Shelf 菜单，GPL）、UsbBus.h TPL_NOTIFY→TPL_CALLBACK、AuthVariableLib 运行时写拒绝（EfiAtRuntime→WRITE_PROTECTED）、定时器库追踪。stage-2 移植参照。
- **变量存储**：AuthVariableLib 补丁 + Pad2BootStore 文件式——与我方 F6 结论一致（无 NV FVB 提供方）。
- **iter3.10**（`6a92373`，**run#29 构建成功**）：MemoryMapLib 9 行 + RamManagerDxe 重纳入 + FdtRamManagerLib 移植 + DSC 库覆盖 + APRIORI 排序 + FDF 打包。构建地面真值：GenFfs 46 = 38 DRIVER（含 RamManagerDxe GUID F4C010C0）+ 6 APP + SEC + DXE_CORE；FdtRamManagerLib 编译链接 ✓；dp 仍未打包（GenFfs=0）；无编译错误。.img 692224B = boot v4 头 + gzip FD（sha256 见交付记录）；.fd 4194304B。**真机预期**：1C 行为与 run#28 一致（RamManagerDxe 优雅 NOT_FOUND 无副作用）；诊断页内存表自检自动反映新增 9 行。

## T. 真机轮 3（2026-12-19，run#29 `6a92373` iter3.10 → halt → iter3.11 修复）

用户真机刷入 6a92373（fastboot boot，DEBUG 构建）。两屏抓拍（FrameBufferSerialPortLib 面板通道日志）：
- **屏 1（早段，通过）**：横幅 `Project Siliconium for caihong-woa caihong diagnostic` + DxeCore 加载 + 内存图 dump——**iter3.10 新增 9 行 carved 区通过 PEI 内存表校验**（DxeCore 内存图正常枚举：Sched_Heap 0xA76D9000-0xA7AD8FFF、FV_Region 0xA7AD9000-0xA7EDFFFF 等可见）✓；`Successfully Enabled UFS Cache Coherency` = IortDtDxe 上游既有行为（iter2 起在 FD，非本次变化）。
- **屏 2（派发段，halt）**：驱动加载至 `RamManagerDxe.efi` → `FdtRamManagerLib: missing handoff HOB`（我方移植版优雅路径按设计打印）→ **`ASSERT [DxeCore] Pool.c(730): Head->Signature == POOL_HEAD_SIGNATURE`** halt。**诊断巡游未开始**（用户所述「卡在第二页」= 第二张抓拍屏，非巡游第 2 页）。
- **根因（源码级）**：上游 `RamManager.c ManageRam` 的 `EFI_MEMORY_RANGE *MemoryRange;` 为**未初始化局部**；`GetUsableMemoryRanges` 失败路径（无 handoff HOB → EFI_NOT_FOUND）不写 Out 参数 → cleanup `if (MemoryRange != NULL) FreePool (MemoryRange)` 对**垃圾指针** FreePool → DxeCore Pool.c(730) ASSERT。pad2-os 同源码不暴露此路径（其 Sec 恒提供 handoff HOB，GetUsableMemoryRanges 恒成功）——**1C 无 Sec FDT 保存形态独有的边界**。
- **修复（iter3.11 `0c807ff`，run#30）**：我方移植版 `GetUsableMemoryRanges` 入口处 `*Range=NULL; *RangeCount=0;`（EDK2 Out 参数 hygiene，覆盖全部失败路径）→ RamManagerDxe cleanup 跳过 FreePool → 优雅返回。预期：巡游正常开始，RamManagerDxe 静默 NOT_FOUND。**run#30 构建成功**（`0c807ff`；GenFfs 46=38 DRIVER+6 APP+SEC+DXE_CORE 同 iter3.10 形态；img 692224B v4+gzip，sha256 `0b4b2c8df8ed1b26d79022b91412c7da59cdcd3b02bb8731913e1dc885b2207c`；fd 4194304B，sha256 `03e87057fb04b0e677b7af7cd38180bd99a05cf1edf6eadbbefebdaa8a5f6a67`）。**待真机验证点**：巡游不回归；页 2 内存表 9 新行；RamManagerDxe 静默 NOT_FOUND（面板日志 `FdtRamManagerLib: missing handoff HOB` 后无 ASSERT）；页 3b ABSENT；iter3.8 起未执行到的 rd1/ECAM 候选窗口。
- **iter3.10 真机副产出**：MemoryMapLib 9 新行 PEI 校验通过（屏 1 内存图实证）；GICR rd1 候选/ECAM 实验本次未执行到（halt 在其前）——run#30 后待续验。

## U. 真机轮 4（2026-12-19，run#30 `0c807ff` iter3.11：ECAM halt → iter3.12 门控）

用户刷入 0c807ff（run#30 产物），7 屏抓拍：
- **iter3.11 修复活体确认** ✓：`RamManagerDxe` 加载 → `FdtRamManagerLib: missing handoff HOB` → `Error: Image at 000D1C01000 start failed: Not Found` → **派发继续**（DevicePathDxe/HiiDatabase/EmbeddedMonotonicCounter/... 依次加载）——Pool.c(730) ASSERT 消失，优雅降级路径与设计一致。
- **巡游启动并推进**（iter3.7 排除 dp 后首次）：`== CaiHongDiag 2.5-stage1c-iter3.11 (Mu-Silicium 3aa95a7) ==`
  - [1] GOP ALIVE；mode 3000×2120 stride 0xBB8；framebuffer 0xD5100000/0x01842F00 == Display_Reserved **MATCH**（splash 复用）。
  - [2] 内存表全量活体打印——**iter3.10 新增行全部在场**（Cpusys_Vm/Adsp_Mhi/Global_Sync/TZ_Stat/QDSS 等 hob=1；Ramoops/MemDump 为 >4GB 地址经 32 位格式化器截断打印，行名消歧）。
  - [3] 配置表全量；EnableMultiCoreFvDecompression=0 活体。
  - [3b] `ACPI table protocol: ABSENT (batch-1 embedding pre-staged, content gated)` ✓ 验证器按设计工作（活体闭合）。
  - [4] GICD/GICR rd0 导出正常；**GICR rd1 @0x171C0000 候选活体验证通过**（0x171C0000/04/10/14 全解码，word1=0x47000070 与 rd0 IIDR 同值）——候选转正。
  - [5] **ECAM 活体实验 halt**：bus0 dev0 fn0 +0x0/+0x4 读出非 FF（部分解码，预期 RC 桥 17CB:0113），`Rd32(Addr+0x08)` 同步外部异常——`Synchronous Exception at CaiHongDiag+0x2A0C`，X8=X22=**0x60300008**（ECAM 基址+0x8）。与 ITS（run#21）同类：DT/内核活体基址 ≠ DXE 可解码窗口（部分解码）。
  - SmBiosTableDxe 厂商协议缺席噪音（Clock/DDRInfo/ChipInfo Not Found、PlatformUpdateSMBios* Not Ready）——既有良性。
  - RTC：`InitializeRealTimeClock: using default timezone/daylight settings` → RealTimeClockRuntimeDxe 活体运行 ✓（Null 库语义限制不变）。
  - CHDD/CHLG 导出未达（halt 在巡游中段）。
- **iter3.12**：ECAM 实验按双证纪律移出默认巡游（实验门控；枚举函数移除——git 历史 `379610d` 可回取，阶段 2 PCIe bring-up 复用）；rd1 转正；版本 2.5-stage1c-iter3.12。**run#31 构建失败**（-Werror 下未用静态函数 PcieEnumerate 不可编译——「门控即删除」的教训），函数删除后 **run#32 构建成功**（`d311451`；GenFfs 46=38 DRIVER+6 APP+SEC+DXE_CORE 同 iter3.10 形态；img 692224B v4+gzip，sha256 `cf6af7b817a5289e38378ed0ec5a0d82a78cc5f0d2604fee85c1b808e47b1e72`；fd 4194304B，sha256 `fdf3eca47416d5b48e6004fb452d685deac5303126a66aee657aefa3d9d84d08`）。预期：巡游走完全部 8 页 → CHDD/CHLG 导出 → Bds（dp 排除）→ V-BDS-1 可测。
- **阶段 2 bring-up 新增调查项**：PCIe ECAM 的 DXE 阶段 MMIO/XPU 部分解码机制（与 ITS/SMMU 同批调查）；SPMI/USB 等外设段仍 deferred。

## V. 真机轮 5（2026-12-19，run#32 `d311451` iter3.12）—— 巡游闭合 + Bds 干净终态

用户刷入 d311451，10 屏抓拍（build stamp 13:49:06）：
- **巡游 [1]–[8] 全部走完**（iter3.7 dp 排除后首次完整闭合）：`== CaiHongDiag 2.5-stage1c-iter3.12 (Mu-Silicium 3aa95a7) ==` → [1] GOP ALIVE + framebuffer MATCH → [2] 内存表全量（iter3.10 9 新行全部 hob=1 在场）→ [3] 配置表全量 → [3b] `ACPI table protocol: ABSENT` 按设计 → [4] GICD/GICR rd0 + **rd1 @0x171C0000 (live-verified) 再次活体解码**（0x171C0000: 0x4/0x47000070/0x101/0x100）→ [5] **ECAM DEFERRED 标记页（不再 halt——iter3.12 门控实证）** → [6] 外设 DEFERRED → [7] `summary also written to UEFI_Log @0x81CE4000 (magic CHLG)` → [8] END：`full raw dump: Display_Reserved + 0x1C00000 = 0xD6D00000 一带 (magic CHDD, 字节数照片 OCR 不确)` + `this driver is read-only; no register was written.`
- **派发段复证**：RamManagerDxe → `FdtRamManagerLib: missing handoff HOB` → `start failed: Not Found` → **派发继续**（优雅降级稳定复现）；RTC `InitializeRealTimeClock: using default timezone/daylight settings` 活体。
- **Bds 段**：`[Bds] Booting USB Storage` + MsBootPolicy.efi → `Unable to locate any 964E5B22-… handles - code=Not Found` + `USB boot desired, but no USB devices found on first attempt`（无 USB 主机初始化——v1 预期）；SetupKeypad `Failed to Locate STI Device Path`（无输入通道——v1 预期）；BootGraphicsResourceTableDxe `start failed: Not Found`（AcpiTable 协议 ABSENT——3b 门控的必然镜像）；终态屏 **`Failed to Find an Operating System!`** = v1 设计终端（无 OS/无输入/无存储），**全程无 ASSERT、无 halt**。
- **闭合判定**：V-UEFI-10（巡游+导出宣布）live-closed ✓；V-BDS-1（Bds 链无 ASSERT 干净运行至设计终态）live-closed ✓；V-UEFI-5 rd1 部分 → rd1 活体闭合；V-PCIE-1 ECAM 部分解码故障 → 门控生效不 halt。**1C 诊断固件功能完整闭合**（v1 范围）。
- 良性 Not Found 链（BGRT/SetupKeypad/MsBootPolicy/RamManager）全部可解释、无一 ASSERT——与静态审计（Extra 链惰性、USB 三驱动 depex 惰性）一致。

## W. 批 2 设备无关落地（2026-12-19，iter3.13，run#33 构建中）

pad2-os UEFI 深比对（证据 §S）后的批 2 三件套（全部 BSD 新写/移植，GPL 仅作事实引用）：
- **CaiHongUfsHc 适配器**（`Drivers/CaiHongUfsHc/`，新模块）：发布 EDKII_UFS_HOST_CONTROLLER_PROTOCOL（8 函数）+ EDKII_UFS_HC_PLATFORM_PROTOCOL（SkipHceReenable/SkipLinkStartup=TRUE 保留 ABL 链路；PreLinkStartup 清 UTRLRSR/UTMRLRSR + Hibern8 条件退出）+ 控制器设备路径；入口序列 = GDSC 导通检查 → AHB CBCR HW_CTL 解除（仅 halted 时写）→ HCE/HCS 就绪检查 → apps_smmu SMR bypass（SID 0x60，最高空闲 slot，S2CR 直写优先 + Qualcomm bypass_quirk CB 回退，Display MDSS SMR 不动）→ EBS quiesce 事件（doorbell 排空/list stop/IE=0/IS 清/SMR 恢复/**禁 CBAR 写**——HYP trap）→ UFS 4.0 唤醒（NOP→bCurrentPowerMode 查询→WLUN 0xD0 SSU PC=Active→复核 0x11）→ InstallMultipleProtocolInterfaces + ConnectController。与 pad2 适配器差异：不实现 doorbell 写守卫（bring-up 需 UFS 写；后续按其白名单模式加回）。
- **CaiHongSpmiKeys 按键驱动**（`Drivers/CaiHongSpmiKeys/`，新模块）：SPMI arb v2 observer 只读 EXT_READL（ARB_CORE 0x0C400000/ARB_CFG 0x0C42D000/ARB_OBS 0x0C440000；APID 搜索 PPID 0x013/0x18D + owner==0；命令字 (1<<27)|((addr&0xFF)<<4)；状态 +8/数据 +0x18；超时 ~1s）；100ms 采样上升沿入队；电源→0x0D、RESIN→SCAN_UP、GPIO6 低有效→SCAN_DOWN；SimpleTextIn + 虚拟设备路径。**首读即探针**（ARB version/owner 可访问性）——SPMI XPU 类 fault 则驱动惰性返回（shawude S3910 前例纪律），不影响巡游。
- **板级 Sec**（`Sec/`，上游基座 + 增量）：ModuleEntryPoint.S 捕获 ABL 交接 x0(FDT)/x1(load base)/x2(span)；Sec.c 保存 FDT（0xD00DFEED 校验 + 尺寸/对齐守卫，Kernel 保留区 0xA8000000 落地、1MB 容量）+ handoff HOB（GUID 0x639ed802——FdtRamManagerLib 对接，RamManagerDxe 自动激活）；其余 AArch64 文件上游原样。
- **MemoryMapLib**：+3 行 SPMI 仲裁器 MMIO（SPMI_ARB_CORE/CFG/OBS，dt-live）。
- **接线**：DXE.inc（适配器→UfsPassThru→ScsiBus→ScsiDisk→Keys，Bds 前）、APRIORI（存储栈派发优先，pad2 同序）、DSC [Components] 5 模块显式声明（链不编译它们）+ **UefiScsiLib|MdePkg/Library/UefiScsiLib** 映射、FDF Sec 替换为板级 Sec。
- **UefiScsiLib 裁决记录**：ScsiBus/ScsiDisk 消费 UefiScsiLib 类；实现位于 **MdePkg/Library/UefiScsiLib**（mu_basecore 保留 ✓，edk2 上游同源 BSD）——初查 MdeModulePkg 路径 404 为子树错误；staged 的覆盖层移植副本已删除（无影子头文件风险）。
- **寄存器映射裁决**：edk2 IndustryStandard/UfsHci.h 偏移（IS 0x20/IE 0x24/HCS 0x30/HCE 0x34/UTRLBA 0x50/UTRLBAU 0x54/UTRLDBR 0x58/UTRLRSR 0x60/UTMLDBR 0x78/UTMRLRSR 0x80）与 pad2 映射**逐字一致**——上游 UfsPassThruDxe 无需偏移翻译层，pad2 栈 inert 纯因其无适配器。
- **构建裁决记录**：run#33 失败——GenFds `error 0011: Modules have same BaseName and FILE_GUID`（板级 Sec 与组件链编译的上游 SiliciumPkg/Sec 同名同 GUID 不允许共存）；修复：板级 Sec 重命名 **CaiHongSec** + 新 FILE_GUID `6F1A4B32-9C5E-4D7A-8B3C-2E9D5A1F4C73`（上游 GUID 故意不复用；上游 Sec 仍编译不打包）。run#34 失败——keys inf [Protocols] 令牌误用 `gEfiSimpleTextInputProtocolGuid`（EDK2 令牌实为 `gEfiSimpleTextInProtocolGuid`，DEC 实证 MdePkg.dec L1594；C 头 extern 变量亦同名，.c 安装处同步修正——协议类型名 EFI_SIMPLE_TEXT_INPUT_PROTOCOL 与 GUID 令牌/变量名不同名的经典不一致）。run#35 失败——板级 Sec.c `SecMain` 为 VOID 函数却 `return Status;`（Mu SecMain 约定，-Wreturn-type；已改 `return;`）。同轮深度审计：mu_basecore 构建 pin（Mu-Silicium@3aa95a72 的 Mu_Basecore 子模块 cfb93724）的 SimpleTextIn.h 为 UEFI 2.0 最小版（**无 EFI_KEY_DATA/KeyToggleState**——属 SimpleTextInEx 域），keys 队列降级 `EFI_INPUT_KEY` + 每次推送前 ZeroMem（原实现三次推送共用一次清零，音量键事件会残留电源键 UnicodeChar=0x000D）+ `WaitForKey` 运行时接线；双虚拟设备路径 GUID 注释诚实化（原"厂商 GUID"系杜撰，改项目自生成本地标识）；**存储链 pin 级全验证**：UfsPassThruDxe/ScsiBusDxe/ScsiDiskDxe 模块存在、UfsPassThru.h 模块本地自包含（47KB，`"UfsPassThru.h"` 引用）、全部 [Protocols] 令牌（ScsiIo/ExtScsiPassThru/UfsDeviceConfig/BlockIo/DiskInfo）由 MdePkg.dec @pin 声明、UefiScsiLib @pin 存在。run#37 失败——CaiHongSpmiKeys.c `ChKeysStop` 静态函数无调用方（UEFI_DRIVER 无 unload 绑定，定时器/等待事件随驱动终身无需关闭；-Werror,-Wunused-function 同 run#31 类裁决）——函数删除并留裁决注记。**run#38 构建闭合**：GenFfs 51 = 43 DRIVER + 6 APP + SECURITY_CORE(CaiHongSec 6F1A4B32) + DXE_CORE；批 2 模块全构建全打包（UfsPassThru E7F1DFF9 / ScsiBus 0167CCC4 / ScsiDisk 0A66E322 / 适配器 3E2F1C84 / keys 9A4B2E61 / RamManager F4C010C0；上游 Sec 9AFFB503 不打包；dp 编译但按 iter3.7 裁决不入 FV）；img 712704B（v4+gzip）sha256 aec72b9c1cf60ea5d82b296b75fe3f6973b99e0e9677221f2f76c4d5569a9f7e，fd 4194304B。**待真机**：派发段无新 ASSERT → `CaiHongUfsHc: start %r` 日志 → UfsPassThru→ScsiBus→ScsiDisk 绑定链 → FAT/ESP 可见性 → SPMI 探针（`CaiHongSpmiKeys: PON APID=%u GPIO6 APID=%u`）→ Sec FDT 保存日志（`CaiHongSec: ABL FDT preserved`）。run#38 真机（用户刷入 38844f5）**Sec 阶段停住**：`Decompress GetInfo Failed - Invalid Parameter` + `Failed to Decompress FV! Not Found`（DXE 未加载）。裁决链：FD 字节级验证 guided section 合法（EE4E5898/dataOff 0x18/attr 1/LZMA alone 头 props 0x5d dict 16MB uncSize 0x3b8008→0x3e2008 合理增长）→ Sec.inf/Sec.c 与上游 diff 干净 → 板级 Sec TE 较上游小整 0x2000（8KB）→ **BUILD_REPORT 库列表 diff 坐实根因**：链上 `SiliciumPkg.dsc.inc` [Components] 对 `SiliciumPkg/Sec/Sec.inf` 有 `NULL|MdeModulePkg/Library/LzmaCustomDecompressLib/...` **模块级强制链接**（inf 不列也链入，构造器注册 guided-section handler）；板级 Sec 换路径后键不匹配 → 强制链接丢失 → LzmaDecompressLibConstructor 不运行 → PrePiExtractGuidedSection handler 表空 → `ExtractGuidedSectionGetInfo` 查 EE4E5898 失败返 INVALID_PARAMETER（PrePiExtractGuidedSectionLib.c L151-152）。修复：板级 DSC 为 `caihongPkg/Sec/Sec.inf` 复制同形键控块。**run#39（`5a6d5c7`）静态验证全绿**：GenFfs 51=43 DRIVER+6 APP+SEC+DXE_CORE、errors=0；BUILD_REPORT CaiHongSec 段含 `MdeModulePkg/Library/LzmaCustomDecompressLib/LzmaCustomDecompressLib.inf` + `{NULL: C = LzmaDecompressLibConstructor Time = 449ms}`（强制链接恢复、构造器入链）；板级 Sec TE 0xdeac→**0xfeac**（与 d311451 上游 Sec TE 等大，8KB 差额闭合）；FD 打包 Sec GUID=6F1A4B32（上游 9AFFB503 仅链编译不打包）；img 720896B（ANDROID! v4+gzip）sha256 `e45f7151e3aecbcce86dcd18b22c54f25c5d6079deaa75e521b7fd71750af973`；fd 4194304B sha256 `4318ef4c8af7df4aa203090e0065e800cab98f7f986db825434cf0e901ec5f84`。**待真机**：巡游 [1]-[8] 不回归 → 存储链（`CaiHongUfsHc: start %r`→UfsPassThru→ScsiBus→ScsiDisk→FAT/ESP 可见性）→ SPMI 探针（`CaiHongSpmiKeys: PON APID=%u GPIO6 APID=%u`）→ RamManager 自动激活（内存表 hob=1）→ `CaiHongSec: ABL FDT preserved`。**run#39 真机轮（`5a6d5c7`，4 张照片）**：**LZMA 修复真机验证通过**——`Loading BaseCore(DxeCore) at 0x20E00000`、FV Hob/FFS Hob 建立（9E21FD93 ✓）、驱动批量派发（CpuDxe/IortDtDxe「Successfully Enabled UFS Cache Coherency」/GIC/Variable/Metronome/ResetSystem/SecurityStub/RamManager…）。两个新裁决：① **CaiHongUfsHc 同步异常 halt**：`Data abort: Translation fault, second level`，**FAR=0x000000000177004 = GCC_UFS_GDSC**（X0/X8=0x177004/0x177024 同证），ESR 0x96000006 EC=0x25 ISS=0x6，栈 [0] CaiHongUfsHc.pdb [1] DxeCore.pdb——**根因 = MemoryMapLib 缺 GCC/UFS AddDev 行 → MMU 未映射 → 适配器第一条时钟寄存器访问即翻译错误**（1C 巡游从未触碰 GCC，批 2 首触暴露；pad2-os 同设备表有 `GCC 0x00100000/0x200000` + `UFS 0x01D80000/0x40000` 行——移植时只取了 SPMI/SMMU 行，漏此两行）。随后 `ASSERT [ArmCpuDxe] CpuExceptionHandlerLib.c(438) ((BOOLEAN)(0==1))` = Mu 异常处理器设计内死停 ✓。② **RamManagerDxe `FdtRamManagerLib: invalid saved FDT` → `start failed: Compromised Data` → 派发继续（优雅降级 ✓）**——HOB 中 fdtDest=0 且无 preserved 日志 → **x0 在 Sec 入口非 FDT 魔数**；且 preserve 早于串口初始化，成功日志本就不可见（双重盲区）。**iter3.14 修复**：MemoryMapLib +GCC/+UFS（pad2-os 同设备实证值，dt-live 交叉）；SecMain 串口就绪后无条件打印 x0/x1/x2/saved 原始值。**run#40 构建闭合**（head `dbeb04c`）：GenFfs 51 = 43 DRIVER + 6 APP + SECURITY_CORE(CaiHongSec 6F1A4B32) + DXE_CORE；批 2 六 GUID 全在包（6F1A4B32/3E2F1C84/9A4B2E61/E7F1DFF9/0167CCC4/0A66E322）；error 0；img 720896B（v4+gzip）sha256 `bf20659a9afa0bbfff375bc16ad62eb4b634a7111ec8f02124d6cf09286432a6`、fd 4194304B sha256 `085132a498e9126c52f288c60cccc99e2a7d3e16a45e8e0e4229bf590412f9bf`。**待活体**：Sec 串口就绪后 x0/x1/x2 原始值打印（解 preserve 早于串口的盲区，裁决 FDT 寄存器实况）→ GCC/UFS AddDev 行修 0x177004 平移陷停 → `CaiHongUfsHc: start %r` → UfsPassThru→ScsiBus→ScsiDisk 绑定链 → SPMI 按键探针。
- **预期真机验证点**（设备恢复后）：派发段无新 ASSERT；`CaiHongUfsHc: start %r` 日志；UfsPassThru 绑定 → ExtScsiPassThru → ScsiDisk BlockIo → FAT ESP 挂载；按键采样（SPMI arb 探针）；**RamManagerDxe 经 handoff HOB 自动激活**（内存图页 [2] 将反映 FDT /memory 发现）；Sec 的 FDT 保存日志。bring-up 风险：UFS 链路/XPU、SMMU bypass slot 冲突、SPMI arb XPU——均按双证纪律（halt 即证据）处理。

## §X 活体轮 6（run#40 / dbeb04c，2026-12-20，6 照）

- **全程零 halt，首次走到 Bds 内部存储**：巡游 [1]-[8] 再次闭合（CHDD 0xD6D00000/0x9D4B、CHLG 0x81CE4000、GICR rd1 复核、3b ACPI ABSENT 如设计）；Bds `[Bds]Booting Internal Storage` + MsBootPolicy 加载。新增良性噪音全可解释：`PrepareEfusionProtection: SCM Not Found`（无厂商协议）、`SecurityLock::LockType: SOFTWARE_LOCK`（Mu SecurityLockDxe 设计行为）、`SetupKeypad: STI Not Found`（keys 启动失败所致，见下）。
- **`CaiHongUfsHc: start Not Found (handle 0x0)`**——ChUfsStart 唯一 NOT_FOUND 来源=第 8 步 ConnectController（其余失败点均 NOT_READY/UNSUPPORTED/TIMEOUT/DEVICE_ERROR），即**唤醒链活体全通**：GDSC BIT31 ✓、AHB ✓、HCE/HCS ✓、SMMU GR0 bypass（空闲 slot 搜索+S2CR 回读验证）✓、NOP OUT ✓、bCurrentPowerMode 查询 ✓、SSU WLUN 0xD0 ✓、复核 0x11 ✓、协议安装 ✓。根因：APRIORI 顺序适配器先于 UfsPassThruDxe 派发，ConnectController 必返 NOT_FOUND；旧实现 quiesce 拆除 SMMU/AHB 但协议留在句柄 → 后续绑定将拿拆毁态。**iter3.15 修复**：NOT_FOUND 良性化，控制器在线，绑定延至 CoreAllDriversConnected/Bds ConnectAll。
- **`CaiHongSpmiKeys: PON APID=533 GPIO6 APID=559` → `start Invalid Parameter`**——ARB_CORE version/count、PPID 映射、owner 判定全部活体通过（**SPMI 仲裁器 DXE 阶段可读、无 XPU fault**，shawude S3910 前例风险解除）；INVALID_PARAMETER 唯一来源=`CreateEvent(EVT_NOTIFY_WAIT, NotifyFunction=NULL)` 违反 UEFI 规范。**iter3.15 修复**：no-op 通知桩（真实唤醒由 ChKeysPush SignalEvent）。
- **板 Sec 活体全程**：LZMA 力链（5a6d5c7）生效、DecompressFirstFv 过；`FdtRamManagerLib: invalid saved FDT`→`Compromised Data` 优雅降级再实证（x0 仍非 FDT 魔数）；**x0/x1/x2 原始值打印在更早屏未拍到**——下轮需最早启动画面（若拍不到则改 HOB 携带+巡游页打印）。
- **更正**：内存表 `hob=` 列是 MemoryMapLib 表的**静态注记**（HobOption 字段），非运行时 HOB 证据——"1→2 观察"系误读（表注记随迭代变化的正常结果）；ConfigurationMap 页值复核（EnableUfsIOC=1、UfsSmmuConfigForOtherBootDev=1、NumCpus=8）；diag 版本串 `iter3.12` 未变属正常（iter3.13-3.15 未触碰 CaiHongDiag.c）。

## §Y 活体轮 7（run#41 / 5dfd2c6，2026-12-20，8 照）——存储链活体闭合（读路径）

- **`CaiHongUfsHc: start Success (handle 0x1B80690)`**——iter3.15 修复活体实证；随后 **UfsPassThru→ScsiBus→ScsiDisk→BlockIo→DiskIo→PartitionDxe 全链绑定 + `Installed Fat filesystem on …`×8**——BSD 开源链端到端读通（Windows 轨道最大门清除）。
- `UfsExecScsiCmds() fails with Target Failure` + `ScsiDisk: IsWriteProtected() fails, Status = Device Error`（周期重复）——设备侧拒绝 MODE SENSE 类命令（UFS 设备常见行为，pad2-os 同设备先例文档亦将 ScsiDisk 设计为 born read-only + 硬件门铃写守卫）；读不受影响；**写路径尚未活体测试**（Windows 安装期需要，留待分区后探针轮）。
- **`CaiHongSpmiKeys: PON APID=533 GPIO6 APID=559` 后无报错行**——通知桩修复活体实证，驱动干净启动进入 100ms 采样；`SetupKeypad STI Not Found` 仅时序（SetupKeypad 先于 keys 派发）。键事件物理响应待用户按键实测。
- **Sec 早期屏裁决（iter3.14 打印生效）**：`CaiHongSec: abl x0=0xB5840000 x1=0x70 x2=0x7FFFFFFFFFFFFF saved=0x0`——x0 在 DDR 内（活体映射常规内存）但魔数守卫拒绝；x1/x2 明显非 load base/span → **pad2-os 的 x0=FDT 约定对本机 ABL 不成立**（或存在结构偏移）。`NULL FDT address in Dxe` 为下游模块一致打印。**iter3.16**：Sec 以独立 HOB（项目本地 GUID 4d9b7e52）携带原始寄存器 + CaiHongDiag [2b] 页转储 x0 窗口 64B 并扫 64KB 找 0xD00DFEED 魔数——裁决 FDT 真实位置（run#42）。
- `[Bds]Booting HsTemp`×5（uefivarstore 残留引导项，良性）；`[Bds]Booting USB Storage` → `MsBootPolicy start failed: Not Found`（无 USB 主机，设计内）；终态 `Failed to Find an Operating System!` 如设计。
- 巡游 [1]-[8] 再闭合（GICR rd1/3b ABSENT/CHDD/CHLG 复核）；run#41 镜像内 diag 版本串仍 iter3.12 属正常（iter3.16 未构建）。

## §Z 活体轮 8（run#43 / 33e4047，2026-12-20，9 照）——[2b] 页上线，x0=FDT 约定终结

- **全程复验干净**：`CaiHongUfsHc: start Success (handle 0x1B80690)`（句柄值跨轮一致=分配确定性）、`Installed Fat filesystem`×8、`CaiHongSpmiKeys: PON APID=533 GPIO6 APID=559` 后无报错、巡游 [1]-[8] 闭合、终态 `Failed to Find an Operating System!` 如设计。新增行 `HOBLIST address in DXE = …`（上游 DxeCore 调试打印，良性）。
- **[2b] 页首次活体**：HOB 携带成功、寄存器打印到手——**x0=0xB5840000 跨轮稳定**（run#41/43 同值），**x1（0x70 vs 0x0B000070）与 x2（0x7FFFFFFFFFFFFF vs 0xFFFFFFFFFFFFFFFF）跨轮变化** → x1/x2 非 handoff 参数（残留寄存器值）；**pad2-os 的 x0=FDT/x1=base/x2=span 约定对本机 ABL 终结**（x0 处无魔数，Sec 守卫正确拒绝）。
- **守卫过严缺陷（本轮暴露）**：要求单描述符完整覆盖 x0+64KB——x0 恰落分配边界 → `x0 not in mapped RAM: dump skipped`，未取到任何字节。**iter3.17 修复**：改为取包含 x0 的描述符、窗口截断到描述符末尾、打印 desc type；新增 **XBL_DT 0x81C00000/0x100000 后备魔数扫描**（dt-live 区，真实 RAM 设备映射读安全）——run#44 裁决 FDT 是否在 XBL 原位。
- 内存表新行复核：PERIPH_SS/USB 行在列（既有注记）；`[3b] ABSENT`、GICR rd1、ConfigurationMap 值全复验一致。

## §AA 活体轮 9（run#44 / d8cac94，2026-12-20，6 照）——x0 假设终结 + 后备扫描违例 halt + **Android 侧活体 DTB 到手**

- **[2b] 首份数据（守卫修复生效）**：`x0=0xB584A000`（run#43 为 0xB5840000——**跨轮漂移 0xA000**）、`x1=0xA8080070`（亦漂移）、`desc type=0x0`（**EfiReservedMemoryType**）`win=0x17B6000`——x0 落在 ABL 保留堆内漂移，**x0=FDT 假设终结**（pad2 约定对本机 ABL 完全不成立）。
- **halt 裁决（违例在我）**：`Data abort: Synchronous external abort`，FAR=0x81C00000、ESR=0x96000010（EC=0x25 ISS=0x10）、PC=CaiHongDiag+0x28E8、X19=0x81C00000、X23=0xD00DFEED——iter3.17 后备扫描硬编码 0x81C00000，**实为 AOP 区**（表内 XBL_DT=0x81A00000/0x40000、AOP=0x81C00000/0xA0000，两行均标 uefi-gate）；表侧一直正确，diag 侧把地址抄错且扫了未活体验证的 uefi-gate 区——**双证纪律违例**。Mu 死停为设计内。iter3.18 删除后备扫描（墓碑注释留证）；副产品：**AOP 读=外部异常转正为活体证据**（AOP 行注释已回填）。
- **其余全绿**：`CaiHongUfsHc: start Success (handle 0x1D02098)`、UfsPassThru/ScsiBus 正常派发、`FdtRamManagerLib: invalid saved FDT→Compromised Data` 优雅降级、版本串 2.7-stage1c-iter3.17 ✓。
- **DT 输入源换道（决定性）**：设备 root 下 `cat /sys/firmware/fdt` → **1,131,738B、魔数 D0 0D FE ED 有效**、sha256 `b4cc451e0ec4cf20e5a3204518ac77faf6d4d7f38b23bb02e97bba08691eea9a`，存 PC `fdt-20261220\live.fdt`——Android 内核实际使用的合并后全量 DTB（fixups 齐全），**批 1 ACPI 内容原料就绪**。复盘注记：该 DTB 1.13MB > Sec 保存区容量 1MB（CH_FDT_CAPACITY）——即便当年 x0 是 FDT 也会被尺寸守卫拒绝；Sec 保存路径若日后启用需扩容量或换区。

## §AB 活体轮 10（run#45 / f50641f，2026-12-20，10 照）——iter3.18 回归闭合 + 分区后首启

- **[2b] 无 halt 确认**：`desc type=0x0 win=0x17B6000` + `no desc usable: x0 dump skipped` 后巡游继续——iter3.18 删除后备扫描修复活体生效；[1]-[8] 全闭合、`start Success (handle 0x1D02098)`、FAT 挂载、Bds 终态 `Failed to Find an Operating System!` 如设计。版本串 2.8-stage1c-iter3.18 ✓。
- x0=0xB584A000 与 run#44 同值（同充电会话内 ABL 堆稳定；跨冷启动漂移——不影响"非 FDT"结论）。
- **分区后首启**：GPT 重写（userdata 缩 + esp/msr/windows）后固件全链无回归（sda 前 13 分区未动，符合预期）。
- 批 1 原料同轮归档 `docs/fdt/`（5115 节点全量事实 + ABL DTB 头 size 字段互换 quirk——固件侧未来解析 DT 必守）。

## §AC 活体轮 11（run#46 / fab37fb，2026-12-20，10 照）——批 1 门控解除首验

- ✅ **`[3b] ACPI table protocol: PRESENT (batch-1 embedding path OK)` + handles=1**——AcpiTables.efi/AcpiTableDxe 打包加载全通（iter3.9 staged → iter3.19 启用的验证器首次翻转）。
- ❌ **`AcpiPlatform.efi start failed: Aborted`**——根因源码级锁定：mu_basecore `AcpiPlatform.c` L189-191 入口按 **`PcdAcpiTableStorageFile`** 的 GUID 在 FV 定位存储文件，未设置（默认 GUID 无匹配文件）→ EFI_ABORTED，**四表未安装**（3b 的 PRESENT 只证明协议存在——教训：验证器要查配置表而非协议）。链上 vayu/giulia 均无该 PCD 设置记录（giulia 走自研 AcpiTablesDxe 嵌入数据路线，非本路线）。
- **iter3.20 修复**：① DSC `PcdAcpiTableStorageFile = {C8,A2,E4,B7,…}`（= AcpiTables FILE_GUID packed 字节序；ACPITABLE Rule 产物 = FREEFORM+RAW|ASL 分节，Intel 样例入口按 GUID 找文件→逐 RAW 分节 InstallAcpiTable，AcpiTableDxe 自动分配 FACS、补丁 FADT.Dsdt/XDsdt 并重校验——源码逐行确认）；② 新增 **[3c] 页：XSDT/RSDT 配置表直查 + 条目数 + 逐条签名**（表安装地面真值）；③ 生成表头 off-by-one 修正（iasl 实证：OemId@10/TableId@16/OemRev@24/Creator@28/32，初版全 -1 且 checksum 早算被覆盖——重生成三表头字段全对、checksum 过）。
- 其余全回归：start Success (handle 0x1C15998)、FAT×6+、[2b] 无 halt、巡游闭合、终态如设计。

## §AD 活体轮 12（run#47 / 0ddeb4e，2026-12-20，8 照）——PCD 修复生效 + 时序假象识破

- ✅ **`AcpiPlatform start failed: 00000001`**（精确转录）——**不是失败**：`EFI_REQUEST_UNLOAD_IMAGE = DXE_ERROR(1) = 0x80000001`（PiMultiPhase.h 实证）= AcpiPlatform.c L251 的**成功自卸载返回值**，DxeCore 打印路径未特判（Image->Status 无条件赋值）。对比 run#46 的 `Aborted`（找不到存储文件）→ **iter3.20 PCD 修复生效，FV 文件已定位、安装循环已执行**。
- ⚠️ **`[3c] RSDP: ABSENT` = 时序假象**：巡游运行于派发阶段，AcpiPlatform 在巡游之后才派发（照片顺序实证：BdsDxe 加载行之后才是 AcpiPlatform 加载行）。iter3.21 修复：3c 抽为共享函数 + **EndOfDxe 回调复查**（全部派发完成后打印 `[3c@EoD] XSDT PRESENT entries=N + 逐条签名` = 地面真值）。
- 其余全回归：start Success (handle 0x1C15998 同值)、FAT×7、GICD/GICR 复核、[2b] 无 halt、巡游闭合、终态如设计；配置表页新增 EnableACPIFallback=0、DRAM_CLK_PERIOD_ADDR=0x240BA050 行（既有注记）。

## §AE 构建红轮（run#49 / 994f214、run#50 / f1b0df1，2026-12-20）——两次构建失败的根因与 iter3.22 修复

- ❌ **run#49（994f214，iter3.21 首版）**：`call to undeclared function 'EfiCreateEventEx'`——mu_basecore 的 UefiLib 已裁剪该 helper（上游 edk2 有；Mu 树 UefiLib.h 实证只剩 LegacyBoot/ReadyToBoot 系列）。`f1b0df1` 修复＝改用原生 `gBS->CreateEventEx`。
- ❌ **run#50（f1b0df1）**：`CaiHongDiag.c too many arguments to function call, expected 6, have 7`——把 UefiLib 包装 `EfiCreateEventEx` 的 7 参形状（Type,Tpl,Guid,Fn,Ctx,**Name**,Event）套到了原生成员函数上。**mu_basecore UefiSpec.h 实证原型**：`EFI_CREATE_EVENT_EX(IN UINT32 Type, IN EFI_TPL NotifyTpl, IN EFI_EVENT_NOTIFY NotifyFunction, IN CONST VOID *NotifyContext, IN CONST EFI_GUID *EventGroup, OUT EFI_EVENT *Event)`——**6 参、Type 在首、GUID 为第 5 参、无 TriggerType、无事件名参数**。
- **iter3.22 修复**（本提交）：`gBS->CreateEventEx(EVT_NOTIFY_SIGNAL, TPL_CALLBACK, EodAcpiCheck, NULL, &gEfiEndOfDxeEventGroupGuid, &mEodEvent)`；回调 `EodAcpiCheck(EFI_EVENT, VOID*)` 签名本来就对。
- **教训入规（Mu API 面纪律补充）**：不仅被裁剪的 helper 要查 Mu 树头文件，**成员函数原型同样必须实证**——UEFI 规范成员签名（CreateEventEx 6 参）≠ UefiLib 包装签名（EfiCreateEventEx 7 参含 Name）。
- 版本串 3.1-stage2-iter3.22。
- **run#51（b49323e，RELEASE）构建绿**＝release 路径编译验证；**run#52（b49323e，DEBUG）派发中**＝活体轮 13 产物（派发纪律：workflow `target` 输入默认 RELEASE，活体轮必须显式 `inputs.target=DEBUG`）。
- **RELEASE 无面板输出＝已知行为（非回归），Mu 树源码级实证**：Mu-Silicium pin `3aa95a7` `Silicon/Silicium/SiliciumPkg/SiliciumPkg.dsc.inc`：`!if $(TARGET) == DEBUG → SerialPortLib=FrameBufferSerialPortLib + DebugLib=BaseDebugLibSerialPort；!else → SerialPortLib=BaseSerialPortLibNull + DebugLib=BaseDebugLibNull`。RELEASE 下巡游全部 DEBUG 输出编译为空、FD 链静默执行（run#10 轮次 2 实证 USB 接管），面板保持 ABL fastboot UI——与本次报告"已进入fastboot 卡住、debug 正常 release 卡"完全一致。**活体验收只能用 DEBUG .img**；RELEASE 面板通道（GOP/ConOut/SimpleFb）属阶段 2 课题。

## §AF 活体轮 13（run#52 / b49323e，2026-12-20，8 照）——iter3.22 全链绿 + [3c@EoD] 崩溃（我方 RSDP 误当 XSDT 行走，iter3.23 修复）

- ✅ **iter3.22 全部生效**：版本串 `3.1-stage2-iter3.22` 屏显确认；`[3b] ACPI table protocol: PRESENT (handles 1)`；`[3c]` 派发期 RSDP ABSENT（时序如 iter3.21 裁决）；**`AcpiPlatform start failed: 00000001`＝EFI_REQUEST_UNLOAD_IMAGE 成功自卸载（安装循环走完）**；BdsDxe/SetupBrowser/SmmControl/Smbios 等晚派发正常；巡游 [1]-[8]+END 全闭合；GOP ALIVE MATCH。ACPI 安装链本身已健康。
- ❌ **新崩溃（iter3.21 EoD 回调首次活体即触发）**：`Synchronous Exception at 0xD1BE1FC8`，backtrace 帧 `[0]/[1] CaiHongDiag.pdb`、上层全 `DxeCore.pdb`；`ESR 0x96000004`（解码 EC=0x25、ISS=4＝**Data abort: Translation Fault, Zeroth Level**＝地址完全未映射）；`FAR`/`X8`＝ASCII 样垃圾值（"plat/ptal" 残留）；随后 `ASSERT [ArmCpuDxe] CpuExceptionHandlerLib.c(438)` → halt。boot A 巡游后被崩（P3/P4 照片），boot B 照片未拍及 EoD 之后。
- **根因（mu_basecore 源码级，同源文件实拉实证）**：`Universal/Acpi/AcpiTableDxe/AcpiTableProtocol.c` L168/L175——AcpiTableDxe 向配置表发布的是 **RSDP 指针**（`gEfiAcpi10TableGuid→Rsdp1`、`gEfiAcpiTableGuid→Rsdp3`），且 `Guid/Acpi.h` 中 `EFI_ACPI_20_TABLE_GUID ＝ EFI_ACPI_TABLE_GUID`（同值 0x8868E871）——**配置表目次永远不会是裸 XSDT**。旧 [3c@EoD] 把目次指针当 XSDT 遍历：`Hdr->Length` 读到 RSDP 字节 4-7＝`" PTR "`＝0x20525450 → Entries≈6700 万（循环上限 16 条照样越界）→ 读 36 字节 RSDP 之外的池残留当"表指针" → `Sig[j]` 解引用 → Translation Fault，FAR=池垃圾值——与 dump 逐项吻合。时序吻合：发布只在 AcpiPlatform 首次 InstallAcpiTable（晚于本驱动派发）→ 内联 [3c] 永远走 ABSENT 安全支路，**只有 [3c@EoD] 触发＝确定性崩溃**。教训：上游"按 GUID 查配置表＝拿裸 SDT"是 x86/EDK2 惯例，**Mu 发布 RSDP**——行走前先验签名。
- ✅ 顺带定性：`FdtRamManagerLib: invalid saved FDT` + `RamManagerDxe start failed: Compromised Data`＝FdtRamManagerLib.c L150-151 既有返回（1C 无 Sec HOB 态，历轮皆有，良性）。
- **iter3.23 修复（本提交）**：`ReportAcpiConfigTable` 重写——目次先验 `RSD PTR `（**mu 该字段是 UINT64**，用 `SIGNATURE_64` 比较，非数组）→ Revision≥2 走 `XsdtAddress`（XSDT，8 字节目次）否则 `RsdtAddress`（RSDT，4 字节）；同时兼容"裸 XSDT 目次"固件；SDT 本体过 `Signature(SIGNATURE_32)+Length∈[36,0x1000]` 闸门后才行走；每条目次指针验非零+4 字节对齐才解引用；异常打印 `unrecognized/SDT invalid` 不再 deref。shortcut 已注：SDT 闸门后信任表指针，内存图包含校验推迟到真出现坏 XSDT 再加。版本串 3.1-stage2-iter3.23。run#53（DEBUG）验收点：巡游不崩 + **`[3c@EoD] XSDT PRESENT entries=N (via RSDP)` + 逐条 `[APIC][FACP][GTDT]`** + Bds 枚举 ESP → BOOTAA64 → bootmgr → WinPE。

## §AG 活体轮 14（run#53 / 009fe9e，2026-12-20，10 照）——**iter3.23 零崩溃 + bootmgr 首跑（重大里程碑）** + 新拦路＝BYDJ 桩 boot.sdi 卷太小

- ✅ **iter3.23 修复生效**：版本串 `3.1-stage2-iter3.23` 屏显；巡游 [1]-[8]+END 全程**无崩溃**（[3b] PRESENT handles=1、[3c] 派发期 ABSENT 时序正常、AcpiPlatform 00000001 成功自卸载、RamManagerDxe Compromised Data 良性复现）→ EoD 回调安全通过（[3c@EoD] 页在 SetupBrowser→Bds 之间，本轮未拍到该屏，设备未崩即证）。
- 🎉 **重大里程碑（阶段 2 门首开）**：`[Bds]Booting Internal Storage`（多卷 FAT 挂载）→ **`[Bds]Booting Windows` → `Loading driver ... bootmgfw.efi`** → **bootmgr 运行并渲染 Windows 蓝色 Recovery 屏（横屏正常）**——UEFI→Bds→bootmgr→winload 链**首次全通**，显示/存储/ACPI 协同工作。
- ❌ **BSOD `0xc0000017` "There isn't enough memory available to create a ramdisk device."**（bootmgr 建 ramdisk 失败）。**初判"桩 sdi 太小"已证伪**：用户补供官方 ISO 版（BYDJ-PE-v4.0.3.iso，967,311,360B）后逐字节比对——其 `boot\boot.sdi` 与已部署桩版**完全一致**（node equals=true；两者 NTFS TotalSectors 均为 6173），BCD SHA256 一致（91B58DA5…486F），efi 目录结构一致——**已部署介质即场验正品**（华为 MateBook E Go/Surface Pro X/树莓派 4B 可启动同一文件）。ramdisk 大小并非取自 NTFS 引导扇区（SDI 自有声明区，勿再以 BS TotalSectors 推断）。
- **定案方向＝固件侧内存视图**：头号嫌疑 **MAT 缺失**——Mu `MemoryAttributesTable.c` L613-631：任一运行时镜像 section alignment ≠ 64K 则 `mMemoryAttributesTableEnable=FALSE`，整表不安装；Win 28000 bootmgr/winload 强依赖 MAT 构建内存视图 → 可解释"内存不足"。次嫌疑＝ramdisk 连续分配失败。bootmgfw 加载期 `ConvertPages: failed to find range 102000-1025FF`（×2）＝MemoryProtection 对非页对齐小区间（0x600B，疑似 DT reserved 小区）SetMemoryAttributes 失败，记录在案。
- **iter3.24 新增 [3d] 内存视图探针页**（派发期 + EoD 共用）：配置表全量 GUID 清单（MAT=DCFA911D/ACPI20=8868E871/ACPI10=EB9D2D30/SMBIOS=EB9D2D31 具名）+ `MAT: PRESENT/ABSENT` 显式判定 + `RAM conv/bs/rt/maxfree` MB 统计。run#54（DEBUG）验收点：**`[3d@EoD]` 页与 `[3c@EoD]` 页务必拍到**（在 SetupBrowser 之后、Bds 之前出现）。
- x0 漂移复证：本轮 0xB684A000（上轮 0xB584A000）desc type=0 → dump skipped ✓。

## §AH 活体轮 15/16（run#56 eda43b5 + run#57 1875480，2026-12-20）——[3d] 探针上线 + **BSOD 定案：内存图缺高段 14GB（UEFI 侧）**

- run#57（iter3.25）活体：巡游全绿无崩溃；`AcpiPlatform start failed: 00000001` 成功自卸载复现；`[Bds]Booting Internal Storage` → FAT×7 → `[Bds]Booting MsTemp` → `Loading driver ... bootmgfw.efi`（0xCD2DE000）→ `ConvertPages: failed to find range 10000000-102C5FFF` + `102000-102FFF`（bootmgfw 加载前后各一次）→ `[Bds] Connect ConIn failed - Not Found!!!` → 蓝屏 0xc0000017 复现。
- **[3d] 派发期读数**：CONFIG TABLES=6（含 SMBIOS 0xEB9D2D31 等）；MAT 行照片反光不可读全。**派发期 MAT ABSENT 无裁决力**（Mu 表在 ReadyToBoot 才建，L318-326）；[3c@EoD]/[3d@RTB] 两页滚出画面未拍到——已给用户"定格拍照法"。
- **定案证据链（不依赖照片）**：① /proc/iomem 实测 System RAM 双段：低段 0x80000000-0xFFFFFFFF + **高段 0x880000000-0xBFFFFFFFF**（16GB 机）；② MemoryMapLib 全部 Conv 只有 DXE_Heap 0x1BA00000=**440MB**（HOB dump 0xB8000000-0xD39FFFFF 吻合）；③ FdtRamManagerLib `invalid saved FDT`（saved=0x0）→ 高段从未进内存图；④ j706f 参考表无高段行（其平台走 DTB 路线，我们 handoff 缺失）→ 我们照抄即漏。**结论＝UEFI 内存图问题，PE 介质无罪**（官方 ISO 版 sdi/BCD 与已部署逐字节一致）。
- **iter3.26 修复**：5 条 iomem-live Conv 区 + Ramoops/MemDump 地址笔误 0xAFE→0xBFE（否则与 OS_HighMem_Hi 重叠 → PEI halt）。
- 花屏记录：本轮照片右侧出现对角点状条纹（用户目视确认轻微）——候选＝bootmgr 首绘与帧缓冲双写通道（ConOut/GOP vs FrameBufferSerialPortLib 直写）交叠，或相机摩尔纹；PE 若直通则降级观察项。

## §AI 活体轮 17（run#58 / 7eeb5f5，2026-12-20，11 照）——**iter3.26 内存修复生效，错误码推进 0xc0000017→0xc0000085** + UFS 高段 DMA 疑点定案线

- ✅ **iter3.26 全部落地**：[2] 表页可见 `OS_LowMem/OS_HighMem_Lo/Mid/Hi/Ramoops(0xBFE5C0000)/MemDump`；**[3d@EoD] 页首次拍到**：`RAM conv=0x3946MB(≈14.4GB) bs=0x28 rt=0x4 maxfree=0x3946`——与自检值精确吻合；**`0xc0000017` 消失**。
- ❌ **新蓝屏 `0xc0000085`（STATUS_NO_SUCH_DEVICE，"A required device isn't connected or can't be accessed"）**：bootmgfw 加载行之后出现 `ScsiDiskRead10: Check Condition happened!` + `FatDiskIo: error Device Error`×2——**bootmgr 过了 ramdisk 分配关（1GB 缓冲必然落在高段——低段无 1GB 连续块），死在把 boot.wim DMA 进高段缓冲的读文件阶段**。
- **源码级排查（mu_basecore 同源实拉）**：`UfsInitUtpPrdt` L415-416 **正确填 64 位 PRDT**（DbAddr=addr>>2 + DbAddrU=addr>>32）、环基址 UTRLBA/UTRLBAU 双写 ✓；`UfsAllocateAlignCommonBuffer` L1779/L1821 按 CAP_64ADDR 判 `Is32BitAddr`——**但只保护描述符缓冲，bootmgr 的数据缓冲不受限**。→ 两个候选：①控制器 CAP 无 As64（>4GB 数据缓冲设备侧截断）；②**ABL 时代 SMMU 流映射把 UFS DMA 窗口限死**（SM8650 ufshc 有 iommus 流；UEFI 未重配 SMMU，context bank 残留 Android 配置——Mu-Silicium 的 ArmSmmuDetachLib 只在 EBS 时摘除，反向证明映射存在）。
- **iter3.27（本批）**：① [5b] 行直读 UFS HC CAP（0x01D84000+0x00，UFS_HC_CAP_64ADDR=BIT24）——**下一张照片直接裁决高段 DMA 可行性**（窗口安全：驱动全程活体 MMIO 该基址）；② iomem-live 回收低段：`Kernel→Kernel_Slot(Conv,+256MB)`、`TZApps 收缩至 0xE1BB0000 尾+TZ_Tail(Conv,+284MB)`——低段合并出 **698MB+476MB** 两大块（conv 总 14.96GB，重叠自检=0）。
- **策略预案**：As64=1 → 查 SMMU 窗口（iter3.28 做 UFS 流 bypass 重配）；As64=0 → 高段 Conv 改 Unusable + 换小 wim 的 PE（届时"换镜像"才成立）。花屏＝蓝屏前页实拍确认非反光（用户目视），归 bootmgr 首绘/双写通道观察项。

## §AJ 活体轮 18-20（run#59-61）——iter3.27/3.28 上线、run#60 链接失败、**run#61 崩至 900E DLOAD＋假设证伪回退（iter3.29）**

- run#59（45ac33b，iter3.27）：Kernel_Slot/TZ_Tail 回收上线；x0 64KB 全量转储刷屏副作用（用户长按重启无损）。
- run#60（da1c8df）构建失败：`lld-link: undefined symbol: PlatformAssemblyInitialize`——Sec/AArch64/ModuleEntryPoint.S L31 `bl` 该符号，原由 Lanai PlatformSecLib 的**汇编空桩**提供；重绑删了它。**教训：重绑库需审计原实例全部符号面（C＋asm）**。修复 6161766（补空桩）。
- **run#61（6161766，iter3.28）活体即崩**：用户报告启动后直接进 900E（Windows PnP 记录 `VID_05C6&PID_900E` QDSS Diagnostics＝DLOAD 现场；另有历史 9008 QDLoader 记录）→ 长按后回 fastboot。**boot 分区从未写入，无砖风险**。
- **嫌疑定位（差分法）**：run#61 相对 run#59 的功能差异仅三处——①Sec 段 PlatformSecLib 重绑（唯一 Sec-stage 变化，头疑）；②x0 封顶（只减输出，安全）；③[5b]/[5c]（DXE 只读、窗口活体已证）。
- **主线 DTS 证伪重绑前提（2026-12-20 torvalds/linux sm8650.dtsi 实证）**：SM8650 apps_smmu 全谱系 SID＝`0x40(usb@a600000)/0x60(ufshc@1d84000, dma-coherent)/0x540(sdhc_2)/0x1c00(mdp, mask 0x2, MDSS_GDSC)/0x800(camss)/0x0c00系/0x1000系/0x14xx/0x18xx/0x19xx`——**根本不存在 0x28xx**。Waipio 表 0x28xx 在 pineapple 上全部不命中→MDP(0x1c00)失去豁免→被写 S2CR=FAULT＋SMR 失效→ABL 显示管线总线错误→看门狗→DLOAD。**Lanai 原表 {0x1C00,...} 在 SM8650 上首项即命中——原绑定本来就对**；run#59 花屏另有因（双写通道/摩尔纹候选，外观项，缓查）。
- **iter3.29（c5255d0，run#62）**：DSC 注释禁用重绑（板级实例留档未删）；[5c] 加 ID0=0xFFFFFFFF 守卫（时钟异常读全 F 时跳过扫描）。**run#62 恢复 iter3.27 行为＋x0 封顶＋[5b]/[5c] 裁决行**。
- 设备信息归档：`docs/device-fastboot-getvar-20261220.txt`（142 分区表、unlocked=yes、variant=SMP UFS、battery 4281mV、hw-revision 20000、parallel-download-flash=yes、snapshot-update=none）。

## §AK 活体轮 21（run#62 / c5255d0，2026-12-20 晚）——**[5b] 裁决 As64=1**；[5c] DXE 读 SMMU 总线异常（run#62 巡游断在 [5b] 之后）；iter3.30 证据重构

- **[5b] 裁决（run#62 照片）**：`CAP=0xF5C7031F As64=1 (>4GB DMA capable)`——**UFS 控制器硬件支持 64 位 DMA，0xc0000085 的"控制器无 As64"候选排除**。
- **run#62 新事故**：巡游打印 [5b] 后立刻同步外部异常（ESR EC=0x25/ISS DFSC=0x10＝同步外部异常非表遍历，ELR=CaiHongDiag 内，FAR=0x10500890）——**DXE 阶段读 apps_smmu（0x15000000）总线异常**：Sec 之后 SMMU 时钟被门控，DXE MMIO 不可读（Sec 阶段 Lanai detach 读同基址正常＝双证）。iter3.29 加的 ID0 守卫救不了——故障发生在第一次读本身。
- **iter3.30（9f0c779，run#63）证据重构**：
  1. [5c] 改为 **Sec 阶段快照**：板级 PlatformSecLib 重启用（跳过表＝Lanai 原表 {0x1C00,0x1C01,0x1C04,0x1C06}——主线 sm8650.dtsi 实证 `mdss_mdp iommus <&apps_smmu 0x1c00 0x2>`，Waipio 0x28xx 在 SM8650 不存在任何条目＝iter3.28 移植错误/run#61 900E 根因；上游 giuliaPkg 原样绑定 Lanai 共享实例），detach 前后快照（ID0/ID1/ID2、validSMRs 数、S2CR[0] 未命中默认项、UFS SID 0x60 与 MDP 0x1c00 的 S2CR 类型、valid SID 表）写 CHDD 导出区顶部（magic CHSM，DXE 只读 RAM）。
  2. 新增 **[5d] UFS HC 寄存器窗口转储**——sticky UECDL/UECDME/UECDB/UECRD 错误码保留 bootmgr 时代 Check Condition 现场。
  3. **日志 tee**（giulia LogToFileDxe 同款适配）：巡游日志 2s 定时器+EoD+RTB+EBS 增量写入 ESP `\caihong-log.txt`——后续阶段（bootmgr/蓝屏后）不再依赖拍照。
  4. 巡游其余不变（x0 封顶 256B、[5b] 保留）。
- **战略备注**（giulia 归档 + rm9 README 交叉印证）：giulia（同 SoC，同 BYDJ PE）内存图**全部压在 4GB 以下**，PE 正常到 cmd；我们暴露 14GB 高段 Conv → bootmgr ramdisk 落 >4GB → Check Condition。若 run#63 快照显示 SMMU 已干净 bypass（post validSMRs=0、S2CR0=BYPASS），则 >4GB 故障指向 NoC/控制器路径，**iter3.31 候选＝照 giulia 配方把高段 Conv 撤出（bootmgr 缓冲被迫落 <4GB）**。
- run#61 900E 事件定性补充：900E＝高通 DLOAD/diag 模式（Windows PnP VID_05C6&PID_900E QDSS Diagnostics；9008=QDLoader 同族）；giulia 归档亦有"未修正 MADT → 900E"先例。我们 boot 分区从未写入，EDL 可长按电源恢复，无砖风险。

## §AL 活体轮 22（run#65 / b8c47e9，2026-12-20 晚）——**巡游全程跑通到 END**；stash 被 ClearFrameBuffer 抹除（真凶落网）；conv=3MB 新谜；Check Condition 在 detach 执行下依旧

- **run#65 正面进展**：iter3.30 的 DXE SMMU MMIO 移除生效——巡游不再崩，全程打到 `=== END ===`；[5b] 复显 `As64=1`；[5d] UFS HC 窗口转储上线（sticky 错误码首次留证）；END 页出现 log tee 行（ESP `\caihong-log.txt`，2s 定时+EoD+RTB flush）。
- **缺陷 1：stash ABSENT（根因落网）**——Sec 的 `PrintFirmwareVersion→ClearFrameBuffer` 会 `ZeroMem` 整个 Display_Reserved（0xD5100000/0x2B00000），iter3.30 的 stash 恰写在区内 0xD78FF000，写完即被抹。**反证：我们的板级 PlatformSecLib 实例确实被链接且 PlatformInitialize 确实执行**（run#60 的 undefined PlatformAssemblyInitialize 已证重绑机制；run#65 的"写过才被抹"再证）。MemoryMapHelperLib 亦证实走静态表（GetMemoryMap）非 HOB——Sec 的 detach一直在执行。
- **缺陷 2（新）：`[3d] RAM conv=0x00000003MB`**（run#58 时代=0x3946MB；bs=0x28/rt=0x4 两轮一致）——活体图 Conventional 总量崩塌。MemoryPeim 对每行建 resource+allocation 双 HOB、校验器无重叠不死机（表复核无真重叠）——成因未定，**iter3.31 新增 [3e] 活体 GetMemoryMap 行转储（≥1MB 行，至多 16 行）**用照片终结猜测。
- **缺陷 3：Check Condition 在 detach 执行下依旧**（bootmgr 时代 `ScsiDiskRead10: Check Condition`→Recovery 0xc0000085/185 复现；FAT 挂载期伴随 `UfsExecScsiCmds Target Failure`/`IsWriteProtected Device Error` 但 7 个 FAT 仍挂上）——**头号新候选：SMMU 未命中流默认项 S2CR[0]=FAULT**（ArmSmmuDetachAll 把每个非跳过 S2CR 写 FAULT；若 ABL 期 SMR[0] 本就无效，S2CR[0] 纯是未命中默认项，FAULT 它＝所有 detach 流含 UFS 0x60 全灭）→ iter3.31 在 Sec detach 后**条件强制 S2CR[0]=BYPASS**（仅当 SMR[0] 无效，跳过 MDP 项不动）。
- **缺陷 4（次级）**：照片 [5d] 窗口 +0x20 行 IS=1（sticky 中断 pending，UIC 错误物证）；iter3.31 加解码行（IS/IE/HCS/HCE，偏移取本机活体工作的 CaiHongUfsHc：0x20/0x24/0x30/0x34）。
- **iter3.31（58e2b24，run#66）**：①stash 迁 UEFI_Log 区 0x81CEC000（Reserv 永不清零）+ Sec.c 把 PlatformInitialize 移到 ClearFrameBuffer 之后；②S2CR[0] 条件 BYPASS；③[3e] 活体图转储；④[5d] 解码行；⑤**ShotTag 拍照标记**——每个裁决行前打印 `---------- PHOTO: [xx] ... ----------`（用户反馈：照片里找裁决行太费劲）；⑥END 页 tee 文字修正（EBS flush 已于 iter3.30-fix2 移除）。
- 阶段 3 参考调研归档：`docs/stage3-windows-plan.md`（rm9/giulia/SharkyWoA/uefi-caihong 参考地图、驱动清单、ACPI 批 2 计划、rm9 安全教训 BINDING、部署管线）。

## §AM 活体轮 23（run#67 / 04d78d1，2026-12-20 夜）——**[5c] Sec 快照活体成功，SMMU 嫌疑实锤**；iter3.32 全 bypass 终态

- **ShotTag 拍照标记系统上线生效**（用户照片直接定位到 [5b]/[5c]/[5d] 页）。
- **[5c] Sec 快照（地面真值，DXE 读 SMMU 会总线异常故只能 Sec 采）**：
  - `ID0=0x4C017E6B NumSmrg=0x6B NumCB=0x47`
  - **PRE（ABL 态）：validSMRs=6，SIDs = 0x60(UFS!) 0x540(SD) 0x80(CAM) 0x40(USB) 0x1C00(MDP) 0x480；S2CR[0]=0x00000000（type 0=S2 翻译，CB0）——UFS 流在 ABL 期是 ATTACHED 的（S2 翻译，ABL 页表 IPA 受限 → >4GB fault）**
  - **POST（detach 后）：validSMRs=1（仅跳过的 MDP 存活 ✓ detach 执行成功），S2CR[0]=0x00020000（type 2=FAULT）——未命中流默认项被 detach 写成 FAULT → UFS(0x60) detach 后未命中 → 任何 DMA fault → ScsiDiskRead10 Check Condition → 0xc0000085/0xc0000185 家族。实锤。**
  - iter3.31 的条件 BYPASS 未触发：SMR[0] 仍有效（跳过的 MDP 条目恰在 index 0 且 mask=0x2，"SMR[0] 无效才写"守卫为假）。
- **[5b] 复显**：`CAP=0xF5C7031F As64=1` ✓。
- **[5d]**：`decode: IS=0x1 IE=0x0 HCS=0x10F HCE=0x1`——**IS=1 sticky 中断至今 pending＝bootmgr 时代 UIC 错误的物证**；窗口转储全 64 字在 CHDD/ESP 日志。
- 巡游其余：`CaiHongSpmiKeys: PON APID=533 GPIO6 APID=559` ✓ 键驱动活；ConvertPages 低段告警良性；SecurityLock/PrepareRfsProtection 良性；AcpiPlatform 自卸载良性。
- **未拍页**：[3d] conv 行与 [3e] 活体图页本轮未入镜（conv=3MB 之谜待续——下轮请拍 `PHOTO: [3e] LIVE MAP` 页；ESP `\caihong-log.txt` 亦有全文但 Android 无 root 不可直接拉取）。
- **iter3.32（run#68）**：Sec 终态改**无条件全 bypass**——S2CR[0]=BYPASS(0x10000) + 清全部 SMR valid 位（含跳过的 MDP；display 随之 identity，splash 已在 Sec 前结束且帧缓冲物理即 identity，安全）。UFS→未命中→BYPASS→identity DMA，配合 As64=1，bootmgr 的 >4GB wim 读应清除 Check Condition。

## §AN 活体轮 24（run#68 / 1fd6208，2026-12-20 夜）——**全 bypass 终态破坏显示 → 900E**；iter3.33 外科 per-stream BYPASS

- **run#68 裁决**：iter3.32 的无条件全 bypass（S2CR[0]=BYPASS + 清全部 SMR valid）启动后进 900E DLOAD。**机制**：清 SMR valid 使正在扫描的 MDP 显示流（SMR[4]，SID 0x1C00 mask 0x2）未命中 → display DMA fault → 致命总线错误 → 看门狗 → dload。**900E 停车（而非回 fastboot）的机制**：Android 内核武装了 qcom_dload_mode（rm9 safety-lessons 同款记录）——看门狗咬死后设备停进转储模式，等 PC 端 Sahara 复位或长按电源。
- **run#67 → run#68 对照**（差分证据链闭合）：
  - run#67（iter3.31，Lanai 跳过表 detach + 条件 BYPASS 守卫未触发）：bootmgr 起、Check Condition 复现、巡游全程完成——**显示存活**（MPD SMR 保留）。
  - run#68（iter3.32，MPD SMR 被清）：直接 900E——**证实显示流不可碰**。
- **iter3.33（68bba94，run#69）外科设计**：
  1. **不调 ArmSmmuDetach**（其 FAULT+SMR-invalidate+CB-free 三件套全弃）；
  2. 遍历有效 SMR：**非显示流 → 仅改写其自身 S2CR 为 BYPASS(type 1)，SMR 保持 valid**——流仍命中自己的条目 → identity DMA，**完全不依赖未命中默认路径语义**（run#67 暴露的 S2CR[0] 写入未生效/被覆盖之谜不再相关）；
  3. 显示条目（SID 0x1C00 mask 0x2）逐字节不动——splash 续译；
  4. 遗弃 CB 保留 ABL 页表（无流引用，BYPASS 无 TLB 参与）；
  5. stash v2（+0xC0 块：SD/USB/CAM/X480 post S2CR + BYPASSED/KEPT 计数 + S2CR[0] 重读）；[5c] 打印扩展 `POST BYPASSED=.. KEPT=.. SD=.. USB=.. CAM=.. X480=..`。
- **预期 run#69 [5c]**：`PRE validSMRs=6`、`POST validSMRs=6`（全保留）、`POST S2CR0(UFS)=0x00010000`（type 1 BYPASS）、`MDP=原值`（S2 翻译保留）、`BYPASSED=5 KEPT=1`。

## §AO 活体轮 25（run#69 / 68bba94，2026-12-20 夜）——**per-stream BYPASS 亦 900E**；S2CR TYPE=1 语义修正 + 理论转向（UFS NoC 32 位路径）；iter3.34 定案

- **run#69 裁决**：iter3.33 的外科 per-stream BYPASS（非显示流各自 S2CR=type1、SMR 全保留）在 **DXE 派发期** 900E——用户照片三页：① 派发早期（WatchdogTimer/RamManagerDxe failed 良性、CaiHongUfsHc 载入）；② UFS Cache Coherency 通过 + HOB 日志；③ banner `Build 11:23:24 Dec 20 2026`（run#69=68bba94 核验 ✓）+ Sec 交接 `x0=0xB684A000 x1=0xA8080070 saved=0x0` ✓ + DxeCore 0x00024E000 + **Memory Allocation type-7 `0x880000000-0x8BFE5FFFF`**；随后在最后一页驱动加载中 900E，[5c]/[3d]/bootmgr 均未到达。
- **iter3.32/33 共因定案（SMMUv2 TYPE 语义修正）**：ARM SMMUv2 S2CR.TYPE=0b01 是 **"S1 翻译启用 + S2 旁路"，不是全 bypass**。ABL 的 CB 为 S2-only（S1 TTBR/TCR 全零）→ 把活流切到 TYPE=1 后 SMMU 立即从 TTBR=0 走垃圾页表 → 致命总线错误。run#68（清全部 SMR→未命中→S2CR[0] 曾被写 BYPASS）与 run#69（逐流写 BYPASS）同死于此。**合法全 bypass 需整套配方（CBAR→S1_TRANS_S2_BYPASS + CBACTL 关 S1 + TLBI，DuoWoA 路线）——本机不需要**：detach（FAULT+SMR 失效→未命中→硬件旁路）已被 run#67 证明是唯一存活姿势（FAT 全通即证）。
- **run#67 症状重释（FAT 通 + wim 读死）**：未命中→硬件旁路→identity DMA，**低段全通**（FAT 挂载、Read10 小读）；**>4GB 死**（wim ramdisk 大读 Check Condition 0xc0000085）——指向 **UFS NoC 32 位地址路径**：控制器 CAP.As64=1（[5b] 实证）但平台 NoC 实际限宽。**giulia（Ace5，PE 到 cmd.exe）整图压 4GB 下不是巧合，正是配方**。
- **conv=3MB 之谜闭合**：run#69 照片 3 HOB 日志实证高段在活体图中为 Conventional（type-7 0x880000000-0x8BFE5FFFF）——§AL 的 "conv=3MB" 系 OCR 误读（0x3946→0x00000003），内存图本身无恙。
- **iter3.34（71029c1，run#70 已派发）**：
  1. PlatformSec.c **逐字回退 run#67 存活语义**：恢复 `ArmSmmuDetach` + Lanai 跳过表 {0x1C00,0x1C01,0x1C04,0x1C06} + inf 恢复 ArmSmmuDetachLib；删除 S2CR[0] 条件写与 per-stream 循环；stash v2 保留（+0xC0 块照写，BYPASSED/KEPT=0/0 作回归证据）。
  2. MemoryMapLib `OS_HighMem_Lo/Mid/Hi` 三行 **Conv→Reserv**（`MEM_RES, SYS_MEM_CAP, Reserv, WRITE_BACK_XN`；Display_Reserved 同款先例）——Reserv 行仅出 resource HOB（MEM_RES→EfiReservedMemoryType），bootmgr ramdisk 被迫落 <4GB；MMU 仍映射（可观测性保留，stage3 再放开）。
  3. 版本 iter3.33→iter3.34；[5c] 注释同步。
- **预期 run#70 [5c]**：与 run#67 完全一致（`POST validSMRs=1`、`S2CR0=0x00020000`、`UFS=FFFFFFFF`、`BYPASSED=0 KEPT=0`）；bootmgr 若读 wim 通过 → 进 PE 桌面/cmd.exe（giulia 同款终点）。

## §AP 活体轮 26–29（run#70–#74，2026-12-20 夜 → 12-21 凌晨）——阶段 2 路线切换：**bootmgr 已加载、Check Condition 消失**；新拦路＝ramdisk 连续性；SMMU CB0 L1 探针两次 Sec 异常后改容错探针（iter3.34–3.39）

> 本节由接手时根据 `git log`（`71029c1`→`a331fea`）与 Actions 记录回填；run#70–#74 的现场照片未入库，裁决以各次提交信息为准。

- **run#70（iter3.34，`71029c1`）**：高段 `OS_HighMem_*` 改 Reserv 后 **900E 不再出现、bootmgfw 加载、进 Windows Recovery `0xc0000017`（ramdisk no-memory）——Check Condition 彻底消失**。因果链闭合：conv=440MB→0xc0000017；conv=14.96GB→越过 ramdisk 进 Check Condition；iter3.34 conv=1.18GB→0xc0000017 复发 ⇒ **boot.wim 需要 >1.18GB**。
- **run#71（iter3.35，`2d7e479`）**：回收 3 段 iomem-live 空洞（`84a00000-8bc00000`、`a3180000-a6100000`、`d3a00000-d4e23000`）→ sub-4GB Conv≈**1.36GB**（[3d] 重写为 64KB 静态缓冲 + top-5 空闲块行，旧 NULL-call+pool 写法产出的 conv=3MB 系假象），`0xc0000017` 依旧（wim ≤1.3GB）。最大连续块仅 **704MB**。
- **run#72（iter3.36，`6f8acec`）**：`PIL_Reserved` 改 Conv 探针（总 Conv 1.74GB，连续上限不变）仍 `0xc0000017`，而 giulia 仅 ~440MB 就能起 PE ⇒ **总量不是门槛，需要单个连续块 ≥ wim（~1.3GB）**；sub-4GB 被 PIL/TZApps/Display 切碎，唯一 ≥1.3GB 连续块在 4GB 以上（`0x8C0000000+` 约 12.6GB）。
- **run#73（iter3.37，`796de6c`）**：高段恢复 Conv（让 bootmgr 能分配）+ Sec 探针转储 ABL 的 UFS CB0（CR/TCR/TTBR0 + 64 条 L1）→ **在 Sec 内 halt**：`Synchronous Exception @ 0xA710225C`，即探针第一次 `MmioRead32`；CB0 算成 `0x1508000`（落在 GR0 全局区内）。
- **run#74（iter3.38，`3236bf6`）**：CB0 改 `0x15100000`（按 arm-smmu.c 的 `numpage` 语义）、TTBR0 拆 32 位两半读、L1 基址 sanity → **同一 PC `0xA710225C` 再次异常**，说明 `0x15100000` 同样不可读。
- **iter3.39（`a331fea`，Actions run#77 DEBUG 绿，产物已就绪，待真机）**：
  - CB 基址改按 `ID1` 硬件寄存器派生（`pgshift=ID1.PAGESIZE?16:12`，`size=1<<(NUMPAGENDXB+1)`，`CB(n)=base+(size<<pgshift)+n<<pgshift`），不再猜偏移；
  - 新增 `AArch64/ChProbe.S` 的 **`ChProbeRead32`**：装私有向量表做单次 load，同步异常置 `ChProbeFault`、跳过故障指令、恢复 VBAR，错地址返回 `0xFFFFFFFF` 而**不再拖死 Sec**；
  - 候选偏移 `0x8000/0x10000/0x20000/0x40000/0x80000/0x100000` + ID1 派生偏移逐个探 CR 可响应性，位图入 stash `+0xF8`；`+0xF0`=实际用到的 CB0 偏移、`+0xF4`=首个故障寄存器（0=CR 1=TCR 2=TTBR0lo 3=TTBR0hi 0xFF=无）；
  - [5c] 新增打印 `ID1 / CB0off / 1stFAULT / MAP`；`DIAG_VERSION = 3.1-stage2-iter3.39`；内存图与 iter3.37 相同（高段 Conv）。
  - **判读**：MAP 位图 + CB0off 直接给出真正可读的 CB 区；`1stFAULT` 区分「CB 基址错」与「CB 内寄存器不可读」。下一步 iter3.40 才是给 ABL 的 L1 打 >4GB identity 1GB-block 补丁。

## §AQ 活体轮 30（run#77 / `a331fea`，2026-12-20 21:20，11 张截图）——iter3.39 全程无异常；**Check Condition 复发（0xc0000185）= 连续性理论实证**；CB0 定位成功但 TTBR0=0，L1 走查未执行（打印的 L1 行是残留内存，不是描述符）

- **构建核对**：banner `Firmware Version 4.0 Build at 13:18:35 on Dec 20 2026`、`CaiHongDiag 3.1-stage2-iter3.39 (Mu-Silicium 3aa95a7)` ✓（= run#77 产物）。
- **全程无 Sec 异常**：iter3.37/3.38 的 `0xA710225C` halt 消失；巡游跑到 `=== END ===`，CHDD @0x0D6D0000（magic CHDD）、CHLG @0x81CE4000（magic CHLG）、ESP `\caihong-log.txt` tee 行在；随后 Bds 继续派发驱动（AcpiTableDxe/SetupBrowser/DiskIo/Partition/English/Fat/CaiHongSpmiKeys/ConPlatform/ConSplitter/GraphicsConsole/UsbBusDxe…）。
- **[5c] SMMU 地面真值（Sec stash）**：
  - `ID0=0x4C017E6B NumSmrg=0x6B NumCB=0x47`；`ID1=0x60000047`。
  - **PRE**（ABL 态）：`validSMRs=0x00000006`，`S2CR[0]=0x00000000`，`UFS=0x00000000`，`MDP=0x00000004`；`PRE SIDs: 00000060 00000540 00000080 00000040 00001C00 00000480 FFFFFFFF FFFFFFFF`。
  - **POST**（detach 后）：`validSMRs=0x00000001`，`S2CR[0]=0x00020000`，`UFS=0xFFFFFFFF`，`MDP=0x00000004`，`BYPASSED=0 KEPT=0 SD/USB/CAM/X480=0xFFFFFFFF` —— 与 run#67 逐字一致（iter3.34 回退语义回归通过）。
  - **CB 探针（iter3.39 新字段）**：`CB0off=0x00080000`、`1stFAULT=0x000000FF`（无寄存器故障）、`MAP=0x00000090`（bit4=候选 0x80000 可读 + bit7=ID1 派生偏移可读，二者重合）；其余候选 `0x8000/0x10000/0x20000/0x40000/0x100000` 全部不可读。**⇒ CB 区 = `0x15080000`，与 ID1 派生（pgshift=12、NUMPAGENDXB=6 → 0x80000）一致，双证。**
  - **CB0 寄存器**：`CR=0x0A5F00E0`、`TCR=0x00000000`、`TTBR0=0x0000000000000000`、`FLAGS=0x0000000F`（bit0-3 读到、**bit4 L1 sanity 未过、bit5 walk 未做**）。
  - **⚠ 判读纠正**：`FLAGS` 的 bit4/bit5 为 0 ⇒ 走查被跳过，`L1[0..3]` / `L1[32..35]` 两行**不是 ABL 页表项**，而是 stash 区未写入的残留内存（解出来是 ASCII 文本，如 `0x6572202C30383031`→"1080, re"）。不可据此推 ABL 粒度。
  - **核心疑点**：UFS 的 SMR 在 index 0、`S2CR[0]=0x00000000`（type 0=S2 翻译，CB0），但 CB0 的 `CR` bit0(M)=0、`TTBR0=0`、`TCR=0` —— 一个「指向无页表 bank」的翻译配置与 ABL 能正常读 UFS 矛盾。两种可能待下一轮证伪：① CB 区首块（0x15080000）不是 CB0（前面还有 TCU/PMU 等 0x1000 块），真正的 CB0 在 0x15081000 或更后；② S2 表基址不在 TTBR0（SMMUv2 S2-only 的寄存器位置需按 TRM 复核）。
- **[5b]**：`CAP=0xF5C7031F As64=1` 复现。
- **[5d]**：`IS=0x00000001 IE=0x00000000 HCS=0x0000010F HCE=0x00000001`（窗口 0x01D84030=0x10F、+0x34=1）——sticky UIC 错误中断仍 pending，与 run#67 一致。
- **内存图**：[3d] 表含 `OS_HighMem_Lo/Mid/Hi` 三行（`0x880000000/0x02F700000`、`0x8B0000000/0x005F00000`、`0x8C0000000/0x33E5C0000`，hdb=1，均为 **Conv**）；[5e] 活体图 `T=0x7` 高段行在（`0x816E0000/0x5E0000`、`0x824A0000/0x100000`、`0x84A00000/0x2170000` …）。`[3e]` 的 `conv=0x00000003MB` 仍是 [3d] 统计口径问题（bs=0x2MB/rt=0x4MB/maxFree=0x3MB 与活体图不符），非真实缺口。
- **bootmgr 结果（关键）**：`bootmgfw` 加载 → FAT 卷逐个挂载（`Installed FAT filesystem on …` 7 个）伴随 `ScsiDisk: InitProtected: False, Status = Device Error` / `UfsExecScsiCmds() Fails with Target Failure` → `LoadProgs: Failed to find range 1020000 - 102FFFF` → **`ScsiDiskRead10: Check Condition happened!` / `FatDiskIo: error Device Error`** → Windows Recovery 蓝屏 **`0xc0000185`**。
  - 与 iter3.37 的预测完全一致（"`0xc0000017` gone, Check Condition back"）：**`0xc0000017` 消失、`0xc0000185` 回归 ⇒ 连续性理论坐实**（高段 Conv 让 bootmgr 把 wim 读到 >4GB，UFS 高段 DMA 失败）。下一步仍是让 >4GB UFS DMA 可用（S2 identity 补丁）或提供 ≥1.3GB 的低段连续块。

## §AR 活体轮 31（run#78 / `c3fddd9`，2026-12-20 夜，ESP 离线取证）——**boot.wim=906MB 实测；sub-4GB 连续上限 704MB 装不下；根因锁定 UFS >4GB DMA；iter3.41 bounce 修复**

- **取证方式升级**：设备已进 Android（KernelSU root），直接 `mount /dev/block/by-name/esp` 读出 `\caihong-log.txt` 全文 + `sources\boot.wim` 真实大小——**彻底摆脱旋转照片的 OCR 误差**（本轮 media_read 对 CB dump 段直接幻觉出 BootInfoMem 假数据，弃用）。
- **boot.wim = 950,554,129 字节 = 906MB**（此前多轮按"~1.3GB"估，实为 906MB）。
- **连续性死因定量闭合**：sub-4GB 物理布局（HYP/PIL/TZApps/Display + 内核非 RAM 空洞 d4e23000-d5100000）使 **最大连续空闲块 = 704MB**（A8000000-D4E23000，含 iter3.36 的 PIL/LowGap 回收）< 906MB → bootmgr 的 ramdisk 必然落 4GB 以上。
- **run#77/78 行为对照**（高段 Conv）：`0xc0000017`（内存不足）消失 → bootmgr 成功分配 >4GB ramdisk；随即 `ScsiDiskRead10: Check Condition`（`0xc0000185`）回归 → **唯一硬阻塞 = UFS 向 >4GB buffer 的 DMA**。
- **[5c] CB 探针方向性纠错（关键）**：iter3.37-40 读 `CB_TTBR0`(0x20)/`CB_TCR`(0x30) 得 0，判"无页表指针"——**错**。UFS `S2CR[0]=0x00000000` → TYPE=0 = **Stage-2-only** 模式，S2 表基址在 **`CB_VTTBR`(0x40)/`CB_VTCR`(0x50)**，S1 寄存器为 0 是正常态。CB0 CR=0x0A9F00E0 的 M=0 亦因该区首块未必是 UFS 实际 bank。**整条"找 ABL 页表打 >4GB identity 补丁"的路线从一开始就看错了寄存器**，且即便打中，bypass/identity 态下设备直接发 >4GB 物理地址仍受 UFS→NoC 路径限制。
- **iter3.41 修复（`d63f7af`，run#79）——自包含、零 submodule 补丁、零 SMMU 页表**：在板级 `CaiHongUfsHc` 强制所有 UFS 总线主控 DMA 落 4GB 以下：
  1. `ChUfsAllocateBuffer` → `ChUfsAllocBelow4G`（`AllocateMaxAddress 0xFFFFFFFF`）：UTRD/命令描述符 common buffer 直接 <4GB。
  2. `ChUfsMap`：数据 buffer 若未对齐 **或** 触及 ≥4GB → 用 <4GB bounce 中转；`BusMasterRead` 在 Map 时 caller→bounce 预置，`BusMasterWrite` 在 Unmap 时 bounce→caller 回写（CPU 访问 >4GB 无碍）。`CommonBuffer` 绝不 bounce（设备就地写响应）。
  3. 高段保持 Conv（iter3.37）让 bootmgr 拿到 906MB 连续块；仅 DMA 目标被 bounce，对 bootmgr/winload 透明。
- **鲁棒性**：无论真因是 EDK2 `UfsInitUtpPrdt` 截断 PRDT 高 32 位，还是 UFS→NoC 32 位限制，bounce-to-<4GB 都成立。
- **预期 run#79**：`0xc0000185` 消失 → wim 读入 >4GB ramdisk（经 bounce）→ winload → **进 WinPE**。若仍败，日志会给出新错误码（非 Check Condition 即推进）。

## §AS 活体轮 32（run#79 / `d63f7af`，2026-12-20 深夜，12 张照 + ESP 二次取证）——**bounce 修复成功：Check Condition 彻底消失、bootmgr 载入 906MB wim、进入 winload**；新卡点 = winload 末条 "Lock Capsule Interface" 挂死；iter3.42 ACTLR errata=0

- **里程碑**：run#79 屏幕**不再是 Recovery 0xc0000185 蓝屏**，最终停在 "**Lock Capsule Interface**"（用户确认一直卡此）。→ **iter3.41 的 <4GB DMA bounce 奏效**：bootmgr 成功把 906MB wim 读入 >4GB ramdisk（多轮 Check Condition/0xc0000017/0xc0000185 存储 DMA 阻塞彻底解除），启动链推进到 **winload 阶段**——本项目迄今最远。
- **ESP 二次取证**：`\caihong-log.txt` 更新至 iter3.41（[5c] CB0 CR=0x0A9F00E0、As64=1、PRE/POST validSMRs 6→1 正常，巡游到 END）。bootmgr/winload 输出在 RTB 之后，我们的 tee 抓不到，故阶段判定靠屏幕 + giulia 参照。
- **"Lock Capsule Interface" 定位**：winload 早期消息（winload 已启动、锁定固件 capsule 接口，随后 ExitBootServices → 内核起多核）。能到这条 ⇒ winload 已过 MADT/GIC 解析（⇒ §AR 担心的 MADT GICC 结构其实可用，我按 80 字节 GICC 手算 flags=0 属偏移误读，非真缺陷）。
- **根因（giulia 同 SoC 实证）**：`giulia-src-changes.patch` 把 `LanaiPkg.dsc.inc` 的 **`HAS_ACTLR_EL1_UNIMPLEMENTED_ERRATA` 1→0**。该 errata 把 winload/kernel 每条 `mrs x?, actlr_el1` 改写成 `mov x?, #0`，ACTLR_EL1 bit6 是 Cortex-A720/X4 的 SMP 使能位 → 次级核无 SMP 启动 → **一开多核就挂**。SM8650 无此 errata（值系从 SM8635/Lahaina 表集继承），本树所有新平台（Kaanapali/SM8650-EE/SM8750/Moorea/Napali）皆 0。我们 pinned Mu 3aa95a7 亦为错的 1；我方文档曾误判"PE 阶段无影响"，giulia 证据推翻（WinPE 同样起多核）。
- **iter3.42 修复（`0b4cd92`，run#80）双保险**：
  1. build.sh 在 `Silicon/Qualcomm/LanaiPkg/LanaiPkg.dsc.inc` 上 `sed` 该值 1→0（源头置 0，规避 DSC `!if` 解析顺序问题；与 LzmaDecompress.c 的 cp 补丁同机制），并 grep 自校验打印 "ACTLR errata -> 0 OK"。
  2. caihong.dsc 在 `!include LanaiPkg.dsc.inc` 之后追加 `[Defines] HAS_ACTLR_EL1_UNIMPLEMENTED_ERRATA = 0` 兜底。
- **待 build 日志核验**：run#80 构建日志须出现 "ACTLR errata -> 0 OK"（否则 sed 路径失配，修复未生效）。
- **预期 run#80**：越过 "Lock Capsule Interface" → 内核起多核 → WinPE 桌面/cmd（giulia 同款终点）。若仍卡 winload，下一候选 = **KEP/KernelErrataPatcher**（本机 winload 10.0.28000.1450 / Bromine semester `.text+0x4D0`，异于 giulia 26300；`NULL|KernelErrataPatcherLib` 绑 BdsDxe 若 semester 表缺 Bromine 会改错 winload）——届时按 patch_kep.py 思路补 ShellCodeOffset。

## §AT 活体轮 33（run#80 / `0b4cd92`，2026-12-20 深夜）——**ACTLR=0 生效（build 日志双证）：winload 越过 "Lock Capsule Interface" 变黑屏 = 进入内核阶段**；giulia 用同款 PE 介质 → 排除 winload/KEP/介质，差异纯在固件；iter3.43 发布 gFdtTableGuid

- **run#80 裁决**：屏幕从 run#79 的 "Lock Capsule Interface" **文本** 变为 **黑屏**（背光亮无字，用户手动重启，非自动）。→ winload 越过该消息、清屏、进入内核阶段。**ACTLR=0 确已生效**：build 日志 `=== ACTLR errata -> 0 OK` + 编译参数 `-D HAS_ACTLR_EL1_UNIMPLEMENTED_ERRATA=0`（非虚报，实测核验）。
- **giulia 用同款 PE 介质（用户核实）**：giulia 的 PE（已到 cmd）与我们是**同一个 BYDJ PE**。⇒ **winload 版本 / KEP semester / Bromine 偏移 / 介质差异全部排除**——黑屏的成因只可能在**固件侧**。这把 iter3.43 的 FDT 发布假设抬成头号候选（giulia 固件发布 gFdtTableGuid 供 Gunyah RM，我们此前没有）。
- **iter3.43 实现（`ef15f54`→`b78aeef`）**：见 §AS 末尾方向；补充——本机 ABL 不在 x0 传 DTB（run#41/80 `saved=0x0`，x0=0xB684A000 是文本），故 Sec 端改**扫描安全 RAM 带 0xB0000000-0xD3A00000**（避开 XPU 保护的 AOP@0x81C00000）找 `0xd00dfeed`，命中复制到保留区 XBL_DT(0x81A00000) 发布 `gFdtHobGuid`；新增板级 `FdtDxe`（移植 giulia，MdePkg）→ `gFdtTableGuid` 配置表。
- **run#81 构建失败（`ef15f54`）**：`error F001: FdtDxe.inf NOT found in DSC file`——FDF（DXE.inc）引用了但 caihong.dsc [Components] 未声明。EDK2 铁律：FDF 每个 INF 必须在 DSC [Components] 出现。**尚未到编译 FdtDxe.c，故 `gFdtTableGuid` 能否从 MdePkg 解析仍未验证**（giulia 同树 MdePkg-only 实证可编，风险低）。
- **iter3.43 修复（`b78aeef`，run#82 构建中）**：caihong.dsc [Components] 补 `caihongPkg/Drivers/FdtDxe/FdtDxe.inf`（紧邻其余 caihongPkg 驱动）。
- **run#82 待核验**：(1) 构建通过（尤其 FdtDxe 的 gFdtTableGuid/gFdtHobGuid 解析）；(2) 日志 `live FDT found @... -> OS home 0x81A00000` + `FdtDxe: gFdtTableGuid @... (Success)`；(3) 黑屏是否解除进 PE。若日志 `no live FDT` → DTB 不在该带，扩大扫描范围或转内核调试。

- **run#82 构建失败（`b78aeef`）**：Sec.c `CaiHongLocateFdtForOs` 调用 `CaiHongBe32` 但后者定义在其后 → implicit-declaration。加前向声明修（`0620e19`，run#83 构建成功）。**且证实 `gFdtTableGuid`/`gFdtHobGuid` 从 MdePkg 正常解析**（无 undefined 报错）。

## §AU 活体轮 34（run#83 / `0620e19`，2026-12-20 深夜）——**iter3.43 FDT 已发布但卡点不变；KEP Bromine 偏移 0x4D0 正确且已 patch；卡点在 winload→内核边界，屏幕文字已耗尽**

- **run#83 屏幕（用户"花屏其实是文字"的观察修正了此前"黑屏"误判）**：清晰显示 winload 阶段链：
  - `[Bds]Booting` → `Loading driver ... bootmgfw.efi` → `ConvertPages: failed to find range 10000000-102C5FFF`（每轮都有的良性告警）
  - **`[KEP] Winload .text Memory Range = 0x85388000 - 0x8566E000`**
  - **`[WINLOAD] Detected Codebase Semester = Bromine`** → `Injected Shell Code at 0x85388120` → `Patched Branch Instruction at 0x8538D9B4`（**KEP winload 补丁器成功运行**）
  - `SecurityLock::LockType: SOFTWARE_LOCK, Module: 42857F0A-13F2-4B21-8A23-53D3F714B840, Function: LockCapsuleInterface`
  - **`Lock Capsule Interface`**（末行，卡死；用户手动重启）
- **iter3.43 FDT 发布确认**：屏幕 `[3d] CONFIG TABLES: 0x00000007 entries`（此前各轮 = 0x00000006）→ **+1 = gFdtTableGuid 已发布**（FdtDxe 生效）。**但卡点仍是 "Lock Capsule Interface"，与 run#80 同** ⇒ **FDT/Gunyah-RM 假设被证伪为根因**（发布成功却没让 winload 越过卡点）。
- **KEP 核查（源码实证）**：Mu-Silicium `KernelErrataPatcherLib/Winload.h` 的 `CodebaseSemester[]` 含 **Bromine: TransferToKernelOffset=0x4D0, TargetInstruction=0x52800014**。屏幕显示已按此 patch 成功。0x4D0 足够大（shellcode 落 .text 内，不像 giulia 26300 的 0x80 会落到 .text 前）→ **KEP 偏移本身合理**。
- **关键新事实：winload 版本不同**——本机 = **Bromine (10.0.28000.1450)**；giulia 文档 = **Giulia26300 (26300)**。二者 semester 名不同 ⇒ **PE 介质并非真正同一份**（用户以为相同）。giulia 的 PE 到 cmd 是在 26300 winload 上；我们的 Bromine winload 在 Mu 原生表里，但 28000.1450 是否恰合 0x4D0 未逐指令验证。
- **卡点定位**：winload 打完 KEP 补丁、走到 "Lock Capsule Interface"（其 TransferToKernel→内核 前后），随后**无任何新输出**。屏幕文字到此耗尽——**再往下是内核阶段，帧缓冲无法给出更多信息**。此即 giulia 也卡着的同一前沿（他们整机内核早挂：无 ntbtlog/无 dump/黑屏）。
- **已排除**（本机固件侧）：存储 DMA（bounce ✓）、内存图/连续性（✓ 越过 0xc0000017/185）、ACTLR errata（✓=0）、MAT（✓ PRESENT）、ACPI（✓ FACP/GTDT/APIC+DSDT）、FDT/RM capid（✓ 已发布 gFdtTableGuid，卡点不变）、KEP 表项存在（✓ Bromine 0x4D0 已 patch）。
- **下一步候选**（需用户定夺，因内核阶段无法再靠屏幕盲调）：
  1. **换 giulia 那份确切 PE 介质（26300/Giulia26300）**——若在我们固件上能到 cmd → 锁定 Bromine winload/Mu 表偏移差异；若仍卡 → 锁定固件缺 giulia 的其它项（更丰富 DSDT / PsciDiag / 平台 bring-up）。
  2. **验证/校正 KEP Bromine 偏移**：反汇编我们的 winload.efi 找真实 TransferToKernel，核对 0x4D0；必要时按 giulia patch_kep.py 加 ShellCodeOffset。
  3. **Windows 内核调试（KD over USB/net，WOA-Project NTDBG）**——唯一能看清 "Lock Capsule Interface" 之后内核行为的手段，但平板 PE 无驱动、传输搭建重。
  4. **rm9 式平台 bring-up**（Gunyah 看门狗跨 EBS 续命、PCIe/WLAN 上电、ADSP glink）——giulia 判定内核早挂最可能缺这些。

## §AV 活体轮 36（run#85 / `0b8fe35`，2026-12-21 凌晨）——🎉 **WinPE 成功进入桌面！阶段 2 达成**

- **iter3.44（run#84，MADT+FACP←giulia）**：Windows 启动转圈出现 = **内核成功启动、多核起来了**（MADT GICC + FACP PSCI 修复生效）。但转圈几秒后 **900E（dload 硬崩）**，无 BSOD 码。
- **iter3.45（run#85，DSDT←giulia 353B）**：**成功进入 WinPE 桌面！** 补齐 giulia 全套已验证 ACPI 表（APIC/FACP/GTDT/DSDT 全对齐）后，900E 崩溃解除。⇒ 我们那份 686B DSDT 里有节点让内核在驱动初始化阶段 fault；giulia 的最小 DSDT 规避了它。
- **完整修复链（全部 build 日志/照片实证，非猜测）**：
  1. iter3.41 bounce：UFS DMA 强制 <4GB（板级 CaiHongUfsHc，零 submodule 补丁）→ 越过 Check Condition/0xc0000185，bootmgr 载入 906MB wim 进 >4GB ramdisk。
  2. iter3.42 ACTLR errata=0（build 日志 `-> 0 OK` + `-D ...=0`）→ winload 越过 "Lock Capsule Interface"。
  3. iter3.43 FDT→gFdtTableGuid（Sec 扫描安全 RAM 带定位 live DTB + 板级 FdtDxe；照片 `gFdtTableGuid @ 0x81A00000 (Success)`，配置表 6→7）。
  4. iter3.44 MADT+FACP←giulia 已验证表（batch-1 曾清零 GICC Processor-ID 字段 + FACP ARM_BOOT_ARCH/PSCI）。
  5. iter3.45 DSDT←giulia 已验证表（353B，补齐全套 ACPI）。
- **KEP winload 补丁器**：本机 winload = Bromine (10.0.28000.1450)，Mu 表 `KernelErrataPatcherLib/Winload.h` Bromine offset 0x4D0 正确，照片证实已 Detected/Injected/Patched。
- **阶段 2 结论**：caihong（SM8650/Pad Pro）+ Mu-Silicium 定制 UEFI + BYDJ PE 28000 → **WinPE 桌面可用**。核心可复用配方：UFS bounce + ACTLR=0 + gFdtTableGuid + giulia 全套 ACPI 表。

## 未闭合（需 UEFI 侧 / 阶段 2）

- ~~GOP 存活 + 帧缓冲复用~~ → **run#21 闭合**（巡游第 1 页 `GOP: ALIVE` + `framebuffer 0xD5100000 MATCH`）。
- ~~内存表/配置表自检~~ → **run#21 闭合**（第 2/3 页全表打印通过；表值迭代 3.1 起已按 §E 活体回填）。
- ~~CHDD/CHLG 内存导出~~ → **run#22 闭合**（CHDD 0x8A6B @0xD6D00000 magic CHDD；CHLG @0x81CE4000 magic CHLG；巡游第 7/8 页屏显导出状态）。
- **Bds 链无 ASSERT 干净退出**：迭代 3.7 排除 dp 后待 run#23 真机验证（静态审计已净）。
- 寄存器窗口分批活体验证：ITS/SMMU×2/kgsl/ubwcp/TLMM/PCIe ctrl×3/ECAM/外设段（双证纪律，一批一验证，批次见 §O）。
- IORT/ACPI 表生成：候选值已活体验证（§F），嵌入决策仍按 stage1c §3.4 门控（真机 UEFI dump 取得后；ITS 解码异常说明 GIC 侧数据不全，暂缓）。
- 物理串口：控制台候选 0x89c000（qcom,geni-debug-uart，stdout-path 115200n8）——迭代 3 评估 GENI 驱动。
- USB 键盘：XHCI 主机初始化仍为厂商二进制专属（v1 无输入通道不变）。
- ~~fastboot boot 放行~~ → **V-FLASH-1 已闭合**（§H：fastboot 变量 unlocked=yes；v4 头包装通过）。
