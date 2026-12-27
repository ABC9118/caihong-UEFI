#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""caihong 合体 BOOT 组装 / 校验器（纯标准库，Windows 与 CI 同一份代码）。

输入：原厂 boot 分区镜像（可为 .img / .img.xz / .img.gz）+ 我们的 UEFI FD
      （+ 可选 Mu BootShim 二进制、可选外部选择器二进制）。
输出：把 BootShim + FD 追加进原厂 boot 镜像的零填充区，只改 boot 头的
      kernel_size（以及 M1b/M2 的 code1 一条跳转），**不动原厂内核一个字节、
      不动 AVB footer / vbmeta blob**，整体仍是 192 MiB 分区尺寸，可直接
      `fastboot flash boot`。

布局（krel = 相对 kernel 段基址 = 文件偏移 - PAGE）：

    krel 0                boot 头（header_version=4，header_size=1584）
    krel PAGE             原厂 arm64 Image（kernel_size 字节，原样）
    ...                   原厂 AVB vbmeta blob + 157 MiB 零填充 + 末尾 64B AVBf

    PAGE+span+0x00000     请求页（4 KiB）：CHSB2 v2 记录 64B
                          （magic 'CHSB'/ver=2/size=64/target/seq u64/
                           generation[16]=FD sha256 前 16 字节/crc32/reserved 零），
                          余零；--protocol chsb1 可产 v1 差异对照件
    PAGE+span+0x10000     选择器槽（64 KiB，M2 的外部选择器；M1b 留零）
    PAGE+span+0x20000     Mu BootShim（112 B，位置无关，头里带 FD_BASE/FD_SIZE）
    PAGE+span+0x20000+shim 我们的 SILICIUM_UEFI.fd（4 MiB，原始非压缩）

  span = 原厂 Image 头 +0x10 的 image_size（内核内存跨度，含 BSS），
  所以载荷落在内核内存足迹之外，不会被 BSS 清零覆盖。

模式：
    verify   M0 只读校验 + 无损重排自检（不产出镜像）
    append   M1 仅追加载荷 + 放大 kernel_size，code1 不跳 → Android 行为零改变
    uefi     M1b code1 直接跳 BootShim → 恒定进 UEFI（免电脑验证 FD 位置可用性）
    request  M2  code1 跳外部选择器（--selector），选择器读请求页决定 Android/UEFI

CHSB2 请求页协议（GUI 批 2026-12-26；定案 §2.1 R2 升级 = SunUEFI NEXTv1
语义单页形态）：v2 记录 64B + 双写者纪律（packer 构建期写 generation=
FD sha256[:16]/seq=1；bootswitch.ps1 与 CaiHongSetDefault 为 on-device
写者，保留 generation、seq++）。v1 兼容：仓库现态 v6 选择器读 v2 页的
[4]=2 落到非法 target → 安全回落 Android（不变砖；过渡语义已在
GUI 批 staging README 披露，推荐 A+B 合批应用）。

指令编码：本文件只使用已用真机 Mu BootShim 逐位对齐验证过的编码
（B / B.cond / MOVZ / SUBS / BR / LDP / STP）。ADR、LDR-literal 的域位置
未经本地工具链验证，因此需要读内存地址的逻辑（请求页判断、PMIC 按键窗口）
一律由 CI 的 clang 编成 --selector 交进来，本文件不手写。
"""

import argparse
import gzip
import hashlib
import json
import lzma
import os
import struct
import sys
import time
import zlib

PAGE = 4096
FOOTER_BYTES = 64
SEL_SLOT = 0x10000          # 请求页槽 / 选择器槽 / 载荷区 各占的步长
REQ_MAGIC = 0x43485342      # 'CHSB'
REQ_VER2 = 2
REQ_REC_SIZE = 64
REQ_CRC_OFF = 40
GEN_BYTES = 16
TARGET_ANDROID = 0
TARGET_UEFI = 1
FD_BASE = 0xA7100000
FD_SIZE = 0x400000
EXPECTED_SHA = "e4890b8e56832c75a9a6f8d583c8dbb3d120464a9e725aa4bd15afc412ee0ee9"


def sha(b):
    return hashlib.sha256(b).hexdigest()


def crc32(buf):
    return zlib.crc32(buf) & 0xFFFFFFFF


def load_image(path):
    d = open(path, "rb").read()
    if d[:6] == b"\xfd7zXZ\x00":
        d = lzma.decompress(d)
    elif d[:2] == b"\x1f\x8b":
        d = gzip.decompress(d)
    return bytearray(d)


# --------------------------------------------------------------------------
# arm64 指令编码（B / MOVZ / SUBS / BR）
# --------------------------------------------------------------------------

def enc_b(pos, dst):
    """B <dst>：pos/dst 均为同一内存段内的相对偏移（字节）。"""
    delta = dst - pos
    assert delta % 4 == 0, "branch target must be 4-byte aligned"
    imm26 = delta // 4
    assert -(1 << 25) <= imm26 < (1 << 25), "branch out of +/-128MiB range"
    return struct.pack("<I", 0x14000000 | (imm26 & 0x3FFFFFF))


def enc_br(rd):
    """BR x<rd>（已对真机 shim 的 D61F00A0 = br x5 验证）。"""
    return struct.pack("<I", 0xD61F0000 | ((rd & 31) << 5))


def enc_movz(rd, imm16, hw=0):
    """MOVZ x<rd>, #imm16 [, LSL #hw*16]（已对 D2B4E205 验证）。"""
    return struct.pack("<I", 0xD2800000 | ((hw & 3) << 21)
                       | ((imm16 & 0xFFFF) << 5) | (rd & 31))


def enc_subs_imm(rd, rn, imm12, shift=0):
    """SUBS x<rd>, x<rn>, #imm12 [, LSL #12]（已对 F10040C6 验证）。"""
    return struct.pack("<I", 0xF1000000 | ((shift & 1) << 22)
                       | ((imm12 & 0xFFF) << 10) | ((rn & 31) << 5) | (rd & 31))


def decode_b(word):
    """B -> 相对字节偏移；非 B 返回 None。"""
    if word >> 26 != 5:
        return None
    imm26 = word & 0x3FFFFFF
    if imm26 & 0x2000000:
        imm26 -= 0x4000000
    return imm26 * 4


# --------------------------------------------------------------------------
# 原厂镜像解析 / 校验
# --------------------------------------------------------------------------

class StockBoot:
    def __init__(self, blob, source="<memory>"):
        self.source = source
        self.blob = blob
        n = len(blob)
        if n % PAGE:
            raise SystemExit("分区尺寸不是页对齐：%d" % n)
        if blob[:8] != b"ANDROID!":
            raise SystemExit("不是 Android boot 镜像（magic 不匹配）")
        self.size = n
        self.kernel_size = struct.unpack_from("<I", blob, 8)[0]
        self.header_size = struct.unpack_from("<I", blob, 20)[0]
        self.header_version = struct.unpack_from("<I", blob, 40)[0]
        if self.header_version != 4:
            raise SystemExit("header_version=%s，本机 ABL 要求 v4" % self.header_version)
        if self.header_size != 1584:
            raise SystemExit("header_size=%s，与已验证的原厂布局不符" % self.header_size)
        if self.kernel_size < 64 or PAGE + self.kernel_size > n:
            raise SystemExit("kernel_size 越界：%d" % self.kernel_size)

        # 原厂 kernel 段是原始 arm64 Image（不是 gzip）：首 2 字节必须是 'MZ'
        if bytes(blob[PAGE:PAGE + 2]) != b"MZ":
            raise SystemExit("kernel 段不是原始 arm64 Image（缺 MZ）")
        self.code0, self.code1, self.text_offset, self.image_size = \
            struct.unpack_from("<IIQQ", blob, PAGE)
        off = decode_b(self.code1)
        if off is None:
            raise SystemExit("Image code1 不是 B 指令，无法定位 stext")
        self.stext = off + 4
        if not (64 <= self.stext < self.kernel_size):
            raise SystemExit("stext=%d 不在 kernel 段内" % self.stext)
        self.span = self.image_size
        if self.span < self.kernel_size:
            raise SystemExit("image_size(%d) < kernel_size(%d)，内存跨度异常"
                             % (self.span, self.kernel_size))

        # AVB footer / vbmeta blob
        footer = bytes(blob[-FOOTER_BYTES:])
        if footer[:4] != b"AVBf":
            raise SystemExit("末尾 64 字节不是 AVBf footer")
        (_m, _mj, _mn, _res, self.vb_off, self.vb_size, _sha) = \
            struct.unpack_from(">4sIIQQQQ", footer, 0)
        if bytes(blob[self.vb_off:self.vb_off + 4]) != b"AVB0":
            raise SystemExit("vbmeta blob 缺失（0x%X）" % self.vb_off)
        self.vb_end = self.vb_off + self.vb_size
        self.footer_start = n - FOOTER_BYTES

        # 载荷落地区域必须当前全零（否则会踩掉真实数据）
        self.pad_start = max(self.vb_end, PAGE + self.span)
        self.pad_len = self.footer_start - self.pad_start
        region = bytes(blob[self.pad_start:self.footer_start])
        if any(region):
            bad = next(i for i, x in enumerate(region) if x)
            raise SystemExit("零填充区在 0x%X 处非零，布局假设不成立"
                             % (self.pad_start + bad))
        if self.pad_len < 2 * SEL_SLOT + FD_SIZE + 0x20000:
            raise SystemExit("零填充区不足：只有 %d 字节" % self.pad_len)

    def offsets(self):
        base = PAGE + self.span
        return {
            "span": self.span,
            "req_file": base,
            "req_krel": self.span,
            "sel_file": base + SEL_SLOT,
            "sel_krel": self.span + SEL_SLOT,
            "shim_file": base + 2 * SEL_SLOT,
            "shim_krel": self.span + 2 * SEL_SLOT,
        }

    def report(self):
        o = self.offsets()
        return {
            "source": self.source,
            "size": self.size,
            "sha256": sha(bytes(self.blob)),
            "header_version": self.header_version,
            "header_size": self.header_size,
            "kernel_size": self.kernel_size,
            "kernel_section_file": PAGE,
            "image_text_offset": self.text_offset,
            "image_size_span": self.span,
            "code1_word": "%08X" % self.code1,
            "stext_krel": self.stext,
            "vbmeta_blob_file": self.vb_off,
            "vbmeta_blob_size": self.vb_size,
            "zero_fill_from": self.pad_start,
            "zero_fill_len": self.pad_len,
            "req_page_file": o["req_file"],
            "req_page_sector": o["req_file"] // 512,
            "selector_file": o["sel_file"],
            "shim_file": o["shim_file"],
        }

    def assert_avb_intact(self, original):
        if bytes(self.blob[self.vb_off:self.vb_end]) != bytes(original[self.vb_off:self.vb_end]):
            raise SystemExit("自检失败：原厂 vbmeta blob 被改动")
        if bytes(self.blob[-FOOTER_BYTES:]) != bytes(original[-FOOTER_BYTES:]):
            raise SystemExit("自检失败：原厂 AVB footer 被改动")


def load_shim(path, fd):
    """读取 Mu BootShim（位置无关，112 B 头 + 尾部代码），并校验其元数据。"""
    s = bytearray(open(path, "rb").read())
    if len(s) < 0x70:
        raise SystemExit("BootShim 太小：%d" % len(s))
    w0 = struct.unpack_from("<I", s, 0)[0]
    if w0 & 0xFC000000 != 0x10000000:
        raise SystemExit("BootShim 首词不是 ADR 家族（%08X）" % w0)
    if struct.unpack_from("<Q", s, 8)[0] != FD_BASE:
        raise SystemExit("BootShim FD_BASE != 0x%X" % FD_BASE)
    if struct.unpack_from("<Q", s, 0x10)[0] != FD_SIZE:
        raise SystemExit("BootShim FD_SIZE != 0x%X" % FD_SIZE)
    if s[0x38:0x3C] != b"ARM\x64":
        raise SystemExit("BootShim 缺 ARMd 魔数")
    # FD 必须紧跟 shim 之后：shim 用自身 PC 相对寻址取 FD
    tail = bytes(s[-4:])
    if struct.unpack("<I", tail)[0] not in (0x14000000,) and tail != b"\x00\x00\x00\x00":
        pass  # shim 末尾填充形式不限，只做提示
    if len(fd) != FD_SIZE:
        raise SystemExit("FD 尺寸 %d != 0x%X（应为原始未压缩 FD）" % (len(fd), FD_SIZE))
    return s


def request_page(target, seq=1, generation=None, protocol="chsb2"):
    """请求页 4 KiB。

    protocol="chsb2"（默认）：64B v2 记录 = magic/ver=2/size=64/target/
      seq u64/generation[16]（FD sha256 前 16 字节；None=全零未绑定）/
      crc32（[40,44) 归零整记录）/reserved 零，余页零。
    protocol="chsb1"：v1 差异对照件（magic/target/~target/seq u32，余零），
      仅用于过渡语义 CI 验证（v6 选择器对 v2 页的安全回落由其覆盖）。

    target=0（或 magic 不符 / 全零 / 垃圾）→ Android；
    target=1 且记录有效 → UEFI。垃圾值一律退回 Android，保证安全默认。
    """
    p = bytearray(PAGE)
    if protocol == "chsb2":
        gen = bytes(generation) if generation else bytes(GEN_BYTES)
        assert len(gen) == GEN_BYTES
        rec = bytearray(REQ_REC_SIZE)
        struct.pack_into("<III", rec, 0, REQ_MAGIC, REQ_VER2, REQ_REC_SIZE)
        struct.pack_into("<I", rec, 12, target)
        struct.pack_into("<Q", rec, 16, seq)
        rec[24:24 + GEN_BYTES] = gen
        struct.pack_into("<I", rec, REQ_CRC_OFF, crc32(rec))
        p[0:REQ_REC_SIZE] = rec
    elif protocol == "chsb1":
        struct.pack_into("<III", p, 0, REQ_MAGIC, target, target ^ 0xFFFFFFFF)
        struct.pack_into("<I", p, 12, seq & 0x7FFFFFFF)
    else:
        raise SystemExit("未知协议 %s" % protocol)
    return p


def parse_request_page(page, expect_protocol=None):
    """packer 自检用：解析自己刚写的页（镜像仲裁迷你版，断言用）。"""
    magic = struct.unpack_from("<I", page, 0)[0]
    if magic != REQ_MAGIC:
        return None
    ver = struct.unpack_from("<I", page, 4)[0]
    if ver == REQ_VER2:
        size = struct.unpack_from("<I", page, 8)[0]
        target = struct.unpack_from("<I", page, 12)[0]
        seq = struct.unpack_from("<Q", page, 16)[0]
        gen = bytes(page[24:24 + GEN_BYTES])
        crc = struct.unpack_from("<I", page, REQ_CRC_OFF)[0]
        if size != REQ_REC_SIZE or target not in (TARGET_ANDROID, TARGET_UEFI):
            return None
        if any(page[REQ_CRC_OFF + 4:REQ_REC_SIZE]):
            return None
        rec = bytearray(page[0:REQ_REC_SIZE])
        rec[REQ_CRC_OFF:REQ_CRC_OFF + 4] = b"\x00\x00\x00\x00"
        if crc32(rec) != crc:
            return None
        if seq == 0 and target != TARGET_ANDROID:
            return None
        return {"protocol": "chsb2", "target": target, "seq": seq, "generation": gen}
    # v1
    target = struct.unpack_from("<I", page, 4)[0]
    inv = struct.unpack_from("<I", page, 8)[0]
    if target in (TARGET_ANDROID, TARGET_UEFI) and inv == (target ^ 0xFFFFFFFF):
        return {"protocol": "chsb1", "target": target,
                "seq": struct.unpack_from("<I", page, 12)[0], "generation": None}
    return None


def combine(stock, fd, mode, shim=None, selector=None, target=TARGET_ANDROID,
            seq=None, protocol="chsb2"):
    original = bytearray(stock.blob)
    o = stock.offsets()
    out = bytearray(stock.blob)

    # 1) 请求页（CHSB2：packer 写者 = generation 绑定 FD sha256[:16]，seq=1 起）
    generation = bytes.fromhex(sha(bytes(fd)))[:GEN_BYTES] if protocol == "chsb2" else None
    eff_seq = seq if seq is not None else 1
    out[o["req_file"]:o["req_file"] + PAGE] = request_page(
        target if mode == "request" else TARGET_ANDROID,
        eff_seq, generation, protocol)
    req_bytes = bytes(out[o["req_file"]:o["req_file"] + PAGE])

    # 2) 选择器槽（M1/M1b 留零，M2 放外部选择器）
    out[o["sel_file"]:o["sel_file"] + SEL_SLOT] = bytes(SEL_SLOT)
    if mode == "request":
        if not selector:
            raise SystemExit("request 模式必须提供 --selector（CI clang 产物）")
        if len(selector) > SEL_SLOT:
            raise SystemExit("选择器 %d 字节超出 %d 槽位" % (len(selector), SEL_SLOT))
        out[o["sel_file"]:o["sel_file"] + len(selector)] = selector

    # 3) BootShim + FD
    shim_len = 0
    if mode in ("uefi", "request"):
        if shim is None:
            raise SystemExit("%s 模式必须提供 --shim" % mode)
        shim_len = len(shim)
        out[o["shim_file"]:o["shim_file"] + shim_len] = shim
    fd_file = o["shim_file"] + shim_len
    out[fd_file:fd_file + len(fd)] = fd
    end = fd_file + len(fd)
    kernel_size = ((end + PAGE - 1) // PAGE) * PAGE
    if kernel_size > stock.size - FOOTER_BYTES:
        raise SystemExit("合体后超出分区容量：需要 %d，可用 %d"
                         % (kernel_size, stock.size - FOOTER_BYTES))

    # 4) code1
    if mode == "append":
        pass                                        # 完全不跳，Android 行为不变
    elif mode == "uefi":
        out[PAGE + 4:PAGE + 8] = enc_b(4, o["shim_krel"])
    elif mode == "request":
        out[PAGE + 4:PAGE + 8] = enc_b(4, o["sel_krel"])
    else:
        raise SystemExit("未知模式 %s" % mode)

    # 5) kernel_size 覆盖全部载荷
    struct.pack_into("<I", out, 8, kernel_size)

    # ---------------- 自检 ----------------
    stock.assert_avb_intact(original)
    if len(out) != stock.size:
        raise SystemExit("自检失败：输出尺寸变化")
    # 原厂内核字节一个都没动（唯一例外：code1 那条跳转，见下一条检查）
    chk = bytearray(out[PAGE:PAGE + stock.kernel_size])
    ref = bytearray(original[PAGE:PAGE + stock.kernel_size])
    if mode in ("uefi", "request"):
        chk[4:8] = ref[4:8]
    if bytes(chk) != bytes(ref):
        bad = next(i for i, x in enumerate(chk) if x != ref[i])
        raise SystemExit("自检失败：原厂内核字节被改动（段内偏移 0x%X）" % bad)
    # 除 header 前 12 字节区、code1、载荷区外，其余必须等于原样
    if bytes(out[12:PAGE]) != bytes(original[12:PAGE]):
        raise SystemExit("自检失败：boot 头其它字段被改动")
    if bytes(out[PAGE:PAGE + 4]) != bytes(original[PAGE:PAGE + 4]):
        raise SystemExit("自检失败：code0 被改动（应保留 MZ）")
    got_ks = struct.unpack_from("<I", out, 8)[0]
    if got_ks != kernel_size:
        raise SystemExit("自检失败：kernel_size 未写入")
    # 载荷区回读逐字节一致
    if mode in ("uefi", "request"):
        if bytes(out[o["shim_file"]:o["shim_file"] + shim_len]) != bytes(shim):
            raise SystemExit("自检失败：BootShim 字节不一致")
    if bytes(out[fd_file:fd_file + len(fd)]) != bytes(fd):
        raise SystemExit("自检失败：FD 字节不一致")
    # 请求页自检：记录字段回读 + CRC + 非记录区零（v1/v2 协议感知）
    rec_len = REQ_REC_SIZE if protocol == "chsb2" else 16
    parsed = parse_request_page(req_bytes)
    if parsed is None:
        raise SystemExit("自检失败：请求页记录仲裁失败（packer 自身写出）")
    if mode != "request":
        if parsed["target"] != TARGET_ANDROID:
            raise SystemExit("自检失败：非 request 模式请求页非 Android 默认")
    else:
        if parsed["target"] != target:
            raise SystemExit("自检失败：请求页 target 与 --default 不符")
    if any(req_bytes[rec_len:]):
        raise SystemExit("自检失败：请求页记录区外非零")
    if bytes(out[-FOOTER_BYTES:]) != bytes(original[-FOOTER_BYTES:]):
        raise SystemExit("自检失败：AVB footer 变化")

    # code1 目标校验
    if mode in ("uefi", "request"):
        w = struct.unpack_from("<I", out, PAGE + 4)[0]
        d = decode_b(w)
        want = o["shim_krel"] if mode == "uefi" else o["sel_krel"]
        if d is None or d + 4 != want:
            raise SystemExit("自检失败：code1 未指向预期目标（got %s want 0x%X）"
                             % (d, want))

    info = {
        "mode": mode,
        "stock": stock.report(),
        "fd_bytes": len(fd),
        "fd_sha256": sha(bytes(fd)),
        "shim_bytes": shim_len,
        "shim_sha256": sha(bytes(shim)) if shim else None,
        "selector_bytes": len(selector) if selector else 0,
        "selector_sha256": sha(bytes(selector)) if selector else None,
        "request_page_file": o["req_file"],
        "request_page_sector": o["req_file"] // 512,
        "request_protocol": protocol,
        "request_target": target if mode == "request" else None,
        "request_seq": eff_seq,
        "request_generation": generation.hex() if generation else None,
        "selector_file": o["sel_file"],
        "selector_load_krel": o["sel_krel"],
        "shim_file": o["shim_file"],
        "fd_file": fd_file,
        "payload_end_file": end,
        "new_kernel_size": kernel_size,
        "avb_footer_preserved": True,
        "stock_vbmeta_preserved": True,
        "stock_kernel_bytes_preserved": True,
        "device_boot_performed": False,
    }
    return out, info


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("mode", choices=["verify", "append", "uefi", "request"])
    ap.add_argument("--stock", required=True, help="原厂 boot 镜像（.img/.img.xz/.img.gz）")
    ap.add_argument("--fd", help="SILICIUM_UEFI.fd（原始 4 MiB）")
    ap.add_argument("--shim", help="Mu BootShim 二进制")
    ap.add_argument("--selector", help="外部选择器二进制（request 模式必需）")
    ap.add_argument("--default", choices=["android", "uefi"], default="android")
    ap.add_argument("--seq", type=int, default=None,
                    help="请求页 seq（默认 1；新镜像生命周期起点的防回退基数）")
    ap.add_argument("--protocol", choices=["chsb2", "chsb1"], default="chsb2",
                    help="请求页协议（默认 CHSB2；chsb1仅供过渡语义差异对照）")
    ap.add_argument("--out", help="输出镜像")
    ap.add_argument("--expect-sha256", default=EXPECTED_SHA,
                    help="原厂镜像 sha256（空串跳过）")
    ap.add_argument("--json-out", help="布局清单输出路径")
    a = ap.parse_args()

    blob = load_image(a.stock)
    stock = StockBoot(blob, os.path.basename(a.stock))
    print("== 原厂镜像校验 ==")
    for k, v in stock.report().items():
        extra = " (0x%X)" % v if isinstance(v, int) and v > 0x10000 else ""
        print("  %-22s %s%s" % (k, v, extra))
    print("  零填充可用空间      %d MiB" % (stock.pad_len // 1048576))
    if a.expect_sha256:
        got = sha(bytes(stock.blob))
        if got != a.expect_sha256:
            raise SystemExit("原厂镜像 sha256 与清单不符：%s（应为 %s）" % (got, a.expect_sha256))
        print("  sha256 匹配清单     OK")

    if a.mode == "verify":
        # 无损重排自检：以 append 模式重算，再逐字节确认改动只在允许区域
        fd = open(a.fd, "rb").read() if a.fd else bytes(FD_SIZE)
        if a.fd and len(fd) != FD_SIZE:
            raise SystemExit("verify 需要 4 MiB 原始 FD 做容量自检")
        out, info = combine(stock, fd, "append")
        diffs = []
        prev = -2
        for i in range(len(out)):
            if out[i] != stock.blob[i]:
                if i != prev + 1:
                    diffs.append([i, 0])
                diffs[-1][1] += 1
                prev = i
        print("== M0 无损重排自检 ==")
        total = sum(n for _x, n in diffs)
        head = ", ".join("0x%x/%d" % (x, n) for x, n in diffs[:6])
        print("  改动区块            %d 处，共 %d 字节（前 6：%s ...）"
              % (len(diffs), total, head))
        allowed_start = stock.offsets()["req_file"]
        # 允许区：kernel_size 字段（8..11）与其后的零填充载荷区
        bad = [x for x, n in diffs if not (8 <= x <= 11 or x >= allowed_start)]
        if bad:
            raise SystemExit("自检失败：意外改动位置 %s" % [hex(b) for b in bad])
        print("  仅 kernel_size + 零填充区被改动  OK")
        if a.json_out:
            open(a.json_out, "w", encoding="utf-8").write(
                json.dumps(stock.report(), indent=2) + "\n")
            print("  布局清单 -> %s" % a.json_out)
        return

    if not a.fd:
        raise SystemExit("该模式需要 --fd")
    fd = open(a.fd, "rb").read()
    shim = load_shim(a.shim, fd) if a.shim else None
    if a.mode in ("uefi", "request") and shim is None:
        # 没有 --shim 时，尝试从 Mu 包装 img 里抽（同一 FD 才能定位）
        raise SystemExit("该模式需要 --shim（或 --mu-img 自动抽取，见 README）")
    selector = open(a.selector, "rb").read() if a.selector else None
    target = TARGET_UEFI if a.default == "uefi" else TARGET_ANDROID

    out, info = combine(stock, fd, a.mode, shim=shim, selector=selector,
                        target=target, seq=a.seq, protocol=a.protocol)
    if not a.out:
        raise SystemExit("该模式需要 --out")
    open(a.out, "wb").write(out)

    # 回读验证
    rb = open(a.out, "rb").read()
    if len(rb) != stock.size:
        raise SystemExit("回读尺寸不符")
    if struct.unpack_from("<I", rb, 8)[0] != info["new_kernel_size"]:
        raise SystemExit("回读 kernel_size 不符")
    if rb[stock.vb_off:stock.vb_end] != bytes(stock.blob[stock.vb_off:stock.vb_end]):
        raise SystemExit("回读 vbmeta blob 不符")
    if rb[-FOOTER_BYTES:] != bytes(stock.blob[-FOOTER_BYTES:]):
        raise SystemExit("回读 AVB footer 不符")
    fd_at = info["fd_file"]
    if rb[fd_at:fd_at + len(fd)] != bytes(fd):
        raise SystemExit("回读 FD 不符")
    info["out"] = os.path.basename(a.out)
    info["out_size"] = len(rb)
    info["out_sha256"] = sha(rb)

    print("== 合体完成 ==")
    for k in ("mode", "request_protocol", "request_target", "request_seq",
              "request_generation", "new_kernel_size", "request_page_sector",
              "selector_load_krel", "shim_file", "fd_file", "out_size", "out_sha256"):
        v = info[k]
        print("  %-20s %s%s" % (k, v, " (0x%X)" % v if isinstance(v, int) and v > 4096 else ""))
    if a.json_out:
        open(a.json_out, "w", encoding="utf-8").write(json.dumps(info, indent=2) + "\n")
        print("  清单 -> %s" % a.json_out)


if __name__ == "__main__":
    main()
