/* caihong 合体 BOOT 选择器（M2-v3：私有栈 + SPMI 音量键逃逸窗口）
 *
 * v3 根因修复（2026-12-23 实测定案）：M2-v1/v2 双 900E 的真凶是【栈】，不是
 * SPMI——反汇编证实 keys 版入口第一条就是 sub sp/sp+#0x70 + 7×stp，先于
 * target 分支执行；而 ABL→内核交接态 SP 不可靠（原厂 head.S 与 M1.5 可用的
 * 76B 选择器、88B nokeys 版全部零栈访问，故只有 keys 版 target=0/1 双崩）。
 * v3 起 _start 为 naked 桩：先用自身 PC 在【选择器槽内零填充区】(self+0xFE00,
 * 位于代码与 64KiB 槽尾 shim 之间，img 已核验全零) 立私有栈，再按
 * CurrentEL 装 VBAR（异常表把一切当前 EL 异常兜到 shim = 放弃窗口进 UEFI），
 * 然后才进 C。兜底所需「ABL 的 x0 / shim 运行时地址」不用保留寄存器
 * （clang aarch64 不支持 -ffixed-xNN），而是写进向量表页 +0x880/+0x888
 * 数据槽，chv_abort_go 按表头恒偏移取回。
 *
 * 运行环境：ABL 把 kernel 段整体加载到某基址后跳 Image 入口；Image 的 code1
 * 被改成 B 到本文件（krel = SEL_KREL）。此时 MMU 关闭、EL 由 ABL 决定，
 * 原厂内核尚未执行 relocate_kernel，所以「基址 + krel」就是运行时真实地址。
 *
 * 本版本行为：
 *   target=0（Android 默认）→ 立即跳原厂 stext，零延迟、不碰任何外设；
 *   target=1（UEFI 默认）  → 开一个 ~3 秒逃逸窗口：按住【音量下】或【电源】
 *                            ≥150ms → 本次改回 Android（不持久化——RAM 写了
 *                            重启即失，持久化默认项由 Android 侧 dd / 未来
 *                            EDK2 侧写分区完成）。窗口内无按键 → 照常进 UEFI。
 *   请求页缺失/损坏         → 一律 Android（安全基线不变）。
 *
 * 按键读取配方 = uefi/caihongPkg/Drivers/CaiHongSpmiKeys（本设备活体验证：
 * ARB 可读、无 XPU fault、APID PON=533 GPIO6=559）：
 *   SPMI arb v2：ARB_CORE 0x0C400000 / ARB_CFG 0x0C42D000 / ARB_OBS 0x0C440000
 *   APID 搜索：CORE+0x2000+4*I 的 ((map>>8)&0xFFF)==PPID 且 CFG+4*I owner==0
 *   读一字节：OBS+0x20*A 写命令 (1<<27)|((addr&0xFF)<<4)，+8 bit0 done/1-3 err，
 *   数据 +0x18。PMK8550 PON PPID 0x013 RT_STS 0x1310（bit7 电源/bit6 RESIN=音量上）；
 *   PM8550 GPIO6 PPID 0x18D RT_STS 0x8D10（bit0 低有效=音量下）。零 PMIC 写。
 *
 * 风险与纪律（为什么只在 target=1 时才探 SPMI）：
 *   - 若该物理区间在此阶段被 XPU 拒绝，外部同步异常无法在裸机里捕获。
 *     把风险面限制在「本来就会进我们 UEFI」的那次开机：最坏结果由
 *     Android 侧写 target=0 或重刷 default-android 恢复，永不影响安卓支路。
 *   - 时间上界三重：CNTVCT 3 秒截止 + 30000 次轮询硬顶（计数器冻结时兜底）
 *     + SPMI 自忙等 400 次短转（正常事务几十 us）。任何探测失败只回退默认，
 *     不存在无界循环。
 *   - 位置无关：所有地址由 adr 取自身 PC 再减 SEL_KREL 得到基址，链接地址任意。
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
#define ANDROID_STEXT 0x1C3AFC4UL   /* 原厂 Image code1 的原始目标 */
#endif
#ifndef SEL_KEYS
#define SEL_KEYS 1                  /* 0 = 诊断变体：完全不碰 SPMI/计数器 */
#endif
#ifndef SEL_PROBE
#define SEL_PROBE 0                 /* 1 = 写探针：与可用的无栈构建仅差一条 str */
#endif

static inline void jump(uintptr_t addr)
{
	__asm__ volatile("br %0" :: "r"(addr) : "memory");
	__builtin_unreachable();
}

#if SEL_KEYS
/* ---- SPMI arb v2（与 CaiHongSpmiKeys 同一套已验证常量） ---- */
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

/* 通用计数器：ARMv8 必存在，CNTVCT/CNTFRQ_EL0 读取不陷入（ABL 已使能 EL1）。
 * 冻结/异常由 WINDOW_ITERS 兜底，不做任何定时器使能写。 */
static inline uint32_t mmio32(uintptr_t addr)
{
	return *(volatile const uint32_t *)addr;
}

static inline void mmio32_w(uintptr_t addr, uint32_t val)
{
	*(volatile uint32_t *)addr = val;
}

/* observer 通道一字节 EXT_READL —— 与活体验证的 CaiHongSpmiKeys
 * ChKeysReadByte 逐条同序：只写 +0 命令字（+4 是保留字段，v1 在此写 0
 * 疑似打死 SPMI 状态机 → 合体 M2-v1 首测 default-uefi 掉 900E），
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
		/* 自忙等；此阶段未必有可用延时，循环本身即延时 */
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

/*
 * 逃逸窗口：poll PON/GPIO6 RT_STS，返回 KEY_POWER|KEY_VOL_DOWN 中按满
 * HOLD_MIN 次者；任何前置失败（ARB 不可读/APID 缺/事务连错）提前收工返回 0。
 * 音量上（RESIN）刻意不算逃逸——保留给 M3 图形菜单的方向键。
 */
static uint32_t keys_escape_window(void)
{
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
}
#else  /* SEL_KEYS == 0：诊断变体，不碰任何外设/系统寄存器 */
static uint32_t keys_escape_window(void) { return 0; }
#endif /* SEL_KEYS */

#if SEL_PROBE
/* v4 写探针（配 SEL_KEYS=0 构建 probwrite 诊断件）：23a727e 的 nokeys 已被
 * 实测定点为「能进 Windows」，而 b84bec8 的三个变体全崩。v3 相对旧件的唯一
 * 新增运行时行为 = ①两条 str（数据槽）②装 VBAR。default-android 与 UEFI
 * 继承链无关也崩，把嫌疑压到「本阶段能不能写内存」上（MMU 只读映射或 XPU
 * 锁）。本件与旧 88B nokeys 的唯一差异就是下面这一条 str 到槽内零区：
 *   能进 Windows  => 写没问题，v3 死于 VBAR 劫持 → v4 修兜底/回存原 VBAR；
 *   依旧 900E     => 此阶段任何 store 都致命 → 选择器全面转无栈手写 asm。
 * 不立私有栈、不碰向量表、不写 VBAR。 */
__attribute__((section(".text._start"))) __attribute__((naked)) void _start(void)
{
	__asm__ volatile(
		"adr   x8, 0\n"
		"mov   x1, x8\n"          /* selector_main 的 self，与 v3 桩一致 */
		"mov   x9, #0x2000\n"
		"add   x9, x8, x9\n"
		"str   xzr, [x9]\n"       /* ← 全件唯一新增行为 */
		"b     selector_main\n"
	);
}
#else /* !SEL_PROBE：v3 正式桩 + 向量表 */
/* ---- 异常向量（VBAR 指向，2KiB 对齐；当前 EL 的 8 项全部兜到 shim，
 * 即「窗口期任何异常 = 放弃逃逸、照常进 UEFI」；低 EL 项内核未启动、
 * 不可能命中，填 wfi 死循环只为卫生）。放在独立段 .text.vectors，
 * selector.ld 的 *(.text .text.*) 收到输出 .text，lld 按 sh_addralign
 * 自动留填充；objcopy 导出后仍在 64KiB 槽内。 ---- */
__asm__(
	".section .text.vectors, \"ax\"\n"
	".balign 2048\n"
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
/* 距表头恒 0x800（16×0x80 项）；数据槽 +0x880/+0x888 由入口桩写入。 */
"chv_abort_go:\n"
	"adr x8, chv_abort_go\n"
	"sub x8, x8, #0x800\n"       /* → chv_vectors（2KiB 对齐表头） */
	"ldr x0, [x8, #0x880]\n"     /* ABL 交接 x0 */
	"ldr x8, [x8, #0x888]\n"     /* shim 运行时地址 */
	"br  x8\n"
"chv_halt:\n"
	"1: wfi\n"
	"	b 1b\n"
	".previous\n"
);

/* naked 入口桩：顺序敏感，全程不压栈。独立段名让 selector.ld 第一行
 * 保证它在 blob 偏移 0（不赌编译器对同一 .text 里的函数排布）。 */
__attribute__((section(".text._start"))) __attribute__((naked)) void _start(void)
{
	__asm__ volatile(
		"adr   x8, 0\n"          /* self = 槽运行时基址（_start 钉在偏移 0） */
		"mov   x9, #0xFE00\n"
		"add   sp, x8, x9\n"      /* 私有栈顶：槽内零区，shim(self+0x10000) 之下 */
		"mov   x1, x8\n"          /* selector_main 从 x1 拿 self */
		"adr   x10, chv_vectors\n"
		"str   x0, [x10, #0x880]\n" /* 数据槽：ABL 交接 x0（clang 不支持 -ffixed，见 Makefile） */
		"mov   x9, #0x10000\n"
		"add   x11, x8, x9\n"
		"str   x11, [x10, #0x888]\n"/* 数据槽：shim 运行时地址（abort 兜底目标） */
		"mrs   x11, CurrentEL\n"
		"cmp   x11, #4\n"
		"b.eq  1f\n"               /* EL2 */
		"b.lo  2f\n"               /* EL1 */
		"msr   vbar_el3, x10\n"
		"b     3f\n"
		"1:msr   vbar_el2, x10\n"
		"b     3f\n"
		"2:msr   vbar_el1, x10\n"
		"3:b     selector_main\n"
	);
}
#endif /* SEL_PROBE */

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

	if (to_uefi && keys_escape_window()) {
		/* 本次覆盖回 Android；不重刷、不持久化 */
		to_uefi = 0;
	}

	if (to_uefi) {
		__asm__ volatile("mov x0, %0" :: "r"(x0) : "x0");
		jump(base + SHIM_KREL);
	}

	/* 进原厂内核前把 x0-x3 清 0（标准 loader 跳入约定，内核自行找 DTB）。 */
	__asm__ volatile("mov x0, xzr\nmov x1, xzr\nmov x2, xzr\nmov x3, xzr"
			 :: : "x0", "x1", "x2", "x3");
	jump(base + ANDROID_STEXT);

	for (;;)
		__asm__ volatile("wfi");
}
