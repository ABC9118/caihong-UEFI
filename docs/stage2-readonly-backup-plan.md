# 阶段 2 前置：只读备份与启动测试方案草案

> 日期：2026-12-18。
> 状态：**未执行**。本文只准备阶段 2 授权后的可复制命令与安全门；当前没有重启 bootloader、没有 `fastboot boot/flash`、没有解锁、没有读取分区内容。
> 适用设备：一加平板 Pro `caihong` / SM8650 / 当前活动槽位 `_b` / `ro.boot.vbmeta.device_state=locked`。

## 1. 阶段 2 进入条件

以下条件全部满足后，才允许执行任何 bootloader 重启、`fastboot boot`、刷写或解锁操作：

1. 用户明确授权进入阶段 2，并确认本次测试范围（RAM 启动、非活动槽 `_a` 刷写，或仅只读备份）。
2. 已确认 bootloader 解锁状态和解锁后果；当前 locked/user/verified 状态下不能假设 `fastboot boot` 可用。
3. 已完成关键分区与 GPT 备份，本地 SHA256 和大小校验通过。
4. 已确认至少一条可执行恢复路径：fastboot 可写回、官方/可用 EDL/firehose、或用户接受无 EDL 时的砖机风险。
5. 测试期间有人值守，准备物理串口/屏幕录像/USB 日志、长按电源和重新进入 fastboot 的操作步骤。
6. 首次测试优先 `fastboot boot` 内存运行；不得直接覆盖日常活动槽 `_b`。

## 2. 已确认的本机分区事实

证据来自信息库 `evidence/73-stage1c-partition-lock-inventory.txt`，采集时间 2026-12-18；以下大小由 `blockdev --getsize64` 取得，起始扇区来自 `/sys/block`。

| 分区 | 节点 | 大小 | 起始扇区 | 备份优先级 |
|---|---|---:|---:|---|
| `uefi_a` / `uefi_b` | `sde1` / `sde36` | 5,242,880 B | 48 / 3,298,104 | P0 |
| `uefisecapp_a` / `uefisecapp_b` | `sde18` / `sde53` | 2,097,152 B | 1,416,784 / 4,714,840 | P0 |
| `uefivarstore` | `sde78` | 524,288 B | 7,604,056 | P0 |
| `abl_a` / `abl_b` | `sde10` / `sde45` | 1,048,576 B | 839,728 / 4,137,784 | P0 |
| `xbl_a` / `xbl_b` | `sdb1` / `sdc1` | 6,291,456 B | 48 / 48 | P0 |
| `xbl_config_a` / `xbl_config_b` | `sdb2` / `sdc2` | 307,200 B | 12,336 / 12,336 | P0 |
| `tz_a` / `tz_b` | `sde4` / `sde39` | 8,388,608 B | 12,336 / 3,310,392 | P0 |
| `hyp_a` / `hyp_b` | `sde5` / `sde40` | 8,388,608 B | 20,528 / 3,318,584 | P1 |
| `pvmfw_a` / `pvmfw_b` | `sde34` / `sde68` | 1,048,576 B | 3,295,800 / 6,532,416 | P1 |
| `boot_a` / `boot_b` | `sde13` / `sde48` | 201,326,592 B | 973,872 / 4,271,928 | P0 |
| `init_boot_a` / `init_boot_b` | `sde32` / `sde66` | 8,388,608 B | 3,279,288 / 6,515,904 | P0 |
| `vendor_boot_a` / `vendor_boot_b` | `sde24` / `sde59` | 201,326,592 B | 2,527,792 / 5,825,848 | P0 |
| `dtbo_a` / `dtbo_b` | `sde17` / `sde52` | 25,165,824 B | 1,367,632 / 4,665,688 | P0 |
| `vbmeta_a` / `vbmeta_b` | `sde16` / `sde51` | 65,536 B | 1,367,504 / 4,665,560 | P0 |
| `vbmeta_system_a` / `b` | `sda6` / `sda7` | 65,536 B | 69,824 / 69,952 | P0 |
| `vbmeta_vendor_a` / `b` | `sda8` / `sda9` | 65,536 B | 70,080 / 70,208 | P0 |
| `vm-bootsys_a` / `vm-bootsys_b` | `sde21` / `sde56` | 563,200,000 B | 1,425,488 / 4,723,544 | P1 |
| `vm-data` | `sde80` | 34,226,176 B | 7,605,136 | P1 |
| `vm-persist` | `sde81` | 125,829,120 B | 7,671,984 | P1 |
| `persist` | 由 by-name 映射 | 33,554,432 B | 以 `73` 证据为准 | P0 |
| `misc` | 由 by-name 映射 | 1,048,576 B | 以 `73` 证据为准 | P0 |
| `frp` | 由 by-name 映射 | 524,288 B | 以 `73` 证据为准 | P0 |
| `super` | `sda13` | 15,032,385,536 B | 792,416 | P2，14 GiB，按需备份 |
| `userdata` | `sda14` | 约 457.8 GiB | 30,152,544 | P2，解锁/清数据前由用户单独决定 |

GPT 所在 LUN 总扇区数（512 B/扇区）：

| LUN | `/proc/partitions` 块数（1 KiB） | 总扇区数 | 备份 GPT 末尾 34 扇区的 `skip` |
|---|---:|---:|---:|
| `sda` | 495,144,960 | 990,289,920 | 990,289,886 |
| `sde` | 4,055,040 | 8,110,080 | 8,110,046 |
| `sdf` | 585,728 | 1,171,456 | 1,171,422 |

`sdb/sdc` 是 XBL 专用 LUN，是否含标准 GPT 需在阶段 2 用只读 `fdisk`/`sgdisk` 或扇区头检查确认；不要在未确认前假设其 GPT 布局。

## 3. 授权后的只读备份命令

以下命令在阶段 2 授权后执行。它们会在设备 `/data/local/tmp/stage2-backup` 写入临时镜像，并通过 `adb pull` 保存到 PC；不会写分区。

### 3.1 准备目录与 root

```powershell
$ErrorActionPreference = 'Stop'
$adb = 'C:\Users\ABC32\Downloads\tools\adb.exe'
$backup = 'C:\Users\ABC32\caihong-woa-readonly\device-readonly\stage2-backup\20261218'
New-Item -ItemType Directory -Force -Path $backup | Out-Null

# user 构建可能拒绝 adb root；若失败，改用 KernelSU 授权后的 su -c。
& $adb root
& $adb wait-for-device
& $adb shell 'id; getprop ro.boot.slot_suffix; getprop ro.boot.flash.locked; getprop ro.boot.vbmeta.device_state'
& $adb shell 'mkdir -p /data/local/tmp/stage2-backup'
```

若 `adb root` 失败，先在设备上确认 KernelSU 已给 shell 授权，再使用：

```powershell
& $adb shell 'su -c "id"'
```

后续 `dd` 命令可把 `adb shell "dd ..."` 替换为 `adb shell "su -c 'dd ...'"`；执行前必须确认 `su` 授权来源，不使用未知 root 工具。

### 3.2 备份 P0/P1 分区

```powershell
$partitions = @(
  'uefi_a','uefi_b','uefisecapp_a','uefisecapp_b','uefivarstore',
  'abl_a','abl_b','xbl_a','xbl_b','xbl_config_a','xbl_config_b','tz_a','tz_b',
  'hyp_a','hyp_b','pvmfw_a','pvmfw_b',
  'boot_a','boot_b','init_boot_a','init_boot_b','vendor_boot_a','vendor_boot_b',
  'dtbo_a','dtbo_b','vbmeta_a','vbmeta_b',
  'vbmeta_system_a','vbmeta_system_b','vbmeta_vendor_a','vbmeta_vendor_b',
  'vm-bootsys_a','vm-bootsys_b','vm-data','vm-persist',
  'persist','misc','frp'
)

foreach ($p in $partitions) {
  Write-Host "== backup $p =="
  & $adb shell "dd if=/dev/block/by-name/$p of=/data/local/tmp/stage2-backup/$p.img bs=1M"
  & $adb pull "/data/local/tmp/stage2-backup/$p.img" (Join-Path $backup "$p.img")
  & $adb shell "sha256sum /data/local/tmp/stage2-backup/$p.img"
  Get-FileHash (Join-Path $backup "$p.img") -Algorithm SHA256
}
```

备份完成后，在 PC 端生成清单：

```powershell
Get-ChildItem -LiteralPath $backup -Filter *.img |
  ForEach-Object {
    [pscustomobject]@{
      Name = $_.Name
      Bytes = $_.Length
      SHA256 = (Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash
    }
  } | Export-Csv -LiteralPath (Join-Path $backup 'manifest.csv') -NoTypeInformation -Encoding UTF8
```

### 3.3 备份 GPT 主/备扇区

```powershell
$gptDisks = @(
  @{ Disk = 'sda'; Sectors = 990289920 },
  @{ Disk = 'sde'; Sectors = 8110080 },
  @{ Disk = 'sdf'; Sectors = 1171456 }
)

foreach ($d in $gptDisks) {
  $disk = $d.Disk
  $lastSkip = $d.Sectors - 34
  & $adb shell "dd if=/dev/block/$disk of=/data/local/tmp/stage2-backup/$disk-gpt-primary.bin bs=512 count=34"
  & $adb shell "dd if=/dev/block/$disk of=/data/local/tmp/stage2-backup/$disk-gpt-backup.bin bs=512 skip=$lastSkip count=34"
  & $adb pull "/data/local/tmp/stage2-backup/$disk-gpt-primary.bin" (Join-Path $backup "$disk-gpt-primary.bin")
  & $adb pull "/data/local/tmp/stage2-backup/$disk-gpt-backup.bin" (Join-Path $backup "$disk-gpt-backup.bin")
}
```

GPT 备份只读取首尾各 34 个扇区，不读取整个 UFS LUN。若阶段 2 授权允许，再用只读工具核对分区表：

```powershell
& $adb shell 'which sgdisk || true; which fdisk || true; which gdisk || true'
```

## 4. bootloader 只读状态采集（需授权重启）

以下命令会让设备重启进入 bootloader，属于阶段 2 操作；执行前必须确认备份完成且有人值守。

```powershell
$fastboot = 'C:\Users\ABC32\Downloads\tools\fastboot.exe'
& $adb reboot bootloader
& $fastboot devices
& $fastboot getvar all
```

重点记录：

- `unlocked` / `device-state` / `securestate`；
- `current-slot`、`slot-count`、`slot-retry-count`；
- `partition-type:*`、`partition-size:*`；
- `max-download-size`、`is-userspace`；
- 是否支持 `fastboot boot`、`fastboot flash`、`fastboot oem` 相关命令。

若 `fastboot getvar all` 被锁定策略拒绝，不得尝试解锁或绕过；先回到阶段 1 继续静态准备。

## 5. 首选测试路径：RAM 启动

只有在 `fastboot getvar` 证明支持 `fastboot boot`，且 Actions 产物已由用户确认后，才允许：

```powershell
& $fastboot boot "C:\Users\ABC32\caihong-woa-readonly\仓库\caihong-woa\build\uefi\Mu-caihong-diagnostic-<sha>.img"
```

要求：

- 不使用 `fastboot flash`；
- 不覆盖 `_b`；
- 首次启动限时观察，串口/屏幕/USB 日志同步保存；
- 若设备长时间无输出、重启、进入 dump mode 或异常发热，立即长按电源或按已确认恢复流程处理。

## 6. 备选路径：非活动槽 `_a` 受控刷写

仅当 `fastboot boot` 不可用、bootloader 已解锁、备份和恢复路径完整时考虑：

1. 先确认当前活动槽为 `_b`，不得在未确认槽位时刷写。
2. 只允许写入非活动槽 `_a` 对应分区，例如 `boot_a`、`init_boot_a`、`vendor_boot_a`、`dtbo_a`、`vbmeta_a`，具体分区以 UEFI 镜像格式和阶段 2 方案为准。
3. 刷写前再次校验本地镜像 SHA256 与 Actions artifact 一致。
4. 不刷写 `uefi_a/b`、`abl_a/b`、`xbl_a/b`、`tz_a/b`、`hyp_a/b`、`pvmfw_a/b`，除非已有独立救砖方案并获得单独授权。
5. 测试失败后优先切回 `_b`：

```powershell
& $fastboot set_active b
& $fastboot reboot
```

若 `set_active` 不可用，使用备份镜像按分区精确回滚，不执行整盘覆盖。

## 7. 恢复路径门控

- **fastboot 可恢复**：保留 P0 分区镜像和 GPT 首尾扇区；恢复命令必须逐分区执行，先恢复 boot/init/vendor/dtbo/vbmeta，再恢复 uefi/abl/xbl/tz。
- **EDL/firehose 可恢复**：阶段 2 前必须确认当前 ColorOS 17 基线可用的 firehose programmer、签名要求和 Sahara/EDL 进入方式；第三方 OPD2404 资料不能证明本机可用。
- **无 EDL 且 fastboot 不可用**：不得进入刷写测试；`fastboot boot` 内存启动仍可作为低风险候选，但必须接受设备可能因 bootloader 策略拒绝而无变化。
- **dump mode 不等于 9008**：Qualcomm memory dump mode 的 USB ID/恢复方式需单独记录，不能把它当作 EDL。

## 8. 阶段 2 退出条件

- 备份 manifest、SHA256、GPT 首尾扇区和 `fastboot getvar all` 已归档到信息库；
- 明确本次实际执行的是只读备份、`fastboot boot`、还是 `_a` 槽刷写；
- 保存 UEFI Shell/GOP/串口/USB 日志；
- 记录成功、失败、回滚和救砖过程；
- 未获得授权的分区、GPT、UFS、`userdata`、`super`、`hyp/pvmfw/vm-bootsys` 写操作一律不执行。
