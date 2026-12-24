#!/system/bin/sh
#
# flash_windows.sh — device-side flash of the caihong Windows image (scheme D).
# Runs ON the tablet as root (adb shell su -c). Writes the zstd segment stream
# directly to the windows partition via sparseflash (no PC fastboot, no
# intermediate raw file, no reboot required).
#
# Layout (pushed by adb, e.g. /data/local/tmp/winflash/):
#   flash_windows.sh        this script
#   sparseflash             static aarch64 binary (zstd linked in)
#   segments/               windows-img-part-001.zst ... + segments.sha256 + manifest.json
#
# Usage:
#   sh flash_windows.sh [target_device]     # default /dev/block/by-name/windows
#   FORCE=1 sh flash_windows.sh             # non-interactive (adb one-shot)
#
# Safety: refuses if the image is larger than the target partition; zero-fills
# the tail when smaller (scrubs the old Windows, incl. stale backup boot sector).

set -eu

DIR="$(cd "$(dirname "$0")" && pwd)"
SEG="$DIR/segments"
SPARSEFLASH="$DIR/sparseflash"
TARGET="${1:-/dev/block/by-name/windows}"
FORCE="${FORCE:-0}"

echo "=============================================================="
echo " caihong Windows image — device-side flash (scheme D)"
echo " target: $TARGET"
echo " WARNING: this OVERWRITES the whole Windows partition (sda17)."
echo " Any existing Windows on it is destroyed. The ESP (sda15) is NOT"
echo " touched (boot files / BCD live there and keep pointing at sda17)."
echo "=============================================================="

[ "$(id -u)" = "0" ] || { echo "FATAL: need root (adb shell su -c)"; exit 1; }
[ -x "$SPARSEFLASH" ] || { echo "FATAL: missing $SPARSEFLASH"; exit 1; }
[ -d "$SEG" ] || { echo "FATAL: missing $SEG"; exit 1; }

if [ "$FORCE" != "1" ]; then
  echo ""
  echo "Type YES to overwrite $TARGET, anything else to abort:"
  read ans
  [ "$ans" = "YES" ] || { echo "aborted"; exit 1; }
fi

echo "== preflight =="
ls -l "$TARGET" || { echo "FATAL: target not found"; exit 1; }
"$SPARSEFLASH" --info "$TARGET"

echo "== verifying segment sha256 (segments.sha256) =="
( cd "$SEG" && sha256sum -c segments.sha256 ) || { echo "FATAL: segment verification failed"; exit 1; }

echo "== flashing (zero-fill tail ON) =="
"$SPARSEFLASH" --zero-fill --progress 20000 "$TARGET" "$SEG"/windows-img-part-*.zst

echo "== hygiene: ntfsfix (clear dirty bit; fresh volume is already clean) =="
if command -v ntfsfix >/dev/null 2>&1; then
  ntfsfix -d "$TARGET" || echo "ntfsfix warning (non-fatal)"
else
  echo "ntfsfix not present on device (skipped)"
fi

sync
echo "== done =="
"$SPARSEFLASH" --info "$TARGET"
echo ""
echo "Next: reboot into Windows. First boot = autologon Administrator (no OOBE)"
echo "then CaiHongLoop recon + caihongkeys activation + compact OS (one-time)."
echo "Verify: KEP semester line in firmware log, C:\\caihong\\keys\\bake.log, recon logs on ESP."
