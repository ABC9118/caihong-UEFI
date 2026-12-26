# scripts/winbuild — Windows 镜像流水线工具集

蓝图：`docs/stage3-image-pipeline-blueprint.md`（v1 + **v2 刻录模型 §13–§17**）。
CI 入口：`.github/workflows/build-windows-image.yml`（手动 dispatch）；
Release 编排：`.github/workflows/release-windows-package.yml`（手动 dispatch）。

## 产物规格（v2 刻录模型）

裸 NTFS 卷图像（偏移 0 = NTFS 引导扇区，无 MBR），BPB BytesPerSector=4096
（4Kn 卷；512-BPB-on-4Kn = 历史 0xED/0xC000014F 根因闭环，#62/#63）。
构建输入 `windows_total_gb`（整数 GB，1 GB = 2^30 B；默认 150）=
**esp 1 GB + windows 分区 total−1 GB**（小分区尺寸构建时定死，刷机端不可
自定义）。卷从 userdata（sda14）收缩刻录的新分区承载（gptwrite 修补 GPT；
旧 sda17/sda15 保留并 rename 为 *-legacy 消歧）。
内容 = install.wim 索引 apply + tiny11 JSON 精简层 + 项目 bake 层
（storufs 保持 inbox；SanPolicy=4 partmgr 守卫；caihongkeys 首启激活；
skip_oobe = unattend 直进桌面；首启 compact）。

## 工具清单

| 文件 | 语言 | 用途 |
|---|---|---|
| `common.py` | python3 | 常量/守卫（4Kn BPB 守卫、sparse v1 头、尺寸解析、**v2 layout 数学 build_partition_layout/parse_gb_int/gb_str、型号基线常量**） |
| `trim_tiny11.py` | python3 | tiny11 JSON 驱动精简层（46 选项；未知跳过+警告；失败不阻断） |
| `bake_layer.py` | python3 | bake 层（SanPolicy=4、驱动 staging、unattend/首启命令、控制平面、触摸守卫） |
| `hivelib.py` | python3 | 离机 hive 编辑抽象（主后端 python3-hivex/apt；回退 vendored regipy） |
| `img2simg.py` | python3 | raw → sparse v1（SEEK_HOLE 快路径 pread；孔=DONTCARE、零=FILL、数据=RAW；4KiB 块；u16 块数 cap 65535） |
| `simg2img.py` | python3 | sparse → raw（解码器/round-trip 基准） |
| `verify_sparse.py` | python3 | 流式 sparse↔raw 逐块比对（CI 验证门） |
| `split_zstd.py` | python3 | sparse → 1.8GiB 分段（默认 zstd -3），每段独立 zstd 帧 + manifest.json |
| `sparseflash.c` | C | 设备端刷写器（zstd 静态链接；BLKGETSIZE64 自适应；零填尾；--info；**v2：--output-file 分卷合并到文件、--input-sparse 从已解码文件刷写、进度速度/ETA**） |
| `gptwrite.c` | C | **v2 新**：GPT 修补器（--info 含 sysfs 节点解析/--backup/--restore 头尾 10MiB/--apply shrink+add 守卫全/--remove/--rename；位置无关 pread/pwrite；CI aarch64 交叉静态 + x86 fixture 自测） |
| `gptwrite_selftest.py` | python3 | **v2 新**：CI x86 fixture 往返（造 GPT→info/backup/rename/dry-run 零写入/force+独立 CRC 复算/remove/restore 字节级/重叠守卫）+ layout 单元测试 |
| `flash_windows.sh` | sh (Android root) | **legacy v1** 方案 D 单段直写（sda17 复用模型；随 tools artifact 保留作参考，不再是指南推荐路径） |
| `flash-android.sh` | sh (Android root) | **v2 新**：安卓侧两阶段（阶段一 GPT 刻录+userdata 重格式/阶段二 ESP 播种+流式写入；型号锁/逐个询问/确认门/三级回退） |
| `flash-windows.ps1` | PowerShell | **v2 新**：PC 编排 fastboot 路径（合并→预检/型号锁→GPT 备份→recovery 分区→userdata 重格式+ESP 播种→fastboot 写入→复核；UTF-8 BOM） |
| `merge.ps1` | PowerShell | PC 端合并校验（zstd 流式 + 逐段 sha256 + 总量终验；**v2 逐段进度%/速率/ETA**） |
| `release_notes.py` | python3 | **v2 新**：release-windows-package 调用，build-manifest+layout+segments manifest → Release notes md |

## 依赖与政策

- CI（Ubuntu 官方源 only；deb-src 亦官方源）：ntfs-3g、wimtools、p7zip-full、
  zstd、libzstd-dev、python3-hivex、gcc-aarch64-linux-gnu、make/autoconf/
  automake/libtool/pkg-config/dpkg-dev、libfuse3-dev
- 设备端静态件（aarch64 交叉静态，amd64 runner 无法 apt 装 arm64 静态件——
  run 51542246781 multiarch 404 实证，类比 sparseflash 例外）：gptwrite/
  mkfs.fat（dosfstools）/mkntfs+ntfsfix（ntfs-3g 源，--disable-fuse）保证集；
  mkfs.f2fs best-effort（失败回退设备自带）；ntfs-3g FUSE 挂载件不打包
  （arm64 libfuse.a 不可得；主流程原始块写无需挂载 NTFS）
- zstd.exe（PC 合并）：CI 从 facebook/zstd v1.6.0 官方 release 下载
- platform-tools（adb/fastboot）：CI 从 dl.google.com 官方下载
- hive 编辑：python3-hivex（apt）为主；regipy 为回退（vendored 时启用）

## 本地单测（主机 python3）

    py -3 -m py_compile scripts/winbuild/*.py
    py -3 scripts/winbuild/img2simg.py <合成raw> out.sparse
    py -3 scripts/winbuild/simg2img.py out.sparse dec.raw
    py -3 scripts/winbuild/verify_sparse.py <合成raw> out.sparse
    py -3 scripts/winbuild/gptwrite_selftest.py <gptwrite-x86>   # CI 内编译后跑

CI 自检段（fail-fast，ISO 下载前）覆盖：全工具 py_compile、合成卷 round-trip、
zstd 帧往返、sparseflash x86 解码写入比对、aarch64 静态交叉编译、
android-tools img2simg 魔数交叉（可选）、losetup+mkntfs 4Kn+ntfs3 挂载读写
原语、**gptwrite x86 fixture 往返 + layout 单元**。

## v2 双刷入（同一镜像；尺寸构建时规定）

- 方案 A（安卓两阶段，androidflash.zip）：`adb push` 整套 → 设备 root
  `flash-android.sh`（阶段一：询问+GPT 刻录+userdata 重格式）→ 开机 push 镜像
  → `flash-android.sh --resume`（阶段二：ESP 播种+sparseflash 流式写入）。
- 方案 B（PC fastboot，winflash.zip）：`flash-windows.ps1` 编排（合并→预检→
  GPT 备份→recovery 分区→写入→复核）。
- 合并分卷到文件：`sparseflash --output-file`（安卓脚本 MERGE_TO_FILE=1；
  PC 侧 merge.ps1）；从文件刷写：`sparseflash --input-sparse`。
- 详见 `docs/windows-install-guide.md`（v0.2）。

## 已知边界（v2 继承 v1）

- 仅适配 512GB 型号（型号锁三项基线比对）
- appx/能力/特性的 CBS 正规卸载不可离线复刻 → 文件级删除 + hive 清理；
  WinSxS 孤儿清单保留
- `cleanup` 选项离线不可做 → 警告跳过；`UpdatePackages`（MSU）不支持
- 触摸驱动 caihongtouch 已烘入（2026-12-26 裁定：文件级灌入 `C:\caihong\touch\` + 首启 bake.cmd bcdedit 硬化/certutil/pnputil 激活；PnP 绑 `ACPI\NVT36532`，T0' 探针随绑定运行）
- **新鲜镜像首启 = 标准路径**（windeploy configure 构建 SAM 等账户库）；**禁止对未首启新鲜卷套 R6 跳 specialize 姿势**（跳 windeploy = SAM 空模板 → 首启 0xc00002e3 STATUS_SAM_INIT_FAILURE；R6 跳跃仅适用 SAM 已构建的救援卷——2026-12-26 实证，STATE #137）
- CBS 孤儿清单为已知边界（验证门覆盖）
