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
 *   安全基线不变）；无论默认哪边，开机 ~3s 逃逸窗内按住【音量下】或
 *   【电源】≥150ms = 本次翻转到另一边（不重刷页、不持久化）；无按键/
 *   异常/超窗 → 照默认跳。默认 Android 态按住 = 本次 UEFI→Windows；
 *   默认 UEFI 态按住 = 本次回 Android（#87③ 实证语义）。
 *
 * 按键配方 = uefi/caihongPkg/Drivers/CaiHongSpmiKeys（活体验证）：
 *   ARB_CORE 0x0C400000 / ARB_CFG 0x0C42D000 / ARB_OBS 0x0C440000；
 *   APID 搜 (CORE+0x2000+4*I>>8)&0xFFF==PPID 且 CFG+4*I owner==0；
 *   读一字节：OBS+0x20*A 写命令 (1<<27)|((addr&0xFF)<<4)，+8 bit0 done，
 *   数据 +0x18；PMK8550 PON 0x013 RT_STS 0x1310（bit7 电源/bit6 RESIN）；
 *   PM8550 GPIO6 0x18D RT_STS 0x8D10 bit0 低有效=音量下。零 PMIC 写。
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
 * 与 SEL_KREL/SHIM_KREL/REQ_KREL 同口径——接手人 N1 第 3 问的复核结论）。
 * CI 由 layout.json stext_krel 动态注入（combine verify 从原厂 code1 的
 * B 指令反解）；此默认值=我方原厂镜像实测 0x1C3AFC4，仅手动构建回退，
 * 换原厂镜像必须重新取值，否则跳飞=定屏。两机取值差异（我方 0x1C3AFC4 /
 * 接手人 0x1C2C7BC）=原厂镜像不同，非口径错误。 */
#define ANDROID_STEXT 0x1C3AFC4UL
#endif
#ifndef SEL_KEYS
#define SEL_KEYS 1                  /* 0 = 诊断件：旧 76B nokeys 语义复刻 */
#endif
#ifndef SEL_PROBE
#define SEL_PROBE 0                 /* 1 = 写探针（须配 SEL_KEYS=0）：+1 str */
#endif
#ifndef SEL_WINDOW
#define SEL_WINDOW 1                /* 0 = 诊断件：摘逃逸窗（SPMI 唯一消费者；N3） */
#endif
#ifndef SEL_NOVBAR
#define SEL_NOVBAR 0                /* 1 = 诊断件：不武装/解除 VBAR（保留 SP 槽+私有栈；N3） */
#endif

static inline void jump(uintptr_t addr)
{
	__asm__ volatile("br %0" :: "r"(addr) : "memory");
	__builtin_unreachable();
}

#if SEL_KEYS
/* ---- SPMI arb v2（与 CaiHongSpmiKeys 同一套已验证常量） ---- */
/* N3（批 #142）：整块 SPMI 消费区在 SEL_WINDOW=0 时编译摘除（逃逸窗=唯一
 * 消费者；-Werror 下未用静态函数会报错，故整块门控）。 */
#if SEL_WINDOW
#define ARB_CORE       0x0C400000ULL
#define ARB_CFG        0x0C42D000ULL
#define ARB_OBS        0x0C440000ULL
#define PPID_PON       0x013U        /* PMK8550 PON   (SID 0) */
#define PPID_GPIO6     0x18DU        /* PM8550  GPIO6 (SID 1) */
#define ADDR_PON_RT_STS  0x1310U
#define ADDR_GPIO6_RT_STS 0x8D10U
#define KEY_POWER      0x01U          /* PON bit7 KPDPWR   */
#define KEY_VOL_UP     0x02U          /* PON bit6 RESIN    */
#define KEY_VOL_DOWN   0x04U          /* GPIO6 bit0 低有效 */

#define WINDOW_US      3000000ULL     /* 逃逸窗口 ~3s（按 CNTFRQ 折算） */
#define WINDOW_ITERS   30000U         /* 计数器冻结时的轮询硬顶 */
#define HOLD_MIN       3U             /* 连续 3 次读到按下 ≈150ms+ */
#define SPMI_SPIN      400U           /* 单事务自忙等上限 */

static inline uint32_t mmio32(uintptr_t addr)
{
	return *(volatile const uint32_t *)addr;
}

static inline void mmio32_w(uintptr_t addr, uint32_t val)
{
	*(volatile uint32_t *)addr = val;
}

/* observer 通道一字节 EXT_READL：只写 +0 命令字（+4 保留字段绝不碰），
 * 轮询 +8，读 +0x18。返回 0 成功，-1 事务错，-2 超时。 */
static int spmi_read_byte(uint32_t apid, uint32_t addr, uint8_t *out)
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
static uint32_t spmi_find_apid(uint32_t ppid)
{
	uint32_t ver = mmio32((uintptr_t)ARB_CORE);
	uint32_t cnt = mmio32((uintptr_t)ARB_CORE + 4) & 0x7FFu;
	if ((ver & 0xF0000000u) != 0x70000000u || cnt == 0 || cnt > 1024)
		return 0xFFFFu;
	for (uint32_t i = 0; i < cnt; ++i) {
		uint32_t map = mmio32((uintptr_t)ARB_CORE + 0x2000u + 4u * i);
		if (map != 0 && ((map >> 8) & 0xFFFu) == ppid) {
			if ((mmio32((uintptr_t)ARB_CFG + 4u * i) & 7u) == 0)
				return i;
		}
	}
	return 0xFFFFu;
}
#endif /* SEL_WINDOW */

/*
 * 逃逸窗口：poll PON/GPIO6 RT_STS，返回 KEY_POWER|KEY_VOL_DOWN 中按满
 * HOLD_MIN 次者；任何前置失败（ARB 不可读/APID 缺/事务连错）提前收工返回 0。
 * 音量上（RESIN）刻意不算逃逸——保留给 M3 图形菜单的方向键。
 * 【只在 VBAR 已武装、私有栈已立好时被调用】。
 */
static uint32_t keys_escape_window(void)
{
#if SEL_WINDOW
	uint32_t apid_pon  = spmi_find_apid(PPID_PON);
	uint32_t apid_gpio = spmi_find_apid(PPID_GPIO6);
	if (apid_pon == 0xFFFFu || apid_gpio == 0xFFFFu)
		return 0;

	uint64_t freq;
	__asm__ volatile("mrs %0, CNTFRQ_EL0" : "=r"(freq));
	uint64_t deadline = 0;
	if (freq >= 1u && freq < (1u << 28)) {
		uint64_t cv;
		__asm__ volatile("mrs %0, CNTVCT_EL0" : "=r"(cv));
		deadline = cv + freq * (WINDOW_US / 1000000ULL);
	}

	uint32_t hold_p = 0, hold_g = 0, err = 0;
	for (uint32_t it = 0; it < WINDOW_ITERS; ++it) {
		uint8_t pon, gpio;
		int rp = spmi_read_byte(apid_pon, ADDR_PON_RT_STS, &pon);
		int rg = spmi_read_byte(apid_gpio, ADDR_GPIO6_RT_STS, &gpio);
		if (rp != 0 || rg != 0) {
			if (++err >= 16u)
				return 0;              /* SPMI 不配合：直接走默认 */
			continue;
		}
		err = 0;
		hold_p = (pon & 0x80u) ? hold_p + 1 : 0;   /* 电源 */
		hold_g = (gpio & 0x01u) == 0 ? hold_g + 1 : 0; /* 音量下（低有效） */
		if (hold_g >= HOLD_MIN)
			return KEY_VOL_DOWN;
		if (hold_p >= HOLD_MIN)
			return KEY_POWER;
		if (deadline) {
			uint64_t cv;
			__asm__ volatile("mrs %0, CNTVCT_EL0" : "=r"(cv));
			if (cv >= deadline)
				return 0;
		}
	}
	return 0;
#else
	/* N3 诊断（SEL_WINDOW=0，批 #142）：窗体跳过直走默认。N2 真机二分
	 * （build-combined-boot run 52042077295 artifact，同源 v7）：
	 * default-android-nokeys ≤25s 进安卓 vs default-android（keys）挂死
	 * → 挂死面 isolated 到 keys 件保护窗链；本窗=选择器内唯一 SPMI
	 * observer 消费者，该通道只在 UEFI DXE 期活体验证过、ABL 交棒态
	 * 从未验证（领先假设：MMIO 读总线 stall = 定屏零枚举症状）。 */
	return 0;
#endif
}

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
	"b chv_abort_go\n"  ".balign 0x80\n"   /* FI cur EL */
	"b chv_abort_go\n"  ".balign 0x80\n"   /* SE cur EL */
	"b chv_abort_go\n"  ".balign 0x80\n"   /* S  cur EL, SP_ELx */
	"b chv_abort_go\n"  ".balign 0x80\n"   /* I  */
	"b chv_abort_go\n"  ".balign 0x80\n"   /* FI */
	"b chv_abort_go\n"  ".balign 0x80\n"   /* SE */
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
#endif /* SEL_KEYS */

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
 * 到我们的表。EL 分派按 v5 铁律（#4→EL1 / #8→EL2 / 其余→EL3）。
 * N3（批 #142）：SEL_NOVBAR=1 时本函数与 disarm 同摘（二阶分离 VBAR 劫持
 * 链；SP 槽 0x898 由 _start 写、restore_sp_and_jump 读，不受影响）。 */
#if !SEL_NOVBAR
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
		: "x9", "x10", "x11", "x12", "memory");
}

#endif /* !SEL_NOVBAR */

/* 解除武装：恢复原 VBAR + 原 DAIF（正常走完窗口 / 提前收工的路径）。 */
#if !SEL_NOVBAR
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
		: "x9", "x10", "x11", "memory");
}

#endif /* !SEL_NOVBAR */

/* 恢复交接态原 SP 并立即跳走：恢复之后到目标入口之间【零指令、零访存】，
 * 彻底杜绝编译器在旧 SP 语境下再写栈。 */
static inline void restore_sp_and_jump(uintptr_t tbl, uintptr_t target)
{
	/* 注意：x9 是隐式工作寄存器，必须进 clobber——否则 clang 可把 %1 分进
	 * x9，被 ldr 覆盖后 br 跳到「保存的原 SP」上（v4 default-android/uefi
	 * 双 900E 的确切根因，nokeys 无此函数所以独活）。 */
	__asm__ volatile(
		"ldr x9, [%0, #0x898]\n"
		"mov sp, x9\n"
		"br  %1\n"
		:
		: "r"(tbl), "r"(target)
		: "x9", "memory");
	__builtin_unreachable();
}
#endif /* SEL_KEYS */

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
	{	/* keys 件到此分叉：两条支路都经 restore_sp_and_jump 原子收尾。
		 * tbl 必须用【符号差】：本镜像链接地址=0 且运行时被整体搬移，
		 * (uintptr_t)chv_vectors 经 adr 取到的是已重定位的运行时全地址
		 * (L+0x2400800)，再叠加 base 即双重基数 → ldr 垃圾地址 → v4 件
		 * 双 target 900E 的真凶（9f04cc9 反汇编实证）。
		 * chv_vectors - &_start 是纯链接期常数，运行时不变量。 */
		uintptr_t tbl = self + ((uintptr_t)chv_vectors - (uintptr_t)&_start);
		/* v6（2026-12-25 用户需求）：逃逸窗双态常开 + 翻转语义。v5 只
		 * 在 to_uefi=1（默认 UEFI）态开窗口（逃逸=本次回 Android），
		 * Android 默认态无键窗直跳。现无论默认哪边，~3s 窗内按住音量下
		 * 或电源 ≥150ms = 本次翻转到另一边（不重刷请求页、不持久化）。
		 * 页无效/全零/垃圾的安全基线不变（to_uefi 起跳 0），逃逸键 =
		 * 用户显式意图，翻转照常生效。 */
#if !SEL_NOVBAR
		arm_protection(tbl, x0, base + SHIM_KREL);
#endif
		if (keys_escape_window())
			to_uefi = !to_uefi;   /* 本次翻转；不重刷、不持久化 */
#if !SEL_NOVBAR
		disarm_protection(tbl);
#endif
		if (to_uefi) {
			__asm__ volatile("mov x0, %0" :: "r"(x0) : "x0");
			restore_sp_and_jump(tbl, base + SHIM_KREL);
		}
	/* 进安卓：x0 必须【原样保留 ABL 交来的 DTB 地址】（arm64 boot 协议）；
	 * v4.2 清零 x0 → 内核找不到 DTB 早死，屏停在 ABL 橙色警告（实测）。
	 * v7（N1 修复，批 #141）：x4-x7 同样清零——arm64 boot 协议 x1-x7 应
	 * 全 0；keys 件 C 帧/SPMI 轮询会污染 x4-x7（nokeys 76B 件无此污染面，
	 * 当年真机可用不矛盾）；x4 未清=代码级实锤缺陷（接手人补充文件嫌疑②）。
	 * 清零在 mov x0 之后执行，%0 即便被分入 x4-x7 也是先读后清，顺序安全。 */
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
