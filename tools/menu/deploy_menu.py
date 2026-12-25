#!/usr/bin/env python3
"""Deploy the caihong single boot menu (SimpleInit) to the device ESP.

Runs on the host (Windows/Linux) with adb + root (KernelSU) on the device.
It does NOT flash anything; only files on the ESP FAT partition (sda15) are
touched:

  1. mount sda15 at /data/local/tmp/esp (rw)
  2. keep the original Windows boot manager as
       ESP \\EFI\\Microsoft\\Boot\\bootmgfw.efi   (menu chain target)
     and a host backup under %TEMP%\\qwenwork\\bootaa64.windows.orig.efi
     if it does not exist yet
  3. install SimpleInitMain.efi as ESP \\EFI\\BOOT\\BOOTAA64.EFI
  4. compile tools/menu/bootmanifest.toml -> ESP \\simpleinit.uefi.cfg
     and copy the manifest to ESP \\EFI\\CAIHONG\\bootmanifest.toml

Usage:
    python tools/menu/deploy_menu.py --simpleinit path/to/SimpleInitMain.efi
"""
from __future__ import annotations

import argparse
import hashlib
import subprocess
import sys
import tempfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
DEFAULT_ADB = "adb"  # resolved via PATH; override with --adb
ESP_DEV = "/dev/block/sda15"
ESP_MNT = "/data/local/tmp/esp"
TMP = "/data/local/tmp"


def run(cmd: list[str], **kw) -> str:
    print("+", " ".join(cmd))
    p = subprocess.run(cmd, capture_output=True, text=True, **kw)
    if p.stdout:
        print(p.stdout.rstrip())
    if p.stderr:
        print(p.stderr.rstrip(), file=sys.stderr)
    if p.returncode != 0:
        raise SystemExit(f"command failed ({p.returncode}): {' '.join(cmd)}")
    return p.stdout


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--simpleinit", required=True, help="path to SimpleInitMain.efi")
    ap.add_argument("--manifest", default=str(REPO / "tools/menu/bootmanifest.toml"))
    ap.add_argument("--adb", default=DEFAULT_ADB)
    ap.add_argument("--serial", default=None, help="device adb serial (required; never hardcode it)")
    args = ap.parse_args()
    if not args.serial:
        ap.error("--serial is required (device adb serial; never hardcode it)")

    simpleinit = Path(args.simpleinit).resolve()
    if not simpleinit.is_file() or simpleinit.stat().st_size == 0:
        raise SystemExit(f"missing SimpleInit efi: {simpleinit}")

    # generate cfg locally
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import tomllib
    import gen_menu_cfg

    manifest_path = Path(args.manifest).resolve()
    manifest = tomllib.loads(manifest_path.read_text(encoding="utf-8"))
    cfg_text = gen_menu_cfg.build_cfg(manifest)
    cfg_path = Path(tempfile.gettempdir()) / "qwenwork" / "simpleinit.uefi.cfg.generated"
    cfg_path.parent.mkdir(parents=True, exist_ok=True)
    cfg_path.write_text(cfg_text, encoding="utf-8", newline="\n")
    print(f"generated {cfg_path} ({len(cfg_text.encode('utf-8'))} B)")

    adb = [args.adb, "-s", args.serial]

    def shell_su(cmd: str) -> str:
        # adb shell joins args; wrap in single quotes for the device sh
        return run(adb + ["shell", f"su -c '{cmd}'"])

    def push(local: Path, remote: str) -> None:
        run(adb + ["push", str(local), remote])

    # 1. files to /data/local/tmp
    push(simpleinit, f"{TMP}/SimpleInitMain.efi")
    push(cfg_path, f"{TMP}/simpleinit.uefi.cfg")
    push(manifest_path, f"{TMP}/bootmanifest.toml")

    # 2. mount ESP and install atomically-ish
    # Re-deploy guard (audit BUG-5): when the device-side backup is gone (e.g.
    # /data/local/tmp wiped) the ESP copy must NOT be blindly trusted as the
    # "original Windows boot manager" - after a first deploy it IS SimpleInit,
    # and copying it to bootmgfw.efi makes the menu's Windows entry boot the
    # menu forever. Refuse when the ESP file is byte-identical to the
    # SimpleInit being installed; otherwise (true first run) proceed loudly.
    simpleinit_sha = hashlib.sha256(simpleinit.read_bytes()).hexdigest()
    shell_su(
        f"mkdir -p {ESP_MNT}; "
        f"umount {ESP_MNT} 2>/dev/null || true; "
        f"mount -t vfat -o rw {ESP_DEV} {ESP_MNT}; "
        f"mkdir -p {ESP_MNT}/EFI/Microsoft/Boot {ESP_MNT}/EFI/BOOT {ESP_MNT}/EFI/CAIHONG; "
        f"if [ ! -f {TMP}/bootaa64.windows.orig.efi ]; then "
        f"  esp_sha=$(sha256sum {ESP_MNT}/EFI/BOOT/bootaa64.efi | cut -d\" \" -f1); "
        f"  if [ \"$esp_sha\" = \"{simpleinit_sha}\" ]; then "
        f"    echo \"ERROR: ESP BOOTAA64.EFI is already this SimpleInit and the device backup is gone - restore the original boot manager (host backup %TEMP%/qwenwork/bootaa64.windows.orig.efi, or bootswitch) before re-deploying\" >&2; exit 1; "
        f"  fi; "
        f"  echo \"WARN: no device-side backup; accepting ESP BOOTAA64.EFI as the original (verify it is not SimpleInit)\"; "
        f"  cp {ESP_MNT}/EFI/BOOT/bootaa64.efi {TMP}/bootaa64.windows.orig.efi; "
        f"fi; "
        f"cp {TMP}/bootaa64.windows.orig.efi {ESP_MNT}/EFI/Microsoft/Boot/bootmgfw.efi; "
        f"cp {TMP}/SimpleInitMain.efi {ESP_MNT}/EFI/BOOT/BOOTAA64.EFI; "
        f"cp {TMP}/simpleinit.uefi.cfg {ESP_MNT}/simpleinit.uefi.cfg; "
        f"cp {TMP}/bootmanifest.toml {ESP_MNT}/EFI/CAIHONG/bootmanifest.toml; "
        f"sync; sync; "
        f"ls -l {ESP_MNT}/EFI/BOOT/BOOTAA64.EFI {ESP_MNT}/EFI/Microsoft/Boot/bootmgfw.efi "
        f"{ESP_MNT}/simpleinit.uefi.cfg {ESP_MNT}/EFI/CAIHONG/bootmanifest.toml; "
        f"df -h {ESP_MNT}"
    )

    # backup original boot manager on host too
    host_bak = Path(tempfile.gettempdir()) / "qwenwork" / "bootaa64.windows.orig.efi"
    if not host_bak.exists():
        run(adb + ["pull", f"{TMP}/bootaa64.windows.orig.efi", str(host_bak)])
    print("host backup:", host_bak, "sha256",
          hashlib.sha256(host_bak.read_bytes()).hexdigest())
    print("SimpleInit sha256:",
          hashlib.sha256(simpleinit.read_bytes()).hexdigest())
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
