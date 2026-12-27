/* caihong 合体 BOOT 选择器（M2-v5：正确 EL 分派 + DAIF 掩窗 + x0=DTB 透传）
 *
 * 版本史（全部有真机实证背书）：
 *   M1.5 (2ed81a73)：76B 手写 asm，无栈、不写内存、不碰 VBAR —— 双 target 可用。
 *   M2-v1/v2 (79d24ad/b84bec8-keys)：入口 prologue 压 ABL 栈 → target=0/1 双 900E
 *     （当时判为栈问题）。
 *   M2-v3 (b84bec8)：加私有栈+数据槽+全程 VBAR 劫持 →【连 nokeys 都 900E】。
 *   M2-v4-probe (fb2d690)：可用 nokeys 语义 + 仅一条 str → 实测正常进 Windows。
 *     ⇒ 交接态【可以写内存】；v3 之死锁定在【全程劫持 VBAR】：BootShim/FD 的
 *     SEC/PEI 在 CpuDxe 装自己的向量表之前继承了我们的表，其间任何
 *     异常/中断 → chv_abort_go → 跳回 shim 重入 SEC → 死循环 → 看门狗 DLOAD
 *     （default-android 的安卓支路也被劫持表殃及：FIQ/pending 异常在 ABL 交
 *     接态本由 ABL 自己的表兜住，v3 把它们导进了我们的跳板）。
 *   M2-v6 (2026-12-25)：逃逸窗双态常开 + 翻转语义。v5 的键窗只在
 *     target=1（默认 UEFI）态存在、逃逸=本次回 Android；Android 默认
 *     态（日常驱动）无键窗直跳。现对称化：无论默认哪边，~3s 窗内按住
 *     【音量下】或【电源】≥150ms = 本次翻转到另一边（不重刷请求页、
 *     不持久化）。默认 Android 态按住 = 本次 UEFI→Windows（用户需求）；
 *     默认 UEFI 态按住 = 本次回 Android（#87③ 实证语义保留）。
 *   M2-v7 (2026-12-26)：N1 修复（预工作批 #141；R1 裁定 N1+N2 同批）。
 *     Android 支路 x4-x7 清零（x4 未清=代码级实锤缺陷：arm64 boot 协议
 *     x1-x7 应全 0；keys 件 C 帧/SPMI 轮询污染面大）。收尾复核（嫌疑①）
 *     审计结论：disarm(VBAR/DAIF)→restore_sp_and_jump(SP)→跳前零指令零
 *     访存链设计正确；异常兜底 abort_go 恢复五元组后跳 shim=可用行为；
 *     运行时定性由 default-android-nokeys 变体（N2）真机二分。
 *     ANDROID_STEXT 口径复核：krel 一致（CI 动态注入 layout.json
 *     stext_krel；Makefile 默认=我方原厂镜像实测 0x1C3AFC4，换镜像必须
 *     verify 重取）。
 *   M2-v8 (2026-12-27)：N3 诊断门控（预工作批 #142；N2 真机二分结果驱动）。
 *     N2（build-combined-boot run 52042077295 artifact，同源 v7）：
 *     default-android-nokeys ≤25s 进安卓 vs default-android（keys）挂死
 *     → 候选③（STEXT 口径）排除、嫌疑②（x4-x7）修复无害确认、挂死面
 *     isolated 到 keys 件保护窗链（嫌疑①子集）。v8 增两个编译期门控做
 *     窗内二分（默认全开 = v7 行为逐字不变，仅预处理器指令差异）：
 *       SEL_WINDOW=0 摘逃逸窗体（SPMI observer 读=选择器内唯一消费者，
 *         该通道只在 UEFI DXE 期活体验证过、ABL 交棒态未验证；领先假设
 *         =MMIO 读总线 stall → 定屏零枚举）；
 *       SEL_NOVBAR=1 摘 VBAR 武装/解除（保留 SP 槽写+私有栈+清零+
 *         restore_sp_and_jump），二阶分离 VBAR 劫持链。
 *   M2-v11 (2026-12-27)：翻转消费标志链修复（预工作批 #146；#145 真机回读
 *     驱动——v10 guard 结构已修但按住翻转仍失效，静态定位=内联 asm 缺 cc
 *     clobber）。根因：arm/disarm_protection 的内联 asm 含 cmp（写 NZCV）
 *     但 clobber 列表未声明 "cc" ⇒ 编译器误判标志穿过 asm 块存活，把窗体
 *     返回值判断的 cset ne 调度到 disarm 之后；运行时 disarm 内 CurrentEL
 *     分派 cmp 覆盖 NZCV ⇒ flip 恒误读（EL1/EL2 下=0）= 按住双方向永不翻
 *     转；常态分叉比较寄存器数据不经标志链，故常态双方向正常（与真机四例
 *     完全吻合）。v5/v8 巧合安全=翻转消费在 disarm 之前完成（v5 窗体内联
 *     +助手 bl；v8 窗体内联+栈变量 to_uefi）。v11 双保险：①arm/disarm
 *     clobber 加 "cc"（治本）；②guard 段窗体返回值先存局部变量 keys、
 *     disarm 后再消费（治标=数据依赖彻底替代标志链）。窗体 hand-asm 块
 *     逐字保留（v9→v11 三代 bin 窗体区恒等）。
 *   M2-v10 (2026-12-27)：guard 结构修复（预工作批 #145；真机四例矩阵驱动）。
 *     v9 真机：常态双方向正常（N1 修复保持=hand-asm 窗体无毒），但按住
 *     翻转双方向失效——根因=v9「对称双 guard」把跳转写死在支路内（uefi
 *     支路窗后硬跳 shim、android 支路硬跳 stext），keys_escape_window()
 *     的翻转结果 to_uefi=0/1 从未被消费（v5/v8 正确结构=guard 内只
 *     arm→窗→disarm，跳转在 guard 外统一按 to_uefi 分叉）。v10 = v9 窗体
 *     hand-asm 块逐字保留 + guard 回归 v8 单 guard + to_uefi=!to_uefi +
 *     统一分叉；x4-x7 清零/N3 退役/不变量全继承。
 *   M2-v9 (2026-12-27)：形态回归修复（预工作批 #144；H1/H2/H3 经验
 *     bracket 驱动）。#143 ⑫-㉓ 定案：E2（v5 件今日翻转进安卓✓）vs
 *     E1/H1（v8 件/v8+v5FD 件翻转挂）vs H2（v8 件+v5 选择器件翻转✓）vs
 *     H3（v8 件+v6 选择器件翻转挂）⇒ 回归载体=选择器二进制、入口=v6 批
 *     f1199f3 重编译形态（v5 bin `d5d0f535…` 好 / v6 bin `a4557c13…` 毒 /
 *     v8 bin `45fddad3…` 毒）；窗体语义与总线事务序列三代恒等（git 全 diff +
 *     归一化指令流 + 事件脚本 + 屏障/msr/槽全维度对账）⇒ 毒物=编译后
 *     代码形态（非架构维度：推测执行/取指边界/流水），静态不可观测、
 *     随每次 CI 重编译漂移。v9 三件事：
 *       (1) 逃逸窗 hand-asm 化（naked noinline 单一同构块，find_apid×2/
 *         observer EXT_READL/轮询/持键检测全内联，块内零 bl，形态确定
 *         性=免疫编译器漂移；显式 dmb sy 命令序 + 事务对 pacing）；
 *       (2) 对称双 guard 重构（uefi 支路 = v5 已实证 guard 内窗体形态；
 *         android 支路同形）——android-default 按住翻转恢复（v6 需求
 *         语义不变）；
 *       (3) N3 门控 SEL_WINDOW/SEL_NOVBAR 退役（N3/N4 二分历史任务闭合；
 *         CI 九变体回七变体；诊断件历史产物 run 52044783693 保留可查）。
 *     x4-x7 清零保留（协议合规；nowin 实证无害）。
 *   M2-v4.2 (6ac8e2a)：default-android 卡 ABL 橙色警告屏、default-uefi 900E，
 *     反汇编逐条定案两桩（v5 全修）：
 *       A) CurrentEL 分派整体高一档（读值=EL<<2，代码把 #4 当 EL2 用）
 *          → EL1 交棒下 mrs vbar_el2 = 非法指令，arm/disarm/abort_go 全灭
 *          → default-uefi 必 900E，且异常兜底自身同病。
 *       B) 安卓支路 x0 清零 → 内核丢 DTB 早死在出画前 → 屏停橙色警告。
 *          arm64 boot 协议：x0 = DTB（ABL 原交值），x1-x3 = 0。
 *
 * v4 设计不变量：
 *   1) VBAR 只在逃逸窗口那 ~3 秒内指向我们的表（keys 件 target=1 时）；
 *      窗口结束/异常兜底【都先恢复原 VBAR 再跳】任何系统。
 *   2) 私有栈只在 keys 件启用（C 帧需要）；跳 shim/stext 前恢复交接时原 SP
 *      （probwrite 实测：沿用 ABL SP 直通 = 可用行为，恢复即回到该状态）。
 *   3) 数据槽（chv_vectors+0x880..0x89F）由 .org 钉死偏移；arm/abort 按
 *      表头恒定相对寻址，不依赖链接器函数排布。
 *   4) SEL_KEYS=0 诊断件 = 旧 76B nokeys 语义逐条复刻（只多 mov x1），零写、
 *      零 VBAR、零 SP 改动；SEL_PROBE=1 探针件再 +1 条 str。两件事各测各的。
 *   5) 逃逸窗全程 DAIF 全掩（arm 起效、disarm/abort_go 恢复原值）：任何
 *      pending/新到中断都不会打进我们的表；进 shim/stext 前 DAIF 必已复原。
 *
 * 运行环境：ABL 把 kernel 段整体加载到某基址后跳 Image 入口；Image 的 code1
 * 被改成 B 到本文件（krel = SEL_KREL）。原厂内核尚未执行 relocate_kernel，
 * 「基址 + krel」就是运行时真实地址。⚠️ 本镜像链接地址=0 但运行时被整体搬移：
 * 取符号地址（adr）得到的是【运行时全地址】，与 base 叠加会双重基数（v4 血案）；
 * 跨段引用一律用「符号差 = 链接期常数」或「self + 常数」两种安全式。
 *
 * 行为（v6 起双态对称）：
 *   请求页 target 定默认（0=Android，1=UEFI；缺失/损坏/垃圾 → Android
 *   安全基线不变）；无论默认哪边，开机 ~3s 逃逸窗内按住【音量下】或【电源】
 *   ≥150ms = 本次翻转到另一边（不重刷页、不持久化）；无按键/
 *   异常/超窗 → 照默认跳。默认 Android 态按住 = 本次 UEFI→Windows；
 *   默认 UEFI 态按住 = 本次回 Android（#87③ 实证语义）。
 *
 * 按键配方 = uefi/caihongPkg/Drivers/CaiHongSpmiKeys（活体验证）：
 *   ARB_CORE 0x0C400000 / ARB_CFG 0x0C42D000 / ARB_OBS 0x0C440000；
 *   APID 搜 (CORE+0x2000+4*I>>8)&0xFFF==PPID 且 CFG+4*I owner==0；
 *   读一字节：OBS+0x20*A 写命令 (1<<27)|((addr&0xFF)<<4)，+8 bit0 done，
 *   数据 +0x18；PMK8550 PON 0x013 RT_STS 0x1310（bit7 电源/bit6 RESIN）；
 *   PM8550 GPIO6 0x18D RT_STS 0x8D10 bit0 低有效=音量下。零 PMIC 写。
 *   v9 起该配方由 keys_escape_window 的 hand-asm 块确定性实现（同地址同
 *   事务序；新增 dmb sy 与事务对 pacing；见批 #144 形态回归定案）。
 *
 * SPDX 与上游无关，本工程原创。
 */
#include <stdint.h>

#define REQ_MAGIC      0x43485342u   /* 'CHSB' */
#define TARGET_ANDROID 0u
#define TARGET_UEFI    1u

#ifndef SEL_KREL
#define SEL_KREL     0x2400000UL    /* 选择器在 kernel 段内的偏移 */
#endif
#ifndef REQ_KREL
#define REQ_KREL     0x23F0000UL    /* 请求页在 kernel 段内的偏移 */
#endif
#ifndef SHIM_KREL
#define SHIM_KREL    0x2410000UL    /* BootShim 在 kernel 段内的偏移 */
#endif
#ifndef ANDROID_STEXT
/* 原厂 Image code1 的原始目标（krel 口径：相对 kernel 段基址、不含 PAGE，
 * 与 SEL_KREL/SHIM_KREL/REQ_KREL 同口径——接手人 N1 第 3 问的复核结论。
 * CI 由 layout.json stext_krel 动态注入（combine verify 从原厂 code1 的
 * B 指令反解）；此默认值=我方原厂镜像实测 0x1C3AFC4，仅手动构建回退，
 * 换镜像必须重新取值，否则跳飞=定屏。两机取值差异（我方 0x1C3AFC4 /
 * 接手人 0x1C2C7BC）=原厂镜像不同，非口径错误。 */
#define ANDROID_STEXT 0x1C3AFC4UL
#endif
#ifndef SEL_KEYS
#define SEL_KEYS 1                  /* 0 = 诊断件：旧 76B nokeys 语义复刻 */
#endif
#ifndef SEL_PROBE
#define SEL_PROBE 0                 /* 1 = 写探针（须配 SEL_KEYS=0）：+1 str */
#endif

static inline void jump(uintptr_t addr)
{
	__asm__ volatile("br %0" :: "r"(addr) : "memory");
	__builtin_unreachable();
}

#if SEL_KEYS
/* ---- 异常向量（arm 期才生效；当前 EL 8 项 → 全量恢复后跳 shim；
 * 低 EL 项内核未启动不可能命中，wfi 兜卫生）。.org 钉死数据槽偏移。 ---- */
/* v5 起 CurrentEL 分派铁律：读出值 = EL<<2（EL1→4 / EL2→8 / EL3→12）。
 * 必须 #4→vbar_el1、#8→vbar_el2、其余→vbar_el3。v4.2 之前映射整体高了一档
 * （EL1 去碰 vbar_el2 = 非法指令 → 交棒 EL 下必 900E，6ac8e2a 反汇编坐实）。 */
__asm__(
	".section .text.vectors, \"ax\"\n"
	".balign 2048\n"
	".globl chv_vectors\n"
	"chv_vectors:\n"
	"b chv_abort_go\n"  ".balign 0x80\n"   /* S  cur EL, SP_EL0 */
	"b chv_abort_go\n"  ".balign 0x80\n"   /* I  cur EL */
	"b chv_abort_go\n"  ".balign 0x80\n"   /* FI  cur EL */
	"b chv_abort_go\n"  ".balign 0x80\n"   /* SE  cur EL */
	"b chv_abort_go\n"  ".balign 0x80\n"   /* S  cur EL, SP_ELx */
	"b chv_abort_go\n"  ".balign 0x80\n"   /* I  */
	"b chv_abort_go\n"  ".balign 0x80\n"   /* FI  */
	"b chv_abort_go\n"  ".balign 0x80\n"   /* SE  */
	"b chv_halt\n"      ".balign 0x80\n"
	"b chv_halt\n"      ".balign 0x80\n"
	"b chv_halt\n"      ".balign 0x80\n"
	"b chv_halt\n"      ".balign 0x80\n"
	"b chv_halt\n"      ".balign 0x80\n"
	"b chv_halt\n"      ".balign 0x80\n"
	"b chv_halt\n"      ".balign 0x80\n"
	"b chv_halt\n"      ".balign 0x80\n"
	"chv_abort_go:\n"                          /* 表头+0x800，处理器上限 0x880 */
	"adr x8, chv_abort_go\n"
	"sub x8, x8, #0x800\n"         /* → chv_vectors */
	"add x8, x8, #0x880\n"         /* ldp imm7 只有 ±512B，必须先加基偏移 */
	"ldp x9, x10, [x8]\n"          /* x9=ABL x0, x10=shim 运行时地址 */
	"ldp x11, x12, [x8, #16]\n"    /* x11=原 VBAR, x12=原 SP */
	"ldr x13, [x8, #32]\n"         /* x13=原 DAIF */
	"mrs x8, CurrentEL\n"
	"cmp x8, #4\n"
	"b.eq chv_ag_el1\n"
	"cmp x8, #8\n"
	"b.eq chv_ag_el2\n"
	"msr vbar_el3, x11\n"
	"b chv_ag_go\n"
	"chv_ag_el2:\n"
	"msr vbar_el2, x11\n"
	"b chv_ag_go\n"
	"chv_ag_el1:\n"
	"msr vbar_el1, x11\n"
	"chv_ag_go:\n"
	"msr daif, x13\n"              /* 解除窗口的全掩码 */
	"mov sp, x12\n"
	"mov x0, x9\n"
	"br  x10\n"
	"chv_halt:\n"
	"chv_halt_loop:\n"              /* 命名局部标签：数字标签会撞别处的 1f */
	"wfi\n"
	"	b chv_halt_loop\n"
	".org chv_vectors + 0x880\n"
	".skip 0x30\n"                 /* 880 X0 / 888 SHIM / 890 VBAR / 898 SP / 8A0 DAIF */
	".previous\n"
);

/*
 * 逃逸窗口（v9 = hand-asm 单一同构块；M2-v9 形态确定性批 #144）：
 *   搜 PON/GPIO6 的 APID → 双方拿不到 = 直走默认；CNTFRQ 合法则折算 ~3s
 *   死线；轮询双 RT_STS（observer EXT_READL，命令字 0x08000100，status
 *   +8 bit0，err 位 0xE，数据 +0x18，单事务自忙等上限 400，内层 60 延迟）；
 *   连续 3 次读到按下 ≈150ms+ 即返回按键；任何前置失败/事务连错 ≥16/
 *   超窗/硬顶 30000 次 = 返回 0 走默认。音量上（RESIN）刻意不算逃逸。
 * 形态说明：find_apid×2 与 observer 读全内联于本块；零 bl（形态自由度零）；
 * 事务对之间显式 pacing；命令写后 dmb sy。AAPCS：本函数保全 x18（平台
 * 寄存器）+ x19-x28 + x29/x30，x0-x17 自由使用，返回值 w0。
 * 【只在 VBAR 已武装、私有栈已立好时被调用】。
 */
__attribute__((naked, noinline)) static uint32_t keys_escape_window(void)
{
	__asm__ volatile(
	/* ---- 帧：128B，16 对齐；保全 x18/x19-x28/x29/x30 ---- */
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
#endif /* SEL_KEYS：向量表 + 逃逸窗（v9 起窗体 hand-asm 化；N3 门控退役） */

/* 入口桩。keys 件：存原 SP → 立私有栈 → 传 self；nokeys/probe 件：
 * 只传 self（与 23a727e/旧 76B 语义逐条一致，零 SP/零 VBAR）。 */
#if SEL_PROBE
__attribute__((section(".text._start"))) __attribute__((naked)) void _start(void)
{
	__asm__ volatile(
		"adr   x8, 0\n"
		"mov   x1, x8\n"
		"mov   x9, #0x2000\n"
		"add   x9, x8, x9\n"
		"str   xzr, [x9]\n"       /* 探针：唯一新增行为 */
		"b     selector_main\n"
	);
}
#elif SEL_KEYS
__attribute__((section(".text._start"))) __attribute__((naked)) void _start(void)
{
	__asm__ volatile(
		"adr   x8, 0\n"
		"adr   x10, chv_vectors\n"
		"mov   x9, sp\n"
		"str   x9, [x10, #0x898]\n"/* 存交接态原 SP（写已被 probwrite 证实可行） */
		"mov   x1, x8\n"           /* selector_main 的 self */
		"mov   x9, #0xFE00\n"
		"add   sp, x8, x9\n"       /* 私有栈顶：槽内零区，shim 之下 */
		"b     selector_main\n"
	);
}
#else
__attribute__((section(".text._start"))) __attribute__((naked)) void _start(void)
{
	__asm__ volatile(
		"adr   x8, 0\n"
		"mov   x1, x8\n"
		"b     selector_main\n"
	);
}
#endif

#if SEL_KEYS
extern const unsigned char chv_vectors[]; /* 链接地址 == 槽内偏移（combine 原样嵌入） */

/* 武装：掩中断 → 存 ABL x0 / shim 地址 / 原 VBAR / 原 DAIF → 再把 VBAR 指
 * 到我们的表。EL 分派按 v5 铁律（#4→EL1 / #8→EL2 / 其余→EL3）。 */
static inline void arm_protection(uintptr_t tbl, uint64_t ablx0, uintptr_t shim)
{
	__asm__ volatile(
		"mrs x9, CurrentEL\n"
		"mrs x12, daif\n"
		"msr daifset, #0xf\n"      /* 尽早全掩：pending IRQ/FIQ/SError 不再进任何表 */
		"cmp x9, #4\n"
		"b.eq 2f\n"                /* EL1 */
		"cmp x9, #8\n"
		"b.eq 1f\n"                /* EL2 */
		"mrs x10, vbar_el3\n"
		"b 3f\n"
		"1:mrs x10, vbar_el2\n"
		"b 3f\n"
		"2:mrs x10, vbar_el1\n"
		"3:mov x11, %0\n"          /* stp 立即数只有 ±512B → 先挪基址 */
		"add x11, x11, #0x880\n"
		"stp %1, %2, [x11]\n"
		"str x10, [x11, #16]\n"    /* 0x890 原 VBAR */
		"str x12, [x11, #32]\n"    /* 0x8A0 原 DAIF */
		"cmp x9, #4\n"
		"b.eq 5f\n"
		"cmp x9, #8\n"
		"b.eq 4f\n"
		"msr vbar_el3, %0\n"
		"b 6f\n"
		"4:msr vbar_el2, %0\n"
		"b 6f\n"
		"5:msr vbar_el1, %0\n"
		"6:\n"
		:
		: "r"(tbl), "r"(ablx0), "r"(shim)
		: "x9", "x10", "x11", "x12", "memory", "cc");
}

/* 解除武装：恢复原 VBAR + 原 DAIF（正常走完窗口 / 提前收工的路径）。 */
static inline void disarm_protection(uintptr_t tbl)
{
	__asm__ volatile(
		"ldr x10, [%0, #0x890]\n"
		"ldr x11, [%0, #0x8A0]\n"
		"mrs x9, CurrentEL\n"
		"cmp x9, #4\n"
		"b.eq 2f\n"
		"cmp x9, #8\n"
		"b.eq 1f\n"
		"msr vbar_el3, x10\n"
		"b 3f\n"
		"1:msr vbar_el2, x10\n"
		"b 3f\n"
		"2:msr vbar_el1, x10\n"
		"3:msr daif, x11\n"
		:
		: "r"(tbl)
		: "x9", "x10", "x11", "memory", "cc");
}

/* 恢复交接态原 SP 并立即跳走：恢复之后到目标入口之间【零指令、零访存】，
 * 彻底杜绝编译器在旧 SP 语境下再写栈。 */
static inline void restore_sp_and_jump(uintptr_t tbl, uintptr_t target)
{
	/* 注意：x9 是隐式工作寄存器，必须进 clobber——否则 clang 可把 %1 分入 x9，
	 * 被 ldr 覆盖后 br 跳到「保存的原 SP」上（v4 default-android/uefi 双 900E
	 * 的确切根因，nokeys 无此函数所以独活）。 */
	__asm__ volatile(
		"ldr x9, [%0, #0x898]\n"
		"mov sp, x9\n"
		"br  %1\n"
		:
		: "r"(tbl), "r"(target)
		: "x9", "memory");
	__builtin_unreachable();
}
#endif

void selector_main(void)
{
	uintptr_t self;
	__asm__ volatile("mov %0, x1" : "=r"(self));
	uintptr_t base = self - SEL_KREL;          /* kernel 段运行时基址 */
	volatile const uint32_t *r =
		(volatile const uint32_t *)(base + REQ_KREL);
	uint64_t x0;
	__asm__ volatile("mov %0, x0" : "=r"(x0)); /* ABL 交接信息，原样带给 shim/FD */

	uint32_t magic  = r[0];
	uint32_t target = r[1];
	uint32_t inv    = r[2];

	/* 只有 magic 正确且 target/~target 自洽才认；其余（全零、垃圾、半写）
	 * 一律退回 Android，保证任何异常下设备仍可正常开机。 */
	int to_uefi = (magic == REQ_MAGIC && target == TARGET_UEFI &&
			inv == (target ^ 0xFFFFFFFFu));

#if SEL_KEYS
	{	/* keys 件到此分叉：单 guard + 统一分叉（v10 结构回归 v8 已实证形态：
		 * guard 内只 arm→窗→disarm，跳转在 guard 外统一按 to_uefi 分叉
		 * 消费翻转结果——v9 双 guard 硬跳缺陷与修复见版本史 M2-v10）。
		 * tbl 必须用【符号差】：本镜像链接地址=0 且运行时被整体搬移，
		 * (uintptr_t)chv_vectors 经 adr 取到的是已重定位的运行时全地址
		 * (L+0x2400800)，再叠加 base 即双重基数 → ldr 垃圾地址 → v4 件
		 * 双 target 900E 的真凶（9f04cc9 反汇编实证）。 */
		uintptr_t tbl = self + ((uintptr_t)chv_vectors - (uintptr_t)&_start);
		/* v6（2026-12-25 用户需求）：逃逸窗双态常开 + 翻转语义。v5 只
		 * 在 to_uefi=1（默认 UEFI）态开窗口（逃逸=本次回 Android），
		 * Android 默认态无键窗直跳。现无论默认哪边，~3s 窗内按住音量下
		 * 或电源 ≥150ms = 本次翻转到另一边（不重刷请求页、不持久化）。
		 * 页无效/全零/垃圾的安全基线不变（起跳 to_uefi=0），逃逸键 =
		 * 用户显式意图，翻转照常生效。
		 * v10：单 guard（双态常开窗体一次调用）+ to_uefi=!to_uefi 翻转
		 * + guard 外统一分叉（回归 v8 实证结构）。 */
		arm_protection(tbl, x0, base + SHIM_KREL);
		uint32_t keys = keys_escape_window();   /* 返回值先存变量（数据依赖，不跨 asm 标志链） */
		disarm_protection(tbl);
		if (keys)
			to_uefi = !to_uefi;   /* 本次翻转；不重刷、不持久化（disarm 后消费） */
		if (to_uefi) {
			__asm__ volatile("mov x0, %0" :: "r"(x0) : "x0");
			restore_sp_and_jump(tbl, base + SHIM_KREL);
		}
		/* 进安卓（默认态或 uefi 态按住翻转）：x0 必须【原样保留 ABL 交
		 * 来的 DTB 地址】（arm64 boot 协议）；v4.2 清零 x0 → 内核找不到
		 * DTB 早死，屏停在 ABL 橙色警告（实测）。
		 * v7（N1 修复，批 #141）：x4-x7 同样清零——arm64 boot 协议 x1-x7
		 * 应全 0；keys 件 C 帧/SPMI 轮询会污染 x4-x7（nokeys 76B 件无此
		 * 污染面，当年真机可用不矛盾）；x4 未清=代码级实锤缺陷（接手人
		 * 补充文件嫌疑②）。清零在 mov x0 之后执行，%0 即便被分入 x4-x7
		 * 也是先读后清，顺序安全。 */
		__asm__ volatile("mov x0, %0\nmov x1, xzr\nmov x2, xzr\nmov x3, xzr\n"
				 "mov x4, xzr\nmov x5, xzr\nmov x6, xzr\nmov x7, xzr"
				 :: "r"(x0) : "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7");
		restore_sp_and_jump(tbl, base + ANDROID_STEXT);
	}
#endif

	if (to_uefi) {
		__asm__ volatile("mov x0, %0" :: "r"(x0) : "x0");
		jump(base + SHIM_KREL);
	}

	/* 进原厂内核：x0 = ABL 交棒的原 DTB 指针（协议要求），x1-x7 = 0
	 * （v7：N1 修复，与 keys 支路同口径清零 x4-x7，协议健壮性一致）。 */
	__asm__ volatile("mov x0, %0\nmov x1, xzr\nmov x2, xzr\nmov x3, xzr\n"
			 "mov x4, xzr\nmov x5, xzr\nmov x6, xzr\nmov x7, xzr"
			 :: "r"(x0) : "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7");
	jump(base + ANDROID_STEXT);

	for (;;)
		__asm__ volatile("wfi");
}
