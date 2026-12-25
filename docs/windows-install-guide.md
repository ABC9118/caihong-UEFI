# caihong Windows 镜像安装指南（v2 刻录模型 — 2026-12-24）

> **状态：v0.2（2026-12-24，取代 v0.1 草案；v0.1 = legacy sda17 复用路径，保留于
> git 历史 66e1640）。** 事实源 = `docs/stage3-image-pipeline-blueprint.md`（v2 章节
> §13–§17）；本指南是其「面向刷机器的人」的操作版。关联：
> `stage3-install-boot-plan.md`（刷写授权门）、PROJECT-STATE §7 #90/#91/#103/#109。
> **单位约定：全程 GB，1 GB = 2^30 B（与 Windows 资源管理器一致）。**

## 0. 这是什么

CI（`build-windows-image` workflow）单次构建产出「已安装 + 已精简 + 已烘补丁」的
**裸 NTFS 4Kn 卷镜像**（偏移 0 = NTFS 引导扇区，无 MBR，BPB BytesPerSector=4096）。

**v2 刻录模型（2026-12-24 用户裁定）**：构建输入 `windows_total_gb`（整数 GB，
默认 150）= 分配给 Windows 的总空间，CI 把它切成 **ESP 1 GB + windows 分区
total−1 GB**（小分区尺寸构建时定死，刷机端不可自定义、Windows 分区必为整数 GB
无小数）。刷机时从 **userdata（sda14）收缩**刻录出新的 `esp`/`windows` 分区
（旧 sda17 windows / sda15 esp 保留并自动 rename 为 `windows-legacy`/`esp-legacy`
消歧，验证门过后可手动回收）。**userdata 必须重格式（全毁）**——f2fs 不可在线
收缩，这是刻录的前置条件。

发布形态：**Android sparse v1** + 每段独立 zstd 帧（默认 -3），1.8GiB 分段，
配 `manifest.json`（段序/尺寸/sha256/源总量/源 sha256）与 `segments.sha256` 侧车。

一次构建产出 **manifest 件 + 逐分卷件（≤12）+ tools / reports / 套件 zip ×2**（GitHub Actions，保留 30 天）：

| artifact | 内容 |
|---|---|
| `caihong-winimg-segments-<tag>` | `manifest.json` + `segments.sha256`（分卷索引/尺寸/sha256/源总量/源 sha256） |
| `caihong-winimg-seg-<tag>-part-NNN` | 逐分卷件：每 artifact 一个 `windows-img-part-NNN.zst`（≤12 静态槽位 + hashFiles 守卫；段数 >12 = 构建守卫明确失败） |
| `caihong-winimg-tools-<tag>` | legacy loose 工具（sparseflash 双架构、flash_windows.sh v1、merge.ps1、zstd.exe、工具源码） |
| `caihong-winimg-reports-<tag>` | `build-manifest.json`、`partition-layout.json`、trim/bake 报告、`wim-info.txt`、sparse 统计 |
| `caihong-winimg-winflash-<tag>` | **winflash.zip**：flash-windows.ps1 + merge.ps1 + zstd.exe + pc-tools/(adb.exe、fastboot.exe、AdbWinApi.dll) + device-tools/ + manifest + partition-layout.json + layout.env + README |
| `caihong-winimg-androidflash-<tag>` | **androidflash.zip**：flash-android.sh + device-tools/ + pc-tools/(adb.exe、fastboot.exe) + manifest + partition-layout.json + layout.env + README |

`<tag>` 默认 `winimg-YYYYMMDD-<git sha7>`（构建输入 `image_tag` 可覆盖）。
device-tools/ = aarch64 静态零依赖件：**sparseflash**（zstd 内联）、**gptwrite**
（GPT 修补器）、**mkfs.fat**、**mkntfs**、**ntfsfix**（ntfs-3g 源交叉静态）、
**mkfs.f2fs**（best-effort，缺失则用设备自带）。两个 zip 均**解压即用**（自包含）。

双刷入共用**同一镜像**（同分段、同 manifest、同 sha256）：
- **方案 A（安卓两阶段，设备 root）** = androidflash.zip + flash-android.sh
- **方案 B（PC 编排，fastboot 写入）** = winflash.zip + flash-windows.ps1

## 1. 严重警告（刷前必读）

1. **授权门（evidence/65 口径）**：本流程改动 GPT——**显式授权 + GPT 备份 +
   回滚方案 + EDL/9008 预备**四者缺一不可。脚本强制：刷前确认、备份存证、
   回滚指令输出。**9008/EDL 救砖手段未就位不要开始。**
2. **userdata 全毁（必须理解）**：刻录 = 收缩 userdata + **重格式 /data**。
   f2fs 文件系统不可在线收缩，收缩 GPT 后原 f2fs 比容器大 = 损坏，因此
   **重格式是刻录的前置条件，不是可选项**——/data 上全部应用/照片/设置销毁。
   脚本有专门确认门（输入 YES）。
3. **GPT 修补风险**：gptwrite 写前强制 CRC 校验 + 备份（头尾各 10MiB，
   `gptwrite --backup`），写后回读验证；任一守卫不过即拒写。写头写尾之间
   中断 = 极端场景，回滚 = `gptwrite --restore`（备份文件先 adb pull 存证）。
4. **型号锁**：仅适配**一加平板 Pro 512GB（SM8650，caihong）**。脚本 preflight
   比对 userdata/esp/windows 三项分区尺寸基线 + 盘尺寸区间，不符即拒。其它
   型号/其它存储容量**禁用**。
5. **root 必需**：GPT 修补、格式化、原始块写全部需要 root。recovery 的 adb
   通常即 root（脚本验证 `id`）；**recovery adb 无 root 时不能完全无 root 使用**
   ——plan B：GPT 修补在已 root 的安卓执行，userdata 重格式走 recovery 菜单
   手动「格式化数据」。fastboot 写入本身不要 root。
6. **补丁与清数据之间禁止启动安卓**：GPT 收缩后原 f2fs 仍占旧区域，此时
   启动安卓挂载 /data = 越界写风险。阶段一内完成修补+格式化（或补丁后直奔
   recovery 菜单清数据）。
7. **重名消歧**：新分区沿用 `windows`/`esp` 名（用户裁定）。旧分区必须先
   rename 为 `windows-legacy`/`esp-legacy`（脚本自动做）——`/dev/block/by-name`
   对重名词条行为未定义，脚本定位分区**一律走 GPT 扫描（gptwrite --info 的
   node= 字段），绝不靠 by-name**。手工分过区的用户：若旧分区未 rename，
   脚本会检测到重名并拒绝（先手动 rename 或确认布局）。
8. **只许写刻录区与收缩 userdata**：严禁碰 boot_a/boot_b（sde13/sde48）、
   vendor_boot、dtbo、uefi_a/b（sde1/sde36）、uefivarstore、vbmeta。**本流程
   不改现有 ESP sda15 的引导文件**（新 ESP 从旧 ESP 复制播种，BCD 重定向走
   过渡启动）。
9. **4Kn 原生卷**：镜像 BPB 声明 4096 字节扇区（0xED/0xC000014F 根因修复，
   证据 #62/#63）。目标盘必须是 4Kn 布局（本机实测 4Kn；gptwrite BLKSSZGET
   自适应，不假设）。
10. **中断 = 废分区**：写入期间勿拔线/勿杀进程/勿断电；电量 >50%，PC 禁休眠，
    adb 线可靠（建议原装数据线）。
11. **首启长且全自动**：首启依次跑 CaiHongLoop 侦察 → caihongkeys 证书安装
    （certutil Root+TrustedPublisher）→ 驱动 sc 注册启动 → compact OS
    （一次性，耗时很长）→ NetFx3 DISM 在线启用。期间不要断电/强制重启，
    屏幕长时间无变化属正常。
12. **触摸无响应属预期**（caihongtouch 故意不灌；触摸线暂停=T0' 运输层未真机验证。注：0x124/QUP1-SE4 未上电为 GENI 路线时代理由，bit-bang 路线不依赖 SE4 上电——2026-12-25 审计勘误），非回归。
13. **无备份无回退（userdata）**：GPT 可回滚，/data 数据不可回滚。刷前自行
    完整备份需要保留的安卓数据。
14. **镜像不含 BCD/引导物料**：引导走 ESP 现有 BCD（含 testsigning/
    nointegritychecks）。新 ESP 由旧 ESP 复制播种，过渡启动后做 BCD 重定向
    （§9）。若 ESP 曾被改动，先恢复 ESP 再刷。

## 2. 分区方案与数学（GB 制）

- 构建时规定（刷机端不可自定义）：**esp = 1 GB（type GUID C12A7328-…），
  windows = total − 1 GB（type GUID EBD0A0A2-…，MS 基本数据）**
- 示例 `windows_total_gb=150` → esp 1 GB + windows 149 GB = 159,987,531,776 B
- 整数 GB ⇒ 字节数是 2^30 倍数 ⇒ 天然 1MiB 对齐且 4Kn 扇区整数倍
- 放置：紧跟收缩后的 userdata 末尾，顺序 `[esp][windows]` 连续
- 唯一自由量 = **userdata 保留量**（荐 300 GB；预算公式见 §7/§8 步骤 2）

型号锁基线（512GB）：userdata ≈ 457.83 GB（491,590,311,936 B，容差 ±1 GB）、
legacy windows（sda17）= 160,694,272,000 B、esp（sda15）= 1 GB、盘逻辑扇区 4096。

分区尺寸发现（自查）：
```
adb shell su -c 'sh /data/local/tmp/winflash/device-tools/gptwrite --info /dev/block/sda'
```
（输出含每项 name/type/起止 LBA/尺寸 GB/节点路径）

## 3. GitHub Actions 用法

### 3.1 构建镜像（build-windows-image，手动 dispatch）

1. 仓库 → Actions → `build-windows-image` → Run workflow。
2. 输入表：

| 输入 | 必填 | 说明 |
|---|---|---|
| `ms_url` | 是 | 微软 ISO 24h 直链（获取法见 §3.3） |
| `ms_sha256` | 否 | ISO sha256（有则校验） |
| `windows_total_gb` | 否 | 分配给 Windows 的总空间 GB，整数，默认 150（= esp 1 + windows 149）；范围 64–200 |
| `image_tag` | 否 | 版本标签覆盖（默认 winimg-<日期>-<sha7>） |
| `skip_oobe` | 否 | 默认 true（unattend 直进桌面） |
| `strict_drivers` | 否 | 默认 false（驱动缺失=警告不停） |
| `zstd_level` | 否 | 分段压缩级，默认 3（-19 压缩 46min→-3 ~1-2min；体积 +~12-25%，下载增量 ~1-3min@11MB/s；2026-12-25 校准） |
| `segment_gib` | 否 | 分段大小，默认 1.8（卡 Release 单 asset 2GB 上限） |

3. 跑完（约 40–60 分钟）→ Artifacts 下载：manifest 件 + 逐分卷件（≤12）+ tools/reports/套件 zip ×2（§6）。

### 3.2 打 Release（release-windows-package，手动 dispatch）

输入 `winimg_run_id`（build-windows-image 的成功 run id）+ 可选 `release_tag`
（留空 = 构建版本号）+ `prerelease`（默认 true）。产物 = 脚本 zip ×2 +
segments + 侧车 + manifest + partition-layout.json + build-manifest.json，
notes 自动生成（分区表/ISO 版本/精简表/驱动/验证门/回滚）。
**本期不做链式触发**（ci.md 政策 1：跨产物依赖一律 gh run download）。

### 3.3 ISO 24h 直链获取（WOA 官方申请站）

直链来源 = **微软官方 WOA 下载页**：https://www.microsoft.com/zh-cn/software-download/windows11arm64
1. 页面选 Windows 11 ARM64 ISO 开始下载（浏览器会起一个软件下载对话框）。
2. **复制下载地址**（右键「复制链接」）——得到形如
   `https://software.download.prss.microsoft.com/…iso?t=<24h token>&…` 的直链。
3. 把完整 URL 粘贴进 `ms_url` 输入。token 24h 过期失效，过期重取即可。
   **直链不入库、不进任何提交、不记记忆**（含 token 的日志注意保密）。
4. 自建 ISO（uupdump.net / arkt-7.github.io/woawin ESD 路线）也可，但必须是
   **wim 基**（CI 明确拒绝 install.esd）。

### 3.4 ISO 自定义

- 精简配置 = 仓库固定 `config/tiny11.json`（fork 即改；46 选项语义取自
  tiny11builder winui-preview 分支）。未知选项 = 跳过+警告；精简失败 = 警告
  不停构建；`EnableNetFx3` = 首启 DISM 在线启用（sxs 已 staging）。
- `ImageIndex`：默认 1（LTSC）；多镜像 ISO 用 `wimlib-imagex info` 看索引。
- `skip_oobe`：构建输入，默认 true（unattend：spec.cmd Administrator 激活 +
  AutoLogon 直进桌面；SetupComplete 不适用于纯 wim apply 镜像）。
- `UpdatePackages`（MSU）v1 不支持。

### 3.5 boot 重打包镜像上传位置（本期登记，不集成）

合体 boot 重打包镜像传 **本仓 Release asset**，命名 `caihong-boot-repacked-<日期>.img`。
本期 release-windows-package 只取 ISO 构建产物（用户裁定）；boot 自动刷入涉
AGENTS.md「不刷 boot」红线，需政策修订 + 评审 + evidence/65 授权门脚本化后
另行实现（蓝图 §8 登记）。

## 4. 下载产物与校验

1. Actions → 目标 run → Artifacts 下载（manifest 件 + 逐分卷件 + tools/reports/zip ×2）；或从 Release（§3.2）直接拿。**逐分卷件下载后按 manifest.json 段序归入同一 `segments\` 目录**再使用（merge.ps1 -SegmentsDir / flash-android.sh 均消费该目录布局）。
2. 核对（建议）：
   - reports 的 `build-manifest.json`：ISO sha256/ImageIndex、分区布局、
     卷字节数、sparse 统计、构建时间、git sha、精简表、驱动状态。
   - segments 的 `manifest.json`：`source_sha256`（合并后总校验）、
     `source_bytes`（= windows 分区字节数）、逐段 sha256。
3. 总量参考：segments ~7-8GB（sparse+zstd-3，9 段×1.8GiB 输入；2026-12-24 首跑 -19 实测 6.17GiB/11 段留档 PROJECT-STATE #103）。

## 5. 方案 A：安卓两阶段刷入（设备 root，免 fastboot）

**准备**：设备已 root（`adb shell su -c id` 输出 uid=0）、USB 调试开启。
zip 解压后整体 push：
```
adb push androidflash\ /data/local/tmp/winflash/
```
（设备端最终：`/data/local/tmp/winflash/{flash-android.sh, layout.env,
partition-layout.json, manifest.json, device-tools\, segments\, pc-tools\}`）

### 阶段一（GPT 刻录 + userdata 重格式）

```
adb shell su -c 'sh /data/local/tmp/winflash/flash-android.sh'
```
（交互式；recovery 内 adb root 运行亦可——主路径。横幅会声明：**阶段一完成
前不要复制镜像进设备**。）

脚本自动完成：
1. **型号锁**（userdata/esp/windows 基线 + 盘区间，不符即拒）
2. **逐个询问分区尺寸**（附推荐值）：
   - userdata 保留量 GB（荐 **300**；安卓 /data 的新尺寸）
   - esp/windows 尺寸**构建固定**（1 GB / total−1 GB），仅展示核算
   - 预算公式：`保留 + esp + windows + 2GB 余量 ≤ 实测 userdata`，过界即拒并显示差额
3. **userdata 必须重格式确认门**（说明 f2fs 不可缩、必须格式化、数据全毁；输入 YES）
4. **GPT 备份**（`gptwrite --backup` 头尾各 10MiB → /data；**立即 adb pull 回 PC 存证**）
5. 旧分区 rename 消歧（windows→windows-legacy, esp→esp-legacy）
6. `gptwrite --apply`：先 dry-run 打印新表 → 确认 → force（写备份表→写主表→回读 CRC 验证）
   - 幂等：已存在尺寸匹配的 windows/esp → 跳过修补（重入/自分区设备）
7. **userdata 重格式**：捆绑静态 mkfs.f2fs 优先；设备自带回退；都失败 → 指引
   recovery 菜单「格式化数据」手动完成（**必须做**）
8. 写 `resume.conf` → 输出阶段二命令

### 阶段二（ESP 播种 + 镜像写入）

阶段一后**重启进安卓**，把镜像拷入设备：
```
adb push winimg-segments-<tag>\ 下的 segments\ /data/local/tmp/winflash/
```
然后：
```
adb shell su -c 'sh /data/local/tmp/winflash/flash-android.sh --resume'
```
脚本自动完成（**全程显示进度% + 速度 MiB/s + ETA**）：
1. 布局复核（userdata = 保留量；windows/esp = 构建尺寸；不符即拒）
2. 分段 sha256 先验（`segments.sha256`）
3. 新 ESP 格式化（mkfs.fat -F 32）+ **旧 ESP 播种**（mount vfat 复制引导文件/BCD）
4. **写入 windows**：默认 sparseflash 流式直写（zstd 解码 + sparse 解析直写块设备，
   不落 ~150GB 中间文件；don't-care 零填）；`MERGE_TO_FILE=1` 环境变量 = 先
   `sparseflash --output-file` 合并分卷到文件（manifest.source_sha256 终验）
   再 `--input-sparse` 写入（需 /data 有 ~150GB 空余，紧张，默认不推荐）
5. ntfsfix -d 卫生 + `sparseflash --info` 尺寸复核 + sync
6. 输出后续指引（§9 过渡启动）与回滚指令

## 6. 方案 B：Windows PC fastboot 刷入（winflash.zip）

**准备**：Windows PC（Win10/11/LTSC，PowerShell 5.1+；套件自带 adb/fastboot/
zstd.exe，无其它依赖）；设备可进 fastboot。zip 解压后在本目录运行：
```
powershell -ExecutionPolicy Bypass -File .\flash-windows.ps1
```
可选参数：`-KeepGb 256`（userdata 保留量，默认 300）、`-SkipGpt`（设备已按
布局分好区，幂等路径）、`-Force`（无人值守，跳过 YES 门）、`-Adb/-Fastboot`
（指定 PC 端 exe，默认用套件 pc-tools\）。

流程（**分区动作全部在 recovery 进行**）：
1. PC 合并分段：调 `merge.ps1`（zstd.exe 流式 + 逐段 sha256 + 总量终验 + 进度%/速度/ETA）
2. 预检：adb 在线 + gptwrite --info 型号锁 + 预算核算（KeepGb 可覆盖）
3. GPT 备份（设备端执行，`adb pull` 回 `.\gpt-backup\` 存证）
4. 重启 recovery：rename 消歧 → apply（dry-run 预览 → 确认 → force）
   - recovery adb 非 root → 明确报错 + plan B 指引（安卓 root 打补丁 + 菜单清数据）
5. userdata 重格式（捆绑 mkfs.f2fs 自动；失败指引 recovery 菜单手动）
6. 新 ESP 格式化 + 旧 ESP 播种（recovery 内 vfat 挂载；失败标记 plan B：
   开机进 root 安卓后补做）
7. 重启 fastboot → `fastboot flash windows merged.sparse.img`（精确尺寸匹配）
8. 复核（gptwrite --info 尺寸 + sparseflash --info）→ 后续指引（§9）

## 7. ESP 引导衔接与过渡启动（两方案共用）

新分区名沿用 windows/esp 但**旧 sda17/sda15 全程保留**（仅 rename），因此
**刷完第一次请先正常启动旧 Windows（windows-legacy）**，然后：
1. 在旧 Windows 内跑 esp-bootstrap 的 **BCD 重定向**（把 BCD 的设备指针从
   旧 windows 分区改指新 windows 分区偏移/签名；esp-bootstrap 扩展接受
   partition-layout.json 的偏移参数——见蓝图 §13 注）。
2. 重启 → 新 Windows 首启（验证门见 §10）。
3. 验证门全过后，可选清理回收旧分区：
   `gptwrite --remove /dev/block/sda windows-legacy --force`（及 esp-legacy）。
   **清理前确认新链路可引导**（旧分区 = 唯一回退引导路径）。

## 8. 首启与验证门

首启序列（全自动，skip_oobe=true 默认；unattend = specialize RunSynchronous +
oobeSystem AutoLogon）：
1. Administrator 激活（spec.cmd）→ OOBE 全隐藏 + ProtectYourPC=3 + 空密码
   AutoLogon×3 直达桌面。
2. CaiHongLoop（ONSTART 计划任务）→ ESP recon 日志。
3. bake.cmd：certutil 安装 caihongkeys 证书（Root + TrustedPublisher）→
   `sc create/config/start` 注册启动 caihongkeys 驱动 →
   `compact.exe /CompactOS:always`（一次性，耗时长）→ NetFx3 DISM 在线启用。

验证门（逐项过）：
- [ ] 固件日志 KEP semester 行（26300 winload）
- [ ] autologon Administrator 直达桌面（无 OOBE）
- [ ] `C:\caihong\keys\bake.log`（certutil/sc/compact/NetFx3 逐项状态）
- [ ] ESP CaiHongLoop recon 日志
- [ ] appx 残留抽查（精简项应已消失；LTSC 对消费者 appx 多为 no-op 属预期）
- [ ] `chkdsk` 卷卫生
- [ ] 触摸无响应属**预期**（§1.12），非回归

## 9. 故障与回滚

| 现象 | 处置 |
|---|---|
| 型号锁拒绝 | 非 512GB 型号/布局已变——本流程仅适配本型号；勿手工绕过 |
| 预算不足（缺口 N GB） | 调大 userdata 保留量，或用更小 windows_total_gb 重构建 |
| 重名 windows/esp 拒绝 | 手工分区设备先 rename 旧分区（`gptwrite --rename … windows-legacy`）或确认布局 |
| recovery adb 非 root | plan B：root 安卓跑 flash-android.sh 阶段一 → recovery 菜单手动清数据 → 阶段二 |
| vfat 挂载失败（ESP 播种） | plan B：开机进 root 安卓补做 mkfs.fat+复制（脚本输出精确命令） |
| GPT 修补后怀疑损坏 | `gptwrite --restore /dev/block/sda <head.bin> <tail.bin> --force` + 重启（备份文件刷前已 adb pull） |
| 合并/校验失败 | 重新下载 artifact（30 天内）；勿手工拼接分段 |
| fastboot 不识别/尺寸不符 | 分区名经 rename 已唯一；确认用新 windows 分区尺寸重构建（windows_total_gb） |
| 刷完无法进 Windows | 旧链路仍在（windows-legacy）：过渡启动进旧 Windows 排查；读固件日志 KEP 行 |
| 需要完全回退 | GPT restore + 旧 Windows 仍可引导（旧分区未动）；**userdata 数据不可回退**（重格式是前置条件） |

## 10. v2 已知边界

- 仅适配 512GB 型号（其它型号先不管，用户裁定）。
- 不支持 install.esd（CI 拒绝）；ISO 必须 wim 基。
- UpdatePackages（MSU）v1 不支持。
- ntfs-3g FUSE 挂载件不打包（静态交叉需 arm64 libfuse.a，Ubuntu 无；主流程
  原始块写不需要挂载 NTFS；设备 /system_ext/bin 有动态 ntfs-3g 应急）。
- mkfs.f2fs 为 best-effort 捆绑件（交叉静态构建受阻时 CI 警告+不打包，脚本
  回退设备自带件或 recovery 菜单清数据）。
- 消费版 Edge/OneDrive 文件级删除按 tiny11builder 同表执行；CBS 孤儿清单
  为已知边界（验证门覆盖）。
- artifact 配额：每跑 ~12GB（5 件），下载后即删（30 天保留期）。
- **legacy sda17 复用路径（v0.1 方案 F/D，part_size 模型）已由 v2 取代**；
  v1 工具（flash_windows.sh、merge.ps1 直用）仍随 tools artifact 发布作
  legacy 参考，不再是指南推荐路径。
