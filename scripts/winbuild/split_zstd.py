#!/usr/bin/env python3
"""Split a sparse image into fixed-size segments, each an independent zstd frame.

Blueprint §7: per-segment independent zstd frames give (a) random-access
download/verify per segment, (b) failure retransmission granularity = one
segment, (c) no zstd index dependency at merge time. merge.ps1 (PC) and
sparseflash (device) both consume the segment list via manifest.json.

Usage: split_zstd.py <in.sparse> <out_dir> [--segment-bytes N] [--zstd-level L]
       [--threads T] [--manifest manifest.json]

Defaults: segment 1.8 GiB (GitHub Release 2GB-per-asset cap headroom, worst case
compression ratio = 1), zstd level 3, threads 0 (all).
"""

import argparse
import hashlib
import json
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import (
    DEFAULT_PART_SIZE,
    die,
    log,
    parse_size,
    sha256_file,
    sparse_file_header,
    struct,
    SPARSE_FILE_HDR_SZ,
    SPARSE_MAGIC,
    write_json,
)

DEFAULT_SEGMENT = 1_932_735_283  # 1.8 GiB (Release single-asset 2GB cap headroom;
# worst case ratio=1 -> 1.93GB < 2GB)


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("sparse_in")
    ap.add_argument("out_dir")
    ap.add_argument("--segment-bytes", default=str(DEFAULT_SEGMENT))
    ap.add_argument("--zstd-level", type=int, default=3)
    ap.add_argument("--threads", type=int, default=0)
    ap.add_argument("--manifest", default=None)
    args = ap.parse_args()

    seg_bytes = parse_size(args.segment_bytes) if not str(args.segment_bytes).isdigit() else int(args.segment_bytes)
    if seg_bytes < 1 << 20:
        die("segment size too small (<1MiB)")
    os.makedirs(args.out_dir, exist_ok=True)

    src_size = os.path.getsize(args.sparse_in)
    # sanity: input must look like a sparse v1 image
    with open(args.sparse_in, "rb") as f:
        magic = struct.unpack("<I", f.read(4))[0]
    if magic != SPARSE_MAGIC:
        die("input is not a sparse image (bad magic)")

    segments = []
    with open(args.sparse_in, "rb") as fin:
        idx = 0
        while True:
            chunk = fin.read(seg_bytes)
            if not chunk:
                break
            name = f"windows-img-part-{idx + 1:03d}.zst"
            out_path = os.path.join(args.out_dir, name)
            # Independent frame per segment: zstd CLI compresses stdin->stdout.
            cmd = ["zstd", "-q", "-f"]
            if args.zstd_level > 19:
                cmd.append("--ultra")  # zstd CLI: levels 20-22 require --ultra
            cmd += [f"-{args.zstd_level}", f"-T{args.threads}", "-o", out_path, "-"]
            proc = subprocess.run(cmd, input=chunk, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if proc.returncode != 0:
                die(f"zstd failed for segment {name} rc={proc.returncode}")
            seg_sha = sha256_file(out_path)
            segments.append({
                "index": idx,
                "file": name,
                "compressed_bytes": os.path.getsize(out_path),
                "uncompressed_bytes": len(chunk),
                "sha256": seg_sha,
            })
            log(f"segment {name}: {len(chunk)} -> {segments[-1]['compressed_bytes']} bytes sha256={seg_sha}")
            idx += 1

    manifest = {
        "format": "caihong-winimg-segments-v1",
        "source": os.path.basename(args.sparse_in),
        "source_bytes": src_size,
        "source_sha256": sha256_file(args.sparse_in),
        "segment_bytes": seg_bytes,
        "segment_count": len(segments),
        "zstd_level": args.zstd_level,
        "total_uncompressed_bytes": src_size,
        "total_compressed_bytes": sum(s["compressed_bytes"] for s in segments),
        "segments": segments,
    }
    mpath = args.manifest or os.path.join(args.out_dir, "manifest.json")
    write_json(mpath, manifest)
    log(f"manifest {mpath}: {len(segments)} segments, "
        f"compressed total {manifest['total_compressed_bytes']} bytes")


if __name__ == "__main__":
    main()
