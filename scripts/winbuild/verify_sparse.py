#!/usr/bin/env python3
"""Verify a sparse image against its source raw volume (streaming round-trip).

CI verification step: decodes the sparse image in memory and compares every
block against the raw volume file, without materializing the decoded volume.
Also used as the unit-test oracle for img2simg.py.

Usage: verify_sparse.py <raw.volume> <sparse.image>
Exit 0 = identical.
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

SEEK_DATA, SEEK_HOLE = 3, 4


def raw_block_iter(path):
    """Yield (block_index, block_bytes) for every block of the raw file.

    SEEK_HOLE fast path expands holes as zero blocks without reading them;
    fallback (Windows hosts / filesystems without hole reporting) reads and
    classifies every block sequentially — same result, slower."""
    total = os.path.getsize(path)
    nblocks = total // SPARSE_BLOCK
    zero = b"\x00" * SPARSE_BLOCK
    with open(path, "rb") as f:
        fd = f.fileno()
        fast = True
        try:
            os.lseek(fd, 0, SEEK_DATA)
            os.lseek(fd, 0, SEEK_HOLE)
        except (AttributeError, OSError):
            fast = False
        if not fast:
            for bi in range(nblocks):
                buf = f.read(SPARSE_BLOCK)
                if len(buf) != SPARSE_BLOCK:
                    die(f"short read at block {bi}")
                yield bi, buf
            return
        pos = 0
        while pos < total:
            try:
                data_off = os.lseek(fd, pos, SEEK_DATA)
            except OSError:
                data_off = total
            hole_end = min(data_off, total)
            while pos < hole_end:
                yield pos // SPARSE_BLOCK, zero
                pos += SPARSE_BLOCK
            if pos >= total:
                break
            try:
                hole_off = os.lseek(fd, pos, SEEK_HOLE)
            except OSError:
                hole_off = total
            data_end = min(hole_off, total)
            while pos < data_end:
                # pread, not the buffered reader: SEEK_DATA/SEEK_HOLE probes
                # move the shared fd position; buffered f.read() would refill
                # from the wrong offset (same bug class as img2simg fast path).
                buf = os.pread(fd, SPARSE_BLOCK, pos)
                if len(buf) != SPARSE_BLOCK:
                    die(f"short read at block {pos // SPARSE_BLOCK}")
                yield pos // SPARSE_BLOCK, buf
                pos += SPARSE_BLOCK
    assert pos == total


def sparse_block_iter(path):
    """Yield (block_index, block_bytes) decoding the sparse image."""
    with open(path, "rb") as f:
        hdr = f.read(SPARSE_FILE_HDR_SZ)
        if len(hdr) < SPARSE_FILE_HDR_SZ:
            die("truncated sparse header")
        magic, major, minor, fh_sz, ch_sz, blk_sz, total_blocks, total_chunks, image_size = \
            struct.unpack("<IHHHHIIII", hdr)
        if magic != SPARSE_MAGIC or (major, minor) != (1, 0):
            die(f"bad sparse header magic={magic:#x} v{major}.{minor}")
        if fh_sz != SPARSE_FILE_HDR_SZ or ch_sz != 8 or blk_sz != SPARSE_BLOCK:
            die(f"bad sparse geometry fh={fh_sz} ch={ch_sz} blk={blk_sz}")
        zero = b"\x00" * SPARSE_BLOCK
        idx = 0
        for _ in range(total_chunks):
            ch = f.read(8)
            if len(ch) < 8:
                die("truncated chunk header")
            ctype, cblocks, ctot = struct.unpack("<HHI", ch)
            if ctype == CHUNK_TYPE_RAW:
                remaining = cblocks * SPARSE_BLOCK
                while remaining:
                    buf = f.read(min(1 << 22, remaining))
                    if not buf:
                        die("raw chunk truncated")
                    n = len(buf) // SPARSE_BLOCK
                    for k in range(n):
                        yield idx + k, buf[k * SPARSE_BLOCK:(k + 1) * SPARSE_BLOCK]
                    remaining -= len(buf)
                idx += cblocks
            elif ctype == CHUNK_TYPE_FILL:
                pattern = f.read(4)
                block = pattern * (SPARSE_BLOCK // 4)
                for k in range(cblocks):
                    yield idx + k, block
                idx += cblocks
            elif ctype == CHUNK_TYPE_DONTCARE:
                for k in range(cblocks):
                    yield idx + k, zero
                idx += cblocks
            elif ctype == CHUNK_TYPE_CRC32:
                f.read(4)
            else:
                die(f"unknown chunk type {ctype:#x}")
        if idx != total_blocks:
            die(f"sparse block count mismatch: delivered {idx}, header {total_blocks}")


def main() -> None:
    if len(sys.argv) < 3:
        die("usage: verify_sparse.py <raw.volume> <sparse.image>")
    raw_path, sparse_path = sys.argv[1], sys.argv[2]
    raw_size = os.path.getsize(raw_path)
    if raw_size % SPARSE_BLOCK:
        die(f"raw size {raw_size} not block aligned")
    nblocks = raw_size // SPARSE_BLOCK

    mismatches = 0
    raw_it = raw_block_iter(raw_path)
    sparse_it = sparse_block_iter(sparse_path)
    checked = 0
    for (ri, rb), (si, sb) in zip(raw_it, sparse_it):
        if ri != si or rb != sb:
            mismatches += 1
            if mismatches <= 5:
                log(f"MISMATCH block {ri} (sparse idx {si})")
        checked += 1
    if checked != nblocks:
        die(f"block count mismatch: verified {checked}, expected {nblocks}")
    if mismatches:
        die(f"VERIFY FAILED: {mismatches} mismatched blocks")
    log(f"VERIFY OK: {nblocks} blocks ({raw_size} bytes) identical")


if __name__ == "__main__":
    main()
