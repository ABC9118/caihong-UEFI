#!/usr/bin/env python3
"""Shared constants and helpers for the caihong Windows image pipeline.

All tools in scripts/winbuild/ import from here. Pure stdlib (no third-party
deps at import time) so every tool stays runnable on the CI runner and on
any host python3 for unit tests.
"""

import hashlib
import json
import os
import struct
import sys

# ---- sparse v1 (Android sparse image) constants -----------------------------
SPARSE_MAGIC = 0xED26FF3A
SPARSE_MAJOR = 1
SPARSE_MINOR = 0
SPARSE_FILE_HDR_SZ = 28
SPARSE_CHUNK_HDR_SZ = 8  # sparse v1: u16 type + u16 blocks + u32 total_sz
CHUNK_TYPE_RAW = 0xCAC1
CHUNK_TYPE_FILL = 0xCAC2
CHUNK_TYPE_DONTCARE = 0xCAC3
CHUNK_TYPE_CRC32 = 0xCAC4

# 4KiB: matches the device erase block and the 4Kn NTFS/FAT32 sector size.
SPARSE_BLOCK = 4096

# ---- image spec --------------------------------------------------------------
DEFAULT_PART_SIZE = 160_694_272_000  # sda17 windows partition, bytes (149.7 GiB, recon #62)
NTFS_LABEL = "Windows"
BPB_BYTES_PER_SECTOR_OFF = 0x0B
BPB_4KN = 0x1000


def log(msg: str) -> None:
    print(f"[winbuild] {msg}", file=sys.stderr, flush=True)


def die(msg: str, code: int = 1) -> None:
    print(f"[winbuild][FATAL] {msg}", file=sys.stderr, flush=True)
    sys.exit(code)


def sha256_file(path: str, bufsize: int = 1 << 20) -> str:
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while True:
            b = f.read(bufsize)
            if not b:
                break
            h.update(b)
    return h.hexdigest()


def read_json(path: str):
    with open(path, "r", encoding="utf-8-sig") as f:
        return json.load(f)


def write_json(path: str, obj) -> None:
    with open(path, "w", encoding="utf-8") as f:
        json.dump(obj, f, indent=2, ensure_ascii=False)
        f.write("\n")


def parse_size(text: str) -> int:
    """Parse a size string: bare bytes, or '<n><unit>' with KiB/MiB/GiB/TiB suffixes."""
    s = str(text).strip()
    if not s:
        raise ValueError("empty size")
    units = {"": 1, "B": 1, "KIB": 1024, "MIB": 1024**2, "GIB": 1024**3, "TIB": 1024**4}
    i = 0
    while i < len(s) and (s[i].isdigit() or s[i] in ".,"):
        i += 1
    num_part = s[:i].replace(",", "")
    unit = s[i:].strip().upper()
    if unit not in units:
        raise ValueError(f"unknown size unit in {text!r} (allowed: B/KiB/MiB/GiB/TiB)")
    return int(float(num_part) * units[unit])


def check_ntfs_4kn_bp(volume_path: str) -> None:
    """Guard: NTFS boot sector at offset 0 must declare 4096-byte sectors (4Kn)."""
    with open(volume_path, "rb") as f:
        bpb = f.read(512)
    if len(bpb) < 512:
        die(f"volume too short for BPB read: {volume_path}")
    if bpb[3:11] != b"NTFS    ":
        die(f"offset 0 is not an NTFS boot sector (fsTag={bpb[3:11]!r})")
    bps = struct.unpack_from("<H", bpb, BPB_BYTES_PER_SECTOR_OFF)[0]
    if bps != BPB_4KN:
        die(f"BPB BytesPerSector={bps:#x}, expected 0x1000 (4Kn) — refusing to ship a 512-BPB-on-4Kn volume (0xED root cause, #62/#63)")


def sparse_file_header(total_chunks: int, total_blocks: int, image_size: int) -> bytes:
    # NOTE: sparse v1 image_size is u32 (max 4 GiB). For larger images the field
    # wraps; decoders must treat total_blocks * block_size as authoritative
    # (fastboot and simg2img do exactly this). We mask and keep the low 32 bits.
    return struct.pack(
        "<IHHHHIIII",
        SPARSE_MAGIC,
        SPARSE_MAJOR,
        SPARSE_MINOR,
        SPARSE_FILE_HDR_SZ,
        SPARSE_CHUNK_HDR_SZ,
        SPARSE_BLOCK,
        total_blocks,
        total_chunks,
        image_size & 0xFFFFFFFF,
    )


def sparse_chunk_header(chunk_type: int, block_sz: int, total_sz: int) -> bytes:
    return struct.pack("<HHI", chunk_type, block_sz, total_sz)


# ---- v2 carve model: windows/esp carved from userdata (用户裁定 2026-12-24) --
# 单位约定：全程 GB，1 GB = 2**30 B（与 Windows 资源管理器一致）。
# 整数 GB ⇒ 字节数是 2^30 倍数 ⇒ 自动 1MiB 对齐且 4Kn 扇区整数倍。
GB = 2**30
MODEL_NAME = "OnePlus Pad Pro 512GB (SM8650, caihong)"
MODEL_USERDATA_BYTES = 120_017_166 * 4096  # 491,589,517,312 B = 457.83 GB（基线 sda14）
MODEL_ESP_TYPE_GUID = "C12A7328-F81F-11D2-BA4B-00A0C93EC93B"
MODEL_WINDOWS_TYPE_GUID = "EBD0A0A2-B9E5-4433-87C0-68B6B72699C7"
LEGACY_SDA17_BYTES = 160_694_272_000  # v1 sda17 实测（legacy 复用路径参考）


def gb_str(nbytes: int) -> str:
    return f"{nbytes / GB:.2f} GB"


def parse_gb_int(text: str) -> int:
    """Parse a plain integer GB value (v2 inputs are GB, 1 GB = 2^30 B)."""
    s = str(text).strip()
    if not s.isdigit():
        raise ValueError(f"not a plain integer GB value: {text!r}")
    return int(s)


def build_partition_layout(windows_total_gb: int) -> dict:
    """v2 刻录模型布局数学：total = ESP + windows，小分区固定 1 GB。

    返回 partition-layout.json 的 payload；校验失败抛 ValueError（CI fail-fast）。
    """
    if isinstance(windows_total_gb, str):
        total = parse_gb_int(windows_total_gb)
    else:
        if isinstance(windows_total_gb, float) and windows_total_gb != int(windows_total_gb):
            raise ValueError("windows_total_gb 必须是整数 GB")
        total = int(windows_total_gb)
    if not (64 <= total <= 200):
        raise ValueError(
            f"windows_total_gb={total} 超范围 64..200（512GB 型号锁；"
            f"userdata 基线 {gb_str(MODEL_USERDATA_BYTES)}，保留 300 GB 时预算约 157 GB）"
        )
    esp_gb = 1
    win_gb = total - esp_gb
    return {
        "format": "caihong-partition-layout-v2",
        "model": MODEL_NAME,
        "units": "GB = 2^30 bytes（与 Windows 资源管理器一致）",
        "total_gb": total,
        "esp_gb": esp_gb,
        "windows_gb": win_gb,
        "esp_bytes": esp_gb * GB,
        "windows_bytes": win_gb * GB,
        "esp_type_guid": MODEL_ESP_TYPE_GUID,
        "windows_type_guid": MODEL_WINDOWS_TYPE_GUID,
        "carve_source": "userdata (sda14) 收缩",
        "userdata_baseline_bytes": MODEL_USERDATA_BYTES,
        "userdata_baseline_gb": round(MODEL_USERDATA_BYTES / GB, 2),
        "alignment": "1MiB（整数 GB 天然满足）",
        "legacy_note": (
            "v1 part_size/sda17 复用路径为 legacy；v2 从 userdata 刻录新 windows/esp 分区"
        ),
        "warnings": [
            "userdata 全毁：收缩后 f2fs 必须重格式（刷机脚本阶段一执行，或 recovery 菜单清数据）",
            "新分区名沿用 windows/esp：旧 sda17/sda15 由刷机脚本自动 rename 为 "
            "windows-legacy/esp-legacy 消歧（by-name 重名未定义）",
            "仅适配 512GB 型号（型号锁：userdata/esp/windows 三项尺寸基线比对）",
            "刷写授权门：显式授权 + GPT 备份 + 回滚方案 + EDL/9008 预备（evidence/65）",
        ],
    }
