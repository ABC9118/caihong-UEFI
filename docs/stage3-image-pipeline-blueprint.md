# Stage3 Windows 镜像流水线蓝图（v1 设计定案）

> 状态：设计定稿，待实施批。2026-12-24 定案。
> 用户裁定记录：tiny11 JSON 直识别（仓库固定路径 `config/tiny11.json`）/ 未知选项跳过+警告不硬错误 / 双刷入方案 F+D / part_size 留空即默认 / 精简失败=警告不停构建 / 驱动注入失败现=警告不停（`strict_drivers` 后期切停）。
> 关联：`stage3-install-boot-plan.md`（旧安装指南与刷写授权门）、`MASTER-PLAN-2026-12-21.md` §1.2/A3、PROJECT-STATE §7 #62/#63/#66/#67/#85。

## 0. 目标

单次 CI 构建产出「已安装 + 已精简 + 已烘补丁」的裸 NTFS 卷镜像（4Kn BPB），sparse 分段 + zstd 压缩发布，双轨刷入（PC fastboot / 安卓直写），精简配置直接复用 tiny11builder 的 JSON（任何人用 Tiny11 Builder 生成的配置即插即用）。

## 1. 统一图像规格

- 裸 NTFS 卷：偏移 0 = NTFS 引导扇区，**无 MBR**（make-image VHD 教训）
- BPB BytesPerSector=4096（4Kn 卷）。512-BPB-on-4Kn = 当年 0xED / 0xC000014F 根因（#62 静态体检 + #63 真机 format 闭环）。构建守卫：mkntfs 后校验 `BPB[0x0B:0x0C]==0x1000`
- 卷虚拟大小 = `part_size`（默认 160,694,272,000 B = sda17 实测 149.7GiB；留空=默认）
- 内容 = LTSC install.wim（索引由 JSON `ImageIndex` 指定）apply + tiny11 移植层（§4）+ 项目 bake 层（§6）
- 边界：BCD/引导物料**不在**本镜像内（ESP 侧现有 BCD 已含 testsigning/nointegritychecks，由 esp-bootstrap 环管理；固件不读 NTFS）

## 2. 输入契约

### 2.1 workflow_dispatch

| 输入 | 语义 |
|---|---|
| `ms_url` | 微软 24h 下载直链（必填） |
| `ms_sha256` | 可选校验 |
| `part_size` | 目标分区字节数；**留空=默认 160694272000**；接受 GiB 后缀 |
| `image_tag` | 版本号覆盖（默认 `winimg-<YYYYMMDD>-<git_sha7>`） |
| `strict_drivers` | 驱动注入失败策略；默认 false=警告不停构建（后期切 true=停止构建） |

### 2.2 config/tiny11.json（仓库固定路径，fork 即改）

字段映射：

- **使用**：`ImageIndex`（构建时校验上界）/ `SelectedOptions`（→§4 动作表）/ `EnableNetFx3`（do-not-trim 守卫）/ `CompactInstallation`（→首启 compact）/ `RemoveRedundantData`（语言资源清理）/ `PreferLocalAccount`（→autologon 烘入）/ `Compression`·`Flavor`（仅 manifest 记录）
- **忽略+警告**（Windows 本地路径 / WinUI 门控 / ISO 层概念，CI 无意义）：`SourcePath`/`WorkspacePath`/`OutputPath`/`DismPath`/`OscdimgPath`/`KeepWorkingFiles`/`TurboMode`/`ShrinkBootImage`/`IsoSizeLimitBytes`/`CoreAcknowledged`/`ExpertAcknowledged`/`ExpertActions`
- **v1 不支持**：`UpdatePackages`（MSU 集成需 DISM/CBS，Linux 不可复刻；只接受空数组）
- **校验硬错误**（构建前失败，仅限配置不可读）：`SchemaVersion≠1` / JSON 解析失败 / `ImageIndex` 越界
- **未知选项名 = 跳过+警告**（translation manifest `unknown_options` 区 + 构建总结单列一行），不中断构建

语义保证：选项认得、目标在 ISO 里没有（如 LTSC 无消费者 appx）→ no-op 记日志跳过；消费版 ISO 同一 JSON 自然多删。

## 3. 流水线步骤（Ubuntu runner）

1. 下载 ISO + sha256 校验
2. 提取 install.wim（7z；守卫：**拒 .esd**——wimlib 不支持）
3. `wimlib-imagex apply <ImageIndex>`
4. tiny11 移植层（按 JSON 选项；目标不存在=no-op 记日志）
5. 项目 bake 层（§6）
6. `mkntfs -s 4096` 建卷（part_size）→ BPB 守卫
7. loop 挂载 + rsync 灌入
8. 手写 img2simg（sparse v1；chunk 对齐 0x1000；~40 行，可单测 round-trip；android-tools 仅一次交叉验证，不进依赖树）
9. 分段 1.5GiB + 每段独立 zstd 帧（level 输入默认 19，-T0）+ manifest.json（总长/段 sha256/顺序/构建元信息）
10. artifacts：分段 + manifest + build-manifest.json + PC 合并脚本 + **安卓刷入脚本** + sparseflash 二进制

## 4. tiny11 选项移植表

机制四类（源自 tiny11builder maker 脚本逐行取证）：① appx 前缀匹配卸载 = 文件级删 WinSxS 载荷 + hive 清 AppxAllUserStore/AppModel 注册；② 策略 hive（ContentDeliveryManager/CloudContent/DeviceEncryption）；③ 计划任务 XML 删除（CEIP/AppCompat）；④ NetFx3 守卫。先例：macOS 移植版（wimlib + libhivex 非 Windows 主机复刻同语义）证明 Linux CI 路线成立。

| 选项组 | 成员 | 离线卷图像实现 | LTSC 2026 有效性 |
|---|---|---|---|
| appx 卸载（16） | copilot-app/copilot/teams/xbox/news-weather/clipchamp/solitaire/phone/feedback/devhome/social/maps/quickassist/paint/widgets/search | 文件级删载荷 + hive 清注册 | 多数 no-op（LTSC 天然缺席），容错；消费版有效 |
| 组件/预装 | onedrive/onedrive-files/oem/legacy | 文件删 + hive/策略 | LTSC 部分有效 |
| 策略开关 | ads/privacy/device-encryption/office-promos | hive 策略 | **LTSC 真收益** |
| OOBE/硬件绕过 | oobe/hardware-bypass | 语义绑定 Setup 阶段（autounattend/LabConfig），卷图像架构 N/A | 由 §5 skip_oobe 替代 |
| 守卫/行为 | EnableNetFx3/CompactInstallation/RemoveRedundantData/PreferLocalAccount | do-not-trim 守卫 / 首启 compact / 语言资源清理 / autologon 烘入 | 有效 |
| ISO/WIM 层 | Compression/Flavor/UpdatePackages/Core*/Turbo/ShrinkBootImage/IsoSizeLimit | 不重导 WIM（直接 apply）；UpdatePackages v1 不支持 | 仅 manifest 记录 |

已知边界：DISM/CBS 正规卸载不可离线复刻 → 文件级+hive；代价=WinSxS 孤儿清单（appx 非安全更新通道，影响小），由验证门覆盖。

## 5. skip_oobe（默认勾选）

#67 已闭环烘入法：`unattend.xml`→`C:\Windows\Panther\`（oobeSystem 全隐藏 + ProtectYourPC=3）+ 离线启用内置 Administrator + autologon（SAM/SYSTEM hive 编辑）+ FirstLogonCommands→CaiHongLoop（触摸证书 certutil、pnputil 收尾、recon 日志）。不勾选=保留正常 OOBE。

## 6. 项目 bake 层（复现 sda17 事实基线补丁链）

- storufs.sys 三处补丁（文件级；配方见 info 仓 evidence）+ 测试证书签名
- 离线 hive 编辑（regipy vendored，MIT，零 CI 网络依赖）：测试证书 Root+TrustedPublisher（#66 CertOpenStore(CERT_STORE_PROV_REG) 配方）、SanPolicy=4、tiny11 策略开关
- 已知驱动集文件级 DriverStore + hive 注册（通用 inf 注册留 PE 首启 pnputil）
- SetupComplete/CaiHongLoop 烘入
- 触摸驱动首启禁载守卫（caihongtouch 0x124 SE4 未上电教训）
- compact：首启 `compact.exe /CompactOS:always`（CI 无法造 NTFS compact 文件；Windows 自带，确定性）
- KEP semester 校验行（26300 winload）留首启固件日志判读

## 7. 分段·压缩·下载时间

约束：用户下载 ~10MB/s；CI 无人值守可堆压缩。数据流：40GiB 卷 → 真实数据 ~13GB → sparse（空块=don't-care 零字节）→ compact 后 ~9-10GB → zstd。

| 方案 | CI 成本 | 需下载 | @10MB/s |
|---|---|---|---|
| raw 40GiB | ~0 | 40GB | ~68min |
| sparse only | ~2min | ~13GB | ~22min |
| **sparse + zstd-19 分段（推荐）** | +8-15min | **~5-6GB** | **~9-11min** |
| sparse + zstd-22 | +30-45min | ~4.5-5.5GB | ~8-9min（边际小） |

每段独立 zstd 帧（随机访问、失败重传粒度=段）；段 1.5GiB；PC 合并=仓库捆绑 zstd.exe（BSD-2-Clause）流式解压拼接；每段 sha256 先验后拼。

## 8. 双刷入方案（同一镜像）

**两方案共用同一份构建产物**（同分段、同 manifest、同 sha256）；差异只在写入器。

### 方案 F — fastboot（PC）

merge.ps1 合并解压 → merged.sparse.img → `fastboot flash windows`。要求 `part_size`=目标分区精确值（fastboot 无自适应：镜像>分区报错；<分区留脏尾）。

### 方案 D — 安卓直写（设备端，免 fastboot 模式切换）

- 交付：`sparseflash`（静态 aarch64 C，zstd 静态链接）+ `flash_windows.sh`（设备端 root 脚本）+ manifest + 分段
- 流程：adb push → `flash_windows.sh`：逐段 sha256 先验 → `sparseflash --manifest` 流式 zstd 解码 + sparse 解析**直写 `/dev/block/by-name/windows`**（不落 ~13GB 中间文件）→ 可选 `ntfsfix -d` 卫生 → 报告
- sparseflash 自适应：ioctl BLKGETSIZE64 查分区真实尺寸；镜像=分区→正常写；<→写后零填尾（`--no-zero-fill` 可关）；>→拒绝并提示传 part_size；`--info` 打印分区尺寸（发现手段）

### part_size 与尺寸语义

默认 160,694,272,000 B（sda17 实测 149.7GiB，recon #62）；留空=默认。非本设备用户：传自己分区尺寸精确构建（F 必需，D 推荐）。D 的零填尾兜底镜像<分区（FS 死区可接受，v1）。

### 延后与禁止

- **C 方案（小镜像+设备端 ntfsresize 扩展）v1 延后**：设备实测（2026-12-24）`/system_ext/bin` 与 `/system/bin` 仅 mkntfs/ntfs-3g/ntfsfix，无 ntfsresize；日后 CI 静态交叉编译补入
- **E（改 GPT 分区表适配镜像）禁止**：存储防变砖红线（rm9 六 LUN GPT 被重写变砖前科）

## 9. 构建总结（Actions summary + build-manifest.json 双份）

- 镜像版本：`winimg-<YYYYMMDD>-<git_sha7>`（image_tag 可覆盖）+ ISO 文件名/sha256/ImageIndex/part_size/卷字节数
- 构建日期：UTC + UTC+8
- 精简项表：每选项 applied / failed(警告) / skipped(no-op) + 明细（删文件数、写 hive 键数、原因）；`unknown_options` 单列
- 驱动注入：每驱动 ok / failed(警告继续；`strict_drivers` 控制)
- bake 层逐项状态（storufs×3+签名 / 证书 / SanPolicy / SetupComplete / 触摸守卫 / compact 烘入）
- 图像统计：sparse 虚拟大小 / 真实数据 / 压缩比；段表 sha256
- 刷入指引 + 首启验证门

## 10. 验证门

- 构建侧：BPB 守卫；manifest sha256；img2simg round-trip 单测；android-tools img2simg 一次交叉验证
- 真机首启：KEP semester 行（固件日志）、autologon 进桌面、recon 日志、appx 残留检查、chkdsk
- 存储纪律：只写 sda17；禁碰 sda13/14/16、sde*

## 11. 证据指针

- 4Kn 根因闭环：#62（静态体检）+ #63（真机 format）；PROJECT-STATE §7
- sda17=149.7GiB/160,694,272,000B：`docs/device-adb-20261221/README.md` + #62 dd 全量备份
- 证书离线注入：#66；OOBE 绕过+自登录：#67
- storufs 三处补丁配方：info 仓 evidence（构建链同 commit pin）
- 设备端 ntfs 工具实测：2026-12-24 adb shell（mkntfs/ntfs-3g/ntfsfix；无 ntfsresize）
- tiny11 语义来源：ntdevlabs/tiny11builder maker 脚本（appx 前缀表/reg load/计划任务/ResetBase 四类机制）+ macOS 移植先例

## 12. 风险与延后

- CBS 孤儿清单（文件级删 appx 的已知代价；验证门覆盖）
- UpdatePackages v1 不支持（需 DISM/CBS）
- C 方案延后（设备无 ntfsresize）
- 消费版 ISO 的 Edge/OneDrive 文件级删除按 tiny11 maker 同表执行
- fastboot 轨尺寸不匹配=明确失败语义（报错/脏尾），D 轨自适应兜底
