# Android 侧活体证据（2026-12-20，adb shell，设备 REDACTED_SERIAL）

## /proc/cmdline 关键项
- msm_drm.dsi_display0=qcom,mdss_dsi_panel_csot_nt36532_2120_3000_dual_dsc_144hz_vid:PanelID-0x00488000
- oplus_bsp_tp_custom.dsi_display0=mdss_dsi_panel_csot_nt36532_2120_3000_dual_dsc_144hz_vid:novatek,nf_nt36532
- touch_panel0=0:novatek,nf_nt36532
- pci-msm-drv.pcie_sm_regs=0x1D07000,0x1040,0x1048,0x3000,0x2
- disable_dma32=on（设备侧 64 位 DMA 实证）
- video=vfb:640x400,bpp=32,memsize=3072000
- kvm-arm.mode=protected（Gunyah protected VM）
- oplusboot.verifiedbootstate=orange（解锁）

## WiFi（/sys/bus/pci/devices）
- 0000:00:00.0 = 17cb:0113（RC 桥——与 run#30 ECAM 探查读出的 vid:did 一致）
- **0000:01:00.0 = 17cb:1107 = WCN7850（FastConnect 7800，PCIe）——SharkyWoA QcomWcn7850 驱动同款直接对口**

## 输入设备（/sys/class/input/*/name）
gpio-keys, pmic_pwrkey, pmic_resin, pmic_pwrkey_resin_bark, pogo_wakeup, qcom-hv-haptics, touchpanel, touchpanel_kpd, OnePlus Pencil, pineapple-mtp-snd-card Button Jack

## PMIC（/proc/device-tree/compatible 根）
qcom,pineapple-mtp / qcom,pineapple / qcom,pineapplep-mtp / qcom,pineapplep / qcom,mtp

## 电池（/sys/class/power_supply）
CAPACITY=100, VOLTAGE_NOW=4357000, TEMP=158(15.8C), STATUS=Full

## /proc/iomem 新发现（归档 iomem.txt 全文）
- UFS 全窗口：ufsphy_mem 0x01d80000/0x2000, ufshc 0x01d84000/0x3000, ufs_ice 0x01d88000/0x8000, ufs_ice_hwkm 0x01d90000/0x9000, mcq 0x01da0000/0x240, mcq_vs 0x01da4000/0x10, mcq_sqd 0x01da5000/0x2000
- **PCIe0 下游总线窗口 0x60300000-0x63ffffff（64MB，标签 qcom,pcie@1c00000）——run#30 探的"ECAM"实为该窗口；真 ECAM=0x60100000/0x100000（DTB+MCFG+mainline 三证）**
- kgsl-smmu 0x03da0000/0x40000, ubwcp-smmu 0x179a0000, apps-smmu 0x15000000/0x100000（标签 1MB，我们表行 2MB 为其超集）
- 高段三行与 MemoryMapLib OS_HighMem_* 逐字节吻合；低段 ff800000-ffdfffff 空洞证实分两行正确
- **新缺口：0xD3A00000-0xD4E22FFF（~20MB）kernel 视图为 System RAM，我们内存表无此行**（DXE_Heap 0xB8000000/0x1BA00000 止于 0xD3A00000，Display_Reserved 起 0xD5100000）——待裁决是否补行（注意 d4e23000-d50fffff 另有 ~2.9MB 非 RAM 隔离）

## 分区（by-name 归档全文）
esp=sda15, super=sda13, userdata=sda14, boot_a=sde13, dtbo_a=sde17, init_boot_a=sde32, vendor_boot_a=sde24, vbmeta_a=sde16（A/B 双槽）

## 本机 DTB
tools/dtb/caihong.dtb（150,106B，源自 Axiang-dev/uefi-caihong Resources/DTBs——同设备原厂提取，dt-live 权威）
