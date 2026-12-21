# 阶段 3：外设 / GPU / 安全 bring-up 计划（caihong / SM8650）

> 依据（均为直接读源码，非二手博客）：
> - `0Re0-8192/rm9-windows-arm64`（**同款 SM8650**，RedMagic 9 Pro，完整 Windows 11 可用）——README 状态表 + `docs/gpt-incident.md` + `src/muchain/MuChain.c` + `drivers/rm9hid/rm9hid.inf` + `tools/acpi/*` + `guest/*`。
> - `Axiang-dev/uefi-caihong`（**同款 caihong/OPD2404**）——`docs/HANDOFF.md`（面板/架构）+ `Binaries/caihong/QcomPkg/Drivers/*`（高通二进制 DXE 全家桶）。
> - 我方仓库现状：`CaiHongSpmiKeys`（SPMI 按键）、`CaiHongUfsHc`（UFS 主机驱动）、固件无 NTFS 驱动、PE 桌面已通（run#85），整机内核曾 900E（run#84）。

## 0. 最重要的认知修正（来自 rm9 实测）
1. **GPU 不需要驱动也能用桌面**：rm9 明确「Display = Windows 桌面/登录走固件 GOP 帧缓冲，CPU 渲染，**无 GPU 驱动**」，且「Not done: GPU」。**所以阶段3的“GPU适配”其实不是装 Adreno 驱动，而是：让 UEFI 暴露一个分辨率/时序正确的 GOP，Windows 用基础显示跑。** Adreno 750 官方无 Windows 桌面驱动，加速是远期可选，不是拦路。
2. **存储是头号变砖风险**：rm9 曾因一次 Windows 启动把**六个 UFS LUN 的 GPT 全部重写**，进 EDL 救回（`docs/gpt-incident.md`）。caihong 上 esp=sda15、windows=sda17、super、userdata **都在 LUN0**，即 **Windows 与 Android 共用同一张 GPT**——更危险。任何整机 Windows 首启前必须先上防护（见 §3）。
3. **架构**：rm9 让 Windows 作为**原厂 Gunyah hypervisor 的 EL1 guest**（不替换 EL2，GIC/ITS 仍由 Gunyah 虚拟化）。我方同属该路线；§4 的看门狗/ITS 处理照此。

## 1. 输入（用户点名：触摸 / USB / 按键）
| 项 | rm9 做法（可借鉴） | caihong 现状 | 落地 | 需设备? |
|---|---|---|---|---|
| 电源/音量键 | 从 PMIC 经 **SPMI** 读（README 实证） | ✅ `CaiHongSpmiKeys` 已实现（PMK8550 PON / PM8550 GPIO6） | 已具备，待真机验按键→ConIn 是否被 bootmgr/winload 读到（§2 菜单/输入前提） | 是（验证） |
| 触摸 | **VHF 根枚举驱动** `Root\RM9HID`（`rm9hid.sys`，WDF1.31），把真实控制器数据注入 Windows HID，PE 里 `hidinstall.ps1` 装；muchain 做 boot-time touch probe | ❌ 无 | 先定 caihong 触控 IC + I2C 总线（从 Android DTS/`i2c-detect` 取），再走「I2C 驱动(UEFI 侧只需枚举给 ACPI 或 Windows 侧自驱)+ HID 注入」 | 是（探 IC + 调驱动）；**驱动骨架/ACPI 可先离线写** |
| USB 主机(键鼠/U盘) | muchain **`usbreplay_part.c`**：把 Android 上 ftrace 学到的 MMIO 寄存器序列回放，起 XHCI/主机；Axiang 则直接用高通 `XhciDxe`+`XhciPciEmulationDxe`+**`UsbPwrCtrlDxe`+`GLinkDxe`+`PmicGlinkDxe`+`UCDxe`**（VBUS/角色经 ADSP glink） | ❌ 之前判定 VBUS 卡 ADSP-UCSI、放弃交互输入 | **正解=走 glink 让 ADSP 把 Type-C 切 source 供 VBUS**：离线研究 usbreplay 序列来源（需 Android ftrace，设备回来后抓），或评估引入 `UsbPwrCtrlDxe`+`PmicGlinkDxe` 路线 | 抓序列需 Android；**方案设计可离线** |
| USB 设备(接PC) | rm9 有 `tools/pc-link`（rm9k UsbDk link）作主调试通道，替代显示器 | 我们有 root ADB(Android 侧) | 阶段3 Windows 侧调试可复用「设备模式连 PC」思路 | 是 |

**结论**：输入里**唯一能纯离线推进**的是「按键→ConIn 验证脚本」「触控 I2C/HID 的 ACPI 描述与驱动骨架」「USB 主机方案的调研」。VBUS/host 序列与触控实测都要设备（且 USB 序列要先在 **Android** 上 ftrace）。

## 2. 显示 / GOP（取代“GPU”）
- caihong 面板（Axiang HANDOFF 实证）：**CSOT NT35652，2120×3000，dual-DSI + dual-DSC，24bpp，DPU `slice_per_pkt = 2`**。
- 我方现在能看到画面（run#83–85 拍到恢复屏/桌面），说明已有某条帧缓冲路径（SimpleFbDxe 或 LanaiPkg 显示初始化）。**任务 = 核对 GOP 分辨率/像素格式与 NT35652 原生一致**，保证 winload 用 `/gfx` 或基础显示驱动接得住。
- rm9 的 `src/muchain/panel_part.c` + `panel_seq.inc` = 在 UEFI 里回放 Android ftrace 学到的面板上电/初始化序列的范式，可对照我们是否已有等价路径。
- 需设备核对的点少（面板已在出图），**可离线做的**是：整理面板时序、比对我们的 GOP 设置。

## 2.5 GPU 真加速（Adreno 750 @ Windows）可行性——诚实评估
用户目标不是「出画面」而是 **GPU 真在高负载渲染**。现状与依据：
- **没有公开的 Windows 版 Adreno 750 驱动**。Qualcomm 的 Windows Adreno 驱动只随**计算平台**（Snapdragon 8cx / Snapdragon X，且 X 系 GPU 是不同 IP）在 FFU 里发，**手机 SoC（8 Gen 3 / SM8650）无官方 Windows GPU 驱动**。
- **Turnip/freedreno 对 Adreno 7xx（含 8 Gen 3）支持很好，但那是 Linux/Android 的 Vulkan（走 KGSL），不是 Windows 原生驱动**。
- **反证**：Arm 高管（MWC 2026‑03）明说「尚未为 Windows 提供 GPU 支持」。rm9（同款 SM8650）也把 **GPU 列为 not done**。
- **唯一的希望线**（低可信，需核实）：有社媒帖称把 **联想小新 Pad Pro GT（Snapdragon 8 Gen 3 / Adreno 750）**适配了 WoA 且「GPU、Wi‑Fi、电源、触摸、键鼠都已驱动」，系统信息里图形卡显示 **Qualcomm Adreno 750**。若属实，则 SM8650 GPU 在 Windows 可用，**方法大概率是移植某 A7xx 世代的 Windows 驱动（骁龙 X 系 FFU）或某泄露/移植驱动**——同 IR3 gen7 ISA，理论可近，但设备 ID / 固件 / 寄存器基址 / UMD 栈都要改，工程量与法务都不小。

**推进计划（需设备 + 后续研究）**：
1. 先按 §2 用 GOP/CPU 渲染把整机 Windows 跑起来（这是拿到可调试系统的前提）。
2. 系统内跑 `dxdiag`/设备管理器，确认 Adreno 750 是否被枚举、有无基本驱动；查 PnP 硬件 ID。
3. 顺着「小新」线索找到作者/仓库/所用驱动包，判定其来源（泄露 FFU？骁龙 X 移植？），再评估对 caihong 的可行性。
4. 若走移植：需要 Adreno 7xx 的 Windows **KMD（`qcuxbus`/`kgsl`-equivalent）+ UMD + GL/Vulkan**，并加 IORT/SMMU、正确的 GPU PCIe/platform 描述——这是**阶段4**级的大工程，非 boot 即得。
> 结论：**GPU 真加速是当前最难、且尚无确证可行路径的一环**；但「出画面用桌面」用 GOP 已可行。先落地 boot + 存储安全 + 无输入操作环，GPU 作为紧接的专项研究，先坐实「小新」那条线。

## 3. 存储安全（⚠️ 整机首启前必做，rm9 血泪）
rm9 的四层防护（照搬次序）：
1. **GPT 备份**：实验前，主机侧离线备份每个 LUN 的首/尾若干扇区（GPT+备份头，很小）。→ 设备回来后 `dd` 拉取；脚本已备（见下）。
2. **GUID 去重**：caihong 若多个 LUN 的分区 unique GUID 重复，`storufs` 上线时会判签名冲突并**重写 GPT**。需先把冲突 GUID 改成唯一（rm9 是改了 LUN0/LUN5）。→ 需先 dump 确认 caihong 哪些 LUN 有冲突。
3. **`SanPolicy=4`**（Windows 镜像里设「新磁盘默认离线」）→ 让 `storufs` 不把 Android 所在盘自动上线、从而不触发重写。**这条可离线烘进镜像**（见 §6 脚本），是 caihong（Windows 与 Android 同在 LUN0）最关键的一条。
4. **UFS 上电写保护 fPowerOnWPEn**：rm9 在 **`ExitBootServices` 前**用 `UfsQueryFlag(base=0x1D84000, opcode=6 SET, Idn=3 fPowerOnWPEn)` 把指定 LUN 置为「下次复位前只读」，并留 **`\NOWP.TXT`**（boot 卷上存在则跳过，方便重刷）。caihong 因 Windows 也在 LUN0，WP 目标 LUN 掩码**必须依 dump 谨慎确定**（别把正在写的系统盘 WP 死）。
   - 落地=我方固件加 **`gBS->ExitBootServices` 包装**（存原始指针再 hook），在调用真 EBS 前发 UFS QUERY(SET_FLAG Idn=3)。**这跟 §4 的看门狗续命是同一个 EBS hook**。
   - 证据：`0Re0-8192/rm9-windows-arm64:src/muchain/MuChain.c`（`UfsQueryFlag`、`mNoWp/NOWP.TXT`、GH_WDT_PING）。
   - ⚠️ 盲发风险：LUN 掩码/base 地址需 caihong dump 校准（同为 SM8650，base `0x1D84000` 大概率一致）。**先写+CI 编过，禁用在默认，设备验证后再启用。**

## 4. 内核看门狗（很可能是 run#84 的 900E 真因）
- rm9 在 **EBS 里对 Gunyah 看门狗发 `GH_WDT_PING`（SMC `0x86000007`）keep-alive**，否则 Windows 起来几秒被咬→复位/掉 dload mode。
- 我方 run#84 换 MADT/FACP 后内核起转圈再崩 **900E**、run#85 换 DSDT 进 PE——差异点很可能就是**整机走得更远、撞上未被喂的看门狗**。
- **动作**：固件 EBS hook 里加 GH_WDT_PING（与 §3.4 同一个 hook 完成）。这是**能离线写、设备验**的高优先项，且直接冲着我们观察到的 900E。

## 5. 其余完整 Windows 依赖（对标 rm9 `tools/acpi/*`）
| 依赖 | rm9 生成器 | 用途 | caihong 状态 | 离线可做? |
|---|---|---|---|---|
| IORT/SMMU | `mk_iort_msi.py` | DMA/IOMMU + MSI 路由，PCIe/Wi-Fi 前提 | 缺（giulia 表亦缺） | 结构可先写，具体 SID 需 DT/dump |
| MCFG/PCIe | `mk_mcfg.py` + muchain `pcie_crm_seq.h/pcie_physeq.h` | WCN7850 Wi-Fi 走 PCIe | 缺 | 序列来源需 Android ftrace |
| MADT ITS | `mk_madt_its.py` | GIC ITS（Gunyah 已虚拟化，注意） | 部分（giulia 移 ITS 无变化） | 可预生成对比 |
| DSDT 热/电 | `DSDT_thermal_for_batt.dsl` + `add_thermal.py`/`add_battery.py` | 电池/热管理（**无热管理会烧硬件**，giulia/rm9 都警告） | 仅 giulia 精简 353B DSDT | 模板可改，具体 TSENS/PMIC 地址需 dump |
| CPU 调频 | `drivers/dbgcap` 软件 governor（Win 自带 PPM 不加载） | 8 核稳定 | 缺 | 驱动可先搭 |
| 中断设备 | `add_irq.py` / RM9I0001 | 触摸/外设 IRQ | 缺 | 随触控一起 |
| 安全 | `safety-lessons.md` | 每次短测、盯温、备 EDL | — | **纪律，先立** |

## 6. 可离线立即交付 / 待办
- ✅ 本文（对标+落地路线，全部带仓库/文件出处）。
- ✅ **SanPolicy=4 已烘进构建流程**：`tools/winbuild/make-image.ps1` 新增「4b) bake SanPolicy」步骤，在 W: 仍挂载时用 `reg load` 写离线 SYSTEM hive 的 `partmgr\Parameters\SanPolicy=4`。**下次重跑构建即自动带上**。
  - ⚠️ 现成的 `windows-ntfs.raw` 是**加这步之前**产出的，未含该值。两条补法（选一）：① 设备回来后在 **PE 里**对该卷跑同一条 `reg load/add`（脚本已就绪，改 `-WinVol` 为 PE 盘符即可）；② 用改好的脚本重建一次镜像。裸 NTFS raw（无 MBR）在主机不便直接挂载改 hive，故走 PE 更稳。
- ⏳ 固件 EBS hook：`fPowerOnWPEn` + `GH_WDT_PING` + `NOWP.TXT`（§3.4 + §4）——先写骨架、默认禁用、CI 编过，设备 dump 校准 LUN 掩码/base 后启用。
- ⏳ 触控：识别 caihong 触控 IC（需 Android DTS/`i2c-detect`）→ rm9hid 式 VHF 驱动 + I2C/HID ACPI。
- ⏳ USB 主机/VBUS：设备回 Android 后 ftrace 抓 dwc3/ucsi 上电序列 → 移植 muchain usbreplay 范式（或评估引入 Qcom `UsbPwrCtrlDxe`/`PmicGlinkDxe` 路线）。

## 7. 首启纪律（rm9/Axiang 红线，写死）
1. **先备份所有 LUN 的 GPT 头/尾**，确认能进 EDL（音量键长按+插 USB）**再**首启整机 Windows。
2. **SanPolicy=4 已在镜像**；Windows 首启**不进盘管/不跑 Windows Update**（联网前先中和，rm9 教训）。
3. **无人值守禁止**：无热管理曾烧电池；每次短测、盯温、备断电。
4. 只在 **sda17（windows）** 读写，绝不动 Android 的 super/userdata/boot_a/b 内容。
