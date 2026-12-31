// caihong 诊断 UEFI — 板级内存映射（阶段 1C 骨架）
//
// 结构继承上游 Mu-Silicium giuliaPkg（同 SoC SM8650），数值按本机证据替换。
// 每条标注证据状态（PROJECT-STATE.md §2.5）：
//   dt-live        本机 /proc/device-tree 或 /sys 直接解析得到
//   dt-candidate   本机 DT 同构节点存在、数值未逐字节闭合
//   uefi-gate      第三方/上游布局一致，本机 UEFI 未验证（首版诊断目标）
// 简单大小声明（无基址）的保留区（linux,cma、non_secure_display_region）
// 无法映射，仅在此注明。
//
// 注意：{"Display_Reserved", ...} 名称被 SiliciumPkg SimpleFbDxe 按名定位，
//       改名会导致 GOP 失效。
//   活体轮 1（2026-12-19 fastboot boot DEBUG 包装镜像）：SecMain→PEI 链已验证
//   （面板日志通道活体输出 "Project Silicon ... / Firmware Version 4.0"），
//   PEI 内存表校验器 halted 于 PIL_Reserved 与 gpu_microcode 重叠——本表
//   遵循 ABL 时代粗粒度地图（第三方 yake1145141 自 xbl_config.img 提取的
//   41 区表同构），内核 DT 的细 carved 区不单列。
//   迭代 3.10（pad2-os 同设备 UEFI 树逐行比对后补齐）：DT 固定地址 carved 区
//   Cpusys_Vm/Adsp_Mhi/Global_Sync/TZ_Stat/QDSS/Mpss_Dsm/Mpss_Dsm2 全部
//   no-map、与现有行零重叠（活体轮 1 的重叠教训仅针对 PIL_Reserved 内部细区，
//   本批新增行均在其外）；高 DDR Ramoops/MemDump（size dt-live、地址内核
//   放置=dt-candidate）。HYP 0xE00000 经本机 DT + giulia 同 SoC 表双证。

#include <Library/MemoryMapLib.h>
#include <Library/PcdLib.h>

// 高段内存图（#157 机制保留；2026-12-31 按 ycccx/oneplus-pad-pro-woa 真机实测更新）：
//   iter3.75 曾把高段三行置 Reserv：Windows storufs 直址 DMA 够不到 >4GB 物理
//   地址（UFS 32-bit NoC 窗 -> Check Condition 0xc0000185，#114 修复链）。
//   iter3.81 已把 IORT 重写为合规表（SMMU-500 @0x15000000，UFS0 SID 0x60 ->
//   \_SB.UFS0），Windows storufs 走 SMMU 翻译 DMA，>4GB 高段可用。
//   真机实测（2026-12-30，ycccx/oneplus-pad-pro-woa，OPD2404）：Conv 后
//   Windows 11 可见内存 1.60GB -> 15.38GB，DWM/Explorer 稳定，无 Check
//   Condition、无 0x124 蓝屏——前提是 PIL_Reserved 同步收缩（见下，避开
//   TZ/XPU 保护的 gpu_microcode_region）。
//   PcdChPeModeTest=1（build-uefi 默认，高段内存图）-> 高段三行 Conv：PE
//   ramdisk >4GB 连续块（#135 死结解除）+ Windows 满高段；=0（hide_high_mem）
//   -> Reserv 保守退路。FixedAtBuild=编译期常量，本 BASE 库无运行时 PCD 依赖；
//   三行仅 MemoryType 字段换宏，其余字段/证据标注全不动。
#define CH_HIGHMEM_TYPE (FixedPcdGet8 (PcdChPeModeTest) ? Conv : Reserv)

STATIC
EFI_MEMORY_REGION_DESCRIPTOR
gMemoryDescriptor[] = {
  // Name, Address, Length, HobOption, ResourceType, ResourceAttribute, MemoryType, ArmAttribute

  // Register Regions（MMIO）
  {"IPC_ROUTER_TOP",      0x00400000, 0x00100000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-candidate
  {"SECURITY_CONTROL",    0x00780000, 0x00007000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-candidate
  {"QUP",                 0x00800000, 0x00300000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-live（含 0x89c000 qcom,qup_uart，evidence/16、26）
  {"SPMI_ARB_CORE",       0x0C400000, 0x00003000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-live（SPMI arb v2；APID 映射至 +0x2000+4*I；evidence/74 + pad2-os 同设备序列）
  {"SPMI_ARB_CFG",        0x0C42D000, 0x00001000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-live（owner 映射 @+4*I；evidence/74 SPMI arb）
  {"SPMI_ARB_OBS",        0x0C440000, 0x00021000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-live（observer 通道 0x20*APID + 状态/数据；pad2-os 同设备序列）
  {"PRNG_CFG_PRNG",       0x010C0000, 0x0000C000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-candidate
  {"CRYPTO0_CRYPTO",      0x01DC0000, 0x00040000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-candidate
  {"CLK_TCSR_TCSR_REGS",  0x01F00000, 0x00100000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-candidate
  {"PERIPH_SS",           0x08800000, 0x00100000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-candidate
  {"USB",                 0x0A600000, 0x00200000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-live（a600000.dwc3，docs §3.2）
  {"AOSS",                0x0B000000, 0x04000000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-candidate
  {"TLMM",                0x0F000000, 0x01000000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-live（docs §3.2 交叉验证）
  {"IMEM_Base",           0x14680000, 0x0002A000, NoHob,  MMAP_IO, INITIALIZED, Conv,   NS_DEVICE}, // uefi-gate
  {"IMEM_Cookie_Base",    0x146AA000, 0x00016000, AddDev, MMAP_IO, INITIALIZED, Conv,   NS_DEVICE}, // uefi-gate
  {"SMMU",                0x15000000, 0x00200000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-live（docs §3.2）
  {"APSS_HM",             0x17000000, 0x02000000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-candidate
  {"GCC",                 0x00100000, 0x00200000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // run#39 真机裁决：FAR=0x177004 翻译错误（未映射）；pad2-os 同设备表同值行；0x177004/0x177024 实由 APSS_HM 行（0x17000000/0x2000000）覆盖（audit C17 勘误）
  {"UFS",                 0x01D80000, 0x00040000, AddDev, MMAP_IO, UNCACHEABLE, MmIO,   NS_DEVICE}, // dt-live ufshc@1d84000 reg 0x1d84000/0x3000 + phy/ice/hwkm/mcq 五窗口（evidence/74）；pad2-os 同值行；适配器窗 0x1d84000-0x1d87000

  // DDR Regions（保留内存）
  {"HYP",                 0x80000000, 0x00E00000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN}, // dt-live gunyah_hyp_region（evidence/25、74；giulia 同 SoC 同值 0xE00000 双证；pad2-os 表误作 0x1200000 且与本行下条 cpusys_vm 重叠）
  {"Cpusys_Vm",           0x80E00000, 0x00400000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN}, // dt-live reserved-memory/cpusys_vm_region@80e00000 no-map（evidence/25 L416；reg=80e00000/400000；pad2-os 表缺本行）
  {"RSRV0",               0x816E0000, 0x00320000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, WRITE_BACK_XN},          // dt-live（acpi/memory-map.csv）
  {"XBL_DT",              0x81A00000, 0x00040000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_BACK_XN},          // uefi-gate
  {"XBL_Ramdump",         0x81A40000, 0x001C0000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN}, // uefi-gate
  {"AOP",                 0x81C00000, 0x000A0000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN}, // uefi-gate: run#44 live — read @0x81C00000 = synchronous external abort (XPU-protected, FAR/ESR evidence §AA); never scan
  {"UEFI_Log",            0x81CE4000, 0x00010000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN}, // dt-live botloader_mem（memory-map.csv）
  {"SMEM",                0x81D00000, 0x00200000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN}, // dt-live smem_region
  {"Adsp_Mhi",            0x81F00000, 0x00200000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN}, // dt-live reserved-memory/adsp_mhi_region@81f00000 no-map（evidence/25 L423；reg=81f00000/200000；pad2-os 表缺本行）
  {"PvmFw",               0x824A0000, 0x00100000, AddMem, SYS_MEM, SYS_MEM_CAP, Reserv, WRITE_BACK_XN}, // dt-live pvmfw_region
  {"Global_Sync",         0x82600000, 0x00100000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN}, // dt-live reserved-memory/global_sync_region@82600000 no-map（evidence/25 L58）
  {"TZ_Stat",             0x82700000, 0x00100000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN}, // dt-live reserved-memory/tz_stat_region@82700000 no-map（evidence/25 L116）
  {"QDSS",                0x82800000, 0x02000000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN}, // dt-live reserved-memory/qdss_region@82800000（evidence/25 L188；reusable shared-dma-pool，保守按 Reserv 不暴露给分配器）
  {"qlink_logging",       0x84800000, 0x00200000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN}, // dt-live qlink_logging_region
  // iter3.35：低段回收 #2——run#70 实证高段 Reserv 后 bootmgr 复发 0xc0000017
  //   （对照链：run#53 conv=440MB→0xc0000017；iter3.26 加 14.96GB→越过 ramdisk
  //   进 Check Condition；iter3.34 conv=1.18GB→0xc0000017 复发 ⇒ boot.wim 需求
  //   >1.18GB）。本行三段均 /proc/iomem "System RAM" 实测且与本表零重叠：
  //   84a00000-9affffff、a3180000-d4e22fff 两条 System RAM 行的表内空洞。
  {"LowGap_QLink_PIL",    0x84A00000, 0x07200000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN}, // iomem-live 84a00000-8bc00000（114MB，qlink尾-PIL头）
  {"LowGap_PIL_DBI",      0xA3180000, 0x02F80000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN}, // iomem-live a3180000-a6100000（48MB，PIL尾-DBI头）
  {"LowGap_Heap_Display", 0xD3A00000, 0x01423000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN}, // iomem-live d3a00000-d4e23000（20MB；d4e23000-d5100000 内核非 RAM 留空）
  // iter3.36：PIL 回收探针——run#71 conv≈1.36GB 仍 0xc0000017（wim≤1.3GB 用户
  //   实测）。理论分叉：bootmgr 需"总量"还是"单块连续≥wim"。本行把总量抬到
  //   1.74GB，最大连续块不动（仍 704MB）：修好=总量理论（且全 sub-4GB，UFS
  //   identity 通吃）；仍败=连续性理论→转 >4GB S2 identity 方案。PIL 区是 ABL
  //   装的 remoteproc 固件（modem/adsp）；fastboot boot 路径上 modem 不运行，
  //   即便 remotedma 破坏 wim 也只是完整性校验失败，无硬件损害——诊断性回收。
  {"PIL_Reserved",        0x8BC00000, 0x0F400000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN}, // iter3.36 探针回收；2026-12-31 收缩至 8bc00000-9b000000：原区间盖住 TZ/XPU 保护的 gpu_microcode_region@9b09a000，Windows 读取触发 0x124(P1=0x11) SEA 蓝屏（ycccx/oneplus-pad-pro-woa WHEA CPER 实测 PAR=9b09a000）；代价约 129MB 可用内存
  {"DBI_Dump",            0xA6100000, 0x00F00000, NoHob,  MMAP_IO, INITIALIZED, Conv,   UNCACHED_UNBUFFERED_XN}, // uefi-gate
  {"FD_Reserved",         0xA7000000, 0x00100000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK},             // uefi-gate
  {"UEFI_FD",             0xA7100000, 0x00400000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK},             // uefi-gate（4 MiB，与 caihong.toml 一致；giulia 为 3 MiB）
  {"Info_Blk",            0xA7601000, 0x00001000, AddMem, SYS_MEM, SYS_MEM_CAP, RtData, WRITE_BACK_XN},          // uefi-gate
  {"MMU_PageTables",      0xA7602000, 0x00003000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},          // uefi-gate
  {"Log_Buffer",          0xA7605000, 0x00008000, AddMem, SYS_MEM, SYS_MEM_CAP, RtData, WRITE_BACK_XN},          // uefi-gate
  {"UEFI_Stack",          0xA760D000, 0x00040000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},          // uefi-gate
  {"SEC_Heap",            0xA764D000, 0x0008C000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},          // uefi-gate
  {"Sched_Heap",          0xA76D9000, 0x00400000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},          // uefi-gate
  {"FV_Region",           0xA7AD9000, 0x00400000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},          // uefi-gate
  {"UEFI_RESV",           0xA7ED9000, 0x00127000, AddMem, SYS_MEM, SYS_MEM_CAP, BsData, WRITE_BACK_XN},          // uefi-gate
  // iter3.27：Kernel 槽回收——pad2-os 表里它是 Android boot Image 落点，
  // 本启动链（fastboot boot→FD）不加载 Android kernel；iomem-live 实测
  // a3180000-d4e22fff=System RAM 覆盖本段 → Conv（与 DXE_Heap 头端邻接）。
  {"Kernel_Slot",         0xA8000000, 0x10000000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},          // iomem-live RAM（iter3.27 回收）
  {"DXE_Heap",            0xB8000000, 0x1BA00000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},          // uefi-gate
  {"Display_Reserved",    0xD5100000, 0x02B00000, AddMem, MEM_RES, SYS_MEM_CAP, Reserv, WRITE_THROUGH_XN},       // dt-live splash_region（SimpleFbDxe 按名定位）
  // iter3.27：TZApps 收缩——iomem-live 显示真实 RAM 从 e1bb0000 起
  // （e1bb0000-ff7fffff=System RAM），原 0x1B000000 长度系 pad2-os 保守值，
  // 收缩至 0xD8800000-0xE1BAFFFF；尾段 0xE1BB0000-0xF37FFFFF 回收为 Conv
  // （与 OS_LowMem 头端邻接，合并出 ~476MB 低段最大连续块）。
  {"TZApps_Reserved",     0xD8800000, 0x093B0000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN}, // iomem-live 收缩（iter3.27）
  {"TZ_Tail",             0xE1BB0000, 0x11C50000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN},          // iomem-live RAM（iter3.27 回收）

  // ---- iter3.26：暴露设备真实 RAM（run#57 BSOD 0xc0000017 定案修复）----
  // 依据 2026-12-20 /proc/iomem "System RAM" 实测：SM8650 双段布局
  //   低段 0x80000000-0xFFFFFFFF、高段 0x880000000-0xBFFFFFFFF（16GB 机器）。
  // 此前仅 DXE_Heap 440MB 可用——FdtRamManagerLib invalid saved FDT（saved=0x0，
  // 1C 无 Sec handoff 态）使上游"DTB 解析高段"路线失效，高段 14GB 从未进内存图
  // → bootmgr ramdisk 必然 0xc0000017。j706f 参考表无高段行（其平台走 DTB 路线），
  // 本表按本机 iomem 直接声明。分段避开 iomem 非 RAM 空洞：
  //   0xFF800000-0xFFDFFFFF、0x8AF700000-0x8AFFFFFFF、0x8B5F00000-0x8BFFFFFFF。
  {"OS_LowMem",           0xF3800000, 0x0C000000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN}, // iomem-live e1bb0000-ff7fffff（保守自 TZApps 表尾起）
  {"OS_LowMem_Top",       0xFFE00000, 0x00200000, AddMem, SYS_MEM, SYS_MEM_CAP, Conv,   WRITE_BACK_XN}, // iomem-live ffe00000-ffffffff
  // iter3.37：高段恢复 Conv（回退 iter3.34）——run#70/71/72 三轮证据链闭环：
  //   giulia（440MB 全 sub-4GB）跑通其 PE → 总量非死因；iter3.36 conv=1.74GB
  //   仍 0xc0000017 → **bootmgr 需单块连续 ≥ wim（~1.3GB）**。sub-4GB 物理布局
  //   （PIL/TZApps/Display 横亘）撑不出 >704MB 连续块 → 高段 12.6GB 连续块是
  //   唯一来源。代价 = bootmgr ramdisk 会落 4GB+ → UFS identity DMA 过不了
  //   → 预期复发 Check Condition → iter3.40 给 UFS CB0 打 S2 L1 补丁（见
  //   PlatformSec.c 探针）。MMU 映射不变。
  // iter3.75 再翻 Reserv（测试对象改 **完整 Windows**，PE 因 wim 连续大块死
  //   0xc0000017 与此线无关）：giulia 440MB 全 sub-4GB PE 跑到 cmd + run#70-72
  //   时代 >4GB ramdisk 读=Check Condition 双证 → 32-bit 窗为实。本表高段隐藏
  //   后 Windows 可见 ~1.3GB 低段，Mm 非页池天然全在 <4GB → storufs 直址可行。
  //   #125 探针定案 GICR=HAL 0x20000 步进行走踩本机 0x171A0000 洞（RD 帧全活、
  //   布局 0x40000 非标），MADT 已回 #114 原 728B。
  //   【#157 PE 模式】PcdChPeModeTest=1 时本行三行分类翻 Conv（宏
  //   CH_HIGHMEM_TYPE）= iter3.26-3.74 已实证形态（run#85 PE 桌面同图）；
  //   产品默认 0 = 字节级不变。
  {"OS_HighMem_Lo",       0x880000000ULL, 0x02F700000ULL, AddMem, SYS_MEM, SYS_MEM_CAP, CH_HIGHMEM_TYPE, WRITE_BACK_XN}, // iomem-live 880000000-8af6fffff
  {"OS_HighMem_Mid",      0x8B0000000ULL, 0x005F00000ULL, AddMem, SYS_MEM, SYS_MEM_CAP, CH_HIGHMEM_TYPE, WRITE_BACK_XN}, // iomem-live 8b0000000-8b5efffff（取整至 8b5f00000）
  {"OS_HighMem_Hi",       0x8C0000000ULL, 0x33E5C0000ULL, AddMem, SYS_MEM, SYS_MEM_CAP, CH_HIGHMEM_TYPE, WRITE_BACK_XN}, // iomem-live 8c0000000-bfe5befff

  // 高 DDR 调试区（>4GB）：iter3.26 修正地址笔误 A→B（iomem-live 实测
  // bfe5c0000/bfe800000；原 0xAFE5C0000 系 pad2-os 表转录错位，位于高段中部，
  // 与 OS_HighMem_Hi 重叠会触发 PEI 校验器 halt——修正后与高段尾恰好邻接）。
  {"Ramoops",             0xBFE5C0000ULL, 0x00240000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN}, // iomem-live 地址+size dt-live evidence/25 L259
  {"MemDump",             0xBFE800000ULL, 0x01800000, AddMem, MEM_RES, UNCACHEABLE, Reserv, UNCACHED_UNBUFFERED_XN}, // iomem-live 地址+size dt-live evidence/25 L448
};

VOID
GetMemoryMap (
  OUT EFI_MEMORY_REGION_DESCRIPTOR **MemoryDescriptor,
  OUT UINT8                         *MemoryDescriptorCount)
{
  // Pass Data
  *MemoryDescriptor      = gMemoryDescriptor;
  *MemoryDescriptorCount = ARRAY_SIZE (gMemoryDescriptor);
}
