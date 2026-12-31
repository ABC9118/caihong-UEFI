# PcieWifiLoader.efi — OPD2404 WCN7850 PCIe0 bring-up + ACPI installer + chain loader

一个零依赖的 UEFI 应用（AArch64，`/SUBSYSTEM:EFI_APPLICATION`），用于在**固件自身不给 PCIe0 上电**的平台上（本机为 caihong-UEFI / OnePlus Pad Pro OPD2404，SM8650 / pineapple），于 UEFI 阶段完成 WCN7850 Wi‑Fi 的 PCIe0 上电、SMMU bypass、ACPI（MCFG + SSDT）安装，然后链式启动 Windows 的 `bootmgfw.efi`。

> 验证结果与完整说明见 [`docs/WIFI-WCN7850.md`](../../docs/WIFI-WCN7850.md)。以下为复用所需的全部要点。

## 它做什么（`pcie_wifi_loader.c`）

1. 通过 DXE Services（GCD）映射所需 MMIO 窗口；
2. 按 OPD2404 DT 参数执行 **PCIe0 KEEP 模式上电**（改编自 TB710FU 的 `TbPcie0BringUp`，修正了 TLMM 基址——见下）：
   - PMK8550 32 kHz sleep clock（SPMI）；
   - 上电前 GPIO：PERST=94（拉低）、CLKREQ=95、WAKE=96；随后 BM/驱动：BT_EN=17、WLAN_EN=16、CLKREQ func、PERST 释放、SW_CTRL 18/19/96；
   - RPMh 电源轨（cmd-db 名）：`ldoi3` 1.20 V、`ldoi1` 0.88 V、`smpc3` 0.916 V、`smpc2` 0.976 V、`smpi4` 0.94 V、`ldoc3` 1.2 V、`ldob15` 1.8 V、`smpc1` 1.315 V、`smpc6` 1.863 V；
   - SM8650 PCIe SM 序列（与 OPD2404 DT `qcom,pcie-sm-seq`/`branch-seq` 一致）、CRM 上电表、GCC/TCSR 时钟门控、115 项 PHY 序列、释放 PERST、DBI 配置、轮询 LTSSM；
   - 链路 up 后：配置 ATU（outbound CFG→`0x60100000` EP），读 RC（`17cb:0113`）/EP（`17cb:1107`）ID，预置 EP MSI Capability → GICv3‑MBI doorbell `0x17110040` / SPI 800；
   - SMMU（`0x15000000`）：为 EP stream ID `0x1401` 清旧条目并建 1 级 identity bypass（`s2cr` translate，1 GiB block）；
3. **安装 ACPI 表**（经 `EFI_ACPI_TABLE_PROTOCOL.InstallAcpiTable`）：
   - 自建 **MCFG**：ECAM 基址 `0x60000000`，segment 0，bus 0..1；
   - 读取 ESP 上的 `WCN7850.aml`（由本目录 `wcn_ssdt.asl` 用 `iasl` 编译）并安装：`\_SB.PCI0`（PNP0A08/PNP0A03，`_CRS` + `_PRT` 181..184）、`\_SB.RES0`（预留 `0x60000000/0x200000`）、`\_SB.WIRQ`（`ACPI\TBI0001`，GICv3‑MBI SPI 800..815，供 tb710wcn 中断桥使用）；
4. 写日志到 ESP `\EFI\CAIHONG\PCIE\PCIE_WIFI.LOG`，**链式启动** `\EFI\Microsoft\Boot\bootmgfw_win.efi`（同一 ESP 的原版 bootmgfw 副本）；
5. 安全网：150 秒 UEFI 定时器看门狗（若上电/链式阶段卡死则冷重启）。

## 关键硬件参数（OPD2404，已由本机 DT/iomem 实测核对）

| 项 | 值 |
|---|---|
| MCFG ECAM | `0x60000000`（bus 0..1），Bus1 Dev0 EP cfg = `0x60100000` |
| RC / EP | `17cb:0113` / `17cb:1107`（`SUBSYS_110717CB`） |
| **TLMM 逐引脚 tile** | **`0x0F100000`**（GPIO n 页 = `0x0F100000 + n*0x1000`）⚠️ 见下 |
| TLMM 全局 tile | `0x0F000000`（DT `pinctrl@f000000` 的 reg 是 `0x0F000000/0x1000000` 整窗，0x0F000000 只是控制器全局 tile） |
| GPIO | PERST=94、CLKREQ=95、WAKE=96、WLAN_EN=16、BT_EN=17、SW_CTRL=18/19 |
| MSI doorbell | `0x17110040`（SPI 800..815） |
| SMMU | `0x15000000`，RC SID `0x1400` / EP SID `0x1401` |
| AOP QMP | DT：`power-controller@c300000` + `qcom,qmp-aop` mbox（**不是** TB710FU 的 legacy 直写寄存器接口） |

### ⚠️ 踩坑记录：TLMM pin tile 基址（导致 SoC 硬锁/900E 的坑）

SM8650 TLMM 分 tile：`0x0F000000` 是控制器全局 tile；**逐引脚寄存器在 `0x0F100000`**。若按 DT 节点基址写成 `TLMM_B = 0x0F000000`，`0x0F000000 + 0x1000*94 = 0x0F05E000` 会落在全局 tile 与 pin tile 之间的空洞里，第一次写 `0x0F05E004` 就会让 SoC 总线硬锁死（中断饿死 → 硬件看门狗 → `Qualcomm HS-USB Diagnostics 900E`）。caihong 触控驱动 v1.2.0.0 也踩过同一坑（`0x0F030000` 错 → `0x0F130000` 对）。本 loader 已修正为 `TLMM_B = 0x0F100000`，`EnsureMmio` 仍映射 `0x0F000000/0x1000000` 整窗。

### QMP / wlan_pdc（当前跳过）

TB710FU 参考实现会在上电开始时通过 `0x0C300000` 的 legacy AOP QMP 描述符直接敲门并发送 16 条 `wlan_pdc` 消息（给 AOP PDC 预置休眠电压点）。OPD2404 的 DT 显示 AOP QMP 是 `power-controller@c300000` + `qcom,qmp-aop` mailbox/SMEM 协议，直写寄存器并非标准路径。**实测跳过 QMP（`SKIP_QMP` 开关）后 PCIe 链路、MSI、qcwlan 驱动加载、扫描/关联均正常**——主电源由后面的 RPMh `RailSet` 直接拉起，`wlan_pdc` 仅影响 AOP 低功耗休眠角，不影响基本使用。loader 仍保留 QMP 代码路径（外加逐寄存器日志），需要时可删掉 `SKIP_QMP` 重试。

## ESP 开关文件（`\EFI\CAIHONG\PCIE\`）

| 文件 | 作用 |
|---|---|
| `SKIP_QMP` | 存在 → 跳过 `QmpOpen()` 与全部 `wlan_pdc` 消息 |
| `SKIP_GPIO_PRE` | 存在 → 跳过上电前 `GpioCfg(94/95/96)`（诊断用） |
| `NO_PCIE_BRINGUP` | 存在 → 完全跳过 PCIe 上电（只装 ACPI + 链式启动） |

## 编译

需要 `clang`/`lld-link`（AArch64 Windows 目标）与 `iasl`（编译 SSDT）。零 CRT、无 EDK2 库依赖。

```bash
# 1) SSDT: wcn_ssdt.asl -> WCN7850.aml
iasl -p WCN7850 wcn_ssdt.asl

# 2) loader: EFI 应用
clang --target=aarch64-pc-windows-msvc -O0 -ffreestanding -fno-builtin \
      -fno-stack-protector -fshort-wchar -mno-outline-atomics \
      -c pcie_wifi_loader.c -o pcie_wifi_loader.obj
lld-link /NOLOGO /NODEFAULTLIB /ENTRY:efi_main /SUBSYSTEM:EFI_APPLICATION \
         /MACHINE:ARM64 /OUT:PcieWifiLoader.efi pcie_wifi_loader.obj
```

> `-O0` 是为诊断方便（避免尾调用掩盖崩溃点），可用 `-O2`。已在 clang 21 / lld-link 21 实测；头文件来自 EDK2 官方定义（`efi_min.h` 为自动生成的最小集）。

## 部署（临时替换 ESP 引导，可回滚）

ESP 为 FAT 分区（本机 `/dev/block/sda15`，在 Android 下可读写挂载）：

1. `\EFI\CAIHONG\PCIE\`：放 `PcieWifiLoader.efi`、`WCN7850.aml`（以及按需的 `SKIP_QMP` 等开关）；
2. 备份原引导（`.wbak`）：`EFI\BOOT\BOOTAA64.EFI.wbak`、`EFI\Microsoft\Boot\bootmgfw.efi.wbak`；
3. 把原版 `bootmgfw.efi` 复制为 `EFI\Microsoft\Boot\bootmgfw_win.efi`（链式目标）；
4. 用 `PcieWifiLoader.efi` 覆盖 `EFI\BOOT\BOOTAA64.EFI` 与 `EFI\Microsoft\Boot\bootmgfw.efi`；
5. 启动方式：与平时一样（本机为 `fastboot boot <caihong UEFI RAM 镜像>`）。BDS 经 `MsBootPolicy` 加载 `\EFI\BOOT\BOOTAA64.EFI` → 即本 loader。

**恢复原引导**：把 `.wbak` 拷回原位（`EFI\BOOT\BOOTAA64.EFI`、`EFI\Microsoft\Boot\bootmgfw.efi`）。

> 注意：caihong BDS 给出的 `LoadedImage.FilePath` 是**短路径**（仅 `\EFI\BOOT\BOOTAA64.EFI` 的 File 节点，无 `HD()` 节点）——`ChainBootWindows()` 因而不从 `FilePath` 取前缀，而是从 `li->DeviceHandle` 的 `EFI_DEVICE_PATH_PROTOCOL`（SimpleFS 卷句柄自带的 `.../HD(...)` 路径）取前缀再拼 File 节点（旧版按 HD() 扫描 `FilePath` 会 `prefixLen=0` 失败）。

## Windows 侧（驱动与验证）

Wi‑Fi 还需要两个 Windows 驱动（**均为第三方/高通专有文件，不在本仓库**）：

1. **`tb710wcn` 中断桥**（`ACPI\TBI0001`，GICv3‑MBI SPI 800..815 ↔ PCI MSI 桥）：来自 [deinthoedoka/TB710FU-WOA](https://github.com/deinthoedoka/TB710FU-WOA) `drivers/tb710wcn/`（含 `patch_qcwlan.py`、`install_wifi.ps1`）；
2. **`qcwlanhmt8380` WLAN 驱动**：来自 [WOA-Project/Qualcomm-Reference-Drivers](https://github.com/WOA-Project/Qualcomm-Reference-Drivers) `8380_CRD/200.0.57.0/qcwlanhmt8380.cab`（`DriverVer 1.0.4478.2200`，与 `patch_qcwlan.py` 的补丁点完全匹配），解包后用上游 `patch_qcwlan.py` 打补丁（把 INF 的 `[MSI.reg]` 改为 `MSISupported=0`/`MessageNumberLimit=0` 等）。

安装/验证流程（testsigning 开启；详见 `windows/install_and_verify.ps1`，来自本机实际测试脚本的脱敏版）：
1. 自签测试证书（Subject 任意，如 `CN=OPD2404 WoA Test Signing`），导入 `LocalMachine\Root`（及 `TrustedPublisher`）；
2. 对 `tb710wcn.sys` + 目录 `.cat` 签名 → `pnputil /add-driver tb710wcn.inf /install`（`ACPI\TBI0001` 变为 OK）；
3. 对打补丁的 `qcwlanhmt8380.sys` + 目录 `.cat` 签名 → `pnputil /add-driver qcwlanhmt8380.inf /install` → `PCI\VEN_17CB&DEV_1107&SUBSYS_110717CB&REV_01\...` 绑定 `Qualcomm(R) FastConnect(TM) 7800 Mobile Connectivity System`，`sc query qcwlan` = RUNNING，出现 `WLAN` 网卡；
4. 连接 Wi‑Fi：`netsh wlan add profile filename=... user=all`（profile XML `connectionMode=auto` 时 WlanSvc 会自动关联；本机 Win11 24H2 上 `netsh wlan connect` 与 `netsh wlan show networks`/`WlanScan` 都被“位置权限”门控拒绝——见下），之后 `ipconfig` 拿 DHCP，`ping` 网关/外网。

### 本机实测结果（2026-12-31）

- loader：`pass0 t=100ms ltssm=0x111 ... linkup=1`；EP `d0f0=0x110717cb class=0x280000`；`InstallAcpiTable(MCFG) key=10`、`(SSDT) key=11`；SMMU `smr[106]=0x80001401 s2cr=0x46 cb=70`；
- Windows：`ACPI\PNP0A08\0` OK、`PCI\VEN_17CB&DEV_0113` OK、`PCI\VEN_17CB&DEV_1107` 枚举；`tb710wcn` OK（`Connected 16/16 GICv3-MBI SPI vectors`，中断计数持续增长 `irqs: 10 53 4 8 1017 185 …`）；`qcwlan` RUNNING、`WLAN` 网卡出现；
- 关联成功后：IPv4 `192.168.x.x`（DHCP）、ping 网关 0% 丢失、ping 外网 0% 丢失。

### 已知限制 / 注意

- **仅 OPD2404 参数**：TLMM 基址、GPIO、电源轨、PHY/SM/CRM 表、SMMU/门铃地址都是 SM8650 OPD2404 专属；移植到别的 SM8650 平板需替换为该机 DT 参数并核对 TLMM tile 基址；
- **`ldok6` / `clka1` 不在 OPD2404 cmd-db**：`RailSet` 跳过（`not in cmd-db`），实测不影响链路；
- **AOP QMP 跳过**（见上）：未应用 `wlan_pdc` 休眠角；Wi‑Fi 基本功能不受影响；
- **Win11 24H2 位置门控**：`netsh wlan show networks` 与 `WlanScan/WlanGetAvailableNetworkList` 返回 ERROR_ACCESS_DENIED（即使写入 `ConsentStore\location`=Allow、`lfsvc` `Status=1`、`DisableLocation=0`）；`netsh wlan add profile`/自动关联/`netsh wlan show interfaces` 不受影响；直接 `netsh wlan scan` 类诊断暂不可用；
- **Edge**：本机 Win11 镜像上默认启动 Edge 打开网页白屏“无标题”（即使 `--disable-gpu`），加 `--no-sandbox --disable-gpu`（可配独立 `--user-data-dir`）后本地页与 `https://www.baidu.com/` 正常渲染——属 Edge 沙箱/环境问题，与 Wi‑Fi/网络无关（同一时间 `curl` HTTP 200）；
- `GetSystemFirmwareTable('ACPI','MCFG')` 在本机返回 0（Windows API 行为），但 `pci.sys` 正常用 MCFG 枚举了 bus 1；
- 驱动为测试签名；重启后（非 `fastboot boot` 场景）设备默认回到正常引导链（Android/macOS），Windows 仅作为 RAM 镜像会话运行。
