# caihong 硬件摘要（公开版）

> 本文件为发布仓库的精简摘要；完整原始日志、设备树输出和厂商小文件保存在私有信息库。

## 核心平台

| 项目 | 已确认信息 |
|---|---|
| 设备 | 一加平板 Pro，内部代号 `caihong` |
| SoC | Qualcomm SM8650 / Pineapple |
| CPU | 2×Cortex-A520 + 5×Cortex-A720 + 1×Cortex-X4 |
| GPU | Adreno 750v2，231–903MHz |
| GIC | GICv3，GICD `0x17100000`，GICR `0x17180000` |
| 内存 | 约 16GB；`MemTotal 15,894,320 kB` |
| 存储 | SK hynix UFS `HN8T274EJKX130` rev `A304` |
| 显示 | 3000×2120 LCD，`csot_nt36532_2120_3000_dual_dsc_144hz`，最高 144Hz |
| 触摸 | NT36532/华星，SPI0.0；支持 OnePlus Pencil/UHID |
| USB | `a600000.dwc3`，OTG，SuperSpeed |
| Wi-Fi | PCIe `0000:01:00.0`，`17CB:1107`，`qca_cld3_kiwi_v2` |
| 蓝牙 | BT 5.4，`hamilton` 固件 |
| 音频 | WCD939x + 6 路 AW882xx smartPA |
| 相机 | 后摄 SC1320CS 4208×3120；前摄 SC820CS 3264×2448 |

## 重要身份冲突

移植系统属性显示 `OPD2513/OP6547L1`，但设备树、SM8650、Adreno 750v2、LCD、UFS/PCIe/MDSS 地址和 `caihong` 项目线索均指向本机为 SM8650/Pineapple 平板。公开目录中的 `OPD2513` 对应不同 SoC/GPU/屏幕，因此 WOA 适配以设备树和硬件总线证据为准。**2026-12-19 用户确认设备原型号 OPD2404（OnePlus Pad Pro / 国际版 OnePlus Pad 2），属性冲突闭环。**

## 分区风险

- `sda14 userdata` 约 457.8GiB，是主要用户数据分区；任何压缩或新建 Windows 分区前必须备份并评审。
- `sde` 保存 A/B 启动槽位、`uefi_a/b`、`uefisecapp_a/b`、`uefivarstore`、`boot/vendor_boot/dtbo/recovery` 等关键分区。
- `uefi_a/b` 各 5MiB，`uefisecapp_a/b` 各 2MiB，`uefivarstore` 512KiB；刷写前必须确认槽位、备份和回滚路径。
- 当前 `ro.boot.slot_suffix=_b`，`verifiedbootstate=orange`，`ro.boot.flash.locked=1`。

## 相机资源摘要

- 后摄：CCI0 master1、CSIPHY1、MCLK1 19.2MHz、reset GPIO82、EEPROM 8-bit 地址 `0xa0`。
- 前摄：CCI0 master0、CSIPHY4、MCLK4 19.2MHz、reset GPIO7。
- 公开同机 Linux 工程给出后摄传感器 7-bit `0x36`、前摄 `0x10`、后摄 EEPROM `0x50`、GT9772 `0x0c`；这些地址尚未在本轮主动上电探测，不能直接视为 Windows ACPI 已验证资源。

## 当前未闭环项

- CPU MPIDR 与 ACPI MADT 映射。
- CMA 32MiB DT 声明与 618,496kB `/proc/meminfo` 统计差异。
- 音频 Mic 路由、功放使能 GPIO、SWR port map 和物理喇叭映射。
- 相机传感器 I2C 地址的真机 CCI 验证。
- `OPD2513` 属性冲突的 DTB/启动镜像复核。
- Windows 分区、双系统和安装器方案。

## 参考方向

- SM8650/Lanai WOA BSP：`WOA-Project/windows_silicon_qcom_lanai`
- SM8650 研究：`0Re0-8192/rm9-windows-arm64`
- SM8650 ACPI/UEFI：`Stvev25/giulia-uefi-acpi`、`DianKuang0120/giulia-acpi-archive`
- 平板 WOA 结构：`SharkyWoA/SharkyWoA-sheng`、`SharkyWoA/UEFI-sheng`
- 同机 Linux 相机：`Osilvfe/out_tree_module`
- 同机 Linux rootfs：`Osilvfe/caihong-linux-rootfs`

不同 SoC/GPU 的驱动不能直接移植；所有参考仅用于结构、资源和流程交叉验证。
