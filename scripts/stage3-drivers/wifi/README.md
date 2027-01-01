# stage3-drivers/wifi — WCN7850 Wi-Fi 测试链（OPD2404）

来源：ycccx `oneplus-pad-pro-woa`（`vendor/woa-opd2404/`，锚点 `18d94fc`）+
TB710FU-WOA `drivers/tb710wcn` + WOA-Project CRD cab 200.0.57.0。
完整机制见 `vendor/woa-opd2404/tools/wcn7850_pcie_loader/README.md` 与
`docs/WIFI-WCN7850.md`。

## 链路总览

```
BDS → BOOTAA64.EFI (=PcieWifiLoader.efi)
      → PCIe0 上电 + SMMU bypass + MCFG/WCN7850 SSDT 安装
      → 链式 bootmgfw_win.efi（原版 bootmgfw 副本）
      → BCD（pe-boot 或 Windows 照常）→ PE/Windows
      → pe-wifi-live.ps1 装 tb710wcn + 打补丁 qcwlan → 关联/DHCP/ping
```

## 第一步：UEFI 侧部署（一次性）

1. CI `build-woa-wifi` 产物（`PcieWifiLoader.efi` + `WCN7850.aml`）+
   CI `build-woa-drivers` 产物（`wifi-opd2404`）一起放到
   `%ESP%\caihong\wifi-live\`，loader/aml 放 `uefi\` 子目录：

```
%ESP%\caihong\wifi-live\
  uefi\PcieWifiLoader.efi
  uefi\WCN7850.aml
  bridge\tb710wcn.sys / tb710wcn.inf / tb710wcn.cat
  qcwlan\qcwlanhmt8380.sys / qcwlanhmt8380.inf / qcwlanhmt8380.cat (+cab 其余文件)
  caihong-woa-wifi-test.cer
  deploy-wifi-uefi.ps1 / pe-wifi-live.ps1
```

2. PE（或完整 Windows）内运行：

```
powershell -NoProfile -ExecutionPolicy Bypass -File S:\caihong\wifi-live\deploy-wifi-uefi.ps1
```

脚本做：loader+aml 落 `%ESP%\EFI\CAIHONG\PCIE\`（默认创建 `SKIP_QMP` 开关，
对齐 ycccx 已验证配置；`-NoSkipQmp` 可试 QMP 路径）→ `.wbak` 备份原版
`BOOTAA64.EFI`/`bootmgfw.efi`（已存在则不覆盖，保住原始件）→ 复制原版
bootmgfw 为 `bootmgfw_win.efi` 链式目标 → 两个 BDS 可见路径都换成 loader →
sha256 全量记入 `deploy-log.txt`。

3. 重启激活。验证：`%ESP%\EFI\CAIHONG\PCIE\PCIE_WIFI.LOG` 出现且含
   `linkup=1` / `InstallAcpiTable`。

## 第二步：Windows/PE 侧安装

```
powershell -NoProfile -ExecutionPolicy Bypass -File S:\caihong\wifi-live\pe-wifi-live.ps1
```

可选关联参数：`-Ssid <名称> -Passphrase <密码>`（生成临时 WPA2 XML）或
`-ProfileXml <路径>`。harness 依次：证书信任 → loader 日志取证 → PnP 快照
（TBI0001 / 17CB:1107 / 17CB:0113 / PNP0A08）→ purge 旧包 → 装 bridge →
装 qcwlan → 服务/节点状态 → netsh 关联（PE 内 WLAN 栈可能缺失，best-effort
不致命）→ 日志回收。

## 判据

- 硬证据：`pnputil` 两包 exit=0；`ACPI\TBI0001` OK；`PCI\VEN_17CB&DEV_1107`
  绑定 `Qualcomm FastConnect 7800`；`sc query qcwlan` = RUNNING；
  `bridge-log.txt`（tb710wcn.log）中断向量计数增长。
- 网络证据（完整 Windows 内更可靠）：WLAN 关联 → DHCP → ping 网关/外网。
  Win11 24H2 位置门控：`netsh wlan show networks`/`WlanScan` 会被拒，
  `add profile` + 自动关联不受影响（ycccx 已实证）。

## 回滚

- UEFI 侧：`deploy-wifi-uefi.ps1 -Rollback`（.wbak 拷回两个引导路径）。
- Windows 侧：`pnputil /delete-driver oemNN.inf /uninstall`（NN 见 run.txt）。
- 注意：flash-app 的 ESP 格式化链会重刷 ESP，之后需重新执行本部署。

## ESP 空间

ESP 余量约 48MB：loader 32KB + aml 615B + qcwlan 解包约 15MB，放得下；
别再往 ESP 塞第二个大 WIM（usbphy 线同款约束）。
