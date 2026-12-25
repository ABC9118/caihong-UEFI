# caihong（OnePlus Pad Pro / OPD2404，SM8650）输入设备方案可行性分析

> 日期：2026-12-23 · 设备：caihong / OPD2404（OnePlus Pad Pro，SM8650，Mu-Silicium UEFI + Windows 11 ARM64 26100）
> 目的：在 Windows 侧当前**没有任何可用输入设备**的前提下，评估触摸、按键、USB、Pogo 键盘四条路线的成本与收益，并给出实施顺序。
> 收编注（2026-12-23 memory-bootstrap）：本文自本地草稿区（原 `GitHub仓库克隆/docs/input-device-analysis.md`，已删）收编入库，内容不变；仓库事实以本库为准。

---

## 1. 结论先行

| 排序 | 方案 | 难度 | 现状缺口 | 能得到什么 |
|---|---|---|---|---|
| ① 立刻做 | **音量键 + 电源键（SPMI）→ 键盘事件** | 小 | 只需一个 Windows 侧内核驱动 + 用户态小工具，不碰 UEFI | 2 个按键映射为 Tab/Enter/方向键，配合屏幕键盘可完成基本操作 |
| ② 主线 | **触摸 NT36532（ACPI\NVT36532）** | 中 | SE4 时钟/引脚未初始化；上次启动报 `0xC0000018` | 完整触摸 + 屏键，平板脱离外设可用 |
| ③ 备选 | **USB OTG Host（DWC3 强制 Host + PNP0D10）** | 中偏大 | UEFI 强制 Host、ACPI 节点、OTG 5V 供电、eUSB2 约束 | 真 USB 键鼠 + hub |
| ④ 不做/最难 | **Pogo 磁吸键盘（tinno,pogo_keyboard）** | 大且不确定 | 需要键盘配件；tinno 私有 UART 协议，无现成驱动 | 键盘 + 触控板 |
| — | 蓝牙键盘 / 网络远程 | — | 无 WLAN/BT 驱动栈，无网络 | 不可行 |

**建议路线**：先做 ① 拿到"立刻可用"的输入（当天可验证），主线投入 ② 触摸；③ 视 UEFI 构建与供电探索进度再上；④ 除非已有键盘配件且愿意逆向，否则不碰。

---

## 2. 设备与当前状态（证据）

### 2.1 Windows 侧实测设备清单（`pnputil /enum-devices /connected`，ca8 会话导出）

- 存在且仅有以下 ACPI 设备：`ACPI\NVT36532`（触摸）、`ACPI\QCOM0750`（GPU）、`ACPI\QCOM24A5`（UFS）、`ACPI\QCOM8050/8052/8054/8055/8056`、`ACPI\QCOM8073`、CPU×8、`ACPI_HAL\PNP0C08`。
- **没有**：USB 主机控制器 / PNP0D10、GPIO 按键、I2C/SPI 控制器、Pogo 键盘、HID 输入设备。
- `ACPI\NVT36532\0` 绑定 `oem0.inf` 后状态：
  - 问题代码 12（`CM_PROB_NORMAL_CONFLICT`），问题状态 `0xC0000018`（`STATUS_CONFLICTING_ADDRESSES`）。
  - `setupapi.dev.log`：`Device 'ACPI\NVT36532\0' required reboot: Device has problem: 0x0c (CM_PROB_NORMAL_CONFLICT), problem status: 0xc0000018`。
- 当前触摸驱动 `caihongtouch.sys` 已改名为 `.off`（系统目录与 DriverStore 各一处），避免开机加载后影响启动。

### 2.2 驱动安装过程（ca8 实测日志）

| 步骤 | 结果 |
|---|---|
| `date 2026/12/22`（修正 RTC=2024 导致的证书“不在有效期”） | 成功 |
| `certutil -addstore Root / TrustedPublisher caihongtouch-test.cer` | 成功（证书已在存储中） |
| `pnputil /add-driver caihongtouch.inf /install` | 导入成功，发布为 `oem0.inf`；返回 3010（需重启完成安装） |
| 驱动签名校验 | `Signer Score = 0x0F000000 (Authenticode)`，`Signer Name = caihong-woa-touch-test` |
| 设备启动 | 失败：Code 12 / `0xC0000018` |

即：**签名、证书、测试模式、驱动存储导入全部通过，只差“设备启动/资源”这一步**。

### 2.3 UEFI 侧已有能力

- 存储链（UFS/SCSI/FAT）可用，能引导 Windows；ACPI 表由固件生成。
- **SPMI 只读已实证**：`CaiHongSpmiKeys` 在 DXE 阶段通过 SPMI arbiter observer 读出 `PON APID=533`、`GPIO6 APID=559`，无 XPU fault。
- **USB Host 未初始化**：`CaiHongUsbPhy` 因 XPU 撤销；Bds 的 `USB Storage` 探测失败为已知行为。
- **SE4（触摸 SPI）未初始化**：UEFI 全程没有碰 QUP1 SE4 的时钟/引脚。

### 2.4 本机 DT（live.fdt，2026-12-20 抓取）关键节点

| 节点 | 关键属性 |
|---|---|
| `/soc/qcom,qupv3_1_geni_se@ac0000/spi@a90000` | `compatible=qcom,spi-geni`，`status=ok`，`reg=0xa90000+0x4000`，`interrupts=<0 0x165 4>`（hwirq 357 → Windows GSIV 0x185），`clocks=<0x2c, 0x6c>` |
| `.../spi@a90000/nt36532@0` | `compatible=novatek,nf_nt36532`，`status=ok`，`interrupts=<0xa2 0x2002>`（GPIO162，下降沿） |
| `.../spi@a90000/goodix-berlin@0` | `status=disabled`（本 SKU 不用，忽略） |
| `/soc/ssusb@a600000/dwc3@a600000` | `compatible=snps,dwc3`，`reg=0xa600000+0xd93c`，`interrupts=<0 0x85 4>`（hwirq 133 → GSIV 0xA5） |
| `/soc/ssusb@a600000` | `compatible=qcom,dwc-usb3-msm`，`reg=0xa600000+0x100000`＋`0x1fc6000+4`，含 5 路 clocks |
| `/soc/pogo_keyboard` | `compatible=tinno,pogo_keyboard`，`status=ok`，`tty-name-string=ttyHS5`，`uart-tx-en-gpio=GPIO14`，`uart-wake-gpio=GPIO137`，`keyboard-name-strings=OPPO Pad 3 Pro Keyboard / OnePlus Pad Pro Keyboard / OnePlus Pad Smart Keyboard`，`touchpad-xy-max=2764×1630` |
| `/soc/gpio_keys/vol_up` | 实际是 **VOL DOWN**：`gpios=<pm8550-gpio, GPIO6>`，`linux,code=114`，debounce 15 ms |
| 电源键 | `pmk8550 pon_hlos@1300:pwrkey`，code 116 |

其他已确认地址（来自仓库文档/外部分析）：

- 触摸：SE4 基址 `0x00A90000`，IRQ `GPIO162`，reset `GPIO161`，CS `GPIO51`，SID `0xA3`，12 MHz；控制器 IRQ GSIV `0x185`。
- USB：DWC3 `0x0A600000`，`QSCRATCH = DWC3 + 0xF8800 = 0x0A6F8800`，`HS_PHY_CTRL = +0x10 = 0x0A6F8810`；IRQ `0xA5`；`hsphy@88e3000`、`ssphy@88e8000`。
- SPMI：`ARB_CORE 0x0C400000`、`ARB_CFG 0x0C42D000`、`ARB_OBS 0x0C440000`；PPID `0x013`（PON）/`0x18D`（GPIO）；APID 533 / 559；命令字 `(1<<27)|((addr&0xFF)<<4)`，状态 `+8`、数据 `+0x18`。

---

## 3. 方案逐项分析

### 3.1 方案 ①：音量键 + 电源键（SPMI）→ 键盘输入

**可行性依据**

- UEFI 里同一套 SPMI arbiter 只读代码已跑通（`CaiHongSpmiKeys`，无 XPU fault），地址、APID、PPID 全部活体确认。
- Windows 内核驱动可用 `MmMapIoSpace` 映射 `0x0C400000/0x0C42D000/0x0C440000` 三个窗口，轮询/读 `GPIO6`（VOL DOWN）与 `PON`（PWR）状态位；不需要写任何关键寄存器，硬件风险最小。
- 部署链路已就绪：`testsigning`、`nointegritychecks` 已在 BCD；`caihong-woa-touch-test` 证书已在 Root 与 TrustedPublisher；Startup 脚本可安装并启动服务。

**需要做的事**

1. KMDF 小驱动：映射 SPMI 窗口 → 读取两键的原始状态 → 去抖 → 通过 IOCTL 上报事件。
2. 用户态 helper（开机自启）：把事件转成键盘输入 —— 两条路：
   - 简单：`SendInput` 注入 Tab/Enter/方向键（不需要 VHF，注意完整性级别与安全桌面限制）；
   - 更原生：驱动创建 VHF HID 键盘子设备（`vhidmini2` 套路），系统级生效。
3. 映射可先定：`VOL DOWN` → Tab（移动焦点）/ Down；`PWR` → Enter；长按/双击可作为修饰（如 Shift+Tab、Esc）。
4. 配合 Windows 自带屏幕键盘（`osk.exe`）或自绘简易键盘 UI 完成文字输入。

**风险/局限**

- 只有 2 个物理键，交互带宽有限，属于"救急输入"。
- 电源键不能长按（PMIC PON 硬件级复位）；只读短按状态位即可。

**工作量**：小（纯 Windows 侧，1 个驱动 + 1 个启动项），无需重编/重刷 UEFI。

---

### 3.2 方案 ②：触摸 NT36532

**现状**

- Windows 已有 `ACPI\NVT36532` 节点；`caihongtouch.sys`（从 tb710touch 移植，改 3000×2120、换本机固件 `FW_NT36532_HUAXING.img`）已编译、签名、导入驱动存储。
- **根因 1（最主要）**：`tb710touch`/`caihongtouch` 源码全程不写任何时钟：只出现 `0x00A90000`（SE4）、`0x0F1A1000`（GPIO161）、`0x0F1A2000`（GPIO162），只做 `SeReinit` 配 SE 自身寄存器；它**假定 UEFI 已把 QUP1 SE4 的时钟、SPI 引脚复用和复位引脚配置好**。而 caihong 的 UEFI 从未碰过 SE4（参考设备 TB710FU 的 UEFI 里有 `GPNT36532` 节点做了这件事）。**（时代注记 2026-12-25：本根因仅适用 GENI/SE4 路线——该路线已冻结；v1.1.0.0 起改道 TLMM bit-bang，驱动不写任何 SE4/GCC/SMMU 寄存器、不依赖 UEFI SE4 上电，见本节末 2026-12-24 更新块与 docs/gpu-multisystem-plan.md §4.1。）**
- **根因 2（待核）**：绑定 oem0.inf 后设备 start 返回 `0xC0000018`（Code 12 资源冲突），`setupapi.dev.log` 记录 `Device has problem: 0x0c (CM_PROB_NORMAL_CONFLICT), problem status: 0xc0000018`。需要对照 ACPI 节点 `_CRS` 与驱动占用的资源（内存/中断）定位。

**新发现的同代开源参考（关键）**

`SharkyWoA/NovatekTouch`（Xiaomi Pad 6S Pro / sheng，SM8550，同样是 **NT36532E**，同样挂在 **SE `0xA90000`**，同样 **GSIV `0x185`**）：

- 源码 `src/GeniSpi.c`（24 KB）+ `src/SmmuBypass.h`：**在 Windows 驱动内部**完成 GENI SPI 初始化（SE 配置、DMA、中断）与 SMMU bypass；
- 其 `SSDT_Sheng.asl` 的 `TPL0` 给出可直接照抄的 `_CRS` 模板：

```asl
Device (TPL0) {
    Name (_HID, "NVTK3653")
    Name (_CRS, ResourceTemplate () {
        Memory32Fixed (ReadWrite, 0x00A90000, 0x00004000)   // QUP1 SE4 / spi4
        Interrupt (ResourceConsumer, Level, ActiveHigh, Shared, ,, ) { 0x000000F0 }  // TLMM summary GPIO 触摸中断
        Interrupt (ResourceConsumer, Level, ActiveHigh, Exclusive, ,, ) { 0x00000185 } // QUP1 SE4 GIC_SPI 357 + 32 = 389
    })
}
```

（注：sheng 的触摸 GPIO 是 25 → TLMM summary GSIV 240；caihong 的触摸 GPIO 是 162，summary IRQ 号需按本机 TLMM 组号换算后填写，不能直接照抄 0xF0。）

**两条实施路径**

- **路径 A（推荐先试，改动最小）**：把 Sharky 的 GENI SPI 初始化 + SMMU bypass 思路移植进 `caihongtouch.sys`，在 Windows 驱动内自己上电/配 SE4（SM8650 与 SM8550 同 IP、同基址，寄存器布局高度一致）；同时修 ACPI `_CRS`（补 mem 0xA90000 + SE IRQ 0x185 + 触摸中断）。不需要 UEFI 侧 QUPFirmware，但需确认 SM8650 GCC/XPU 是否放行 SE4 时钟（sheng 的做法是驱动内直接写，值得先在 caihong 上验证）。
- **路径 B（备选）**：在 caihong UEFI 里通过 XBL/ABL 提供的 **QUPFirmware 协议**配置 SPI SE4 为 master 并在 `ExitBootServices` 时保持上电（文档早期结论）；风险是协议实例是否存在、XPU 是否放行。

**下一步验证顺序**（每次改动都可通过 `fastboot boot` 进 Windows 后经 Android 侧 adb 回收日志，无需键盘）

> 2026-12-24 更新：本节 1-2 步已由真机取证闭合——①ACPI 不必动：部署固件的 TSC1 _CRS = mem 0xA90000 + IRQ 0x185 形状正确（hive LogConf 解码实证），NVT36532 ConfigFlags=0 无 Code 12；`0xC0000018` 历史冲突 = 已修复的 SPI4 自冲突节点（70b5fd7）+ 部署固件已是修复后形态（QCOM8054\4 仅为 hive 残留死条目）。②根因改写：T0 崩溃真因是 bit-bang 运输层的 TLMM pin 页基址错误（0x0F030000 → 应为 0x0F130000；pin 寄存器文件在 0x0F100000 tile，0x0F000000 是全局 tile），不是 XPU 写墙——v1.2.0.0 已落码（逐写标记 bb t1..t10 + 读回 + 部署链 purging/md5/ESP 通道），详情与判据见 `docs/gpu-multisystem-plan.md` §4.1 的 2026-12-24 收口块。路径 A（驱动内 GENI 上电）维持冻结：GCC 投票被 XPU 拦（UEFI 期同步异常 + Windows 期 900E 双证）；bit-bang 是已验证可行形态（同 SoC 三份工作参考：tb710touch 常量、mojito 运输层、caihongprobe 读值）。

**风险**：XPU 时钟锁（路径 A 绕开 UEFI，但也可能被拦）；ACPI 资源冲突定位需要读 DSDT；SE4 上电异常时早期在 PE 触发过 WHEA 0x124（驱动配错时钟时），所以第一步只做最小读探针，逐步加功能，避免再次陷入"开机失败"。

---

### 3.3 方案 ③：USB OTG Host（接 USB 键鼠）

**可行性依据**

- shawude/oneplus13-sm8750-woa（SM8750，OnePlus 13）公开补丁已在真机验证 USB OTG Host（v35 起）：BDS 与 EBS 两个时点读 DWC3 寄存器（`GSNPSID 0xC120`/`GCTL 0xC110`/`GUSB2PHYCFG 0xC200`/`GUSB3PIPECTL 0xC2C0`，基址 `0x0A600000`），写 `QSCRATCH_HS_PHY_CTRL` 清 Device 强制 VBUS/SESSVLD 位，置 `GCTL PRTCAPDIR[13:12]=1`（Host）并关时钟门控，DSDT 加 `PNP0D10`；Windows 原生 `USBXHCI.SYS` 接管，键盘鼠标、hub、U 盘可用。
- 本机地址链完全对得上：DWC3 `0x0A600000`、IRQ GSIV `0xA5`；`QSCRATCH=0x0A6F8800`、`HS_PHY_CTRL=0x0A6F8810`（OnePlusOSS sm8650 内核 `dwc3-msm-core.c` 的 `QSCRATCH_REG_OFFSET=0xF8800`，与 shawude sm8750 值一致）。
- `oneplus-open-windows` 仓库的 `drivers/usb/OpenUsbHost` 提供了 `PNP0D10` 的 ACPI SSDT 模板与接入契约（USBXHCI 绑定 PNP0D10、取第一段 Memory 描述符为 `0x0A600000`、GSIV `0xA5`）。

**需要做的事**

1. UEFI（Mu-Silicium）在 BDS/EBS 强制 DWC3 进 Host 模式并保持；
2. ACPI 增加 `PNP0D10` 节点（Memory 0x0A600000 + 0x100000，IRQ 0xA5，`_CCA=0`）；
3. OTG 5V VBUS：通过 PMIC GLINK 打开 PM8550B 的 5V OTG Boost（参考 `OpenChargerKeeper`）；不打开则只能接自供电设备/带供电 hub；
4. 规避已知坑：不要写 eUSB2 repeater 寄存器 `0x7FD`（`tb710batt` 清零它导致 USB 枚举失败）；`bcdedit /debug off`（避免 USB-EEM 调试占用）。

**风险**

- 需要能重编 UEFI 并以 `fastboot boot` 出镜像验证（比 Windows 侧迭代慢）；
- `pad2-os` 的 UEFI 规格警告：USB 会话启动依赖原厂认证 ADSP 固件做充电角色与供电控制，OTG 5V 不一定能从 UEFI 打开；
- XPU 是否允许 DWC3/QSCRATCH 写，需真机试（shawude 的 SM8750 可行，说明至少同 IP 大概率可行）。

**收益**：最大（物理键盘 + 鼠标 + hub）。

---

### 3.4 方案 ④：Pogo 磁吸键盘

- 硬件接口：`tinno,pogo_keyboard`，UART `ttyHS5`，pogo 供电 GPIO100，`uart-tx-en` GPIO14，`uart-wake` GPIO137；键盘名 "OPPO Pad 3 Pro Keyboard / OnePlus Pad Pro Keyboard / OnePlus Pad Smart Keyboard"；带触控板（2764×1630）。
- 问题：
  1. **需要实际拥有该磁吸键盘配件**；
  2. Windows 无 UART 驱动、无该键盘协议驱动；Sharky 的 `NanosicKeyboard`（WN8030，UART）是小米 sheng（ACPI `NANO8030` @ `0x884000`）的键盘，带 QTEE MiAuth 认证，**不能直接假定兼容** OnePlus/tinno 键盘；
  3. 需要从 Android 侧（内核 tinno 驱动/抓包）逆向协议再写 Windows HID 驱动。
- 结论：除非已有键盘且愿意逆向，否则不建议作为首选。

---

## 4. 实施路线图

### Phase 1（救急，当天）：按键 → 键盘输入

1. 写 KMDF 驱动 `caihongspmi`（只读）：映射 `0x0C400000/0x0C42D000/0x0C440000`，轮询 PON（APID 533）与 GPIO6（APID 559），输出两键状态（单按/长按区分）。
2. 写用户态 helper（或 VHF 键盘）把键映射为 `Tab` / `Enter` / 方向键，开机自启。
3. 验证：Windows 里打开记事本/开始菜单，按 VOL DOWN 移动、按 PWR 确认；配合 `osk.exe` 打字。

### Phase 2（主线）：触摸 NT36532

1. 导出/反编译当前 DSDT，核对 `NVT36532` 的 `_CRS`；对照 sheng TPL0 模板补资源；
2. 恢复 `caihongtouch.sys`（`caihongtouch.sys.off` → `.sys`），观察 `0xC0000018` 是否消失；
3. 移植 `SharkyWoA/NovatekTouch` 的 `GeniSpi.c`/`SmmuBypass.h` 思路做 SE4 初始化 + 读 ID（SID `0xA3`）探针；
4. SPI 通后接完整 NT36532 协议（坐标/触控），去掉临时按键依赖。

### Phase 3（可选）：USB OTG Host

1. 参照 shawude 补丁在 caihong UEFI 里加 DWC3 Host 强制；
2. ACPI 加 `PNP0D10`（0x0A600000，IRQ 0xA5）；
3. 解决 OTG 5V（PMIC GLINK / 或先使用带供电 hub）；
4. 验证 `pnputil /enum-devices /class USB` 出现 XHCI + HID 键鼠。

---

## 5. 风险与约束清单

- **XPU**：UEFI 直接写 GCC/QUP 时钟寄存器曾被 XPU 拦（`CaiHongUsbPhy` 因 XPU 撤销即为此）；SPMI 只读取证无 fault。
- **eUSB2 repeater `0x7FD` 禁区**：任何 charger 驱动都不许清零它，否则 USB Host 枚举失败（联想 tb710batt 教训）。
- **触摸 SE4 未上电时启动驱动**：曾在 PE 触发 WHEA `0x124`；调试期每次只加最小写操作，并保留回退手段（驱动 `.off` 改名）。
- **开机恢复/强制断电**：连续强制断电后旧版 `BOOTSTAT.DAT` 会触发恢复界面；当前已设 `bootstatuspolicy IgnoreAllFailures`、`recoveryenabled No`，并删除了 `BOOTSTAT.DAT`（保留 `.bak`）。
- **签名**：当前 `testsigning=Yes`、`nointegritychecks=Yes`，`caihong-woa-touch-test` 已在 Root/TrustedPublisher；新驱动可沿用同证书 + `testsigning`。注意 RTC 需在 2026 年证书有效期内（脚本里用 `date 2026/12/22` 修正过）。

---

## 6. 参考与数据来源

| 来源 | 用途 |
|---|---|
| `stage1c-real-device-evidence.md`（本仓库 docs/） | 触摸/按键/USB/Pogo/SPMI 活体证据、地址、IRQ、GPIO |
| `lenovo-tb710fu-package-analysis.md`（本仓库 docs/） | 触摸驱动移植情况（tb710touch → caihongtouch）、eUSB2 禁区、OpenUsbHost 等 |
| `stage1c-cross-repo-audit.md` / `stage2-prep.md`（本仓库 docs/） | shawude SM8750 USB Host 强制方案、QSCRATCH 地址链、XHCI 结论 |
| `未脱敏/live-fdt-20261220/live.fdt`（**本地仅存**，工作区仓外，含序列号） | 本机 live DT：spi@a90000 / nt36532 / dwc3 / pogo_keyboard / gpio_keys |
| `SharkyWoA/NovatekTouch`（GitHub） | NT36532E Windows 驱动 `GeniSpi.c`、`SmmuBypass.h`、TPL0 `_CRS` 模板 |
| `SharkyWoA/NanosicKeyboard`（GitHub） | Pogo 键盘驱动参照（WN8030 + QTEE MiAuth，小米设备） |
| `SharkyWoA/QcomPower` / `QcomUsb`（GitHub） | GPIO 按键 / DWC3 驱动参照 |
| `oneplus-open-windows/drivers/usb/OpenUsbHost` | PNP0D10 SSDT、USBXHCI 绑定契约、5V OTG boost 步骤 |
| ca8 会话日志（`ca_log.txt`、`setupapi.dev.log`、`ca_drv.txt`、`ca_dev.txt`） | 驱动导入/sign/设备 start 0xC0000018 证据 |
