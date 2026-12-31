# Windows 启动切换为 WinPE 操作手册

> 核对日期：2026-12-28。适用对象：`caihong`（SM8650）设备的 ESP 引导链。
> 本文覆盖从 Windows 默认启动切换到 WinPE 默认启动的全部准备、部署、验证与回滚步骤。
> 它修改的是 **ESP 里的 `sources\boot.wim` 和 `BCD`**，不修改 GPT、不写
> `uefi_a/uefi_b`，也不把诊断固件刷入持久槽位。

## 0. 先看结论

启动链是：

`Mu-Silicium BDS -> \EFI\BOOT\BOOTAA64.EFI（bootmgfw） -> BCD -> WinPE ramdisk`

切换默认系统不需要改固件。Boot Manager 的默认项保存在 ESP 的
`\EFI\Microsoft\Boot\BCD`，由元素 `0x23000003` 指向一个完整的 loader GUID。
WinPE loader 自己再从同一个 BCD 的 `ramdisk` 设备项读取
`[boot]\sources\boot.wim`，并使用 `\boot\boot.sdi` 创建 ramdisk。

本项目曾经反复把“Mu-Silicium 标志出现后、Windows 转圈出现前卡死”误判为固件或
WIM 不兼容。实际根因是 PE loader 条目残留了旧的 `removememory` 实验值：

- 元素 ID：`0x25000031`
- 原始字节：`00 00 00 90 03 00 00 00`
- 小端整数：`0x0000000390000000`，即从高地址端移除约 14.25 GiB
- 后果：PE 只剩约 1.5 GiB 低地址内存，无法展开约 2.68 GB 的 WinPE ramdisk，
  因而在显示 Windows 启动图标前冻结

该值只清零 Windows 条目无效。必须对 **实际 PE loader GUID** 清零；历史操作中
`{default}` 是动态别名，不代表固定的 PE 对象，直接对不存在的 `{7619dcc9...}`
执行 `/set` 还可能出现“看似成功、实际没有写入”的假象。

## 1. 边界与前置条件

开始前必须同时满足：

1. 用户明确授权本次 PE 切换，并能在设备旁观察启动、断电和恢复。
2. Windows 启动条目仍保留且可识别；本次只改变默认选择，不删除 Windows loader。
3. 原 BCD、原 `boot.wim`、`boot.sdi`、`bootmgfw.efi` 已备份到主机并记录 SHA-256。
4. 已准备能够进入 Fastboot 的通道，且知道如何恢复 Windows 默认启动。
5. 诊断固件只通过 `fastboot boot <image>` 进行 RAM 启动。不要把诊断镜像写入
   `uefi_a`、`uefi_b` 或其它持久分区。
6. 不在无人值守时执行。启动失败后先断电冷却并核对 BCD/WIM，不连续盲试。

本流程不涉及 GPT 修改、分区重建、userdata 格式化或刷机镜像。不要为了排查 PE
而先重刷固件、重做分区或替换 Windows 分区。

## 2. 工具与工作副本

建议准备：

| 用途 | 工具 |
|---|---|
| ESP 文件读取、推送、哈希 | ADB shell、设备侧 `sha256sum` |
| RAM 启动诊断固件 | 主机 `fastboot` |
| 离线查看和修改 BCD | 已提升权限的 Windows `bcdedit.exe` |
| WIM 信息、启动卷和完整性检查 | `wimlib-imagex`、DISM；7-Zip 仅作辅助 |
| 检查 BCD 原始元素 | 能只读解析 Windows registry hive 的工具 |

BCD 修改必须在主机上的副本上进行。复制到工作目录后，先用不同文件名保存“原始
备份”“修改前快照”“修改后候选”，候选通过完整枚举与原始元素检查后才覆盖 ESP。
不要直接编辑正在使用的 Windows BCD，也不要对刷盘上的文件做不可逆的原地实验。

`bcdedit /store` 写入通常需要管理员终端。判断写入是否成功不能只看命令是否没有
报错，还要重新打开候选文件并检查目标 GUID、默认项和元素值。

## 3. 修改前的清点与备份

### 3.1 枚举完整 BCD

把 ESP 只读挂载为临时盘符，以下假设为 `S:`：

```powershell
$Esp = 'S:'
$Bcd = Join-Path $Esp 'EFI\Microsoft\Boot\BCD'

bcdedit.exe /store $Bcd /enum all
```

把完整输出保存为修改前证据，并逐项确认：

- `{bootmgr}` 使用标准 Boot Manager GUID
  `{9dea862c-5cdd-4e70-acc1-f32b344d4795}`；
- Boot Manager 的 `default` 当前指向 Windows loader；
- Windows loader 使用 `winload.efi`，其设备指向 Windows 分区；
- PE loader 同时具有 `ramdisk=[boot]\sources\boot.wim,...` 与 WinPE 的
  `winload.efi` 路径；
- RAM disk options 指向 `\boot\boot.sdi`。

本项目观察到的 PE Setup GUID 为
`{7619dcc9-fafe-11d9-b411-000476eba25f}`，RAM disk SDI 对象为
`{7619dcc8-fafe-11d9-b411-000476eba25f}`。这两个值用于识别本机已有条目，
**不能代替 `/enum all` 确认**。判断对象身份以设备、路径和实际 GUID 为准。

### 3.2 备份不可省略

至少保存以下文件及其 SHA-256：

| 文件 | 作用 |
|---|---|
| `\EFI\Microsoft\Boot\BCD` | 默认项、Windows/PE loader、ramdisk 与 SDI 配置 |
| `\sources\boot.wim` | 当前有效 PE 启动卷 |
| `\boot\boot.sdi` | ramdisk 支撑镜像 |
| `\EFI\BOOT\BOOTAA64.EFI` 与 `\EFI\Microsoft\Boot\bootmgfw.efi` | 确认引导管理器的实际版本与回退基线 |

备份放在主机或设备数据区，不要长期留在空间紧张的 ESP。替换 WIM 前先确认设备侧
剩余空间和复制通道，不要同时在 ESP 上保留多个约 1 GB 的 `.wim` 副本。

## 4. 准备并验收 `boot.wim`

### 4.1 基本属性

WIM 最终部署路径固定为：

`\sources\boot.wim`

对候选文件至少检查：

1. 文件完整，记录字节数与 SHA-256。
2. 架构为 ARM64。
3. 启动卷索引正确；多卷 WIM 必须读取该索引对应的镜像，而不是默认检查卷 1。
4. 启动卷中的 `winload.efi`、`ntoskrnl.exe` 与已验证的良好基线可对照。
5. `winpeshl.ini`、启动脚本和服务改动位于 **实际的启动卷**。
6. 完整性检查通过；如工具报告异常，必须解释并消除后再部署。

常用只读检查入口：

```powershell
wimlib-imagex info .\candidate.wim
dism.exe /English /Get-WimInfo /WimFile:.\candidate.wim
wimlib-imagex verify .\candidate.wim
```

`verify` 是否可用取决于 WIM 是否带完整性表及工具版本。可把启动卷应用到足够的
主机临时空间，再做实际文件检查。`7z t` 只作辅助：归档工具报告 reference count
警告时不能直接写成“完整测试通过”，应改用 WIM 原生工具或实际应用结果确认。

### 4.2 触摸驱动准备清单

若候选 WIM 用于 `caihongtouch` 预验证，除“能进 PE”外还要确认驱动在**启动卷**内：

- `Windows\System32\drivers\caihongtouch.sys`
- `caihongtouch.inf`、`.cat` 签名目录与证书
- DriverStore 中的 `caihongtouch` 包
- `Windows\INF\oem0.inf` 的安装记录
- 离线 SYSTEM hive 中
  `ControlSet001\Services\caihongtouch` 存在，且 `Start=3`
- 驱动硬件匹配包含 `ACPI\NVT36532`
- 如构建使用 `winpeshl.ini` 落盘取证钩子，确认该文件也在启动卷中

注入到第二个非启动卷不会在默认启动时生效。比较两个 WIM 时先确认各自的
Boot Index；只比较文件总数或卷 1 可能得出错误结论。

### 4.3 触摸驱动高速回归：WIM 只引导一次，驱动包放 ESP

每轮改驱动后重新用 Dism++ 生成约 967 MB 的 WIM，成本主要来自重复搬运没有
变化的 WinPE，而不是驱动验证本身。需要多轮定位时改用 ESP live package：

1. 一次性把 CI 产物里的 `pe-touch-boot.cmd` 放入 WIM 的
   `Windows\System32\`，并在 `Windows\System32\winpeshl.ini` 的
   `[LaunchApps]` 中、`wpeinit.exe` 之后加入
   `%WINDIR%\System32\cmd.exe /c %WINDIR%\System32\caihong-touch-boot.cmd`。
   随后用 WIM 原生工具核对两份文件并正常替换 ESP WIM；这一步做完后，后续
   驱动迭代不再修改或替换 WIM。
2. 建立 ESP 目录 `\caihong\touch-live\`。首次及每个新构建只放同一 CI 产物中的
   `caihongtouch.sys`、`caihongtouch.inf`、`caihongtouch.cat`、
   `caihongtouch-test.cer`、`pe-touch-live.ps1`、`pe-touch-watch.ps1`。
   四件套和证书必须来自同一构建，合计约 20 KB，而不是数百 MB。
3. PE 启动后，WIM 内的小引导先挂载 ESP 并执行
   `\caihong\touch-live\pe-touch-live.ps1`。脚本在 RAM 中信任本次证书，
   先执行 `pnputil /disable-device /instanceid ACPI\NVT36532\0` 让旧驱动走
   正常 PnP 停用边界，确认停用后才无 `/force` 地清掉 WIM 中可能残留的旧
   `caihongtouch` 包；随后执行 `drvload`、`pnputil /add-driver /install` 和
   `pnputil /enable-device /instanceid ACPI\NVT36532\0`，从而保证本次启动
   加载的是 ESP 新包。结果写入同目录 `run.txt`，包括四件套 SHA-256 和全部
   命令输出。不得在设备仍活跃时执行 `sc stop` 或 `/force` 卸载；v1.4.0.2
   真机 0xCE 正是从这条不安全路径暴露。
   `Invoke-Capture` 必须直接使用 .NET `Process` 的整数 `ExitCode`；WinPE
   PowerShell 的 `Start-Process -PassThru` 可能在进程结束后仍返回空值，不能
   用于“停用成功才继续”的安全判定。
4. 隐藏 watcher 持续观察 `X:\Windows\caihongtouch.log`。内容每次变化时，先写
   `driver-log.tmp`，再改名为新的 `driver-log-NNN.txt`，因此硬挂或进入 900E
   时仍能从 ESP 取到最后若干份已刷盘快照。`watch-status.txt` 给出最新序号和
   字节数。
5. 回 Android 后只读挂载 ESP，先看 `run.txt`、`watch-status.txt` 和序号最大的
   `driver-log-NNN.txt`。再按 T0' 三判据判读，未过不得把
   `TOUCH_T1_LAUNCH` 翻到 1。

`1.4.0.1` 探针日志首行固定为
`T0 build v1.4.0.1 live-package probe`。若 `run.txt` 的包哈希已经是新值，但
驱动日志没有这行，说明运行的仍是 WIM 内旧烘入件，或 `restart-device` 没有
触发重新绑定；该轮不得算作 ESP 新包测试结果。即使 WIM 内烘入的是旧驱动，
脚本也会在替换前把它的 RAM 日志另存为 `driver-log-embedded.txt`，便于区分
两段运行。

2026-12-28 真机结果已满足 T0' 三判据（`bb t9`、非全 FF raw id、
`T0 chipid ok=1`），因此 v1.4.0.2 把 `TOUCH_T1_LAUNCH` 翻到 1；该版随后在
WinPE live 更新阶段暴露 `0xCE`（`caihongtouch.sys` 卸载时仍有挂起操作），
证明“能加载”不等于“能安全替换”。v1.4.0.3 修复 PnP/IRP 生命周期和 live
更新顺序，其日志首行是 `T1 build v1.4.0.3 live-package enabled`。后续 T1
轮次先核对这条指纹，再看 `T1 thread launch`、固件下载/健康行与触摸报告。

每轮唯一不可省的是设备侧重启和用户开机。可省掉的是 Dism++ 重新注入、重建
967 MB WIM、替换 ESP WIM 及对应哈希传输。只有在需要改变 WinPE 本体、
 引导钩子或系统组件时，才重新做完整 WIM。

### 4.4 usbphy 复用触摸链：ESP 侧分发器（2026-12-31）

`caihongusbphy` 不改 WIM，复用已接线的触摸引导链实现"进 PE 即安装"。ESP
剩余空间仅约 48 MB，放不下第二个 925 MB WIM，因此把 ESP 上原
`pe-touch-live.ps1` 原样改名保留为 `pe-touch-live-main.ps1`，用 10 行分发器
（仓库源文件 `scripts/stage3-drivers/usbphy/pe-esp-dispatcher.ps1`）接管原
文件名。WIM 内的 `caihong-touch-boot.cmd` 照旧执行该文件名，于是每次进 PE
先跑兄弟目录 `..\usbphy-live\pe-usbphy-live.ps1`（信任证书、清旧包、发现
`ACPI\QCOM0750` 节点、`drvload` + `pnputil /add-driver /install`、重启节点、
日志快照回 ESP），再跑原触摸脚本。两个子脚本经调用运算符互相隔离，任一
`exit` 不影响另一方；usbphy 包缺失时静默跳过。

usbphy 包 8 件套（sys/inf/cat/cer/obj + `install-usbphy.ps1` +
`pe-usbphy-boot.cmd` + `pe-usbphy-live.ps1`，同一 CI 构建
run-52786993512）放 `\caihong\usbphy-live\`，设备端与主机端 SHA-256 已核对。
结果看同目录 `run-usbphy.txt` 与 `driver-log-HHMMSS.txt`。回滚 = 删分发器、
把 `pe-touch-live-main.ps1` 改回原名。下次重做 WIM 时应补正规独立钩子：
`pe-usbphy-boot.cmd` 入 `Windows\System32\`，`winpeshl.ini` 在触摸行之后
加一行 `cmd.exe /c` 调用（该 cmd 已随包放在 ESP 备用）。

### 4.5 启动日志：每次开机一个新编号文件

`CaiHongDiag` 每次启动扫描 ESP 根目录，取第一个不存在的
`\caihong-log-NNN.txt`（001–999）作为本次会话文件；定时器、EoD、RTB 和结束
页刷新都只刷新这个编号，并在刷新前以读写模式删除、重建该文件。若删除不能
返回精确的 `EFI_SUCCESS`，就换下一个空编号，绝不回退到旧固定名，也不在旧
字节上截短覆盖。旧的 `\caihong-log.txt` 只保留作历史，不再写入。

启动测试后回 Android、保持解锁并接好 ADB，在工作区运行：

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File `
  '.\scripts\tools\pull-caihong-esp-logs.ps1'
```

脚本按需只读挂载 ESP，只拉编号 `caihong-log-NNN.txt` 与
`caihong\usbphy-live\` 下的驱动/运行/SetupAPI 证据到电脑
`参考资料\设备日志\<时间戳>-uefi-logs\`，随后卸载它自己挂载的 ESP。没有
编号日志时以非零状态结束并明确报错，不会把固定名的拼接文件冒充新日志。

## 5. 部署 WIM 到 ESP

1. 让设备处于 ESP 未被 WinPE 使用的状态，并保留主机备份。
2. 空间足够时，先把候选复制到同一文件系统的临时名称，完成大小和 SHA-256
   核对，再替换 `\sources\boot.wim`。ESP 只有约 1 GiB，不得假设它一定能同时
   容纳两个 WIM。
3. 空间不足时，先把候选放入设备数据区并核对哈希；进入 ESP 可写窗口后，删除
   ESP 上旧的 `sources\boot.wim`，立即复制候选到最终路径并复核。此时一旦中断，
   必须留在可回写 ESP 的 Android/recovery 通道，按主机备份恢复，不能直接启动。
4. 只有设备端最终文件的大小和 SHA-256 都匹配，才删除临时件并退出可写窗口。
   旧的 ESP 内文件不作备份保留，完整旧件继续留在主机。
5. 不要改动 `\boot\boot.sdi`，除非同时验证替换件与已知良好镜像一致且属于同一
   引导方案。
6. 卸载或只读重挂 ESP，再从设备端重算 `sources\boot.wim` 的 SHA-256，与主机值
   对照。

本项目已验证的原厂 `boot.sdi` SHA-256 为：

`CD2C00CE027687CE4A8BDC967F26A8AB82F651C9BECD703658BA282EC49702BD`

WIM 复制中断或哈希不符时禁止启动，直接重新传输并复核。

## 6. 修改并验证 BCD

以下步骤全部先对主机副本 `BCD.work` 执行。用实际枚举出的完整 GUID 替换尖括号
占位符，不要把花括号中的文字原样输入。

### 6.1 设置默认项并清除 PE 内存残留

```powershell
$BcdWork = '.\BCD.work'

bcdedit.exe /store $BcdWork /enum all
bcdedit.exe /store $BcdWork /default "<PE-LOADER-GUID>"
bcdedit.exe /store $BcdWork /set "<PE-LOADER-GUID>" removememory 0
```

若固件/BCD 工具不接受 `removememory 0`，不要对 BCD hive 做无校验的十六进制
手改。改用能够识别 BCD 元素类型的离线工具，在副本上让元素
`0x25000031` 变为不存在或 8 字节全零，再用原始元素解析器和 `bcdedit /enum all`
双重确认。

### 6.2 修改后的硬门

以下条件必须全部成立：

| 检查 | 通过条件 |
|---|---|
| Boot Manager 默认项 | 完整值等于本次枚举出的 PE loader GUID |
| Windows loader | 仍存在，设备、路径和标识未被改成 PE |
| PE loader | 仍指向 `ramdisk=[boot]\sources\boot.wim,...` 与 WinPE `winload.efi` |
| ramdisk/SDI | 仍指向 `{7619dcc8-fafe-11d9-b411-000476eba25f}` 及 `\boot\boot.sdi`，或本机实际等价的已确认对象 |
| PE 元素 `0x25000031` | 不存在，或原始值为 `00 00 00 00 00 00 00 00` |
| 完整枚举 | 能重新打开候选并正常列出所有对象，没有截断或解析错误 |

命令别名经常造成误判：

- `/enum` 输出中的 `{default}` 是“当前默认对象”的动态别名，不是稳定 GUID。
- Boot Manager 默认项是元素 `0x23000003`，不能拿别名文本代替原始值核对。
- 对错误 GUID 执行 `/set` 即使返回成功，也不等于目标条目已被修改。

### 6.3 回写 ESP

用通过硬门的 `BCD.work` 替换 ESP 的
`\EFI\Microsoft\Boot\BCD`，然后：

1. 重新挂载并比较主机文件与设备文件的 SHA-256；
2. 对设备侧 BCD 重新导出完整枚举；
3. 再检查默认项、PE ramdisk、SDI 和 `0x25000031`。

Boot Manager 在成功启动后可能更新 BCD 的序列号、时间戳等元数据，因此
“启动前候选”和“成功启动后回读件”的整文件哈希可以不同。整文件一致性用于传输
核对；启动后的可信判据仍是重新解析出的功能字段。

## 7. 启动诊断固件

首选已知能加载 WinPE 的非持久诊断构建。本项目截至 2026-12-28 的回归基线是：

- 当前 `018b407` 对应的 DEBUG + `pe_mode=true` 镜像；
- 历史 #85 诊断镜像。

在清除原厂 WIM 对应的 PE 条目 `0x25000031` 后，这两个基线均可进入 PE 桌面。
它们证明的是“固件与 BCD/WIM 链路”，不会自动证明后续注入的触摸驱动已工作。

启动形态：

```text
fastboot boot <Mu-caihong-diagnostic-...-DEBUG-pemode.img>
```

这是 RAM 启动，不写入 `uefi_a/uefi_b`。优先使用当前分支 CI 产出的
`pe_mode=true` 诊断镜像做触摸预验证；文件名、提交和镜像摘要必须一起记录。

## 8. PE 内验收

### 8.1 第一门：进入 PE 桌面

正常现象应包含：

1. Mu-Silicium 标志；
2. Windows 启动转圈；
3. PE 桌面出现。

只有桌面出现才记为“PE 已启动”。只出现 Mu 标志不构成成功。

### 8.2 第二门：驱动已进入运行时

在 WinPE 命令提示符执行：

```bat
pnputil /enum-drivers
pnputil /enum-devices /connected
sc.exe qc caihongtouch
sc.exe query caihongtouch
reg query HKLM\SYSTEM\CurrentControlSet\Services\caihongtouch /v Start
dir "%SystemRoot%\System32\DriverStore\FileRepository\caihongtouch*"
```

检查 `pnputil` 输出中是否出现 Novatek/`caihongtouch` 包及
`ACPI\NVT36532`，并记录每条命令的退出码和原始输出。驱动包在离线 WIM 中存在，
不等于运行时已经匹配并启动。

### 8.3 第三门：触摸功能

确认设备已绑定、服务已加载后，再进行实际触摸/坐标响应测试。项目已有取证位置：

- `X:\caihong-touch-log.txt`
- `X:\Windows\caihongtouch.log`
- `X:\caihong-status.txt`
- ESP 的 `\caihong\touch-log.txt`
- ESP 的 `\caihong\touch-live\run.txt`
- ESP 的 `\caihong\touch-live\driver-log-NNN.txt`

具体构建可能只启用其中部分日志；文件缺失时应结合 `pnputil`、服务和实触结果，
不能单凭某一文件不存在判定全部失败。把日志和屏幕结果复制到主机后先脱敏再入库。

## 9. 本次准备阶段的已验证与未验证边界

截至 2026-12-28，公开可复核的镜像锚点如下：

| 对象 | 体积 | SHA-256 | 状态 |
|---|---:|---|---|
| BYDJ PE v4.0.3 ISO 内原厂 `boot.wim` | 950,554,129 B | `FDEA3A3E88CD81D48AF1FA74E1D7DE71A3D0506A241DF43CE3DC7169A3A24636` | 清除 PE `0x25000031` 后，已实测可进入 PE 桌面 |
| 早期双卷候选 `boot.wim` | 970,089,415 B | `F8F6A1F6D22DFCDDF05CEC1380EF7AA0993A6820DE73D0B36B355C9F5C1F2BB9` | Boot Image=1；启动卷与 ISO 原厂镜像文件集一致，`caihongtouch` 位于第二卷，不能算有效触摸注入 |
| 单卷触摸候选 `new_boot.wim` | 966,752,074 B | `680F8B8BA765F8326E631AE39CE5D12B7FFE793E448BE5DD5F22EE660644A287` | ARM64 单卷，启动卷含 `caihongtouch` 包、服务和 PnP 匹配配置；**进入 PE 与触摸实测尚待完成** |

`new_boot.wim` 与原厂镜像的 `winload.efi`、`ntoskrnl.exe` 哈希一致，文件结构能
被 WIM 工具读取；7-Zip 全测仅报告 reference count 警告。因此它不是“已由 7z
完整验证通过”的镜像，仍需在 PE 中完成运行时验收。

本次 BCD 工作快照有两个公开哈希：

| 阶段 | SHA-256 |
|---|---|
| 清除 PE `0x25000031`、默认项为 PE 的启动前候选 | `05AC27A2493807C2A9E234AFC3B308EDF068EBB3583E0F7A804CE7A4C1C0277E` |
| 原厂 WIM 成功进入 PE 后正常元数据更新 | `DE650D21F7E2A07B99D3E66E5EA556108140CF3D1D580EF81B8CD1717F353186` |

后者回读仍保持 PE 默认项与零内存残留。它不能替代重新 `/enum all`。截至本文
核对时，触摸候选 `new_boot.wim` 尚未得到“实际触摸响应”的确认，也不能把原厂
WIM 的桌面成功记录移用给该候选。

## 10. 故障判读

| 现象 | 首查项 | 处置 |
|---|---|---|
| Mu 标志停留，始终没有 Windows 转圈 | PE loader 的 `0x25000031`；默认项是否真的指向 PE | 用实际 PE GUID 清零 `removememory`，重新枚举与回写；不要先换固件 |
| 转圈前一刻冻结、无蓝屏 | PE 可用内存与 ramdisk 展开体积 | 同上；确认 BCD 写入没有落在错误 GUID 或 `{default}` 别名 |
| `0xc0000017` | 固件内存图对 ramdisk 的可用内存不足 | 使用已验证的 `pe_mode=true` 诊断固件；这与残留 `removememory` 是两类不同问题 |
| PE 可进桌面，但无触摸 | 驱动是否在启动卷、是否绑定 `ACPI\NVT36532`、服务是否启动 | 依次看 `pnputil`、`sc` 与驱动日志；不要把“进桌面”写成“触摸通过” |
| 更换 WIM 后完全无变化 | 改的是否为 Boot Index 指向的启动卷 | 检查 WIM 卷号和 BCD 的 `ramdisk` 路径；第二卷注入不会自动生效 |
| 固件日志到 KEP/winload 后不再增长 | 固件环形缓冲的刷盘点 | KEP 后无新行不能单独证明卡在 KEP；要结合画面和 Windows/PE 侧证据 |
| 成功启动后 BCD 文件哈希变化 | Boot Manager 正常更新元数据 | 不按整文件哈希回滚；重新解析默认项、设备路径与元素值 |
| `fastboot boot` 后回到原系统 | 镜像变体、提交或 Fastboot 状态 | 核对 `pe_mode=true`、镜像 SHA 与命令结果，再重试已知良好基线 |

## 11. 回滚

### 11.1 只恢复 Windows 默认启动

这是最小回滚，优先执行。使用备份时枚举出的完整 Windows loader GUID：

```powershell
bcdedit.exe /store "S:\EFI\Microsoft\Boot\BCD" /default "<WINDOWS-LOADER-GUID>"
bcdedit.exe /store "S:\EFI\Microsoft\Boot\BCD" /enum "{bootmgr}"
bcdedit.exe /store "S:\EFI\Microsoft\Boot\BCD" /enum all
```

确认 Boot Manager 默认项已回到 Windows，且 PE 条目仍只作为非默认候选保留。

### 11.2 恢复完整基线

若 BCD 无法解析、默认项错误或字段被意外改动：

1. 用修改前备份覆盖 ESP 的 BCD；
2. 对设备侧文件重新计算 SHA-256，并与备份对照；
3. 重新枚举，确认 Windows 默认项、Windows loader 和原 PE ramdisk 配置；
4. 不删除 Windows loader，也不写 `uefi_a/uefi_b`。

若需撤销 WIM：

1. 先把主机保存的原厂 `boot.wim` 写回 `\sources\boot.wim`；
2. 核对 SHA-256
   `FDEA3A3E88CD81D48AF1FA74E1D7DE71A3D0506A241DF43CE3DC7169A3A24636`；
3. 按 11.1 恢复 Windows 默认项；
4. 删除 ESP 上不再使用的候选或临时文件，主机备份保留到用户确认结束。

只要 Windows loader 仍在且 BCD 可回写，就不需要以刷固件或重建分区的方式处理
PE 条目问题。任何超出 ESP BCD/WIM 范围的恢复动作都应停下并重新取得用户授权。

## 12. 发布与取证口径

可进入公开仓库的内容：

- 操作步骤、标准 GUID、公开的 WIM/BCD 哈希；
- 启动是否出现标志、转圈和桌面；
- 脱敏后的 `pnputil`/`sc` 结论与“触摸是否实测响应”；
- 镜像的架构、卷数、Boot Index 和关键文件摘要。

不得进入公开仓库的内容：

- 设备序列号、实际 GPT 分区 GUID；
- 原始 `/proc`、分区表、Fastboot 变量全集；
- token、下载直链、签名凭据；
- WIM、ISO、固件镜像、DriverStore 包、原始回滚备份。

每轮至少保存三组证据：修改前 BCD 枚举、修改后/设备回读 BCD 枚举、PE 内运行时
验收。把“PE 已进入桌面”“驱动包存在”“服务/设备已加载”“触摸已实测响应”分开
记录，禁止用前一级结果代替后一级结论。
