# stage 1A — SM8650（caihong）硬件清单与 DT 批量提取

> 阶段 1A 收尾交付物（2026-12-19）。全部为**静态提取**：基础 DTB（`device-readonly/boot-dtb/boot_b.img` 内 base dtb，已策展为 `acpi/resource-map.csv` 8156 行）、8 个 DTBO 变体 entry（`dtbo-entries/entry-0..7.dtb`，每个 ~2600 节点的完整变体 DTB，含 QC `__local_fixups__` 元数据，用自写 Node FDT 解析器全量解析）、live 树快照（`evidence/26`）、模块列表（`evidence/13`）、属性缓存（`evidence/12`）、BT dump（`evidence/09`）、音频（`evidence/11/19/27`）。**不需要 adb**。
>
> 证据状态标注（PROJECT-STATE.md §2.5）：
> - **dt-live**：base DTB 或 live `/proc/device-tree` 直接解析确认
> - **dtbo**：DTBO overlay entry 提取（覆盖层在 ABL 应用后才进入 live 树；entry 为变体全集，具体启用集随 prjname 变化）
> - **dt-candidate**：DT 同构节点存在、数值未逐字节闭合（如 overlay phandle 占位符 0xffffffff 经 fixup 修补）
> - **module-live**：live 内核模块列表佐证
> - **uefi-gate**：最终需真机 UEFI dump/复验

## 0. 阅读指南

- 用户硬件修复优先级：**显示 > 触摸 > 蓝牙 > 其它**（PROJECT-STATE §2.11）。本文档按此顺序组织第 4–7 节。
- 8 个 dtbo entry 是**完整变体 DTB**（root compatible `qcom,pineapple-mtp...`），不是小 overlay；每个 entry = 变体基础树 + 未应用的 fragment + `__local_fixups__`。Union 即全量硬件图景。
- overlay 中 phandle 占位符为 `0xffffffff`（部分 SPMI 中断为 `0`），由 `__local_fixups__` 在应用时修补；本文 GPIO/中断结论均取修补后的数值语义（与 live 树交叉验证）。
- TLMM phandle = 0xC5(197)（evidence/74 raw 解析）。

## 1. SoC 与 PMIC 清单

| 项 | 值 | 证据 |
|---|---|---|
| SoC | SM8650 (pineapple)，8 核（2×A520+5×A720+1×X4，NumCpus=8 dt-live） | resource-map.csv、ConfigurationMapLib |
| SPMI arb | `qcom,spmi@c42d000`（cnfg/core/chnls/obsrvr/intr 五段 reg） | dt-live |
| 主 PMIC | **pm8550@1**（SPMI sid 1）：pinctrl@8800（gpio）、flash_led@ee00、leds@ef00、pwms、bcl、temp-alarm | dt-live |
| KB 侧 PMIC | **pmk8550@0**（sid 0）：pon_hlos@1300（pwrkey/resin/pwrkey-resin）、pinctrl@b800、vadc@9000（28 路 ADC）、sdam ×10、rtc@6100、pon_pbs/pon_pmicwd、oplus-ocp-dev | dt-live |
| 辅助 PMIC | pm8550b@7（hv-haptics SWR 马达、eusb2-repeater、bcl-soc、usbtemp gpios）、pm8550ve@8、**pm8550vs@2/3/4/6**（4 个 VS 包装）、pmr735d@a | dt-live |
| 音频 PMIC | **pm8010@c 与 pm8010@d**（sid c/d，各带 temp-alarm） | dt-live |
| 充电 | pmic_glink → battery_charger（oplus,hal_sm8350 + oplus,pm8550_charger + oplus,adsp_gauge）、ucsi、altmode、wireless_pen_hboost；I2C 从机 sc8547@6F（svooc + CP）、oplus,sc8547a@6F、smb1502（glink-adc  ichg/iin/die_temp）、idt9418@3b、cps8601@41（pencil 无线充） | dt-live |

PMIC 型号结论（dt-live）：**PMK8550 + PM8550 + PM8550B + PM8550VE + PM8550VS×4 + PMR735D + PM8010×2**。 regulator 批量（vadc 通道名、各 pmic temp-alarm、hv-haptics effect_0..8/primitive_0..8）已全量在 `acpi/resource-map.csv`（SPMI/PMIC 子系统 688 行 pm8* 匹配）。

## 2. 按键（音量键修复的关键输入）

| 键 | 传输 | 代码 | 证据 |
|---|---|---|---|
| 电源 | pmk8550 PON **pwrkey**（`qcom,pmk8350-pwrkey`） | linux,code=0x74(116 KEY_POWER) | dtbo fragment@10/@73；SPMI 中断 <0 19 7 3> |
| 音量上 | pmk8550 PON **resin**（`qcom,pmk8350-resin`，专用 PON 输入脚，非 GPIO） | linux,code=0x73(115 KEY_VOLUMEUP) | dtbo fragment@10/@73；SPMI 中断 <0 19 6 3> |
| 音量下 | **gpio-keys** 子节点（节点名 vol_up，但 linux,code=0x72(114 KEY_VOLUMEDOWN)）→ pm8550 **GPIO6**（pinctrl 组 `key_vol_up`，pull-up、input-enable、function normal） | 0x72(114) | dtbo fragment@18；debounce 15ms、wakeup、can-disable |
| 组合 | pwrkey-resin（`qcom,pmk8350-pwrkey-resin`，SPMI 中断 <0 19 2 3>） | — | dtbo fragment@73 |

要点：
- **音量上是 PMIC resin 专用输入，音量二是 pm8550 GPIO6**——两者传输不同。Windows 侧若 PMIC 驱动未映射 resin→VOLUP 或未配置 pm8550 GPIO6 为按键，即为已知音量键故障的候选根因（uefi-gate：进 Windows 后用 USB 键盘跑 `Get-PnpDevice`/注册表复验）。
- `pwrkey` 的 `linux,code` 原始字节被策展 CSV 误析为字符串 "t"（=0x74），已在此校正。
-  folio 键盘：`pogo_keyboard`（`tinno,pogo_keyboard`，dtbo fragment@71）：UART **ttyHS5**（uart-tx-en-gpio、uart-wake-gpio=TLMM137）、pogo 供电 enable/disable pinctrl、内置触摸板 **2764×1630**（touchpad-xy-max）、BLE 名称 "OnePlus Pad Pro Keyboard" 等、pogopin 电池支持。模块证据：无独立驱动节点（ttyHS5 为 HSUART）。

## 3. SMMU / IORT 批量提取（1C 内存映射与 ACPI 候选的直接输入）

### 3.1 SMMU 实例全景（dt-live / dtbo）

| 实例 | reg | phandle | TBU/QTB | 备注 |
|---|---|---|---|---|
| apps-smmu@15000000 | 0x15000000/0x100000 + TCU 0x151fe000/0x40 | 82 | 8 个 QTB（见 3.2） | `qcom,qsmmu-v500`，dma-coherent |
| kgsl-smmu@3da0000 | 0x3da0000/0x40000 + TCU 0x3de6000/0x40 | **255(0xff)** | gpu_qtb@3de8000 | `qcom,qsmmu-v500 qcom,adreno-smmu`；GPU `iommus=<255 …>` 自引用 |
| ubwcp-smmu@179a0000 | 0x179a0000/0x10000 | — | ubwcp_qtb@179e8000 | **新增**（视频编解码 SMMU，此前文档未记录） |
| cam_smmu | （上下文银行 cre/ife/icp/jpeg + iova-mem-map） | — | — | `qcom,cam-smmu` + 4×`qcom,msm-cam-smmu-cb` |
| smmu_sde_unsec_cb / smmu_sde_sec_cb | — | — | — | 显示安全/非安全上下文银行 |

### 3.2 Apps SMMU QTB stream-id 范围（dt-live，`qcom,stream-id-range`）

| QTB | reg base | stream 范围 |
|---|---|---|
| anoc_1_qtb | 0x16f1000 | 0x0000–0x03ff |
| anoc_2_qtb | 0x171a000 | 0x0400–0x07ff |
| cam_hf_qtb | 0x17d2000 | 0x0800–0x0bff |
| nsp_qtb | 0x7d3000 | 0x0c00–0x0fff |
| lpass_qtb | 0x7b3000 | 0x1000–0x13ff |
| pcie_qtb | 0x16cd000 | 0x1400–0x17ff |
| sf_qtb | 0x17d1000 | 0x1800–0x1bff |
| mdp_hf_qtb | 0x17d0000 | 0x1c00–0x1fff |
| gpu_qtb（kgsl-smmu） | 0x3de8000 | 0x0000–0x03ff |

### 3.3 设备侧 stream ID（dt-live）

| 设备 | 属性 | stream |
|---|---|---|
| PCIe0 RC | iommu-map `<0 82 0x1400 1, 0x100 82 0x1401 1>`；msi-map `<0 91 0x1400 1, 0x100 91 0x1401 1>` | RID 0→0x1400，WLAN RID 0x100→0x1401 |
| PCIe1 RC（disabled） | iommu-map 0x1480/0x1481 | 仅保留证据 |
| USB dwc3@a600000 | iommus `<82 0x40 0>` | 0x40 |
| UFS ufshc@1d84000 | iommus `<82 0x60 0>` | 0x60 |
| GPU | kgsl-iommu gfx3d_user/lpac/secure = `<255 0/1/2 0>` | user 0、lpac 1、secure 2（kgsl-smmu 内，gpu_qtb 0–0x3ff） |
| ITS | msi-controller@17140000（arm,gic-v3-its），PCIe0 msi-map phandle 91 | ITSID 候选 0（uefi-gate） |

（已同步追加到 `acpi/candidates/iort-candidate-fields.csv` 的 QTB/ubwcp/cam/sde 行。）

## 4. 显示（优先级 1）

### 4.1 面板（dtbo fragment@111，csot nt36532）

- 节点：`/soc/qcom,mdss_mdp@ae00000/qcom,mdss_dsi_panel_csot_nt36532_2120_3000_dual_dsc_144hz_vid`
- 类型：**dual-DSI video mode + DSC**（`dsi-phy-num=<0 1>`、`dsi-ctrl-num=<0 1>`、`qcom,display-topology=<4 4 2>`、compression-mode="dsc"）
- **每个 DSI 驱动 1500×2120**（`panel-width=1500`、`panel-height=2120`；双 DSI 拼合 3000×2120）；`touchpanel,display-coords=<2120 3000>` 表明面板原生为**竖屏 2120×3000**（平板横屏使用，uefi-gate：旋转/stride 验证）
- 时序（timing@0）：h-pw=20、h-bp=100、h-fp=118；v-pw=2、v-fp=26、v-bp=208；`panel-clockrate=1254876800`；默认 framerate 字段=120（0x78），DFPS 支持 120/144/90/60/50/48/30（`dfps-immediate-porch-mode both HV`）
- DSC v1.2：slice 750×20、bit-per-pixel 8、bit-per-component 8、slice-per-pkt 2、encoders 1、block-prediction enable
- 复位时序：`reset-sequence=<1 10, 0 5, 1 10>`；lp11-init；tx-eot-append；mdp-trigger=none、dma-trigger=sw；traffic=non_burst_sync_event；bpp=24
- 亮度：**外部 BL IC KTZ8866**（`bl_ctrl_external`、`oplus,bl-use-ktz8866-ic-ctrl`；I2C 0x11 ×2：`ktz8866@11` 在 SE1 i2c@a88000（master）与 i2c@a98000（slave）——双 DSI 半屏各一路 BL），level 2..2047、默认 913、blackness 2047、avg 2000000、peak 5400000（原始单位，uefi-gate）
- ESD：error-flag 检查模式，GPIO 86（主）/43（从）；panel reset=**TLMM GPIO133**
- HDR 原色、DFPS DCS 命令（0xB2/0xB3 切帧率）、CABC 命令（0xB9/0x55）、on/off 初始化命令序列已提取（dtbo，含 DSC 页选择 0xFF/0xFB）
- 面板供电：`dsi_panel_pwr_supply` + `_avdd` + `_sim` + `oplus_dsi_panel_custom_pwr_supply`（supply-entry 节点）

### 4.2 显示控制器（dt-live）

- `qcom,mdss_mdp@ae00000`（`qcom,sde-kms`）：reg ae00000/0x84000(mdp)、aeb0000/0x2008(vbif)、af80000/0x7000(regdma)、400000/0x2000(ipcc)；中断 83
- DSI ctrl0@ae94000 / ctrl1@ae96000（`qcom,dsi-ctrl-hw-v2.8`），DSI PHY0@ae95500 / PHY1@ae97500（`qcom,dsi-phy-v5.2`）
- 顶层 `qcom,dsi-display-primary` / `-secondary`（`qcom,dsi-display`）、`oplus,dsi-display-dev`、`qcom,msm-ext-disp`（含 ext-disp 音频 codec rx）
- pinctrl：`pmx_sde/sde_dsi_active|suspend`、`dsi_pw_reset_active|suspend`
- splash 帧缓冲：**Display_Reserved 0xD5100000/0x02B00000（44MB，dt-live）**；cmdline `video=vfb:640x400,bpp=32,memsize=3072000`（UEFI 之前帧缓冲预初始化痕迹）
- 1C 诊断固件显示链路：GOP=SimpleFbDxe 覆盖 Display_Reserved（面板/MDSS/DSI 重新初始化为厂商二进制专属——已知缺口）；KTZ8866 BL 为 I2C 外部 IC，诊断镜像不驱动。

## 5. 触摸（优先级 2）

### 5.1 主触摸 = 面板内嵌 novatek nf_nt36532（dtbo fragment@64/66，bootargs `touch_panel0=0:novatek,nf_nt36532`）

- 节点：`/soc/qcom,qupv3_1_geni_se@ac00000/spi@a90000/nt36532@0`（live 树同路径，evidence/26 L1392）
- compatible `novatek,nf_nt36532`，**SPI1（SE1 @ac0000）**，spi-max-frequency **12MHz**，chip-num=1
- **INT=TLMM GPIO162（flags 0x2002）、RST=TLMM GPIO161、CS=TLMM GPIO51**
- `touchpanel,display-coords=<2120 3000>`、`panel-coords=<21200 30000>`（10×）、max-num-support=10、pen-tx-rx-num=<12 8>、pen-panel-coords=<21200 30000>（**支持笔**）、doze-tx-rx-num=<12 0>、irq_need_dev_resume_time=500ms
- firmware_name="0X21N2NI9N19"、project_id、chip-name NT36532
- live 驱动：`oplus_bsp_tp_nt36532_noflash`（114688）+ `oplus_bsp_tp_nt36532c`（122880）（evidence/13）

### 5.2 goodix GT9916S（dtbo fragment@27/64/119，角色=变体替代/笔，dt-candidate）

- 同一条 SPI1（spi@a90000），INT=GPIO162、RST=GPIO161（与 novatek **互斥复用**——不同变体启用不同控制器）
- `goodix,gt9916S`，1MHz，panel-max 1080×2400（与 3000×2120 不符→非本面板主触摸），fw `goodix_firmware_spi.bin`、cfg `goodix_cfg_group_spi.bin`，avdd/iovdd 供电（phandle fixup 修补）
- **Qualcomm Trusted Touch**：`qts,trusted-touch-type="primary"`、`vm_mode`、environment `pvm`、trusted-touch-spi-irq=598、io-bases 0xa90000/0x1000、vm-gpio-list=TLMM 48/49/50/51/161/162
- live 驱动 `oplus_bsp_tp_gt9916` + `goodix_ts` 已加载（evidence/13）；gunyah 文档记录 goodix_ts 被 lend 给 guest VM（gh_irq_lend/gh_mem_notifier/gh_tlmm_vm_mem_access，evidence/66/67）
- **结论（dt-candidate + module-live）**：novatek 为 bootargs 指定的 touch_panel0；goodix 节点在 live 树存在且驱动加载，但角色（变体备用 vs 笔数字化仪）需 adb 复验（`/sys/kernel/debug/goodix` 或 dmesg probe 结果）

### 5.3 其它触摸相关

- `oplus_bsp_tp_hbp_syna_s3910`（**permanent** 模块）+ `oplus_bsp_tp_tcm_S3910`：Synaptics S3910（ TCM）——folio 键盘触摸板或变体（dt-candidate）
- 变体驱动（未启用，供对照）：ft3683g/ft3419u（FocalTech）、nt36528/nt36536/nt36672c、gt9966

## 6. 蓝牙 / WLAN / NFC（优先级 3）

### 6.1 WLAN+BT combo（dt-live + dtbo）

- `qcom,cnss-kiwi@b0000000`（compatible `qcom,cnss-kiwi`）：reg=0xb0000000/0x10000（`smmu_iova_ipa`）、**supported-ids=0x1107**（PCI device 17CB:1107，evidence/66 gunyah 文档同值）
- GPIO：**wlan-en=TLMM16、bt-en=TLMM17**、sw-ctrl=TLMM18、wlan-sw-ctrl=TLMM19、mpm-wake=18/19；pinctrl wlan_en_active/sleep（fragment@77 cnss_pins）
- 电源：vdd-wlan 940mV、vdd-wlan-io 1.8V、vdd-wlan-io12 1.2V、vdd-wlan-aon 976mV、vdd-wlan-dig 916mV、vdd-wlan-rfa1 1.864V、vdd-wlan-rfa2 1.316V（SPMI，phandle fixup）；**VDD095_PMU_BT**（BT 专用轨，pmu_vreg_map）
- PDC 初始化表（wlan_pdc rf/bb 10 项）、interconnect pcie_to_memnoc/memnoc_to_ddr（bw cfg 9 档）、qcom,qmp、self-recovery、cbc、ramdump-dynamic
- `cnss_pci0`（PCIe0 RP 下）：iommu group fastmap、geometry 0x98000000/0x18010000、faults `stall-disable|HUPCF|non-fatal`、pagetable coherent、msi-size 0x1000、memory-region=cnss_wlan_region（32MB，0x98000000 池）
- `qcom,qrtr-mhi-cnss`（MHI QRTR）

### 6.2 BT 传输（module-live + 属性缓存）

- **UART H4**：live 模块 `hci_uart` + `btqca` + `btbcm`（evidence/13 L439/451/455）→ BT 走 UART + QCA 固件
- 固件版本：**BTFW.HAMILTON.2.0.1-00265-PATCHZ-1.62251.12.95457.2**（evidence/12 `bluetooth.fwversion`）
- BT UART 候选：SE1 `qcom,qup_uart@a9c000`（`qcom,msm-geni-serial-hs`，live 节点存在，evidence/26 L1404）；pinctrl 有 `qupv3_se7_2uart` 组但无 SE7 UART 节点 → SE7 UART 未在 DT 启用（dt-candidate：BT 具体走 SE1 还是 SE7 需 adb 复验 `dmesg | grep -i uart`/`hciattach`）
- BT 音频卸载：sound 卡 `qcom,wcn-bt=<1>`（dtbo fragment@91）
- BT 平台属性（evidence/12）：leaudio/LE Audio 全家桶、A2DP offload、vendor 17CB 设备

### 6.3 NFC

- `nq@28`（`qcom,sn-nci`）在 SE1 I2C（i2c@a80000）下（dt-live，evidence/26 L1413）——NXP SN100 系列

## 7. 音频（1B/ACIPA 骨架输入）

- 声卡：`pineapple-mtp-snd-card`（asound card 0，evidence/11）
- 顶层 `sound` 节点（dtbo fragment@91）：asoc-codec-names = `msm-stub-codec.1 | lpass-cdc | wcd939x_codec`；model `pineapple-mtp-snd-card`；mbhc（oplus cross-conn、micbias-alwayon、hs-mic-max 2600mV）；usbc-audio-supported；tdm-max-slots 8；mi2s/tdm master ×7；`qcom,upd_lpass_reg_addr=<0x6b00418 0x6b14020>`；`qcom,upd_backends_used="wsa"`；`qcom,sec-mi2s-gpios`、cdc-dmic01/23/45-gpios（phandle 436/437/438 语义=fixup 修补，dt-candidate）；audio-routing 全表（AMIC1-5/VA AMIC/DMIC/TX DMIC/IN1-3 HPH/DEC0-3/SWR）
- LPASS（spf_core_platform，dt-live evidence/26 L1229-1317 + dtbo fragment@90）：
  - lpass-cdc 宏：rx-macro@**6AC0000**、va-macro@**6D44000**、tx-macro@**6AE0000**、wsa-macro@**6B00000**、wsa2-macro@**6AA0000**
  - lpass-cdc-clk-rsc-mngr：8 个 core 时钟（tx/rx/wsa/wsa2/rx_tx/wsa_tx/wsa2_tx/va，phandle 415-422）、mclk muxsel（va 115507200 / wsa 113156352 / rx 113164504）、fs-gen-sequence
  - lpi_pinctrl@**6E80000**：wsa/wsa2 swr clk/data pin 组
- SoundWire 从设备：wcd939x-rx-slave（0x0e 01 17 02 24）、wcd939x-tx-slave（0x0e 01 17 02 23）、dmic_swr×4（58350220-23）、swr_haptics@f0170220（`qcom,pm8550b-swr-haptics`）、wsa884x@02170220/21 ×2 宏（wsa884x 与 wsa884x_2；entry-0 中 wsa-macro 实例 status=disabled——变体）
- WCD939x codec（dtbo fragment@90 + live `spf_core_platform/lpass-cdc/wcd939x-codec`）：micbias1-4 2700mV、cdc-vdd-px 1.2V/5000mA（on-demand）、静态轨 vdd-rx/tx/mic-bias、usbcss 模拟音频开关矩阵（r2=7550 等）、I2C 控制通道 `wcd939x_i2c@e`（SE1 i2c@a8c000）、reset pinctrl `wcd939x_reset_active/sleep`
- 智能功放：awinic **aw882xx_smartpa ×6**（aw882xx@34/@35/@37 在 SE2 i2c@99c000 + 同地址在 SE? i2c@990000——两组 I2C 各 3 个，dt-live evidence/26 L831-851 + sound-channel 属性）
- stub codec：`qcom,msm-stub-codec`（TDM 主/次后端）、ext-disp 音频 codec rx
- USB-C 模拟切换：fsa4480_i2c（module-live，msm_drm/machine_dlkm/mbhc_dlkm 依赖）
- wcd_usbss（`qcom,wcd_usbss=0x423` 在 ssusb 节点下）

## 8. 其它硬件速查（优先级 4+，供后续阶段）

- **UFS**：ufshc@1d84000（qcom,ufshc；reg 5 段含 ufs_mem/ufs_ice/ufs_ice_hwkm/mcq_sqd/mcq_vs；iommus 82/0x60；fastmap；status ok）——dt-live（evidence/74）
- **USB**：ssusb@a600000（qcom,dwc-usb3-msm）+ dwc3@a600000（snps,dwc3，otg/super-speed，iommus 82/0x40，atomic dma 池 0x90000000/0x60000000）；wcd_usbss=0x423
- **PCIe**：pcie0@1c00000（qcom,pci-msm；parf/phy/dm_core/elbi/iatu/conf/pcie_sm；ECAM 0x60100000/0x100000；ranges 32-bit 0x60200000/0x100000 + 64-bit prefetch 0x60300000/0x3d00000；中断 global+int a-d）；pcie1@1c08000 **disabled**（注意其 `qcom,drv-name="lpass"`——PCIe1 复用为 LPASS 用途？dt-candidate）；pcie0_msi@17110040 / pcie1_msi@17110040（qcom,pci-msi）
- **GPU**：kgsl-3d0@3d00000（`qcom,adreno-gpu-gen7-9-1` = Adreno 750；reg 6 段含 3d00000/3d61000/3d50000/3d9e000/10900000/10048000/10b50000；mempools 0-5；pwrlevels）
- **Camera**：cci0/1/2@ac15000/ac16000/ac17000、cam-cpas@ac13000（总线节点树）、cam-isp/icp/cre/jpeg/res-mgr、cdm-intf、i3c master（SE10/SE11）、eeprom/actuator/sensor ×2（evidence/10/21/34 已覆盖）
- **Thermal**：tsens0/1/2@c228000/c229000/c22a000（qcom,tsens-v2）、wlan-therm trips（active-config0/1）、各 pmic temp-alarm、pmic_glink_log、oplus-pmic-monitor-log
- **视频**：vidc@aa00000（qcom,sm8650-vidc-v2；5 个上下文银行）
- **Gunyah**：gh-qtimer@17425000、gic-interrupt-router（qcom,gic-intr-routing）、qti,smmu-proxy、hypervisor 节点（evidence/66-72）
- **Q2SPI**：q2spi@894000（SE13，`qcom,q2spi-msm-geni` + doorbell pins）——被动存储/启动设备相关（boot-routes 对照用）
- **I3C hub**：qupv3_hub_i2c0-9（多组 hub pinctrl）

## 9. adb 复验矩阵（2026-12-19 活体轮次已执行，adb root 只读）

8 项全部执行，结果与完整数值见 `docs/stage1c-real-device-evidence.md`；要点：

1. 触摸：novatek nf_nt36532 probe 成功（event6，10 指，21200×30000，fw 内嵌 DT）；goodix 活体 status=disabled；`getevent -lp` 三键映射与 §2 一致
2. BT：hci_uart_qca 绑定、HAMILTON 固件活体；**BT UART=ttyHS0=SE2/0x898000（BT HAL fd 实证）——§6.2 的 SE1 候选作废**（SE1/a9c000=ttyHS5=pogo）
3. 显示：无 /sys/class/graphics（纯 DRM）；dumpsys 确认逻辑 3000×2120 横屏（PCD 决策正确）；KTZ8866 走 bl_ctrl_external（MDP 框架），i2cdump 未跑
4. SMMU：/proc/iomem + 活体 FDT 复核 QTB reg 与全部设备 stream（§3.2/§3.3 逐值活体确认）
5. 音频：wcd939x（i2c bus13 addr e）、aw882xx×3、ktz8866×2 活体节点存在；card0=pineapple-mtp-snd-card
6. 按键：gpio_keys 活体——**节点名 "vol_up" 实为 KEY_VOLUMEDOWN(114)/GPIO6**（DT 命名误导，§2 结论正确）；resin=115、pwrkey=116
7. PCIe：Android 无 lspci；sysfs 枚举 = 17CB:0113@00:00.0（RC 桥）+ 17CB:1107@01:00.0（cnss_pci）
8. UFS/USB：dmesg 环已转（uptime 16h），reg/stream 由活体 FDT 与 iomem 复核

### 9.1 活体修正（2026-12-19，优先级高于本文静态值）

- **PCIe ECAM 0x60100000 → 0x60300000**（/proc/iomem：60300000-63ffffff；bus0@60300000=17CB:0113 桥，bus1@60400000=combo）
- **BT UART SE1/a9c000 → SE2/0x898000（ttyHS0）**；0x89c000=控制台（qcom,geni-debug-uart，stdout-path 115200n8）
- **UFS IRQ 0x129(297) → 0x109(265)**（活体 FDT interrupts=[0 0x109 4]）；UFS reset=GPIO210（新）
- apps-smmu QTB 活体 8 个与本文 §3.2 一致；活体树无 mdp_sf/wb/rot/video QTB
- **新增活体保留区 20+ 个**（cpusys_vm@80e00000、aop_cmd_db@81c60000、aop_tme_uefi_merged@81c80000、chipinfo@81cf4000、adsp_mhi@81f00000、global_sync@82600000、tz_stat@82700000、ipa_fw/gsi@9b080000/9b090000、camera@9b300000、video@9bb00000、cvp@9c300000、cdsp@9ca00000、adspslpi@9df00000、tz_merged@d8000000、hwfence@d4e23000、trust_ui_vm@f3800000、oem_vm@f7c00000、llcc_lpi@ff800000、vm_comm_mem、va_md、sp、cdsp_eva、adsp_heap、secure_cdsp、debug_kinfo、ramoops、mem_dump、device_info_mem@0xA4F00000）→ MemoryMapLib 迭代 3 回填
- **高地址 RAM**：DRAM 主体在 0x880000000+（16GB：0x880000000/0x2f700000、0x8b0000000/0x5f00000 等）——本文/MemoryMapLib 的低地址惯例需迭代 3 对照
- NFC：nq@28 设备在（i2c-11/11-0028），**nqnci 模块未加载**
- pogo 补充：uart-tx-en=GPIO14、uart-wake=GPIO137、pogo 电源=GPIO100（本文 §2 仅有 ttyHS5 与触摸板）
- 内核控制台 `console=ttynull`（无内核串口）；stdout-path=SE2/0x89c000 115200n8

## 10. 与既有文档的增量

- 新增：ubwcp-smmu + ubwcp_qtb（SMMU 第 5 实例）、pm8550vs×4/pmr735d/pm8010×2 完整 PMIC 型号表、按键三通道（pwrkey/resin/gpio6）精确映射、触摸双控制器互斥结构 + Trusted Touch VM GPIO 清单、面板完整时序/DSC/DFPS/BL KTZ8866、cnss-kiwi 全量（GPIO 16/17/18/19 + 7 轨电源 + PDC）、BT UART H4 + HAMILTON 固件、LPASS 宏地址表（ACIPA 骨架直接输入）、aw882xx ×6、pogo folio（ttyHS5 + 触摸板 2764×1630）、Q2SPI、NFC sn-nci、Syna S3910 permanent 模块。
- 已回写：`acpi/candidates/iort-candidate-fields.csv`（QTB 表、ubwcp、GPU stream 0/1/2、USB 0x40、UFS 0x60、PCIe RID/MSI）。
- 1A 状态：**9/9 完成**（原剩 1 项"SM8650 修改清单对照批量提取"由本文档 + CSV 增补闭环）。
