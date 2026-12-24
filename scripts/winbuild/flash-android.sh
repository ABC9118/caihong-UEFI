#!/system/bin/sh
#
# flash-android.sh — caihong Windows v2 刻录模型刷入（安卓侧，root 运行）。
#
# 模型（docs/stage3-image-pipeline-blueprint.md v2）：从 userdata(sda14) 刻录
# 新 esp/windows 分区（构建时定死：esp=1GB，windows=total−1GB，整数 GB），
# 旧 sda17 windows / sda15 esp 保留并 rename 为 *-legacy（by-name 消歧），
# 验证门过后可选 --remove 回收。
#
# 两阶段（用户裁定流程）：
#   阶段一（本脚本，默认）：GPT 修补 + userdata 重格式。告知用户【先不要复
#     制镜像】。主路径 = recovery 内 adb root（gptwrite/mkfs.f2fs 捆绑静态件）；
#     plan B = 安卓 root 打补丁 + recovery 菜单手动清数据。补丁与清数据之间
#     禁止启动安卓（f2fs 越界损坏）。
#   阶段二（--resume）：开机后把脚本+镜像复制进设备，再跑阶段二。格式化新
#     ESP + 旧 ESP 播种 + sparseflash 流式写入 windows（进度%+速度+ETA）。
#
# 用法：
#   sh flash-android.sh              # 阶段一（交互式，逐个询问尺寸）
#   sh flash-android.sh 1            # 同上
#   sh flash-android.sh --resume     # 阶段二（非交互）
#   sh flash-android.sh 2            # 同上
#   FORCE=1 sh flash-android.sh ...  # 无人值守（跳过 YES 确认，仍先做全部校验）
#   DISK=/dev/block/sda sh flash-android.sh ...   # 盘节点覆盖（默认 /dev/block/sda）
#
# 目录约定（androidflash.zip 解压布局，adb push 到 /data/local/tmp/winflash/）：
#   flash-android.sh  layout.env  partition-layout.json  manifest.json
#   device-tools/{gptwrite,sparseflash,mkfs.fat,mkntfs,ntfsfix,mkfs.f2fs(可选)}
#   segments/{windows-img-part-*.zst, segments.sha256}
#
# 安全红线：只写新刻录的 esp/windows 与收缩 userdata；不碰 boot/vendor_boot/
# dtbo/uefi/uefivarstore/vbmeta；不动旧 sda17/sda15（仅 rename）；改 GPT 前
# 强制备份（gptwrite --backup，头尾各 10MiB）并提示 adb pull 存证。

set -eu

DIR="$(cd "$(dirname "$0")" && pwd)"
TOOLS="$DIR/device-tools"
SEG="$DIR/segments"
GB=1073741824
DISK="${DISK:-/dev/block/sda}"
FORCE="${FORCE:-0}"
PHASE="${1:-1}"

# 512GB 型号锁基线（DEVICE-BASELINE §7.2 / evidence/22；容差 ±1GB 覆盖固件微调）
MODEL_NAME="OnePlus Pad Pro 512GB (SM8650, caihong)"
UD_BASE=491590311936        # userdata sda14 基线字节（120,017,166 x 4096）
TOL=1073741824              # ±1 GB
DISK_MIN=480000000000
DISK_MAX=560000000000

GPTWRITE="$TOOLS/gptwrite"
SPARSEFLASH="$TOOLS/sparseflash"
MKFAT="$TOOLS/mkfs.fat"
NTFSFIX="$TOOLS/ntfsfix"
MKF2FS="$TOOLS/mkfs.f2fs"

banner() {
  echo "=============================================================="
  echo " $*"
  echo "=============================================================="
}

die() { echo "FATAL: $*"; exit 1; }

ask() { # ask <prompt> <default> → stdout
  printf "%s [%s]: " "$1" "$2"
  read ans || ans=""
  [ -z "$ans" ] && ans="$2"
  printf "%s\n" "$ans"
}

confirm() { # confirm <question> ; 返回 0=YES
  if [ "$FORCE" = "1" ]; then echo "$* (FORCE=1, auto-YES)"; return 0; fi
  printf "%s 输入 YES 继续，其他任意键中止: " "$*"
  read ans || ans=""
  [ "$ans" = "YES" ]
}

# ---- gptwrite --info 输出解析 -------------------------------------------
INFO=""
parse_info() {
  [ -n "$INFO" ] || INFO="$("$GPTWRITE" --info "$DISK")"
}
entry_field() { # entry_field <name> <field>  (name=windows 不匹配 windows-legacy)
  parse_info
  echo "$INFO" | sed -n "s/^entry:.*name=$1 .*${2}=\([^ ]*\).*/\1/p" | head -1
}
disk_field() {
  parse_info
  echo "$INFO" | sed -n "s/^disk=.*${1}=\([^ ]*\).*/\1/p" | head -1
}
name_count() { # name_count <name> — 重名检测（by-name 歧义防护）
  parse_info
  echo "$INFO" | grep -c "name=$1 " || true
}

# ---- 型号锁 ---------------------------------------------------------------
model_lock() { # $1 = 期望 userdata 字节数（空 = 基线 ±1GB 口径，阶段一用；
               #                  阶段二传阶段一约定的收缩后尺寸，精确匹配）
  parse_info
  sector=$(disk_field sector_bytes)
  diskb=$(disk_field disk_bytes)
  ud=$(entry_field userdata size_bytes)
  [ -n "$diskb" ] || die "无法读取盘尺寸（$DISK 存在吗？root 权限够吗？）"
  [ "$diskb" -gt "$DISK_MIN" ] && [ "$diskb" -lt "$DISK_MAX" ] ||
    die "型号锁失败：disk_bytes=$diskb 不在 512GB 型号区间（本脚本仅适配 $MODEL_NAME）"
  [ -n "$ud" ] || die "型号锁失败：找不到 userdata 分区项"
  if [ -n "${1:-}" ]; then
    [ "$ud" = "$1" ] || die "布局复核失败：userdata=$ud ≠ 阶段一约定 $1（KEEP_GB 可能被改过）"
  else
    ud_lo=$((UD_BASE - TOL)); ud_hi=$((UD_BASE + TOL))
    [ "$ud" -ge "$ud_lo" ] && [ "$ud" -le "$ud_hi" ] ||
      die "型号锁失败：userdata=$ud 字节 ≠ 基线 $UD_BASE ±1GB（疑似其它型号/布局）"
  fi
  echo "型号锁 OK：$MODEL_NAME（disk=$diskb B, sector=$sector, userdata=$ud B）"
  [ "$sector" = "4096" ] || echo "注意：逻辑扇区=$sector（基线 4Kn；gptwrite 自适应，不影响）"
}

# ---- 布局（CI 生成的 layout.env：KEY=VAL，供 sh source） ------------------
[ -f "$DIR/layout.env" ] || die "缺少 layout.env（应随 androidflash.zip 提供）"
. "$DIR/layout.env"
: "${TOTAL_GB:?layout.env 缺 TOTAL_GB}" "${ESP_GB:?}" "${WINDOWS_GB:?}"
: "${ESP_BYTES:?}" "${WINDOWS_BYTES:?}" "${UD_BASE:?}"

case "$PHASE" in
  1|"") phase=1 ;;
  2|--resume) phase=2 ;;
  *) die "用法: sh flash-android.sh [1|--resume|2]  （环境变量 DISK/FORCE 可选）" ;;
esac

for t in "$GPTWRITE" "$SPARSEFLASH"; do
  [ -x "$t" ] || die "缺少可执行件 $t（device-tools 不完整？）"
done
[ "$(id -u)" = "0" ] || die "需要 root（adb shell su -c 'sh ...'）"

if [ "$phase" = "1" ]; then
  banner "阶段一（两阶段 1/2）：GPT 刻录（caihong Windows v2 carve 模型）"
  echo "本阶段在 recovery（adb root）或 root 安卓中运行。"
  echo "【本阶段完成前，不要把镜像复制进设备 —— 镜像在阶段二才需要】"
  echo ""
  echo "!! 授权门（evidence/65 口径）：显式授权 + GPT 备份 + 回滚方案 + EDL/9008 预备 !!"
  echo "!! 本流程会：收缩 userdata（原有数据全部销毁，f2fs 不可缩，必须重格式）"
  echo "!!          新增 esp/windows 分区；旧 sda17/sda15 保留并 rename 消歧"
  echo "!! 变砖防护：gptwrite 写前强制 --backup（头尾各 10MiB）；回滚 = --restore"
  echo "!! 预备：EDL/9008 救砖手段就绪前不要开始；电量 >50%"
  echo ""

  model_lock

  # 重名检测（防御：用户手工分过区且未 rename 旧分区）
  nw=$(name_count windows); ne=$(name_count esp)
  [ "$nw" -le 1 ] || die "检测到 $nw 个同名 windows 分区 —— by-name 歧义未定义。请先把旧分区 rename（gptwrite --rename $DISK windows windows-legacy --force）或用 SkipGpt 路径"
  [ "$ne" -le 1 ] || die "检测到 $ne 个同名 esp 分区 —— 同上处理"

  # 幂等：已按 layout 分好 → 跳过修补（用户自分区设备/重入）
  SKIP=0
  win=$(entry_field windows size_bytes)
  esp=$(entry_field esp size_bytes)
  if [ -n "$win" ] && [ "$win" = "$WINDOWS_BYTES" ] && [ -n "$esp" ] && [ "$esp" = "$ESP_BYTES" ]; then
    echo "检测到现有 windows/esp 尺寸与构建布局一致（windows=$win, esp=$esp）→ 跳过 GPT 修补（幂等重入）"
    SKIP=1
  fi

  if [ "$SKIP" = "0" ]; then
    # 逐个询问（推荐值；单位 GB = 2^30 B）
    echo ""
    echo "== 分区尺寸询问（构建固定：esp=${ESP_GB}GB, windows=${WINDOWS_GB}GB；唯一自由量=userdata 保留） =="
    keep_gb=$(ask "userdata 保留量 GB（安卓 /data，推荐 300）" "300")
    case "$keep_gb" in ''|*[!0-9]*) die "userdata 保留量必须是整数 GB" ;; esac
    [ "$keep_gb" -ge 64 ] || die "userdata 保留量过小（<64GB），安卓无法运转"
    keep_b=$((keep_gb * GB))
    slack=$((2 * GB))   # 对齐间隙 + 安全余量
    need=$((keep_b + ESP_BYTES + WINDOWS_BYTES + slack))
    echo ""
    echo "== 预算核算（live 实测 userdata=$ud 字节） =="
    echo "  userdata 保留 : $keep_gb GB ($keep_b B)"
    echo "  esp(新)       : $ESP_GB GB ($ESP_BYTES B)   [构建固定]"
    echo "  windows(新)   : $WINDOWS_GB GB ($WINDOWS_BYTES B)   [构建固定]"
    echo "  对齐余量      : 2 GB"
    echo "  合计需要      : $((need / GB)) GB；userdata 实测 $((ud / GB)) GB"
    if [ "$need" -gt "$ud" ]; then
      die "预算不足：缺口 $(((need - ud) / GB)) GB。调大 userdata 保留或重构建（windows_total_gb 更小）"
    fi
    echo "预算 OK（余量 $(((ud - need) / GB)) GB）"

    echo ""
    echo "!! userdata 必须重新格式化：f2fs 文件系统不可在线收缩，收缩 GPT 后原 f2fs"
    echo "!! 比容器大 = 损坏。因此刻录 = 出厂级清空 /data（全部应用/照片/设置销毁）。"
    confirm "确认销毁 userdata 全部数据并重格式（必须）" || die "已中止（用户拒绝格式化）"

    # GPT 备份（授权门：备份先于任何写）
    BK="$DIR/backup"; mkdir -p "$BK"
    echo "== GPT 备份（头尾各 10MiB）=="
    "$GPTWRITE" --backup "$DISK" "$BK/gpt-head.bin" "$BK/gpt-tail.bin"
    echo "备份已存设备端：$BK/gpt-head.bin / gpt-tail.bin"
    echo "请立即在 PC 执行存证：adb pull /data/local/tmp/winflash/backup （回滚钥匙）"

    # rename 旧分区消歧（by-name 重名未定义）
    echo "== 旧分区 rename 消歧（windows->windows-legacy, esp->esp-legacy）=="
    "$GPTWRITE" --rename "$DISK" windows windows-legacy --force ||
      echo "注意：rename windows 失败或不存在（可能已是 v2 布局）"
    "$GPTWRITE" --rename "$DISK" esp esp-legacy --force ||
      echo "注意：rename esp 失败或不存在（可能已是 v2 布局）"

    # apply：dry-run 打印 → 确认 → force
    ud_first=$(entry_field userdata first_lba)
    [ -n "$ud_first" ] || die "无法读取 userdata 起始 LBA"
    new_end=$(( ud_first + keep_b / sector - 1 ))   # 整数 GB ⇒ 天然 1MiB/4Kn 对齐
    echo "== GPT 修补 dry-run（新分区表预览）=="
    "$GPTWRITE" --apply "$DISK" --shrink userdata "$new_end" \
      --add esp esp "$ESP_BYTES" --add windows msdata "$WINDOWS_BYTES" --dry-run
    echo ""
    confirm "确认按上表修补 GPT（收缩 userdata + 新增 esp/windows）" || die "已中止（GPT 未动）"
    "$GPTWRITE" --apply "$DISK" --shrink userdata "$new_end" \
      --add esp esp "$ESP_BYTES" --add windows msdata "$WINDOWS_BYTES" --force
  fi

  # resume.conf（阶段二消费）
  cat > "$DIR/resume.conf" <<EOF
PHASE1_DONE=1
KEEP_GB=$keep_gb
DISK=$DISK
SKIP=$SKIP
EOF
  [ "$SKIP" = "1" ] || echo "NEW_END_LBA=$new_end" >> "$DIR/resume.conf"

  echo ""
  echo "== userdata 重格式（必须）=="
  ud_node=$(entry_field userdata node)
  did_fmt=0
  if [ -x "$MKF2FS" ]; then
    echo "使用捆绑静态 mkfs.f2fs ..."
    if "$MKF2FS" -f "$ud_node"; then did_fmt=1; echo "mkfs.f2fs OK"; fi
  fi
  if [ "$did_fmt" = "0" ] && command -v mkfs.f2fs >/dev/null 2>&1; then
    mkfs.f2fs -f "$ud_node" && did_fmt=1 || true
  fi
  if [ "$did_fmt" = "0" ] && command -v make_f2fs >/dev/null 2>&1; then
    make_f2fs -f "$ud_node" && did_fmt=1 || true
  fi
  if [ "$did_fmt" = "0" ]; then
    echo ""
    echo "!! 自动格式化不可用（设备无 mkfs.f2fs 且捆绑件缺失/失败）"
    echo "!! 必须手动完成：留在 recovery 菜单选择【格式化数据 / 清除数据】"
    echo "!! （recovery 按新 GPT 尺寸格式化 /data）。完成后重启进安卓再做阶段二。"
  else
    echo "userdata 已按新尺寸 $keep_gb GB 重格式。"
  fi

  banner "阶段一完成"
  echo "下一步："
  echo "  1. 重启进安卓（首次启动会按新 /data 重新初始化，属正常）"
  echo "  2. PC 执行：adb push 镜像 segments/ + 本脚本目录 → /data/local/tmp/winflash/"
  echo "     （阶段一不需要镜像，现在才复制！）"
  echo "  3. adb shell su -c 'sh /data/local/tmp/winflash/flash-android.sh --resume'"
  echo "回滚（如需）：gptwrite --restore $DISK <head.bin> <tail.bin> --force + 重启"
  echo "（userdata 数据不可回滚 —— 格式化是刻录的前置条件）"
  exit 0
fi

# ------------------------------- 阶段二 -------------------------------------
banner "阶段二（两阶段 2/2）：ESP 播种 + windows 镜像写入"
[ -f "$DIR/resume.conf" ] || die "缺少 resume.conf（阶段一未完成？）"
. "$DIR/resume.conf"

expect_ud=$((KEEP_GB * GB))
model_lock "$expect_ud"

# 布局复核：windows/esp 尺寸 = 构建值
win_node=$(entry_field windows node)
win_size=$(entry_field windows size_bytes)
esp_node=$(entry_field esp node)
esp_size=$(entry_field esp size_bytes)
[ "$win_size" = "$WINDOWS_BYTES" ] || die "windows 分区尺寸 $win_size ≠ 构建值 $WINDOWS_BYTES"
[ "$esp_size" = "$ESP_BYTES" ] || die "esp 分区尺寸 $esp_size ≠ 构建值 $ESP_BYTES"
[ -n "$win_node" ] && [ -e "$win_node" ] || die "找不到 windows 节点（$win_node）"
[ -n "$esp_node" ] && [ -e "$esp_node" ] || die "找不到 esp 节点（$esp_node）"
echo "布局复核 OK：windows=$win_node ($WINDOWS_BYTES B), esp=$esp_node ($ESP_BYTES B)"

echo "== 分段 sha256 先验 =="
( cd "$SEG" && sha256sum -c segments.sha256 ) || die "分段校验失败（重新 push segments/）"

echo "== 新 ESP 格式化 + 旧 ESP 播种 =="
[ -x "$MKFAT" ] && FAT="$MKFAT" || FAT=$(command -v mkfs.fat || command -v mkfs.vfat || true)
[ -n "$FAT" ] || die "无 mkfs.fat（捆绑件缺失且设备无）"
legacy_esp_node=$(entry_field esp-legacy node)
if [ -z "$legacy_esp_node" ]; then
  echo "注意：未发现 esp-legacy（SkipGpt/手工分区的设备，旧 ESP 播种须自行处理）"
else
  "$FAT" -F 32 -n ESP "$esp_node" || die "mkfs.fat 失败"
  mkdir -p /mnt/oldesp /mnt/newesp
  if mount -t vfat "$legacy_esp_node" /mnt/oldesp 2>/dev/null && mount -t vfat "$esp_node" /mnt/newesp 2>/dev/null; then
    cp -r /mnt/oldesp/. /mnt/newesp/ || echo "警告：ESP 文件复制部分失败（检查输出）"
    umount /mnt/newesp
    umount /mnt/oldesp
    echo "ESP 播种 OK（引导文件/BCD 来自旧 ESP；BCD 重定向走过渡启动 + esp-bootstrap）"
  else
    echo "警告：此环境无法挂载 vfat（内核 FAT 支持问题）"
    echo "plan B：开机进 root 安卓后手动补做：mkfs.fat -F 32 -n ESP $esp_node + mount 复制"
  fi
fi

echo "== windows 镜像写入（sparseflash 流式直写）=="
if [ "${MERGE_TO_FILE:-0}" = "1" ]; then
  echo "合并到文件模式（需 /data 有 $((WINDOWS_BYTES / GB)) GB 空余）..."
  "$SPARSEFLASH" --output-file "$DIR/windows.sparse.img" "$SEG"/windows-img-part-*.zst
  want=$(sed -n 's/.*"source_sha256": *"\([0-9a-f]*\)".*/\1/p' "$DIR/manifest.json")
  got=$(sha256sum "$DIR/windows.sparse.img" | sed 's/ .*//')
  [ "$got" = "$want" ] || die "合并文件 sha256 不符（got=$got want=$want）"
  "$SPARSEFLASH" --zero-fill --progress 2000 --input-sparse "$DIR/windows.sparse.img" "$win_node"
else
  "$SPARSEFLASH" --zero-fill --progress 2000 "$win_node" "$SEG"/windows-img-part-*.zst
fi

echo "== 卫生 + 复核 =="
[ -x "$NTFSFIX" ] && "$NTFSFIX" -d "$win_node" || command -v ntfsfix >/dev/null 2>&1 && ntfsfix -d "$win_node" || echo "ntfsfix 不可用（跳过，非致命）"
"$SPARSEFLASH" --info "$win_node"
sync

banner "阶段二完成"
echo "后续（过渡启动）："
echo "  1. 本机旧 Windows 仍在 sda17（windows-legacy）：先正常启动一次旧 Windows"
echo "  2. 在旧 Windows 内跑 esp-bootstrap 的 BCD 重定向（指向新 windows 分区偏移）"
echo "  3. 重启 → 新 Windows 首启（CaiHongLoop 侦察 + 证书 + 驱动 + compact + NetFx3）"
echo "  4. 验证门全过后，可选清理回收：gptwrite --remove $DISK windows-legacy --force"
echo "     （及 esp-legacy）；清理前确认新链路可引导"
echo "回滚（如需）：gptwrite --restore $DISK <head.bin> <tail.bin> --force + 重启"
exit 0
