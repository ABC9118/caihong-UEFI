@echo off
setlocal enabledelayedexpansion
rem ============================================================================
rem  caihongkeys-helper build - ARM64 Win32 user-mode helper (MSVC cl, static CRT).
rem  Drains \\.\CaiHongKeys events and injects keystrokes via SendInput.
rem ============================================================================
set "VSWHERE=C:\PROGRA~2\Microsoft Visual Studio\Installer\vswhere.exe"
"%VSWHERE%" -latest -products * -property installationPath > "%TEMP%\_vs_keys.txt" 2>nul
set "VS="
set /p VS=<"%TEMP%\_vs_keys.txt"
if not defined VS ( echo [ERR] VS not found & exit /b 1 )
set "VCVARS=%VS%\VC\Auxiliary\Build\vcvarsamd64_arm64.bat"
if not exist "%VCVARS%" ( echo [ERR] %VCVARS% missing & exit /b 1 )
call "%VCVARS%" >nul
if errorlevel 1 ( echo [ERR] vcvars failed & exit /b 1 )

if not exist out mkdir out
cl /nologo /W3 /O2 /MT /GS /DUNICODE /D_UNICODE /Fo:out\ /Fe:out\caihongkeys.exe ^
   caihongkeys-helper.c ^
   /link /SUBSYSTEM:WINDOWS /ENTRY:wWinMainCRTStartup /MACHINE:ARM64 kernel32.lib user32.lib
if errorlevel 1 ( echo [ERR] helper build failed & exit /b 1 )

echo [OK] built out\caihongkeys.exe
exit /b 0
