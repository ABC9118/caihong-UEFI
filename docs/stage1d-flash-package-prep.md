# stage 1D — 刷机包结构与刷写流程预备（静态，未执行）

> 状态（2026-12-19）：**纯静态预备**。未执行任何刷写、未连接设备。`fastboot boot/flash`、分区写入、EDL 均属阶段 2，逐项单独授权（PROJECT-STATE §2.9）。本文档把 1C 产物（raw FD）到真机 bring-up 的路径、包结构、回退预案全部写清，等设备接入即可实测。

## 1. v1 刷写路径：`fastboot boot`（RAM 启动，零写入）

1C 产物是 **raw UEFI FD**（`Mu-caihong-0.bin` / `Mu-caihong-diagnostic-<sha>-<target>.fd`，内容相同），**不需要任何打包**即可 RAM 启动：

```
adb reboot bootloader          # 或长按电源进 fastboot（pwrkey 为 PMIC PON 硬件级，dt-live）
fastboot devices
fastboot boot Mu-caihong-diagnostic-<sha>-RELEASE.fd
```

预期行为（迭代 2 起）：
1. ABL 把 FD 载入内存并跳转（FD 基址候选 0xA7100000，uefi-gate）；
2. DXE 启动，SimpleFbDxe 复用 splash 帧缓冲（`Display_Reserved` 0xD5100000）→ **屏幕应继续显示内容**（GOP 存活的第一问）；
3. `CaiHongDiag` 驱动自动运行（depex=TRUE，FV 末尾）：屏幕分页轮播诊断摘要（约 14 秒，每 34 行停 1.6 秒），同时把完整原始寄存器导出写入 `Display_Reserved+0x1C00000`（magic `CHDD`）、摘要写入 `UEFI_Log` 区 0x81CE4000（magic `CHLG`）；
4. 无启动选项（raw FD 不含内核/DTB 打包）→ BDS 菜单/关机。

回退：**断电/长按电源**（PMIC PON 硬件级复位，不依赖任何 UEFI 驱动）。RAM 启动不写任何分区，下次正常开机不受影响。

### 门控项（需 adb/fastboot 时代复验）

| # | 项 | 证据冲突/缺口 | 复验方法 |
|---|---|---|---|
| G1 | locked/user 设备是否放行 `fastboot boot` | base dtb cmdline `oplusboot.verifiedbootstate=orange`（静态模板，resource-map.csv）vs live props `ro.boot.flash.locked=1`/`verifiedbootstate=green`（gunyah-route-evidence §安全状态，adb 时代）| `fastboot getvar all` + 实际 `fastboot boot` 一次 |
| G2 | 当前槽位与 A/B 选择 | by-name 符号链接 `_a/_b`（evidence/14、22）| `fastboot getvar current-slot` |
| G3 | 原厂 uefi 分区内容未导出 | 刷写前必须先只读备份 `uefi_a/b`、`uefisecapp_a/b`、`uefivarstore`（stage2 只读备份方案已列）| `fastboot fetch`/`dd` 只读导出（阶段 2 授权后）|

## 2. 分区地图（dt-live，evidence/14、22、38、40、45–47、51、53）

UEFI/启动相关（by-name → 块设备）：

| 分区 | 块设备 | 大小 | 备注 |
|---|---|---|---|
| `uefi_a` | sde1 | 5 MiB | 我们的 FD 目标（4 MiB FD ≤ 5 MiB ✓）|
| `uefi_b` | sde36 | 5 MiB | B 槽 |
| `uefisecapp_a/b` | sde18 / sde53 | 2 MiB | SecApp（厂商二进制，v1 不动）|
| `uefivarstore` | sde78 | 512 KiB | UEFI 变量存储（格式未验证，uefi-gate）|
| `abl_a/b` | sde10 / sde45 | — | ABL（fastboot 协议侧）|
| `hyp_a/b` | sde5 / sde40 | — | Gunyah hypervisor（0x80000000/0xE00000，dt-live）|
| `pvmfw_a/b` | sde34 / sde68 | — | pvmfw（0x824A0000/0x100000，dt-live）|
| `vm-bootsys_a/b` | sde21 / sde56 | — | VM boot system（Gunyah RM）|
| `boot_a/b` | sde13 / sde48 | 14.3 GiB | Android boot（内核+ramdisk）|
| `init_boot_a/b` | sde32 / sde66 | — | init ramdisk |
| `dtbo_a/b` | sde17 / sde52 | — | DTBO（8 个变体 entry 的来源之一）|
| `vendor_boot_a/b` | sde24 / sde59 | — | vendor boot |
| `vbmeta_a/b`、`vbmeta_system_a/b`、`vbmeta_vendor_a/b` | sde16/51、sda6/7、sda8/9 | — | verified boot 链 |
| `super` | sda13 | 15 GiB | 动态分区（system/vendor/product 等在其中）|
| `userdata` | sda14 | 491 GiB | — |
| `vm-data`、`vm-persist` | sde80 / sde81 | — | Gunyah VM 数据 |
| `bluetooth_a/b`、`connsec`、`dip`、`dpm`、`devcfg_a/b`、`cpucp_a/b`、`dsp_a/b` 等 | sde 组 | — | 完整 A/B 布局见 evidence/22 |

磁盘角色：`sda` = 主 UFS 用户区（super/userdata/vbmeta_system/vendor）；`sde` = 启动相关小分区组（uefi/abl/hyp/pvmfw/vm-bootsys/boot/dtbo…）；`sdb/sdc/sdd/sdf` 含 apdp/cdt/ddr/dinfo/engineering_cdt 等厂商配置分区（evidence/22）。GPT 头/表证据：evidence/38、40、45、46、47a/b、51、53。

## 3. 镜像打包（阶段 2，授权后实现）

- **v1（当前）**：raw FD，`fastboot boot` 直接用，无打包。
- **阶段 2（需授权）**：Android boot 镜像包装（BootShim + mkbootimg），用于 `fastboot flash uefi_a/b`：
  - Mu-Silicium `build_uefi.py` 的 `[boot_image]` toml 段 + `BootShim/` 子模块（当前 RequiredSubmodules **未**初始化 BootShim——开源迭代 2 构建故意不含；阶段 2 加入）；
  - A/B 槽位策略：先 `_a`（当前槽位需 `fastboot getvar current-slot` 确认），`--set-active` 切换；
  - vbmeta：locked 设备刷写需 vbmeta 校验处理（G1 同源门控）；
  - `uefivarstore`：变量格式未验证（uefi-gate），首刷前不写它（UEFI 变量为空也可启动）。
- 打包脚本位置预定：`uefi/scripts/pack-boot-img.sh`（阶段 2 实现，v1 不创建空壳）。

## 4. 刷写步骤文档（阶段 2，逐条授权后执行）

1. 只读备份原厂 `uefi_a`、`uefi_b`、`uefisecapp_a/b`、`uefivarstore`（G3，硬前置）；
2. `fastboot getvar all` 记录基线（current-slot、version-fastboot、is-logical 等）；
3. `fastboot boot <fd>` RAM 启动验证（G1 放行前提下）；
4. 观察屏幕诊断轮播 + 拍照/记录 CHDD/CHLG 导出区内容（阶段 2 的内存读取手段：adb/Gunyah guest）；
5. 确认有效后再评估 `fastboot flash uefi_a <fd>`（写入操作，单独授权）；
6. 回退：RAM 启动零写入，无需回退；一旦执行 flash，回退 = 重刷原厂备份（第 1 步产物）。

## 5. WinPE/PE 开空预备（boot-routes 1D 定义的另一半）

目标：为 Windows bring-up 准备可启动环境（用户约束：最多一把 USB 键盘、无 USB 鼠标、USB 可用性未定）。

- [ ] WinPE 镜像制作清单：USB 大容量存储驱动、键盘驱动（USB HID）、显示（GOP→WinPE 帧缓冲）、fastboot/adb 便携版、日志收集脚本
- [ ] 介质：USB 存储（可用性未定——G4 门控）；备选：网络启动（需要网卡驱动+USB Ethernet）或二次引导方案
- [ ] 无触摸操作预案：WinPE 内全部操作键盘化（快捷键映射表）
- [ ] 日志通道：PE 内串口不可用（同 UEFI）→ 屏幕截图 + 内存导出区读取（CHDD/CHLG）双通道

## 6. EDL/9008 恢复路径（门控）

- 9008 firehose 路径未确认（roadmap 待办，evidence/38/40/45/46/47 为 GPT 工具只读导出，未做写入路径验证）；
- 当前设备为 locked/user build（gunyah 文档）→ EDL 授权状态未知（G4）；
- 恢复预案定位：`docs/recovery.md`（阶段 2 才定稿，见 stage1c 方案 §4）。

## 7. 与 1C 的接口

- 1C 产物路径（Actions artifact）：`Mu-caihong-diagnostic-<sha>-<target>.fd`（= `Mu-caihong-0.bin`，raw FD）；
- FD 约束：4 MiB ≤ uefi_a/b 5 MiB 分区（evidence/73）；基址 0xA7100000（uefi-gate）；
- 本文档所有"阶段 2"操作均未执行；设备接入后先跑 `docs/verification-matrix.md` 的复验清单。
