#!/usr/bin/env bash
set -euo pipefail
ROOT=/var/tmp/adsp_build
KIT=/var/tmp/iris_build/drivers/upstream-ref/SM8550Kit/include
IRISKIT=/var/tmp/iris_build/drivers/upstream-ref/QcomIris/kits/sm8550
LIBDIR=/var/tmp/iris_build/drivers/tb710iris/out/kmd
FREEST=/var/tmp/iris_build/drivers/tb710iris/inc_freestanding
K32_LIB=/var/tmp/iris_build/drivers/wdk-26100/sdk-arm64-um/c/um/arm64/kernel32.Lib
export PATH=/var/tmp/iris_build/bin:$PATH
mkdir -p "$ROOT/out" "$ROOT/pkg"

CFLAGS="--target=aarch64-pc-windows-msvc -ffreestanding -fno-builtin -fno-stack-protector -mno-stack-arg-probe -mgeneral-regs-only -O2 -Wall -Wextra -Wno-unused-parameter -Wno-unused-but-set-variable"

# 1) kernel driver
clang $CFLAGS -I"$ROOT" -I"$KIT" -I"$IRISKIT" ${FREEST:+-I"$FREEST"} -c "$ROOT/tb710adsp.c" -o "$ROOT/out/tb710adsp.obj"
clang $CFLAGS -I"$ROOT" -c "$ROOT/pad_dsp.c" -o "$ROOT/out/pad_dsp.obj"
clang $CFLAGS -I"$IRISKIT" -c "$IRISKIT/QcomRpmh.c" -o "$ROOT/out/QcomRpmh.obj"
clang $CFLAGS -DKERNEL -I"$ROOT" -c "$ROOT/QcomGlink.c" -o "$ROOT/out/QcomGlink.obj"
lld-link /NOLOGO /DRIVER:WDM /SUBSYSTEM:NATIVE,10.00 /OSVERSION:10.0 /BASE:0x1C0000000 /DYNAMICBASE /HIGHENTROPYVA /FIXED:NO /NXCOMPAT /TSAWARE:NO /INTEGRITYCHECK /INCREMENTAL:NO /ENTRY:DriverEntry /OUT:"$ROOT/out/tb710adsp.sys" "$ROOT/out/tb710adsp.obj" "$ROOT/out/QcomRpmh.obj" "$ROOT/out/QcomGlink.obj" "$ROOT/out/pad_dsp.obj" "$LIBDIR/ntoskrnl.lib"
llvm-readobj --file-headers "$ROOT/out/tb710adsp.sys" | grep -E "Machine|Subsystem|AddressOfEntryPoint" || true
sha256sum "$ROOT/out/tb710adsp.sys"

# 2) user-mode controller
export PATH="/var/tmp/llvm-mingw/bin:$PATH"
aarch64-w64-mingw32-clang -O2 -Wall -Wextra "$ROOT/adsp_ctl.c" -o "$ROOT/out/adsp_ctl.exe"

cp "$ROOT/out/tb710adsp.sys" "$ROOT/pkg/"
cp "$ROOT/tb710adsp.inf" "$ROOT/pkg/"
ls -lh "$ROOT/out/tb710adsp.sys" "$ROOT/out/adsp_ctl.exe"
