#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""从 Mu-Silicium 的 boot 包装镜像（fastboot boot 用的 .img）里抽出 BootShim。

build-uefi.yml 只产出 `Mu-caihong-diagnostic-<sha>-<target>.img`（kernel 段是
gzip(BootShim + FD)）和 `SILICIUM_UEFI.fd`（原始 4 MiB），BootShim 没有独立
产物。本脚本用 FD 在 gunzip 结果中定位分界，取出前面的 shim 字节并做结构校验，
供 combine_caihong_boot.py 使用。

用法：python extract_mu_shim.py --mu-img Mu-caihong-...img --fd SILICIUM_UEFI.fd --out caihong_bootshim.bin
"""
import argparse
import gzip
import hashlib
import struct
import sys

FD_BASE = 0xA7100000
FD_SIZE = 0x400000


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--mu-img", required=True)
    ap.add_argument("--fd", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--quiet", action="store_true")
    a = ap.parse_args()

    img = open(a.mu_img, "rb").read()
    if img[:8] != b"ANDROID!":
        raise SystemExit("%s 不是 Android boot 镜像" % a.mu_img)
    if struct.unpack_from("<I", img, 40)[0] != 4:
        raise SystemExit("包装镜像 header_version 不是 4")
    ks = struct.unpack_from("<I", img, 8)[0]
    sec = img[4096:4096 + ks]
    if sec[:2] == b"\x1f\x8b":
        payload = gzip.decompress(sec)
    else:
        payload = sec
    fd = open(a.fd, "rb").read()
    if len(fd) != FD_SIZE:
        raise SystemExit("FD 尺寸 %d != %d" % (len(fd), FD_SIZE))

    idx = payload.find(bytes(fd[:4096]))
    if idx <= 0:
        raise SystemExit("在包装镜像里找不到该 FD —— .img 与 .fd 必须来自同一次构建")
    if bytes(payload[idx:idx + FD_SIZE]) != bytes(fd):
        raise SystemExit("FD 尾部不完整（同一次构建的产物却字节不一致）")
    shim = bytearray(payload[:idx])
    if len(shim) < 0x70:
        raise SystemExit("BootShim 过小：%d 字节" % len(shim))
    w0 = struct.unpack_from("<I", shim, 0)[0]
    if w0 & 0xFC000000 != 0x10000000:
        raise SystemExit("BootShim 首词不是 ADR 家族：%08X" % w0)
    off = struct.unpack_from("<I", shim, 4)[0]
    if off >> 26 != 5:
        raise SystemExit("BootShim 第二条不是 B：%08X" % off)
    d = off & 0x3FFFFFF
    if d & 0x2000000:
        d -= 0x4000000
    entry = 4 + d * 4
    if struct.unpack_from("<Q", shim, 8)[0] != FD_BASE:
        raise SystemExit("BootShim FD_BASE 字段异常")
    if struct.unpack_from("<Q", shim, 0x10)[0] != FD_SIZE:
        raise SystemExit("BootShim FD_SIZE 字段异常")
    if shim[0x38:0x3C] != b"ARM\x64":
        raise SystemExit("BootShim 缺 ARM\\x64 魔数")
    if not (0x40 <= entry < len(shim)):
        raise SystemExit("BootShim 入口偏移异常：0x%X" % entry)
    # 尾部 16 字节内必须出现 BR xN（编码 110101 xxxxx...，实测 D61F00A0 = br x5）
    tail = struct.unpack_from("<4I", shim, len(shim) - 16)
    if not any(w >> 26 == 0b110101 for w in tail):
        raise SystemExit("BootShim 尾部未见 BR xN（%s）——拷贝循环结构变化"
                         % " ".join("%08X" % w for w in tail))
    open(a.out, "wb").write(shim)
    if not a.quiet:
        print("BootShim %d 字节 -> %s" % (len(shim), a.out))
        print("  sha256 %s" % hashlib.sha256(shim).hexdigest())
        print("  entry  0x%X（跳过 64 字节头）" % entry)
        print("  FD 起于 shim+%d，shim 与 FD 必须相邻（shim 用自身 PC 相对寻址）" % idx)


if __name__ == "__main__":
    sys.exit(main())
