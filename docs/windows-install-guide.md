# caihong Windows 镜像安装指南（本地草案 v0.1 — 2026-12-24，未推送）

> **状态：本地草案，按用户要求先本地做、未推送、未入索引评审。** 事实源 =
> `docs/stage3-image-pipeline-blueprint.md`（本指南是其「面向刷机器的人」的操作版）。
> 关联：`stage3-install-boot-plan.md`（刷写授权门）、PROJECT-STATE §7 #90/#91/#96。

## 0. 这是什么

CI（`build-windows-image` workflow）单次构建产出「已安装 + 已精简 + 已烘补丁」的
**裸 NTFS 4Kn 卷镜像**——即设备 `windows` 分区（sda17，149.7GiB）的完整替代品：
偏移 0 = NTFS 引导扇区（无 MBR），BPB BytesPerSector=4096（4Kn 原生卷）。

发布形态：**Android sparse v1** + 每段独立 zstd 帧（默认 -19），1.5GiB 分段，
配 `manifest.json`（段序/尺寸/sha256/源总量）与 `segments.sha256` 侧车。

一次构建产出 3 个 artifact（GitHub Actions，保留 30 天）：

| artifact | 内容 |
|---|---|
| `caihong-winimg-segments-<tag>` | `segments/windows-img-part-*.zst` + `manifest.json` + `segments/segments.sha256` |
| `caihong-winimg-tools-<tag>` | `sparseflash`（aarch64 静态，zstd 内联）、`flash_windows.sh`、`merge.ps1`、`zstd.exe`（官方 win64 v1.6.0）+ LICENSE、工具源码 |
| `caihong-winimg-reports-<tag>` | `build-manifest.json`、trim/bake 报告、`wim-info.txt`、sparse 统计 |

`<tag>` 默认 `winimg-YYYYMMDD-<git sha7>`（构建输入 `image_tag` 可覆盖）。
双轨刷入共用**同一镜像**（同分段、同 manifest、同 sha256），仅写入器不同：

- **方案 F** = fastboot（PC 端合并校验后刷）
- **方案 D** = 安卓直写（设备 root，adb 推送后设备端流式刷写，免 fastboot 模式）

## 1. 严重警告（刷前必读）

1. **整区覆盖**：刷写完全覆盖 `windows` 分区（sda17，约 149.7GiB）。其上现有
   Windows 及全部数据**不可逆销毁**。ESP（sda15）不动——BCD/引导文件在 ESP，
   继续指向 sda17。
2. **只许写 sda17**：严禁碰 sda13/sda14/sda16 与 sde*（boot_a/boot_b、uefi_a/b、
   uefivarstore 等）。**改 GPT = 禁止**（rm9 变砖红线；方案 E 已永久否决）。
3. **尺寸必须匹配**：镜像虚拟尺寸默认 = 160,694,272,000 B（sda17 实测值）。
   - 方案 F：fastboot **不自适应**——part_size 与目标分区不符 = 明确失败或脏尾。
   - 方案 D：sparseflash 自适应（BLKGETSIZE64）——镜像 < 分区 → 零填尾
     （顺带抹掉旧 Windows 尾部残留，含旧备份引导扇区，设计行为）；
     镜像 > 分区 → **拒刷**并提示重构建。
4. **4Kn 原生卷**：镜像 BPB 声明 4096 字节扇区（0xED/0xC000014F 根因修复，
   证据 #62/#63）。目标分区必须是 4Kn 物理布局（本机 sda17 实测 4Kn）。
   切勿把该镜像刷到 512B 模拟扇区分区。
5. **变砖防护已烘入，但操作风险自负**：镜像内已烘 SanPolicy=4
   （`partmgr\Parameters\SanPolicy=4` 磁盘离线守卫，防 storufs 自动 online
   Android LUN 重写 GPT 的 rm9 类变砖）。刷错分区、传输中断仍无药可救。
6. **中断 = 废分区**：直写/fastboot 传输中断 → 分区半空 → 无法启动。
   电量 >50%，PC 禁休眠，adb 线可靠（方案 D 建议原装数据线）。
7. **首启长且全自动**：首启依次跑 CaiHongLoop 侦察 → caihongkeys 证书安装
   （certutil Root+TrustedPublisher）→ 驱动 sc 注册启动 → compact OS
   （`compact.exe /CompactOS:always`，一次性，**耗时很长**）→ NetFx3 DISM 在线启用。
   期间**不要断电、不要强制重启**，屏幕可能长时间无变化属正常。
8. **无备份无回退**：刷前若需保留现有 Windows，自行完整备份 sda17
   （`dd`/zstd 或既有备份流程）。本流水线不提供回退镜像。
9. **仅适用本设备**：一加平板 Pro（SM8650，代号 caihong）现有 GPT 分区布局。
   其它设备分区名/尺寸不同，**禁用**。
10. **镜像不含 BCD/引导物料**：引导仍走 ESP 现有 BCD（含 testsigning/
    nointegritychecks）。若 ESP 曾被改动，先恢复 ESP 再刷。

## 2. 分区说明（现状——本流程不改分区表）

GPT 已存在；本流程**不新建分区、不改 GPT、不动 ESP**（方案 E 改 GPT 已禁止）。

关键分区（2026-12-24 adb 活体取证，info 仓 evidence/82）：

| 分区 | 角色 | 本流程关系 |
|---|---|---|
| sda15 | ESP（`\EFI\BOOT\BOOTAA64.EFI`、BCD、CaiHongLoop 日志） | 不动 |
| sda17 | windows（149.7GiB = 160,694,272,000 B） | **刷写目标** |
| sde13/sde48 | boot_a/boot_b（安卓侧引导） | 禁碰 |
| sde1/sde36 | uefi_a/uefi_b | 禁碰 |
| sde78 | uefivarstore | 禁碰 |

分区尺寸发现（方案 D 自适应依据 / 刷前自查）：

```
adb shell su -c 'cat /sys/dev/block/$(stat -Lc %t:%T /dev/block/by-name/windows)/size'
# 输出为 512B 扇区数；×512 = 字节数
```

或设备端直接：`sparseflash --info /dev/block/by-name/windows`

若你的 sda17 尺寸 ≠ 默认 160,694,272,000 B：用 `part_size` 输入重构建
（workflow_dispatch，接受 GiB 后缀），或走方案 D 让 sparseflash 自适应零填尾。

## 3. 下载产物

1. GitHub Actions → 目标 `build-windows-image` run → **Artifacts**，下载全部 3 个
   artifact（保留期 30 天；总量 ~5.5GB，sparse+zstd-19，10MB/s 下载约 10 分钟）。
2. 核对（建议）：
   - reports artifact 的 `build-manifest.json`：ISO sha256、ImageIndex、part_size、
     卷字节数、sparse 统计、构建 UTC/CST 时间、git sha。
   - segments artifact 的 `manifest.json`：`source_sha256`（合并后总校验）、
     `source_bytes`（虚拟尺寸）、`segment_count`、逐段 sha256。

## 4. 方案 F：fastboot 刷入（PC 端）

**准备**：Windows PC（Win10/11/LTSC 均可，merge.ps1 纯 .NET + 捆绑 zstd.exe，
无其它依赖）；设备已进入 fastboot 模式；设备驱动/解锁状态按既有 fastboot 流程
（本指南不覆盖解锁与进入 fastboot 的前置）。

**PC 端目录布局**（把两个 artifact 解压到同一目录）：

```
.\merge.ps1
.\zstd.exe                 ← tools artifact 根（注意：不在 tools\ 子目录！）
.\sparseflash  .\flash_windows.sh  .\*.py  .\sparseflash.c  .\zstd-LICENSE
.\manifest.json            ← segments artifact 根
.\segments\windows-img-part-001.zst … segments.sha256
```

**步骤**：

1. 合并 + 校验：
   ```powershell
   .\merge.ps1 -ZstdExe .\zstd.exe
   # 或把 zstd.exe 移入 .\tools\ 后直接 .\merge.ps1
   ```
   过程：逐段 sha256 先验 → zstd -d 流式追加 → 合并完成后总 sha256 对
   `manifest.source_sha256` 终验；任一不符即报错并删除输出文件。
   可选参数：`-SegmentsDir` / `-Manifest` / `-OutFile` / `-ZstdExe`。
2. 刷入：
   ```
   fastboot flash windows merged.sparse.img
   ```
   **注意**：fastboot 不自适应尺寸——镜像虚拟尺寸必须 = 目标分区尺寸
   （默认构建即按 sda17 实测 160,694,272,000 B 产出；分区尺寸不同须用对应
   `part_size` 重构建）。
3. 重启：`fastboot reboot`。首启见 §6。

## 5. 方案 D：安卓直写（免 fastboot，设备 root）

**准备**：设备已 root（`adb shell su -c id` 可用）、USB 调试开启、adb 可用。

**步骤**：

1. PC 推送（布局同 `flash_windows.sh` 头部约定）：
   ```
   adb shell mkdir -p /data/local/tmp/winflash
   adb push sparseflash   /data/local/tmp/winflash/
   adb push flash_windows.sh /data/local/tmp/winflash/
   adb push manifest.json /data/local/tmp/winflash/segments/   （可选，随段同目录）
   adb push segments      /data/local/tmp/winflash/
   ```
   最终设备端：`/data/local/tmp/winflash/{flash_windows.sh, sparseflash,
   segments/{windows-img-part-*.zst, segments.sha256, manifest.json}}`。
2. 确认目标存在：
   ```
   adb shell su -c 'ls -l /dev/block/by-name/windows'
   ```
3. 执行（交互式，会要求输入 `YES` 确认）：
   ```
   adb shell su -c 'sh /data/local/tmp/winflash/flash_windows.sh'
   ```
   无人值守/脚本化：
   ```
   adb shell su -c 'FORCE=1 sh /data/local/tmp/winflash/flash_windows.sh'
   ```
   目标设备可覆盖（默认即 windows）：
   `sh flash_windows.sh /dev/block/by-name/windows`
4. 脚本自动完成（`set -eu`，任一步失败即停）：
   - preflight：目标存在 + `sparseflash --info` 分区尺寸；
   - 逐段校验：`(cd segments && sha256sum -c segments.sha256)`；
   - 刷写：`sparseflash --zero-fill --progress 20000 /dev/block/by-name/windows segments/windows-img-part-*.zst`
     ——流式 zstd 解码 + sparse 解析**直写块设备，不落 ~13GB 中间文件**；
     don't-care 区间零填（默认开），镜像小于分区时零填尾部；
   - 卫生：`ntfsfix -d` 清脏位（设备无 ntfsfix 则跳过，非致命）；
   - `sync` 后输出目标 `--info` 复核。
5. 完成后重启进 Windows。首启见 §6。

**警告**：直写期间勿拔线/勿杀进程；零填尾会抹掉旧 Windows 尾部残留（含旧备份
引导扇区）——这是设计行为，不是故障。

## 6. 首启与验证门

首启序列（全自动，skip_oobe=true 默认；unattend 机制 = specialize
RunSynchronous + oobeSystem AutoLogon，SetupComplete 不适用于纯 wim apply 镜像）：

1. Administrator 激活（spec.cmd：`net user Administrator /active:yes`）→
   OOBE 全隐藏 + ProtectYourPC=3 + 空密码 AutoLogon×3 直达桌面。
2. CaiHongLoop（ONSTART 计划任务）→ ESP recon 日志
   （loop.cmd：`mountvol S: /S` → `S:\caihong\run.cmd`；ESP 缺失时从镜像副本
   xcopy 播种）。
3. bake.cmd：certutil 安装 caihongkeys 证书（Root + TrustedPublisher）→
   `sc create/config/start` 注册启动 caihongkeys 驱动（Kernel→System）→
   `compact.exe /CompactOS:always`（一次性，compact.done 守卫）→
   NetFx3：`dism /Online /Enable-Feature /FeatureName:NetFx3 /All /LimitAccess
   /Source:C:\caihong\netfx3\sxs`（sxs 已 staging 在镜像内）。

**验证门**（蓝图 §10，逐项过）：

- [ ] 固件日志 KEP semester 行（26300 winload）
- [ ] autologon Administrator 直达桌面（无 OOBE）
- [ ] `C:\caihong\keys\bake.log`（certutil/sc/compact/NetFx3 逐项状态）
- [ ] ESP CaiHongLoop recon 日志
- [ ] appx 残留抽查（精简项应已消失；LTSC 对消费者 appx 多为 no-op 属预期）
- [ ] `chkdsk` 卷卫生
- [ ] 触摸无响应属**预期**（caihongtouch 故意不灌，0x124 SEA 教训；QUP1-SE4
      未上电），非回归

## 7. 故障与回滚

| 现象 | 处置 |
|---|---|
| 刷完无法进 Windows | 确认 ESP/BCD 完好（刷写不动 ESP）；读固件日志 KEP 行；安卓侧经合体 boot_b 请求页/选择器切回安卓 |
| 合并/校验失败 | 重新下载 artifact（30 天内）；勿手工拼接分段 |
| sparseflash 拒刷「image larger than target」 | part_size 传错；按设备实测尺寸重构建（见 §2 发现命令） |
| NTFS 脏位 | 方案 D 已执行 ntfsfix -d；方案 F 由 Windows 首启 chkdsk 处理 |
| 首启卡在 compact | compact 一次性耗时长属正常；勿断电 |
| 需要回退 | **唯一可靠回退 = 刷前对 sda17 的完整备份**（dd 镜像 + zstd）。无备份则无法回退 |

## 8. v1 已知边界

- 不支持 `install.esd`（CI 明确拒绝）；ISO 必须 wim 基。
- `UpdatePackages`（MSU）v1 不支持（需 DISM/CBS，离线不可复刻）。
- 方案 C（小镜像 + 设备端 ntfsresize 扩展）延后——设备实测无 ntfsresize
  （2026-12-24 adb 取证：仅 mkntfs/ntfs-3g/ntfsfix）。
- 消费版 Edge/OneDrive 文件级删除按 tiny11builder（winui-preview 分支）同表执行。
- artifact 配额：GitHub 公开仓 artifact 每跑 ~5.5GB，下载后即删（30 天保留期）。
- 精简语义：文件级删除 + 注册表清理；CBS 孤儿清单为已知边界（验证门覆盖）。
