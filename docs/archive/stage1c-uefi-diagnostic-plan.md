# 阶段 1C：诊断 UEFI 工程草案

> **已归档（2026-12-23 memory-bootstrap）**：1C 诊断 UEFI 工程草案，已执行完毕（iter1–3.8 真机迭代闭环）；后续进展与裁决见 `../PROJECT-STATE.md` §7 与 `../stage1c-real-device-evidence.md`。

> 日期：2026-12-18。
> 状态：**纸面方案与只读证据整理**。未本地构建、未克隆第三方 UEFI 工程到发布库、未刷写、未解锁、未执行 `fastboot boot`。
> 证据优先级：本机 ADB/`/proc`/`/sys`/`/proc/device-tree`、已授权导出镜像与本地解析结果 > UEFI/真机枚举 > OnePlusOSS 官方源码 > 第三方公开工程。

## 1. 本轮本机新增只读证据

原始证据已归档到私有信息库：`caihong-woa-info/evidence/73-stage1c-partition-lock-inventory.txt`，采集脚本为 `caihong-woa-info/scripts/collect-stage1c-partition-inventory.ps1`。该证据只读取属性、符号链接、`/proc`、`/sys` 和块设备大小，没有读取分区内容，也没有写入分区。

### 1.1 启动锁状态

| 证据 | 当前值 | 阶段 2 含义 |
|---|---|---|
| `ro.boot.flash.locked` | `1` | bootloader 处于锁定状态。 |
| `ro.boot.vbmeta.device_state` | `locked` | Verified Boot 设备状态为 locked。 |
| `ro.boot.verifiedbootstate` | `green` | 本机属性报告验证状态为 green；与 `/proc/cmdline` 中 `oplusboot.verifiedbootstate=orange` 的冲突仍保留，不能据此声称解锁。 |
| `ro.secure` / `ro.debuggable` / `ro.build.type` | `1` / `0` / `user` | 官方 user 构建；ADB root 来自 KernelSU 上下文，不等同于 bootloader 解锁。 |
| `ro.boot.slot_suffix` | `_b` | 当前活动槽位为 `_b`；阶段 2 测试必须显式选择槽位或使用 RAM 启动，不能默认覆盖 `_b`。 |

**关键门控**：当前不能把第三方工程中的 `fastboot boot Mu-caihong-*.img` 路径视为本机已可用。`fastboot boot`、`fastboot flash`、解锁 bootloader、重启进入 bootloader 都属于阶段 2 操作，必须先获得单独明确授权，并先完成备份、恢复路径和解锁影响确认。

### 1.2 关键分区大小与位置

扇区单位为 512 字节；`start_sectors` 来自 `/sys/block/<disk>/<partition>/start`，大小来自 `blockdev --getsize64`。

| 分区 | 设备节点 | 精确大小 | 起始扇区 | 阶段 2 备注 |
|---|---:|---:|---:|---|
| `uefi_a` | `sde1` | 5,242,880 B（5 MiB） | 48 | 当前 ColorOS 17 UEFI/ABL 链相关分区，未读取内容。 |
| `uefi_b` | `sde36` | 5,242,880 B（5 MiB） | 3,298,104 | A/B 备用槽。 |
| `uefisecapp_a` | `sde18` | 2,097,152 B（2 MiB） | 1,416,784 | UEFI 安全应用相关。 |
| `uefisecapp_b` | `sde53` | 2,097,152 B（2 MiB） | 4,714,840 | A/B 备用槽。 |
| `uefivarstore` | `sde78` | 524,288 B（512 KiB） | 7,604,056 | UEFI 变量存储；测试前应备份。 |
| `abl_a` | `sde10` | 1,048,576 B（1 MiB） | 839,728 | ABL 分区；第三方 OPD2404 资料中的大小不能套用到本机。 |
| `abl_b` | `sde45` | 1,048,576 B（1 MiB） | 4,137,784 | A/B 备用槽。 |
| `xbl_a` | `sdb1` | 6,291,456 B（6 MiB） | 48 | XBL 主分区。 |
| `xbl_b` | `sdc1` | 6,291,456 B（6 MiB） | 48 | XBL 备用 LUN。 |
| `hyp_a` | `sde5` | 8,388,608 B（8 MiB） | 20,528 | Gunyah hypervisor 相关；G4 前不读取内容。 |
| `hyp_b` | `sde40` | 8,388,608 B（8 MiB） | 33,185,84 | A/B 备用槽。 |
| `pvmfw_a` | `sde34` | 1,048,576 B（1 MiB） | 3,295,800 | protected VM firmware；G4 前不读取内容。 |
| `pvmfw_b` | `sde68` | 1,048,576 B（1 MiB） | 6,532,416 | A/B 备用槽。 |
| `boot_a` | `sde13` | 201,326,592 B（192 MiB） | 973,872 | 非活动槽；当前活动为 `_b`。 |
| `boot_b` | `sde48` | 201,326,592 B（192 MiB） | 4,271,928 | 当前活动槽；已有单独授权的只读导出。 |
| `init_boot_a` | `sde32` | 8,388,608 B（8 MiB） | 3,279,288 | 非活动槽。 |
| `init_boot_b` | `sde66` | 8,388,608 B（8 MiB） | 6,515,904 | 当前活动槽。 |
| `vendor_boot_a` | `sde24` | 201,326,592 B（192 MiB） | 2,527,792 | 非活动槽。 |
| `vendor_boot_b` | `sde59` | 201,326,592 B（192 MiB） | 5,825,848 | 当前活动槽。 |
| `dtbo_a` | `sde17` | 25,165,824 B（24 MiB） | 1,367,632 | 非活动槽。 |
| `dtbo_b` | `sde52` | 25,165,824 B（24 MiB） | 4,665,688 | 当前活动槽；已有单独授权的只读导出。 |
| `vbmeta_a` | `sde16` | 65,536 B（64 KiB） | 1,367,504 | 非活动槽。 |
| `vbmeta_b` | `sde51` | 65,536 B（64 KiB） | 4,665,560 | 当前活动槽。 |
| `vm-bootsys_a` | `sde21` | 563,200,000 B（约 537.1 MiB） | 1,425,488 | Gunyah VM 启动系统；G4 前不读取内容。 |
| `vm-bootsys_b` | `sde56` | 563,200,000 B（约 537.1 MiB） | 4,723,544 | 当前活动槽。 |
| `vm-data` | `sde80` | 34,226,176 B（约 32.6 MiB） | 7,605,136 | VM 数据分区。 |
| `vm-persist` | `sde81` | 125,829,120 B（120 MiB） | 7,671,984 | VM 持久化分区。 |
| `super` | `sda13` | 15,032,385,536 B（14 GiB） | 792,416 | 动态分区容器；未读取内容。 |

### 1.3 本机内存映射中的阶段 1C 线索

`acpi/memory-map.csv` 已从本机 `/proc/device-tree` 解析出以下保留/内存区域：

| 区域 | 本机 DT 地址/大小 | 阶段 1C 用途 |
|---|---:|---|
| `gunyah_hyp_region` | `0x80000000 / 0xe00000` | Gunyah hypervisor 静态内存线索；不能替代 UEFI 内存地图。 |
| `pvmfw_region` | `0x824a0000 / 0x100000` | protected VM firmware 区域；与第三方 ABL 地图中的 `PvmFw` 地址一致，但仍需当前 bootloader/UEFI 验证。 |
| `botloader_mem` | `0x81ce4000 / 0x10000` | bootloader 日志/保留内存候选。 |
| `smem_region` | `0x81d00000 / 0x200000` | SMEM 区域候选。 |
| `splash_region` | `0xd5100000 / 0x2b00000` | 显示 splash/保留区域；与第三方参考中的显示保留大小同量级，但不能直接作为 Windows 帧缓冲地址。 |
| `linux,cma` | 大小 `0x2000000`（32 MiB） | DT 声明 CMA；与 `/proc/meminfo` 的 `CmaTotal` 口径差异仍保留。 |

本机 DT 中没有直接给出第三方资料里的 `UEFI_FD=0xA7000000/0x400000` 保留项；`0xA7000000` 落在一个较大的 `/memory` 范围 `0xA3180000/0x31CA3000` 内。因此第三方 ABL 内存图中的 UEFI FD 地址只能作为参考，不能写入本项目 ACPI 或 UEFI 配置作为已验证事实。

### 1.4 本机运行时 sysfs 补充证据

信息库新增 `evidence/75-stage1c-sysfs-live.txt` 与 `evidence/76-stage1c-display-ufs-sysfs.txt`，均为只读采集：

| 子系统 | 本机运行时证据 | 阶段 1C 用途 |
|---|---|---|
| USB/Type-C | `/sys/class/usb_role/a600000.dwc3-role-switch` 与 `a600000.ssusb-role-switch`；后者 `role=device`；`/sys/class/typec/port0` 报告 USB PD 3.0、Type-C 1.3，port0-partner 无 PD 能力 | 确认 DWC3/SSUSB role switch 与 Type-C 控制器存在；UEFI 早期仍只做只读枚举/日志，不假设 Windows 驱动可直接接管 role/PHY。 |
| 显示 | DRM `card0-DSI-1` 为 connected/enabled，模式 `3000x2120x30/48/50/60/90/120/144vid`；`card0-DP-1` disconnected；无 `/sys/class/graphics/fb0`；`panel0-backlight` 为 raw，max=2047，采集时 `bl_power=4`、brightness=0 | 支持 GOP 目标分辨率和 DSI 面板存在；Android DRM 模式不能替代 UEFI GOP/DSI 初始化。 |
| 热 | `/sys/class/thermal` 有 80 个 zone，覆盖 CPU、GPU、DDR、camera、mdmss、skin、battery、USB、WLAN、PA 等 | 后期 ACPI 热区/温度保护候选；阶段 1C 不做热管理写操作。 |
| UFS | 平台设备 `/sys/bus/platform/devices/1d84000.ufshc` 存在；devlink 显示 UFS PHY `1d80000.ufsphy_mem`、Apps SMMU、TLMM、clock/regulator/interconnect 依赖；`/sys/class/ufs` 无常规节点 | 与 DT `ufshc@1d84000`、raw SPI 265→GIC297、Apps SMMU 映射一致；UEFI 阶段只做只读控制器/PCIe/MMIO 诊断。 |
| 电源 | `battery` status=Full、capacity=100、`voltage_now=4375000`；USB online，`voltage_now=5074000` | 仅记录当前供电状态；不把 Android power_supply 节点当作 UEFI/Windows 电源驱动证据。 |

## 2. 公开 UEFI 参考工程的可复用边界

### 2.1 `Axiang-dev/uefi-caihong`

已只读抓取 README、`Resources/Configs/caihong.toml`、`Platforms/OnePlus/caihongPkg/caihong.dsc`、`caihong.fdf`、`DeviceBuild.py`、`.github/workflows/build.yml` 和 `scripts/build.sh`。

可复用的是**工程方法和结构**：

- 基于 `Project-Silicium/Mu-Silicium`，`scripts/build.sh` 固定参考提交 `3aa95a72d469234755e2bcf2841ec6c0e83863e9`。
- GitHub Actions 使用 Ubuntu 官方软件源安装构建依赖；构建脚本克隆 Mu-Silicium、复制板级包和配置、执行板级构建并上传镜像。
- `caihong.toml` 记录 boot image header v4、gzip、追加 DTB、FD 基址/大小等板级打包参数。
- `caihong.dsc` 显示其使用 `LanaiPkg`、AArch64 CLANGPDB、GOP/帧缓冲、内存/栈地址和 `IortDtDxe` 等组件；ACPI 相关组件在该参考中被注释或未形成可启动 Windows ACPI 方案。
- `docs/HANDOFF.md` 记录了 DEBUG 日志、GOP、按键进入 BDS、`fastboot boot` 内存启动和驱动补丁等踩坑过程。

不能直接复用的内容：

- `Binaries/caihong/` 中的原厂 `.efi`/驱动和 9 个二进制补丁包含第三方或原厂版权二进制；未经许可和来源策略确认，不复制进私有发布库。
- 其 `caihong.toml` 的 `0xA7100000/0x400000`、Android 16 补丁版本、DTB 和 boot header 参数来自第三方 OPD2404/Android 15/16 基线；本机当前是 ColorOS 17 混合基线，不能直接照抄。
- 第三方 README 声称可进入 BDS 菜单，不等于本项目设备已复现，也不等于 Windows ARM 可启动。

### 2.2 `yake1145141/caihong-uefi-bringup`

已只读抓取 README、`docs/bringup-log.md`、`docs/recovery.md`、`docs/abl-memory-map.json` 和目录清单。

可复用的是**失败地图、恢复流程和待验证项**：

- `docs/recovery.md` 明确把 `fastboot`、EDL、刷写和真机启动列为阶段 2 操作，并强调先备份、先确认恢复路径；该文档自身声明未在其设备上执行这些操作。
- `docs/abl-memory-map.json` 提供 `UEFI_FD=0xA7000000/0x400000`、`PvmFw=0x824A0000/0x100000`、`Display_Reserved=0xD5100000/0x2B00000` 等参考地址；这些值与本机 DT 的部分保留区域同量级，但不是本机当前 bootloader 的 UEFI 内存地图。
- `docs/bringup-log.md` 后半部分包含第三方真机/测试叙述，和 `recovery.md` 的“未连接设备”边界存在口径冲突；本项目只把它当作第三方记录，不作为本机事实。
- 该工程使用的是已解锁 OPD2404 环境；本机当前为 locked/user/verified 状态，解锁策略和 `fastboot boot` 可行性必须重新确认。

### 2.3 上游 Mu-Silicium `giuliaPkg` 对照

已只读抓取 `Project-Silicium/Mu-Silicium` 的 `Platforms/OnePlus/giuliaPkg` 与 `Silicon/Qualcomm/LanaiPkg`：

- `giuliaPkg` 是 SM8650 平台的 OnePlus Ace 5 / 13R 板级包，`giulia.dsc` 使用 `SOC_TYPE=2`、`LanaiPkg/LanaiPkg.dsc.inc`，声明 8 核、GICD `0x17100000`、GICR `0x17180000`，帧缓冲为手机分辨率 `1264x2780`；ACPI 表组件在该上游包中被注释，仅启用 `IortDtDxe`。
- `giuliaPkg/Library/MemoryMapLib/MemoryMapLib.c` 中的 `RSRV0=0x816E0000/0x320000`、`XBL_DT=0x81A00000/0x40000`、`AOP=0x81C00000/0xA0000`、`UEFI_Log=0x81CE4000/0x10000`、`SMEM=0x81D00000/0x200000`、`PvmFw=0x824A0000/0x100000`、`Display_Reserved=0xD5100000/0x2B00000`、`TZApps_Reserved=0xD8800000/0x1B000000`、`TLMM=0xF000000/0x1000000`、`SMMU=0x15000000/0x200000`、`APSS_HM=0x17000000/0x2000000` 与本机 DT 保留区/MMIO 高度同构。
- 同一文件的 `UEFI_FD=0xA7100000/0x300000`、`FD_Reserved=0xA7000000/0x100000`、`UEFI_FD_Reserved=0xA7400000/0x200000`、`DXE_Heap=0xB8000000/0x1BA00000` 等是 giulia/上游 UEFI 布局；`yake` 的 `abl-memory-map.json` 与该文件高度一致，说明第三方地图很可能来自该上游板级包，而不是 caihong 本机 UEFI dump。
- `giuliaPkg/Library/ConfigurationMapLib/ConfigurationMapLib.c` 包含 `EnableShell=1`、`NumCpus=8`、`EnableUfsIOC=1`、`UfsSmmuConfigForOtherBootDev=1`、`EnableMultiThreading=1` 等配置；这些可作为配置项清单参考，但不能直接当作 caihong 当前 ColorOS 17 bootloader 的运行配置。

结论：阶段 1C 应优先把上游 `giuliaPkg`/`LanaiPkg` 作为结构和构建方法参考，而不是把 `Axiang-dev/uefi-caihong` 的二进制或第三方 AML 直接入库。caihong 是平板 `3000x2120`、不同面板/触摸/音频/传感器和 ColorOS 17 混合基线，必须用本机 DT、`memory-map.csv`、`/proc/iomem`、`/proc/interrupts` 和未来 UEFI dump 修正内存、显示、UFS、USB、SPMI、GPIO、PCIe/SMMU 配置。

## 3. 阶段 1C 交付草案

### 3.1 仓库结构

计划在发布库新增：

```text
uefi/
  README.md
  caihongPkg/
    README.md
    caihong.dsc
    caihong.fdf
    DeviceBuild.py
.github/workflows/build-uefi.yml
```

第一版只建立**可审计的诊断 UEFI 工程骨架和 Actions 构建流程**，不复制第三方专有二进制，不生成 Release，不自动刷写。上游 `Project-Silicium/Mu-Silicium` 的 `giuliaPkg`/`LanaiPkg` 仅作为结构、DSC/FDF、MemoryMapLib/ConfigurationMapLib 和 Actions 集成参考；若复用 BSD 许可代码，必须保留许可与归属，优先按本机证据重写最小板级适配。

### 3.2 GitHub Actions 约束

- 所有 UEFI 编译只在 GitHub Actions 执行；本地和 VM 不跑构建。
- Actions 使用 Ubuntu 官方源安装 `build-essential`、`python3`、`git`、`curl`、`jq`、`nasm`、`uuid-dev` 等官方包；构建步骤不替换为国内镜像。
- 固定 Mu-Silicium 提交和板级包版本；workflow 先以 `workflow_dispatch` 手动触发，路径过滤可在骨架稳定后再开启。
- 产物命名为 `Mu-caihong-diagnostic-<short-sha>.img`，上传 artifact 并记录 SHA256；不自动发布 Release。
- 镜像说明必须标注：**未在本机验证、禁止直接刷入、`fastboot boot` 仍需阶段 2 授权**。

### 3.3 第一版诊断范围

第一版诊断 UEFI 只要求以下只读/内存运行能力：

1. UEFI Shell 与串口/文件日志；
2. GOP 帧缓冲和基础显示输出；
3. UEFI 内存地图、CPU/MPIDR、PSCI、GIC/GTDT/架构定时器诊断；
4. PCIe、UFS、USB、SMMU/ITS 的只读枚举或日志；
5. 导出 UEFI 内存地图、ACPI 表、GICR/GICD/ITS、PCIe ECAM 和串口信息到文件/串口。

第一版不做：

- 不自动安装或覆盖 `uefi_a/b`、`abl_a/b`、`boot_a/b`；
- 不写入 GPT、UFS、`userdata`、`vm-*` 或 `hyp/pvmfw`；
- 不把静态 ACPI 候选伪装成可启动 ACPI；
- 不集成未验证的 Windows 驱动或专有二进制。

### 3.4 ACPI 集成门控

现有 `acpi/tdl/*.tdl`、`acpi/asl/DSDT.asl` 和 `acpi/candidates/*.csv` 继续作为静态候选。UEFI 诊断镜像取得真机 dump 后，才允许：

- 用 UEFI MADT/GICR `GICR_TYPER` 修正 CPU MPIDR、GICR 基址/stride 和 ITS；
- 用 UEFI 内存地图修正 FADT/MCFG/DSDT 窗口和保留内存；
- 用 UEFI PCIe 枚举修正 MCFG、IORT、DSDT `_CRS/_PRT`；
- 用 SPCR/DBG2 或物理串口验证 `0x89c000` 调试 UART；
- 决定是否把 ACPI 表嵌入诊断 UEFI 或通过 UEFI Shell/启动加载器传递。

## 4. 进入阶段 2 前仍需用户明确决策

阶段 2 不是“继续收集信息”的自然延伸；以下动作均需单独授权：

1. 是否允许执行 `adb reboot bootloader` 并在 bootloader 中运行只读 `fastboot getvar all`；
2. 当前 locked bootloader 是否存在官方/可接受解锁路径；解锁是否会清空数据、影响保修或触发反回滚；
3. 是否授权备份 GPT、`uefi_a/b`、`uefisecapp_a/b`、`uefivarstore`、`abl_a/b`、`xbl_a/b`、`hyp_a/b`、`pvmfw_a/b`、`boot_a/b`、`init_boot_a/b`、`vendor_boot_a/b`、`dtbo_a/b`、`vbmeta_*`、`vm-bootsys_a/b` 等关键分区；
4. 是否确认当前 ColorOS 17 基线可用的 EDL/firehose 或其他救砖路径；第三方 OPD2404 恢复资料不能证明本机可用；
5. 若 `fastboot boot` 可用，是否接受 RAM 启动测试；若不可用，是否允许在非活动槽 `_a` 做受控刷写测试；
6. 是否准备物理串口、USB 抓日志、值守和回滚时间窗口。

## 5. 下一步只读工作

1. 继续从本机 `resource-map.csv`、`memory-map.csv` 和已导出 DTBO 提取 UFS/USB/TLMM/SPMI/MDSS 的静态候选，不依赖第三方源码覆盖本机证据。
2. 起草阶段 2 只读备份命令清单和校验流程，但不执行。
3. ~~起草 `uefi/caihongPkg` 骨架与 `build-uefi.yml` 方案~~ → **已落地（2026-12-19，本地 commit，未推送）**：`uefi/`（README、scripts/build.sh、Resources/Configs/caihong.toml、caihongPkg 全套）+ `.github/workflows/build-uefi.yml`。与草案的偏差：① 输出用 `[payload] type="raw"` 原始 FD（`Mu-caihong-diagnostic-<sha>.fd`），boot 镜像打包（BootShim/mkbootimg）推迟到阶段 2；② 纳入 UEFI Shell 核心 + AcpiViewApp + dp 动态命令（Mu_Basecore 的 ShellPkg 是精简核心，无内置 Level 命令集）；③ v1 无物理串口（0x89c000 是 GENI `qcom,qup_uart` 非 16550，厂商 SerialDxe 为二进制）；④ `DeviceBuild.py` 的 RequiredSubmodules 刻意剔除专有 `Binaries` 子模块；⑤ 补 `caihongPkg/caihong.dec`（Mu 包发现锚点：edk2-pytool-library `GetContainingPackage()` 只认直接含 `.dec` 的目录，缺它则 DebugMacroCheck 插件 PreBuild 崩溃——run#1 失败根因；上游 giulia.dec 为 0 字节占位，本库用最小有效声明）；⑥ DXE.inc 补 HiiDatabaseDxe+EmbeddedMonotonicCounter（Extra.fdf.inc 链引入的 SetupBrowserDxe/MsBootPolicy/BootManagerMenuApp 依赖 HII 协议）；⑦ build.sh 子模块初始化加 `--recursive`（Mu_Basecore 自带 9 个开源子模块，BaseTools BrotliCompress 编译需要）。run#1（98b3bff）PreBuild 失败已按⑤⑥⑦修复并推 main，run#2 已触发。后续迭代实录：run#2 F001 Shell.inf 未入 DSC 组件段 → run#3 DSC 组件误带 FDF 式 `INF` 前缀（解析器把 "INF" 当路径）→ **run#4（`1061cb6`）RELEASE_CLANGPDB 构建全绿**：SILICIUM_UEFI.fd 4194304 bytes（恰 4MiB）、Mu-caihong-0.bin sha256 `1faa8a22…ec922`、artifact `Mu-caihong-diagnostic-1061cb6….zip` 974KB（LZMA 正常），端到端约 3.5 分钟。⑧ 偏差补充：DSC `[Components]` 以裸路径补声明 Shell 三件套（Mu 规则：FDF 引用 INF 必须在 DSC 组件段声明；链上 inc 已覆盖其余全部模块）。⑨ 迭代 2（run#5 起）：新增 `caihongPkg/Applications/CaiHongDiag` 只读诊断驱动——v1 无输入通道（USB 主机/串口/触摸初始化均厂商二进制专属），故 depex=TRUE 自动运行、FV 末尾排序；GOP/内存表/配置表运行时自检 + GIC/GICR/ITS/SMMU/PCIe ECAM/TLMM/MDSS/DSI/USB/UFS/SPMI/UART 只读导出；屏幕分页轮播 + `Display_Reserved+0x1C00000`（CHDD）+ `UEFI_Log`（CHLG）双内存导出；workflow 增 `target` 输入（RELEASE/DEBUG）并修复 BUILDLOG artifact 路径。⑩ 迭代 2.1（run#8）：活体验证轮 1 后修正——PCIe ECAM 0x60100000→0x60300000（/proc/iomem）、BT UART SE1→SE2/0x898000（ttyHS0，BT HAL fd 实证）、新增控制台 0x89c000 窗口、SE1 改标 pogo。⑪ 迭代 2.2（run#10 起）：产物从 raw FD 改为 BootShim+mkbootimg **v4 boot image**（`Mu-caihong-0.img`）——活体轮 1 实证本机 ABL 的 fastboot boot 只接受 v4 头（宿主自动包装的低版本头约 6 秒退回 fastboot，第三方 bringup 同证）；BootShim（Mu-Silicium 树内 vendored 目录，非子模块）作 boot image kernel 并把 FD 复制到 0xA7100000 后跳转；`caihong.toml` 以 `[boot_shim]+[boot_image_kernel](gzip,append_dtb=false)+[boot_image](header_version=4)` 替换 `[payload] raw`；workflow 产物增 `.img`。①处「boot 镜像打包推迟到阶段 2」由此提前关闭。⑫ 真机 fastboot 轮次（2026-12-19）：v4 包装链活体打通（BootShim→FD→SecMain→PEI，DEBUG 面板日志证实）；PEI 内存表校验器 halt 于 MemoryMapLib 的 PIL_Reserved 与 gpu_microcode 重叠（细 carved 区误单列）——迭代 3.1 删细区条目（`d0e6398`），原则=UEFI 时代表遵循 ABL 粗粒度地图（yake 41 区同构），内核 DT 细区不单列。
