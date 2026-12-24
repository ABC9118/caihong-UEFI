#!/usr/bin/env python3
"""Encode a raw file (the NTFS volume image) into Android sparse v1 format.

Streaming design (O(1) memory): blocks are classified and emitted incrementally;
raw blocks coalesce into multi-block RAW chunks (cap 1024 blocks = 4 MiB);
the file header is written with total_chunks=0 and patched via seek-back at
the end. A 149.7 GiB virtual volume never resides in memory.

Classification:
- hole (SEEK_HOLE/SEEK_DATA fast path) -> DONTCARE (zero output bytes)
- all-zero block -> FILL (4-byte pattern)
- otherwise -> RAW

The NTFS structural metadata (backup boot sector at volume end, $MFTMirr,
$Bitmap...) is non-zero and is therefore emitted as RAW — don't-care never
skips structural sectors, so a full-partition image is flash-safe.

Encoder contract consumed by sparseflash.c / simg2img.py / verify_sparse.py:
RAW chunks may carry multiple blocks; FILL/DONTCARE carry n_blocks in the
chunk_sz field; chunk header = u16 type + u16 blocks + u32 total_sz (8 bytes).

Usage: img2simg.py <in.raw> <out.sparse> [stats.json]
"""

import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import (
    CHUNK_TYPE_DONTCARE,
    CHUNK_TYPE_FILL,
    CHUNK_TYPE_RAW,
    SPARSE_BLOCK,
    SPARSE_CHUNK_HDR_SZ,
    check_ntfs_4kn_bp,
    die,
    log,
    sha256_file,
    sparse_chunk_header,
    sparse_file_header,
    write_json,
)

SEEK_DATA, SEEK_HOLE = 3, 4
RAW_COALESCE_BLOCKS = 1024  # 4 MiB per RAW chunk cap
# FILL/DONTCARE merge cap: the chunk header carries n_blocks in a u16 field
# (sparse v1 compact 8-byte header shared with sparseflash.c / simg2img.py /
# verify_sparse.py). A 149.7 GiB volume has multi-million-block holes; without
# this cap the first big DONTCARE range overflows struct.pack("<H") (CI run
# 51565918688: "struct.error: 'H' format requires 0 <= number <= 65535").
NONRAW_COALESCE_BLOCKS = 65535


class Emitter:
    def __init__(self, out):
        self.out = out
        self.chunks = 0
        self.pending = None  # (kind, count, raw_blocks_list)

    def flush(self):
        if self.pending is None:
            return
        kind, n, raws = self.pending
        if kind == CHUNK_TYPE_RAW:
            self.out.write(sparse_chunk_header(kind, n, SPARSE_CHUNK_HDR_SZ + n * SPARSE_BLOCK))
            for b in raws:
                self.out.write(b)
        elif kind == CHUNK_TYPE_FILL:
            self.out.write(sparse_chunk_header(kind, n, SPARSE_CHUNK_HDR_SZ + 4))
            self.out.write(b"\x00\x00\x00\x00")
        else:
            self.out.write(sparse_chunk_header(kind, n, SPARSE_CHUNK_HDR_SZ))
        self.chunks += 1
        self.pending = None

    def feed(self, kind, buf=None):
        if kind == CHUNK_TYPE_RAW:
            if (self.pending and self.pending[0] == CHUNK_TYPE_RAW
                    and self.pending[1] < RAW_COALESCE_BLOCKS):
                self.pending[1] += 1
                self.pending[2].append(buf)
            else:
                self.flush()
                self.pending = [CHUNK_TYPE_RAW, 1, [buf]]
        else:
            k = CHUNK_TYPE_FILL if kind == "zero" else CHUNK_TYPE_DONTCARE
            if (self.pending and self.pending[0] == k
                    and self.pending[1] < NONRAW_COALESCE_BLOCKS):
                self.pending[1] += 1
            else:
                self.flush()
                self.pending = [k, 1, None]


def main() -> None:
    if len(sys.argv) < 3:
        die("usage: img2simg.py <in.raw> <out.sparse> [stats.json]")
    in_path, out_path = sys.argv[1], sys.argv[2]
    stats_path = sys.argv[3] if len(sys.argv) > 3 else None

    # The input is the NTFS volume image: enforce the 4Kn BPB guard up front.
    check_ntfs_4kn_bp(in_path)

    total = os.path.getsize(in_path)
    if total == 0 or total % SPARSE_BLOCK:
        die(f"input size {total} is not a positive multiple of {SPARSE_BLOCK}")
    nblocks = total // SPARSE_BLOCK

    stats = {"virtual_bytes": total, "hole_blocks": 0, "zero_blocks": 0,
             "data_blocks": 0}

    with open(in_path, "rb") as fin, open(out_path, "wb") as out:
        # placeholder header; total_chunks patched at the end
        out.write(sparse_file_header(0, nblocks, total))
        em = Emitter(out)
        fd = fin.fileno()

        fast = True
        try:
            os.lseek(fd, 0, SEEK_DATA)
            os.lseek(fd, 0, SEEK_HOLE)
        except (AttributeError, OSError):
            fast = False

        if not fast:
            log("SEEK_HOLE unavailable — sequential classification fallback")
            for _ in range(nblocks):
                buf = fin.read(SPARSE_BLOCK)
                if len(buf) != SPARSE_BLOCK:
                    die("short read in fallback scan")
                if buf.count(0) == SPARSE_BLOCK:
                    stats["zero_blocks"] += 1
                    em.feed("zero")
                else:
                    stats["data_blocks"] += 1
                    em.feed(CHUNK_TYPE_RAW, buf)
        else:
            pos = 0
            while pos < total:
                try:
                    data_off = os.lseek(fd, pos, SEEK_DATA)
                except OSError:
                    data_off = total
                if data_off > pos:
                    n = (data_off - pos) // SPARSE_BLOCK
                    stats["hole_blocks"] += n
                    for _ in range(n):
                        em.feed(CHUNK_TYPE_DONTCARE)
                    pos = data_off
                    if pos >= total:
                        break
                try:
                    hole_off = os.lseek(fd, pos, SEEK_HOLE)
                except OSError:
                    hole_off = total
                region_end = min(hole_off, total)
                while pos < region_end:
                    # pread, not the buffered reader: the SEEK_DATA/SEEK_HOLE
                    # probes move the shared fd position, so a buffered
                    # fin.read() refills from the wrong offset (CI run
                    # 51550788192: short read at the final data block).
                    buf = os.pread(fd, SPARSE_BLOCK, pos)
                    if len(buf) != SPARSE_BLOCK:
                        die(f"short read at {pos}")
                    if buf.count(0) == SPARSE_BLOCK:
                        stats["zero_blocks"] += 1
                        em.feed("zero")
                    else:
                        stats["data_blocks"] += 1
                        em.feed(CHUNK_TYPE_RAW, buf)
                    pos += SPARSE_BLOCK
        em.flush()
        # patch total_chunks into the placeholder header
        out.seek(20)
        out.write(struct.pack("<I", em.chunks))
        out.flush()
        os.fsync(out.fileno())

    stats["total_chunks"] = em.chunks
    stats["data_bytes"] = stats["data_blocks"] * SPARSE_BLOCK
    stats["out_path"] = out_path
    stats["out_bytes"] = os.path.getsize(out_path)
    stats["out_sha256"] = sha256_file(out_path)
    log(f"wrote {out_path}: {stats['out_bytes']} bytes, {em.chunks} chunks, "
        f"holes={stats['hole_blocks']} zeros={stats['zero_blocks']} data={stats['data_blocks']}")
    if stats_path:
        write_json(stats_path, stats)


if __name__ == "__main__":
    main()
