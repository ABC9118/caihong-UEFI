#!/usr/bin/env python3
"""合体 C 件黄金回归 fixture 生成器（假件，非真机件；确定性字节）。

布局严格满足 combine 守卫：header v4/1584、kernel 段 MZ、code1=B stext、
span=1MiB、vbmeta blob 在 kernel 段外（0x90000）、pad 区全零、AVBf/AVB0 齐。
输出：<outdir>/{stock.img,fd.bin,shim.bin,selector.bin,MANIFEST.json}
"""
import hashlib
import json
import os
import struct
import sys

PAGE = 4096
SEL_SLOT = 0x10000
FOOTER = 64
FD_SIZE = 0x400000


def sha(b):
    return hashlib.sha256(b).hexdigest()


def build_stock(total=8 * 1024 * 1024):
    b = bytearray(total)
    b[0:8] = b"ANDROID!"
    struct.pack_into("<I", b, 8, 0x80000)       # kernel_size = 512 KiB（文件段）
    struct.pack_into("<I", b, 20, 1584)         # header_size
    struct.pack_into("<I", b, 40, 4)            # header_version v4
    # Image 头 @PAGE：code0（B 形态+'MZ' 低字）/code1（B stext）/text_offset/image_size
    struct.pack_into("<I", b, PAGE, 0x14005A4D)
    stext_krel = 0x40
    struct.pack_into("<I", b, PAGE + 4, 0x14000000 | ((stext_krel - 4) // 4))
    struct.pack_into("<Q", b, PAGE + 8, 0x80000)
    struct.pack_into("<Q", b, PAGE + 16, 0x100000)   # span=1MiB（含 BSS 延伸 > kernel_size）
    # vbmeta blob：kernel 文件段外、载荷区（PAGE+span=0x101000）前——
    # 真实件同几何（载荷追加自 vb_end 起，不覆盖 blob）
    vb_off, vb_size = 0x90000, 0x1000
    b[vb_off:vb_off + 4] = b"AVB0"
    f = bytearray(64)
    f[0:4] = b"AVBf"
    struct.pack_into(">I", f, 4, 1)
    struct.pack_into(">I", f, 8, 0)
    struct.pack_into(">Q", f, 12, 0)
    struct.pack_into(">Q", f, 20, vb_off)
    struct.pack_into(">Q", f, 28, vb_size)
    b[total - FOOTER:total] = f
    return bytes(b)


def build_shim():
    s = bytearray(112)
    struct.pack_into("<I", s, 0, 0x10000000)    # ADR 家族首词
    struct.pack_into("<Q", s, 8, 0xA7100000)    # FD_BASE
    struct.pack_into("<Q", s, 0x10, 0x400000)   # FD_SIZE
    s[0x38:0x3C] = b"ARM\x64"
    struct.pack_into("<I", s, 108, 0xD61F00A0)  # 尾 16B 内 BR x5
    return bytes(s)


def main(outdir):
    os.makedirs(outdir, exist_ok=True)
    stock = build_stock()
    fd = (b"\xAB\xCD\xEF\x01" * (FD_SIZE // 4))
    shim = build_shim()
    selector = (b"\x5A\xA5" * 512)
    files = {"stock.img": stock, "fd.bin": fd, "shim.bin": shim, "selector.bin": selector}
    man = {"files": {}}
    for name, data in files.items():
        with open(os.path.join(outdir, name), "wb") as f:
            f.write(data)
        man["files"][name] = {"bytes": len(data), "sha256": sha(data)}
    with open(os.path.join(outdir, "MANIFEST.json"), "w", encoding="utf-8") as f:
        json.dump(man, f, indent=2)
        f.write("\n")
    print("fixture ->", outdir)
    for k, v in man["files"].items():
        print("  %-14s %8d B  sha256=%s…" % (k, v["bytes"], v["sha256"][:16]))


if __name__ == "__main__":
    main(sys.argv[1] if len(sys.argv) > 1 else "fixture")
