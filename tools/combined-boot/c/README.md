# combine_caihong_boot.c — 合体 BOOT 组装/校验器（C 移植版）

> `tools/combined-boot/combine_caihong_boot.py` 的 C 移植版，**同算法同守卫**
> （逐函数对照移植）。请求页写者=**v1 默认**（与选择器 v11 读者 + 主仓 Python
> packer 三方自洽；`--protocol chsb2` 产 CHSB2 v2 对照/前瞻件）。
> 一份源码两用：CI 原生编译跑合体+黄金回归对账 Python 版；安卓 App 经
> aarch64-linux-android 静态交叉编译，经 Release 资产分发，App 内 su 执行
> （现场读 boot_b 节点→组装→写回 boot_b 节点，零中间文件落地）。

## 与 Python 版的关系

| 项 | 口径 |
|---|---|
| 布局/四模式/守卫/自检链 | 逐函数同口径（verify/append/uefi/request） |
| 请求页 | **v1 默认写者**：16B 记录=magic 'CHSB'/target@4/~target@8/seq u32(掩码)@12，余页零（=选择器 v11 仲裁 r[1]/r[2] 读者自洽）；`--protocol chsb2`=CHSB2 v2 对照/前瞻件（64B 记录 magic/ver=2/size=64/target@12/seq u64@16/generation[16]=FD sha256 前 16 字节@24/crc32（[40,44) 归零整记录）@40/reserved 零@44——#138 staged packer 同口径，待选择器读者升级 + #138 packer apply 后切默认） |
| seq 口径 | 默认与主仓 Python packer 对齐（time()）；`--seq` 显式覆盖（CI/黄金回归双轨确定性=显式 --seq） |
| 输入压缩 | **只受 raw .img**（xz/gz 解压在 CI 前置步 `xz -dc` 完成，既有 workflow 不变；App 读节点即 raw） |
| 块设备节点 | **增强**：`--stock`/`--out` 支持节点（`S_ISBLK` 判定）。**节点输入默认跳过 sha 基线钉死（现读现修口径；显式 `--expect-sha256` 则校验）**；节点输出强制 `--force` |
| FD 尺寸守卫 | **有意收紧**：无条件校验 `FD_SIZE`（Python 版 append 模式不校验=布局假设缺口；本版一律拒） |
| 指令编码 | 同纪律：只用真机验证过的 B/BR 编码；内存寻址逻辑（请求页仲裁/PMIC 键窗）在 selector.bin/固件侧，本程序不手写 |

## 与选择器 v11 的接口对账（批 #147 新增）

| 项 | 选择器 v11 读者（bootselect.c） | 本件 v1 默认写者 |
|---|---|---|
| magic | r[0] == 'CHSB'（0x43485342） | wr32le(page+0, REQ_MAGIC) |
| target | r[1] ∈ {0=Android, 1=UEFI} | wr32le(page+4, target) |
| inv | r[2] == target^0xFFFFFFFF | wr32le(page+8, target^0xFFFFFFFF) |
| seq | 不消费（写者侧防回退元数据） | wr32le(page+12, seq&0x7FFFFFFF) |

chsb2 记录的 ver@4/size@8/target@12 **不被选择器 v11 消费**（读者读 r[1]=ver=2 ⇒ 恒判无效退回 Android 安全基线）⇒ chsb2 仅作对照/前瞻件，待选择器读者升级（读 target@12 + ver/size/crc 校验）后切默认。

## 用法

```
combine_caihong_boot <mode> --stock <file|node> --fd <file> [--shim <file>]
    [--selector <file>] [--default android|uefi] [--seq N]
    [--protocol chsb2|chsb1] --out <file|node> [--expect-sha256 <sha|->]
    [--json-out <file>] [--force]
```

- `mode`：`verify`（M0 只读自检，不产出）/ `append`（M1 回归基线）/ `uefi`（M1b 恒 UEFI）/ `request`（M2 选择器）
- `--protocol`：默认 `chsb1`（v1 记录，三方自洽）；`chsb2`=CHSB2 v2 对照/前瞻件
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
（输出镜像逐字节 `cmp`+json 字段对账，默认口径=主仓 Python v1 packer vs C chsb1）+verify 模式+守卫负测试 7 例。
Windows 宿主用 `gen_combined_ctool.py`（等价门，自包含可移植）。

## 许可

BSD-2-Clause-Patent（同仓库根 LICENSE）。内含 SHA-256（FIPS 180-4）与
CRC32-IEEE（多项式 0xEDB88320，公共领域算法实现，随 C 件入库声明）。
