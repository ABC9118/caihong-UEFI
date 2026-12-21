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
产出 VHD（40GB 定长）→ 去 512B 页脚 → raw。**大文件一律放 `D:\agent工作区\winbuild\`（D: 剩 114GB；C: 已不足）**。
- ⚠️ 空间坑：`make-image.ps1` 原设计是「40GB VHD + 再复制一份 40GB raw」= 80GB，C: 放不下（现剩 ~37GB），
  **raw 复制步骤会失败**（VHD 本身应能建完）。
- 修法（脚本跑完/失败后我来做）：VHD 建好后不再整体复制，直接**就地剥页脚**：把 `windows.vhd` 尾部 512B 截掉即为
  raw（VHD fixed 前部就是纯分区数据），输出到 `D:\agent工作区\winbuild\windows.raw`。省一整份 VHD 的空间。
- 设备回来：`fastboot flash windows windows.raw`（刷进 sda17，raw 是 NTFS 卷数据，非 GPT，直刷分区正确）。
> 注：脚本里 `bcdboot W:\Windows /s W:` 会在 NTFS 分区放一份 \EFI（我们固件读不了 NTFS，见 §2），
> 真正引导靠 ESP 的 BCD（§2）。这份 \EFI 无害，可留。

### 1.1 实测产出（2026-12-21，脚本跑完）
- DISM apply + `bcdboot W:\Windows /s W: /f UEFI` 全部成功：`winload.efi present=True`、`bootmgfw.efi present=True`，VHD 正常卸载。
- 脚本**最后剥页脚步骤崩在 Int32 溢出**（`42949672960 > [int32]`），VHD 本身完好——这是脚本 bug，非空间问题。
- 用 64 位流式重做后确认 VHD 布局：`windows.vhd` = **MBR 分区盘**（55AA，entry0 type=0x07，**NTFS 起始 LBA2048=字节 1048576**，sectors=83,881,984≈40GB，NTFS 引导扇区魔数 `4E544653` 实证）。
- ⚠️ 因此**不能直接刷整盘**（会把 MBR 嵌进 sda17，winload 解析不了）。已切出**裸 NTFS 卷**作为最终镜像：
  - ✅ 最终产物 **`D:\agent工作区\winbuild\windows-ntfs.raw`**（42,947,575,808 字节，偏移 0 即 NTFS 引导扇区）。
  - 刷法（设备回来）：`fastboot flash windows D:\agent工作区\winbuild\windows-ntfs.raw` → sda17 直接呈现 NTFS 卷给 winload。
  - 主机 DISM 的 `\EFI`（在 NTFS 卷内）无用于引导（固件读不到 NTFS）；ESP 侧 bootmgfw+BCD 仍需在 PE 里 `bcdboot`（§2.1）。

## 2. 引导方案（Task3/§2，关键设计）
**核心事实（源码实证）**：
- 引导链 = 固件 Bds 枚举 ESP → 加载 `\EFI\BOOT\BOOTAA64.EFI`（**它就是微软 bootmgfw.efi 的兜底改名**）→ bootmgr 读 ESP 上 `\EFI\Microsoft\Boot\BCD` → winload.efi → PE ramdisk。
- 固件 `Include/DXE.inc` 只有 `PartitionDxe` + `FatPkg/EnhancedFatDxe`，**全仓无 NTFS 驱动**（git grep 实证）。
- 完整 Windows 引导**不需要固件读 NTFS**：bootmgr/winload 自带 NTFS 驱动，自己去读 NTFS 的 sda17 里的 `\Windows`。
- ∴ Windows 的引导记录（bootmgfw.efi + BCD）落在 **FAT 的 ESP** 上，BCD 的 osdevice/bootdevice 指向 NTFS 的 sda17 即可，**零固件改动**。

### 2.1 落 ESP 的 BCD（设备回来后，在 PE 里做，推荐方案 A）
关键陷阱：**`bcdboot` 会重写 `\EFI\Microsoft\Boot\BCD`，抹掉现有 PE 条目**。流程须保序：
1. 备份现有 PE BCD：`copy S:\EFI\Microsoft\Boot\BCD S:\EFI\Microsoft\Boot\BCD.pe`
2. apply 完 windows 分区（挂载为 X:，ESP 为 S:）后写 Windows 引导：
   `bcdboot X:\Windows /s S: /f UEFI` → ESP 得到指向 sda17 的 Windows 条目（此时默认=Windows）。
3. **把 PE 条目并回来**（保留 PE 可引导）：用 bcdedit 挂 `BCD.pe` 取 PE 的 ramdisk osloader 条目参数，
   在正式 BCD 里 `/copy {<pe-guid>} /d "WinPE" /g`（若无法跨 store copy，则 `/create {guid} /application osloader`
   后逐条 `/set ... device/bootdevice ramdisk=[...]\sources\boot.wim,{ramdiskoptions}`、`path \Windows\system32\winload.efi`）。
   具体 GUID/ramdiskoptions 以设备实测为准。

### 2.2 PE↔Windows 无键盘选择（§2 目标）
**首选（零固件代码）**：bootmgr 自带启动菜单，且读 **ConIn**。CaiHongSpmiKeys 已安装 `EFI_SIMPLE_TEXT_INPUT_PROTOCOL`
（电源=Enter/确认，音量上=↑，音量下=↓），经 ConSplitter 聚合成 gST->ConIn。让 bootmgr 显示菜单即可用物理键选：
```
bcdedit /store S:\EFI\Microsoft\Boot\BCD /set {bootmgr} bootmenupolicy Standard
bcdedit /store S:\EFI\Microsoft\Boot\BCD /set {bootmgr} timeout 5
bcdedit /store S:\EFI\Microsoft\Boot\BCD /displayorder {Windows} {WinPE}
bcdedit /store S:\EFI\Microsoft\Boot\BCD /default {Windows}
```
→ 开机 5 秒窗口，音量上下选择、电源确认；不选则默认进 Windows。
- **待设备验证的唯一前置**：SPMI ConIn 是否真被 bootmgr 读到。run#83 照片曾见 `SetupKeypad: Failed to Locate STI Device Path`
  ——那是 SetupBrowser 找 **STI（Simple-Text-In）** 设备失败，**不等于** legacy ConIn 失败；bootmgr 用的是 legacy
  `gST->ConIn->ReadKeyStroke`。需真机确认 CaiHongSpmiKeys 的 SimpleTextIn 有经 ConSplitter 进 ConIn（APRIORI 里
  ConSplitterDxe 在 SimpleTextInOutSerial 之后，正常会聚合）。若确认读到 → §2 完成且**不动固件**。

**兜底（仅当上面读不到才做，需真机验证，暂不盲发）**：加一个极小的 `CaiHongBootSel` DXE 驱动，在 Bds 起 BOOTAA64 之前
一次性轮询 SPMI 按键（复用 ChKeysReadByte 逻辑），音量上长按→把 BootNext/引导目标指向 Windows 专用 BCD 路径，否则走默认 PE。
守卫原则：**任何探测失败 = 完全不改现有行为**（PE 仍能进，绝不影响已跑通的阶段2）。此驱动等按键链路证实后再写、再上 CI。


## 2.6 winload 版本 / KEP 26300 校验点（⚠️ 整机首启必查）
LTSC 完整版 = **build 26300**，其 `winload.efi` 的 codebase semester 可能不同于阶段2 PE（28000，检出为 **Bromine**）。
- Mu-Silicium `KernelErrataPatcherLib/Winload.h` 覆盖 semester：Legacy / Germanium / Vibranium / Selenium / **Bromine(0x4D0)** / **Krypton(0x860)** / **Rubidium(0x9D0)**——**按目标指令模式匹配，非按 build 号**。
- 26300 通常落在已覆盖的早期 semester，但**必须实测确认**：KEP 在 BdsDxe 里（早于 Windows），输出进 **固件日志 `caihong-log.txt`**，不是 Windows 日志。查这两行之一：
  - `[WINLOAD] Detected Codebase Semester = X` ✅（X∈{Selenium,Bromine,Krypton,Rubidium}）
  - `[WINLOAD] Failed to Detect Codebase Semester!` ❌ → 整机不过/多核挂。
- **兜底**：若 Failed，在 `scripts/build.sh` 里对 `Winload.h` 追加 26300 semester 条目（TransferToKernelOffset + TargetInstruction，从 install.wim 的 winload.efi 反推或照 giulia 26300 值），CI 重建。
> 顺序：刷 `windows-ntfs.raw` → 整机首启 → 读 `caihong-log.txt` 先看这行，再看是否进登录界面（recon 环 §2.1/控制平面）。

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
