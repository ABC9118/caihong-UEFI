#!/usr/bin/env python3
"""gptwrite CI self-test (x86-64 host) + v2 layout unit checks.

Builds a synthetic 4Kn GPT disk fixture (regular file, 256 MiB), then drives
the x86 gptwrite binary through: --info / --backup / rename / --apply
--dry-run (zero writes) / --apply --force / independent python CRC
re-verification / --remove / --restore byte-identical round-trip / guard
refusals. Also unit-tests common.build_partition_layout (integer GB math)
and parse_gb_int.

Usage:
    python3 gptwrite_selftest.py <gptwrite-binary> [--keep-temp]

Exit 0 = all gates passed. Runs in the build job BEFORE the ISO download
(fail-fast self-test section).
"""
import os
import struct
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import GB, build_partition_layout, parse_gb_int  # noqa: E402

SECTOR = 4096
DISK_LBAS = 65536  # 256 MiB fixture
BACKUP_BYTES = 10 * 1024 * 1024
TYPE_ESP = bytes.fromhex("28732ac11ff8d211ba4b00a0c93ec93b")
TYPE_MSDATA = bytes.fromhex("a2a0d0ebe5b9334487c068b6b72699c7")
TYPE_LINUXFS = bytes.fromhex("0fc63daf848347728e793d69d8477de4")


def crc32(data: bytes) -> int:
    import zlib
    return zlib.crc32(data) & 0xFFFFFFFF


def make_gpt_fixtures(path: str, userdata_last: int):
    """Craft a protective-MBR + GPT file fixture (esp/windows/userdata)."""
    img = bytearray(DISK_LBAS * SECTOR)
    mbr = bytearray(SECTOR)
    mbr[446 + 4] = 0xEE
    mbr[510] = 0x55
    mbr[511] = 0xAA
    img[0:SECTOR] = mbr
    nentries = 128
    entry_size = 128
    entry_lba = 2
    entry_lbas = (nentries * entry_size + SECTOR - 1) // SECTOR
    last_lba = DISK_LBAS - 1

    def guid_mixed(text: str) -> bytes:
        hexs = text.replace("-", "")
        d1 = int(hexs[0:8], 16)
        d2 = int(hexs[8:12], 16)
        d3 = int(hexs[12:16], 16)
        rest = bytes.fromhex(hexs[16:32])
        return struct.pack("<IHH", d1, d2, d3) + rest

    def name_u16(s: str) -> bytes:
        b = s.encode("utf-16-le")
        return b + b"\x00" * (72 - len(b))

    def mk_entry(typeguid, first, last, name):
        e = bytearray(128)
        e[0:16] = typeguid
        e[16:32] = guid_mixed("00000000-0000-4000-8000-000000000000")
        struct.pack_into("<Q", e, 32, first)
        struct.pack_into("<Q", e, 40, last)
        e[56:128] = name_u16(name)
        return bytes(e)

    entries = [
        mk_entry(TYPE_ESP, 2048, 4095, "esp"),
        mk_entry(TYPE_MSDATA, 4096, 24575, "windows"),
        mk_entry(TYPE_LINUXFS, 24576, userdata_last, "userdata"),
    ]
    ent_buf = bytearray(nentries * entry_size)
    for i, e in enumerate(entries):
        ent_buf[i * entry_size:(i + 1) * entry_size] = e
    img[entry_lba * SECTOR:entry_lba * SECTOR + len(ent_buf)] = ent_buf

    hdr = bytearray(92)
    hdr[0:8] = b"EFI PART"
    struct.pack_into("<I", hdr, 8, 0x00010000)
    struct.pack_into("<I", hdr, 12, 92)
    struct.pack_into("<I", hdr, 16, 0)
    struct.pack_into("<I", hdr, 20, 0)
    struct.pack_into("<Q", hdr, 24, 1)
    struct.pack_into("<Q", hdr, 32, last_lba)
    struct.pack_into("<Q", hdr, 40, 34)
    struct.pack_into("<Q", hdr, 48, last_lba - 33)
    hdr[56:72] = guid_mixed("11223344-5566-7788-99aa-bbccddeeff00")
    struct.pack_into("<Q", hdr, 72, entry_lba)
    struct.pack_into("<I", hdr, 80, nentries)
    struct.pack_into("<I", hdr, 84, entry_size)
    struct.pack_into("<I", hdr, 88, crc32(bytes(ent_buf)))
    struct.pack_into("<I", hdr, 16, 0)  # CRC field zeroed during compute (GPT spec)
    struct.pack_into("<I", hdr, 16, crc32(bytes(hdr)))
    blk = bytearray(SECTOR)
    blk[0:92] = hdr
    img[SECTOR:2 * SECTOR] = blk
    bk_entries_lba = last_lba - entry_lbas
    img[bk_entries_lba * SECTOR:last_lba * SECTOR] = ent_buf
    bkh = bytearray(hdr)
    struct.pack_into("<Q", bkh, 24, last_lba)
    struct.pack_into("<Q", bkh, 32, 1)
    struct.pack_into("<Q", bkh, 72, bk_entries_lba)
    struct.pack_into("<I", bkh, 16, 0)
    struct.pack_into("<I", bkh, 16, crc32(bytes(bkh)))
    bblk = bytearray(SECTOR)
    bblk[0:92] = bkh
    img[last_lba * SECTOR:(last_lba + 1) * SECTOR] = bblk
    with open(path, "wb") as f:
        f.write(img)
    return entries


def run(binary, *args, expect=0):
    r = subprocess.run([binary, *args], capture_output=True, text=True)
    if r.returncode != expect:
        print(r.stdout)
        print(r.stderr)
        raise SystemExit(f"SELFTEST FAIL: {' '.join(args)} exit={r.returncode} (expect {expect})")
    return r.stdout


def parse_info(text):
    out = {}
    for line in text.splitlines():
        if line.startswith("disk="):
            for kv in line.split():
                if "=" in kv:
                    k, v = kv.split("=", 1)
                    out[k] = v
        elif line.startswith("entry:"):
            d = {}
            for kv in line.split():
                if "=" in kv:
                    k, v = kv.split("=", 1)
                    d[k] = v
            out["entry:name=" + d.get("name", "?")] = d
    return out


def verify_crcs(path):
    """Independent GPT CRC verification (does not trust gptwrite)."""
    with open(path, "rb") as f:
        img = f.read()
    hdr = bytearray(img[SECTOR:SECTOR + 92])
    stored = struct.unpack_from("<I", hdr, 16)[0]
    hdr[16:20] = b"\x00\x00\x00\x00"
    assert crc32(bytes(hdr)) == stored, "primary header CRC"
    entry_lba = struct.unpack_from("<Q", hdr, 72)[0]
    n = struct.unpack_from("<I", hdr, 80)[0]
    esz = struct.unpack_from("<I", hdr, 84)[0]
    ent = img[entry_lba * SECTOR: entry_lba * SECTOR + n * esz]
    assert crc32(ent) == struct.unpack_from("<I", hdr, 88)[0], "primary entries CRC"
    last_lba = len(img) // SECTOR - 1
    bkh = bytearray(img[last_lba * SECTOR:last_lba * SECTOR + 92])
    assert bkh[0:8] == b"EFI PART", "backup header sig"
    bstored = struct.unpack_from("<I", bkh, 16)[0]
    bkh[16:20] = b"\x00\x00\x00\x00"
    assert crc32(bytes(bkh)) == bstored, "backup header CRC"
    bk_lba = struct.unpack_from("<Q", bkh, 72)[0]
    bent = img[bk_lba * SECTOR: bk_lba * SECTOR + n * esz]
    assert crc32(bent) == struct.unpack_from("<I", bkh, 88)[0], "backup entries CRC"
    assert bent == ent, "backup entries != primary entries"
    return True


def main() -> None:
    binary = sys.argv[1] if len(sys.argv) > 1 else "work/gptwrite-x86"
    keep = "--keep-temp" in sys.argv
    tmp = tempfile.mkdtemp(prefix="gptwrite-selftest-")
    disk = os.path.join(tmp, "disk.img")

    print("== layout unit checks (common.py) ==")
    lay = build_partition_layout(150)
    assert lay["esp_gb"] == 1 and lay["windows_gb"] == 149
    assert lay["windows_bytes"] == 149 * GB and lay["esp_bytes"] == GB
    assert lay["windows_bytes"] % GB == 0 and lay["windows_bytes"] % SECTOR == 0
    try:
        build_partition_layout(63)
        raise SystemExit("SELFTEST FAIL: 63 should be rejected")
    except ValueError:
        pass
    try:
        build_partition_layout("12.5")
        raise SystemExit("SELFTEST FAIL: 12.5 should be rejected")
    except ValueError:
        pass
    try:
        parse_gb_int("12.5")
        raise SystemExit("SELFTEST FAIL: parse_gb_int(12.5) should fail")
    except ValueError:
        pass
    print("layout unit checks OK")

    print("== fixture: 256MiB 4Kn GPT (esp/windows/userdata) ==")
    ud_last = 60000
    make_gpt_fixtures(disk, ud_last)

    out = run(binary, "--info", disk)
    info = parse_info(out)
    assert info["sector_bytes"] == "4096", info
    ud = info["entry:name=userdata"]
    assert int(ud["size_bytes"]) == (ud_last - 24576 + 1) * SECTOR, ud
    print("--info OK: userdata", ud["size_bytes"], "bytes, node field present:", "node=" in out)

    run(binary, "--backup", disk, os.path.join(tmp, "head.bin"), os.path.join(tmp, "tail.bin"))
    assert os.path.getsize(os.path.join(tmp, "head.bin")) == BACKUP_BYTES
    assert os.path.getsize(os.path.join(tmp, "tail.bin")) == BACKUP_BYTES
    before_backup = open(disk, "rb").read()  # snapshot at backup time (restore-identity target)
    print("--backup OK (head+tail 10MiB each)")

    # rename legacy first (mirrors the flash flow: disambiguate before apply)
    out = run(binary, "--rename", disk, "esp", "esp-legacy", "--force")
    assert "rename OK" in out, out
    out = run(binary, "--rename", disk, "windows", "windows-legacy", "--force")
    assert "rename OK" in out, out
    verify_crcs(disk)
    print("--rename OK (esp->esp-legacy, windows->windows-legacy, CRCs verified)")

    # dry-run: zero writes
    before = open(disk, "rb").read()
    out = run(binary, "--apply", disk, "--shrink", "userdata", "40191",
              "--add", "esp", "esp", str(8 * 1024 * 1024),
              "--add", "windows", "msdata", str(16 * 1024 * 1024),
              "--dry-run")
    assert "DRY RUN OK" in out, out
    assert open(disk, "rb").read() == before, "dry-run must not write"
    print("--apply --dry-run OK (table printed, zero writes)")

    # real apply: userdata 24576..60000 -> 24576..40191; esp @40192 (8MiB);
    # windows @42240 (16MiB); 1MiB-aligned (256 LBAs at 4Kn)
    out = run(binary, "--apply", disk, "--shrink", "userdata", "40191",
              "--add", "esp", "esp", str(8 * 1024 * 1024),
              "--add", "windows", "msdata", str(16 * 1024 * 1024),
              "--force")
    assert "apply OK" in out, out
    verify_crcs(disk)
    info2 = parse_info(run(binary, "--info", disk))
    ud2 = info2["entry:name=userdata"]
    assert int(ud2["last_lba"]) == 40191, ud2
    esp2 = info2["entry:name=esp"]
    win2 = info2["entry:name=windows"]
    assert int(esp2["size_bytes"]) == 8 * 1024 * 1024, esp2
    assert int(win2["size_bytes"]) == 16 * 1024 * 1024, win2
    assert int(esp2["first_lba"]) == 40192, esp2
    assert int(win2["first_lba"]) == 42240, win2
    assert int(win2["last_lba"]) == 46335, win2
    assert info2["entry:name=esp-legacy"]["size_bytes"] == str(2048 * SECTOR)
    assert info2["entry:name=windows-legacy"]["size_bytes"] == str(20480 * SECTOR)
    print("--apply --force OK (shrink+add placement/alignment/sizes verified, CRCs recomputed)")

    # overlap guard: shrink to 39935 (valid), but add spanning 39936..60415
    # overlaps esp@40192 -> must be refused before any write
    run(binary, "--apply", disk, "--shrink", "userdata", "39935",
        "--add", "x", "msdata", str(20480 * SECTOR), expect=2)
    verify_crcs(disk)  # refused apply must not have written anything
    print("overlap guard OK (refused, table untouched)")

    # rename / remove
    out = run(binary, "--rename", disk, "esp", "esp-old", "--force")
    assert "rename OK" in out, out
    verify_crcs(disk)
    out = run(binary, "--remove", disk, "esp-old", "--force")
    assert "remove OK" in out, out
    verify_crcs(disk)
    info3 = parse_info(run(binary, "--info", disk))
    assert "entry:name=esp-old" not in info3
    print("--rename/--remove OK")

    # restore round-trip: byte-identical to backup-time state (pre-rename,
    # pre-apply — rename/apply/remove writes all land inside the head+tail
    # 10MiB spans, so --restore reproduces them byte-for-byte)
    run(binary, "--restore", disk, os.path.join(tmp, "head.bin"),
        os.path.join(tmp, "tail.bin"), "--force")
    after = open(disk, "rb").read()
    assert after == before_backup, "restore must return the fixture byte-for-byte (backup-time state)"
    print("--restore OK (byte-identical round-trip)")

    # guard: apply without --force/--dry-run refused (exit 2)
    run(binary, "--apply", disk, "--shrink", "userdata", "40191",
        "--add", "esp", "esp", str(8 * 1024 * 1024), expect=2)
    print("guard OK (apply without --force/--dry-run refused)")

    if not keep:
        import shutil
        shutil.rmtree(tmp, ignore_errors=True)
    print("GPTWRITE_SELFTEST_ALL_OK")


if __name__ == "__main__":
    main()
