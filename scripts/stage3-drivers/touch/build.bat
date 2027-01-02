@echo off
rem ============================================================================
rem  caihongtouch build - NT36532 WDM HID touch minidriver (ARM64).
rem  Same toolchain as the upstream tb710touch build.sh: clang --target=aarch64
rem  + lld-link against WDK km\arm64 import libs.  (MSVC cl cannot parse the
rem  freestanding wdm_arm64.h: __attribute__(always_inline) + __asm__ barriers.)
rem  The fw blob header is generated here from fw\FW_NT36532_HUAXING.img.
rem ============================================================================
setlocal enabledelayedexpansion
cd /d "%~dp0"
set "W10=C:\PROGRA~2\Windows Kits\10"

set "WV="
for /f "delims=" %%v in ('dir /b /ad /o-n "%W10%\Include" 2^>nul') do (
  if not defined WV if exist "%W10%\Include\%%v\km\wdm.h" set "WV=%%v"
)
if not defined WV ( echo [ERR] WDK km headers not found under %W10% - install WDK & exit /b 1 )
echo [cfg] WDK=%WV%
rem [diag] prove which source tree this build compiled (CI artifact-vs-source mismatch forensics, 2026-12-24)
git rev-parse HEAD
findstr /n "bb t1: map48-51" caihongtouch.c
findstr /n "T0 g161=" caihongtouch.c
findstr /n "TLMM_SPI48_PHYS" caihongtouch.c

python gen_fw_blob.py fw\FW_NT36532_HUAXING.img nvt_fw_blob.h
if errorlevel 1 ( echo [ERR] gen_fw_blob failed & exit /b 1 )

set "CLANG="
for %%c in (clang.exe) do if not defined CLANG if exist "%%~$PATH:c" set "CLANG=%%~$PATH:c"
if not defined CLANG if exist "C:\Program Files\LLVM\bin\clang.exe" set "CLANG=C:\Program Files\LLVM\bin\clang.exe"
if not defined CLANG ( echo [ERR] clang.exe not found & exit /b 1 )
set "LLD="
for %%c in (lld-link.exe) do if not defined LLD if exist "%%~$PATH:lld-link.exe" set "LLD=%%~$PATH:lld-link.exe"
if not defined LLD if exist "C:\Program Files\LLVM\bin\lld-link.exe" set "LLD=C:\Program Files\LLVM\bin\lld-link.exe"
if not defined LLD ( echo [ERR] lld-link.exe not found & exit /b 1 )
echo [cfg] CLANG=%CLANG%

if not exist out mkdir out
"%CLANG%" --target=aarch64-pc-windows-msvc -std=c11 -O0 -Wall -Wextra -ffreestanding -fno-stack-protector -fno-exceptions -mno-outline-atomics -mgeneral-regs-only -c caihongtouch.c -o out\caihongtouch.obj
if errorlevel 1 ( echo [ERR] compile failed & exit /b 1 )
"%LLD%" /DRIVER:WDM /SUBSYSTEM:NATIVE,10.0 /ENTRY:DriverEntry /NODEFAULTLIB /MACHINE:ARM64 /DYNAMICBASE /TSAWARE:NO /RELEASE /OPT:REF /OPT:ICF /OUT:out\caihongtouch.sys out\caihongtouch.obj ^
   /LIBPATH:"%W10%\Lib\%WV%\km\arm64" ntoskrnl.lib hidclass.lib hal.lib
if errorlevel 1 ( echo [ERR] link failed & exit /b 1 )
copy /y caihongtouch.inf out\ >nul
echo [OK] built out\caihongtouch.sys
rem [diag] artifact-vs-source fingerprint forensics (2026-12-24: CI sys lacked log strings present in the committed source)
echo [diag] source MD5:
certutil -hashfile caihongtouch.c MD5
echo [diag] sys string check:
findstr /c:"T0 g161=" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T0_g161 || echo SYS_MISSING_T0_g161
findstr /c:"T0 pins cfg48" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T0_pins || echo SYS_MISSING_T0_pins
findstr /c:"T0 raw:" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T0_raw || echo SYS_MISSING_T0_raw
findstr /c:"bb t1: map48-51" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_bb_t1 || echo SYS_MISSING_bb_t1
findstr /c:"bb t10: rst pulse done" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_bb_t10 || echo SYS_MISSING_bb_t10
findstr /c:"T1 build v1.4.0.38-cputhrottle live-package enabled" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_LIVE_PACKAGE_TAG_38 || echo SYS_MISSING_T1_LIVE_PACKAGE_TAG_38
findstr /c:"oeminit" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_OEMINIT_37 || echo SYS_MISSING_OEMINIT_37
findstr /c:"quietlog" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_QUIETLOG_36 || echo SYS_MISSING_QUIETLOG_36
findstr /c:"nowndump" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_NOWNDUMP_35 || echo SYS_MISSING_NOWNDUMP_35
findstr /c:"fastarm" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_FASTARM_34 || echo SYS_MISSING_FASTARM_34
findstr /c:"nodatagrace" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_NODATAGRACE_33 || echo SYS_MISSING_NODATAGRACE_33
findstr /c:"nbarm" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_NBARM_32 || echo SYS_MISSING_NBARM_32
findstr /c:"intconfirm" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_INTCONFIRM_30 || echo SYS_MISSING_INTCONFIRM_30
findstr /c:"intresync" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_INTRESYNC_31 || echo SYS_MISSING_INTRESYNC_31
findstr /c:"T1 wndump arm" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_WNDUMP_29 || echo SYS_MISSING_WNDUMP_29
findstr /c:"T1 int nodata" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_NODATA_29 || echo SYS_MISSING_NODATA_29
findstr /c:"T1 int backoff on" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_BACKOFF_29 || echo SYS_MISSING_BACKOFF_29
findstr /c:"T1 stuck-release" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_STUCK_NET_26 || echo SYS_MISSING_STUCK_NET_26
findstr /c:"T1 int gate on" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_INT_GATE_21 || echo SYS_MISSING_INT_GATE_21
findstr /c:"T1 int gate on (" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_GATE_REARM_24 || echo SYS_MISSING_GATE_REARM_24
findstr /c:"T1 arm tick run=" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_ARM_TICK_14_BUG || echo SYS_ARM_TICK_REMOVED_20_OK
findstr /c:"T1 fdfe direct reflash" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_DIRECT_RECOVER_19 || echo SYS_MISSING_DIRECT_RECOVER_19
findstr /c:"T1 susp first" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_SUSPECT_LOG_19 || echo SYS_MISSING_SUSPECT_LOG_19
findstr /c:"LOG WRAPPED: oldest half dropped" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_WRAP_FIX_18_OK || echo SYS_MISSING_WRAP_FIX_18_BUG
findstr /c:"T1 STARVE reflash" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_STARVE_REFLASH || echo SYS_MISSING_STARVE_REFLASH
findstr /c:"T1 win fd=" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_WIN_STATS || echo SYS_MISSING_WIN_STATS
findstr /c:"STOP threaddone wait begin" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_STOP_THREADDONE_080_OK || echo SYS_MISSING_STOP_THREADDONE_080_BUG
findstr /c:"CANCEL complete begin" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_CANCEL_COMPLETE_080_OK || echo SYS_MISSING_CANCEL_COMPLETE_080_BUG
findstr /c:"PNP enter minor=" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_PNP_ENTER_080_OK || echo SYS_MISSING_PNP_ENTER_080_BUG
findstr /c:"T1 loop body" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_LOOP_BODY_070_OK || echo SYS_MISSING_T1_LOOP_BODY_070_BUG
findstr /c:"T1 post-diag" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_POST_DIAG_070_OK || echo SYS_MISSING_T1_POST_DIAG_070_BUG
findstr /c:"T1 iter=0001 committed" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_COMMIT_070_OK || echo SYS_MISSING_T1_COMMIT_070_BUG
findstr /c:"T1 iter=" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_ITER_DIAG_OK || echo SYS_MISSING_T1_ITER_DIAG_BUG
findstr /c:"T1 timer begin" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_TIMER_DIAG_OK || echo SYS_MISSING_T1_TIMER_DIAG_BUG
findstr /c:"T1 read ret=" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_READ_DIAG_OK || echo SYS_MISSING_T1_READ_DIAG_BUG
findstr /c:"T1 dl part=" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_DL_PART_OK || echo SYS_MISSING_T1_DL_PART_BUG
rem [diag] T1 gate=1 machine proof (v1.4.0.3, after real-device T0' passed).
rem Both strings are inside the enabled T1 launch/thread path and must be present.
findstr /c:"T1 thread launch" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_THREAD_LAUNCH_OK || echo SYS_MISSING_T1_THREAD_LAUNCH_BUG
findstr /c:"T1 health" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_HEALTH_OK || echo SYS_MISSING_T1_HEALTH_BUG
rem [diag] touch-enrich gate=0 machine proof (2026-12-25): every string below
rem sits inside a TOUCH_RICH_REPORT/TOUCH_T1_PEN/TOUCH_T1_DOZE/TOUCH_T1_SLEEP
rem block, so the default build (all gates 0) must not contain them.
rem HAS = a gate was accidentally flipped or a patch misapplied.
findstr /c:"T1 pen sample" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_PEN_SAMPLE_BUG || echo SYS_MISSING_T1_PEN_SAMPLE_OK
findstr /c:"T1 doze resend" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_DOZE_RESEND_BUG || echo SYS_MISSING_T1_DOZE_RESEND_OK
findstr /c:"T1 dl tail" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_DL_TAIL_BUG || echo SYS_MISSING_T1_DL_TAIL_OK
findstr /c:"T1 sleep 0x11" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_SLEEP_SEND_BUG || echo SYS_MISSING_T1_SLEEP_SEND_OK
findstr /c:"T1 wake reflash" out\caihongtouch.sys >nul 2>&1 && echo SYS_HAS_T1_WAKE_REFLASH_BUG || echo SYS_MISSING_T1_WAKE_REFLASH_OK
exit /b 0
