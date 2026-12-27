# caihong 合体 BOOT 选择器 —— 只在 GitHub Actions（Linux）里编译。
# 本机（Windows）无 AArch64 工具链，PROJECT-STATE.md §2.3 也禁止本地构建。
#
#   make OUT=build            # 默认 SEL_CC=clang SEL_LD=ld.lld SEL_OBJCOPY=llvm-objcopy
#   make SEL_CC=aarch64-linux-gnu-gcc CFLAGS=...   # 走 GCC 时须自行去掉 clang 专用的 --target=
#   make host-test            # 宿主逻辑单测（chv_fdt/chv_chsb2 纯 C 模块，CI 步）
#
# 布局常量由 combine_caihong_boot.py 的 verify 结果给出（原厂镜像已 sha256 钉死，
# 所以这些值是固定的）；换原厂镜像必须重新取值，否则 combine 阶段的自检会拒绝。

# 注意：不能用 CC/LD 这类名字！make 内建变量已把它们定义为 cc/ld，
# `CC ?= clang` 会被静默跳过（run#51269051652 就是这么用宿主 x86 gcc 编
# aarch64 而报 unrecognized option）。这里一律用 SEL_ 前缀。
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
SEL_FDTGATE   ?= 1
SEL_GRAPHICS  ?= 1

DEFS = -DSEL_KREL=$(SEL_KREL)UL -DREQ_KREL=$(REQ_KREL)UL \
       -DSHIM_KREL=$(SHIM_KREL)UL -DANDROID_STEXT=$(ANDROID_STEXT)UL \
       -DSEL_KEYS=$(SEL_KEYS) -DSEL_PROBE=$(SEL_PROBE) \
       -DSEL_FDTGATE=$(SEL_FDTGATE) -DSEL_GRAPHICS=$(SEL_GRAPHICS)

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

# 宿主逻辑单测（纯 C 模块；chv_keys/bootselect 含 aarch64 asm mrs 指令，
# 不参与宿主编译链接；chv_picker 以 -fsyntax-only 纳入语法门（见 host-test）。
HOST_CC      ?= cc
HOST_CFLAGS  = -std=c11 -O1 -Wall -Wextra -Werror

OBJS = $(OUT)/bootselect.o $(OUT)/chv_fdt.o $(OUT)/chv_chsb2.o \
       $(OUT)/chv_keys.o $(OUT)/chv_picker.o
BIN  = $(OUT)/selector.bin

.PHONY: all clean check guard host-test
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

$(OUT)/bootselect.o: bootselect.c chv_chsb2.h chv_fdt.h chv_keys.h chv_picker.h | $(OUT) guard
	$(SEL_CC) $(CFLAGS) $(DEFS) -c $< -o $@
$(OUT)/chv_fdt.o: chv_fdt.c chv_fdt.h | $(OUT) guard
	$(SEL_CC) $(CFLAGS) $(DEFS) -c $< -o $@
$(OUT)/chv_chsb2.o: chv_chsb2.c chv_chsb2.h | $(OUT) guard
	$(SEL_CC) $(CFLAGS) $(DEFS) -c $< -o $@
$(OUT)/chv_keys.o: chv_keys.c chv_keys.h | $(OUT) guard
	$(SEL_CC) $(CFLAGS) $(DEFS) -c $< -o $@
$(OUT)/chv_picker.o: chv_picker.c chv_picker.h chv_keys.h chv_font.h | $(OUT) guard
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

# 宿主逻辑单测：walker 门控用例 + CHSB2 仲裁用例（test_main.c 内 assert）。
# 语法门：chv_picker.c（连带 chv_font.h/chv_picker.h/chv_keys.h）freestanding
# -fsyntax-only——asm 均在 __aarch64__ 守卫内（yield 为 hint，语法检查不校验
# 助记符），宿主不生成代码；MG-R2 类 freestanding 适配断裂在此本地即暴露。
host-test: | $(OUT)
	$(HOST_CC) $(HOST_CFLAGS) -ffreestanding -fsyntax-only -I. chv_picker.c
	$(HOST_CC) $(HOST_CFLAGS) -I. -o $(OUT)/hosttest tests/test_main.c chv_fdt.c chv_chsb2.c
	$(OUT)/hosttest
	python3 tests/run_host_tests.py

clean:
	rm -rf $(OUT)
