/* caihong 合体 BOOT 选择器（M2-v7：图形 picker + FDT 门控 + CHSB2 读者）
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
 *   M2-v4.2 (6ac8e2a)：default-android 卡 ABL 橙色警告屏、default-uefi 900E，
 *     反汇编逐条定案两桩（v5 全修）：
 *       A) CurrentEL 分派整体高一档（读值=EL<<2，代码把 #4 当 EL2 用）
 *          → EL1 交棒下 mrs vbar_el2 = 非法指令，arm/disarm/abort_go 全灭
 *          → default-uefi 必 900E，且异常兜底自身同病。
 *       B) 安卓支路 x0 清零 → 内核丢 DTB 早死在出画前 → 屏停橙色警告。
 *          arm64 boot 协议：x0 = DTB（ABL 原交值），x1-x3 = 0。
 *   M2-v5 (9f04cc9 反汇编定案后)：符号差寻址修双重基数，双 target 真机通过。
 *   M2-v6 (f1199f3，2026-12-25)：逃逸窗双态常开 + 翻转语义（无论默认哪边，
 *     ~3s 窗内按住音量下或电源 ≥150ms = 本次翻转到另一边，不重刷不持久）。
 *   M2-v7-FUSED (2026-12-27，融合批 #150)：GUI 线 v7 模块化骨架 × 主仓
 *     v9-v11 形态修复线融合注入——①逃逸窗 hand-asm 化（chv_keys.c
 *     ChvKeysEscapeWindow=naked noinline 单一同构块，v11 窗体逐字移植，
 *     块内零 bl，形态确定性=免疫编译器漂移；v6 C 编译窗体=#143 考古定案
 *     的回归毒物形态）；②arm/disarm 内联 asm clobber 加 "cc"（v11 根因
 *     同源预防：cmp 写 NZCV 未声明=标志链跨 asm 调度风险）；③翻转消费
 *     变量化（keys 先存局部变量=数据依赖，不跨 asm 标志链）；④x4-x7
 *     清零（v7 N1 修复原子，GUI 线从 v6 迁移缺失——android 收尾+nokeys
 *     路径双补足）；⑤单 guard+统一分叉（GUI 线继承 v6 正确结构，v9 双
 *     guard 硬跳缺陷从未引入本线）；⑥AAPCS 形参契约（真机挂死根治：
 *     selector_main(dtb_x0, self_x1) 以形参承接入口桩已置的 x0=DTB/x1=self，
 *     删除裸读物理寄存器的输出 asm——裸读未声明输入，可被后续调用的实参
 *     装配调度抢跑，self/DTB 双捕获垃圾 → base/tbl 全垃圾 → 分叉 br 垃圾
 *     地址 fault 停第一屏；bin 反asm实证，v11 monolith 无早期调用侥幸
 *     未爆，模块化读者调用引爆该潜伏 UB）。
 *   M2-v7 (GUI 批，2026-12-26)：图形 picker + FDT 门控 + CHSB2 读者。
 *     模块提取（chv_keys/chv_fdt/chv_chsb2/chv_picker/chv_font，v6 配方
 *     逐字迁移零行为变更）；新增门控优先级：bootmonitor.bootmode=
 *     recovery/poweroff_cg → 原厂直通（根治 recovery 边界，不画页不轮询）
 *     > sunuefi.boot=uefi → 强制 UEFI（调试通道）> CHSB2 请求页（v2 记录
 *     仲裁，v1 兼容）> Android 安全基线。图形前提 = walker 对 splash_region
 *     （0xD5100000/0x2B00000）的逐字证明；任何解析失败/证明缺失 = 回落
 *     v6 对称翻转键行为（安全方向）。设计参照 SunUEFI BSD 件自行实现
 *     （DESIGN-GUI-2026-12-26.md）；常量按本机 DTB 三证重导（设备相关禁抄）。
 *
 * v4 起设计不变量（v5/v6/v7 继承，逐条守）：
 *   1) VBAR 只在逃逸窗口那 ~3 秒内指向我们的表（keys 件）；
 *      窗口结束/异常兜底【都先恢复原 VBAR 再跳】任何系统。
 *   2) 私有栈只在 keys 件启用（C 帧需要）；跳 shim/stext 前恢复交接时原 SP。
 *   3) 数据槽（chv_vectors+0x880..0x89F）由 .org 钉死偏移；arm/abort 按
 *      表头恒定相对寻址，不依赖链接器函数排布。
 *   4) SEL_KEYS=0 诊断件 = 旧 76B nokeys 语义逐条复刻（只多 mov x1），零写、
 *      零 VBAR、零 SP 改动；SEL_PROBE=1 探针件再 +1 条 str。两件事各测各的。
 *   5) 逃逸窗/图形窗全程 DAIF 全掩（arm 起效、disarm/abort_go 恢复原值）：
 *      任何 pending/新到中断都不会打进我们的表；进 shim/stext 前 DAIF 必已复原。
 *   6) FDT walker/chsb2 读者纯只读、有界、byte-wise（-mstrict-align）、永不
 *      fault（垃圾指针/膨胀件 = 结构非法即回落，限界前提=DTB totalsize 自报，
 *      ABL 受信——v7 首次引入 DTB 内存读取，威胁模型同 v6 门控，M-F3 类记录）。
 *   7) 图形 picker 全程在 VBAR 武装 + DAIF 全掩窗内运行；窗内异常经
 *      abort_go 恢复原表无条件跳 shim（UEFI 侧；v6 继承行为，可恢复；非仲裁目标）。
 *   8) fb 写仅限 walker 逐字证明后的 splash_region（0xD5100000/0x2B00000），
 *      MMU-off 恒等映射直写；交棒任何系统前 dc cvac 全屏 + dsb（PoC 纪律）。
 *   9) 选择 boot-only：picker 不写请求页；持久化唯一通道 = CHSB2 写者三件
 *      （packer 构建期 / bootswitch.ps1 Windows 工程通道 / CaiHongSetDefault
 *      UEFI 产品通道，M4 门控）。
 *
 * 运行环境：ABL 把 kernel 段整体加载到某基址后跳 Image 入口；Image 的 code1
 * 被改成 B 到本文件（krel = SEL_KREL）。原厂内核尚未执行 relocate_kernel，
 * 「基址 + krel」就是运行时真实地址。⚠️ 本镜像链接地址=0 但运行时被整体搬移：
 * 取符号地址（adr）得到的是【运行时全地址】，与 base 叠加会双重基数（v4 血案）；
 * 跨段引用一律用「符号差 = 链接期常数」或「self + 常数」两种安全式。
 *
 * 行为（v7）：
 *   FDT 门控命中 bootmonitor.bootmode=recovery/poweroff_cg → 原厂 stext 直通
 *     （忽略请求页与键窗——recovery/充电边界根治）；
 *   FDT 门控命中 sunuefi.boot=uefi → 强制 BootShim（忽略请求页与键窗）；
 *   否则按 CHSB2 请求页：v2 记录仲裁（magic/ver/size/target/seq/crc/generation/
 *     reserved 全检）→ v1 兼容映射（magic/target/~target）→ 无效/全零/半写/
 *     垃圾一律回落 Android（安全基线不变）；
 *   图形件（SEL_GRAPHICS=1 且 splash_region 逐字证明）→ 3 秒图形 picker
 *     （音量上=ANDROID/音量下=UEFI/电源短按确认/导航重置倒计时/初始按住键
 *     无效/和弦不发射/读键失败走默认/倒计时结束进默认）；
 *   否则 → v6 对称翻转逃逸窗（~3s 内按住音量下或电源 ≥150ms = 本次翻转；
 *     融合批 #150 起 = v11 hand-asm 窗体形态，chv_keys.c ChvKeysEscapeWindow
 *     naked 单一同构块，块内零 bl，形态确定性免疫编译器漂移）。
 *
 * 按键配方（chv_keys.h，= uefi/caihongPkg/Drivers/CaiHongSpmiKeys 同一套
 * 活体验证常量；本机 RESIN=音量上/GPIO6=音量下，与 SunUEFI piano 相反——
 * 设备相关禁抄，以本机活证 + CaiHongSpmiKeys 驱动实例（RESIN=VOL_UP）
 *     + docs/input-device-analysis.md 极性表为准）。
 *
 * SPDX 与上游无关，本工程原创。
 */
#include <stdint.h>

#include "chv_chsb2.h"
#include "chv_fdt.h"
#include "chv_keys.h"
#include "chv_picker.h"

#define REQ_MAGIC      0x43485342u   /* 'CHSB'（CHSB2 记录沿用同 magic） */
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
#define SEL_KEYS 1                  /* 0 = 诊断件：旧 76B nokeys 语义复刻 */
#endif
#ifndef SEL_PROBE
#define SEL_PROBE 0                 /* 1 = 写探针（须配 SEL_KEYS=0）：+1 str */
#endif
#ifndef SEL_FDTGATE
#define SEL_FDTGATE 1               /* v7：FDT 门控（recovery/充电根治 + fb/键证明） */
#endif
#ifndef SEL_GRAPHICS
#define SEL_GRAPHICS 1              /* v7：图形 picker（缺失证明 = 回落 v6 键窗） */
#endif

static inline void jump(uintptr_t addr)
{
	__asm__ volatile("br %0" :: "r"(addr) : "memory");
	__builtin_unreachable();
}

#if SEL_KEYS
/* ---- 异常向量（arm 期才生效；当前 EL 8 项 → 全量恢复后跳 shim；
 * 低 EL 项内核未启动不可能命中，wfi 兜卫生）。.org 钉死数据槽偏移。 ----
 * v5 起 CurrentEL 分派铁律：读出值 = EL<<2（EL1→4 / EL2→8 / EL3→12）。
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

/* AAPCS 形参契约（融合批 #150 真机挂死修复，CI 轮 5）：入口桩三形态
 * （keys/nokeys/probe）b selector_main 前均已置 x0=ABL 交接 DTB、x1=self，
 * 恰为 AAPCS 前两个实参寄存器。原实现以输出 asm 裸读物理寄存器 x1/x0
 * 承接 self/DTB——裸读未声明为输入，寄存器分配器不知其被读，读者实参
 * 装配（add x1, sp, #0x20）被调度到 asm 之前执行，self/DTB 双捕获成
 * 垃圾 → base/tbl 全垃圾 → arm 武装 VBAR 到垃圾地址 → 窗体后分叉 br
 * 垃圾地址 fault → 停第一屏（bin 反asm实证：mov x21, x1 位于 add x1,
 * sp, #0x20 之后）。改走形参：值由调用约定承载，prologue 必先存后毁，
 * 构造性免疫调度器抢跑。 */
void selector_main(uint64_t dtb_x0, uintptr_t self_x1)
{
	uintptr_t base = self_x1 - SEL_KREL;       /* kernel 段运行时基址 */

	/* 1) CHSB2 请求页仲裁（v2 记录；v1 兼容；无效→NONE→Android 基线）。 */
	ChvPageReq req;
	unsigned pr = ChvReadRequestPage(
		(volatile const uint8_t *)(base + REQ_KREL), &req);
	int to_uefi = (pr != CHV_PAGE_NONE && req.Target == CHV_TARGET_UEFI);

	/* 2) FDT 门控（v7 新增；有界只读，arm_protection 之前执行——纯只读，
	 *    不触碰 VBAR/SP/DAIF 任一 v6 不变量；walker 自身设计为永不 fault）。
	 *    优先级：bootmode 直通 > sunuefi 显式路由 > 请求页（v6/v7 语义）。 */
	int passthrough = 0, force = 0, fb_ok = 0;
#if SEL_FDTGATE
	{
		ChvFdtResult fr = ChvFdtWalk((const uint8_t *)(uintptr_t)dtb_x0,
		                             CHV_FDT_MAX);
		if (fr.Gate == CHV_GATE_STOCK) {
			to_uefi = 0;               /* recovery/充电：直通原厂内核，根治边界 */
			passthrough = 1;           /* 不读页语义覆盖/不画页/不轮询键 */
		} else if (fr.Gate == CHV_GATE_UEFI) {
			to_uefi = 1;               /* sunuefi.boot=uefi：显式强制路由 */
			force = 1;
		}
		fb_ok = (fr.Proofs & CHV_PROOF_FB) != 0u;   /* splash_region 逐字证明 */
	}
#endif
#if !SEL_KEYS || !SEL_GRAPHICS
	/* 诊断件中间量 void 化（消费者组合覆盖：SEL_KEYS=0=keys 件摘除→
	 * passthrough/force/fb_ok 无消费者；SEL_GRAPHICS=0=picker 摘除→
	 * fb_ok 无消费者；CI round 2 nokeys / round 3 nographics 两构建门
	 * 实证；void 化已消费变量合法无警告）。FDT 路由输出（to_uefi 直赋）
	 * 照常生效不受影响——诊断件语义=无 SPMI/计数器代码调用，DTB 只读
	 * 门控保留。 */
	(void)passthrough; (void)force; (void)fb_ok;
#endif

#if SEL_KEYS
	{	/* keys 件到此分叉：所有支路都经 restore_sp_and_jump 原子收尾。
		 * tbl 必须用【符号差】：本镜像链接地址=0 且运行时被整体搬移，
		 * (uintptr_t)chv_vectors 经 adr 取到的是已重定位的运行时全地址
		 * (L+0x2400800)，再叠加 base 即双重基数 → ldr 垃圾地址 → v4 件
		 * 双 target 900E 的真凶（9f04cc9 反汇编实证）。
		 * chv_vectors - &_start 是纯链接期常数，运行时不变量。 */
		uintptr_t tbl = self_x1 + ((uintptr_t)chv_vectors - (uintptr_t)&_start);
		/* 融合批 #150：翻转消费变量化（keys 先存局部变量=数据依赖，不跨
		 * arm/disarm 内联 asm 标志链——v11 cc 修复的同源双保险）；逃逸窗
		 * = v11 hand-asm 形态（chv_keys.c ChvKeysEscapeWindow，naked 单一同
		 * 构块，块内零 bl，形态确定性免疫编译器漂移）。 */
		uint32_t keys = 0;
		arm_protection(tbl, dtb_x0, base + SHIM_KREL);
		if (!passthrough && !force) {
#if SEL_GRAPHICS
			if (fb_ok) {
				/* 图形 picker（3 秒，boot-only）。计数频率非法 = 回落
				 * v6 翻转窗（保持 v6 全路径可用性）。 */
				uint64_t freq = ChvCounterFreq();
				if (freq >= 1000000ull && freq <= 2000000000ull) {
					unsigned sel = ChvPickerChoose((unsigned)to_uefi, 1, freq);
					to_uefi = (sel != 0u);
					ChvPickerFinish((unsigned)to_uefi);
				} else {
					keys = ChvKeysEscapeWindow();
				}
			} else
#endif
			{
				/* v6 对称翻转逃逸窗（fb 未证明/图形关闭/门控关闭时原样可用；
				 * 融合批 #150 起 = v11 hand-asm 窗体，形态确定性）。 */
				keys = ChvKeysEscapeWindow();
			}
		}
		disarm_protection(tbl);
		if (keys)
			to_uefi = !to_uefi;   /* 本次翻转；不重刷、不持久化（变量化消费=数据依赖） */
		if (to_uefi) {
			__asm__ volatile("mov x0, %0" :: "r"(dtb_x0) : "x0");
			restore_sp_and_jump(tbl, base + SHIM_KREL);
		}
		/* 进安卓：x0 必须【原样保留 ABL 交来的 DTB 地址】（arm64 boot 协议）；
		 * v4.2 清零 x0 → 内核找不到 DTB 早死，屏停在 ABL 橙色警告（实测）。
		 * v7 N1 修复原子（融合批 #150 补足）：x4-x7 同样清零——arm64 boot
		 * 协议 x1-x7 应全 0；keys 件 C 帧/SPMI 轮询会污染 x4-x7（nokeys
		 * 76B 件无此污染面）；清零在 mov x0 之后执行，%0 即便被分入 x4-x7
		 * 也是先读后清，顺序安全。 */
		__asm__ volatile("mov x0, %0\nmov x1, xzr\nmov x2, xzr\nmov x3, xzr\n"
				 "mov x4, xzr\nmov x5, xzr\nmov x6, xzr\nmov x7, xzr"
				 :: "r"(dtb_x0) : "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7");
		restore_sp_and_jump(tbl, base + ANDROID_STEXT);
	}
#endif

	if (to_uefi) {
		__asm__ volatile("mov x0, %0" :: "r"(dtb_x0) : "x0");
		jump(base + SHIM_KREL);
	}

	/* 进原厂内核：x0 = ABL 交棒的原 DTB 指针（协议要求），x1-x7 = 0
	 * （融合批 #150：与 keys 支路同口径清零 x4-x7——nokeys 件无污染面，
	 * 协议健壮性一致；v7 N1 修复原子补足）。 */
	__asm__ volatile("mov x0, %0\nmov x1, xzr\nmov x2, xzr\nmov x3, xzr\n"
			 "mov x4, xzr\nmov x5, xzr\nmov x6, xzr\nmov x7, xzr"
			 :: "r"(dtb_x0) : "x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7");
	jump(base + ANDROID_STEXT);

	for (;;)
		__asm__ volatile("wfi");
}
