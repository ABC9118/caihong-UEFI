# 一加平板 Pro（OPD2513 / SM8650）安装 Windows 11 从零到进桌面 —— 全流程 + 踩坑复现（2027-01-02）

> 环境：Windows 宿主机（PowerShell / git-bash）、设备 adb 串号 `6b0b02a`（Android 已 root，KernelSU）。
> 本文记录从「分区 + 写卷」一直到「能看到 Administrator 桌面」的全部步骤、每一步的验证、
> 以及这一路踩过的坑（现象 → 根因 → 修法）。所有命令按实际使用过的为准。


---

## ★ 最终成功路径（2027-01-02，LTSC + Dism++ 注入驱动，一次到位）

> 上面的 §8 是 CI 镜像那条；这条是用 Dism++ 往 LTSC 的 install.wim 里注了
> caihongtouch / qcwlanhmt8380 / tb710wcn 三个驱动后的完整通关记录。

1. **新镜像**：`new.wim`（7-Zip 读：1 个 index）——`7z l` 能看到
   `Windows\System32\DriverStore\FileRepository\caihongtouch.inf_arm64_e08bb283fcd36d28`
   等三个驱动目录（说明 Dism++ 注入成功）。
2. **分区**（89.3 GiB windows 版）：`15 esp 1.66 GiB`（84205568–84640767）、
   `16 msr 16 MiB`、`17 windows 89.3 GiB`（84644864–108057594，余 ~60 GiB 未分配）；
   `parted` 刷内核视图；`sgdisk --partition-guid 17:26E49D46…` + `--disk-guid 23E38A40…`。
3. **格式化/写卷**：`mkfs.fat -F 32 -n ESP /dev/block/sda15`；`mkntfs -f -L Windows /dev/block/sda17`；
   `ntfs-3g -o big_writes` 挂载后 `wimlib-imagex apply new.wim 1 /mnt/wr`（APPLY_RC=0）。
4. **ESP 现做**：`Windows\Boot\EFI\bootmgfw.efi` → `EFI\Microsoft\Boot\bootmgfw.efi` 与
   `EFI\Boot\bootaa64.efi`；`Windows\Boot\Fonts\*` → `EFI\Microsoft\Boot\Fonts\`；
   **BCD = `/data/local/tmp/bcd_cur.bin`（md5 d6464fe9…）**。
5. **剥 SpBcd**：`Windows\System32\Sysprep\ActionFiles\Specialize.xml` → 19892 B（md5 0572ed58…）。
6. **卷上准备**：`C:\oc.cmd`（见下）+ `C:\caihong\certs\{caihongtouch-test.cer, caihong-woa-wifi-test.cer}`。
7. **hive 状态机（每步：干净 hive 上改 → 删 LOG1/2 → 写回 → 重启）**：
   - 第 1 次启动原样：OOBE「准备就绪」→ 弹「Windows 无法更新计算机的启动配置」→
     hive 里 `GenState=7 / ChildCompletion\setup.exe=1`。
   - `setup.exe 1→3`（其余不动）→ 重启：OOBE「请稍等」卡一会 → 自动重启。
   - `Setup\CmdLine`: `oobe\windeploy.exe` → **`cmd /c C:\oc.cmd`** → 重启：
     **cmd 控制台窗口滚动打印 7 步 → [8/8] 3 秒后 shutdown /r → 重启 → 自动登录 Administrator → 桌面**。
8. 触摸/WiFi 驱动已由 Dism++ 进 DriverStore；oc.cmd 里开了 testsigning、装了两个测试证书进
   Root/TrustedPublisher 并 `pnputil /scan-devices`，重启后即绑定。

### 最终 `C:\oc.cmd`（SYSTEM，由 Setup 决策点 `Setup\CmdLine` 执行；输出直接打到屏幕 + C:\oc.log）

```cmd
@echo off
set LOG=C:\oc.log
echo == oc.cmd %date% %time% >> %LOG%

echo [1/7] activate Administrator ...
net user Administrator /active:yes
echo net_rc=%ERRORLEVEL% >> %LOG%

echo [2/7] write Winlogon autologon ...
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" /v AutoAdminLogon /t REG_SZ /d "1" /f >nul
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" /v DefaultUserName /t REG_SZ /d "Administrator" /f >nul
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" /v DefaultPassword /t REG_SZ /d "" /f >nul
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" /v DefaultDomainName /t REG_SZ /d "%COMPUTERNAME%" /f >nul

echo [3/7] clear Setup decision keys ...
reg add "HKLM\SYSTEM\Setup" /v OOBEInProgress /t REG_DWORD /d 0 /f >nul
reg add "HKLM\SYSTEM\Setup" /v SystemSetupInProgress /t REG_DWORD /d 0 /f >nul
reg add "HKLM\SYSTEM\Setup" /v SetupType /t REG_DWORD /d 0 /f >nul
reg add "HKLM\SYSTEM\Setup" /v CmdLine /t REG_SZ /d "" /f >nul

echo [4/7] enable testsigning ...
bcdedit /set {default} testsigning on
bcdedit /set {default} nointegritychecks on

echo [5/7] add test certificates ...
certutil -addstore -f Root C:\caihong\certs\caihongtouch-test.cer
certutil -addstore -f TrustedPublisher C:\caihong\certs\caihongtouch-test.cer
certutil -addstore -f Root C:\caihong\certs\caihong-woa-wifi-test.cer
certutil -addstore -f TrustedPublisher C:\caihong\certs\caihong-woa-wifi-test.cer

echo [6/7] pnputil scan-devices ...
pnputil /scan-devices

echo [7/7] oc_done
echo oc_done >> %LOG%

echo [8/8] reboot in 3s ...
shutdown /r /t 3 /f
echo shutdown_rc=%ERRORLEVEL% >> %LOG%
if not %ERRORLEVEL%==0 powershell -Command "Restart-Computer -Force" >> %LOG% 2>&1
```

### 本次又踩到的两个坑

- **「Windows 无法更新计算机的启动配置」**（日志 `windeploy` → `setup.exe exit code 0x1f / 0x8007001F`）：
  specialize 阶段失败。处理链和之前一样：先 `setup.exe 1→3` → OOBE「请稍等」→ 卡住重启 → 再改
  `Setup\CmdLine → cmd /c C:\oc.cmd` → 重启 → 桌面。
- **oc.cmd 的自动重启**：之前 `shutdown /r /t 2` 没生效；这次用
  `shutdown /r /t 3 /f` + 非 0 时 PowerShell `Restart-Computer -Force` 兜底，并打印返回码；
  重启放最后一步（之前把 `Setup\CmdLine` 清空、写 autologon 等都在它前面）。
  另：oc.cmd 里中文 `echo` 会因编码问题写出乱码（写文件时用 ASCII + 英文提示），
  输出不重定向到 `>nul`/`>> log`，就会显示在控制台窗口里给用户看进度。

---

## 1. 前置：工具与路径

| 用途 | 位置 |
|---|---|
| adb | `C:\Users\ABC32\Downloads\tools\adb.exe`（**另一个** adb，原 SDK 的 adb 曾出现 daemon 起不来） |
| sgdisk / mkntfs / mkfs.fat | `Codex/apk-work/woa-app/.../files/tools/{sgdisk,mkntfs,...}`（app 解包的）或 `D:/agent工作区/产物/flash20261226/androidflash/device-tools/` |
| parted | `/data/local/tmp/tools/parted`（设备上，1.6 版） |
| ntfs-3g（读写 NTFS 的唯一途径） | `/system_ext/bin/ntfs-3g`（设备自带，FUSE） |
| wimlib-imagex | `/data/user/0/com.caihong.flashshell/files/tools/wimlib-imagex`（app assets 解包） |
| sparseflash（写 sparse 卷） | `D:/agent工作区/产物/flash20261226/androidflash/device-tools/sparseflash` |
| 12-26 CI 镜像 10 段 | `D:/agent工作区/产物/flash20261226/androidflash/segments/windows-img-part-001..010.zst` + `segments.sha256` |
| 12-22 的 BCD（**关键**） | `/data/local/tmp/bcd_cur.bin`（md5 `d6464fe90c6e94520e24b248b4f29530`） |
| 原厂 LTSC ISO | `D:/agent工作区/ISO/zh-cn_windows_11_enterprise_ltsc_2026_arm64_dvd.iso`（7,816,478,720 B） |
| CI 构建的 winimg | GitHub Actions `build-windows-image.yml` 产物（winimg-20261226-89cb1c3，149 GiB 卷） |

> 设备内核**没有 iso9660、也没有 ntfs、也没有 ntfs3** → 不能 loop 挂 ISO，不能 mount NTFS。
> 读写 NTFS 只能靠 `/system_ext/bin/ntfs-3g`（FUSE）。

---

## 2. 分区表（150 GB 布局：esp 1 GiB / msr 16 MiB / windows 149.7 GiB）

原来 userdata 之后是 151.0 GiB 空区。最终的布局（**保持和 12-26 CI 镜像的 149 GiB 卷匹配**）：

| # | 名 | 大小 | 扇区（4096B/sector） |
|---|---|---|---|
| 15 | esp | 1024 MiB | 84205568 – 84467711 |
| 16 | msr | 16 MiB | 84467712 – 84471807 |
| 17 | windows | 149.7 GiB | 84471808 – 123703579 |

**必须保留的两个 GUID**（BCD 里写的都是这两个）：

- 磁盘 GUID：`23E38A40-49D6-7D76-A436-D3E752F1A4F6`
- windows 分区唯一 GUID：`26E49D46-60D9-417B-BA39-292520713D69`

### 2.1 重建顺序（踩坑版，最终可用）

```sh
SG=/data/user/0/com.caihong.flashshell/files/tools/sgdisk
P=/data/local/tmp/tools/parted
# 1) sgdisk 删旧建新
$SG --delete=15 --delete=16 --delete=17 /dev/block/sda
$SG --new=15:84205568:84467711 --typecode=15:EF00 --change-name=15:esp /dev/block/sda
$SG --new=16:84467712:84471807 --typecode=16:0C01 --change-name=16:msr /dev/block/sda
$SG --new=17:84471808:123703579 --typecode=17:0700 --change-name=17:windows /dev/block/sda
# 2) 让内核认到新分区表——BLKRRPART 会 EBUSY（userdata 被 dm 占用），只能走 parted(BLKPG)
$P -s /dev/block/sda rm 17; $P -s /dev/block/sda unit s mkpart windows ntfs 84471808 123703579
$P -s /dev/block/sda rm 15; $P -s /dev/block/sda unit s mkpart esp fat32 84205568 84467711
$P -s /dev/block/sda rm 16; $P -s /dev/block/sda unit s mkpart msr 84467712 84471807
# 3) 修回类型码/名字/GUID（parted 会改掉磁盘 GUID！）
$SG -t 15:EF00 -c 15:esp -t 16:0C01 -c 16:msr -t 17:0700 -c 17:windows /dev/block/sda
$SG --partition-guid=17:26E49D46-60D9-417B-BA39-292520713D69 /dev/block/sda
$SG --disk-guid=23E38A40-49D6-7D76-A436-D3E752F1A4F6 /dev/block/sda
```

**坑 1：`blockdev --rereadpt` / `toybox partprobe` 都 `EBUSY`**（userdata 的 dm 占着）。
→ 用设备上的 `parted`（libparted 走 BLKPG ioctl）逐个 `rm` + `mkpart`，内核才会认到新的 15/16/17。
**坑 2：parted 重建后磁盘 GUID 变了**（`17176E49-…`）→ BCD 的 device 元素里「盘 GUID + 分区 GUID」都对不上 → winload 报 `0xc000000f`。必须用 `sgdisk --disk-guid=…` 改回。
**坑 3：分区 GUID 也要手动恢复**（`--partition-guid=17:26E49D46…`），否则 BCD 找不到。

---

## 3. 写 Windows 卷（两条路，选一条）

### 3.1 路 A：用 12-26 的 CI 镜像 segments（**最终用这条成功**）

```sh
# 段文件推到设备
adb push segments/. /data/local/tmp/winflash/segments/
adb push device-tools/. /data/local/tmp/winflash/device-tools/
chmod 755 /data/local/tmp/winflash/device-tools/*

cd /data/local/tmp/winflash/segments && sha256sum -c segments.sha256   # 全 OK

# ESP（新，勿用备份）
/data/local/tmp/winflash/device-tools/mkfs.fat -F 32 -n ESP /dev/block/sda15

# 写 windows（10 段 zst，sparseflash 边解压边写 + 尾部零填充）
/data/local/tmp/winflash/device-tools/sparseflash --zero-fill --progress 2000 \
    /dev/block/sda17 /data/local/tmp/winflash/segments/windows-img-part-*.zst

/data/local/tmp/winflash/device-tools/ntfsfix -d /dev/block/sda17
```

实测：`149.657 GiB 目标、written_data 17.49 GB / zeroed 143.2 GB / 235.5 s / 648 MiB/s / fully covered: yes`。

### 3.2 路 B：原厂 LTSC ISO 直灌（**这条路 specialize 没走通，仅留存档**）

```sh
# ISO 用 7-Zip 在 PC 抽 install.wim（6.83 GB，idx 1 = Windows 11 Enterprise LTSC 2026 zh-CN, build 26300）
7z e -o... zh-cn_windows_11_enterprise_ltsc_2026_arm64_dvd.iso sources/install.wim \
      efi/boot/bootaa64.efi efi/microsoft/boot/bootmgfw.efi
adb push install.wim /data/local/tmp/install.wim

# 分区同 2；ESP mkfs.fat + 解包自备的 ESP tar 备份（不含 PE 的 sources/boot.wim 与 caihong-log*）
# windows：mkntfs 后挂 ntfs-3g（注意 big_writes，否则 0.2–0.5 GB/min）
T=/data/user/0/com.caihong.flashshell/files/tools
/system_ext/bin/ntfs-3g /dev/block/sda17 /mnt/wr -o big_writes
$T/wimlib-imagex apply /data/local/tmp/install.wim 1 /mnt/wr     # 约 13 分钟（2350s vs 815s 有无 big_writes 差一倍多）
sync; umount /mnt/wr
```

**坑 4：`dd conv=sparse` 报 `dd: bad conv=sparse`**（toybox 的 dd 不认）→ 去掉该参数。
**坑 5：ntfs-3g 没挂 `-o big_writes` → 写速度掉到 0.2–0.5 GB/min**；加上后 ~1.1 GB/min。
**坑 6：内核无 iso9660**（`mount -o loop ISO` → "No such device"）→ ISO 的解包在 PC 上用 7-Zip 做。
**坑 7：mkntfs 在 mmc loop 上 I/O error**：loop 设备 `logical_block_size=512` 而盘是 4096 → 512 字节写越界。绕开：直接对真分区 `/dev/block/sda17` 做 mkntfs（真分区逻辑块 4096，BPB 会是 0x1000 就对）。

---

## 4. ESP 与 BCD（**本次最大的坑在 BCD**）

### 4.1 ESP 内容（现做，不用备份）

```
EFI\Boot\bootaa64.efi          ← 拷 Windows\Boot\EFI\bootmgfw.efi
EFI\Microsoft\Boot\bootmgfw.efi ← 同上
EFI\Microsoft\Boot\Fonts\*     ← Windows\Boot\Fonts\*
EFI\Microsoft\Boot\BCD         ← ★ 见下
```

挂 ESP 的方法（Android 侧 / 注意别写成 `mount` 不带 `-t`）：

```sh
mount -t vfat /dev/block/sda15 /mnt/e2
cp ... ; sync ; umount /mnt/e2
```

### 4.2 BCD：必须用 **12-22 的 bcd_cur.bin**

- 我们现在用的「备份里的 BCD（derived BCD_fixed/2de04e22…）」**有问题**：用它启动会弹
  「Windows 无法在安全模式下完成安装」。换成 **12-22 的 bcd_cur.bin**（md5 `d6464fe9…`）后立刻正常。
- `bcd_cur.bin` 的 device/osdevice 里写的就是 26E49D46 / 23E38A40（与当前分区一致），
  它的 loader 对象是 `{e3d526a0…}`（"Windows 11"、`\Windows\system32\winload.efi`、`\Windows`）。
- 它的 `{bootmgr}` 23000003 default 指向它，displayorder = [win11, Windows Setup]。

写入：

```sh
mount -t vfat /dev/block/sda15 /mnt/e2
cp /data/local/tmp/bcd_cur.bin /mnt/e2/EFI/Microsoft/Boot/BCD
sync; md5sum /mnt/e2/EFI/Microsoft/Boot/BCD   # d6464fe90c6e94520e24b248b4f29530
umount /mnt/e2
```

**坑 8：`0xc000000f`** 两个原因都经历过：
  a) 备份 BCD 的 **default 指向「Windows Setup」**（`{7619dcc9…}`，`\windows\system32\boot\winload.efi`）而不是「Windows 11」→ winload 找不到设备。
  b) parted 换了**磁盘 GUID**（见坑 2）。修：`sgdisk --disk-guid=23E38A40…`。
**坑 9：「Windows 无法在安全模式下完成安装」对话框**：不是 BCD 的 safeboot（`25000080=0` 查过），
是那份旧 BCD 自己的问题（换 `bcd_cur.bin` 后消失）。
**坑 10：改完 BCD 之后 bootmgr 会回写**（md5 会变，属正常，元素值不变）。

---

## 5. 首启：从 OOBE 到桌面（12-22 走通的顺序）

> 这一段就是把 12-22 那次（`PROJECT-STATE #63–#67`）复刻出来。

### 5.1 先弹「Windows 安装程序无法将 Windows 配置为在此计算机的硬件上运行」

**根因**：`C:\Windows\System32\Sysprep\ActionFiles\Specialize.xml` 里两段
`Microsoft-Windows-Sysprep-SpBcd`（spbcd.dll）在找不到 system store 时失败（0xC0000098）。
**修**：删掉这两段 `<imaging>…</imaging>`：

```python
import re
s = open("Specialize.xml", encoding="utf-8").read()          # 21099 B
blocks = re.findall(r'<imaging[^>]*>.*?</imaging>', s, flags=re.S)
out = s
for b in blocks:
    if "SpBcd" in b: out = out.replace(b, "")
open("Specialize.nospbcd.xml","w",encoding="utf-8").write(out)  # 19892 B, md5 = 0572ed58d98ba0949e052f7e35e47673
```

```sh
# ntfsfix -d 后再挂 rw 写
/data/local/tmp/winflash/device-tools/ntfsfix -d /dev/block/sda17
/system_ext/bin/ntfs-3g /dev/block/sda17 /mnt/wr -o big_writes
cp /data/local/tmp/Specialize.nospbcd.xml /mnt/wr/Windows/System32/Sysprep/ActionFiles/Specialize.xml
sync; umount /mnt/wr
```

### 5.2 之后 OOBE 会「启动服务→黑屏重启」：GENSTATE=6 要改回 4

日志（`Windows\Panther\UnattendGC\setupact.log`）：

```
Found generalization state [0x4], setup.exe completion flag [False] --> launching setup.exe
Found failed generalization state [6] --> system is in an invalid state
Failure occured during online installation; cannot complete at this time [0x8030000C]
```

hive 改（**必须是干净 hive：seq1==seq2 才能改，并且改完要删 LOG1/2**）：

- `HKLM\SYSTEM\Setup\Status\SysprepStatus\GeneralizationState`：**6 → 4**
- `HKLM\SYSTEM\Setup\Status\ChildCompletion\setup.exe`：1 → 0

### 5.3 再后状态机：GenState 4→7 且 ChildCompletion\setup.exe=3

(12-22 #66)：`GenState 4→7`、`ChildCompletion\setup.exe 1→3` → 启动会看到 OOBE「请稍等」（那一轮又失败）。

### 5.4 最后：把 `Setup\CmdLine` 改成 `cmd /c C:\oc.cmd`

(12-22 #66 末 → #67)：Setup 的决策点会以 **SYSTEM** 跑 CmdLine。改：

`HKLM\SYSTEM\Setup\CmdLine`：`oobe\windeploy.exe` → **`cmd /c C:\oc.cmd`**（在 38 字节的 data 格里原位改写 + 0 填充）

卷根写 `C:\oc.cmd`：

```cmd
@echo off
set LOG=C:\oc.log
echo == oc.cmd %date% %time% >> %LOG%
net user Administrator /active:yes >> %LOG% 2>&1
echo net_rc=%ERRORLEVEL% >> %LOG%
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" /v AutoAdminLogon /t REG_SZ /d "1" /f >> %LOG% 2>&1
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" /v DefaultUserName /t REG_SZ /d "Administrator" /f >> %LOG% 2>&1
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" /v DefaultPassword /t REG_SZ /d "" /f >> %LOG% 2>&1
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" /v DefaultDomainName /t REG_SZ /d "%COMPUTERNAME%" /f >> %LOG% 2>&1
reg add "HKLM\SYSTEM\Setup" /v OOBEInProgress /t REG_DWORD /d 0 /f >> %LOG% 2>&1
reg add "HKLM\SYSTEM\Setup" /v SystemSetupInProgress /t REG_DWORD /d 0 /f >> %LOG% 2>&1
reg add "HKLM\SYSTEM\Setup" /v SetupType /t REG_DWORD /d 0 /f >> %LOG% 2>&1
reg add "HKLM\SYSTEM\Setup" /v CmdLine /t REG_SZ /d "" /f >> %LOG% 2>&1
reg add "HKLM\SYSTEM\Setup\Status\ChildCompletion" /v setup.exe /t REG_DWORD /d 3 /f >> %LOG% 2>&1
echo oc_done >> %LOG%
shutdown /r /t 2
```

启动 → Setup 跑 oc.cmd（黑屏 30–60s）→ 自己重启 → 自动登录 Administrator → **「正在准备 Windows」**（bake 要 2–5 分钟，甚至 10 分钟，别强行重启）→ 桌面。
后来发现 **进桌面之后再启动会重新触发 Setup\CmdLine → oc.cmd → 每次自动重启（黑屏循环）**：这时要把 `Setup\CmdLine` 清空 + `OOBEInProgress=0` + `SystemSetupInProgress=0`（即「清状态」）再启动。

---

## 6. 这一步踩过的 hive 坑（最重要）

1. **改 hive 的前提：hive 必须干净（`seq1==seq2`）**。每次启动后 seq 会变、hive 变大；
   用**上次成功时那份**（例如 `SYSTEM.ci3.fix` → `SYSTEM.clear`）做基线。
2. **改完要把 `SYSTEM.LOG1 / SYSTEM.LOG2` 删掉**（否则旧事务回放会把你的改动「吃回去」）。
   但 **脏 hive（seq1≠seq2）又删 LOG → winload 直接拒绝：`0xc000014c`**（Error: `\Windows\system32\config\system` 该文件丢失或有错）。
   → 所以：**在干净 hive 上改 + 删 LOG** 是正确姿势；脏 hive 上改/删 LOG 都会出问题。
3. **强断电次数多 → hive 变脏 → `0xc0000001`（开机后黑屏/恢复）**。
   修法：把**已知能启动的那份 hive**（`SYSTEM.clear`，md5 `5dbd17e5a4949af00c9a5daa041084d5`）写回并删 LOG。
4. **改了 hive → 有时会出现「黑屏只有背光」而不是报错**（这时多半是 Setup 决策点没走或 `oc.cmd`/状态不对，先看 hive 的 `\Setup` 值）。

改 hive 的实操（内联 DWORD 修改；REG_SZ 的 data 在独立 data 格）：

```python
import struct
d = bytearray(open("SYSTEM.xxx", "rb").read())
# DWORD 内联：vk 的 data 就在 vk+8（namelen 在 vk+2；name 在 vk+20）
i = d.find(b"GeneralizationState"); vk = i - 20
struct.pack_into("<I", d, vk + 8, 7)                 # 4 -> 7
# REG_SZ（CmdLine）：vk+8 = data 偏移（相对第一个 hbin 0x1000）；字符串在 0x1000+offset +4
i = d.find(b"CmdLine"); vk = i - 20
off = struct.unpack_from("<I", d, vk + 8)[0] + 0x1000 + 4
new = ("cmd /c C:" + chr(92) + "oc.cmd").encode("utf-16-le")
d[off:off+38] = new + b"\x00" * (38 - len(new))
open("SYSTEM.fixed","wb").write(bytes(d))
```

写回卷：

```sh
umount /mnt/wro 2>/dev/null
/data/local/tmp/winflash/device-tools/ntfsfix -d /dev/block/sda17     # 清脏位
mkdir -p /mnt/wr; /system_ext/bin/ntfs-3g /dev/block/sda17 /mnt/wr -o big_writes
cp /data/local/tmp/SYSTEM.fixed /mnt/wr/Windows/System32/config/SYSTEM
rm -f /mnt/wr/Windows/System32/config/SYSTEM.LOG1 /mnt/wr/Windows/System32/config/SYSTEM.LOG2
sync; md5sum ...; umount /mnt/wr
```

---

## 7. 键盘/触摸/驱动这一摊（尚未在 LTSC 一役里成功，过程留档）

- 12-26 CI 镜像的 bake 层给 `C:\caihong\touch\` 放了 `caihongtouch.{inf,sys,cat}` + `caihongtouch-test.cer`。
- **`Startup` 里放 .cmd 跑 bcdedit/certutil/pnputil 不行**（普通用户 token；日志里 `bcdedit` 报「无法打开引导配置数据存储」；
  `certutil` 两个 store 居然成功了、`pnputil` 走到「正在添加驱动程序包 caihongtouch.inf」就断）。
- **`\Windows\System32\Tasks\CaihongTouchInject.xml`（BootTrigger+SYSTEM）放文件后没被执行**（没有日志）。
- 可以用的 SYSTEM 通道是 **`Setup\CmdLine`**（oc.cmd 就是这么跑起来的）——可把 `CmdLine` 指到 `cmd /c C:\ti.cmd`，
  ti.cmd 里做：`bcdedit testsigning on/nointegritychecks on` + `certutil -addstore Root/TrustedPublisher` +
  `pnputil /add-driver C:\caihong\touch\caihongtouch.inf /install` + `pnputil /scan-devices`，
  最后 `reg add HKLM\SYSTEM\Setup /v CmdLine /d ""` 防循环。
- 测试模式（testsigning）要**重启后才生效**；证书必须进 Root 与 TrustedPublisher。

---

## 8. 一句话复现清单（成功路径）

1. 分区（2）+ `sgdisk --disk-guid` 回 23E38A40…、`--partition-guid` 回 26E49D46…；
2. `mkfs.fat -F 32 -n ESP /dev/block/sda15`（新）、`sparseflash --zero-fill … /dev/block/sda17`（12-26 的 10 段）；
3. ESP 里放 bootmgfw.efi + Fonts + **bcd_cur.bin（12-22）→ EFI\Microsoft\Boot\BCD**；
4. `Specialize.xml` 剥 SpBcd（md5 0572ed58…）；
5. hive：GenState 6→4、ChildCompletion\setup.exe 1→0（清）→ 4→7 + setup.exe 3 → `CmdLine=cmd /c C:\oc.cmd`，每步干净 hive + 删 LOG；
6. 卷根 `oc.cmd`；重启 →「正在准备 Windows」等 5–10 分钟 → Administrator 桌面；
7. 进桌面后：清 `Setup\CmdLine`（防 oc 循环），要装驱动就用 Setup CmdLine 的 SYSTEM 通道。


---

## 附：安卓 App 要改的事项（待逐条实现，2027-01-02 复盘）

### A. 硬阻塞（不改装不上）

1. ISO 不能 loop 挂载（内核无 iso9660）→ 只接受已抽好的 install.wim，或在 app 里做 ISO9660 解析。
2. NTFS 不能 `mount -t ntfs3` → 改 `/system_ext/bin/ntfs-3g`（FUSE，`-o big_writes`，先 `ntfsfix -d`，写完 `sync`）。
3. 新建分区后内核看不到新节点（BLKRRPART EBUSY）→ bundle `parted` 做 rm/mkpart（BLKPG）刷内核，或做成「建完分区重启后再继续」两阶段。
4. parted 会改盘 GUID → 建之前记录旧 GUID，建后 `sgdisk --disk-guid=` / `--partition-guid=` 恢复（盘 23E38A40…、windows 26E49D46…）。
5. BCD 必须写对：default = Windows 11 loader（不是 Windows Setup）、device = 26E49D46 + 盘 GUID、`\Windows\system32\winload.efi`、`SafeBoot=0`；不能照抄旧 ESP 的 BCD。
6. ESP 要现做：mkfs.fat → 从卷取 bootmgfw.efi / Fonts → 写 BCD。不要 tar 还原。
7. 剥 `Specialize.xml` 的 SpBcd（20978→19892 B，md5 0572ed58…）。
8. Setup 状态机（3 步 restart）：原样 boot → 改 `ChildCompletion\setup.exe` 1→3 → 改 `Setup\CmdLine` → `cmd /c C:\oc.cmd` → 桌面。

### B. 新增/改造模块

9. HiveEditor：离线读写 SYSTEM hive（DWORD 内联在 vk+8；REG_SZ data 独立格），只在干净 hive 上改、改完删 LOG1/2；保存「已知好」快照用于回滚。
10. oc.cmd 生成器（屏幕打印 + 日志 + net user/autologon/清 Setup 键/bcdedit testsigning/certutil 两证书/pnputil scan-devices/`shutdown /r /t 3 /f`+PowerShell 兜底）。
11. 驱动：Dism++ 注入 DriverStore（PC 侧）；App 只做 testsigning+证书+scan-devices。
12. 重启编排：每步之间重启；状态机控制器。

### C. 既有代码要改的

13. RootExec 补 parted/ntfs-3g/ntfsfix/wimlib 调用；删 MountIsoReadOnly。
14. WindowsInstaller.install() 按实测重写；dropDrivers（任务 XML）实测没跑起来，废弃 → 统一 oc.cmd 的 certutil+pnputil。
15. IsoDownloader 保留为「拿 ISO」入口；后续要么提示 PC 侧抽 wim，要么引入解 ISO 的能力。
16. 四步向导第 4 步文案按新链路改。

### D. 用户新定的产品结构（2027-01-02）

- **缩容**独立入口；**分区**独立入口：
  - 类 DiskGenius 的分区管理：图形化显示（只显示 userdata 及其后的分区）、自由删除/创建分区、自由选择分区类型（ESP / MSR / Basic Data / Linux…）。
  - 需要：GPT 导出/回滚（sgdisk --backup / --load-backup）、改后刷内核视图、保持盘 GUID、1MiB 对齐、userdata 与系统关键分区不可删的护栏、操作确认。
- **Windows 安装**：支持多系统（保留旧系统），或「先删除原系统再重装」两种模式；安装目标可以是已有 NTFS 分区或新建的分区。
- 驱动注入（WiFi 目前仍不通）待查：`pnputil /enum-devices /class net` 看设备/错误码、`setupapi.dev.log`、DriverStore 里 qcwlan/bridge 是否都在、testsigning 是否真的 on。
