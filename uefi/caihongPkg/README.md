# caihongPkg — 诊断 UEFI 板级包（阶段 1C 骨架）

复制到 Mu-Silicium 树的 `Platforms/OnePlus/caihongPkg/` 后参与构建（`uefi/scripts/build.sh`）。全部文件为本项目新写或按 BSD-2-Clause-Patent 上游结构最小改写，无厂商专有内容。

## 逐文件说明

| 文件 | 作用 | 关键取值与证据状态 |
|---|---|---|
| `caihong.dsc` | 平台定义：包含 `LanaiPkg/LanaiPkg.dsc.inc`（→QcomPkg→SiliciumPkg 链，全开源），覆盖两个板级 Lib、Shell 库映射、SMBIOS/帧缓冲 PCD | `SOC_TYPE=2`（dt-candidate）；`PcdSystemMemoryBase=0x80000000`（dt-live，evidence/04）；帧缓冲 3000×2120×32（dt-lite，evidence/76）；栈基 0xA760D000（uefi-gate） |
| `caihong.fdf` | FD/FV 布局：`FD.SILICIUM_UEFI` + `FVMAIN_COMPACT`(Sec) + `FVMAIN` | FD 基址/大小由 `caihong.toml` 经 `build_uefi.py` 注入（uefi-gate 候选 0xA7100000/0x400000，上限 5 MiB 分区，evidence/73） |
| `DeviceBuild.py` | stuart 平台构建入口（包路径、作用域、必需子模块） | 必需子模块**不含**专有 `Binaries`；openssl 保留（SecureBoot 关闭时实际未用） |
| `Include/APRIORI.inc` | DXE 早期调度顺序（开源核心子集） | 参照 giuliaPkg 开源子集 |
| `Include/DXE.inc` | DXE 模块清单（开源） | SimpleFbDxe(GOP)、Shell、AcpiViewApp、dp 动态命令、USB 主机栈、Fat、BDS 等 |
| `Include/RAW.inc` | RAW 自由格式文件 | **空**（厂商 RAW 配置不入库；DTB 嵌入为迭代 2 门控项） |
| `Applications/CaiHongDiag/` | 只读诊断驱动（迭代 2）：开机自动运行（depex TRUE，FV 末尾），GOP/内存表/配置表运行时自检 + GIC/GICR/ITS、SMMU(apps/kgsl/ubwcp)、PCIe ECAM 枚举、TLMM、MDSS/DSI/USB/UFS/SPMI/UART 原始导出 | 屏幕分页轮播（约 14 秒，无需输入）；完整原始导出→`Display_Reserved+0x1C00000`（magic CHDD）；摘要→`UEFI_Log` 区（magic CHLG）；所有基址 dt-live/dtbo（见 docs/stage1a-sm8650-hardware-inventory.md） |
| `Library/MemoryMapLib/` | 板级内存/MMIO 地图（SimpleFbDxe 按名定位 `Display_Reserved`） | 见下表 |
| `Library/ConfigurationMapLib/` | 板级配置映射（CPU 数、Shell、显示线程等） | `NumCpus=8`（dt-live）；`EnableShell=1`；`EnableDisplayThread=1`（dt-candidate） |

## MemoryMapLib 证据状态摘要

- **dt-live**（本机 DT/sysfs 直接解析）：`HYP`(0x80000000/0xE00000)、`RSRV0`、`UEFI_Log`(botloader_mem)、`SMEM`、`PvmFw`、`qlink_logging`、`gpu_microcode`、`Display_Reserved`(splash 0xD5100000/0x2B00000)、`USB`(0xA600000)、`TLMM`、`SMMU`、`QUP`（含 0x89c000 UART）
- **dt-candidate**：`IPC_ROUTER_TOP`、`SECURITY_CONTROL`、`PRNG`、`CRYPTO0`、`CLK_TCSR`、`PERIPH_SS`、`AOSS`、`APSS_HM`、`EnableUfsIOC` 等配置项
- **uefi-gate**（上游 giulia/第三方布局一致，本机 UEFI 未验证）：`XBL_DT`、`AOP`、`PIL_Reserved`、`DBI_Dump`、FD/栈/堆/日志区（0xA7000000–0xA7FFFFFF）、`Kernel`、`DXE_Heap`、`TZApps_Reserved`、`IMEM` 等
- **不映射**：`linux,cma`（仅大小声明无基址）、`non_secure_display_region`（同上）
- 与 giulia 的差异：`HYP` 用本机 0xE00000（第三方工程曾用 0x1200000）；`UEFI_FD` 按 4 MiB FD 改为 0xA7100000/0x400000 并删除重叠的 `UEFI_FD_Reserved`

## 已知缺口（v1 编译通过但真机无效的链路）

厂商初始化驱动（EnvDxe/SmemDxe/ClockDxe/PmicDxe/SPMIDxe/UFSDxe/DisplayDxe/XhciDxe/ButtonsDxe/TsensDxe 等）在第三方工程里均为 `Binaries/` 预编译 .efi。本包**刻意不包含**它们（许可与来源策略）。因此 v1 镜像在真机上的面板、USB、存储、触摸、音频链路预期不工作——这正是诊断镜像要量化记录的缺口，而非隐瞒。

**迭代 2 起**：`CaiHongDiag` 驱动开机自动量化这些缺口——GOP 是否存活、帧缓冲是否复用 splash 区（`Display_Reserved`）、各子系统寄存器原始状态（MDSS/DSI 由 ABL 为 splash 已上电，可读），全程无输入通道需求（v1 无 USB 主机初始化/串口/触摸驱动，见上）。

## 产物与真机启动（迭代 2.2 起）

- CI 产物：`Mu-caihong-diagnostic-<sha>-<target>.img`（**BootShim + mkbootimg v4 包装的 Android boot image**，`fastboot boot` RAM 零写入启动用）+ 同名 `.fd`（原始 FD 引用）。
- 本机 ABL 活体要求 boot image **v4 头**（低版本头约 6 秒退回 fastboot）；BootShim 作 kernel、把 FD 复制到 0xA7100000 后跳转。
- 启动观察：屏幕分页巡游 9 节（GOP 自检 → 内存/配置表 → 安全段寄存器 → PCIe ECAM → 外设段 → 导出位置），全程无需输入。

## 门控（来自 stage1c 方案 §3.4）

静态 ACPI 候选（`acpi/tdl`、`acpi/asl`）在取得真机 UEFI dump（MADT/GICR/内存地图/PCIe 枚举/SPCR）之前**不嵌入**本镜像；`caihong.dsc` 的 `[Components]` 现声明 Shell 三件套与 `CaiHongDiag`（Mu 规则：FDF 引用的 INF 必须在 DSC 组件段声明），ACPI 表仍门控。
