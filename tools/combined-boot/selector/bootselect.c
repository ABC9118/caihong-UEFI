/* caihong 合体 BOOT 选择器（M1.5）
 *
 * 运行环境：ABL 把 kernel 段整体加载到某基址后跳 Image 入口；Image 的 code1
 * 被改成 B 到本文件（krel = SEL_KREL）。此时 MMU 关闭、EL 由 ABL 决定，
 * 原厂内核尚未执行 relocate_kernel，所以「基址 + krel」就是运行时真实地址。
 *
 * 本文件只做一件事：读请求页 -> 进 Android 原厂 stext，或进 BootShim。
 * 位置无关：所有地址由 adr 取自身 PC 再减 SEL_KREL 得到基址，链接地址任意。
 *
 * 故意不做的事（放 M2）：3 秒 PMIC 音量键窗口（要 SPMI 直读，参考 mojito
 * 的 full startup picker），以及任何 UFS 写入。所以本版本切默认项靠写请求页
 * （已实测 Android/Windows 裸写该分区可用），不需要安卓 app。
 *
 * SPDX 与上游无关，本工程原创。
 */
#include <stdint.h>

#define REQ_MAGIC     0x43485342u   /* 'CHSB' */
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

void _start(void)
{
	uintptr_t self = pc_here();
	uintptr_t base = self - SEL_KREL;          /* kernel 段运行时基址 */
	volatile const uint32_t *r =
		(volatile const uint32_t *)(base + REQ_KREL);

	uint32_t magic  = r[0];
	uint32_t target = r[1];
	uint32_t inv    = r[2];

	/* 只有 magic 正确且 target/~target 自洽才认；其余（全零、垃圾、半写）
	 * 一律退回 Android，保证任何异常下设备仍可正常开机。 */
	int to_uefi = (magic == REQ_MAGIC && target == TARGET_UEFI &&
			inv == (target ^ 0xFFFFFFFFu));

	jump(base + (to_uefi ? SHIM_KREL : ANDROID_STEXT));

	for (;;)
		__asm__ volatile("wfi");
}
