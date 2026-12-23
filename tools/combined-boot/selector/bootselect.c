/* caihong 合体 BOOT 选择器（M2：SPMI 音量键逃逸窗口）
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

static inline uintptr_t pc_here(void)
{
	uintptr_t a;
	__asm__ volatile("adr %0, ." : "=r"(a));
	return a;
}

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

void _start(void)
{
	uintptr_t self = pc_here();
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
