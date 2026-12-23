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
SEL_CC      ?= clang
SEL_LD      ?= ld.lld
SEL_OBJCOPY ?= llvm-objcopy
SEL_NM      ?= llvm-nm
OUT         ?= build

SEL_KREL      ?= 0x2400000
REQ_KREL      ?= 0x23F0000
SHIM_KREL     ?= 0x2410000
ANDROID_STEXT ?= 0x1C3AFC4
MAX_BYTES     ?= 65536

DEFS = -DSEL_KREL=$(SEL_KREL)UL -DREQ_KREL=$(REQ_KREL)UL \
       -DSHIM_KREL=$(SHIM_KREL)UL -DANDROID_STEXT=$(ANDROID_STEXT)UL

# 裸机、无 PIC/GOT、只用通用寄存器、禁止非对齐访问（MMU 关闭态）。
CFLAGS = -ffreestanding -fno-pic -fno-pie -fno-builtin -fno-common \
         -fno-stack-protector -fno-asynchronous-unwind-tables \
         -mgeneral-regs-only -mstrict-align -Os -Wall -Werror \
         --target=aarch64-none-elf

# 只用 lld 稳定支持的选项：不加 --orphan-handling=error（.comment/.note 会被判孤儿
# 而直接报错），也不加 --no-rosegment（objcopy -O binary 只导 PT_LOAD，与段属性无关）。
LDFLAGS = -static --entry=_start --image-base=0 --build-id=none

OBJS = $(OUT)/bootselect.o
BIN  = $(OUT)/selector.bin

.PHONY: all clean check
all: $(BIN) check

# 先挡住“宿主编译器”：clang 交叉到 aarch64-none-elf 时 -dumpmachine 含 aarch64，
# 而 make 内建 cc（x86 gcc）不含 —— 直接报错，不再产生看不懂的 unrecognized option。
guard:
	@mach=$$($(SEL_CC) -dumpmachine 2>/dev/null); \
	case "$$mach" in \
	  aarch64*|arm64*) echo "  compiler $($(SEL_CC) --version | head -1) [$$mach]" ;; \
	  *) echo "ERROR: $($(SEL_CC) --version 2>&1 | head -1) 的目标是 $$mach，不是 aarch64。" >&2; \
	     echo "       请确认 make 使用 SEL_CC=clang（勿用内建 CC）" >&2; exit 1 ;; \
	esac

$(OUT):
	mkdir -p $(OUT)

$(OBJS): bootselect.c | $(OUT) guard
	$(SEL_CC) $(CFLAGS) $(DEFS) -c $< -o $@

$(BIN): $(OBJS) | guard
	$(SEL_LD) $(LDFLAGS) -o $(OUT)/selector.elf $(OBJS)
	$(SEL_OBJCOPY) -O binary $(OUT)/selector.elf $@

check: $(BIN)
	@sz=$$(stat -c %s $(BIN)); \
	echo "selector.bin = $$sz bytes (limit $(MAX_BYTES))"; \
	test $$sz -le $(MAX_BYTES) || { echo "ERROR: 选择器超出 64 KiB 槽位"; exit 1; }; \
	test $$((sz % 4)) -eq 0 || { echo "ERROR: 尺寸不是 4 的倍数"; exit 1; }; \
	$(SEL_NM) $(OUT)/selector.elf | grep -q ' T _start' || { echo "ERROR: 缺 _start"; exit 1; }; \
	base=$$($(SEL_NM) $(OUT)/selector.elf | awk '$$3=="_start"{print $$1}'); \
	test "$$base" = "0000000000000000" || { echo "ERROR: _start 不在 blob 偏移 0（$$base）"; exit 1; }; \
	echo "  _start @ blob 0  OK（自身用 adr 取 PC，链接地址无关）"

.PHONY: guard

clean:
	rm -rf $(OUT)
