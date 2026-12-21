# 阶段 3：安装并引导完整 Windows 11 LTSC（caihong / SM8650）

> 前置：阶段 2 已完成（WinPE 桌面，run#85/iter3.45）。本文是设备安装完整 Windows 的落地计划，
> 基于 giulia（同款 SM8650，PE→cmd、整机内核卡死）与 rm9（RedMagic 9 Pro，完整 Windows 可用）的实证。

## 0. 设备分区现状（2026-12-21 Android root 实测）
- `windows` 分区 = `/dev/block/sda17`，**~149.7 GB，全空未格式化**（头部全零）→ 可直接作为 Windows 目标卷。
- ESP = `/dev/block/sda15`（FAT32，含 PE 的 bootmgfw.efi / BCD / sources\boot.wim）。
- userdata = sda14（329GB，f2fs/ext4，PE 读不了）。
- 主机已确认工具：`dism` / `diskpart` / `fastboot` 均在；LTSC ISO 已挂载；install.wim = 6.4GB（单 SKU Enterprise，index 1）。

## 1. 离线 apply 出可刷镜像（Task1，主机 DISM 路线，需管理员）
脚本已就绪：`tools/winbuild/make-image.ps1`（语法已校验）。**需管理员 PowerShell 运行**（本机 shell 非提权，UAC 自动提权不稳）：
```
# 以管理员身份打开 PowerShell，然后：
powershell -NoProfile -ExecutionPolicy Bypass -File "C:\Users\ABC32\caihong-woa-readonly\tools\winbuild\make-image.ps1"
```
产出 `tools\winbuild\windows.raw`（40GB 定长 VHD 去 512B 页脚 → raw）。
设备回来：`fastboot flash windows windows.raw`（刷进 sda17）。
> 注：脚本里 `bcdboot W:\Windows /s W:` 会在 NTFS 分区放一份 \EFI（我们固件读不了 NTFS，见 §2），
> 真正引导靠 ESP 的 BCD（§2）。这份 \EFI 无害，可留。

## 2. 引导方案（Task3，关键设计）
**核心事实**：我们的 UEFI 只编入了 FAT 驱动（DXE.inc 仅 `FatPkg/EnhancedFatDxe`），**没有 NTFS 驱动**。
但完整 Windows 引导**不需要固件读 NTFS**：
- 固件只需从 **FAT 的 ESP** 加载 `bootmgfw.efi`（微软的，固件用 FAT 驱动读得到）。
- `bootmgfw.efi` → `winload.efi` 自带 NTFS 驱动，自己去读 NTFS 的 windows 分区里的 `\Windows`。
- 所以：**Windows 的引导记录（bootmgfw.efi + BCD）必须落在 FAT 的 ESP 上，BCD 的 osdevice/bootdevice 指向 NTFS 的 sda17**。

落地（设备回来后二选一）：
- **方案 A（推荐，PE 里做）**：PE 自带 `bcdboot`。用 PE 自动脚本（阶段2已验证可进桌面）跑：
  `bcdboot X:\Windows /s S: /f UEFI`（X:=已 apply 的 windows 分区挂载点，S:=ESP），
  它会在 ESP 写 `\EFI\Microsoft\Boot\{bootmgfw.efi,BCD}`，BCD 自动含指向 windows 分区的条目。
- **方案 B（主机离线改 BCD）**：把 ESP 拉成镜像，主机用 bcdedit 挂 hive 加 Windows 条目（device partition = sda17 的 GPT 分区 GUID），再刷回。较繁琐。

**PE vs Windows 选择（无键盘）**：
- ESP 现有 BCD 默认指向 PE ramdisk。加 Windows 条目后，默认项决定进哪个。
- 要两者可切换且无输入：在固件 Bds 加一个**音量/电源键启动菜单**（CaiHongSpmiKeys 已读 SPMI 按键，需先确认按键可用——run#83 照片见 `SetupKeypad: Failed to Locate STI Device Path`，按键链路待验）。
- 短期最简：默认设成 Windows；要回 PE 就重刷 boot 镜像 / 改回默认。

## 3. 内核墙风险与待办（Task4，giulia 卡在这里）
giulia 把镜像成功 apply 后，**完整 Windows 内核启动即挂死**（无 ntbtlog、无 dump、USB 不枚举、黑屏）。PE 能到 cmd 但整机不行——差别在整机加载的驱动/平台依赖远多于 PE。对照 rm9（完整 Windows 可用）与 giulia 自查，SM8650 完整 Windows 起内核大概率需要：

1. **存储驱动**：UFS 在 Windows 侧要能读写（我们 UEFI 用 bounce，Windows 用自己的 dwc3/ufs 驱动 + 需要 ADSP/glink 供电与 clock）。**这是最可能第一个崩的点**。
2. **Gunyah 看门狗跨 EBS 续命**（rm9 明确做了）：否则内核起来几秒被看门狗咬 → 复位/dload（我们 run#84 的 900E 可能就是这个，也可能是 DSDT）。
3. **ACPI 完整度**：
   - **IORT/SMMU 描述**（giulia 表里缺，SID 0x1c00 上下文故障未处理）。
   - **更丰富 DSDT**：时钟/RPMh、PMIC、PEP、PDC、AOSS、SPMI、GPU、WLAN、BT、处理器容器（ACPI0010）。我们用的是 giulia 的**精简 353B DSDT**（够 PE，未必够整机）。
4. **CPU/GIC**：MADT GICC UID + enabled（已修）、GIC ITS 处理（giulia 移除 ITS 无变化）。
5. **电源/时钟/热**：无这些驱动整机可能直接崩或过热（giulia 警告：无电源/热管理曾烧坏硬件，勿无人值守）。

**建议推进顺序**：
1. 先 apply + 引导，看完整 Windows 卡在哪一步（黑屏/900E/蓝屏码/能进登录界面）——**这一步的失败模式决定后续**。
2. 开 Windows 内核调试（KD，WOA-Project NTDBG over USB/网络）拿崩溃点；或让内核写 minidump 到磁盘再读。
3. 按崩溃点补驱动/ACPI（IORT、DSDT、watchdog、storage）。

## 4. 安全红线（giulia/rm9 血泪）
- **勿无人值守跑完整 Windows**：无电源/热管理曾致电池肿胀、GPT 被写坏。每次上电短测、盯温度、备好断电。
- 装 Windows 用**独立的 sda17**，不动 Android 的 super/userdata/boot_a，保留随时回 Android。
- Windows Update 联网前务必**先中和**（rm9 教训），否则驱动替换可能变砖。
