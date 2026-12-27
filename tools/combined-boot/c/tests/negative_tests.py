#!/usr/bin/env python3
"""合体 C 件守卫负测试（污染件构造 + 调用断言拒绝）。

用法: python3 negative_tests.py <c_binary> <fixture_dir>
7 例：零填充区污染 / AVBf 破坏 / code1 非 B / kernel_size 越界 /
     FD 尺寸错（收紧守卫）/ header_version 非 4 / request 缺 selector。
退出码 0=全部按预期拒绝；1=有漏网。
"""
import os
import struct
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))


def run(c_bin, *args):
    # bytes 捕获 + UTF-8 解码：Windows 宿主 locale(CP936) 会毁掉中文守卫消息匹配
    p = subprocess.run([c_bin, *args], capture_output=True)
    err = (p.stderr or b"").decode("utf-8", "replace")
    return p.returncode, err


def main(c_bin, fix):
    with open(os.path.join(fix, "stock.img"), "rb") as f:
        stock = f.read()
    fd = os.path.join(fix, "fd.bin")
    shim = os.path.join(fix, "shim.bin")
    sel = os.path.join(fix, "selector.bin")
    tmp = tempfile.mkdtemp(prefix="combine-neg-")
    fails = []

    # 短 FD 件（FD 尺寸守卫）
    short_fd = os.path.join(tmp, "short_fd.bin")
    with open(short_fd, "wb") as f:
        f.write(b"\xAB" * 0x100000)

    def case(name, blob, expect_sub, extra=(), mode="append"):
        p = os.path.join(tmp, name + ".img")
        with open(p, "wb") as f:
            f.write(blob)
        rc, err = run(c_bin, mode, "--stock", p, "--fd", fd, "--shim", shim,
                      "--seq", "1", "--protocol", "chsb2", "--expect-sha256", "",
                      "--out", os.path.join(tmp, name + ".out"), *extra)
        if rc == 0 or expect_sub not in err:
            fails.append((name, rc, expect_sub, err.strip()[:120]))

    # 1) 零填充区污染（0x300000 在 pad 区内）
    b = bytearray(stock)
    b[0x300000] = 0xFF
    case("pad_dirty", bytes(b), "零填充区")
    # 2) AVBf footer 破坏
    b = bytearray(stock)
    b[-64] = ord("X")
    case("footer_bad", bytes(b), "AVBf")
    # 3) code1 非 B 指令
    b = bytearray(stock)
    struct.pack_into("<I", b, 4096 + 4, 0x00000000)
    case("code1_not_b", bytes(b), "B 指令")
    # 4) kernel_size 越界
    b = bytearray(stock)
    struct.pack_into("<I", b, 8, 0xFFFFFF00)
    case("ks_oob", bytes(b), "越界")
    # 5) FD 尺寸错（收紧守卫）
    rc, err = run(c_bin, "append", "--stock", os.path.join(fix, "stock.img"),
                  "--fd", short_fd, "--shim", shim, "--seq", "1",
                  "--protocol", "chsb2", "--expect-sha256", "",
                  "--out", os.path.join(tmp, "fd.out"))
    if rc == 0 or "FD 尺寸" not in err:
        fails.append(("fd_short", rc, "FD 尺寸", err.strip()[:120]))
    # 6) header_version 非 4
    b = bytearray(stock)
    struct.pack_into("<I", b, 40, 3)
    case("hv3", bytes(b), "v4")
    # 7) request 模式缺 selector 拒
    rc, err = run(c_bin, "request", "--stock", os.path.join(fix, "stock.img"),
                  "--fd", fd, "--shim", shim, "--seq", "1", "--protocol", "chsb2",
                  "--expect-sha256", "", "--out", os.path.join(tmp, "nosel.out"))
    if rc == 0 or "selector" not in err.lower():
        fails.append(("no_selector", rc, "selector", err.strip()[:120]))

    if fails:
        for f in fails:
            print("NEG_FAIL", f)
        sys.exit(1)
    print("NEGATIVE_PASS 7 cases")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
