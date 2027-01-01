# WCN7850 Wi‑Fi on OnePlus Pad Pro (OPD2404 / SM8650) — bring-up findings

> 2026-12-31 实测记录。Wi‑Fi 芯片：Qualcomm **WCN7850**（`17cb:1107`，`SUBSYS_110717CB`），挂在 **PCIe0**（RC `17cb:0113`）。  
> 最终结果：**PCIe0 链路 up → Windows 枚举 → `tb710wcn` 中断桥 → `qcwlanhmt8380` 驱动运行 → 自动关联 AP → DHCP → ping 网关/外网全通**；Edge 加 `--no-sandbox --disable-gpu` 可正常开网页。  
> 复用所需代码/脚本见 [`tools/wcn7850_pcie_loader/`](../tools/wcn7850_pcie_loader/README.md)。

## 1. 为什么需要自研 UEFI loader

- caihong‑UEFI（本机当前 UEFI）**不给 PCIe0 上电**（其 DSDT 注释：交接时 PCIe0 未上电，读 ECAM 会同步外部异常，因而没有打包 PCI0/MCFG）。
- 参考平台 Lenovo TB710FU（同 SM8650）在 UEFI 里完成 PCIe0 上电（`TbPcie0BringUp`，KEEP 模式留给 Windows），并在 Windows 侧用 `tb710wcn`（ACPI\TBI0001 GICv3‑MBI 中断桥）+ 打补丁的 `qcwlanhmt8380` 驱动。
- 本机做法：**不改 caihong UEFI FV**，把自研 `PcieWifiLoader.efi`（[`tools/wcn7850_pcie_loader/`](../tools/wcn7850_pcie_loader/README.md)）临时放 ESP 的 `EFI/BOOT/BOOTAA64.EFI` 与 `EFI/Microsoft/Boot/bootmgfw.efi`（原文件 `.wbak` 备份），在 UEFI 阶段完成 PCIe0 上电 + SMMU bypass + 安装 MCFG/SSDT，再链式启动原版 `bootmgfw`（`bootmgfw_win.efi`）。

## 2. 硬件事实（全部来自本机运行 DT / `/proc/iomem` 实测）

| 项 | 值 |
|---|---|
| MCFG ECAM | `0x60000000`（bus 0..1，1 MiB/bus）；Bus1 Dev0 EP cfg = `0x60100000` |
| RC / EP | `17cb:0113` / `17cb:1107`（WCN7850，`class 0x028000`） |
| PCIe windows | IO `0x60200000`/1 MiB；MEM `0x60300000`/61 MiB（ATU 用 `CFG_B=0x60100000`） |
| **TLMM pin tile** | **`0x0F100000`**（GPIO n 页 = `0x0F100000 + n*0x1000`）；`0x0F000000` 是控制器全局 tile（DT `pinctrl@f000000` 的 reg `0x0F000000/0x1000000` 是两 tile 的超集） |
| GPIO | PERST=94、CLKREQ=95、WAKE=96、WLAN_EN=16、BT_EN=17、SW_CTRL=18/19 |
| 电源轨（cmd‑db 名） | `smpc1` 1.315 V、`smpc6` 1.863 V、`smpc3` 0.916 V、`smpc2` 0.976 V、`smpi4` 0.94 V、`ldoc3` 1.2 V、`ldob15` 1.8 V、`ldoi1` 0.88 V、`ldoi3` 1.2 V（`ldok6`、`clka1` 不在本机 cmd‑db，跳过） |
| SMMU | Apps SMMU `0x15000000`；`iommu-map`: RID 0→SID `0x1400`，RID 0x100→SID `0x1401`（EP） |
| MSI | GICv3‑MBI doorbell `0x17110040`；SPI 800..815（`tb710wcn` 用 16 条）；SSDT `WIRQ`（`ACPI\TBI0001`）声明同一组 SPI |
| `_PRT` INTA..D | GSI 181..184（DT SPI 0x95..0x98 + 32） |
| AOP QMP | DT `power-controller@c300000`（`qcom,aoss-qmp`，reg `0xc300000/0x400`）+ `qcom,qmp-aop` mbox：**标准接口是 mailbox/SMEM**，不是 TB710FU 用的 legacy 直写 `0xC300000` 寄存器 |

## 3. 三个关键坑（都踩过并定位）

### 3.1 TLMM pin tile 基址 → SoC 硬锁 / `900E`（最贵的坑）

- SM8650 的 TLMM 分 tile：`0x0F000000` 全局 tile，**逐引脚寄存器 tile 在 `0x0F100000`**。
- 若按 DT 节点基址写 `TLMM_B=0x0F000000`，GPIO94 的 `0x0F000000 + 0x1000*94 = 0x0F05E000` 落在两 tile 之间的空洞——**第一次写 `0x0F05E004` 就触发总线硬锁**（CPU 中断饿死，连 UEFI 150 s 定时器看门狗都进不去，最终硬件看门狗把设备送进 `Qualcomm HS-USB Diagnostics 900E`）。
- 定位方法：在 loader 里给每次 MMIO 读/写前后加**立即落盘**日志（ESP FAT 追加写 + Flush），日志精确停在 `[GPIO] pin=94 W out@0xf05e004 <= 2`。
- 旁证：同设备 caihong 触控驱动的踩坑注释（`0x0F030000` 错 → `0x0F130000` 对，GPIO161=`0x0F1A1000`）；TB710FU 的 `TB_TLMM_B=0x0F100000` 是对的。
- 修正后：GPIO 读写正常（回读 `pre(cfg=0x1 io=0x0)` 等），后续 GCC/TCSR/PARF/PHY/DBI/ATU/RPMh/MSI/SMMU 全部写成功——**本机并未出现 caihong 文档担心的“GCC/TCSR 写被 XPU 拦”**。

### 3.2 caihong BDS 的短路径设备名 → 链式启动失败

- 用 `MsBootPolicy`（MsTemp）由 BDS 级联加载的镜像，`LoadedImage->FilePath` 是**短路径**：只有 `Media/FilePath(\EFI\BOOT\BOOTAA64.EFI)` 节点，**没有 `HD()` 节点**。
- 旧代码扫描 `FilePath` 找 `HD()` 前缀得到 `prefixLen=0` → 打印 `could not locate HD() node` 后 halting（之后 150 s 看门狗冷重启）。
- 解决：用 `li->DeviceHandle` 的 `EFI_DEVICE_PATH_PROTOCOL`（SimpleFS 卷句柄自带的 `.../HD(1,...)` 路径，End 节点前全部拷入）作为前缀，再接 `File(\EFI\Microsoft\Boot\bootmgfw_win.efi)` + End 节点；`LoadImage/StartImage` 成功，Windows 正常启动。

### 3.3 QMP `wlan_pdc`（跳过即可）

- TB710FU 上电序里会 `QmpOpen()`（legacy 描述符 magic `"MAIL"`）发 16 条 `wlan_pdc` 给 AOP PDC。OPD2404 的 DT 是 `qcom,aoss-qmp` + mbox/SMEM（Linux 走标准 aoss_qmp mbox），直写 `0xC300000` 不是标准路径，也可能被固件状态影响。
- 实测：**`SKIP_QMP` 开关跳过 QMP + wlan_pdc 后，链路训练、MSI、qcwlan 加载、关联全正常**（主电源由 RPMh `RailSet` 直接拉）。`wlan_pdc` 只是 AOP 低功耗休眠角预设，非基本功能必需。loader 保留 QMP 代码（含逐寄存器日志）以便后续研究。

## 4. 上电先后顺序（loader 实测日志摘要）

```
[PCIE] pre: gpll0=0xe0000005 pcie0_gdsc=0x22f801 phy_gdsc=0x222801 tcsr_clkref=0x0
[PCIE] pmk8550 gpio3 apid=550 owner=0 -> sleep clk configured
[GPIO] pin=94/95/96 pre-power cfg writes ...
[PCIE] SKIP_QMP: skipping QmpOpen + wlan_pdc
[PCIE] sw_ctrl / sm-seq(13 项+分支 7 项) / rails(9 个 cmd-db 地址) ok=1/1/1
[GPIO] pin=17(BT_EN) pin=16(WLAN_EN) pin=95(CLKREQ) pin=96(WAKE) pin=94(PERST low) ...
[PCIE] CRM_PWR -> GCC/TCSR clock enable -> PARF config -> PHY seq(115 项) phy214=0x86
[PCIE] release PERST -> DBI config -> poll: pass0 t=100ms ltssm=0x111 dbg1=0x8000010 linkup=1
[PCIE] timing us: crm=69ec phy=93f9 perst=c6d9 clkreq_in=0 wake_in=0
[PCIE] RC cfg: id=0x11317cb cmd=0x100000 class=0xff000000 lnksta=0x30210008
[PCIE] EP cfg: d0f0=0x110717cb cmd=0x100000 class=0x2800001 bar0=0x4
[PCIE] EP MSI pre-armed cap50=0x14b7005 lo=0x17110040
[SMMU] sid=0x1401 smr[106]=0x80001401 s2cr=0x46 cb=70
[PCIE] KEEP: left UP (RP class=0x6040000 EP vid/did=0x110717cb)
[ACPI] InstallAcpiTable(MCFG) st=0x0 key=10
[ACPI] InstallAcpiTable(SSDT) st=0x0 key=11
[BOOT] LoadImage(bootmgfw_win.efi) st=0x0 -> StartImage(...)
```

## 5. Windows 侧（w02a–w06 实测）

1. **`w01d`**：`ACPI\PNP0A08\0` OK、`PCI\VEN_17CB&DEV_0113` OK、`PCI\VEN_17CB&DEV_1107` 枚举（装驱动前 `CM_PROB_FAILED_INSTALL`）；安装 `tb710wcn`（`ACPI\TBI0001`）→ OK；日志 `Connected 16/16 GICv3-MBI SPI vectors!`。
2. **`w02a`**：自签测试证书 → 签 `qcwlanhmt8380.sys`/`.cat` → `pnputil /add-driver qcwlanhmt8380.inf /install` exit=0 → 设备 `Qualcomm(R) FastConnect(TM) 7800 Mobile Connectivity System` status=OK，`sc query qcwlan` RUNNING，`Get-NetAdapter` 出现 `WLAN`（00‑03‑7F‑xx）与 `WLAN 2`（次要）；`tb710wcn.log`：`Found qcwlanhmt8380.sys`、`QCL_START seq=1`、`QCL_ACTIVE_KICK irqs: 10 53 4 8 1017 185 … disp: 12 55 4 4 523 185` → **GICv3‑MBI SPI 800..805 中断在正常投递**。
3. **`w03`**：`netsh wlan add profile` 加入 WPA2‑PSK profile（`connectionMode=auto`）→ 3 s 内 `WLAN` status=Up（WlanSvc 自动关联）→ `ipconfig` 拿到 DHCP IPv4/网关 → **ping 网关 3/3、ping 223.5.5.5 2/2 全通**；`netsh wlan show interfaces` 显示 SSID。连上后 Windows 自动对时。
4. **`w04`–`w06`（Edge 排查）**：默认启动 Edge 打开 baidu/bilibili 均白屏“无标题”（`--disable-gpu` 单独不够；`ProxyEnable=0`、`curl` 对两站都是 HTTP 200，bilibili 另返回站方风控验证码页）。`--no-sandbox --disable-gpu --user-data-dir=<独立目录>` 时：本地 `file://` 页与 `https://www.baidu.com/`（标题 `百度一下，你就知道`）渲染正常。→ **Wi‑Fi/网络层正常；Edge 默认启动白屏是 Edge 自身沙箱/环境问题**。

### 位置权限门控（Win11 24H2，未解但不阻塞）

`netsh wlan show networks` 与原生 `WlanScan`/`WlanGetAvailableNetworkList` 返回 `ERROR_ACCESS_DENIED`（提示需要位置权限）。尝试过并写入：`HKLM/HKCU\...\CapabilityAccessManager\ConsentStore\location`（含 `NonPackaged`）= `Allow`、`HKLM\SYSTEM\CurrentControlSet\Services\lfsvc\Service\Configuration\Status=1`（原为 0，重启后仍被拒）、`DisableLocation=0`，均无效。**不影响**：`netsh wlan add profile`、自动关联、`netsh wlan show interfaces`、DHCP/ping。

## 6. 复现步骤（概要）

1. 按 [`tools/wcn7850_pcie_loader/`](../tools/wcn7850_pcie_loader/README.md) 编译 `PcieWifiLoader.efi` + `WCN7850.aml`，部署到 ESP（`.wbak` 备份 + `bootmgfw_win.efi`），放 `SKIP_QMP` 开关；
2. 进入 Windows（本机为 `fastboot boot` caihong UEFI RAM 镜像）；此时设备管理器里是 `PNP0A08` + `17CB:1107`（未知设备）、`ACPI\TBI0001` 未知；
3. 获取并打补丁 `qcwlanhmt8380`（上游 `Qualcomm-Reference-Drivers` 的 `8380_CRD/200.0.57.0` + `TB710FU-WOA` 的 `patch_qcwlan.py`），连同 `tb710wcn` 一起按 [`windows/install_and_verify.ps1`](../tools/wcn7850_pcie_loader/windows/install_and_verify.ps1) 签名安装；
4. `netsh wlan add profile` 加入 WLAN profile（WPA2‑PSK），等待自动关联，`ipconfig`/`ping` 验证。

## 7. 未完成 / 后续

- 音频 —— 下一步（同一颗 WCN7850 的蓝牙 UART 已完成 bring-up：见 [`BLUETOOTH-WCN7850.md`](BLUETOOTH-WCN7850.md)）；
- `ldok6`/`clka1` 的 cmd‑db 别名；QMP wlan_pdc 是否需要（可改用 kbuild 的 mailbox 协议）；
- Edge 白屏根因；Win11 位置门控真正开关；
- 长时间稳定性 / radio 开关 / 低功耗（当前 `SKIP_QMP` 未设置 AOP 休眠角）。
