#!/usr/bin/env bash
# caihong 诊断 UEFI 构建脚本（阶段 1C）。
#
#   ./uefi/scripts/build.sh [workdir] [RELEASE|DEBUG]
#
# 从干净的 Mu-Silicium 检出构建：克隆上游、钉住固定提交、装入本库板级包，
# 经 build_uefi.py（stuart/edk2toolext）编译。全部编译只在 GitHub Actions
# 或本脚本（Linux）内执行；本地/VM/Windows 不构建（PROJECT-STATE.md §2.3）。
#
# 与第三方 caihong 工程 build.sh 的区别：
#   - 不复制 Binaries/（厂商专有二进制），不应用二进制补丁；
#   - 不拷贝 DTB、不打 BootShim（caihong.toml 用 [payload] raw，仅出 FD）；
#   - 子模块只初始化开源项（Common/Mu、Common/Mu_OEM_Sample、Mu_Basecore、
#     Silicium-ACPI、openssl），专有 Binaries 子模块刻意不初始化。
set -euo pipefail

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
REPO_ROOT=$(cd "$SCRIPT_DIR/../.." && pwd)
WORK=${1:-$REPO_ROOT/uefi/.work}
TARGET=${2:-RELEASE}

MU_URL=${MU_URL:-https://github.com/Project-Silicium/Mu-Silicium.git}
MU_COMMIT=${MU_COMMIT:-3aa95a72d469234755e2bcf2841ec6c0e83863e9}

log() { printf '\n=== %s\n' "$*"; }

log "workspace $WORK (target $TARGET)"
mkdir -p "$WORK"

if [ ! -d "$WORK/uefi/.git" ]; then
  log "cloning Mu-Silicium"
  git clone "$MU_URL" "$WORK/uefi"
fi

cd "$WORK/uefi"

log "pinning Mu-Silicium to $MU_COMMIT"
git fetch --depth 1 origin "$MU_COMMIT" 2>/dev/null || git fetch origin
git checkout -f "$MU_COMMIT"

log "initializing open-source submodules only"
# --recursive：Mu_Basecore 自带 9 个开源子模块（brotli/libfdt 等），
# BaseTools 源码编译（BrotliCompress）需要它们；专有 Binaries 子模块
# 不在初始化列表，stuart --update 也只会按 DeviceBuild.py 的
# RequiredSubmodules 处理这 5 个路径。
git submodule update --init --recursive --depth 1 \
  Common/Mu \
  Common/Mu_OEM_Sample \
  Mu_Basecore \
  Silicium-ACPI \
  Silicon/Silicium/OpensslPkg/Library/OpensslLib/openssl

log "installing the caihong diagnostic board package"
# 先清目标再拷贝，避免本地重复运行时嵌套出 caihongPkg/caihongPkg
rm -rf Platforms/OnePlus/caihongPkg
cp -r "$REPO_ROOT/uefi/caihongPkg" Platforms/OnePlus/
cp    "$REPO_ROOT/uefi/Resources/Configs/caihong.toml" Resources/Configs/

log "preparing the python environment"
if [ ! -x "$WORK/.venv/bin/python" ]; then
  python3 -m venv "$WORK/.venv"
fi
"$WORK/.venv/bin/pip" install --quiet --upgrade pip
"$WORK/.venv/bin/pip" install --quiet -r pip-requirements.txt

log "applying upstream build patches (build_uefi.py manages Mu_Basecore patches)"

# EDK2 self-describing environment fetches nasm through NuGet/mono on the
# CLANGPDB toolchain; dropping the extdep removes that requirement on Linux.
if [ "$(uname -s)" = "Linux" ]; then
  rm -f Mu_Basecore/BaseTools/Bin/nasm_ext_dep.yaml
fi

log "building $TARGET"
# EDK2 CLANGPDB toolchain wants the aarch64 binutils prefix on Linux hosts.
export CLANGPDB_AARCH64_PREFIX=${CLANGPDB_AARCH64_PREFIX:-aarch64-linux-gnu-}
"$WORK/.venv/bin/python" build_uefi.py -d caihong -r "$TARGET"

log "verifying outputs"
FD="Build/caihongPkg/${TARGET}_CLANGPDB/FV/SILICIUM_UEFI.fd"
if [ ! -f "$FD" ]; then
  echo "build finished but $FD was not produced" >&2
  exit 1
fi
SIZE=$(stat -c %s "$FD")
echo "SILICIUM_UEFI.fd size: $SIZE bytes"
# uefi_a/b 分区各 5 MiB（私有证据库 evidence/73，只读导出）。
if [ "$SIZE" -gt 5242880 ]; then
  echo "ERROR: FD exceeds the 5 MiB uefi_a/b partition size" >&2
  exit 1
fi
# boot_shim+boot_image 包装产物（fastboot boot RAM 启动用）+ 原始 FD 引用
if [ -f Mu-caihong-0.img ]; then
  ls -l Mu-caihong-0.img
  sha256sum Mu-caihong-0.img
fi
if [ -f Mu-caihong-0.bin ]; then
  ls -l Mu-caihong-0.bin
  sha256sum Mu-caihong-0.bin
fi
sha256sum "$FD"
log "done"
