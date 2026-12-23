# caihong 公开源码与参考工程首轮审计

> 日期：2026-12-18。
> 方式：GitHub 仓库搜索、README/文档/补丁只读抓取；未克隆、未本地构建、未刷写。
> 结论强度：第三方仓库的运行状态均未在本机复现；本文件只记录可用于交叉验证的公开证据，不把第三方结论当作本机已验证事实。

## 1. 首轮结论

1. 公开资料中的 `caihong` 与本机 DT/SoC 证据一致：OnePlus Pad Pro / `OPD2404` / SM8650 / `pineapple`。`OPD2513` 在公开仓库中对应 OnePlus Pad 3 Pro / SM8850P / `iceland`，不能作为本机机型依据；本机 `ro.product.model=OPD2513` 等属性冲突仍保留，需 UEFI/bootloader 或原厂固件进一步闭环。**（2026-12-19 闭环：用户确认设备原型号 OPD2404——OnePlus Pad Pro / 国际版 OnePlus Pad 2；OPD2513/OP6547L1 属性属移植系统镜像残留，硬件身份以 DT `caihong`/SM8650 证据为准。）**
2. 最高优先级是一加官方 `OnePlusOSS` 源码：[`kernel_manifest`](https://github.com/OnePlusOSS/kernel_manifest) 的 `oneplus_pad_pro_b.xml` 锁定 `oneplus/sm8650_b_16.0.0_pad_pro` 分支；OnePlusOSS 自有项目只有三个内核/模块/DT 仓库，模块与设备树仓库内部还包含大量厂商模块和 DT 子树。
3. 其它高价值公开来源分为三类：
   - Linux 设备树/内核与 rootfs 构建：`Osilvfe/caihong-linux-rootfs`、`Osilvfe/linux@caihong-v7.3`、`Lenovo-Yoga-Tab-Plus/linux-lapis`；
   - Mu-Silicium UEFI 工程：`Axiang-dev/uefi-caihong`；
   - UEFI/ACPI 真机实录与补丁：`yake1145141/caihong-uefi-bringup`。
4. 公开生态中没有可直接用于 SM8650 的 Windows ARM64 驱动 BSP。Linux 驱动、DTS、UniXNU/macOS 工程和第三方 UEFI 二进制都不能直接替代 Windows ACPI 表与驱动。
5. 这些来源可用于核对地址、中断、HID、板级包结构、boot image 格式、`fastboot boot` 安全路径和 ACPI 写法；但不得直接复制 AML、驱动二进制、补丁或设备专属偏移到本项目。

## 1A. OnePlusOSS 官方源码（最高优先级）

### 1A.1 官方仓库与 manifest

[`OnePlusOSS/kernel_manifest`](https://github.com/OnePlusOSS/kernel_manifest) 的 [`oneplus_pad_pro_b.xml`](https://github.com/OnePlusOSS/kernel_manifest/blob/main/oneplus_pad_pro_b.xml) 已核实，`oneplus/sm8650_b_16.0.0_pad_pro` 分支下 OnePlusOSS 自有项目只有三个：

| 仓库 | manifest path | 分支/revision | 用途 |
|---|---|---|---|
| [`android_kernel_common_oneplus_sm8650`](https://github.com/OnePlusOSS/android_kernel_common_oneplus_sm8650) | `kernel_platform/common` | `oneplus/sm8650_b_16.0.0_pad_pro` | 通用内核/common 源码 |
| [`android_kernel_oneplus_sm8650`](https://github.com/OnePlusOSS/android_kernel_oneplus_sm8650) | `kernel_platform/msm-kernel` | `oneplus/sm8650_b_16.0.0_pad_pro` | SM8650/OnePlus 板级内核与构建入口 |
| [`android_kernel_modules_and_devicetree_oneplus_sm8650`](https://github.com/OnePlusOSS/android_kernel_modules_and_devicetree_oneplus_sm8650) | `./` | `oneplus/sm8650_b_16.0.0_pad_pro` | 厂商模块、设备树、overlay、音频/显示/相机/WLAN 等模块源码 |

manifest 中其余 `clo-la` 项目是 Qualcomm CLO 构建工具、Bazel 规则、clang、dtc、mkbootimg 等预编译/构建依赖，不是 caihong 设备源码。`kernel_manifest` 根目录还有 `oneplus_pad_pro.xml`、`oneplus_pad_pro_v.xml` 等旧版本清单；本次以用户指定的 `_b` / `sm8650_b_16.0.0_pad_pro` 为主。

### 1A.2 官方 caihong 设备树入口

模块/DT 仓库的 `kernel_platform/qcom/proprietary/devicetree/oplus/` 下已定位：

- `caihong-23926-pineapple-overlay.dts`、`caihong-23927-pineapple-overlay.dts`
- `caihong-23976-pineapple-overlay.dts`、`caihong-23978-pineapple-overlay.dts`
- 对应 `*-T0.dts` 变体与 `caihong_overlay_common.dtsi`
- `Makefile`、`platform_map.bzl` 中登记上述 overlay

这些 overlay 基于 `../qcom/pineapple-mtp-overlay.dts`，并包含 caihong 项目/硬件 ID、面板、触摸、充电、传感器、Pogo 键盘等板级配置；其 model 字符串与本机 `/proc/device-tree/model` 的 `Qualcomm Technologies, Inc. Pineapple MTP,caihong` 一致。本机 `/chosen/bootargs` 含 `oplusboot.prjname=23927`，与官方 `caihong-23926/23927` overlay 族对应；该证据不能单独闭环 `ro.product.model=OPD2513` 与公开 OPD2404 资料的冲突。

### 1A.3 已用官方 b 分支源码核对的关键资源

| 子系统 | 官方 b 分支证据 | 与本项目候选的关系 |
|---|---|---|
| 调试 UART | `kernel_platform/qcom/proprietary/devicetree/qcom/pineapple-qupv3.dtsi` 中 `qupv3_se15_2uart: qcom,qup_uart@89c000`，`compatible="qcom,geni-debug-uart"`，`reg=<0x89c000 0x4000>`，`interrupts=<GIC_SPI 462 ...>`；同文件 `0xa94000` 是 QUPv3_1 SE5 的 I2C/SPI 节点。 | 本机解压 DT 中 `/soc/qcom,qupv3_2_geni_se@8c0000/qcom,qup_uart@89c000` 存在且 `status="okay"`，解码为 `reg=0x89c000/0x4000`、`interrupts=0 462 4`；`0xa94000` 本机节点为 disabled I2C/SPI。SPCR/DBG2 仍需 UEFI/物理串口门控。 |
| PCIe0 | `pineapple-pcie.dtsi` 中 `pcie0: qcom,pcie@1c00000`：ECAM `0x60100000/0x100000`，32-bit MEM `0x60200000/0x100000`，64-bit MEM `0x60300000/0x3d00000`；`msi-map`/`iommu-map` 为 SID `0x1400/0x1401`；raw SPI 140、149–152；PERST/CLKREQ/WAKE GPIO 94/95/96。 | 与当前 `MCFG.tdl`、DSDT `PCI0._CRS` 和 IORT 候选 CSV 高度一致；仍需 UEFI MCFG/PCIe 枚举和 Windows 驱动验证。 |
| PCIe1 | 同一文件存在 `pcie1: qcom,pcie@1c08000` 基础节点：ECAM `0x40100000/0x100000`，窗口 `0x40200000/0x100000`、`0x40300000/0x1fd00000`，SID `0x1480/0x1481`。 | 本机运行 DT 中 PCIe1 为 disabled，因此当前 MCFG 只保留 PCIe0；官方基础节点存在不代表本机固件启用。 |
| Apps SMMU | `msm-arm-smmu-pineapple.dtsi` 中 `apps_smmu: apps-smmu@15000000`，`reg=<0x15000000 0x100000>`、TCU `0x151fe000/0x40`；PCIe QTB stream range `0x1400/0x400`。 | 与 IORT 候选中的 Apps SMMU、PCIe0 stream ID 一致；IORT 节点类型、flags、ITS 映射仍需 UEFI/ACPI 表验证。 |
| GPU SMMU | 同文件 `kgsl_smmu: kgsl-smmu@3da0000`，`reg=<0x3da0000 0x40000>`、TCU `0x3de6000/0x40`。 | 可修正 IORT/资源表中 GPU SMMU 节点地址；GPU 控制器 `3d00000.qcom,kgsl-3d0` 与 SMMU 节点地址不同，不能混为一谈。 |

### 1A.4 使用边界

- 官方源码是 Android/Linux 内核与设备树，可用于地址、中断、时钟、GPIO、板级 ID、启动链和硬件存在性核对；它不是 Windows ARM64 驱动或 ACPI 表。
- 不把 GPL 内核/DTS 大段复制进私有发布库；本仓库只保留事实摘要、链接和自行整理的 CSV/文档。
- 官方源码构建仍遵守用户规则：所有编译/打包走 GitHub Actions，不在本地或 VM 自行构建。
- 官方 DT 能证明 Android 内核视角的资源布局，不能替代 UEFI ACPI dump、Windows PE 枚举或真机刷写门控。
- **证据优先级**：本机 ADB/`/proc`/`/sys`/`/proc/device-tree`、已授权导出的 `boot_b/dtbo_b` 与本地解析结果 > UEFI/真机枚举 > OnePlusOSS 官方源码。官方源码只在本地读不到、读取成本高或反编译困难时作为补充，不主动用旧版本源码覆盖本机证据。

## 1B. 运行系统与公开源码版本错配（2026-12-18 真机补充）

> 用户补充：当前运行系统由一加平板 3 Pro 系统移植而来，但 `boot`、`dtbo`、`odm`、`vendor` 等分区为官方 ColorOS `17.0.0.101`；OnePlusOSS 公开源码分支 `oneplus/sm8650_b_16.0.0_pad_pro` 对应 ColorOS `16.0.0.202` 基线。以下为只读 `adb getprop`/`/proc/cmdline` 取证与源码核对，未读取或刷写分区。

### 1B.1 真机当前版本证据

| 证据 | 当前值 | 含义 |
|---|---|---|
| 设备/产品属性 | `ro.product.model=OPD2513`、`ro.product.device=OP6547L1`、`ro.product.name=OPD2513` | 移植系统/产品属性与公开 OPD2513 资料一致，但不能覆盖 `ro.soc.model=SM8650`、`ro.board.platform=pineapple` 和本机 DT `caihong` 证据。 |
| 系统分区 | `ro.system.build.fingerprint=qti/qssi/qssi:17/CP2A.260605.016/1796451991073:user/release-keys`；`ro.product.system.model=ossi` | system 为 Android 17/SDK37 的 QSSI 移植系统，产品名被改为 `ossi`。 |
| vendor/odm/bootimage | `OnePlus/OPD2513/OP6547L1:17/CP2A.260605.016/B.3912e84-11a9cfe-11b8f68:user/release-keys`；`ro.vendor.build.version.release=14`、`ro.vendor.build.version.sdk=34` | vendor/odm/bootimage 指纹为 OPD2513/Android17 风格，但 vendor 版本字段仍显示 Android14/SDK34，存在混合基线特征。 |
| ColorOS 版本 | `ro.build.version.oplusrom=V17.0.0`；`ro.build.version.oplusrom.display=17.0.2 | 結束いのりがんばれ` | 真机属性显示 ColorOS V17.0.0 与自定义显示后缀；用户所述官方分区基线 `17.0.0.101` 尚未通过分区内 `build.prop` 或分区镜像独立核验。 |
| 内核 | `Linux version 6.1.157-android14-11-o-g0b12acfd4d40`，构建时间 2026-11-03，clang 17.0.2 | 当前运行内核比公开 b 分支 Makefile 的 `6.1.118` 更新；不能把公开源码内核版本当作当前 boot 内核精确版本。 |
| 启动槽位/校验 | `ro.boot.slot_suffix=_b`、`ro.boot.dtb_idx=4`、`ro.boot.dtbo_idx=1`、`ro.boot.flash.locked=1`、`ro.boot.verifiedbootstate=green`；`/proc/cmdline` 中 `oplusboot.verifiedbootstate=orange` | green/orange 冲突仍未闭环；`oplusboot.prjname=23927` 与官方 23926/23927 overlay 族对应。 |
| bootloader 锁状态 | `ro.boot.vbmeta.device_state=locked`、`ro.boot.flash.locked=1`、`ro.secure=1`、`ro.debuggable=0`、`ro.build.type=user` | 本机为 locked/user 官方基线；ADB root 来自 KernelSU 上下文，不代表 fastboot/bootloader 已解锁。阶段 2 不能假设 `fastboot boot` 可用。 |
| 分区符号链接 | `boot_b -> sde48`、`dtbo_b -> sde52`、`vendor_boot_b -> sde59`、`init_boot_b -> sde66`、`super -> sda13`、`vm-bootsys_b -> sde56` | 仅读取 by-name 符号链接；本轮未读取这些分区内容。`boot_b/dtbo_b` 此前已在单独授权下只读导出。 |

### 1B.2 公开源码基线差异

- OnePlusOSS `oneplus/sm8650_b_16.0.0_pad_pro` 的 `android_kernel_oneplus_sm8650` 与 `android_kernel_common_oneplus_sm8650` 根目录 `Makefile` 均为 `VERSION=6.1.118`；当前真机内核字符串为 `6.1.157-android14-11-o-g0b12acfd4d40`。
- 已读取的内核仓库分支列表包含 `oneplus/sm8650_b_16.0.0_pad_pro`、`oneplus/sm8650_v_15.0.0_pad_pro`、`oneplus/sm8650_u_14.1.0_onepluspad_pro` 等；用户已确认 OnePlusOSS 未开源 ColorOS 17 对应源码，后续不再搜索 `_17` 分支，公开 b 分支仅作为 ColorOS 16 旧基线参考。
- 因此官方 ColorOS `16.0.0.202` 源码可用于板级拓扑、地址、中断、GPIO、SMMU/PCIe/UART 等方法学交叉验证，但不能替代当前 ColorOS `17.0.0.101` boot/dtbo/vendor/odm 的实机证据。

### 1B.3 对 WOA/ACPI/Gunyah 路线的影响

1. **原生 UEFI/ACPI 主线**：SoC、`pineapple` 平台、`caihong` DT model、`prjname=23927`、面板/触摸等硬件身份仍连续，官方源码中的大量地址和拓扑仍有参考价值；但 ColorOS 17 的 boot/dtbo/固件可能调整保留内存、IRQ、GPIO、PCIe/SMMU、UART、定时器、热和电源资源。当前 `/proc/device-tree`、已导出 `boot_b/dtbo_b`、`/proc/iomem`、`/proc/interrupts`、`/proc/cmdline` 与未来 UEFI dump 是最高优先级证据。
2. **Android system 移植影响有限但不能忽略**：Pad 3 Pro 移植系统主要影响 Android userspace、属性、HAL 和产品名；原生 UEFI/ACPI 启动更依赖 bootloader、UEFI、DT、内核、固件和硬件资源。`OPD2513` 公开源码属于 SM8850P/`iceland` 线索，不能作为本机 SM8650/`caihong` 硬件源码。
3. **Gunyah guest 路线影响更高**：vendor/odm、`vm-bootsys`、RM/qvirtmgr、secured loader 和 VM 镜像配置与厂商固件版本强相关；ColorOS 16 源码不能直接推断 ColorOS 17 的 Gunyah guest 资源、VM 镜像格式或 RM 协议。G4 仍需在单独授权下只读采集当前分区和运行时证据。
4. **证据等级调整**：官方源码从“当前系统精确源码”降级为“同硬件旧版本官方参考实现”；本机实机 DT/分区导出和 UEFI/真机枚举优先。任何从官方源码提取的地址写入 ACPI 候选前，都必须与当前 `resource-map.csv`、`memory-map.csv`、`/proc/iomem`、`/proc/interrupts` 或 UEFI dump 对齐。

## 2. 来源清单

| 仓库 | 类型 | 本轮核实内容 | 对本项目的用途 | 边界 |
|---|---|---|---|---|
| [`Osilvfe/caihong-linux-rootfs`](https://github.com/Osilvfe/caihong-linux-rootfs) | Linux rootfs/boot 构建 | README 明确内核源为 [`Osilvfe/linux`](https://github.com/Osilvfe/linux) 分支 `caihong-v7.3`；记录显示、触摸、Wi-Fi、蓝牙、音频、USB、UFS、Gunyah、电池等 Linux 侧状态。 | 证明硬件在 Linux 侧已有较完整适配；提供 UFS MCQ、显示/触摸、USB、Gunyah、启动镜像和槽位流程旁证。 | 这是 Linux/Arch 构建仓库，不是 Windows 驱动仓库；Linux 驱动不能直接用于 Windows。 |
| [`Osilvfe/linux`](https://github.com/Osilvfe/linux) `caihong-v7.3` | Linux 内核 fork | `caihong-linux-rootfs` README 指向该分支；第三方审计记录其包含 `arch/arm64/boot/dts/qcom/sm8650-oneplus-caihong.dts`、`arch/arm64/configs/caihong_defconfig`、相机/电池/笔等板级文件。 | 后续读取 DTS/defconfig，交叉核对本机 DT 的地址、中断、面板、触摸、USB-C、UFS、Wi-Fi、电池和 GPIO。 | 本轮未独立抓取全部 blob；具体节点内容以分支文件和本机 `/proc/device-tree` 为准。 |
| [`Axiang-dev/uefi-caihong`](https://github.com/Axiang-dev/uefi-caihong) | Mu-Silicium UEFI 工程 | README 称可进入 BDS 启动菜单，使用 `fastboot boot Mu-caihong-0.img` 内存启动；仓库含 `Platforms/OnePlus/caihongPkg`、`Resources/Configs/caihong.toml`、`Resources/DTBs/caihong.dtb`、`Binaries/caihong`、9 个二进制补丁和 `docs/HANDOFF.md`。 | 阶段 1C 的主要结构参考：板级包、FD/boot image 配置、原厂驱动补丁、DEBUG 屏幕日志、`fastboot boot` 零写入路径。 | 第三方自述未在本机复现；`Binaries/` 含原厂专有二进制，未经许可不应直接并入本私有发布库；其 UEFI 能进菜单不等于 Windows 可启动。 |
| [`yake1145141/caihong-uefi-bringup`](https://github.com/yake1145141/caihong-uefi-bringup) | UEFI/ACPI 移植实录 | 已读取 README、`docs/hardware-matrix.md`、`docs/source-audit.md` 和 `patches/0002-silicium-acpi-add-sm8650-caihong-tables.patch`；记录 BDS 菜单、ABL 内存图、恢复流程、ACPI 补丁和失败实验。 | 作为“失败地图”和 ACPI 候选对照：CPU、UFS、USB、GPIO、SPMI、GTDT、DBG2、PPTT、MADT/GICR 风险点。 | 第三方项目未在本机运行；其 ACPI 表是编译候选，不是 Windows 启动验证；补丁中的地址和 HID 必须与本机 DT/UEFI 交叉验证。 |
| [`Lenovo-Yoga-Tab-Plus/linux-lapis`](https://github.com/Lenovo-Yoga-Tab-Plus/linux-lapis) | Linux 内核/DTS 参考 | GitHub 代码搜索命中 `arch/arm64/boot/dts/qcom/sm8650-oneplus-caihong.dts`，SHA `970fad737b11d4e39ae8ee8e4936c9ffea7670fc`。 | 可作为 `sm8650-oneplus-caihong.dts` 的公开交叉引用。 | 仓库主体是 Lenovo 平台，不能把其板级差异直接套到一加平板 Pro。 |
| [`breezeczz/UniXNU-caihong`](https://github.com/breezeczz/UniXNU-caihong)、[`Axiang-dev/UniXNU-caihong`](https://github.com/Axiang-dev/UniXNU-caihong)、[`huohua135/UniXNU-caihong`](https://github.com/huohua135/UniXNU-caihong) | UniXNU/macOS 设备仓库 | 搜索结果显示多个 caihong/SM8650 UniXNU 板级仓库。 | 可参考板级资源、ADT/设备树和 UEFI 启动链思路。 | 目标是 macOS/iOS，不是 Windows ACPI/驱动；不能直接作为 WOA 交付物。 |
| [`Gezeow/opd2404-ubuntu`](https://github.com/Gezeow/opd2404-ubuntu)、[`Invoker89/oneplus-pad-2-kali-install`](https://github.com/Invoker89/oneplus-pad-2-kali-install)、[`conasg/pad2-os`](https://github.com/conasg/pad2-os) | 相邻 Linux/UEFI 工程 | 搜索结果涉及 OPD2404、OPD2403、SM8650/SM8650P 和 caihong 命名。 | 可辅助理解 OPD2403/OPD2404 与 OnePlus Pad 2/Pad Pro 的命名重叠。 | 机型和板级差异未逐一核实；不得把 OPD2403 资源直接当作 OPD2404 本机事实。 |
| [`WOA-Project/windows_silicon_qcom_lanai`](https://github.com/WOA-Project/windows_silicon_qcom_lanai) | 公开 SM8650 Windows BSP 候选 | 第三方 `source-audit.md` 称该仓库只有 README、文档和少量文本，无驱动/源码；本轮未重新独立抓取。 | 仅保留为“公开 Windows BSP 生态为空壳”的待复核线索。 | 需后续独立读取仓库文件清单后再下最终结论；不能声称其提供 SM8650 驱动。 |

## 3. ACPI 候选交叉核对

### 3.1 与本机 DT 一致或高度相关的候选

| 子系统 | 公开补丁/文档中的候选 | 本机已有证据 | 处理方式 |
|---|---|---|---|
| CPU | `CPU0..CPU7`，`_HID=ACPI0007`，`_UID=0..7` | 本机 DT `cpu@0..7` reg 为 `0x000..0x700`；当前 `acpi/asl/DSDT.asl` 已写同构候选。 | 保留为编译候选；最终仍需 MPIDR/UEFI MADT 验证。 |
| UFS | `UFS0`，`_HID=QCOM24A5`，`Memory32Fixed(0x01D84000, 0x23000)`，IRQ `0x129` | 本机 UFS `0x1d84000`，raw SPI 265→GIC 297（`0x129`）。 | 后续可在 DSDT 中增加 UFS 候选，但必须先核对资源跨度、驱动 HID 和 UEFI/Windows 枚举。 |
| USB3 | `USB0`，`_HID=QCOM0C8B`，`Memory32Fixed(0x0A600000, 0x100000)`，IRQ `0xA5` | 本机 `a600000.dwc3`，raw SPI 133→GIC 165（`0xA5`）。 | 可作为 USB 控制器 DSDT 候选；Type-C、role switch、redriver、DP Alt Mode 仍缺。 |
| TLMM/GPIO | `GIO0`，`_HID=QCOM0C0C`、`_CID=QCOMFFEB`，`0xF000000/0x1000000`，IRQ `0xF0` | 本机原始 DT 已确认 `/soc/pinctrl@f000000`：compatible `qcom,pineapple-pinctrl`，reg `0xf000000/0x1000000`，raw SPI 208→GIC 240，phandle 197，`qcom,gpios-reserved` 为 36–39、74；证据见信息库 `evidence/74-stage1c-key-dt-nodes.txt`。 | 可作为 ACPI GPIO 候选地址/中断来源；HID、GPIO 中断模型和 Windows 驱动仍需 UEFI 枚举验证，不直接照抄第三方 AML。 |
| SPMI | `SPMI`，`_HID=QCOM0C0B`、`_CID=PNP0CA2`，`0xC42D000/0x4000` | 本机活动 SPMI 为 `qcom,spmi@c42d000`，`c432000` disabled。 | 可作为控制器候选；PMIC 子设备、GPIO/RTC/ADC/charger/fuel gauge 仍需逐项提取。 |
| GTDT | 公开参考包含 `timer@17420000`/frame 与 GSIV29/30 等线索 | 本机 DT 有 `/soc/timer@17420000`（`arm,armv7-timer-mem`，19.2MHz），frame0 `0x17421000/0x1000` 未标 disabled，中断原始单元 8/6（候选 GIC 40/38）；frame1–6 多为 disabled；另有 `gh-qtimer@17425000` raw IRQ10。当前 GTDT TDL 未写 memory-mapped block。 | 下一轮按 GTDT 规范核对 frame0 中断号、flags、物理/虚拟定时器和是否暴露；不直接照抄公开 GTDT。 |

### 3.2 不能直接复制的差异点

1. **GICR 布局**：公开 `yake` 硬件矩阵提到 SM8550 模板继承的三个 redistributor 基址 `0x17180000`、`0x171C0000`、`0x17200000`，并明确标注后两个未验证；本机 DT 已给出 GICR `0x17180000/0x200000`、`redistributor-stride=0x40000`，8×`0x40000` 与长度闭合；OnePlusOSS 官方 pineapple 基础 DT 的代码搜索结果也为同一单段 `0x17180000/0x200000` 与 `0x40000` stride。第三方三基址布局不应直接采用；最终以 UEFI MADT/GICR `GICR_TYPER` 和真机 CPU online 为准。
2. **调试 UART 地址冲突已在 DT 源码层闭环**：
   - 本机 `/chosen/stdout-path` 为 `/soc/qcom,qupv3_2_geni_se@8c0000/qcom,qup_uart@89c000:115200n8`；
   - 本机解压 DT 节点 `qcom,qup_uart@89c000` 为 `status="okay"`，`compatible="qcom,geni-debug-uart"`，`reg=0x89c000/0x4000`，`interrupts=0 462 4`；
   - OnePlusOSS `sm8650_b_16.0.0_pad_pro` 的 `pineapple-qupv3.dtsi` 明确同一节点为 `qcom,geni-debug-uart`、SPI 462；`0xa94000` 在官方源码和本机 DT 中都是 QUPv3_1 SE5 I2C/SPI（本机 disabled），不是调试 UART；
   - 第三方 `yake` 硬件矩阵中的 `0xa94000/0x186` 应视为错误或跨平台模板记录，不能覆盖本机 DT 与官方源码。
   - 剩余门控是 UEFI 是否暴露同一物理 UART、寄存器宽度/时钟和 Windows SPCR/DBG2 可用性；在 UEFI/真机日志前不把 Linux DT 地址直接写成最终 ACPI 表。
3. **PCIe/MCFG/IORT**：官方 b 分支 `pineapple-pcie.dtsi` 已确认 PCIe0 ECAM、32/64-bit 窗口、`iommu-map/msi-map` SID 与本机候选一致；但官方 DT 不是 ACPI IORT/MCFG，仍需 UEFI 表和 Windows 枚举验证。PCIe1 基础节点存在但本机运行 DT 为 disabled，当前 MCFG 继续排除 PCIe1。
4. **专有二进制与补丁**：`Axiang-dev/uefi-caihong` 的 `Binaries/caihong` 和二进制偏移补丁来自原厂驱动/逆向结果，不能因为公开可访问就视为可再分发资产；是否纳入本项目需单独做许可与来源决策。

## 4. 对阶段计划的影响

### 阶段 1B：静态 ACPI

- 继续以本机 `resource-map.csv`、`memory-map.csv`、原始 `/proc/device-tree` 和已推送 TDL/DSDT 候选为主线。
- 公开 DSDT 可作为 ASL 写法和 HID 命名对照，尤其是 UFS/USB/GPIO/SPMI 的 `_CRS` 结构；但写入本仓库前必须用本机 DT 重新核对地址、中断、资源跨度和 HID 来源。
- 下一轮可优先做：UFS/USB 候选 ASL 对比、GTDT memory-mapped timer 候选、官方 caihong overlay 与本机 `resource-map.csv` 差异表、GICR 布局 UEFI 门控；UART 地址归属已在官方 DT 源码层闭环，剩余 UEFI/物理串口验证。

### 阶段 1C：Mu-Silicium 诊断 UEFI

已新增 [`stage1c-uefi-diagnostic-plan.md`](./archive/stage1c-uefi-diagnostic-plan.md)，并在信息库归档 `evidence/73-stage1c-partition-lock-inventory.txt`。

- `Axiang-dev/uefi-caihong` 可作为工程结构参考：`Platforms/OnePlus/caihongPkg`、`Resources/Configs/caihong.toml`、`Resources/DTBs/caihong.dtb`、`.github/workflows/build.yml`、`scripts/build.sh`；其构建脚本固定 Mu-Silicium 提交 `3aa95a72d469234755e2bcf2841ec6c0e83863e9`，使用 Ubuntu 官方源和板级构建脚本。
- 该参考的 `caihong.toml` 使用 `0xA7100000/0x400000` FD、boot image header v4、gzip、追加 DTB；这些参数来自第三方 OPD2404/Android 15/16 基线，不能直接套到当前 ColorOS 17 混合基线。
- `Axiang-dev/uefi-caihong/Binaries/caihong` 与二进制补丁包含原厂/第三方版权二进制；未经许可和来源策略确认，不复制进本私有发布库。
- `yake1145141/caihong-uefi-bringup` 的 `docs/recovery.md` 可作为阶段 2 恢复流程清单参考；其 `docs/abl-memory-map.json` 中 `UEFI_FD=0xA7000000/0x400000` 等地址与 `Axiang` 的 `0xA7100000` 存在冲突，且不是本机 UEFI dump，只能作为待验证线索。
- 本项目仍坚持所有 UEFI/ACPI 构建走 GitHub Actions，不在本地或 VM 编译；第一版只做 Shell/GOP/内存地图/CPU/GIC/定时器/只读枚举诊断，不自动刷写、不创建 Release。
- 本机当前为 locked/user/verified 状态，`fastboot boot`、解锁、重启 bootloader 和刷写均属于阶段 2 授权门控；在用户单独授权前不执行。

### 阶段 1D：真机 PE 门控

- 公开工程同样强调优先 `fastboot boot`、备份、独立槽位、值守和 EDL/恢复路径；这与本项目安全门一致。
- 任何 `boot_a/b`、`uefi_a/b`、`uefisecapp_a/b`、GPT、UFS、`userdata`、`hyp_*`、`pvmfw_*`、`vm-bootsys_*` 写操作仍需单独明确授权。

## 5. 下一步只读核对清单

1. 优先读取 OnePlusOSS `sm8650_b_16.0.0_pad_pro` 分支的 `caihong_overlay_common.dtsi`、`caihong-23926/23976` overlay、`pineapple-pcie.dtsi`、`pineapple-qupv3.dtsi`、`msm-arm-smmu-pineapple.dtsi`，与本机 `resource-map.csv` 做地址/中断/GPIO/面板/触摸/USB-C/UFS/Wi-Fi/PCIe/SMMU 差异表。
2. 读取 `Osilvfe/linux@caihong-v7.3` 中 `sm8650-oneplus-caihong.dts` 与 `caihong_defconfig`，作为 mainline 视角交叉参考；不得用其覆盖官方 Android 分支或本机 DT。
3. 对比 `yake1145141/caihong-uefi-bringup` 的 `0002` ACPI 补丁与本项目 `acpi/tdl/`、`acpi/asl/DSDT.asl`，只提取方法学和待验证项，不复制二进制 AML。
4. 已阅读 `Axiang-dev/uefi-caihong/docs/HANDOFF.md`、`scripts/build.sh`、`caihong.toml`、`caihong.dsc`、`caihong.fdf` 与 `yake1145141/caihong-uefi-bringup/docs/recovery.md`，并形成 [`stage1c-uefi-diagnostic-plan.md`](./archive/stage1c-uefi-diagnostic-plan.md)；阶段 2 执行仍待单独授权。
5. UART 已在 DT 源码层定位为 `0x89c000`；后续只在 UEFI Shell/物理串口门控中验证 SPCR/DBG2，不再把 `0xa94000` 作为 caihong 调试串口候选。
6. 对 `OPD2404` 与 `OPD2513` 属性冲突，继续以 bootloader/UEFI/原厂固件和本机 DT 为准，不采用公开仓库型号描述覆盖真机证据。
