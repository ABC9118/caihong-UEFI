# combine_caihong_boot.c — 合体 BOOT 组装/校验器（C 移植版）

> `tools/combined-boot/combine_caihong_boot.py` 的 C 移植版，**同算法同守卫**
> （逐函数对照移植）。请求页写者=**CHSB2 默认**（融合批 #150：与选择器
> v7-FUSED 协议感知读者 + 主仓 Python packer（#138 GUI 批 apply）+ bootswitch/
> SetDefault 全链路同口径原子切换；`--protocol chsb1` 产 v1 对照件）。
> 一份源码两用：CI 原生编译跑合体+黄金回归对账 Python 版；安卓 App 经
> aarch64-linux-android 静态交叉编译，经 Release 资产分发，App 内 su 执行
> （现场读 boot_b 节点→组装→写回 boot_b 节点，零中间文件落地）。

## 与 Python 版的关系

| 项 | 口径 |
|---|---|
| 布局/四模式/守卫/自检链 | 逐函数同口径（verify/append/uefi/request） |
| 请求页 | **CHSB2 v2 默认写者**：64B 记录=magic 'CHSB'/ver=2@4/size=64@8/target@12/seq u64@16/generation[16]=FD sha256 前 16 字节@24/crc32（[40,44) 归零整记录）@40/reserved 零@44（=选择器 v7-FUSED 读者 chv_chsb2 仲裁字段逐一对齐）；`--protocol chsb1`=v1 对照件（16B 三字段 magic/target@4/~target@8/seq u32(掩码)@12，v1 兼容读者映射接受） |
| seq 口径 | 默认与主仓 Python packer 对齐（time()）；`--seq` 显式覆盖（CI/黄金回归双轨确定性=显式 --seq） |
| 输入压缩 | **只受 raw .img**（xz/gz 解压在 CI 前置步 `xz -dc` 完成，既有 workflow 不变；App 读节点即 raw） |
| 块设备节点 | **增强**：`--stock`/`--out` 支持节点（`S_ISBLK` 判定）。**节点输入默认跳过 sha 基线钉死（现读现修口径；显式 `--expect-sha256` 则校验）**；节点输出强制 `--force` |
| FD 尺寸守卫 | **有意收紧**：无条件校验 `FD_SIZE`（Python 版 append 模式不校验=布局假设缺口；本版一律拒） |
| 指令编码 | 同纪律：只用真机验证过的 B/BR 编码；内存寻址逻辑（请求页仲裁/PMIC 键窗）在 selector.bin/固件侧，本程序不手写 |

## 与选择器 v7-FUSED 的接口对账（批 #150 融合连锁更新；#147 版 v11 三字段对账表由 #150 取代）

| 项 | 选择器 v7-FUSED 读者（chv_chsb2.c） | 本件 chsb2 默认写者 |
|---|---|---|
| magic | Rd32(p+0) == 'CHSB' | wr32le(rec+0, REQ_MAGIC) |
| ver | Rd32(p+4) == 2（v2 仲裁入口） | wr32le(rec+4, REQ_VER2) |
| size | Rd32(p+8) == 64 | wr32le(rec+8, REQ_REC_SIZE) |
| target | Rd32(p+12) ∈ {0,1} | wr32le(rec+12, target) |
| seq u64 | Rd64(p+16)（seq=0 仅允许 target=0，防回退） | wr64le(rec+16, seq) |
| generation | p[24..40)（v1 兼容映射=全零未绑定） | memcpy(rec+24, generation, 16) |
| crc32 | [40,44) 归零整记录 IEEE CRC32 | wr32le(rec+40, crc32_ieee(rec, 64)) |
| reserved | p[44..64) 必须全零 | rec memset 零初始化 |

v1 对照件（`--protocol chsb1`）三字段 magic/target@4/~target@8/seq@12 仍被
读者 ValidV1 兼容映射接受（v1 页语义保留）。gen P1.5b 双对账（读者字段 ↔
写者偏移）断言背书。

## 用法

```
combine_caihong_boot <mode> --stock <file|node> --fd <file> [--shim <file>]
    [--selector <file>] [--default android|uefi] [--seq N]
    [--protocol chsb2|chsb1] --out <file|node> [--expect-sha256 <sha|->]
    [--json-out <file>] [--force]
```

- `mode`：`verify`（M0 只读自检，不产出）/ `append`（M1 回归基线）/ `uefi`（M1b 恒 UEFI）/ `request`（M2 选择器）
- `--protocol`：默认 `chsb2`（CHSB2 v2 记录，与选择器 v7-FUSED 读者 + Python packer 三方自洽）；`chsb1`=v1 对照件
- `--expect-sha256`：空串或 `-`=跳过；**节点输入未显式给=默认跳过**（现读现修口径）；文件输入未显式给=钉死 EXPECTED_SHA（CI 口径）
- `--out` 为节点时必须 `--force`（写 boot 分区=最高风险类操作）
- `--seq` 缺省=time()（与主仓 Python packer 默认对齐；双轨确定性由显式 --seq 保证）

## 构建

```sh
make                                            # 原生（CI 黄金回归）
make CC=aarch64-linux-android24-clang STATIC=1 OUT=combine-caihong-boot-aarch64 TARGET_ARCH=aarch64   # App 静态件
```

`guard` 探针=编译空函数+`readelf -h` Machine 断言（`TARGET_ARCH=aarch64` 交叉口径启用；原生口径不断言；readelf 不在=宿主语法门口径 SKIP 记录）。

## 黄金回归

`tests/run_golden.sh <repo_root> <c_binary>`（bash 环境）：fixture 四模式双跑对账
（输出镜像逐字节 `cmp`+json 字段对账，默认口径=chsb2 双端同口径）+verify 模式+守卫负测试 7 例。
Windows 宿主用 `gen_combined_ctool.py`（等价门，自包含可移植）。

## 许可

BSD-2-Clause-Patent（同仓库根 LICENSE）。内含 SHA-256（FIPS 180-4）与
CRC32-IEEE（多项式 0xEDB88320，公共领域算法实现，随 C 件入库声明）。
