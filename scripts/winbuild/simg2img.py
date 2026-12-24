#!/usr/bin/env python3
"""Decode an Android sparse v1 image back to raw (round-trip verification).

Supports RAW / FILL / DONTCARE / CRC32 chunk types. DONTCARE expands to zeros.
Used by CI verification and as the reference decoder for unit tests of
img2simg.py.

Usage: simg2img.py <in.sparse> <out.raw>
"""

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import (
    CHUNK_TYPE_CRC32,
    CHUNK_TYPE_DONTCARE,
    CHUNK_TYPE_FILL,
    CHUNK_TYPE_RAW,
    SPARSE_BLOCK,
    SPARSE_FILE_HDR_SZ,
    SPARSE_MAGIC,
    die,
    log,
)


def main() -> None:
    if len(sys.argv) < 3:
        die("usage: simg2img.py <in.sparse> <out.raw>")
    in_path, out_path = sys.argv[1], sys.argv[2]

    with open(in_path, "rb") as fin, open(out_path, "wb") as fout:
        hdr = fin.read(SPARSE_FILE_HDR_SZ)
        if len(hdr) < SPARSE_FILE_HDR_SZ:
            die("truncated sparse header")
        magic, major, minor, fh_sz, ch_sz, blk_sz, total_blocks, total_chunks, image_size = \
            struct.unpack("<IHHHHIIII", hdr)
        if magic != SPARSE_MAGIC:
            die(f"bad sparse magic {magic:#x}")
        if (major, minor) != (1, 0):
            die(f"unsupported sparse version {major}.{minor}")
        if fh_sz != SPARSE_FILE_HDR_SZ or ch_sz != 8 or blk_sz != SPARSE_BLOCK:
            die(f"unexpected geometry fh={fh_sz} ch={ch_sz} blk={blk_sz}")
        # image_size is u32 and wraps above 4 GiB; total_blocks is authoritative.
        # Trust the advisory field only when it agrees with total_blocks (images
        # below 4 GiB); wrapped/large images skip the advisory size check.
        advisory = (image_size if image_size != 0xFFFFFFFF
                    and image_size == total_blocks * SPARSE_BLOCK else None)
        log(f"sparse v{major}.{minor}: blocks={total_blocks} chunks={total_chunks} "
            f"image_size_field={image_size} advisory={advisory}")

        written_blocks = 0
        zero = b"\x00" * SPARSE_BLOCK
        for i in range(total_chunks):
            ch = fin.read(8)
            if len(ch) < 8:
                die(f"truncated chunk header at chunk {i}")
            ctype, cblocks, ctot = struct.unpack("<HHI", ch)
            if ctype == CHUNK_TYPE_RAW:
                remaining = cblocks * SPARSE_BLOCK
                while remaining:
                    buf = fin.read(min(1 << 22, remaining))
                    if not buf:
                        die(f"raw chunk {i} truncated")
                    fout.write(buf)
                    remaining -= len(buf)
            elif ctype == CHUNK_TYPE_FILL:
                pattern = fin.read(4)
                if len(pattern) != 4:
                    die(f"fill chunk {i} truncated")
                # expand in 1MiB batches
                batch = pattern * (1 << 18)  # 4096*256 = 1MiB of pattern
                remaining = cblocks * SPARSE_BLOCK
                while remaining:
                    n = min(len(batch), remaining)
                    fout.write(batch[:n])
                    remaining -= n
            elif ctype == CHUNK_TYPE_DONTCARE:
                remaining = cblocks * SPARSE_BLOCK
                while remaining:
                    n = min(len(zero), remaining)
                    fout.write(zero)
                    remaining -= n
            elif ctype == CHUNK_TYPE_CRC32:
                fin.read(4)  # skip crc
                continue  # crc chunks carry no blocks
            else:
                die(f"unknown chunk type {ctype:#x} at chunk {i}")
            written_blocks += cblocks
        if written_blocks != total_blocks:
            die(f"block count mismatch: chunks delivered {written_blocks}, header says {total_blocks}")
        expected = total_blocks * SPARSE_BLOCK
        if fout.tell() != expected:
            die(f"size mismatch: wrote {fout.tell()}, blocks say {expected}")
        if advisory is not None and fout.tell() != advisory:
            die(f"advisory image_size mismatch: wrote {fout.tell()}, header says {advisory}")
    log(f"decoded {out_path}: {os.path.getsize(out_path)} bytes")


if __name__ == "__main__":
    main()
