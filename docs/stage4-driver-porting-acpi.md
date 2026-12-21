# 阶段 4：驱动移植目标映射 + ACPI 设备模板（caihong / SM8650）

> 决策：GPU **=移植**（非自写）；**相机去掉**（Windows 里几乎用不到）；蓝牙/音频移植优先；modem 不需要。
> 依据：WoA `windows_silicon_qcom_lanai`（含 `docs/RawPLATIDs.md`：pineapple=SM8650 有 audio/camera/gpu/**kiwi‑bt**/sde 各 DT 节点、PlatformTypeID 557=SM_LANAI / 577=SMP_LANAI）；rm9 工装（KMDF+VHF cl/link、`add_irq.py`/`mk_iort_msi.py`/`mk_mcfg.py` 等 ACPI 生成）。

## 1. 移植目标映射（从哪个驱动包、抓什么、绑什么）
统一方法：拿一台**已出 Windows 的高通设备 FFU**（骁龙 X 系笔记本 X1E/XE 最理想；8cx/Surface 次之），离线挂载其 `Windows 分区`，从 `Windows\System32\DriverStore\FileRepository\` 按下面的类去找包，比对 **recon 抓到的 caihong 硬件 ID**，改 INF 的 `HardwareIds` 把 caihong 的 ID 加进去，喂对应固件，装进去测。文件名会随 FFU 变，**以实际 FFU 为准**（下表是定位用的关键字/结构）。

| 外设 | Windows 驱动结构 | 从 FFU 里找什么(关键字) | 绑的 ID / 依赖 | 移植难度 |
|---|---|---|---|---|
| **GPU（确认移植）** | WDDM：**KMD**(`.sys`, qgx/Adreno) + **UMD**(D3D/GL/Vulkan dlls) + **微码固件**(`.bin` 在 firmware 目录) + 经 QCOM **qcxbus**/platform bus 挂载 | `Adreno`、`qgx`、`kgsl`、`gpu`、`*.bin` microcode | ACPI/PCIe GPU 设备 + **IORT/SMMU(GPU SID)** + GPU 供电/时钟(`gfx` GDSC)+ reg 空间 | 高（跨 SoC：X 系 Adreno 同 gen7/IR3 ISA，但电源域/时钟/寄存器基址不同；先占位设备验签名，再逐层喂） |
| **音频** | 类驱动 + **AudioReach(SLAC)** 图 + **ADSP(LPASS/q6, GPR over glink)** + WCD9385 codec + WS APO | `AudioReach`、`WCD`、`q6`、`SLAC`、`ADSP`、`apr/gpr` | ADSP 起来 + GPR/glink + codec I2C/SoundWire + ACPI audio 设备 | 中高（栈重但多为传输层；FFU 有整包） |
| **蓝牙** | QCOM BT（**HCI** over UART/QMI glink）+ WCN(`kiwi`/WCN7850) 固件下载 | `QCOM Bluetooth`、`btfm`、`btfw`、`kiwi`、`qbt` | 与 Wi‑Fi 同芯片（rm9 已让 WCN7850 PCIe 跑通→供电/时钟已在）+ BT UART/QMI 节点 + 固件 | 中（**最可行**：HCI 标准，芯片已活） |
| ~~相机~~ | — | — | — | **已去掉** |

## 2. ACPI 设备模板（把外设描述进 DSDT，caihong 值待 dump）
方法沿用 rm9 `tools/acpi`：对现有 `DSDT.aml` 打补丁加设备节点（或写 `.dsl` 用 `iasl` 编后合入）。下面给**结构骨架**，`<>` 处必须从 **caihong Android DT / dump** 取真值（`/proc/device-tree` 或 DTB）。中断号 = GIC SPI，用 rm9 `add_irq.py` 同款。

```asl
// ---- GPU (Adreno 750) ----
Device (GPU0) {
  Name (_HID, "QCOMxxxx")            // 骁龙 X 包里的 GPU _HID/_CID，或 root-enumerate 占位
  Name (_CID, Package() { "QCOMxxxx", "QCOM0000" })
  Name (_STA, 0x0F)
  Name (_CRS, ResourceTemplate () {
    Memory32Fixed (ReadWrite, <GPU_REG_BASE>, <GPU_REG_LEN>)     // pineapple gpu reg (占位)
    Memory32Fixed (ReadWrite, <GMU_REG_BASE>, <GMU_REG_LEN>)     // GMU
    InterruptResource (GIC, <GPU_IRQ>, Level, ActiveHigh)         // GPU IRQ (占位)
    InterruptResource (GIC, <GMU_IRQ>, Level, ActiveHigh)         // GMU/HFI
    // clocks/power: 经 qcom clock driver 或 _DSD 属性引 <gfx gdsc / clock ids>
  })
  // _DSD: clock-names / power-domains 对应 SM8650 gfx
}

// ---- Bluetooth (WCN7850 / kiwi) ----
Device (BT) {
  Name (_HID, "QCOMxxxx")            // QCOM BT _HID (占位，取 FFU INF 里的)
  Name (_CRS, ResourceTemplate () {
    // 传输：UART(qupv3_se?) 或 glink/QMI；GPIO 唤醒/使能；IRQ
    UartSerialBus(...) 或引 glink 通道
    GpioInterrupt(PullUp, <BT_WAKE_GPIO>, ...)
    InterruptResource (GIC, <BT_IRQ>, Level, ActiveHigh)
  })
  // 固件下载依赖 Wi‑Fi 同芯；需 pmic_glink / ADSP 就绪
}

// ---- Audio (WCD9385 + ADSP) ----
Device (AUD) {
  Name (_HID, "QCOMxxxx")            // AudioReach/WCD _HID (占位)
  Name (_CRS, ResourceTemplate () {
    I2cSerialBus(..., ControllerInitiated, ...)   // WCD codec 控制(CP2Codec)
    // SoundWire master (RX/TX) 若走 SWRM:
    // ADSP/GPR 经 qcom,bus/glink 属性 _DSD 引用
  })
}
```
> 注意：GPU/音频/BT 都要 **IORT/SMMU 描述其 SID**（否则 DMA 被 SMMU 挡），这块 rm9 有 `mk_iort_msi.py`；caihong 的 SID 从 DT `iommus` 属性取。先决仍是 §2 之外的 IORT 生成（已在 peripheral 计划里）。

## 3. 推进顺序（阶段4）
1. 打通 **ESP 控制平面 + WinDbg-over-USB**（F 节，task3）→ 有内核调试器才能改驱动。
2. **驱动 CI 化**：`build-drivers.yml`（GitHub Actions 装 WDK 编 KMDF，见仓库 workflows）→ 主机无需装 WDK。
3. 用 §1 方法**提取骁龙 X FFU 驱动**，先做 **蓝牙（最可行）** 验证移植流水线，再 **音频**，再 **GPU**（GPU 最重，占位→喂固件→调，允许最久）。
4. 每步都：改 INF 加 caihong HW ID → 测试签名 → `run.cmd`+`pnputil` 装 → WinDbg 看崩溃 → 修。

## 4. 可离线备 / 需设备
- 离线：本映射 + ACPI 模板骨架 + 驱动 CI + 控制平面 + recon（均已做/在做）。
- 需设备：caihong GPU/BT/音频的 reg/IRQ/GPIO/SID 真值（DT dump）、recon 枚举、骁龙 X FFU 到手后比对。
