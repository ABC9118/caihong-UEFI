# Stage 2B — staged ACPI 表审计 + batch-1 补丁（2026-12-20）

> 背景：`uefi/caihongPkg/AcpiTables/` 的 MADT/FADT/GTDT/MCFG/DSDT 是 stage1c 时代 staged 但 content-gated 的表（caihong.fdf 的 AcpiTablesDxe 接线仍注释态，stage1c §3.4 门未解除）。giulia 归档（同 SoC SM8650、同表族）实证了 7 处表错误 —— 趁 gate 未 lift，全部审计完毕并修补。

## 审计方法

字节级解析（node 脚本，对照 giulia 修正表 + 其 facptool.c/apictool.c 源码语义）+ 本机 stock DTB（tools/dtb/caihong.dtb，同设备 OEM 提取）+ Android 侧 /proc/iomem、/proc/cmdline 交叉验证。

## 发现与处置（batch-1 补丁已应用到仓库表文件）

| 表 | 发现 | 处置 |
|---|---|---|
| MADT | GICC×8：UID 0-7 有序、flags=0x1 enabled、per-CPU GICRBase 0x17180000+n*0x40000、MPIDR 0/100../700 —— **与 giulia 最终修正版逐字段同值**（giulia 的 UID 全 1 坑我们天然避开）；GICD 0x17100000 v3 ✓；ITS 0x17140000 在表。**但多带一个 discoveryLen=8 的 GICR discovery 结构**（giulia 用 `apictool strip 0x0E` 删除——per-CPU GICRBase 已由 GICC 携带，discovery 结构冗余且其 len=8 为生成器 bug） | 已删 GICR 结构：744→728B（与 giulia-final 恰好同长），长度+校验和修复 |
| FADT | flags 字段在此表族位于 **0x70**（giulia facptool 实证偏移）；原值 0x00101000（HW_REDUCED bit20 已置 ✓，但 bit12 杂散、LP_S0 bit21 未置）；ARM_BOOT_ARCH@129=0x0001 | flags→**0x00300000**（giulia-final 态：HW_REDUCED+LP_S0），ARM_BOOT_ARCH→**0x0002**（其 fix_fadt 目标），校验和修复 |
| GTDT | 原 88B 为全零 stub（仅 4 对 gsiv/flags + 零）——Windows 架构定时器信息缺失 | **整体替换为 giulia 156B 修正表**（同 SoC：gsiv 29/30/27/26、flags=4 always-on、CNTControlBase=-1；**GTDT 无看门狗结构**——0x17423C00=GT block 基址 0x17420000+0x3C00 的硬件定时器帧区，非 GTDT 看门狗块。2026-12-25 审计字节级勘误） |
| MCFG | 提交件 60B=36B 头+8B 零+16B 移位条目@44（双解码：spec@36=addr 0x0/bus 16-96 语义坏；移位@44=意图 addr 0x60100000/seg0/bus 0-255——「bus 0-0 字节保留」无任何解码支持，乃误读）。返工 52B=36B 头+16B 条目@36：ECAM 0x60100000/seg0/**bus 0-0**（活体 DT pcie0 reg conf=0x60100000/0x100000=1MiB=1 bus 逐字；候选 CSV dt-live/上游 dtsi 审计/12-20 iomem 时代结论三证同）；bus 0-255 扩展=门控解除时活体 ECAM 探针（读 bus1 槽 0x60110000）通过后裁定（过配=映射无背书内存=run#30 同步异常类，欠配=安全失败，取欠配） | 暂不打包（ECAM 上电门控，run#30） |
| DSDT | 最小 CPU-only（686B，8×ACPI0007 + 3 _CRS） | 维持；batch-2 替换见下。**2026-12-25 审计注**：现役提交件 DSDT.aml=353B giulia 骨架（无 UFS0），构建时由 build.sh 现场编译 acpi/asl/DSDT.asl（456B，8CPU+UFS0）覆盖——REPORT BUG-3；预工作已回填 456B 构建产物为提交件 |

## batch-2（stage-3 开局）：DSDT 骨架已 staged

`acpi/asl/DSDT.asl`（2026-12-25 勘误：原记路径 tools/acpi/DSDT_caihong.asl 未入库，真源=acpi/asl/DSDT.asl）—— 地址全部 dt-live：

- **UFS0** QCOM24A5 @0x01D84000/0x3000，**GSI 297**（SPI 265+32 标准映射）。注：giulia 表族用 0xE9(=233=SPI-32) 是未经验证的调查值——其 Windows 从未跑到驱动绑定；标准 GSI=SPI+32。
- **PCI0** PNP0A08：ECAM 0x60100000/0x100000（bus 0-255，与 MCFG 一致）、_CBA 0x60100000、下游窗口 IO 0x60200000/1MB + mem 0x60300000/61MB（DT ranges = iomem 标签窗 60300000-63ffffff）。**run#30 时代探的 0x60300000 是下游内存窗不是 ECAM——ECAM 争论终结**。INTx 遗留线 SPI 140→GSI 172（MSI 141-148 主力）。
- **WCN7850**：DT 内嵌 `pci17cb,1107` 节点（bus1 dev0）——PCI 原生功能，Windows 经 PCI0 枚举，**无需 DSDT 节点**；qcwlan _DSM 由驱动包提供。
- **SMMU** PNP0C02 QWordSpace 0x15000000/0x1000000（giulia 形状；DT reg 仅 0x100000 覆盖 GR0/GR1，CB 帧延伸更远）。
- **GIO0** TLMM QCOM2501 @0x0F100000/0x300000（dt-live；注意 UEFI 内存表的粗粒度行 0x0F000000/0x1000000 是其超集），SPI 208→GSI 240。
- Deferred：MDSS/DSI（固件 GOP 路线，rm9 配方）、GPU（无公开 A750 KMD；rm9 无 GPU 桌面实证）、DWC3、SPMI/PMIC 电池、触摸 NF NT36532（Sharky NovatekTouch donor 同族）、UART（NTDBG-over-USB 替代，WOA-Project lanai 文档）。

编译：**acpica 20261217 起 GitHub release 不再提供 Windows iasl 二进制**（资产全 Unix ELF；本机无 WSL/local iasl）——DSDT 编译走 CI（build-uefi.yml 加 iasl 步骤，batch-2 使能时做）或本地 Linux。

## batch-3（stage-3）：IORT + SSDT + errata

- `tools/acpi/ref-IORT.aml`（sheng，4436B，17 节点：ITS×2/SMMUv3×2/SMMUv2×11/SMMUv1×1）作结构 donor；giulia 归档记录过未处理 SMMU context fault（SID 0x1c00）——我们的 [5c] Sec 快照（iter3.31）给地面真值。
- `tools/acpi/ref-SSDT` ＝ sheng 的 SSDT_Sheng.asl（GPU0 QCOM0740/PERF/TPL0 NVTK36532/KBD0 NANO8030/WCN0 QCOM7850/RES0/PCI0/AUD0/PWR0）作设备节点 donor（SM8550→SM8650 改写）。
- `ref-APIC_NoIts.aml`（708B）= sheng 的无 ITS MADT 变体（GICC 与我们同构）。
- **errata 绑定（必改）**：`LanaiPkg.dsc.inc HAS_ACTLR_EL1_UNIMPLEMENTED_ERRATA = 1` → **0**（giulia 实证的 Windows 多核死锁根因；我们 pinned Mu 3aa95a7 同为错误值 1；同族 AMCNTENSET0_EL0、GIC_V3_WITHOUT_IRM 一并审计）。对 PE 阶段无影响，stage-3 内核前必改。

## gate-lift 检查单（stage1c §3.4 解除时）

1. caihong.fdf 取消 AcpiTablesDxe 注释（giulia 模式：直装表，绕过自卸载的 AcpiPlatformDxe——其 "start failed: 00000001" 自卸载良性但表安装时机不稳）。
2. DSC errata=0 同批（若 batch-1 与 gate-lift 不同批则拆开发）。
3. rebuild → 巡游 [3c@EoD] 应见 RSDP/XSDT 行走成功 + MADT GICC 计数 8 + 表清单含 GTDT/MCFG/IORT（batch-3 后）。
4. 照片标记：`---------- PHOTO: [3c@EoD] ----------`（ShotTag 已覆盖）。

## 关联证据

- 审计脚本/字节级对照：本次会话 node 解析器（acpi-parse.js / fadt-madt-audit.js / acpi-batch1-patch.js，$TEMP/qwenwork——必要时进 tools/acpi/）。
- giulia 归档工具语义：facptool.c（OFF_FLAGS=0x70, HW_REDUCED=bit20, LP_S0=bit21）、apictool.c（GICC 0x0B len 80/82、GICRBase@0x3C、MPIDR@0x44、strip 0x0E）。
- 本机 DTB 关键节点：tools/dtb/caihong.dtb（pcie0/1、ufshc、iommu@15000000、pinctrl@f100000、gpu@3d00000、display-subsystem、pci17cb,1107 WCN、novatek,nt36532-ts）。
