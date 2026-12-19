# 验证矩阵 — caihong（SM8650）所有未闭合项的总清单

> 状态（2026-12-19）：静态汇总。**没有任何一项在真机上复验过**（无 adb/fastboot 会话）。每一项标注：当前证据状态（dt-live / dtbo / dt-candidate / module-live / uefi-gate）、验证方法、所属阶段门。
> 用途：① 设备接入（adb）后的复验执行清单；② 阶段 2/3 授权评审的输入；③ 防止"已验证/已假设"混淆（PROJECT-STATE §2.5 证据状态约定）。

## A. 显示（硬件优先级 1）

| ID | 项 | 当前状态 | 验证方法 | 阶段门 |
|---|---|---|---|---|
| V-DISP-1 | GOP 是否存活（SimpleFbDxe 复用 splash 帧缓冲） | uefi-gate（SimpleFb 按名定位 Display_Reserved，上游 giulia 同构）| 1C 诊断固件屏幕输出 + CaiHongDiag 第 1 页自检 | 1C 真机 |
| V-DISP-2 | 帧缓冲基址 = 0xD5100000（splash 区）| dt-live（splash_region）+ uefi-gate（UEFI 侧实际映射）| CaiHongDiag GOP framebuffer base 对比 MemoryMap Display_Reserved | 1C 真机 |
| V-DISP-3 | 面板原生方向/stride：DT `display-coords=<2120 3000>`（竖屏）vs PCD 3000×2120（横屏呈现）| dt-live（坐标）/ uefi-gate（UEFI 呈现）| CaiHongDiag 打印 GOP mode + 屏幕目视 | 1C 真机 |
| V-DISP-4 | MDSS/DSI 寄存器状态（ABL 为 splash 已上电）| dt-live（基址）；寄存器值 uefi-gate | CaiHongDiag 外设段导出（MDP/DSI ctrl/phy/VBIF/IPCC）| 1C 真机 |
| V-DISP-5 | 背光路径 KTZ8866 ×2（I2C 0x11，SE1 i2c@a88000/@a98000）| dt-live（节点存在）/ module-live（未单独确认驱动）| adb `i2cdump`（需 root，阶段 2）| 阶段 2 |
| V-DISP-6 | 面板完整初始化序列（on/off/DFPS/DSC 命令）| dtbo 已提取（原始命令字节）| 与厂商 DSI 驱动交叉核对（OnePlusOSS 内核源）| 迭代 3+ |
| V-DISP-7 | `video=vfb:640x400` cmdline 与 UEFI 帧缓冲关系 | dt-live（cmdline）| 1C 真机观察 splash 前的帧缓冲内容 | 1C 真机 |

## B. 触摸（硬件优先级 2）

| ID | 项 | 当前状态 | 验证方法 | 阶段门 |
|---|---|---|---|---|
| V-TOUCH-1 | 主触摸 = novatek nf_nt36532（面板内嵌，SPI1）| dtbo + module-live（oplus_bsp_tp_nt36532_noflash）| adb `dmesg\|grep -iE 'novatek\|nt36'` + `getevent -l` | adb 复验 |
| V-TOUCH-2 | goodix GT9916S 角色（变体替代 vs 笔数字化仪；Trusted Touch VM）| dtbo（节点存在）+ module-live（goodix_ts 加载）/ 角色 dt-candidate | adb probe 日志 + `/sys/kernel/debug/goodix` | adb 复验 |
| V-TOUCH-3 | 触摸 GPIO：INT=162、RST=161、CS=51（TLMM）| dtbo（fixup 修补后数值语义）| CaiHongDiag TLMM 原始窗口 + adb `gpioinfo` | 1C/adb |
| V-TOUCH-4 | 触摸与面板互斥变体结构（同 SPI 同 GPIO）| dtbo（fragment@27/64 双 goodix 节点、status 覆盖）| 变体 entry diff（已静态完成）+ 真机 probe | adb 复验 |
| V-TOUCH-5 | Trusted Touch（qts vm_mode/pvm）对 Windows 侧的影响 | dtbo + gunyah 文档（goodix_ts lend 给 guest）| 阶段 2/3 评审 | 阶段 3 |

## C. 蓝牙 / WLAN（硬件优先级 3）

| ID | 项 | 当前状态 | 验证方法 | 阶段门 |
|---|---|---|---|---|
| V-BT-1 | BT 传输 = UART H4（hci_uart + btqca 模块实证）| module-live + fw 版本字符串 HAMILTON | adb `dmesg\|grep -iE 'hci\|uart\|btqca'` + `hciattach` 日志 | adb 复验 |
| V-BT-2 | BT UART 具体 SE（SE1 qup_uart@a9c000 候选 vs SE7 仅 pinctrl）| dt-live（SE1 节点存在）/ SE 归属 dt-candidate | CaiHongDiag GENI SE1 导出 + adb 确认 | 1C/adb |
| V-BT-3 | BT enable GPIO = TLMM17（WLAN en=16、sw-ctrl=18/19）| dtbo（cnss-kiwi 节点）| CaiHongDiag TLMM 窗口 + 1C 真机行为 | 1C/adb |
| V-BT-4 | WLAN/BT combo PCI 设备 17CB:1107 @0000:01:00.0 | dt-candidate（iommu-map RID 0x100→stream 0x1401）+ gunyah 文档 | CaiHongDiag ECAM 枚举 + adb `lspci`（阶段 3）| 1C/阶段 3 |
| V-BT-5 | BT 固件路径/文件（qca_cld/kiwi_v2）| dt-live（cmdline firmware_class.path）| adb `ls /vendor/firmware/wlan/qca_cld/kiwi_v2/` | adb 复验 |
| V-BT-6 | BT 音频卸载（sound 卡 qcom,wcn-bt=1）| dtbo | adb `dumpsys bluetooth_manager` | adb 复验 |

## D. 按键（音量键修复）

| ID | 项 | 当前状态 | 验证方法 | 阶段门 |
|---|---|---|---|---|
| V-KEY-1 | 音量上 = pmk8550 PON **resin**（code 115，非 GPIO）| dtbo（linux,code=0x73）| CaiHongDiag 不含键状态；adb `getevent` + `/sys/kernel/debug/gpio` | adb 复验 |
| V-KEY-2 | 音量下 = pm8550 **GPIO6**（gpio-keys，code 114）| dtbo（fragment@18）| 同上 | adb 复验 |
| V-KEY-3 | 电源 = pwrkey（code 116）| dtbo | 同上 | adb 复验 |
| V-KEY-4 | Windows 侧 PMIC 驱动是否映射 resin→VOLUP、GPIO6→VOLDN | 未验证（Windows 修复核心项）| 阶段 3 Windows 内 `Get-PnpDevice`/注册表 + 键盘输入测试 | 阶段 3 |
| V-KEY-5 | pogo folio 键盘（ttyHS5 UART + 触摸板 2764×1630 + BLE）| dtbo（tinno,pogo_keyboard）| 物理连接 folio 后 adb 输入事件 | 阶段 2+ |

## E. UEFI / ACPI / 内存映射（1B/1C 闭合）

| ID | 项 | 当前状态 | 验证方法 | 阶段门 |
|---|---|---|---|---|
| V-UEFI-1 | FD 布局：基址 0xA7100000 / 4 MiB ≤ uefi_a/b 5 MiB | uefi-gate（上游 giulia 同构 + 分区大小 dt-live）| `fastboot getvar` + 1C 真机启动 | 1C 真机 |
| V-UEFI-2 | MemoryMapLib 全部 uefi-gate 项（XBL_DT/AOP/PIL_Reserved/DBI_Dump/栈/堆/日志区等）| uefi-gate（第三方+上游布局）| 1C 真机 UEFI 内存 dump（CaiHongDiag 已含自检页）→ 回填 | 1C 真机 |
| V-UEFI-3 | ConfigurationMapLib uefi-gate 项（SecPagePoolCount、DloadCookie、PilSubsys 等）| uefi-gate | 同上 | 1C 真机 |
| V-UEFI-4 | IORT 候选表（QTB 范围、GPU stream 0/1/2、USB 0x40、UFS 0x60、PCIe RID/MSI）| dt-candidate（iort-candidate-fields.csv）| 1C 真机 UEFI IORT dump 对照 | 1C 真机 |
| V-UEFI-5 | ITS ID 与 MADT GIC ITS TranslationId | uefi-gate（候选 0）| 1C 真机 MADT dump | 1C 真机 |
| V-UEFI-6 | 静态 ACPI 候选表（tdl/asl）不嵌入决策 | 门控中（stage1c §3.4）| 取得真机 UEFI dump 后评审 | 1C 真机后 |
| V-UEFI-7 | uefivarstore 变量格式 | 未验证 | 阶段 2 评审（首刷不写）| 阶段 2 |
| V-UEFI-8 | SecApp/uefisecapp 分区内容（厂商二进制）| 未导出（只读）| 阶段 2 只读导出 | 阶段 2 |

## F. 刷机 / 恢复（1D 门控）

| ID | 项 | 当前状态 | 验证方法 | 阶段门 |
|---|---|---|---|---|
| V-FLASH-1 | locked/user 设备 `fastboot boot` 放行 | 证据冲突（cmdline orange vs props green/locked）| `fastboot getvar all` + 实测一次 RAM 启动 | 1C 真机 |
| V-FLASH-2 | 当前槽位 | 未验证 | `fastboot getvar current-slot` | 1C 真机 |
| V-FLASH-3 | 原厂 uefi/uefisecapp/uefivarstore 只读备份 | 未执行（硬前置）| 阶段 2 授权后 `fastboot fetch`/只读 dd | 阶段 2 |
| V-FLASH-4 | 9008/EDL firehose 路径与授权 | 未确认（roadmap 待办）| 阶段 2 评审 | 阶段 2 |
| V-FLASH-5 | USB 存储可用性（WinPE 介质）| 未定（用户约束：USB 可用性不确定）| 1C 真机插拔观察枚举 | 1C/阶段 3 |

## G. 其它硬件（优先级 4+）

| ID | 项 | 当前状态 | 验证方法 | 阶段门 |
|---|---|---|---|---|
| V-OTH-1 | UFS（ufshc@1d84000，ICE/HWKM/MCQ）| dt-live | CaiHongDiag UFS 窗口 + adb `dmesg\|grep ufshc` | 1C/adb |
| V-OTH-2 | USB dwc3（OTG/SS，role switch）| dt-live | CaiHongDiag dwc3 窗口 + 插拔实测 | 1C/adb |
| V-OTH-3 | SMMU stream 复核（apps 9 QTB、kgsl、ubwcp、cam、sde）| dt-live（DT 拓扑）| 1C 真机 IORT/SMMU dump + `/sys/kernel/iommu_groups` | 1C/adb |
| V-OTH-4 | GPU Adreno 750（kgsl-3d0，6 段 reg）| dt-live | 1C 真机（迭代 3+ 初始化决策）| 迭代 3+ |
| V-OTH-5 | 音频（wcd939x/lpass 宏/wsa884x/aw882xx×6）| dtbo+dt-live（地址表）+ module-live | CaiHongDiag 不含 LPASS 窗口（迭代 3 扩展）；adb `cat /proc/asound/cards` | adb/迭代 3 |
| V-OTH-6 | 充电（sc8547 svooc、smb1502 glink、cps8601 无线）| dt-live | adb `dumpsys battery` 阶段 2 | 阶段 2 |
| V-OTH-7 | NFC（nq@28，sn-nci，SE1 I2C）| dt-live | adb 阶段 2 | 阶段 2 |
| V-OTH-8 | Camera（cci×3、传感器、i3c）| dt-live（evidence/10/21/34）| 阶段 2 | 阶段 2 |
| V-OTH-9 | pogo/folio 键盘 ttyHS5 | dtbo | 阶段 2 物理连接 | 阶段 2+ |
| V-OTH-10 | Q2SPI（q2spi@894000，SE13）启动设备角色 | dt-live（节点）| boot-routes 评审（阶段 2）| 阶段 2 |

## 使用说明

1. **adb 接入后**：先跑 A/B/C/D 组（对应显示>触摸>蓝牙>其它次序），再 E/F/G。
2. **1C 真机（fastboot boot 诊断固件）**：V-DISP-1/2/3/4、V-UEFI-1/2/3/4/5、V-FLASH-1/2、V-OTH-3 直接产出证据。
3. 任何一项复验完成后：把证据编号回填到对应文档（stage1a 清单 / iort CSV / memory-map CSV），并把状态从 uefi-gate/dt-candidate 升级为 dt-live 或带证据编号的结论。
4. 新增未闭合项时直接追加行，保持本矩阵为唯一总清单。
