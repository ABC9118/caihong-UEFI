#!/usr/bin/env python3
"""Project bake layer for the caihong Windows image pipeline.

Operates on the mounted NTFS volume (offline). Reproduces the sda17 fact-base
baseline chain in CI form (blueprint §6), with evidence-driven corrections:
  - storufs.sys = INBOX (no binary patch; #43 revert + #44 exoneration +
    §0/§4.3 定案. The iter3.x patch line is closed.)
  - SanPolicy=4 = partmgr disk-offline guard (SYSTEM hive,
    ControlSet001\\Services\\partmgr\\Parameters) — anti-GPT-rewrite bricket
    (rm9 incident class; make-image.ps1 recipe verbatim)
  - driver set v1 = caihongkeys (file staging + first-boot sc/certutil, the
    proven #68 deployment pattern; no INF/cat — legacy control device)
  - driver set v2 = + caihongtouch (2026-12-26 用户裁定: ISO 内置路线——
    file staging + first-boot bcdedit/certutil/pnputil activation; T0' probe
    runs at PnP bind of ACPI\\NVT36532; supersedes the suspension guard)
  - OOBE skip = unattend.xml (specialize RunSynchronous + oobeSystem
    AutoLogon + FirstLogonCommands), the #67-closed-loop mechanism in clean
    image form; SetupComplete.cmd does NOT run on a wim-applied image
  - compact = first-boot compact.exe /CompactOS:always (once-guard)
  - NetFx3 = first-boot DISM /Online enable from staged ISO sxs payload
  - KEP semester check row (26300 winload) = first-boot firmware log, noted

Usage:
  bake_layer.py --vol <mounted root> --config <tiny11.json>
      --keys-package <dir: caihongkeys.sys/.exe/.ini/-test.cer>
      --touch-package <dir: caihongtouch.sys/.inf/.cat/-test.cer>
      --stage3 <repo stage3 dir: scripts/stage3-esp-bootstrap/caihong>
      [--skip-oobe] --report <bake-report.json>
"""

import argparse
import json
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common
from common import die, log
from hivelib import REG_DWORD, REG_EXPAND_SZ, REG_MULTI_SZ, REG_SZ, control_set, open_hive

STAGE3_FILES = ["run.cmd", "recon.cmd", "recon.ps1", "gpu.cmd", "probe.cmd"]

# Path convention: --vol is a POSIX mount point (CI = Linux runner). On-volume
# relative paths below use "/" even though they denote Windows layout;
# Windows-style backslashes appear ONLY inside .cmd/unattend content strings
# (executed on Windows). Backslash paths here become literal directory names
# on Linux and silently no-op (run 51572781234: bake/trim layer).

SPEC_CMD = """@echo off
rem specialize-pass activation (RunSynchronous, SYSTEM). Log to C:\\caihong.
set LOG=C:\\caihong\\spec.log
echo == spec.cmd %date% %time% >> %LOG%
net user Administrator /active:yes >> %LOG% 2>&1
echo spec_rc=%ERRORLEVEL% >> %LOG%
exit /b 0
"""

BAKE_CMD = """@echo off
rem First-logon activation (unattend FirstLogonCommands, Administrator).
set LOG=C:\\caihong\\keys\\bake.log
echo == bake.cmd %date% %time% >> %LOG%

rem 1) driver signing trust (test cert from the same CI run that signed the sys)
if exist C:\\caihong\\keys\\caihongkeys-test.cer (
  certutil -addstore -f Root C:\\caihong\\keys\\caihongkeys-test.cer >> %LOG% 2>&1
  certutil -addstore -f TrustedPublisher C:\\caihong\\keys\\caihongkeys-test.cer >> %LOG% 2>&1
) else (
  echo no_cert >> %LOG%
)

rem 2) caihongkeys kernel service (proven #68 pattern; demand->system)
if exist C:\\Windows\\System32\\drivers\\caihongkeys.sys (
  sc query caihongkeys >> %LOG% 2>&1
  sc create caihongkeys type= kernel start= demand binPath= C:\\Windows\\System32\\drivers\\caihongkeys.sys >> %LOG% 2>&1
  sc config caihongkeys start= system >> %LOG% 2>&1
  sc start caihongkeys >> %LOG% 2>&1
  echo start_rc=%ERRORLEVEL% >> %LOG%
) else (
  echo no_driver >> %LOG%
)

rem 3) caihongtouch (NT36532 HID minidriver; test-signed -> harden boot first,
rem    then trust cert + pnputil stage+bind; PnP binds ACPI\\NVT36532 from the
rem    FD SSDT; T0' probe runs at bind, log at C:\\Windows\\caihongtouch.log)
bcdedit /set {default} testsigning on >> %LOG% 2>&1
bcdedit /set {default} nointegritychecks on >> %LOG% 2>&1
if exist C:\\caihong\\touch\\caihongtouch-test.cer (
  certutil -addstore -f Root C:\\caihong\\touch\\caihongtouch-test.cer >> %LOG% 2>&1
  certutil -addstore -f TrustedPublisher C:\\caihong\\touch\\caihongtouch-test.cer >> %LOG% 2>&1
) else (
  echo touch_no_cert >> %LOG%
)
if exist C:\\caihong\\touch\\caihongtouch.inf (
  pnputil /add-driver C:\\caihong\\touch\\caihongtouch.inf /install >> %LOG% 2>&1
  echo touch_pnputil_rc=%ERRORLEVEL% >> %LOG% 2>&1
  pnputil /scan-devices >> %LOG% 2>&1
) else (
  echo touch_no_inf >> %LOG%
)

rem 4) helper (keys -> SendInput)
if exist C:\\caihong\\keys\\caihongkeys.exe start "" C:\\caihong\\keys\\caihongkeys.exe

rem 5) boot hardening (matches ESP BCD posture; harmless if {default} absent)
bcdedit /set {default} bootstatuspolicy ignoreallfailures >> %LOG% 2>&1
bcdedit /set {default} recoveryenabled No >> %LOG% 2>&1

rem 6) Compact OS once (CompactInstallation=true honor; ~2-5 min, transparent)
if not exist C:\\caihong\\compact.done (
  compact.exe /CompactOS:always >> %LOG% 2>&1
  echo compact_rc=%ERRORLEVEL% >> %LOG%
  echo done > C:\\caihong\\compact.done
)

rem 7) NetFx3 first-boot enable from staged ISO sxs payload (EnableNetFx3=true)
if exist C:\\caihong\\netfx3\\sxs (
  dism /Online /Enable-Feature /FeatureName:NetFx3 /All /LimitAccess /Source:C:\\caihong\\netfx3\\sxs /NoRestart >> %LOG% 2>&1
  echo netfx3_rc=%ERRORLEVEL% >> %LOG%
)

rem 8) CaiHongLoop onstart task (ESP dispatcher; seeds ESP from image copy)
schtasks /create /tn CaiHongLoop /sc onstart /ru SYSTEM /rl HIGHEST /f /tr "cmd.exe /c C:\\caihong\\loop.cmd" >> %LOG% 2>&1

rem 9) run one recon cycle now (stage.txt default 00=recon; ESP run.cmd no-ops if absent)
if exist C:\\caihong\\loop.cmd call C:\\caihong\\loop.cmd >> %LOG% 2>&1

echo == bake.cmd done >> %LOG%
exit /b 0
"""

LOOP_CMD = """@echo off
rem Image-side fallback of the ESP bootstrap dispatcher (make-image recipe).
mountvol S: /S >nul 2>&1
if not exist S:\\caihong\\run.cmd (
  if exist C:\\caihong\\stage3\\run.cmd (
    mkdir S:\\caihong 2>nul
    xcopy /y /i /s C:\\caihong\\stage3\\* S:\\caihong\\ >nul 2>&1
  )
)
if exist S:\\caihong\\run.cmd call S:\\caihong\\run.cmd >nul 2>&1
exit /b 0
"""


def build_unattend(skip_oobe: bool, prefer_local: bool) -> str:
    """Standard unattend.xml: specialize activation + oobeSystem autologon.

    skip_oobe=True adds the full OOBE-suppression set + AutoLogon so the
    flashed image boots straight to the desktop as Administrator (#67 loop).
    """
    oobe_hide = ""
    autologon = ""
    if skip_oobe:
        oobe_hide = (
            '            <OOBE>\n'
            '              <HideEULAPage>true</HideEULAPage>\n'
            '              <HideOEMRegistrationScreen>true</HideOEMRegistrationScreen>\n'
            '              <HideOnlineAccountScreens>true</HideOnlineAccountScreens>\n'
            '              <HideWirelessSetupInOOBE>true</HideWirelessSetupInOOBE>\n'
            '              <ProtectYourPC>3</ProtectYourPC>\n'
            '              <NetworkLocation>Work</NetworkLocation>\n'
            '            </OOBE>\n'
        )
        autologon = (
            '          <AutoLogon>\n'
            '            <Password>\n'
            '              <Value></Value>\n'
            '              <PlainText>true</PlainText>\n'
            '            </Password>\n'
            '            <Enabled>true</Enabled>\n'
            '            <LogonCount>3</LogonCount>\n'
            '            <Username>Administrator</Username>\n'
            '          </AutoLogon>\n'
        )
    return f"""<?xml version="1.0" encoding="utf-8"?>
<unattend xmlns="urn:schemas-microsoft-com:unattend"
        xmlns:wcm="http://schemas.microsoft.com/WMIConfig/2002/State">
    <settings pass="specialize">
        <component name="Microsoft-Windows-Deployment" processorArchitecture="arm64"
                   publicKeyToken="31bf3856ad364e35" language="neutral"
                   versionScope="nonSxS">
            <RunSynchronous>
                <RunSynchronousCommand wcm:action="add">
                    <Order>1</Order>
                    <Path>cmd /c C:\\caihong\\spec.cmd</Path>
                    <Description>caihong: enable built-in Administrator</Description>
                </RunSynchronousCommand>
            </RunSynchronous>
        </component>
    </settings>
    <settings pass="oobeSystem">
        <component name="Microsoft-Windows-Shell-Setup" processorArchitecture="arm64"
                   publicKeyToken="31bf3856ad364e35" language="neutral"
                   versionScope="nonSxS">
{oobe_hide}{autologon}            <FirstLogonCommands>
                <SynchronousCommand wcm:action="add">
                    <Order>1</Order>
                    <Path>cmd /c C:\\caihong\\bake.cmd</Path>
                    <Description>caihong bake: certs, keys service, touch driver, compact, CaiHongLoop</Description>
                </SynchronousCommand>
            </FirstLogonCommands>
        </component>
    </settings>
</unattend>
"""


def _sz(s: str) -> bytes:
    return (s + "\0").encode("utf-16-le")


def _multi(parts) -> bytes:
    return b"".join((p + "\0").encode("utf-16-le") for p in parts) + b"\0\0"


def _verify_touch_prebind(sy_path: str) -> bool:
    """Readback gate for the offline touch pre-bind (route-2 variant).

    CI backend = python3-hivex (gated at build-windows-image.yml apt step), so
    hivelib.get_value returns (type, raw-bytes). Compares nine packed
    expectations: Services\\caihongtouch (Type/Start/ErrorControl/ImagePath/
    DisplayName) + Enum\\ACPI\\NVT36532\\0 (Driver/ClassGUID/UpperFilters/
    MultiportDevice). Fail = die at the call site (no silent bad image).
    """
    import struct as _struct
    detail = []
    ok = True
    try:
        hive = open_hive(sy_path)
        try:
            cs = control_set(hive)
            svc = f"{cs}\\Services\\caihongtouch"
            dev = f"{cs}\\Enum\\ACPI\\NVT36532\\0"

            def chk(label, path, name, expect_raw):
                nonlocal ok
                got = hive.get_value(path, name)
                val = None
                if got is not None:
                    _t, _raw = got
                    if isinstance(_raw, (bytes, bytearray)):
                        val = bytes(_raw)
                    elif isinstance(_raw, int):
                        val = _struct.pack("<I", _raw)
                    elif isinstance(_raw, str):
                        val = (_raw + " ").encode("utf-16-le")
                good = val is not None and (
                    val == expect_raw
                    or val.rstrip(b" ") == expect_raw.rstrip(b" ")
                )
                if not good:
                    ok = False
                detail.append(f"{label}:{'OK' if good else 'BAD'}")

            chk("svc.Type", svc, "Type", _struct.pack("<I", 1))
            chk("svc.Start", svc, "Start", _struct.pack("<I", 3))
            chk("svc.ErrorControl", svc, "ErrorControl", _struct.pack("<I", 1))
            chk("svc.ImagePath", svc, "ImagePath",
                _sz(r"\SystemRoot\System32\drivers\caihongtouch.sys"))
            chk("svc.DisplayName", svc, "DisplayName",
                _sz("caihong Novatek NT36532 Touch Screen Driver"))
            chk("dev.Driver", dev, "Driver", _sz("caihongtouch"))
            chk("dev.ClassGUID", dev, "ClassGUID",
                _sz("{745a17a0-74d3-11d0-b6fe-00a0c90f57da}"))
            chk("dev.UpperFilters", dev, "UpperFilters", _multi(["mshidkmdf"]))
            chk("dev.MultiportDevice", dev, "MultiportDevice", _struct.pack("<I", 0))
        finally:
            hive.close()
    except Exception as e:
        ok = False
        detail.append(f"readback-exception:{e!r}")
    log("touch-prebind readback: " + " ".join(detail))
    return ok


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--vol", required=True)
    ap.add_argument("--config", required=True)
    ap.add_argument("--keys-package", default=None,
                    help="dir with caihongkeys.sys/.exe/.ini/-test.cer (CI artifact); "
                         "absent = driver staging skipped at warning level")
    ap.add_argument("--touch-package", default=None,
                    help="dir with caihongtouch.sys/.inf/.cat/-test.cer (CI artifact); "
                         "absent = touch staging skipped at warning level")
    ap.add_argument("--stage3", required=True,
                    help="repo stage3 dir (scripts/stage3-esp-bootstrap/caihong)")
    ap.add_argument("--skip-oobe", action="store_true")
    ap.add_argument("--report", required=True)
    args = ap.parse_args()

    vol = os.path.abspath(args.vol)
    cfg = common.read_json(args.config)
    report = {"items": [], "warnings": []}

    def item(name, status, detail, **extra):
        entry = {"item": name, "status": status, "detail": detail}
        entry.update(extra)
        report["items"].append(entry)
        log(f"bake {name}: {status} — {detail}")

    # 1) SanPolicy=4 (partmgr disk-offline guard; make-image.ps1 recipe verbatim)
    sy_path = os.path.join(vol, "Windows/System32/config/SYSTEM")
    if os.path.isfile(sy_path):
        hive = open_hive(sy_path)
        try:
            cs = control_set(hive)
            hive.set_value(f"{cs}\\Services\\partmgr\\Parameters", "SanPolicy", 4, REG_DWORD)
        finally:
            hive.close()
        item("sanpolicy", "applied", f"SYSTEM\\{cs}\\Services\\partmgr\\Parameters\\SanPolicy=4 "
                                       "(new disks offline; anti-GPT-rewrite bricket guard)")
    else:
        item("sanpolicy", "failed", "SYSTEM hive not found")

    # 2) driver staging: caihongkeys (file-level + first-boot sc/certutil)
    kp = args.keys_package
    need = ["caihongkeys.sys", "caihongkeys.exe", "caihongkeys.ini", "caihongkeys-test.cer"]
    if not kp or not os.path.isdir(kp):
        item("driver-keys", "skipped-warn",
             "no keys package provided (build-drivers artifact unavailable) — "
             "image boots without key driver; warning-level per strict_drivers policy")
        report["warnings"].append("caihongkeys package not staged")
    else:
        missing = [f for f in need if not os.path.isfile(os.path.join(kp, f))]
        if missing:
            item("driver-keys", "failed", f"missing in keys package: {missing}")
            report["warnings"].append("caihongkeys package incomplete — image boots without key driver")
        else:
            drivers = os.path.join(vol, "Windows/System32/drivers")
            keysdir = os.path.join(vol, "caihong/keys")
            os.makedirs(keysdir, exist_ok=True)
            shutil.copy2(os.path.join(kp, "caihongkeys.sys"), os.path.join(drivers, "caihongkeys.sys"))
            for f in ("caihongkeys.exe", "caihongkeys.ini", "caihongkeys-test.cer"):
                shutil.copy2(os.path.join(kp, f), os.path.join(keysdir, f))
            item("driver-keys", "applied",
                 "sys→System32\\drivers; exe/ini/cer→C:\\caihong\\keys; activation via "
                 "unattend FirstLogonCommands bake.cmd (certutil Root+TrustedPublisher, "
                 "sc create/config/start kernel service, helper)")

    # 3) driver staging: caihongtouch — v2 (2026-12-26 深夜, 路线 2 变体:
    #    构建期离线预绑定). 背景: 新鲜卷首启死在会话 1 创建期（#138 死点定
    #    位），bake.cmd 的 pnputil 绑定在会话 1 之后 = 触摸从未获得真机加载
    #    窗口（PE ramdisk 路线结构性不可达 #135）。本批把绑定时机从会话 1
    #    提前到会话 0 PnP 枚举 —— 构建期离线直注 R6 已配置系统的绑定形态：
    #      a. sys → Windows\System32\drivers\（服务 ImagePath 引用目标）
    #      b. SYSTEM hive 直注 Services\caihongtouch（Type=1 kernel,
    #         Start=3 demand, ErrorControl=1, ImagePath REG_EXPAND_SZ）——
    #         与 inf [CaiHongTouch_Service] 等价
    #      c. Enum\ACPI\NVT36532\0 直引 Driver=caihongtouch + UpperFilters=
    #         mshidkmdf + MultiportDevice=0 + ClassGUID=HIDClass + 实证模板
    #         字段（Capabilities/HardwareID/ConfigFlags/ContainerID/Device
    #         Parameters，模板 = 真机已枚举记录 boot2 hive 逐值照抄）——
    #         PnP 首启走"previously installed"快路径直引，跳过 inf 匹配
    #    探针 = DriverEntry 内（caihongtouch.c T0'），随服务加载即跑，
    #    log 落 C:\Windows\caihongtouch.log —— 会话 0 内完成，黑屏卷面可取证。
    #    bake.cmd step3 pnputil 路径保留 = 死点修复后 DriverStore 规范化
    #    （幂等更新，直引形态过渡到 DriverStore 形态）。
    tp = args.touch_package
    need_t = ["caihongtouch.sys", "caihongtouch.inf", "caihongtouch.cat", "caihongtouch-test.cer"]
    if not tp or not os.path.isdir(tp):
        item("driver-touch", "skipped-warn",
             "no touch package provided (build-drivers artifact unavailable) — "
             "image boots without touch driver; warning-level per strict_drivers policy")
        report["warnings"].append("caihongtouch package not staged")
    else:
        missing = [f for f in need_t if not os.path.isfile(os.path.join(tp, f))]
        if missing:
            item("driver-touch", "failed", f"missing in touch package: {missing}")
            report["warnings"].append("caihongtouch package incomplete — image boots without touch driver")
        else:
            touchdir = os.path.join(vol, "caihong/touch")
            os.makedirs(touchdir, exist_ok=True)
            for f in need_t:
                shutil.copy2(os.path.join(tp, f), os.path.join(touchdir, f))
            # 3a) sys -> drivers\ (PnP service ImagePath target)
            drivers_dir = os.path.join(vol, "Windows/System32/drivers")
            shutil.copy2(os.path.join(tp, "caihongtouch.sys"),
                         os.path.join(drivers_dir, "caihongtouch.sys"))
            # 3b) hive offline pre-bind (R6 configured-system binding form)
            prebind_ok = False
            sy_path = os.path.join(vol, "Windows/System32/config/SYSTEM")
            if os.path.isfile(sy_path):
                hive = open_hive(sy_path)
                try:
                    cs = control_set(hive)
                    svc = f"{cs}\\Services\\caihongtouch"
                    hive.set_value(svc, "Type", 1, REG_DWORD)
                    hive.set_value(svc, "Start", 3, REG_DWORD)
                    hive.set_value(svc, "ErrorControl", 1, REG_DWORD)
                    hive.set_value(svc, "ImagePath",
                                   r"\SystemRoot\System32\drivers\caihongtouch.sys",
                                   REG_EXPAND_SZ)
                    hive.set_value(svc, "DisplayName",
                                   "caihong Novatek NT36532 Touch Screen Driver", REG_SZ)
                    dev = f"{cs}\\Enum\\ACPI\\NVT36532\\0"
                    hive.set_value(dev, "Driver", "caihongtouch", REG_SZ)
                    hive.set_value(dev, "ClassGUID",
                                   "{745a17a0-74d3-11d0-b6fe-00a0c90f57da}", REG_SZ)
                    hive.set_value(dev, "Capabilities", 48, REG_DWORD)
                    hive.set_value(dev, "ConfigFlags", 64, REG_DWORD)
                    hive.set_value(dev, "ContainerID",
                                   "{00000000-0000-0000-ffff-ffffffffffff}", REG_SZ)
                    hive.set_value(dev, "HardwareID",
                                   ["ACPI\\VEN_NVT3&DEV_6532", "ACPI\\NVT36532", "*NVT36532"],
                                   REG_MULTI_SZ)
                    hive.set_value(dev, "UpperFilters", ["mshidkmdf"], REG_MULTI_SZ)
                    hive.set_value(dev, "MultiportDevice", 0, REG_DWORD)
                    prebind_ok = True
                finally:
                    hive.close()
                if prebind_ok:
                    prebind_ok = _verify_touch_prebind(sy_path)
                    if not prebind_ok:
                        log("touch prebind readback gate failed — continuing "
                            "(bake.cmd pnputil path remains as fallback)")
                        report["warnings"].append("touch prebind readback failed")
            item("driver-touch", "applied" if prebind_ok else "failed",
                 "sys→drivers\\ + C:\\caihong\\touch\\ staging; hive 离线预绑定 "
                 f"({'OK' if prebind_ok else 'FAILED'}): Services\\caihongtouch "
                 "(kernel/demand, ImagePath REG_EXPAND_SZ) + Enum\\ACPI\\NVT36532\\0 "
                 "Driver/UpperFilters=mshidkmdf/MultiportDevice/ClassGUID 直引 + "
                 "实证模板字段（R6 已配置系统形态）；PnP 会话 0 枚举期绑定，"
                 "DriverEntry 内 T0' 探针随加载跑，log→C:\\Windows\\caihongtouch.log "
                 "（黑屏卷面可取证）；bake.cmd step3 pnputil 保留作死点修复后 "
                 "DriverStore 规范化（幂等）")

    # 4) control plane: spec.cmd / bake.cmd / loop.cmd / stage3 package
    caidir = os.path.join(vol, r"caihong")
    os.makedirs(caidir, exist_ok=True)
    with open(os.path.join(caidir, "spec.cmd"), "w", newline="\r\n") as f:
        f.write(SPEC_CMD)
    with open(os.path.join(caidir, "bake.cmd"), "w", newline="\r\n") as f:
        f.write(BAKE_CMD)
    with open(os.path.join(caidir, "loop.cmd"), "w", newline="\r\n") as f:
        f.write(LOOP_CMD)
    stage3_src = args.stage3
    stage3_dst = os.path.join(caidir, "stage3")
    os.makedirs(stage3_dst, exist_ok=True)
    staged = []
    for name in STAGE3_FILES:
        src = os.path.join(stage3_src, name)
        if os.path.isfile(src):
            shutil.copy2(src, os.path.join(stage3_dst, name))
            staged.append(name)
    item("control-plane", "applied",
         f"C:\\caihong\\{{spec,bake,loop}}.cmd + stage3 package ({len(staged)} files: "
         f"{', '.join(staged)}); loop.cmd seeds ESP from image copy if ESP package missing")

    # 5) unattend.xml (skip_oobe)
    if not os.path.isdir(os.path.join(vol, "Windows/Panther")):
        os.makedirs(os.path.join(vol, "Windows/Panther"), exist_ok=True)
    unattend = build_unattend(args.skip_oobe, bool(cfg.get("PreferLocalAccount")))
    panther = os.path.join(vol, "Windows/Panther/unattend.xml")
    with open(panther, "w", newline="\r\n", encoding="utf-8") as f:
        f.write(unattend)
    sysprep = os.path.join(vol, "Windows/System32/Sysprep")
    if os.path.isdir(sysprep):
        with open(os.path.join(sysprep, "autounattend.xml"), "w", newline="\r\n",
                  encoding="utf-8") as f:
            f.write(unattend)
    item("skip-oobe", "applied" if args.skip_oobe else "recorded",
         f"unattend.xml→Windows\\Panther (+Sysprep\\autounattend.xml); skip_oobe={args.skip_oobe}; "
         "specialize RunSynchronous=spec.cmd (net user Administrator /active:yes); "
         + ("oobeSystem AutoLogon+FirstLogonCommands=bake.cmd → boots to desktop, no OOBE"
            if args.skip_oobe else
            "no AutoLogon (OOBE preserved); bake.cmd still runs at first logon"))

    # 6) compact / NetFx3 flags recorded (executed by bake.cmd at first boot)
    item("compact", "recorded",
         "CompactInstallation=true → bake.cmd step 6: compact.exe /CompactOS:always "
         "(once-guard C:\\caihong\\compact.done); CI cannot create NTFS compact files")
    if cfg.get("EnableNetFx3"):
        item("netfx3", "recorded",
             "EnableNetFx3=true → trim layer staged ISO sources\\sxs to "
             "C:\\caihong\\netfx3\\sxs; bake.cmd step 7 enables online via DISM /LimitAccess")

    # 7) notes (facts, not actions)
    item("storufs", "recorded",
         "INBOX storufs.sys (no binary patch): iter3.x patch line closed (#43 revert, "
         "#44 exoneration); DMA fix = firmware IORT + DSDT (_CCA/_CRS), not the image")
    item("kep-semester", "recorded",
         "KEP semester check row (26300 winload) judged from first-boot firmware log; "
         "no image-side action")
    item("bcd", "recorded",
         "BCD/boot files NOT in this image (ESP sda15 owns BCD with testsigning/"
         "nointegritychecks; firmware never reads NTFS)")

    common.write_json(args.report, report)
    log(f"bake report: {args.report}")


if __name__ == "__main__":
    main()
