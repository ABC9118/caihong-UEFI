# 验证矩阵 — caihong（SM8650）未闭合项总清单

> 状态（2026-12-19 活体轮次后）：**A/B/C/D 组与 E/F/G 大部经 adb root 只读验证活体闭合**（见 `docs/stage1c-real-device-evidence.md`）。剩余需 UEFI 侧（fastboot boot 诊断固件）或阶段 2 授权。每项标注：状态（live-closed / uefi-gate / pending）、验证方法、阶段门。

## A. 显示（优先级 1）

| ID | 项 | 状态 | 备注 |
|---|---|---|---|
| V-DISP-1 | GOP 存活（SimpleFbDxe 复用 splash 帧缓冲）| **live-closed**（run#21 巡游第 1 页：`GOP: ALIVE` + 帧缓冲基址 MATCH）| Display_Reserved 活体已确认（iomem d5100000-d7bffffF + FDT splash_region cont_splash_region）|
| V-DISP-2 | 帧缓冲基址 0xD5100000 | **live-closed**（内核侧 + UEFI 侧 run#21 GOP framebuffer base MATCH）| 活体 splash 区精确匹配；诊断固件第 1 页对照一致 |
| V-DISP-3 | 方向/stride | **live-closed** | 面板原生 2120×3000 竖屏；系统逻辑 3000×2120 横屏（installOrientation ROTATION_270）→ PCD 3000×2120 决策正确 |
| V-DISP-4 | MDSS/DSI 寄存器值 | **pending**（外设窗口 iter3.6 起暂缓，双证纪律分批验证）| 机制活体（ESD error-flag 每 2s 读取）；寄存器数值由诊断固件第 6 页导出 |
| V-DISP-5 | 背光 KTZ8866 | **live-closed（路径）** | bl_ctrl_external + bl-use-ktz8866-ic-ctrl；panel0-backlight 绑 mdss_mdp（MDP 框架），max 2047；KTZ8866×2 在 i2c@a88000/@a98000 |
| V-DISP-6 | 面板初始化序列 | **live-closed（时序）** | 时序全活体（clockrate 1254876800、porches、DSC 750×20 v1.2）；完整 on/off 命令序列在 FDT（迭代 3 交叉核对）|
| V-DISP-7 | vfb cmdline | **live-closed** | `video=vfb:640x400,bpp=32,memsize=3072000` 活体确认；内核无 /sys/class/graphics（纯 DRM）|

## B. 触摸（优先级 2）

| ID | 项 | 状态 | 备注 |
|---|---|---|---|
| V-TOUCH-1 | novatek nf_nt36532 主触摸 | **live-closed** | status=okay；SPI0/SE1；IRQ162/RST161/CS51（fixup 后活体值）；10 指；21200×30000；fw 内嵌 DT（noflash）|
| V-TOUCH-2 | goodix 角色 | **live-closed** | 活体 status=disabled（本 SKU 未 probe）；模块 loaded 无设备 |
| V-TOUCH-3 | 触摸 GPIO 162/161/51 | **live-closed** | FDT fixup 后数值与 1A 一致 |
| V-TOUCH-4 | 互斥变体结构 | **live-closed** | 同 SPI 同 GPIO 双控制器节点，活体仅 novatek okay |
| V-TOUCH-5 | Trusted Touch qts | **live-closed（DT）** | vm_mode/pvm/primary + vm-gpio-list=[48,49,50,51,161,162]；pvmfw 活体区 0x824a0000 |

## C. 蓝牙 / WLAN（优先级 3）

| ID | 项 | 状态 | 备注 |
|---|---|---|---|
| V-BT-1 | BT=UART H4 | **live-closed** | hci_uart+btqca(0.1) loaded、hci_uart_qca 绑定、fw BTFW.HAMILTON.2.0.1-00265-PATCHZ-1.62251.12.95457.2 |
| V-BT-2 | BT UART 归属 | **live-closed（已修正）** | **ttyHS0 = SE2/0x898000**（BT HAL fd 11 实证）；1A 的 SE1 候选作废（SE1=pogo ttyHS5）|
| V-BT-3 | BT/WLAN enable GPIO | **live-closed** | bt-en GPIO17、wlan-en GPIO16、sw-ctrl GPIO18/19（FDT 活体）|
| V-BT-4 | combo 17CB:1107 | **live-closed** | 0000:01:00.0 cnss_pci；ECAM 活体 0x60300000（1A 候选 0x60100000 已修正）；RC 桥 17CB:0113 @00:00.0 |
| V-BT-5 | 固件路径 | **live-closed** | cmdline firmware_class.path 含 kiwi_v2；kiwi_v2 目录活体 |
| V-BT-6 | BT 音频卸载 | **live-closed（属性）** | sound 卡 qcom,wcn-bt；a2dp offload supported |

## D. 按键

| ID | 项 | 状态 | 备注 |
|---|---|---|---|
| V-KEY-1 | 音量上=resin code 115 | **live-closed** | pmic_resin event2 |
| V-KEY-2 | 音量下=pm8550 GPIO6 code 114 | **live-closed** | gpio-keys event0；DT 节点名 "vol_up" 为命名误导 |
| V-KEY-3 | 电源=pwrkey code 116 | **live-closed** | pmic_pwrkey event1 |
| V-KEY-4 | Windows 侧键映射 | **未验证**（阶段 3）| PMIC 驱动 resin→VOLUP/GPIO6→VOLDN 映射待 Windows 侧确认 |
| V-KEY-5 | pogo folio | **live-closed** | ttyHS5（DT tty-name-string）、GPIO14/137/100、触摸板 2764×1630、键盘名 3 个、BLE Pencil 已连 |

## E. UEFI / ACPI / 内存映射

| ID | 项 | 状态 | 备注 |
|---|---|---|---|
| V-UEFI-1 | FD 布局 0xA7100000/4MiB | **live-closed**（run#17 FV Hob 0xA7100000-0xA74FFFFF + 多轮 fastboot boot 接受）| 内核 iomem 无此区（ABL 释放）；BootShim 复制 FD 到 0xA7100000 后跳转 |
| V-UEFI-2 | MemoryMapLib 全表 | **live-closed（巡游侧）** | 表值迭代 3.1 起按证据 §E 活体回填（含高地址 RAM 0x880000000+ 与新 reserved 区）；run#21 第 2 页打印通过 |
| V-UEFI-3 | ConfigurationMapLib | **live-closed**（run#21 第 3 页全表打印通过）| 诊断固件第 3 页打印全表 |
| V-UEFI-4 | IORT 候选 | **活体验证完成** | PCIe0 RID0→0x1400/RID0x100→0x1401、PCIe1 0x1480/0x1481；UFS 0x60、USB 0x40、SDE 0x1c00/0x1c01、cam 0x800/0x18a0/0x1800/20/40/80/c0/60/e0；QTB 10 个活体；嵌入决策仍按 §3.4 门控 |
| V-UEFI-5 | ITS TranslationId | **部分活体闭合**（run#21：GICD/GICR rd0 UEFI 侧导出成功；ITS @0x17140000 仅前 12 字节解码，+0xC 同步外部异常 FAR 0x1714000C → ITS 窗口暂缓）| GICD/GICR/ITS 基址活体（GICR 区 0x200000=16 帧）；ID 值待 ITS 解码验证后导出 |
| V-UEFI-6 | 静态 ACPI 候选表嵌入 | **门控中** | 活体无 ACPI sysfs（DT 启动）；候选值已活体验证，嵌入待真机 UEFI dump |
| V-UEFI-7 | uefivarstore 格式 | **未验证**（阶段 2）| 首刷不写 |
| V-UEFI-8 | SecApp 内容 | **未导出**（阶段 2 只读）| |
| V-UEFI-9 | MMIO 窗口双证纪律（DT 逐字 AND DXE 活体解码）| **已确立（iter3.6）** | run#21 ITS 部分解码实证（证据文档 §N）；未验证窗口：ITS/SMMU×2/kgsl/ubwcp/TLMM/PCIe ctrl×3/ECAM/外设段，一批一验证加回 |
| V-UEFI-10 | 诊断巡游 8 页 + CHDD/CHLG 导出 | **live-closed**（run#22 首闭合；iter3.12 回归闭合 run#32 `d311451`：[1]-[8] 全页走完无 halt，END 页宣布 CHDD @Display_Reserved+0x1C00000 + CHLG @0x81CE4000；ECAM 门控页不 halt；rd1 活体验证窗口再次解码）| 证据文档 §O/§V |
| V-BDS-1 | Bds 链无 ASSERT 干净运行至设计终态（dp 排除后）| **live-closed**（run#32 `d311451`：Bds → `[Bds] Booting USB Storage` + MsBootPolicy → 无 USB 设备（v1 预期）→ SetupKeypad STI Not Found（v1 预期）→ BGRT start failed Not Found（AcpiTable ABSENT 必然镜像）→ 终态屏 `Failed to Find an Operating System!`——全程无 ASSERT/halt；良性 Not Found 链全部可解释）| 证据 §V；静态审计：Extra 链惰性 ✓ |
| V-UEFI-11 | RTC（RealTimeClockRuntimeDxe）| **活体运行**（run#30：`InitializeRealTimeClock: using default timezone/daylight settings` 打印；EFI_TIME 语义仍 Null 库限制）| 审计 F4；run#30 |
| V-UEFI-12 | ACPI 子系统嵌入（AcpiTableDxe/AcpiPlatformDxe/AML）| **pre-staged**（iter3.9 `997ef9a`+`30282f8`：AcpiTables.inf + 5 骨架 AML（CI iasl 编译、签名校验通过；AML 二进制已强制跟踪）+ FDF/DSC 注释接线 + 诊断 3b 页协议自检验证器；内容门控 §3.4 未解除；**run#30 真机 3b 打印 ABSENT 按设计 ✓**）| 审计 F3；stage2-prep §7；批 1 |
| V-UEFI-13 | UEFI 变量持久化后端 | **修正**（iter3.9：emu PCD 链式生效但 Mu_Basecore@pin 无 EmuVariable FVB 提供方→读 NOT_FOUND/写失败，与 pad2-os 同形态；参考解=pad2 Pad2BootStore ESP 文件式 / SunUEFI persist 文件）| 审计 F6 修正；stage2-prep §5；批 1/2 决策 |

## F. 刷机 / 恢复（1D 门控）

| ID | 项 | 状态 | 备注 |
|---|---|---|---|
| V-FLASH-1 | fastboot boot 放行 | **live-closed**：fastboot 变量 `unlocked=yes`（props locked/green 与 cmdline orange 均非权威）；raw FD 经宿主自动包装（低版本头）被 ABL 约 6 秒退回——**本机 ABL 只认 boot image v4 头**，BootShim+mkbootimg v4 包装中（run#10）| fastboot 轮次 2（run#10 的 .img）|
| V-FLASH-2 | 当前槽位 | **live-closed**：`current-slot: b`（与活体证据基一致）| — |
| V-FLASH-3 | 原厂 uefi 只读备份 | **待执行**（阶段 2 授权）| 刷写硬前置 |
| V-FLASH-4 | 9008/EDL 路径 | **未确认** | 阶段 2 |
| V-FLASH-5 | USB 存储可用性 | **活体部分闭合** | USB OTG 枚举未测（XHCI 厂商二进制）；键盘可用性待 fastboot 测试观察 |

## G. 其它硬件

| ID | 项 | 状态 | 备注 |
|---|---|---|---|
| V-OTH-1 | UFS | **live-closed** | reg 5 窗口一致；**IRQ 活体 265（CSV 旧值 297 已修正）**；reset GPIO210 |
| V-OTH-2 | USB dwc3 | **live-closed** | 0xa600000/0xd93c、IRQ133、stream 0x40、otg/ss/role-switch |
| V-OTH-3 | SMMU stream 复核 | **live-closed** | 5 实例 + 10 QTB + 全客户端 stream 见证据文档 §F |
| V-OTH-4 | GPU | **live-closed（存在性）** | kgsl-3d0 ok、reg 7 窗口、gpuclk 231MHz；初始化决策迭代 3+ |
| V-OTH-5 | 音频 | **live-closed（拓扑）** | wcd939x bus13、aw882xx×3、ktz8866×2、sc8547 svooc、LPASS 宏地址待寄存器级对照 |
| V-OTH-6 | 充电 | **live-closed（存在性）** | sc8547/sc8547a 活体节点 |
| V-OTH-7 | NFC | **部分闭合** | nq@28 在 i2c-11 存在；**nqnci 模块未加载**（驱未起）|
| V-OTH-8 | Camera | **未评估**（阶段 2）| cam_smmu CB 活体（IFE/JPEG/ICP/CDM/CRE）|
| V-OTH-9 | pogo ttyHS5 | **live-closed** | |
| V-OTH-10 | Q2SPI | **live-closed** | HLOS 树 status=disabled（启动期接口）|

## H. 端到端启动能力（交叉比对审计 2026-12-19）

| ID | 项 | 状态 | 备注 |
|---|---|---|---|
| V-BOOT-1 | 合体 BOOT 链评估（SunUEFI 模式：选择器附加原厂内核后）| **未启动**（审计 F7 战略选项）| 存储/USB host 同墙下的最可行参照形态 |
| V-STOR-1 | 内部存储访问（UFS HC 0x1D84000）| **port-ready（iter3.10 修正）**（上游栈 @pin 存在 ✓；**pad2-os 树内无 HC 适配器模块——其 UfsPassThru 栈 inert，实证路径=raw MMIO 探针**；我方批 2 = 自写 BSD 适配器，**iter3.13 已入链**（CaiHongUfsHc 新模块 **run#38 构建闭合**：GenFfs 51 = 43 DRIVER + 6 APP + CaiHongSec + DXE_CORE，UfsPassThru/ScsiBus/ScsiDisk 全链打包；；**run#39 真机 halt 裁决**：适配器首触 GCC_UFS_GDSC 翻译错误（FAR=0x177004——MemoryMapLib 缺 GCC/UFS AddDev 行，iter3.14 补 pad2-os 同设备实证行 `GCC 0x100000/0x200000` + `UFS 0x1D80000/0x40000`；GCC 偏移 DT 核对随该行闭环）；**run#40 活体（dbeb04c）：AddDev 行生效、halt 消失，唤醒链全通**（GDSC/AHB/HCE·HCS/SMMU bypass/NOP/查询/SSU/复核 0x11/协议安装 ✓✓）→ `start Not Found (handle 0x0)` 唯一来源=ConnectController 时序（UfsPassThru 后派发，非设备失败）；iter3.15 修复：NOT_FOUND 良性化、控制器保持在线、绑定延至 CoreAllDriversConnected/Bds ConnectAll；**run#41 活体闭合（读路径）**：`start Success (handle 0x1B80690)` + 全链绑定 + `Installed Fat filesystem`×8；MODE SENSE 类 Target Failure=设备侧常见拒绝（pad2 先例），写路径待活体探针 | 审计 F7 修正（iter3.9/3.13/3.14/3.15/3.16）；stage2-prep §2/§10；证据 §W/§X/§Y |
| V-PCIE-1 | PCIe ECAM 窗口 DXE 阶段可解码性 | **活体故障**（run#30：bus0 dev0 fn0 +0x0/+0x4 部分解码非 FF（预期 RC 桥 17CB:0113），+0x8 同步外部异常 X8=0x60300008；iter3.12 移出巡游）| 证据 §U；audit F13；阶段 2 bring-up（XPU/SMMU 映射调查，与 ITS/SMMU 同批）|
| V-USBH-1 | UEFI USB Host（Xhci 初始化）| **candidate**（shawude SM8750 开源解法：BDS/EBS 强制 DWC3 Host——GCTL[13:12]=1 + QSCRATCH_HS_PHY_CTRL 清 Device 强制位 + DSDT PNP0D10，Windows 原生 USBXHCI 接管；**pineapple QSCRATCH 地址链已闭合**：内核 dwc3-msm-core.c `QSCRATCH_REG_OFFSET=0xF8800` → QSCRATCH 0x0A6F8800，HS_PHY_CTRL=0x0A6F8810 = shawude sm8750 值，同 IP 布局）| 审计 F7；bring-up MMIO 写，不适用 1C 只读纪律；pad2-os 警告 USB 会话需认证 ADSP 固件 |
| V-INPUT-1 | 触摸输入（主=NT36532 in-cell/DSI，stage1a 活体已证「novatek 全活体」；Goodix GT9916S DT status=disabled + trusted-touch pVM 配置）| **pending**（in-cell DDIC 触摸无开源 UEFI 参照，阶段 2+ 难项）| 审计 F8 更正（iter3.9）；stage2-prep §3 |
| V-UEFI-14 | GICR rd1 @0x171C0000 + ECAM @0x60300000 | **rd1 活体闭合**（run#30：全字解码无异常，候选转正）；**ECAM 活体故障→移出巡游**（+0x8 同步异常 X8=0x60300008，窗口部分解码；iter3.12 门控）| 证据 §U；audit F13 |
| V-STOR-2 | 开源 UFS 链组成就绪（UfsPassThruDxe/ScsiBusDxe/ScsiDiskDxe @pin 存在 + DiskIo/Partition/Fat 已在链）| **ready**（静态核实；激活=批 2，license 裁决先行）| stage2-prep §2 |
| V-INPUT-2 | SPMI observer 按键输入（音量/电源，只读 EXT_READL）| **已接线**（iter3.13：CaiHongSpmiKeys BSD 驱动入链，**run#38 构建闭合**；EFI_INPUT_KEY 队列 + WaitForKey 接线 + 每推送清零；首读探针失败=惰性不影响巡游；**run#40 活体：SPMI arb DXE 可读（无 XPU fault）+ APID 扫描通 `PON APID=533 GPIO6 APID=559`**；`start Invalid Parameter` 唯一根因=`CreateEvent(EVT_NOTIFY_WAIT, NotifyFunction=NULL)` 违反规范（NOTIFY_WAIT 必带通知函数）→ iter3.15 no-op 通知桩修复；**run#41：干净启动活体实证**（APID 行后无报错，100ms 采样运行）；SetupKeypad STI Not Found 仅时序；键事件物理响应待用户实测）| 证据 §W/§X/§Y；stage2-prep §3 |
| V-SEC-1 | 板级 Sec（ABL FDT 保存 + handoff HOB 0x639ed802）| **已接线+构建闭合**（iter3.13：上游 Sec + x0/x1/x2 捕获 + FDT 保存（0xD00DFEED 守卫，Kernel 区落地）+ HOB——RamManagerDxe 自动激活前提；run#33 GenFds 0011 GUID 碰撞→板级重命名 CaiHongSec/6F1A4B32；run#38 构建闭合；**run#38 真机 Sec 停于 DecompressFirstFv——链 DSC 键控 `NULL|LzmaCustomDecompressLib` 强制链接不随板级路径迁移（审计 F16），run#39 `5a6d5c7` 复制键控块修复**：BUILD_REPORT 构造器入链 ✓、Sec TE 恢复上游等大 ✓）；**run#40 活体：板 Sec 全程跑通**（LZMA 力链生效、DecompressFirstFv 过→DXE→Bds `Booting Internal Storage`）；`invalid saved FDT`→`Compromised Data` 优雅降级再实证（x0 仍非 FDT 魔数）；x0/x1/x2 原始值打印在更早屏未拍到，下轮补拍或改 HOB 携带+巡游打印）| 证据 §W/§X；stage2-prep §6 |
| V-MEM-1 | MemoryMapLib 表 DT carved 区完备性 | **iter3.10 补齐**（cpusys_vm/adsp_mhi/global_sync/tz_stat/qdss/mpss_dsm×2 7 行 dt-live + ramoops/mem_dump 2 行 dt-candidate；HYP 0xE00000 三证：本机 DT+giulia 同 SoC 表+活体表；pad2-os HYP 0x1200000 对本机错误且与 cpusys_vm 重叠；**run#44 活体新证：AOP 0x81C00000 读=同步外部异常（XPU 保护，FAR/ESR 实证）——uefi-gate 纪律再确认**；XBL_DT 0x81A00000/0x40000 仍 uefi-gate 未验证）| 证据 §S/§AA；pad2-os 逐行比对 |
| V-RAM-1 | RamManagerDxe 重纳入（FdtRamManagerLib 开源替代）| **活体闭合（双路径）**（run#30：`missing handoff HOB` → `start failed: Not Found` → **派发继续**，无 ASSERT——iter3.11 修复实证；**run#39**：HOB 存在但 fdtDest=0 → `invalid saved FDT` → `start failed: Compromised Data` → **派发继续** ✓——Sec x0 非 FDT 魔数，iter3.14 增 Sec 原始值打印裁决寄存器位置；**run#41 打印到手：x0=0xB5840000 x1=0x70 x2=0x7FFFFFFFFFFFFF saved=0x0——x0=FDT 约定对本机 ABL 不成立**；iter3.16 HOB 携带 + [2b] 页 x0 窗口转储/魔数扫描裁决真实位置；**run#43 [2b] 活体：x0=0xB5840000 跨轮稳定但无魔数，x1/x2 跨轮变化=残留寄存器——pad2 x0=FDT 约定终结**；守卫过严（整窗 64KB）致 skip → iter3.17 窗口截断 + desc 类型打印；**run#44 终局：x0 跨轮漂移且落 EfiReservedMemoryType（desc type=0）——x0=FDT 假设终结**；后备扫描违例 halt（0x81C00000 实为 AOP，见 V-MEM-1）→ iter3.18 删除；**DT 输入源改道 Android /sys/firmware/fdt（1131738B 有效活体 DTB，sha b4cc451e，PC fdt-20261220\）**——批 1 ACPI 原料就绪）| 证据 §T/§U/§W/§Y/§Z/§AA；audit F12 |

## 使用说明

1. **fastboot boot 诊断固件**：run#17（迭代 3.3）闭合 DXE 派发；run#19（迭代 3.4）闭合 RamManager 排除 + 巡游 1–3 页；run#21（迭代 3.5）闭合 V-DISP-1/2(UEFI 侧)、V-UEFI-1/2/3、GICD/GICR rd0（V-UEFI-5 部分）；run#22（迭代 3.6）**闭合全巡游 8 页 + CHDD/CHLG 双导出（V-UEFI-10）**，并暴露 Bds 末期 dp halt；run#23（迭代 3.7，`50471012950` 构建成功）待真机闭合 V-BDS-1；交叉比对自查见组 H + 证据 §P + `docs/stage1c-cross-repo-audit.md`。
2. 迭代 3 按 `docs/stage1c-real-device-evidence.md` §E/§F 回填 MemoryMapLib/IORT 候选。
3. 新增未闭合项直接追加行，保持本矩阵为唯一总清单。
