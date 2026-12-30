# USB U0 UEFI DXE 运行时地面真值归档 — 2026-12-30

> **性质**：USB 线 U0（只读地面真值探针）真机执行归档。CaiHongDiag 3.3（iter3.52-usbfix）
> fastboot boot RAM-only 执行，巡游全程跑通、零写入。与「常量级」地面真值包
> （`分对话/调研/usb/USB-GROUNDTRUTH-2026-12-28.md`，DT 全属性 + 安卓活体状态）互补：
> 本包 = **UEFI DXE 运行时**寄存器真值。
> **补的缺口**：`USB-PHY-INIT-DECODE-2026-12-28.md` §0.5 剩余项「真机读数裁决（序列前域状态基线）」。
> **事实分级**：[UEFI]=本次真机读数 / [live]=安卓活体 / [ref]=配方文献 / [DT]=设备树 / [推断]。

## 0. 结论先行

1. **地址笔误修正确认生效**：iter3.51 把 DWC3 窗口基址误写成 `0x0A6C1xx`（漏一个 `0`），正确为
   `0x0A60C1xx`。错地址落在 USB 区 `0x0A600000-0x0A700000` 之外的低端受保护内存 → 同步外部异常
   → 整机卡死（`Synchronous Exception at 0x199CB6C`，卡在 [6] 窗口 1）。修正后（commit c468d72）
   真机巡游全程跑通、无异常、日志成功 tee 回 ESP。
2. **核心结论：USB DWC3 域在 UEFI DXE 下已上电、寄存器可访问**。DWC3 核心 / QSCRATCH / eUSB2 /
   QMP / TCSR 各区全部读到真实值（非 0xFFFFFFFF）。这是 U0 要拿的定论，**U1/U2 写序列从
   「硬件不可达」解冻为「待 XPU 墙裁决」**。
3. **PHY 在 UEFI 下未初始化**：QSCRATCH HS_PHY_CTRL@0x0A6F8810=0、SS_PHY_CTRL@0x0A6F8830=0；
   eUSB2/QMP 呈重复字节默认样式。**这正是 U1 回放要改变的「序列前域状态基线」**。
4. **XPU 写墙已裁决（§7，commit 45b7dd0）**：no-op 写 7/7 全 WRITE-OK —— GCC/TCSR 时钟域锁死，
   数据通路（QSCRATCH/DWC3/QMP/eUSB2）全可写。U1 全量回放解除寄存器访问层阻塞，
   剩余风险收敛到「时钟使能是否需要 GCC/TCSR」一个问题。
5. **U1 真机已裁决（§8，commit df2a071）：PCS-SILENT，时钟墙坐实**。204 写全接受、零卡死，
   但 PHY 寄存器块无时钟（laneA 主调谐区 45 写读回全 0 = 直接证据），PCS_STATUS 纹丝不动。
   **UEFI（EL1-NS）原生 PHY init 被 GCC/TCSR 时钟锁死阻塞**；下一步候选 = RPMH 探针（A）
   或 Windows 侧 PHY 驱动（B，关键路径）。

## 1. 执行环境

| 项 | 值 |
|---|---|
| 诊断固件 | CaiHongDiag 3.3-stage3-iter3.52-usbfix |
| commit | c468d72（分支 ci/20261230-usb-u0-readonly-probe） |
| FD 构建 | Firmware Version 4.0 Build at 14:00:50 on Dec 30 2026 |
| 引导方式 | fastboot boot（RAM-only、零写入，不动已刷合体 boot） |
| 设备 | OPD2513（adb 6b0b02a，KernelSU root） |
| 日志 | CI产物/usb-u0/logs/caihong-log-run-c468d72.txt（1112 行，tee 成功） |

## 2. DWC3 核心运行时读数（[UEFI]，s23urs 已验证偏移）

| 寄存器 | 地址 | 读数 | 解码 |
|---|---|---|---|
| GCTL | 0x0A60C110 | 0x00102001 | PRTCAPDIR[13:12]=2 → OTG 模式 |
| DCTL | 0x0A60C704 | 0x10F00000 | 设备控制寄存器（真实值） |
| DSTS | 0x0A60C70C | 0x00D32E84 | 设备状态寄存器（真实值） |

- **PRTCAPDIR=2（OTG）**：对照安卓活体 PRTCAPDIR=0（Device）——UEFI 未把核心设成 Device 模式，
  停留在默认 OTG/双角色态，与「UEFI 无 USB 驱动配置」一致。
- **GSNPSID@0x0A60C120=0x33313130**（非 Synopsys ID 0x5533D001）：证实该偏移本来就是错的（仅见于
  调研草稿），iter3.52 丢弃 GSNPSID/GSTS 的决定正确。
- 窗口 1 dump（0x0A60C110/0x100）较高偏移（+0xA0 起）出现 ASCII 样式值（0x33313130/0x3139302A 等），
  疑为未实现寄存器区返回邻近数据 [推断]；不影响上面三个关键读数（GCTL 在窗口[0]、DCTL/DSTS 由 [6a]
  独立直读）。

## 3. PHY 运行时读数 — 序列前域状态基线（[UEFI]）

| 区域 | 地址 | 读数 | 判读 |
|---|---|---|---|
| QSCRATCH 基址 | 0x0A6F8800 | 0x101E0002（+0x04=0x190、+0x08=0x04） | 区已解码 |
| QSCRATCH HS_PHY_CTRL | 0x0A6F8810 | 0x00000000 | **PHY 未初始化** |
| QSCRATCH SS_PHY_CTRL | 0x0A6F8830 | 0x00000000 | **PHY 未初始化** |
| eUSB2 HS PHY | 0x088E3000/0x154 | 重复字节样式（0x01010101/0x20202020/0x0E0E0E0E/0x4B4B4B4B/0xC8C8C8C8…） | 区已解码，PHY 默认态 |
| QMP SS PHY | 0x088E8000/0x100 | 重复字节样式（0x01010101/0x03030303/0x06060606/0x02020202…） | 区已解码，PHY 默认态 |
| QMP PCS_STATUS | 0x088E9C14 | 0x86868686 | rm9 轮询点，默认态 |
| ssusb TCSR dyn-en | 0x01FC6000 | 0x0000000F | 顶层常开区，读数干净可信，4 个 USB 动态使能已置位 |

- **TCSR=0x0F** 来自常开区（不在 USB/PERIPH_SS 区），交叉印证总线解码通路正常。
- **QSCRATCH PHY 控制寄存器全 0** = UEFI 未跑 PHY 初始化序列（正是 U1 要补的）。对照：rm9 配方
  设备模式回放会写 HS_PHY_CTRL=0x10100000。

## 4. 与安卓活体基线对照

| 维度 | 安卓活体 [live] | UEFI DXE [UEFI] | 判读 |
|---|---|---|---|
| PRTCAPDIR | 0（Device） | 2（OTG） | UEFI 未配置角色 |
| speed | super-speed | —（PHY 未初始化） | UEFI 未跑 PHY init |
| udc state | configured | — | UEFI 无 UDC |
| GDSC | gcc_usb30_prim_gdsc / gcc_usb3_phy_gdsc=enabled | USB 域上电（读数真实值） | 供电源一致 |
| QSCRATCH PHY_CTRL | 驱动已初始化 | 0 | UEFI 缺口 |

## 5. 对 U1/U2 的含义

1. **硬件基础确认**：USB 域上电、寄存器可访问（读已验证）。U1/U2 不再被「硬件不可达」阻塞。
2. **序列前基线已归档**：QSCRATCH PHY 控制=0、eUSB2/QMP 默认样式 = U1 回放的起点态，可作回放
   序列前后对照基线。
3. **XPU 墙是下一个裁决点**：U0 未测写。U1/U2 写序列（GDSC/TCSR/PHY init/host 强制）仍带 iter3.47
   的 XPU 墙风险 → 需 U2 真机窗口小步写+读回裁决（先写一个安全寄存器读回验证，再扩展）。
4. **eUSB2/QMP 重复字节样式**：逐位解读需对照 rm9/s23urs/上游 phy-snps-eusb2.c 序列（见
   PHY-INIT-DECODE §4），不影响 U1「全量逐字回放」形态（序列作黑盒写表消费）。

## 6. 原始数据索引

- 完整日志：`CI产物/usb-u0/logs/caihong-log-run-c468d72.txt`（1112 行）
- 关键段：L485-855（[6] USB GROUND TRUTH 全窗口 + [6a] 裁决行）
- 写裁决日志：`CI产物/usb-u0/logs/caihong-log-writeadj-45b7dd0.txt`（[6w] 段 L858-894）
- U1 回放日志：`CI产物/usb-u0/logs/caihong-log-u1replay-df2a071.txt`（[6x] 段 L895-1330）
- QMP 165 对序列：`分对话/调研/usb/QMP-INIT-SEQ-165.csv`
- 常量级地面真值：`分对话/调研/usb/USB-GROUNDTRUTH-2026-12-28.md`
- PHY 解码：`分对话/调研/usb/USB-PHY-INIT-DECODE-2026-12-28.md`

## 7. U2 写裁决 — no-op 写测试结果（commit 45b7dd0，CaiHongDiag 3.4-iter3.53-writeadj）

> 真机 fastboot boot RAM-only 执行，巡游全程零卡死。方法：每点先读原值、打印到屏幕+日志，
> 再把原值写回（零状态改变，但完整走一遍 TZ 写检查），读回比对。冻结则屏幕最后一行=被锁寄存器。

| 测试点 | 地址 | 原值 | 读回 | 裁决 |
|---|---|---|---|---|
| QSCRATCH 基址 | 0x0A6F8800 | 0x101E0002 | 0x101E0002 | WRITE-OK |
| QSCRATCH HS_PHY_CTRL | 0x0A6F8810 | 0x00000000 | 0x00000000 | WRITE-OK |
| QSCRATCH SS_PHY_CTRL | 0x0A6F8830 | 0x00000000 | 0x00000000 | WRITE-OK |
| DWC3 GCTL | 0x0A60C110 | 0x00102001 | 0x00102001 | WRITE-OK |
| DWC3 DCTL | 0x0A60C704 | 0x10F00000 | 0x10F00000 | WRITE-OK |
| QMP 基址 | 0x088E8000 | 0x01010101 | 0x01010101 | WRITE-OK |
| eUSB2 基址 | 0x088E3000 | 0x00000000 | 0x00000000 | WRITE-OK |

### 裁决结论

1. **XPU/TZ 写墙只锁时钟域**：GCC（0x00100000）、TCSR clkref（0x01F00000+0x1108/0x1118）维持排除
   （iter3.47 实测同步异常），数据通路寄存器全部可写、读回一致。
2. **QMP/eUSB2 PHY 寄存器窗口可写**（此前预测可能冻结的意外项）：非安全 EL1 写不触发 TZ fault。
3. **与 s23urs 佐证一致**：可工作的 WoA 参考驱动绕开 GCC/TCSR、raw-write QMP/DWC3/QSCRATCH/SPMI/TLMM
   即可工作 → U1「全量逐字回放」（QMP 165 对 + eUSB2 序列 + QSCRATCH + DWC3 角色配置）在
   寄存器访问层面可行。
4. **剩余风险 = 时钟使能**：GCC/TCSR 不可写；PHY 在无 GCC 时钟配置下能否锁定（link up）由 U1 真机
   裁决，观测点：QMP PCS_STATUS@0x088E9C14 bit0、eUSB2 状态、DWC3 DSTS。

### 操作约定（用户要求，2026-12-30）

- **以后所有 UEFI 诊断构建一律 `pe_mode=true`**（CI 参数 `-f pe_mode=true`），用户可在巡游结束后
  经 PE 软重启回安卓，无需长按电源强制重启。

## 8. U1 真机结果 — data-path-only PHY 回放（commit df2a071，CaiHongDiag 3.5-iter3.54-u1replay）

> fastboot boot RAM-only，巡游全程跑通零卡死，经 PE 软重启回安卓（pe_mode=true 首次生效）。
> 回放内容：eUSB2 28 对 + QMP 176 对（rm9 同 SoC 轨迹逐字，中段 165 = 本机 DT 逐字对账全等）
> + QSCRATCH HS_PHY_CTRL←0x10100000。GCC/TCSR 时钟步骤与 BCR 复位脉冲跳过（TZ 锁死）。
> 表来源：`uefi/caihongPkg/Applications/CaiHongDiag/UsbReplayTables.h`（从 CaiHongUsbPhy.c 逐字提取）。

### 8.1 写执行汇总（204/204 接受，零故障、零冻结、零 DROPPED-异常）

| 读回类别 | 数量 | 行为 | 分布 |
|---|---|---|---|
| LSB 复制锁存 | 127 | 写 W → 读回 W[7:0] 复制×4（如 0x37→0x37373737） | eUSB2 全部 + QMP 0x0-0x11B4 + QMP 0x1634-0x1F44 |
| 零读回 | 45 | 非零写 → 读回 0（写未达寄存器文件） | **QMP 0x123C-0x15F8**（S1 尾段 + laneA 主调谐区） |
| 零值写（类别不可分） | 14 | 写 0 → 读回 0 | 散布各区 |
| 真 32-bit 精确 | 0 | —（USB 区 0x0A600000 才是真 32-bit，见 E3） | — |

- **E3**：QSCRATCH HS_PHY_CTRL ← 0x10100000，读回一致 WRITE-OK（USB 区真 32-bit 总线）。
- **E4**：PCS_STATUS@0x088E9C14 全 30 次轮询 = 0x86868686 纹丝不动 → **VERDICT: PCS-SILENT**。
- **副作用检查**：DWC3 GCTL=0x00102001 不变（回放未触碰核心）；DSTS=0x00D2C3EC 与 U0
  （0x00D32E84）不同 = 环境状态漂移（只读状态寄存器随总线状态变，非回放所致）。
- eUSB2 APB_STATUS@+0x134=0；eUSB2 +0x54 终值 0x4B4B4B4B（= 表内末写 0x4B 的复制形态）。

### 8.2 归因（三层结论）

1. **访问层全通**：204 写零 TZ fault（U2 裁决再确认）。PERIPH_SS 区（eUSB2/QMP）总线呈
   8-bit 数据宽/读回复制样式；rm9 表重复字节值（0x09090909 类）与此行为自洽——安卓的
   32-bit 写经同一总线同样只捕获低字节，**回放忠实性由构造保证**（rm9 表 = 安卓真实写轨迹）。
2. **PHY 未运转**：零读回区（0x123C-0x15F8，恰为 laneA 主调谐寄存器）= 该寄存器块
   完全无时钟/无电的直接证据（写蒸发、读 0；若是 XPU/TZ 保护会同步异常而非静默丢弃）。
   PCS_STATUS 静态默认样式全域一致 = PHY 核心域无时钟。
3. **缺的正是时钟步骤**：GCC GDSC（0x39004/0x50018）、TCSR clkref（0x1108/0x1118）、
   phy_aux/com_aux/pipe（0x39060-68）、BCR 复位脉冲——全在 TZ 锁死区（iter3.47 + U2 裁决）。
   rm9 配方在同 SoC 能工作正因含这些步骤。**结论：UEFI（EL1-NS）原生 PHY init 被时钟墙阻塞。**

### 8.3 开放问题（不影响主结论）

- 零读回区呈「三明治」结构（0x1000-0x11B4 活 / 0x123C-0x15F8 死 / 0x1634 起又活），
  横切 S1 尾段与 laneA 块中部，非干净电源域边界；候选解释 = 时钟门控子块 vs 总线接口
  中间态。留档待 U1b（若有）细查。
- 8-bit 复制为目标侧总线行为（对任何 32-bit device 访问一致），与访问方上下文无关。

### 8.4 下一步候选（用户拍板项）

- **A. UEFI 路线续命**：RPMH 探针——RPMH/AOP mailbox 区可写性未测；若 EL1-NS 可写
  → 经 RPMH 请求 PHY 时钟 + 重放（U1b），UEFI 原生 USB 或可通。
- **B. Windows 侧 PHY 驱动（关键路径）**：安卓证明 OS 上下文能成功使能这些时钟
  （USB 在安卓工作）。把 rm9 UsbPhyPrep（GCC 时钟步骤）+ eUSB2/QMP 表 + s23urs raw-write
  胶水移植为 Windows 内核驱动 → Windows 与 PE 均有 USB（PE 加载 Windows 驱动，
  不依赖 UEFI PHY init）。前置离线调研：OnePlus sm8650 内核树查安卓使能时钟机制
  （直接 GCC 写 vs RPMH）——答案同时服务 A 与 B。

## 9. Path A RPMH 探针真机结果 — commit bdcde03，CaiHongDiag 3.6-iter3.55-rpmhprobe（2026-12-30 夜）

### 9.1 探针设计（[6y] 段）
- **CurrentEL 读出**（新增 `CurrentEl.S`，MRS CurrentEL，照抄 PlatformSecLib/ChProbe.S 的
  AsmMacroLib/ASM_PFX 惯例）——裁决 EL 模型：DXE=EL1 ⇒ GCC 墙为 EL1 专属 ⇒ Path B 可行；
  DXE=EL2 ⇒ 墙非 EL 基 ⇒ Path B 存疑。
- **保留 RAM 区裁决**（DT 实时导出 20261218 reg 字节逐字复核）：aop_tme_uefi_merged
  0x81C80000/0x740000、aop_cmd_db 0x81C60000/0x20000、xbl_aop_merged 0x81A00000/0x260000
  读 4 字 + no-op 写回原值；RSC 三 DRV 0x17A00000/0x17A10000/0x17A20000 **只读**
  （RSC TCS 状态寄存器含 W1C/副作用语义，no-op 写不保证零风险）。
- 顺序 = 置信度高到低：TME 在前（设计假设「UEFI_Log 0x81CE4000 在 TME 区内且本驱动可写
  = 阳性对照」）、RSC 最后；异常即终止执行，上屏末行 = 出事区域。QSCRATCH HS_PHY_CTRL
  CTRL 读 = 探针机制活性对照。不写 GCC/TCSR（已知锁死）。

### 9.2 真机结果（**屏幕照片 = 本轮唯一记录**，见 §9.4）
- [6x] 回放照旧：204 写全接受、PCS-SILENT、E3 QSCRATCH HS_PHY_CTRL←0x10100000 WRITE-OK、
  DWC3 GCTL 无副作用（0x00102001）——与 df2a071 一致，回放本身零异常。
- [6y]：`CurrentEL raw=… = EL1 (GCC wall = EL1-specific)` —— **DXE 运行在 EL1**
  （ElVal==1 分支渲染 ⇒ CurrentEL[3:2]=01 ⇒ raw=0x4，决定性）。
- 第一个目标 TME 区 0x81C80000 读取 → `Synchronous Exception at 0x00000000D19BDF64` → 整机卡死。
- cmd-db / xbl_aop / RSC **未测到**（执行终止于第一个目标）。

### 9.3 裁决（三条）
1. **CurrentEL=EL1 坐实**：GCC/TCSR 墙是 EL1 专属的。安卓内核（EL2-NS）直写 GCC 成功
   （USB 在安卓工作 = 实证）；Windows 内核（ARM64）同样运行在 EL2、访问权限同款
   ⇒ **Path B（Windows 侧 PHY 驱动，rm9 配方逐字直写 GCC）可行**。
2. **TME 区从 DXE 不可达**：§9.1 的「阳性对照」假设被证伪——UEFI_Log 0x81CE4000 只是
   TME 区内的一个独立映射描述符，不代表整区在 CPU 页表里；TME 区本体（0x81C80000）从
   EL1-NS DXE 读取即同步异常（页表未映射或 TZ 保护，ESR 未上屏无法区分，裁决同为不可达）。
   **设计教训：DT no-map 保留区 ≠ UEFI 页表已映射。**
3. **Path A 正式关闭**：DT 证据（sm8650 USB PHY 时钟走 GCC 直写 qcom,gdsc@，不走 RPMH；
   rsc rpmh-regulator-* 均为 PMIC 稳压器）+ 实测证据（TME 区死）两条独立证据闭合。
   即便补测 cmd-db/RSC 通过，RPMH 也不是 USB PHY 时钟的使能机制，UEFI 原生 PHY init 无出路。

### 9.4 日志状态（重要，归档纪律）
- **本轮 tee 未落盘**：卡死（同步异常死循环）使巡游未跑完，tee 的落盘点（巡游结束后的
  EndOfDxe/ReadyToBoot 及后续 BDS 阶段）未触发。事后从 ESP 拉到的 `caihong-log.txt`
  是**上一轮（df2a071）旧文件**——含完整巡游 + `=== END ===` + 控制台环（BDS/winload），
  但**无 [6y]**（bdcde03 才引入 [6y]）⇒ 必为旧文件。
- 屏幕照片是本轮唯一记录。裁决文字行完整可读（CurrentEL=EL1、PCS-SILENT、
  Synchronous Exception）；部分行的十六进制数值在照片里空白（拍照偏暗或控制台渲染问题，
  不影响裁决——旧日志已证 LogHex32N 记录路径数值正常）。

### 9.5 下一步
- **Path B（Windows 侧 PHY 驱动）= 关键路径**，开始前置调研（s23urs raw-write 胶水、
  rm9 UsbPhyPrep 配方、驱动构建链）。
- （可选，不改 USB 结论）若需补测 Path A 剩余目标（cmd-db/xbl_aop/RSC）：探针表跳过 TME
  重排即可，约十分钟重建一轮。
