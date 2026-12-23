# caihong 真机 adb 只读采集（2026-12-21）

采集条件：Android 在线，`OPD2513` / `OP6547L1` / `REDACTED_SERIAL`，KernelSU root（`su -c`），只读命令。
原始输出：`collect.out.txt`；采集脚本：`collect.sh`。

## 关键结论

- 设备：`OPD2513_17.0.2.300(CN01)`，Android 17，slot `_b`，`verifiedbootstate=orange`。
- GPU：`gpu_model=Adreno750v2`；`gpu_available_frequencies=903 834 770 720 680 629 578 500 422 366 310 231 MHz`；`/proc/device-tree/soc/qcom,kgsl-3d0@3d00000/qcom,chipid=0x43051401`。
- 显示：`msm_drm` / `qcom,mdss_mdp@ae00000`；DSI ctrl `ae94000/ae96000`，PHY `ae95500/ae97500`。
- 触摸：`spi0.0` `spi:nf_nt36532`；input `touchpanel`/`touchpanel_kpd`/`touchpanel_pen`；固件 `/odm/firmware/tp/23926/FW_NT36532_HUAXING.img`（250064 B）。
- 音频：ALSA card0 `pineapple-mtp-snd-card`；`13-000e wcd939x-i2c`；i2c-4/7 上 6 颗 `aw882xx_smartpa`。
- 背光：`ktz8866-i2c-slave`（i2c-12）、`ktz8866-i2c-master`（i2c-14）@0x11。
- 蓝牙：DT `bt_kiwi` (`qcom,kiwi`)；UART `898000.qcom,qup_uart`；固件 `/vendor/bt_firmware/image/hmtbtfw20.tlv` 等；模块 `btpower.ko`/`qbt_handler.ko`/`cnss2.ko`。
- Wi-Fi：PCI `0000:01:00.0` `17cb:1107`，上游桥 `0000:00:00.0` `17cb:0113`；`wlan0` 在线。
- 电源：`battery` 94% / 4.321 V；`ucsi-source-psy-soc:qcom,pmic_glink:qcom,ucsi1`；热区 `pm8550-bcl-lvl0/1`。
- 存储：`sda` 472.2 GiB / 4K 扇区；`sda15 esp 1 GiB EF00`、`sda16 msr`、`sda17 windows 149.7 GiB 0700`；`sda17` 首 512B 全零（未刷 Windows）；`sde` 为 Android 启动链；`sgdisk` 可用。
