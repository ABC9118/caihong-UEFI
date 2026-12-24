# scripts/winbuild — Windows 镜像流水线工具集

蓝图：`docs/stage3-image-pipeline-blueprint.md`。CI 入口：
`.github/workflows/build-windows-image.yml`（手动 dispatch）。

## 产物规格（刷入 sda17 的最终形态）

裸 NTFS 卷图像（偏移 0 = NTFS 引导扇区，无 MBR），BPB BytesPerSector=4096
（4Kn 卷；512-BPB-on-4Kn = 历史 0xED/0xC000014F 根因，#62/#63 闭环），
卷虚拟大小 = 目标分区大小（默认 160,694,272,000 B = sda17 实测 149.7GiB）。
内容 = install.wim 索引 apply + tiny11 JSON 精简层 + 项目 bake 层
（storufs 保持 inbox；SanPolicy=4 partmgr 守卫；caihongkeys 首启激活；
skip_oobe = unattend 直进桌面；首启 compact）。

## 工具清单

| 文件 | 语言 | 用途 |
|---|---|---|
| `common.py` | python3 | 常量/守卫（4Kn BPB 守卫、sparse v1 头、尺寸解析） |
| `trim_tiny11.py` | python3 | tiny11 JSON 驱动精简层（appx/文件/能力/特性/策略/冗余数据；未知选项跳过+警告；失败不阻断） |
| `bake_layer.py` | python3 | 项目 bake 层（SanPolicy=4、驱动 staging、unattend/首启命令、控制平面、触摸守卫） |
| `hivelib.py` | python3 | 离线 hive 编辑抽象（主后端 python3-hivex/apt；回退 vendored regipy） |
| `img2simg.py` | python3 | raw → sparse v1（SEEK_HOLE 快路径；孔=DONTCARE、零=FILL、数据=RAW；4KiB 块） |
| `simg2img.py` | python3 | sparse → raw（解码器/round-trip 基准） |
| `verify_sparse.py` | python3 | 流式 sparse↔raw 逐块比对（CI 验证门） |
| `split_zstd.py` | python3 | sparse → 1.5GiB 分段，每段独立 zstd 帧 + manifest.json |
| `sparseflash.c` | C | 设备端刷写器（zstd 静态链接；BLKGETSIZE64 自适应；零填尾；--info 发现分区尺寸）。CI 交叉编译 aarch64 静态 + x86 自测 |
| `flash_windows.sh` | sh (Android root) | 方案 D 设备端编排：sha256 先验 → sparseflash 直写 /dev/block/by-name/windows → ntfsfix 卫生 |
| `merge.ps1` | PowerShell | 方案 F PC 端：分段 zstd 流式解压拼接 + sha256 校验（依赖同产物捆绑的 zstd.exe） |

## 依赖与政策

- CI（Ubuntu 官方源 only）：ntfs-3g、wimtools、p7zip-full、zstd、libzstd-dev、
  python3-hivex、gcc-aarch64-linux-gnu、libzstd-dev:arm64、android-tools
  （img2simg 仅一次交叉验证，非依赖）
- zstd.exe（Windows 端合并）：CI 从 facebook/zstd v1.6.0 官方 release 下载
  （BSD-2-Clause），随 tools 产物发布，不入库二进制
- hive 编辑：python3-hivex（apt）为主；regipy 为回退（vendored 时启用）

## 本地单测（主机 python3）

    py -3 -m py_compile scripts/winbuild/*.py
    py -3 scripts/winbuild/img2simg.py <合成raw> out.sparse   # SEEK_HOLE 回退路径
    py -3 scripts/winbuild/simg2img.py out.sparse dec.raw
    py -3 scripts/winbuild/verify_sparse.py <合成raw> out.sparse

CI 自检段（fail-fast，在 ISO 下载前）覆盖：全工具 py_compile、合成卷
round-trip、zstd 帧往返、sparseflash x86 解码写入比对、aarch64 静态交叉编译、
android-tools img2simg 魔数交叉验证、losetup+mkntfs 4Kn+ntfs3 挂载读写原语。

## 双刷入方案（同一镜像）

- 方案 F（fastboot，PC）：下载分段 → `merge.ps1`（捆绑 zstd.exe）→
  `fastboot flash windows merged.sparse.img`。要求 part_size = 分区精确值。
- 方案 D（安卓直写，免 fastboot 模式）：`adb push` 分段+manifest+sparseflash+
  `flash_windows.sh` → 设备 root 执行。sparseflash 自适应：镜像=分区→直写；
  <分区→零填尾（根治脏尾）；>分区→拒刷。`--info` 发现分区真实尺寸。

## 已知边界（v1 接受）

- appx/能力/特性的 CBS 正规卸载不可离线复刻 → 文件级删除 + hive 清理；
  WinSxS 孤儿清单保留（非安全更新通道；macOS wimlib+libhivex 移植先例）
- `cleanup` 选项（DISM StartComponentCleanup）离线不可做 → 警告跳过
- `UpdatePackages`（MSU 集成需 DISM/CBS）v1 不支持
- 触摸驱动 caihongtouch 故意不灌入（0x124 SE4 未上电守卫）
