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
#   - 不复制 Binaries/（厂商专有二进制），不应用其二进制补丁；
#   - 打 BootShim + mkbootimg v4 包装（caihong.toml [boot_shim]+[boot_image]，
#     出 Mu-caihong-0.img 供 fastboot boot；append_dtb=false，不拷贝 DTB）；
#   - 构建时修补 Mu_Basecore 子模块的 LzmaDecompress.c（scratch 按流内字典
#     派生，见下方 cp 步骤；等同于第三方 yake 工程的 patches/0003）；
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

log "applying the LZMA scratch fix to the pinned Mu_Basecore"
# GenFds compresses the multi-MB FVMAIN_COMPACT with a 16MB LZMA dictionary;
# vanilla LzmaCustomDecompressLib caps the decompression scratch at 64KB while
# LzmaDecode allocates that dictionary from the scratch (SzAlloc) -> SZ_ERROR_MEM
# -> LzmaUefiDecompress RETURN_INVALID_PARAMETER -> FfsProcessSection maps to
# EFI_NOT_FOUND -> PeilessSec prints "Failed to load DXE Core from any FV" on
# the device (live round 2). The patched file derives the scratch size from the
# stream's own .lzma alone header dictionary (MAX(64KB, dict+1MB)); same fix as
# the third-party yake1145141 bringup patch 0003. A board-level NULL| library
# override was tried first (run#15) and rejected: the duplicate NULL binding
# phase-blindly injects the vendor lib's ExtractGuidedSectionLib dependency
# into DXE modules (PrintDxe linked PrePiExtractGuidedSectionLib; HobLib
# symbols undefined at link).
cp -f "$REPO_ROOT/uefi/scripts/patched/LzmaDecompress.c" \
  "Mu_Basecore/MdeModulePkg/Library/LzmaCustomDecompressLib/LzmaDecompress.c"

log "correcting the SM8650 ACTLR_EL1 errata flag (giulia-proven multicore fix)"
# LanaiPkg.dsc.inc inherits HAS_ACTLR_EL1_UNIMPLEMENTED_ERRATA=1 from the
# SM8635/Lahaina table set. SM8650 has no such errata: the =1 patch rewrites
# every winload/kernel `mrs x?, actlr_el1` into `mov x?, #0`, clearing the
# Cortex-A720/X4 SMP bit (ACTLR_EL1 bit6), so secondary cores boot without SMP
# and the Windows boot hangs the moment more than one CPU starts (run#79 froze
# right after winload's last "Lock Capsule Interface" message). Every newer
# platform in this tree (Kaanapali/SM8750/Moorea/Napali) and giulia set 0.
# Patch the source so the value is 0 at every consumption site regardless of
# DSC !if parsing order.
LANAI_DSC=Silicon/Qualcomm/LanaiPkg/LanaiPkg.dsc.inc
if [ -f "$LANAI_DSC" ]; then
  sed -i 's/^\([[:space:]]*HAS_ACTLR_EL1_UNIMPLEMENTED_ERRATA[[:space:]]*=[[:space:]]*\)1[[:space:]]*$/\10/' "$LANAI_DSC"
  if grep -q 'HAS_ACTLR_EL1_UNIMPLEMENTED_ERRATA *= *0' "$LANAI_DSC"; then
    log "  ACTLR errata -> 0 OK"
  else
    # run#79: errata flag =1 rewrites every winload/kernel `mrs actlr_el1` into
    # `mov #0`, clearing the A720/X4 SMP bit -> secondary cores never boot. A
    # silently-skipped sed produces exactly that image, so hard-fail (audit M8).
    log "ERROR: ACTLR errata sed did not take effect (line moved?); refusing to build an SMP-bricking image"
    exit 1
  fi
else
  log "  WARN: $LANAI_DSC not present (path changed?)"
fi

log "installing the caihong diagnostic board package"
# 先清目标再拷贝，避免本地重复运行时嵌套出 caihongPkg/caihongPkg
rm -rf Platforms/OnePlus/caihongPkg
cp -r "$REPO_ROOT/uefi/caihongPkg" Platforms/OnePlus/
cp    "$REPO_ROOT/uefi/Resources/Configs/caihong.toml" Resources/Configs/

log "compiling SSDTs from acpi/asl into the board ACPI table package (iter3.51)"
# AcpiTables.inf [Binaries] references SSDT_input.aml / SSDT_gpu.aml which are NOT
# committed (source of truth = acpi/asl/*.asl, also compiled by build-acpi/acpi-check).
for s in DSDT SSDT_input SSDT_gpu SSDT_usb; do
  if [ -f "$REPO_ROOT/acpi/asl/$s.asl" ]; then
    iasl -p "Platforms/OnePlus/caihongPkg/AcpiTables/$s" "$REPO_ROOT/acpi/asl/$s.asl"
    test -f "Platforms/OnePlus/caihongPkg/AcpiTables/$s.aml" || { echo "ERROR: $s.aml not produced" >&2; exit 1; }
  else
    echo "ERROR: missing $REPO_ROOT/acpi/asl/$s.asl" >&2; exit 1
  fi
done

# PPTT (iter3.53): generated, not iasl-compiled - it is a raw ACPI data table and our
# topology is measured (4 clusters / 8 CPUs / MADT uid 0..7). See tools/acpi/gen_pptt.py.
python3 "$REPO_ROOT/tools/acpi/gen_pptt.py" "Platforms/OnePlus/caihongPkg/AcpiTables/PPTT.aml"
test -f "Platforms/OnePlus/caihongPkg/AcpiTables/PPTT.aml" || { echo "ERROR: PPTT.aml not produced" >&2; exit 1; }

# IORT RE-ENABLED (iter3.81): the #115-#118 "IORT kills boot" runs used a table whose
# byte layout did not match the ACPI spec (24-byte six-u32 node header, type 4 for the
# SMMU node, wrong named-component body, 24-byte ID mapping). gen_iort.py was rewritten
# against the acpica actbl2.h structures (16-byte node header, 20-byte mapping, type 3
# SMMU / model 3 MMU-500, named component \_SB.UFS0 SID 0x60). Reference: the working
# OnePlus Pad 2 Pro (erhai, SM8750) WoA firmware publishes an IORT generated from its
# XBL DT via IortDtDxe, i.e. inbox storufs works on QCOM with IORT present.
python3 "$REPO_ROOT/tools/acpi/gen_iort.py" "Platforms/OnePlus/caihongPkg/AcpiTables/IORT.aml"
test -f "Platforms/OnePlus/caihongPkg/AcpiTables/IORT.aml" || { echo "ERROR: IORT.aml not produced" >&2; exit 1; }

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
