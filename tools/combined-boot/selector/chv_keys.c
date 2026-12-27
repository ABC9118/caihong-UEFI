/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * caihong 合体 BOOT 选择器 v7 —— SPMI observer 键读取（GUI 批，2026-12-26）。
 * v6（f1199f3）配方的模块提取：常量/读取序列/消抖/守卫逐字保留，行为零变更；
 * 调用点从 bootselect.c 内联改为 ChvKeys* API（picker 与逃逸窗共用）。
 */
#include "chv_keys.h"
#include <stddef.h>   /* freestanding NULL（CI 独立 TU 编译门 round 1 修复；
                       * 本件含无条件 mrs asm = 宿主语法门排除件，盲区由文本
                       * 审查+CI 编译门背书） */

#define ARB_CORE       0x0C400000ULL
#define ARB_CFG        0x0C42D000ULL
#define ARB_OBS        0x0C440000ULL
#define PPID_PON       0x013U        /* PMK8550 PON   (SID 0) */
#define PPID_GPIO6     0x18DU        /* PM8550  GPIO6 (SID 1) */
#define ADDR_PON_RT_STS   0x1310U
#define ADDR_GPIO6_RT_STS 0x8D10U

#define WINDOW_US      3000000ULL    /* 逃逸窗口 ~3s（按 CNTFRQ 折算） */
#define WINDOW_ITERS   30000U        /* 计数器冻结时的轮询硬顶 */
#define HOLD_MIN       3U            /* 连续 3 次读到按下 ≈150ms+ */
#define SPMI_SPIN      400U          /* 单事务自忙等上限 */

static inline uint32_t mmio32(uintptr_t addr)
{
  return *(volatile const uint32_t *)addr;
}

static inline void mmio32_w(uintptr_t addr, uint32_t val)
{
  *(volatile uint32_t *)addr = val;
}

uint64_t ChvCounterFreq(void)
{
  uint64_t freq;
  __asm__ volatile("mrs %0, CNTFRQ_EL0" : "=r"(freq));
  return freq;
}

uint64_t ChvCounterTicks(void)
{
  uint64_t ticks;
  __asm__ volatile("mrs %0, CNTVCT_EL0" : "=r"(ticks));
  return ticks;
}

/* observer 通道一字节 EXT_READL：只写 +0 命令字（+4 保留字段绝不碰），
 * 轮询 +8，读 +0x18。返回 0 成功，-1 事务错，-2 超时。 */
static int spmi_read_byte(uint16_t apid, uint16_t addr, uint8_t *out)
{
  uintptr_t ch = (uintptr_t)(ARB_OBS + 0x20ULL * apid);
  mmio32_w(ch + 0x00, (1u << 27) | ((addr & 0xFFu) << 4)); /* cmd */
  for (uint32_t i = 0; i < SPMI_SPIN; ++i) {
    uint32_t st = mmio32(ch + 0x08);
    if (st & 1u) {
      if (st & 0xEu)
        return -1;                 /* 事务出错 */
      *out = (uint8_t)(mmio32(ch + 0x18) & 0xFFu);
      return 0;
    }
    for (volatile uint32_t d = 0; d < 60u; ++d)
      ;
  }
  return -2;                              /* 超时 */
}

/* PPID -> APID（owner==0 即 AP 持有）。找不到返回 0xFFFF。 */
static uint16_t spmi_find_apid(uint16_t ppid)
{
  uint32_t ver = mmio32((uintptr_t)ARB_CORE);
  uint32_t cnt = mmio32((uintptr_t)ARB_CORE + 4) & 0x7FFu;
  if ((ver & 0xF0000000u) != 0x70000000u || cnt == 0 || cnt > 1024)
    return 0xFFFFu;
  for (uint32_t i = 0; i < cnt; ++i) {
    uint32_t map = mmio32((uintptr_t)ARB_CORE + 0x2000u + 4u * i);
    if (map != 0 && ((map >> 8) & 0xFFFu) == ppid) {
      if ((mmio32((uintptr_t)ARB_CFG + 4u * i) & 7u) == 0)
        return (uint16_t)i;
    }
  }
  return 0xFFFFu;
}

int ChvKeysStart(ChvKeys *k)
{
  if (k == NULL) return 0;
  k->PonApid = spmi_find_apid(PPID_PON);
  k->GpioApid = spmi_find_apid(PPID_GPIO6);
  k->Ok = (k->PonApid != 0xFFFFu && k->GpioApid != 0xFFFFu);
  return k->Ok;
}

int ChvKeysSample(ChvKeys *k, uint8_t *pressed)
{
  uint8_t pon, gpio;
  if (k == NULL || !k->Ok || pressed == NULL) return 0;
  if (spmi_read_byte(k->PonApid, ADDR_PON_RT_STS, &pon) != 0 ||
      spmi_read_byte(k->GpioApid, ADDR_GPIO6_RT_STS, &gpio) != 0)
    return 0;
  *pressed = (uint8_t)(((pon & 0x80u) ? CHV_KEY_POWER : 0u) |
                       ((pon & 0x40u) ? CHV_KEY_VOL_UP : 0u) |
                       (((gpio & 0x01u) == 0) ? CHV_KEY_VOL_DOWN : 0u));
  return 1;
}

/*
 * 逃逸窗口（融合批 #150 = v11 hand-asm 窗体逐字移植，naked noinline 单一同构
 * 块）：find_apid x2/observer EXT_READL/轮询/持键检测全内联，块内零 bl，形态
 * 确定性=免疫编译器漂移（v6 C 编译窗体=#143 考古定案的回归毒物形态，v9-v11
 * 修复线实证形态自由度零=本移植的依据）。AAPCS 帧 128B 保全 x18（平台寄存器）
 * +x19-x28+x29/x30，返回值 w0。
 * 事务序列/边界常数与 v5/v11 已实证配方逐字同义（PPID 0x13/0x18d、命令字
 * 0x08000100、RT_STS 0x1310/0x8D10、observer 通道 +0x20*A、status +8 bit0、
 * err 0xE、data +0x18、spin 400、内层 60、HOLD_MIN 3、WINDOW_ITERS 30000、
 * 连错 16、CNTFRQ 1..2^28 死线折算 ~3s、显式 dmb sy+事务对 pacing）。
 * 【只在 VBAR 已武装、私有栈已立好时被调用】。
 */
__attribute__((naked, noinline)) uint32_t ChvKeysEscapeWindow(void)
{
	__asm__ volatile(
		"stp x29, x30, [sp, #-128]!\n"
		"stp x28, x27, [sp, #16]\n"
		"stp x26, x25, [sp, #32]\n"
		"stp x24, x23, [sp, #48]\n"
		"stp x22, x21, [sp, #64]\n"
		"stp x20, x19, [sp, #80]\n"
		"str x18, [sp, #96]\n"
		/* ---- 寄存器分工：x19=apid_pon x20=apid_gpio x21=ch_pon x22=ch_gpio
		 *     x23=hold_p x24=hold_g x25=err x26=iters x27=deadline(0=无) ---- */
		/* ---- find_apid(PPID_PON) → x19 ---- */
		"movz w8, #0x13\n"                       /* PPID_PON */
		"movz x9, #0xc40, lsl #16\n"             /* ARB_CORE */
		"ldr w10, [x9]\n"
		"lsr w10, w10, #0x1c\n"
		"cmp w10, #7\n"
		"b.ne .Lw9_pon_fail\n"
		"ldr w10, [x9, #4]\n"
		"and w10, w10, #0x7ff\n"
		"cbz w10, .Lw9_pon_fail\n"
		"cmp w10, #0x400\n"
		"b.hi .Lw9_pon_fail\n"
		"add x11, x9, #0x2000\n"                 /* map 基 = CORE+0x2000 */
		"movz x12, #0xd000\n"
		"movk x12, #0xc42, lsl #16\n"            /* ARB_CFG */
		"mov w13, wzr\n"                         /* i = 0 */
		".Lw9_pon_scan:\n"
		"ldr w14, [x11, w13, uxtw #2]\n"
		"cbz w14, .Lw9_pon_next\n"
		"ubfx w15, w14, #8, #0xc\n"
		"cmp w15, w8\n"
		"b.ne .Lw9_pon_next\n"
		"ldr w14, [x12, w13, uxtw #2]\n"
		"and w14, w14, #7\n"
		"cbz w14, .Lw9_pon_found\n"
		".Lw9_pon_next:\n"
		"add w13, w13, #1\n"
		"cmp w13, w10\n"
		"b.lo .Lw9_pon_scan\n"
		".Lw9_pon_fail:\n"
		"b .Lw9_ret0\n"                        /* APID 未找到 = 提前收工走默认（C 语义：apid==0xFFFF → return 0；cmp #0xffff 超 imm12 禁止，改直跳） */
		".Lw9_pon_found:\n"
		"mov w9, w13\n"
		".Lw9_pon_apid:\n"                     /* 命名与下方观察轮询 _done 区分（v9 CI 首跑撞名实锤） */
		"uxtw x19, w9\n"
		/* ---- find_apid(PPID_GPIO6) → x20 ---- */
		"movz w8, #0x18d\n"                      /* PPID_GPIO6 */
		"movz x9, #0xc40, lsl #16\n"
		"ldr w10, [x9]\n"
		"lsr w10, w10, #0x1c\n"
		"cmp w10, #7\n"
		"b.ne .Lw9_gpio_fail\n"
		"ldr w10, [x9, #4]\n"
		"and w10, w10, #0x7ff\n"
		"cbz w10, .Lw9_gpio_fail\n"
		"cmp w10, #0x400\n"
		"b.hi .Lw9_gpio_fail\n"
		"add x11, x9, #0x2000\n"
		"movz x12, #0xd000\n"
		"movk x12, #0xc42, lsl #16\n"
		"mov w13, wzr\n"
		".Lw9_gpio_scan:\n"
		"ldr w14, [x11, w13, uxtw #2]\n"
		"cbz w14, .Lw9_gpio_next\n"
		"ubfx w15, w14, #8, #0xc\n"
		"cmp w15, w8\n"
		"b.ne .Lw9_gpio_next\n"
		"ldr w14, [x12, w13, uxtw #2]\n"
		"and w14, w14, #7\n"
		"cbz w14, .Lw9_gpio_found\n"
		".Lw9_gpio_next:\n"
		"add w13, w13, #1\n"
		"cmp w13, w10\n"
		"b.lo .Lw9_gpio_scan\n"
		".Lw9_gpio_fail:\n"
		"b .Lw9_ret0\n"
		".Lw9_gpio_found:\n"
		"mov w9, w13\n"
		".Lw9_gpio_apid:\n"
		"uxtw x20, w9\n"
		/* ---- observer 通道基：x21=ch_pon, x22=ch_gpio ---- */
		"movz x9, #0xc44, lsl #16\n"             /* ARB_OBS */
		"add x21, x9, x19, lsl #5\n"            /* +0x20*apid */
		"add x22, x9, x20, lsl #5\n"
		/* ---- 死线：CNTFRQ 合法(1..2^28-1) 则 deadline=CNTVCT+freq*3，否则 0 ---- */
		"mrs x27, cntfrq_el0\n"
		"cmp x27, #1\n"
		"b.lo .Lw9_nodeadline\n"
		"movz x9, #0x1000, lsl #16\n"            /* 1<<28 = 0x10000000 */
		"cmp x27, x9\n"
		"b.hs .Lw9_nodeadline\n"
		"mrs x9, cntvct_el0\n"
		"add x10, x27, x27, lsl #1\n"            /* freq*3 */
		"add x27, x9, x10\n"
		"b .Lw9_dl_set\n"
		".Lw9_nodeadline:\n"
		"mov x27, xzr\n"
		".Lw9_dl_set:\n"
		/* ---- 计数器 ---- */
		"mov w23, wzr\n"                         /* hold_p */
		"mov w24, wzr\n"                         /* hold_g */
		"mov w25, wzr\n"                         /* err */
		"mov w26, #0x7530\n"                     /* WINDOW_ITERS 30000 */
		/* ---- 轮询主环 ---- */
		".Lw9_poll:\n"
		/* PON EXT_READL(0x1310)：命令字 0x08000100（两 addr 低字节同为 0x10） */
		"movz w10, #0x100\n"
		"movk w10, #0x800, lsl #16\n"
		"str w10, [x21]\n"
		"dmb sy\n"
		"mov w10, #400\n"                        /* SPMI_SPIN */
		".Lw9_pon_poll:\n"
		"ldr w11, [x21, #8]\n"
		"tbnz w11, #0, .Lw9_pon_done\n"
		"mov w12, #60\n"
		".Lw9_pon_dly:\n"
		"subs w12, w12, #1\n"
		"b.ne .Lw9_pon_dly\n"
		"subs w10, w10, #1\n"
		"b.eq .Lw9_pon_to\n"
		"b .Lw9_pon_poll\n"
		".Lw9_pon_to:\n"
		"mov w8, #-2\n"
		"b .Lw9_pon_rp\n"
		".Lw9_pon_done:\n"
		"tst w11, #0xe\n"
		"b.ne .Lw9_pon_err\n"
		"ldr w10, [x21, #0x18]\n"
		"strb w10, [sp, #104]\n"
		"mov w8, #0\n"
		"b .Lw9_pon_rp\n"
		".Lw9_pon_err:\n"
		"mov w8, #-1\n"
		".Lw9_pon_rp:\n"
		/* GPIO6 EXT_READL(0x8D10) —— 同构，通道 x22，槽位 sp+108 */
		"movz w10, #0x100\n"
		"movk w10, #0x800, lsl #16\n"
		"str w10, [x22]\n"
		"dmb sy\n"
		"mov w10, #400\n"
		".Lw9_gpio_poll:\n"
		"ldr w11, [x22, #8]\n"
		"tbnz w11, #0, .Lw9_gpio_done\n"
		"mov w12, #60\n"
		".Lw9_gpio_dly:\n"
		"subs w12, w12, #1\n"
		"b.ne .Lw9_gpio_dly\n"
		"subs w10, w10, #1\n"
		"b.eq .Lw9_gpio_to\n"
		"b .Lw9_gpio_poll\n"
		".Lw9_gpio_to:\n"
		"mov w9, #-2\n"
		"b .Lw9_gpio_rg\n"
		".Lw9_gpio_done:\n"
		"tst w11, #0xe\n"
		"b.ne .Lw9_gpio_err\n"
		"ldr w10, [x22, #0x18]\n"
		"strb w10, [sp, #108]\n"
		"mov w9, #0\n"
		"b .Lw9_gpio_rg\n"
		".Lw9_gpio_err:\n"
		"mov w9, #-1\n"
		".Lw9_gpio_rg:\n"
		/* ---- 事务结果会计 ---- */
		"orr w10, w8, w9\n"
		"cbnz w10, .Lw9_read_err\n"
		"mov w25, wzr\n"                         /* err = 0 */
		"b .Lw9_read_ok\n"
		".Lw9_read_err:\n"
		"add w25, w25, #1\n"
		"cmp w25, #0xf\n"                        /* >=16 连错 → 走默认 */
		"b.hi .Lw9_ret0\n"
		"b .Lw9_poll_tail\n"
		".Lw9_read_ok:\n"
		/* ---- 持键检测（v5 同式：ldursb 符号位判 PON bit7；GPIO6 bit0 低有效） ---- */
		"ldursb w10, [sp, #104]\n"
		"ldurb w11, [sp, #108]\n"
		"cmp w10, #0\n"
		"csinc w23, wzr, w23, ge\n"              /* pon≥0(符号位=0) → hold_p=0；否则 +1 */
		"tst w11, #1\n"
		"csinc w24, wzr, w24, ne\n"              /* gpio&1≠0 → hold_g=0；否则 +1 */
		"cmp w24, #2\n"
		"b.hi .Lw9_ret_voldown\n"
		"cmp w23, #2\n"
		"b.hi .Lw9_ret_power\n"
		/* ---- 死线 ---- */
		"cbz x27, .Lw9_poll_tail\n"
		"mrs x9, cntvct_el0\n"
		"cmp x9, x27\n"
		"b.hs .Lw9_ret0\n"
		/* ---- 事务对 pacing + 迭代硬顶 ---- */
		".Lw9_poll_tail:\n"
		"mov w10, #32\n"
		".Lw9_pace:\n"
		"subs w10, w10, #1\n"
		"b.ne .Lw9_pace\n"
		"subs w26, w26, #1\n"
		"b.ne .Lw9_poll\n"
		".Lw9_ret0:\n"
		"mov w0, wzr\n"
		"b .Lw9_epilogue\n"
		".Lw9_ret_voldown:\n"
		"mov w0, #4\n"                           /* KEY_VOL_DOWN */
		"b .Lw9_epilogue\n"
		".Lw9_ret_power:\n"
		"mov w0, #1\n"                           /* KEY_POWER */
		".Lw9_epilogue:\n"
		/* ---- 帧复原（严格逆序） ---- */
		"ldr x18, [sp, #96]\n"
		"ldp x20, x19, [sp, #80]\n"
		"ldp x22, x21, [sp, #64]\n"
		"ldp x24, x23, [sp, #48]\n"
		"ldp x26, x25, [sp, #32]\n"
		"ldp x28, x27, [sp, #16]\n"
		"ldp x29, x30, [sp], #128\n"
		"ret\n"
	);
}
