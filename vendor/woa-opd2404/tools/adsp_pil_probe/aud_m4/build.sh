#!/usr/bin/env bash
# Build tb710aud.sys (ARM64) with clang/lld against the locally extracted WDK headers and the
# import libs generated from portcls.sys/ntoskrnl.exe/hal.dll exports.
set -euo pipefail
DIR="$(cd "$(dirname "$0")" && pwd)"
LIBDIR="${LIBDIR:-/var/tmp/btbuild/woa-drivers/wdk-arm64/lib}"
WDK="${WDK:-/var/tmp/woa/wdk/c/Include/10.0.26100.0}"
OUT="$DIR/out"
mkdir -p "$OUT"

TARGET_COMMON=(
  --target=aarch64-pc-windows-msvc
  -ffreestanding -fno-stack-protector -mno-outline-atomics -mgeneral-regs-only
  -D_ARM64_=1 -DARM64=1 -D_WIN64_=1 -DWINNT=1 -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A000010
  -O2
  -Wno-nonportable-include-path -Wno-ignored-attributes -Wno-invalid-token-paste
)
INCLUDES=(-isystem "$OUT/casefix" -isystem "$WDK/km" -isystem "$WDK/km/crt" -isystem "$WDK/shared" -I"$DIR")

mkdir -p "$OUT/casefix"
for _ in $(seq 1 60); do
  miss=$(clang++ "${TARGET_COMMON[@]}" -std=c++17 "${INCLUDES[@]}" -fsyntax-only "$DIR/tb710aud.cpp" 2>&1 \
         | grep -o "fatal error: '[^']*' file not found" | head -1 \
         | sed "s/.*'\(.*\)'.*/\1/" || true)
  [ -z "$miss" ] && break
  src=$(find "$WDK/km" "$WDK/km/crt" "$WDK/shared" -iname "$(basename "$miss")" | head -1)
  [ -z "$src" ] && { echo "cannot resolve WDK header $miss"; exit 1; }
  ln -sf "$src" "$OUT/casefix/$miss"
done

echo "=== compiling tb710aud.cpp (ARM64 C++ PortCls) ==="
clang++ "${TARGET_COMMON[@]}" -std=c++17 -fms-extensions -fno-exceptions -fno-rtti \
  -Wall -Wextra -Wno-delete-non-abstract-non-virtual-dtor -Wno-unknown-warning-option \
  -Wno-unused-parameter -Wno-missing-field-initializers -Wno-missing-braces "${INCLUDES[@]}" \
  -c "$DIR/tb710aud.cpp" -o "$OUT/tb710aud.obj"

echo "=== linking tb710aud.sys ==="
lld-link \
  /DRIVER:WDM \
  /SUBSYSTEM:NATIVE,10.0 \
  /ENTRY:DriverEntry \
  /NODEFAULTLIB \
  /MACHINE:ARM64 \
  /FIXED:NO /DYNAMICBASE \
  /TSAWARE:NO \
  /RELEASE \
  /OPT:REF /OPT:ICF \
  /MERGE:_TEXT=.text \
  /OUT:"$OUT/tb710aud.sys" \
  "$OUT/tb710aud.obj" \
  "$LIBDIR/ntoskrnl.lib" \
  "$LIBDIR/hal.lib" \
  "$LIBDIR/portcls.lib"

cp "$DIR/tb710aud.inf" "$OUT/tb710aud.inf"
ls -la "$OUT/tb710aud.sys" "$OUT/tb710aud.inf"
llvm-objdump -p "$OUT/tb710aud.sys" | grep -E "Machine|Subsystem|AddressOfEntryPoint|DLL Name" -A 1 || true
