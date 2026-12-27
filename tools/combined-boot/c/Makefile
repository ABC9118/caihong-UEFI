# caihong 合体 BOOT 组装/校验器（C 移植版）构建
#
# 一份源码两用：
#   make                                          # 原生构建（CI 黄金回归对账 Python 版）
#   make CC=aarch64-linux-android24-clang STATIC=1 OUT=combine-caihong-boot-aarch64 \
#        TARGET_ARCH=aarch64                     # 安卓 App 静态件（Release 资产，App 捆绑 su 执行）
#
# 布局/守卫/自检链与 ../combine_caihong_boot.py 逐函数同口径；请求页写者=v1 默认
# （与选择器 v11 读者 + 主仓 Python packer 三方自洽；--protocol chsb2 产 CHSB2
# v2 对照/前瞻件，待选择器读者升级 + #138 packer apply 后切默认）。有意收紧：
# FD 尺寸守卫无条件化（Python 版 append 模式缺口）。
# 构建纪律：只在 GitHub Actions（Ubuntu 官方源）里交叉编译；本机（Windows）仅做语法门。
# NET-C4 返工：guard 探针加 readelf Machine 断言（TARGET_ARCH=aarch64 交叉口径启用；
# 原生口径不断言；readelf 不在=宿主语法门 SKIP 记录）。

CC      ?= cc
OUT     ?= combine-caihong-boot
TARGET_ARCH ?=
STATIC_CFLAGS =
ifeq ($(STATIC),1)
STATIC_CFLAGS = -static
endif
CFLAGS  = -O2 -std=gnu11 -Wall -Wextra -Werror $(STATIC_CFLAGS)
SEL_READELF ?= llvm-readelf

.PHONY: all guard check clean
all: guard $(OUT)

guard:
	@printf 'int caihong_probe(void) { return 0; }\n' > probe.c
	$(CC) $(CFLAGS) -c probe.c -o probe.o
	@machine=$$($(SEL_READELF) -h probe.o 2>/dev/null | awk -F: '/Machine/{gsub(/^ +/,"",$$2); print $$2}'); \
	if [ -z "$$machine" ]; then \
	  echo "  guard: compiler probe OK (CC=$(CC)) [readelf 不在=宿主语法门口径，Machine 断言 SKIP]"; \
	elif [ -z "$(TARGET_ARCH)" ]; then \
	  echo "  guard: compiler probe OK (CC=$(CC), Machine=$$machine, 原生口径不断言)"; \
	elif [ "$(TARGET_ARCH)" = "aarch64" ]; then \
	  case "$$machine" in \
	    *AArch64*) echo "  guard: Machine=$$machine OK (aarch64 交叉口径)";; \
	    *) echo "ERROR: guard Machine='$$machine' != AArch64（CC 误传宿主编译器？）" >&2; exit 1;; \
	  esac; \
	else \
	  echo "ERROR: TARGET_ARCH 只接受空或 aarch64（given '$(TARGET_ARCH)'）" >&2; exit 1; \
	fi
	@rm -f probe.c probe.o

$(OUT): combine_caihong_boot.c
	$(CC) $(CFLAGS) $< -o $@

check: all
	@echo "黄金回归入口：tests/run_golden.sh <repo_root> <c_binary>（bash 环境；Windows 宿主用 gen_combined_ctool.py 等价门）"

clean:
	rm -f $(OUT) probe.c probe.o
