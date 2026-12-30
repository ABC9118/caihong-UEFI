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
