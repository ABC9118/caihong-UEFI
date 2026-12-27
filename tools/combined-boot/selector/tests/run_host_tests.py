#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""选择器 v7 宿主逻辑单测的 Python 侧（GUI 批，2026-12-26）。

make host-test 已跑 C 侧断言（chv_fdt/chv_chsb2）。本脚本补跨语言双证：
  1. packer（combine_caihong_boot.py）request_page v2 产物 ↔ CHSB2 规格
     （Python 镜像仲裁，防 C/packer 漂移）；
  2. v1 兼容页映射；
  3. 撕裂/垃圾页回落 NONE；
  4. Makefile 门控默认值纪律（SEL_FDTGATE/SEL_GRAPHICS=1）；
  5. bootselect.c 引用纪律（v7 模块调用点存在；无 SunUEFI 符号泄漏；
     无 GPL 包含）；
  6) 融合批 #150 形态（cc clobber/keys 变量化/x4-x7 清零/naked hand-asm
     窗体零 bl——v9-v11 修复线注入的 CI 侧背书）。

只在 CI 运行（本机禁构建纪律同样适用于宿主编译——本脚本自身纯标准库，
但被 make host-test 调用的 C 编译在 CI 完成）。
"""
import importlib.util
import re
import sys
import zlib
from pathlib import Path

# MG-R3：importlib 加载 packer 时禁止写字节码缓存到镜像树（files/ 卫生）。
sys.dont_write_bytecode = True

SEL = Path(__file__).resolve().parent.parent          # tools/combined-boot/selector
PACKER = SEL.parent / "combine_caihong_boot.py"

fails = []


def check(name, cond):
    if cond:
        print("PASS %s" % name)
    else:
        fails.append(name)
        print("FAIL %s" % name)


def load_packer():
    spec = importlib.util.spec_from_file_location("combine_caihong_boot", PACKER)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def crc_record(rec):
    """CHSB2 CRC：[40,44) 归零后整 64B IEEE CRC32。"""
    buf = bytearray(rec)
    buf[40:44] = b"\x00\x00\x00\x00"
    return zlib.crc32(buf) & 0xFFFFFFFF


def read_page(page):
    """CHSB2/v1 镜像仲裁（与 chv_chsb2.c 同语义；None=NONE）。"""
    magic = int.from_bytes(page[0:4], "little")
    if magic != 0x43485342:
        return None
    ver = int.from_bytes(page[4:8], "little")
    if ver == 2:
        size = int.from_bytes(page[8:12], "little")
        target = int.from_bytes(page[12:16], "little")
        if size != 64 or target not in (0, 1):
            return None
        if any(page[44:64]):
            return None
        if crc_record(page[0:64]) != int.from_bytes(page[40:44], "little"):
            return None
        seq = int.from_bytes(page[16:24], "little")
        if seq == 0 and target != 0:
            return None
        return ("v2", target, seq, page[24:40])
    # v1 兼容
    target = int.from_bytes(page[4:8], "little")
    inv = int.from_bytes(page[8:12], "little")
    if target in (0, 1) and inv == (target ^ 0xFFFFFFFF):
        return ("v1", target, int.from_bytes(page[12:16], "little"), b"\x00" * 16)
    return None


def main():
    packer = load_packer()

    # 1) packer v2 产物规格（fd sha 前 16 字节作 generation）
    fd_sha = bytes(range(0x10, 0x20))
    page = packer.request_page(1, 7, fd_sha)
    assert len(page) == 4096
    rec = page[0:64]
    check("packer-v2-magic", int.from_bytes(rec[0:4], "little") == 0x43485342)
    check("packer-v2-ver-size", rec[4:8] == (2).to_bytes(4, "little")
          and rec[8:12] == (64).to_bytes(4, "little"))
    check("packer-v2-target-seq", rec[12:16] == (1).to_bytes(4, "little")
          and rec[16:24] == (7).to_bytes(8, "little"))
    check("packer-v2-generation", rec[24:40] == fd_sha)
    check("packer-v2-crc", int.from_bytes(rec[40:44], "little") == crc_record(rec))
    check("packer-v2-reserved-zero", not any(rec[44:64]) and not any(page[64:]))
    check("packer-v2-arbitration", read_page(page) == ("v2", 1, 7, fd_sha))

    # 2) v1 兼容映射（packer --protocol chsb1 差异件由 CI 变体覆盖；这里直接构造）
    v1 = bytearray(4096)
    v1[0:4] = (0x43485342).to_bytes(4, "little")
    v1[4:8] = (1).to_bytes(4, "little")
    v1[8:12] = (0xFFFFFFFE).to_bytes(4, "little")   # ~target for target=1
    v1[12:16] = (0x6b2e51ab).to_bytes(4, "little")
    check("chsb1-compat", read_page(v1) == ("v1", 1, 0x6b2e51ab, b"\x00" * 16))

    # 3) 撕裂/垃圾回落
    torn = bytearray(page)
    torn[20] ^= 0xFF
    check("torn-none", read_page(torn) is None)
    check("zero-none", read_page(bytearray(4096)) is None)
    bad_seq = bytearray(page)
    bad_seq[16:24] = (0).to_bytes(8, "little")  # seq=0 且 target=1
    check("seq0-uefi-rejected", read_page(bad_seq) is None)

    # 4) Makefile 门控默认值
    mk = (SEL / "Makefile").read_text(encoding="utf-8")
    check("makefile-fdtgate-default", re.search(r"SEL_FDTGATE\s*\?=\s*1", mk) is not None)
    check("makefile-graphics-default", re.search(r"SEL_GRAPHICS\s*\?=\s*1", mk) is not None)
    check("makefile-max-bytes", re.search(r"MAX_BYTES\s*\?=\s*65536", mk) is not None)
    check("makefile-host-test", "host-test" in mk)

    # 5) bootselect.c 引用纪律
    bs = (SEL / "bootselect.c").read_text(encoding="utf-8")
    for sym in ("ChvReadRequestPage", "ChvFdtWalk", "ChvPickerChoose",
                "ChvKeysEscapeWindow", "ChvPickerFinish"):
        check("bootselect-uses-" + sym, sym in bs)
    check("bootselect-no-sunuefi-symbols",
          not re.search(r"Piano(Early|Boot|Android|Product)", bs))
    check("bootselect-no-gpl-include",
          not re.search(r"#include\s*<(gpl|GPL)", bs, re.IGNORECASE))
    check("bootselect-v6-invariants", "restore_sp_and_jump" in bs
          and "chv_vectors" in bs and "daifset" in bs)

    # 6) 融合批 #150 形态（v9-v11 修复线注入 GUI 模块化骨架；CI 侧背书）
    check("bootselect-fused-cc-clobber（arm/disarm clobber 声明 cc×2）",
          bs.count('"cc"') >= 2)
    check("bootselect-fused-keys-var（翻转消费变量化）",
          "uint32_t keys = 0;" in bs and "if (keys)" in bs)
    check("bootselect-fused-x47-clear（x4-x7 清零双路径）",
          bs.count("mov x4, xzr") == 2 and bs.count("mov x7, xzr") == 2)
    # 7) 真机挂死修复（融合批 #150 CI 轮 5 根因）：selector_main 改走 AAPCS
    #    形参契约——入口桩已置 x0=ABL 交接 DTB、x1=self，恰为前两个实参寄存
    #    器；原裸读物理寄存器的输出 asm（未声明输入）曾被读者实参装配调度
    #    抢跑，self/DTB 双捕获垃圾 → 分叉 br 垃圾地址 fault 停第一屏（bin
    #    反asm实证）。形参由调用约定承载，prologue 先存后毁，构造性可靠。
    check("bootselect-aapcs-params（selector_main 形参契约）",
          "void selector_main(uint64_t dtb_x0, uintptr_t self_x1)" in bs)
    check("bootselect-no-bare-reg-read（无裸读物理寄存器 asm）",
          '"mov %0, x1"' not in bs and '"mov %0, x0"' not in bs)
    check("bootselect-dtb-param-flow（dtb_x0 流向 4 个分叉/arm asm 实参）",
          bs.count('"r"(dtb_x0)') == 4)
    # 8) #152 配色反转（黑底体系）形态——picker 常量级令牌
    pc = (SEL / "chv_picker.c").read_text(encoding="utf-8")
    check("chv-picker-black-bg（BLACK 常量+无 WHITE 残留）",
          "#define BLACK      0x000000u" in pc and "WHITE" not in pc)
    check("chv-picker-dark-cards（常态/选中卡片深色系）",
          "0x101216u" in pc and "0x14213Du" in pc and "0x1A1E26u" in pc)
    check("chv-picker-rainbow-kept（品牌弧 6 色 palette 保留）",
          "0xE94B3Cu" in pc and "0x7B4FD8u" in pc)
    kc = (SEL / "chv_keys.c").read_text(encoding="utf-8")
    check("chv-keys-naked-window（hand-asm naked 窗体）",
          "__attribute__((naked, noinline)) uint32_t ChvKeysEscapeWindow(void)" in kc)
    wtail = kc[kc.index("ChvKeysEscapeWindow"):]
    check("chv-keys-window-zero-bl（窗体块内零 bl）",
          re.search(r'"bl[ \t%]', wtail) is None)
    check("chv-keys-window-tokens（dmb×2/30000/CNTFRQ/CNTVCT）",
          wtail.count("dmb") >= 2 and "#0x7530" in wtail
          and "cntfrq_el0" in wtail and "cntvct_el0" in wtail)

    if fails:
        print("HOST-TESTS-FAILED: %s" % fails)
        return 1
    print("PY-HOST-TESTS-OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
