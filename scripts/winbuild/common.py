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
