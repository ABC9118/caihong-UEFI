# Stage3 Windows 镜像流水线蓝图（v1 实施修订版）

> 状态：**实施批已落地**（2026-12-24：`scripts/winbuild/` 工具集 + `build-windows-image.yml` +
> `config/tiny11.json` seed），首跑测试中。本版 = 早版蓝图的证据驱动修正版，修正全部有探针/源码/
> 历史判据支撑（§11）。关联：`stage3-install-boot-plan.md`（刷写授权门）、PROJECT-STATE §7
> #62/#63/#66/#67/#85/#90/#91。

## 0. 目标

单次 CI 构建产出「已安装 + 已精简 + 已烘补丁」的裸 NTFS 卷镜像（4Kn BPB），sparse+v1+zstd
分段发布，双轨刷入（F=fastboot / D=安卓直写）共用**同一镜像**，精简配置直接复用
tiny11builder 的 JSON（Tiny11 Builder 生成的配置即插即用）。

## 1. 统一图像规格

- 裸 NTFS 卷：偏移 0 = NTFS 引导扇区，无 MBR
- BPB BytesPerSector=4096（4Kn 卷；512-BPB-on-4Kn = 0xED/0xC000014F 根因，#62/#63）。
  构建守卫：mkntfs 后校验 `BPB[0x0B:0x0C]==0x1000`；成品再验 fsTag
- 卷虚拟大小 = part_size（默认 160,694,272,000 B = sda17 实测 149.7GiB；留空=默认）
- 内容 = install.wim 索引直灌挂载卷 + trim 层（§4）+ bake 层（§6）
- 边界：BCD/引导物料不在本镜像（ESP sda15 现有 BCD 含 testsigning/nointegritychecks；
  刷 sda17 不动 ESP；固件不读 NTFS）

## 2. 输入契约

workflow_dispatch：`ms_url`（必填，env 传递不回显）/ `ms_sha256`（可选）/ `part_size`
（留空=160694272000，接受 GiB 后缀）/ `image_tag` / `skip_oobe`（默认 true）/
`strict_drivers`（默认 false=警告不停）/ `zstd_level`（3）/ `segment_gib`（1.8）。

`config/tiny11.json`（仓库固定路径，fork 即改）字段映射（语义取自 tiny11builder
**winui-preview** 分支 C# 源码逐行）：

- **使用**：ImageIndex（构建期上界校验）/ SelectedOptions（§4 动作表）/ EnableNetFx3
  （守卫 + ISO sources\sxs 首启 staging）/ CompactInstallation（首启 compact）/
  RemoveRedundantData（§4 冗余 9 目标）/ PreferLocalAccount（BypassNRO+autologon）/
  Compression·Flavor（仅 manifest 记录；不重导 WIM）
- **忽略+警告**：SourcePath/WorkspacePath/OutputPath/DismPath/OscdimgPath/KeepWorkingFiles/
  TurboMode/ShrinkBootImage/IsoSizeLimitBytes/Core·ExpertAcknowledged/ExpertActions
- **v1 不支持**：UpdatePackages（MSU 需 DISM/CBS；只接受空数组）
- **硬错误**（仅配置不可读）：SchemaVersion≠1 / JSON 解析失败 / ImageIndex 越界
- **未知选项 = 跳过+警告**（manifest unknown_options + 总结单列）。tiny11builder 原版对
  未知选项硬失败——有意分歧（用户裁定）
- 语义：选项认得、目标在 ISO 里没有（LTSC 无消费者 appx）→ no-op 记日志；消费版 ISO
  同一 JSON 自然多删

## 3. 流水线（ubuntu-24.04 标准 runner；apt 官方源 only；sparseflash 由 ubuntu-24.04-arm 原生子任务编译——amd64 runner multiarch arm64 源 404，首跑实证）

0. **自检段 fail-fast（ISO 下载前）**：py_compile；合成 64MiB 卷
   img2simg→simg2img→verify_sparse round-trip；zstd 帧往返；sparseflash x86 构建+解码写入
   比对；aarch64 静态交叉编译；android-tools img2simg 魔数交叉（可选）；**losetup+mkntfs 4Kn+
   ntfs3 挂载读写原语**（探针教训：mkntfs 拒绝普通文件，必须先 losetup）
1. curl 下载 ISO（--retry；ChinaOnly 直链的 CI 可达性 = 首跑验证点）+ sha256 记录/校验
2. 7z 提取 sources/install.wim + sources/sxs；守卫拒 .esd
3. truncate -s part_size → losetup → `mkntfs -f -s 4096 -c 4096 -L Windows /dev/loopN` →
   BPB 守卫 → mount -t ntfs3（回退 ntfs-3g -o big_writes）
4. `wimlib-imagex apply` 直灌挂载卷（无中间树；wimlib 1.14 apply 无 --threads 选项——run 51562867583 实证 usage 拒绝）
5. trim 层（trim_tiny11.py，sudo）
6. bake 层（bake_layer.py，sudo）
7. umount + losetup -d → BPB/fsTag 守卫
8. img2simg.py（sparse v1；SEEK_HOLE 快路径 + 顺序回退；4KiB 块；孔=DONTCARE/零=FILL/数据=RAW）
9. verify_sparse.py 流式逐块比对（构建侧验证门）
10. split_zstd.py：1.8GiB 分段 × 独立 zstd 帧（默认 zstd -3）+ manifest.json + segments.sha256 侧车
11. artifacts（30d）：`caihong-winimg-segments-<tag>`（manifest.json+侧车）+
    `caihong-winimg-seg-<tag>-part-NNN`（逐分卷件：每 artifact 一个 zst，≤12 静态槽位
    +hashFiles 守卫+段数 fail-fast；槽容量 21.6GiB sparse 内容）/
    `caihong-winimg-tools-<tag>`（sparseflash aarch64 静态+x86 件、flash_windows.sh、merge.ps1、
    CI 下载的官方 zstd.exe v1.6.0 + LICENSE、工具源码、README）/
    `caihong-winimg-reports-<tag>`（build-manifest.json、trim/bake 报告、wim-info）

## 4. tiny11 移植（46 个选项 id 全覆盖；源 = CleanupCatalog/PolicyCatalog/OfflineRegistry/
## OfflineDataCleaner/EdgeRegistration/FilePayloadCatalog/BuildEngine 逐行）

- **App×20**（copilot-app/outlook/teams/xbox/news-weather/office-promos/clipchamp/solitaire/
  phone/feedback/devhome/social/maps/media/utilities/quickassist/paint/camera/terminal/oem）：
  WinSxS 载荷目录前缀删除 + Program Files\WindowsApps / Windows\SystemApps 扫描 +
  AppxAllUserStore 子树前缀清注册。CBS 正规卸载不可离线复刻（已知边界：WinSxS 孤儿清单，
  appx 非安全更新通道；macOS wimlib+libhivex 移植先例）→ 首启验证门覆盖
- **File×2**：edge-files（Edge/EdgeUpdate/EdgeCore/EdgeWebView 双 Program Files 根 +
  System32/SysWOW64 Microsoft-Edge-Webview + 身份校验的 Uninstall 项删除，
  EdgeRegistration.cs 语义）；onedrive-files（双架构 OneDriveSetup.exe + 目录）
- **Capability×2 / Feature×4**：WinSxS token 扫描删载荷 + CBS 孤儿警告
  （language-extras/legacy-capabilities/xps/workfolders/legacy-IE/recall）
- **Policy×12**：PolicyCatalog 逐值移植（ads/privacy/copilot/widgets/search/onedrive/edge/
  oobe/hardware-bypass/reserved-storage/device-encryption + edge），三 hive：
  SOFTWARE、DefaultUser NTUSER.DAT、SYSTEM（{CS} 动态解析 ControlSet00N）
- **冗余数据**（RemoveRedundantData）：OfflineDataCleaner 9 目标（SoftwareDistribution\
  Download、Windows\Temp、Default Temp、CBS CbsPersist_*、DISM .bak、MEMORY.DMP、Minidump、
  WER ReportArchive/Queue）+ pending servicing 守卫。**纠正早版**：非语言包
- **NetFx3**：守卫 + ISO sxs → C:\caihong\netfx3\sxs staging + 首启 DISM 在线启用
- **cleanup**（StartComponentCleanup）：离线 N/A → 警告跳过
- **Native payload×6**（remove-wow64/ime/speech/print-drivers/extra-media）：安全文件夹子集；
  remove-desktop-netfx v1 警告跳过（需精确 Framework/运行时拆分）
- **早版纠正**：新构建器已**无计划任务 XML 删除段**（经典 tiny11maker.ps1 有，WinUI 线已弃）

## 5. skip_oobe（默认 true）

机制 = unattend.xml（#67 闭环的 clean-image 形态）：
`Windows\Panther\unattend.xml`（+ Sysprep\autounattend.xml 备份）——
specialize: Microsoft-Windows-Deployment\RunSynchronous → `C:\caihong\spec.cmd`
（net user Administrator /active:yes）；oobeSystem: Shell-Setup\OOBE 全隐藏 +
ProtectYourPC=3 + AutoLogon(Administrator, 空密码, LogonCount=3) +
FirstLogonCommands → `C:\caihong\bake.cmd`。**早版纠正**：SetupComplete.cmd 只在
Windows Setup 运行时触发，纯 wim-apply 镜像不跑——故用 unattend。
不勾选 = 保留 OOBE（spec.cmd 仍激活 Administrator，bake.cmd 仍随首登录执行）。

## 6. bake 层（bake_layer.py；复现 sda17 事实基线的**经证据修正**链）

- **storufs.sys = INBOX，不打补丁**（纠正早版"三处补丁"：#43 实验 A 换回原件 + #44 无罪
  判决 + §0/§4.3 收尾定案；DMA 一致性根因由固件 IORT + DSDT _CCA/_CRS 修复，不在图像侧）
- **SanPolicy=4**：SYSTEM hive `ControlSet00N\Services\partmgr\Parameters\SanPolicy=4`
  （make-image.ps1/bake-windows-safety.ps1 配方逐字；partmgr 磁盘离线守卫，防 storufs 自动
  online Android LUN 重写 GPT 的 rm9 变砖类；**非** CodeIntegrity）
- **驱动 v1 = caihongkeys 单件**：文件级 staging（sys→System32\drivers；exe/ini/cer→
  C:\caihong\keys）+ 首启 bake.cmd 激活（certutil Root+TrustedPublisher + sc
  create/config/start kernel 需求→system + helper）——#68 实测部署模式；无 INF/CAT
  （legacy control 设备）。**早版纠正**：证书=首启 certutil（非离线 hive 注入：#29 的
  CryptoAPI addcert 工具源已失，且 CI 签名证书为每次构建临时生成，离线烘入不可行）
- **触摸守卫**：caihongtouch 故意不灌入（触摸线挂起：T0' 运输层未真机验证；bit-bang 路线不依赖 QUP1-SE4 上电——0x124/SE4 理由为 GENI 路线时代文本，2026-12-25 审计勘误）
- **控制平面**：C:\caihong\{spec,bake,loop}.cmd + stage3 包（run/recon/gpu/probe）→
  loop.cmd = ESP 引导器回退（mountvol S: /S → S:\caihong\run.cmd；ESP 缺失时从镜像副本
  xcopy 播种）；CaiHongLoop ONSTART 计划任务
- **compact**：首启 `compact.exe /CompactOS:always`（once 守卫 compact.done；CI 不能造
  NTFS compact 文件）
- **NetFx3**：首启 `dism /Online /Enable-Feature /FeatureName:NetFx3 /All /LimitAccess
  /Source:C:\caihong\netfx3\sxs`（staging 由 trim 层完成）
- **记录项**：KEP semester 行（26300 winload）留首启固件日志判读；BCD 不在图像内

## 7. 分段·压缩·下载时间

sparse（孔=0 字节）→ 每段独立 zstd 帧（默认 -3，-T0）→ 1.8GiB 分段 + manifest。
10MB/s 用户下载：sparse only ~13GB≈22min；**sparse+zstd-3 ~7-8GB≈11-13min（推荐；-19 仅再省 ~1GB，但压缩 46min→~2min——2026-12-25 校准：锚点 run 51581546609 split 步 46min@-19，本机 zstd 1.6.0 等级曲线实测 -3 比 -19 快 ~38×，真机数据体积外推 +~20%）**；
-22 边际小（且需 --ultra）。PC 合并 = merge.ps1 + 产物捆绑 zstd.exe（官方 v1.6.0 win64 zip，
BSD-2-Clause，CI 下载不入库二进制）；设备端 = sparseflash 内嵌静态 libzstd 流式解码。

## 8. 双刷入方案（同一镜像；同分段同 manifest 同 sha256，仅写入器不同）

- **方案 F（fastboot）**：PC merge.ps1 合并校验 → `fastboot flash windows merged.sparse.img`。
  part_size 须精确等于目标分区（fastboot 无自适应）
- **方案 D（安卓直写，免 fastboot 模式）**：adb push 分段+侧车+sparseflash+flash_windows.sh →
  设备 root 执行：逐段 sha256 先验 → sparseflash 流式 zstd 解码 + sparse 解析直写
  /dev/block/by-name/windows（不落 13GB 中间文件）→ ntfsfix 卫生
- **sparseflash 自适应**：ioctl BLKGETSIZE64；镜像=分区→直写；<→零填尾（根治脏尾；
  NTFS 结构元数据均非零必然写入，don't-care 仅覆盖空闲簇）；>→拒刷提示传 part_size；
  `--info` = 分区尺寸发现手段
- **part_size**：默认 160,694,272,000 B（sda17 #62）；留空=默认。非本机用户传自己分区尺寸
  （发现命令：`adb shell su -c 'cat /sys/dev/block/$(stat -Lc %t:%T /dev/block/by-name/windows)/size'`
  扇区×512）
- **C（小镜像+设备端 ntfsresize 扩展）v1 延后**：设备实测 2026-12-24 仅 mkntfs/ntfs-3g/
  ntfsfix，无 ntfsresize。**E（改 GPT）禁止**（rm9 变砖红线）

## 9. 构建总结（Actions summary + build-manifest.json）

镜像版本（winimg-日期-sha7，image_tag 可覆盖）+ ISO 文件名/sha256/索引/part_size/卷字节 +
构建日期（UTC+UTC+8）+ 精简项表（applied/failed 警告/skipped no-op + 明细；unknown 单列）+
驱动注入（ok/failed 警告；strict_drivers 后期切停）+ bake 逐项 + sparse 统计 + 段表 sha256 +
刷入指引 + 首启验证门。

## 10. 验证门

- 构建侧：BPB 守卫 ×2（mkntfs 后 + 成品）、fsTag 守卫、verify_sparse 逐块比对、
  自检段 round-trip、sparseflash 解码写入比对
- 真机首启：KEP semester 行（固件日志）、autologon 进桌面、C:\caihong\keys\bake.log、
  ESP CaiHongLoop recon 日志、appx 残留检查、chkdsk
- 存储纪律：只写 sda17；禁碰 sda13/14/16、sde*

## 11. 证据指针

- 4Kn 根因 #62/#63；sda17=149.7GiB（device-adb-20261221 + #62 dd 全量 160,694,272,000B）
- 证书离线注入史 = §7 #29（CryptoAPI 配方；工具源已失 → v1 首启 certutil）
- OOBE 绕过+自登录 #67；caihongkeys 部署模式 #68（putkeys.sh + ca10.cmd + sc create）
- 触摸 0x124 教训 = §7 #68 区 + input-device-analysis.md；storufs 无罪 #43/#44
- **runner 探针**（run 51536186656，2026-12-24）：4vCPU/15GiB/145G 盘(89G 可用)；
  loop-control+loop0 在；ntfs3 可 modprobe；/dev/fuse 在；tmpfs 可挂；wimlib-imagex/
  mkntfs/ntfs-3g/ntfsfix/7z/zstd/losetup 在；**mkntfs 拒绝普通文件**（→losetup 配方）；
  larger runners 公开仓收费（GitHub docs 明文）→ 标准 runner 架构
- tiny11builder 源码 pin：ntdevlabs/tiny11builder 默认分支 **winui-preview**
  （CleanupCatalog.cs 46 选项目录 + PolicyCatalog.cs 注册表配方 + OfflineRegistry.cs
  三 hive 机制 + OfflineDataCleaner.cs 9 目标 + EdgeRegistration.cs 身份校验 +
  BuildEngine.cs 阶段编排；经典 PS maker = tiny11WinUI 分支 tiny11maker.ps1 对照）
- hive 后端：python3-hivex（apt）；regipy 仓已 404 迁移（vendoring 不可行，hivelib.py
  保留接口回退位）
- zstd 官方 win64 二进制：facebook/zstd v1.6.0 release（zstd-v1.6.0-win64.zip）

## 12. 风险与延后

- ChinaOnly SKU 直链的 CI geo 可达性（首跑验证点；本机 HEAD 200/8.7GB）
- CBS 孤儿清单（文件级删 appx/能力的已知代价；验证门覆盖）
- UpdatePackages v1 不支持；C 方案延后（设备无 ntfsresize）
- 消费版 Edge/OneDrive 文件级删除按 maker 同表执行
- 分段产物存储：GitHub artifact 配额（Free 500MB 共享池）——每跑 ~5.5GB，下载后即删
- fastboot 轨尺寸不匹配=明确失败语义（报错/脏尾），D 轨自适应兜底

---

# v2 刻录模型（2026-12-24 用户裁定批，实施落盘见 §17）

> 本部分 = v1 蓝图的**取代性增量**。v1 口径「E（改 GPT）禁止」「不新建 Windows
> 分区」被 2026-12-24 用户明示裁定取代：v2 = 授权 GPT 修补（userdata 收缩刻录
> esp/windows），门控脚本化（显式确认 + 备份存证 + 回滚 + EDL/9008 预备，
> evidence/65 授权门语言）。AGENTS.md §2.4「不新建 Windows 分区」的授权条件
> 由该裁定满足。

## 13. v2 裁定记录（用户拍板，勿翻案）

1. **新分区名沿用 windows/esp**（用户设备已自行按此分好区）；旧 sda17/sda15
   保留，apply 前脚本自动 `--rename` 为 `windows-legacy`/`esp-legacy` 消歧
   （by-name 重名行为未定义；脚本定位分区一律走 gptwrite --info 的 GPT 扫描
   node= 字段，禁靠 by-name）。
2. **单位全程 GB**（1 GB = 2^30 B，与资源管理器一致）；userdata 保留荐 300 GB。
3. **小分区固定**：esp = 1 GB（设备先例 sda15=1GiB），windows = total − 1 GB
   （整数 GB ⇒ 天然 1MiB/4Kn 对齐）。构建输入 `windows_total_gb`（整数，
   64–200，CI 宽松上限；刷机端 live 预算校验）。
4. **阶段一主路径 = recovery adb root 自动**（device-tools 捆绑静态 mkfs.f2fs）；
   plan B = root 安卓打补丁 + recovery 菜单手动清数据（拍板 2 OK）。
   **补丁与清数据之间禁止启动安卓**（f2fs 越界）。
5. **release 本期手动 dispatch**（release-windows-package.yml，gh run download
   取 build-windows-image 产物；ci.md 政策 1 不变，不做链式触发）；
   Release assets = 脚本 zip ×2 + segments（ISO 构建出的 windows 卷镜像）；
   源 ISO 不挂 Release（A 方案）。
6. **存储适配仅 512GB 型号**（型号锁：userdata/esp/windows 三项尺寸基线 + 盘
   区间；其它型号先不管）。
7. **用户已自行为其设备分区、不做测试员**（测试交他人或其 9008 恢复 GPT 表后）。
8. mkntfs/ntfs-3g/ntfsfix 担忧 → 全部进 device-tools（ntfs-3g FUSE 挂载件
   除外：静态交叉需 arm64 libfuse.a 不可得，且主流程无需挂载 NTFS；设备
   /system_ext/bin 实测有动态 ntfs-3g 应急）。

## 14. gptwrite 规格（scripts/winbuild/gptwrite.c）

- `--info <disk>`：盘字节/逻辑扇区（BLKSSZGET 自适应 4Kn/512）/PMBR 0xEE 守卫/
  全项表（name/type/first/last/size_bytes/size_gb/**node**）；node 经
  /sys/class/block/*/partition+start+dev 扫描匹配 GPT 项（sysfs start 恒 512B
  单位），输出 /dev/block/<maj:min> 或 /dev/block/<name>——重名安全。
- `--backup/--restore <disk> <head> <tail>`：头尾各 10MiB（覆盖主表+备份表+
  头+余量；storage-guard 34+33 扇区协议为其子集）。
- `--apply <disk> --shrink <name> <new_end_lba> --add <name> <type> <size>…`
  `[--dry-run|--force]`：收缩一项 + 其后 1MiB 对齐连续追加；守卫 = EFI PART
  签名/头+项 CRC/PMBR 0xEE/重叠（对全部未动项）/usable-range/对齐/空闲槽/
  写后回读 CRC 验证；**备份表+备份头先写、主表后写**（中断安全序）；
  type ∈ esp|msdata（或 GUID 文本）；size 接受 B/MB/GB 后缀。
- `--remove <disk> <name> --force` / `--rename <disk> <old> <new> --force`
  （rename 须在 apply 前调用——此时名字尚唯一）。
- CI：aarch64 交叉静态（保证集）+ x86 fixture 自测（gptwrite_selftest.py：
  造 GPT→info/backup/rename/dry-run 零写入/force+独立 CRC 复算/remove/
  restore 字节级往返/重叠守卫/无 force 拒绝）。

## 15. 双刷入脚本契约

- **flash-android.sh**（设备 root，`#!/system/bin/sh`，无 bashisms）：
  阶段一 = 型号锁 → 重名检测 → 幂等跳过（尺寸匹配已存在）→ 逐个询问
  （userdata 保留荐 300GB；esp/windows 构建固定仅展示）→ 预算核算（live
  userdata 实测）→ **userdata 必须重格式确认门** → GPT 备份（+adb pull 提示）
  → rename 消歧 → apply（dry-run→YES→force）→ resume.conf → mkfs.f2fs
  （捆绑件→设备自带→recovery 菜单手动三级回退）。阶段二（--resume）= 布局复核
  → 段 sha256 → ESP 格式化+旧 ESP 播种（mount vfat；失败 plan B 注记）→
  sparseflash 流式写入（进度%+MiB/s+ETA；MERGE_TO_FILE=1 = --output-file 合并
  +sha256 终验+--input-sparse 写入）→ ntfsfix → 复核 → 过渡启动指引。
- **flash-windows.ps1**（PC 编排，UTF-8 **BOM**——PS5.1 无 BOM 按 GBK 解析会
  吞中文字节后的 `{`/`}`，AST 实证）：merge.ps1 合并 → 预检/型号锁/预算 →
  GPT 备份（adb pull 存证）→ **重启 recovery**：rename+apply（dry-run→YES→
  force；recovery adb 非 root = 明确报错+plan B）→ userdata 重格式（捆绑
  mkfs.f2fs→菜单手动）→ ESP 格式化+播种（vfat 挂载失败 plan B）→ fastboot
  flash windows → 复核。尺寸全部来自 partition-layout.json（构建时规定）。
- **sparseflash 扩展**：`--output-file`（分卷合并到文件）、`--input-sparse`
  （从已解码文件刷写）、进度行加速度/ETA。
- **merge.ps1**：逐段进度（序号/总数/累计%/速率 MB/s/ETA）。

## 16. workflow 改造摘要（build-windows-image.yml）

- 输入：删 `part_size`；增 `windows_total_gb`（默认 150）。
- 新步「Cross-build device tools」：aarch64 交叉静态 gptwrite/mkfs.fat
  （dosfstools）/mkntfs+ntfsfix（ntfs-3g 源，--disable-fuse + stub fuse3.pc
  过 configure 探针；mkntfs/ntfsfix 仅 libntfs-3g 无 FUSE 依赖）；mkfs.f2fs
  best-effort（libuuid 交叉静态不可得则警告+不打包）；toolcheck = ldd 全静态。
  （政策例外注记：amd64 runner 无法 apt 装 aarch64 静态件——run 51542246781
  multiarch 404 实证；源码交叉静态类比 sparseflash 既有例外；deb-src =
  Ubuntu 官方源。）
- 新步「Self-test gptwrite」：x86 编译 + gptwrite_selftest.py fixture 往返。
- 新步「Compute partition layout」：fail-fast（ISO 下载前）→ partition-layout.json
  + layout.env（sh 可 source）+ GITHUB_ENV WINDOWS_BYTES/ESP_BYTES。
- 建卷 truncate 改 WINDOWS_BYTES；validate 步删 part_size 解析。
- 打包：新步 platform-tools 官方下载 + winflash.zip/androidflash.zip（7z；
  README 用 printf 生成——heredoc 在 YAML literal 块内列 1 非法，pyyaml 实证）。
- 产物 3→5；build-manifest.json 增 partition_layout；summary 刷入节改 v2 口径。
- **release-windows-package.yml（新）**：手动 dispatch → gh run download →
  release_notes.py 生成 notes（分区表/ISO 版本/精简表/驱动/验证门/回滚）→
  gh release create（tag 已存在=明确失败不覆盖）。

## 17. 实施落点与待 CI 验证项

- 落盘（本地提交，未推送）：`4487596` 工具链（gptwrite.c/sparseflash.c/
  common.py/gptwrite_selftest.py）→ `920ff97` 刷入脚本（flash-android.sh/
  flash-windows.ps1/merge.ps1 进度/release_notes.py）→ `1231157` CI
  （build-windows-image.yml 改造 + release-windows-package.yml）→ 文档批 `4bbf7e0`。
- 本地已验证：layout 单元测试（150→1+149；63/250/12.5 拒绝）、fixture CRC
  全链独立复算、sh -n、py_compile、PS1 AST（BOM 后 ParseFile OK）、
  pyyaml safe_load ×2、release_notes 假数据端到端。
- **待 CI 验证（首次 dispatch 门）**：①aarch64 交叉静态四件（尤其 ntfs-3g
  --disable-fuse 配方）②gptwrite x86 fixture 自测全绿 ③zip 打包内容完整
  ④release workflow 取产物打 Release ⑤（可选）真机两阶段——用户已裁定不自测。
- 过渡期注记：v1 tools artifact（flash_windows.sh 等）保留作 legacy 参考；
  BCD 重定向 = esp-bootstrap 扩展（接受 partition-layout.json 偏移参数），
  未动 esp-bootstrap 文件（本批零触碰触摸/UEFI 内容，git status 实证）。
