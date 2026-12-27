#!/bin/sh
# 合体 C 件黄金回归（C 版 vs 主仓 Python packer，默认口径双跑 + 负测试）。
# 用法: sh run_golden.sh <repo_root> <c_binary>
#   repo_root = caihong-UEFI 检出根（主仓 combine_caihong_boot.py = CHSB2 默认
#               口径（#138 GUI 融合批 apply 后）；请求页默认=选择器 v7-FUSED
#               协议感知读者同口径的 v2 64B 记录）
#   c_binary  = 已编译的 combine-caihong-boot（原生 x86_64，默认 --protocol chsb2）
# 对账口径：两端均不传 --protocol（各自默认=同口径 CHSB2 v2 记录）；显式 --seq $SEQ
#           保证双轨确定性（C 默认 seq=time() 与 Python 同口径，显式值消除时钟差）。
# 环境：bash（CI ubuntu-24.04 / Git Bash）。Windows 宿主用
#       gen_combined_ctool.py（等价门，自包含可移植）。
# NET-C3 返工：fixture/双跑产物/负测试临时件全部落系统 temp（mktemp -d + trap），
#             不在仓内写目录。
# 批 #147 更新：默认口径对齐选择器 v11 读者（v1/chsb1 三字段）；chsb2 对照件能力
#             由 gen P3 组（对 #138 staged packer 显式 chsb2）在 apply 前门背书。
# 批 #150 融合连锁：默认口径 chsb1→chsb2（packer 补丁 03 + 选择器 v7-FUSED 读者
#             + C 件默认翻转同批原子到位，过渡窗口为零）；v1 对照件能力由
#             gen P3b（显式 --protocol chsb1 vs 主仓 py apply 前 v1 默认）背书。
set -e
REPO="$1"
C="$2"
HERE="$(cd "$(dirname "$0")" && pwd)"
PY="$REPO/tools/combined-boot/combine_caihong_boot.py"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT INT TERM
FIX="$TMP/fixture"
SEQ=12345

python3 -B "$HERE/fixture_gen.py" "$FIX"

for m in append uefi request; do
    case "$m" in
        request) EXTRA="--selector $FIX/selector.bin --default android" ;;
        *)       EXTRA="" ;;
    esac
    python3 -B "$PY" $m --stock "$FIX/stock.img" --fd "$FIX/fd.bin" \
        --shim "$FIX/shim.bin" $EXTRA --seq $SEQ \
        --expect-sha256 "" --out "$TMP/py-$m.img" --json-out "$TMP/py-$m.json"
    "$C" $m --stock "$FIX/stock.img" --fd "$FIX/fd.bin" \
        --shim "$FIX/shim.bin" $EXTRA --seq $SEQ \
        --expect-sha256 "" --out "$TMP/c-$m.img" --json-out "$TMP/c-$m.json"
    cmp "$TMP/py-$m.img" "$TMP/c-$m.img"
    python3 -B "$HERE/json_cmp.py" "$TMP/py-$m.json" "$TMP/c-$m.json"
done

# verify 双跑（json=stock.report() 口径）
python3 -B "$PY" verify --stock "$FIX/stock.img" --fd "$FIX/fd.bin" \
    --expect-sha256 "" --json-out "$TMP/py-verify.json"
"$C" verify --stock "$FIX/stock.img" --fd "$FIX/fd.bin" \
    --expect-sha256 "" --json-out "$TMP/c-verify.json"
python3 -B "$HERE/json_cmp.py" "$TMP/py-verify.json" "$TMP/c-verify.json"

# 守卫负测试 7 例
python3 -B "$HERE/negative_tests.py" "$C" "$FIX"

echo "GOLDEN_PASS"
