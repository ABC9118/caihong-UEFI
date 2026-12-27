# caihong 合体 BOOT 选择器 —— 只在 GitHub Actions（Linux）里编译。
# 本机（Windows）无 AArch64 工具链，PROJECT-STATE.md §2.3 也禁止本地构建。
#
#   make OUT=build            # 默认 SEL_CC=clang SEL_LD=ld.lld SEL_OBJCOPY=llvm-objcopy
#   make SEL_CC=aarch64-linux-gnu-gcc CFLAGS=...   # 走 GCC 时须自行去掉 clang 专用的 --target=
#
# 布局常量由 combine_caihong_boot.py 的 verify 结果给出（原厂镜像已 sha256 钉死，
# 所以这些值是固定的）；换原厂镜像必须重新取值，否则 combine 阶段的自检会拒绝。

# 注意：不能用 CC/LD 这类名字！make 内建变量已把它们定义为 cc/ld，
# `CC ?= clang` 会被静默跳过（run#51269051652 就是这么用宿主 x86 gcc 编
# aarch64 而报 unrecognized option）。这里一律用 SEL_ 前缀。
#
# N3 诊断门控（批 #142）：SEL_WINDOW=0 摘逃逸窗（SPMI 唯一消费者）、
# SEL_NOVBAR=1 摘 VBAR 武装/解除；默认 1/0 = v7 行为逐字不变（仅多
# 预处理器指令）。门控变量同 SEL_KEYS/SEL_PROBE 经命令行传入。
SEL_CC      ?= clang
SEL_LD      ?= ld.lld
SEL_OBJCOPY ?= llvm-objcopy
SEL_NM      ?= llvm-nm
SEL_READELF ?= llvm-readelf
SEL_OBJDUMP ?= llvm-objdump
OUT         ?= build

SEL_KREL      ?= 0x2400000
REQ_KREL      ?= 0x23F0000
SHIM_KREL     ?= 0x2410000
ANDROID_STEXT ?= 0x1C3AFC4
MAX_BYTES     ?= 65536
SEL_KEYS      ?= 1
SEL_PROBE     ?= 0
SEL_WINDOW    ?= 1
SEL_NOVBAR    ?= 0

DEFS = -DSEL_KREL=$(SEL_KREL)UL -DREQ_KREL=$(REQ_KREL)UL \
       -DSHIM_KREL=$(SHIM_KREL)UL -DANDROID_STEXT=$(ANDROID_STEXT)UL \
       -DSEL_KEYS=$(SEL_KEYS) -DSEL_PROBE=$(SEL_PROBE) \
       -DSEL_WINDOW=$(SEL_WINDOW) -DSEL_NOVBAR=$(SEL_NOVBAR)

# 裸机、无 PIC/GOT、只用通用寄存器、禁止非对齐访问（MMU 关闭态）。
# 注意：clang/aarch64 不支持 -ffixed-xNN（run 51303428582 实测），所以
# x0/shim 兜底信息一律存向量表页数据槽（chv_vectors+0x880/0x888），
# 不依赖任何保留寄存器；私有栈在 naked 入口桩前 0x80 内立好。
CFLAGS = -ffreestanding -fno-pic -fno-pie -fno-builtin -fno-common \
         -fno-stack-protector -fno-asynchronous-unwind-tables \
         -mgeneral-regs-only -mstrict-align -Os -Wall -Werror \
         --target=aarch64-none-elf

# 只用 lld 稳定支持的选项；关键是 -T 链接脚本把 .text 钉在 0（否则 lld 默认会把
# _start 放在 0x10120 之类的位置，objcopy 出来的 blob 开头就不是代码）。
LDFLAGS = -static --entry=_start --image-base=0 --build-id=none -T selector.ld

OBJS = $(OUT)/bootselect.o
BIN  = $(OUT)/selector.bin

.PHONY: all clean check guard
all: $(BIN) check

# 探针守卫：编一个空函数，检查产物 ELF 的 Machine 是不是 AArch64。
# （不能用 clang -dumpmachine：它报的是宿主默认三元组 x86_64-pc-linux-gnu，
#   而我们只在命令行传 --target=，run#51269543529 就是被这条误判挡掉的。
#   真探针同时还能挡住宿主 gcc —— 它根本不认 -mstrict-align/--target=。）
guard: | $(OUT)
	@printf 'void caihong_probe(void) {}\n' > $(OUT)/probe.c; \
	if ! $(SEL_CC) $(CFLAGS) -c $(OUT)/probe.c -o $(OUT)/probe.o 2> $(OUT)/probe.err; then \
	  echo "ERROR: $(SEL_CC) 无法编译 aarch64 裸机代码：" >&2; sed 's/^/    /' $(OUT)/probe.err >&2; exit 1; \
	fi; \
	mach=$$($(SEL_READELF) -h $(OUT)/probe.o | awk -F: '/Machine/{gsub(/^ +/,"",$$2); print $$2}'); \
	case "$$mach" in \
	  *AArch64*) echo "  compiler probe -> $$mach  OK（SEL_CC=$(SEL_CC)）" ;; \
	  *) echo "ERROR: 探针产物 Machine='$$mach' 不是 AArch64，请检查 SEL_CC" >&2; exit 1 ;; \
	esac

$(OUT):
	mkdir -p $(OUT)

$(OBJS): bootselect.c | $(OUT) guard
	$(SEL_CC) $(CFLAGS) $(DEFS) -c $< -o $@

$(BIN): $(OBJS) selector.ld | guard
	$(SEL_LD) $(LDFLAGS) -o $(OUT)/selector.elf $(OBJS)
	$(SEL_OBJCOPY) -O binary $(OUT)/selector.elf $@

# 终极判据：blob 的头 4 字节必须等于 ELF 里 _start 处的机器码。
# 只有「_start 在地址 0」且「objcopy 从 0 导出」同时成立才会相等。
check: $(BIN)
	@sz=$$(stat -c %s $(BIN)); \
	echo "selector.bin = $$sz bytes (limit $(MAX_BYTES))"; \
	test $$sz -le $(MAX_BYTES) || { echo "ERROR: 选择器超出 64 KiB 槽位"; exit 1; }; \
	test $$((sz % 4)) -eq 0 || { echo "ERROR: 尺寸不是 4 的倍数"; exit 1; }; \
	$(SEL_NM) $(OUT)/selector.elf | grep -q ' T _start' || { echo "ERROR: 缺 _start"; exit 1; }; \
	base=$$($(SEL_NM) $(OUT)/selector.elf | awk '$$3=="_start"{print $$1}'); \
	test "$$base" = "0000000000000000" || { echo "ERROR: _start 不在地址 0（$$base）"; exit 1; }; \
	b0=$$(od -An -tx1 -N4 $(BIN) | tr -d ' \n'); \
	$(SEL_OBJCOPY) -O binary --only-section=.text $(OUT)/selector.elf $(OUT)/text.bin; \
	t0=$$(od -An -tx1 -N4 $(OUT)/text.bin | tr -d ' \n'); \
	echo "  blob[0:4]=$$b0  .text[0:4]=$$t0"; \
	test -n "$$t0" && test "$$b0" = "$$t0" || { echo "ERROR: blob 首字 != .text 首字（导出偏移错位）"; exit 1; }; \
	echo "  OK：blob 偏移 0 即 _start（自身用 adr 取 PC，链接地址无关）"

clean:
	rm -rf $(OUT)
