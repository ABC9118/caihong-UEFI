#!/usr/bin/env python3
"""tiny11 JSON-driven trim layer for the caihong Windows image pipeline.

Ports ntdevlabs/tiny11builder (WinUI line, default branch winui-preview)
semantics to an offline NTFS volume mounted on Linux:

  App options      file-level deletion of WinSxS provisioned payloads +
                   AppxAllUserStore registry subtree cleanup + SystemApps/
                   WindowsApps package dirs. (DISM/CBS-clean removal is not
                   replicable offline — blueprint §4 documented boundary;
                   macOS wimlib+libhivex tiny11 port is the precedent.)
  File options     edge-files / onedrive-files: directory + installer deletion
                   and identity-checked uninstall-entry removal
                   (EdgeRegistration.cs semantics).
  Capability/      WinSxS payload deletion by token scan + CBS-orphan warning
  Feature options  (DISM /Remove-Capability, /Disable-Feature /Remove are
                   CBS-serviced; offline we remove payloads only).
  Policy options   exact port of PolicyCatalog.cs (SOFTWARE / DefaultUser
                   NTUSER.DAT / SYSTEM with dynamic ControlSet resolution).
  RemoveRedundant  exact port of OfflineDataCleaner.cs (9 targets + pending-
                   servicing guard).
  EnableNetFx3     do-not-trim guard + ISO sources\\sxs staging for first-boot
                   DISM enable (online; DISM is present in Windows).
  CompactInstall   recorded for the bake layer (first-boot compact.exe).
  PreferLocalAcct  BypassNRO=1 (SOFTWARE ...\\OOBE) per OfflineRegistry.cs.
  cleanup          DISM /StartComponentCleanup — not replicable offline -> warn.
  Native payload   remove-* expert sets: safe folder subsets only;
  options          remove-desktop-netfx deferred (v1 warn-skip).
  Unknown ids      skip + warning (user ruling; tiny11builder itself hard-
                   fails — deliberate divergence, blueprint §2.2).

Every target is existence-checked: absent on LTSC = logged no-op skip.
Per-option failures are recorded and never abort the image (user ruling).

Usage:
  trim_tiny11.py --vol <mounted volume root> --config <tiny11.json>
      [--iso <extracted ISO root>] --report <trim-report.json>
"""

import argparse
import json
import os
import shutil
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common
from common import die, log
from hivelib import REG_DWORD, REG_SZ, control_set, open_hive

# ---------------------------------------------------------------------------
# Catalogs — ported verbatim from ntdevlabs/tiny11builder (winui-preview):
#   CleanupCatalog.cs (ids, kinds, targets), PolicyCatalog.cs (registry
#   recipes), OfflineDataCleaner.cs (redundant-data targets),
#   EdgeRegistration.cs (uninstall-entry identity rules).
# ---------------------------------------------------------------------------

APP_CATALOG = {
    "copilot-app": ["Microsoft.Copilot", "Microsoft.Windows.Copilot", "Microsoft.549981C3F5F10"],
    "outlook": ["Microsoft.OutlookForWindows", "microsoft.windowscommunicationsapps"],
    "teams": ["MSTeams", "MicrosoftTeams", "Microsoft.Windows.Teams"],
    "xbox": ["Microsoft.GamingApp", "Microsoft.XboxApp", "Microsoft.Xbox.TCUI",
             "Microsoft.XboxGameOverlay", "Microsoft.XboxGamingOverlay",
             "Microsoft.XboxIdentityProvider", "Microsoft.XboxSpeechToTextOverlay"],
    "news-weather": ["Microsoft.BingNews", "Microsoft.BingWeather", "Microsoft.BingSearch"],
    "office-promos": ["Microsoft.MicrosoftOfficeHub", "Microsoft.OfficePushNotificationUtility"],
    "clipchamp": ["Clipchamp.Clipchamp"],
    "solitaire": ["Microsoft.MicrosoftSolitaireCollection"],
    "phone": ["Microsoft.YourPhone", "Microsoft.Windows.CrossDevice"],
    "feedback": ["Microsoft.WindowsFeedbackHub", "Microsoft.GetHelp", "Microsoft.Getstarted"],
    "devhome": ["Microsoft.Windows.DevHome", "Microsoft.PowerAutomateDesktop"],
    "social": ["Microsoft.People", "Microsoft.Todos", "Microsoft.SkypeApp",
               "MicrosoftCorporationII.MicrosoftFamily"],
    "maps": ["Microsoft.WindowsMaps", "Microsoft.MixedReality.Portal"],
    "media": ["Microsoft.ZuneMusic", "Microsoft.ZuneVideo"],
    "utilities": ["Microsoft.WindowsAlarms", "Microsoft.WindowsSoundRecorder",
                  "Microsoft.MicrosoftStickyNotes"],
    "quickassist": ["MicrosoftCorporationII.QuickAssist"],
    "paint": ["Microsoft.Paint", "Microsoft.MSPaint", "Microsoft.Microsoft3DViewer",
              "Microsoft.Office.OneNote"],
    "camera": ["Microsoft.WindowsCamera"],
    "terminal": ["Microsoft.WindowsTerminal"],
    "oem": ["AppUp.IntelManagementandSecurityStatus", "DolbyLaboratories.DolbyAccess",
            "DolbyLaboratories.DolbyDigitalPlusDecoderOEM"],
}

# edge-files: candidate directories (both Program Files roots, per
# EdgeRegistration.cs) + System32/SysWOW64 WebView2 dirs.
EDGE_DIRS = [
    "Program Files (x86)\\Microsoft\\Edge",
    "Program Files (x86)\\Microsoft\\EdgeUpdate",
    "Program Files (x86)\\Microsoft\\EdgeCore",
    "Program Files (x86)\\Microsoft\\EdgeWebView",
    "Program Files\\Microsoft\\Edge",
    "Program Files\\Microsoft\\EdgeUpdate",
    "Program Files\\Microsoft\\EdgeCore",
    "Program Files\\Microsoft\\EdgeWebView",
    "Windows\\System32\\Microsoft-Edge-Webview",
    "Windows\\SysWOW64\\Microsoft-Edge-Webview",
]
# Uninstall entries: (subkey name, allowed DisplayName set) — Publisher must be
# "Microsoft Corporation" (EdgeRegistration.cs identity check).
EDGE_UNINSTALL = {
    "Microsoft Edge": {"Microsoft Edge"},
    "Microsoft Edge Update": {"Microsoft Edge Update"},
    "Microsoft EdgeWebView": {"Microsoft Edge WebView", "Microsoft Edge WebView2 Runtime"},
    "Microsoft Edge WebView": {"Microsoft Edge WebView", "Microsoft Edge WebView2 Runtime"},
    "Microsoft Edge WebView2 Runtime": {"Microsoft Edge WebView2 Runtime"},
}
EDGE_UNINSTALL_ROOTS = [
    "SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall",
    "SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Uninstall",
]

ONEDRIVE_FILES = [
    "Windows\\System32\\OneDriveSetup.exe",
    "Windows\\SysWOW64\\OneDriveSetup.exe",
]
ONEDRIVE_DIRS = [
    "Program Files\\Microsoft OneDrive",
    "Program Files (x86)\\Microsoft OneDrive",
]

# Capability/feature payload tokens scanned (case-insensitive substring) in
# WinSxS directory names. DISM /Remove-Capability and /Disable-Feature /Remove
# are CBS-serviced; offline we delete payload directories and warn that CBS
# manifests are retained (servicing orphans, non-security channel).
CAPABILITY_TOKENS = {
    "language-extras": ["handwriting", "ocr", "speech", "texttospeech"],
    "legacy-capabilities": ["wordpad", "stepsrecorder", "mathrecognizer",
                            "windowsmediaplayer", "wallpaper"],
}
FEATURE_TOKENS = {
    "xps": ["xps"],
    "workfolders": ["workfolder"],
    "legacy": ["internet-ie", "ie-optional", "internetexplorer"],
    "recall-feature": ["recall"],
}

# Policy recipes — verbatim port of PolicyCatalog.cs.
# hive: SW=SOFTWARE, DU=Users\Default\NTUSER.DAT, SY=SYSTEM ({CS} resolved
# to the active ControlSet at runtime).
POLICY_CATALOG = {
    "ads": [
        ("SW", r"Policies\Microsoft\Windows\CloudContent", "DisableWindowsConsumerFeatures", 1),
        ("SW", r"Policies\Microsoft\Windows\CloudContent", "DisableConsumerAccountStateContent", 1),
        ("SW", r"Policies\Microsoft\Windows\CloudContent", "DisableCloudOptimizedContent", 1),
        ("DU", r"Software\Policies\Microsoft\Windows\CloudContent", "DisableWindowsSpotlightFeatures", 1),
        ("DU", r"Software\Policies\Microsoft\Windows\CloudContent", "DisableThirdPartySuggestions", 1),
        ("DU", r"Software\Policies\Microsoft\Windows\CloudContent", "DisableTailoredExperiencesWithDiagnosticData", 1),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager", "ContentDeliveryAllowed", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager", "OemPreInstalledAppsEnabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager", "PreInstalledAppsEnabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager", "SilentInstalledAppsEnabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager", "SoftLandingEnabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager", "SubscribedContentEnabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager", "SystemPaneSuggestionsEnabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager", "SubscribedContent-310093Enabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager", "SubscribedContent-338388Enabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager", "SubscribedContent-338389Enabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager", "SubscribedContent-338393Enabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager", "SubscribedContent-353694Enabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager", "SubscribedContent-353696Enabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced", "ShowSyncProviderNotifications", 0),
        ("SW", r"Policies\Microsoft\PushToInstall", "DisablePushToInstall", 1),
        ("SW", r"Policies\Microsoft\Teams", "DisableInstallation", 1),
        ("SW", r"Policies\Microsoft\Windows\Windows Mail", "PreventRun", 1),
    ],
    "privacy": [
        ("SW", r"Policies\Microsoft\Windows\DataCollection", "AllowTelemetry", 1),
        ("SW", r"Policies\Microsoft\Windows\AdvertisingInfo", "DisabledByGroupPolicy", 1),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\AdvertisingInfo", "Enabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\Privacy", "TailoredExperiencesWithDiagnosticDataEnabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\Speech_OneCore\Settings\OnlineSpeechPrivacy", "HasAccepted", 0),
        ("DU", r"Software\Microsoft\Input\TIPC", "Enabled", 0),
        ("DU", r"Software\Microsoft\InputPersonalization", "RestrictImplicitInkCollection", 1),
        ("DU", r"Software\Microsoft\InputPersonalization", "RestrictImplicitTextCollection", 1),
        ("DU", r"Software\Microsoft\InputPersonalization\TrainedDataStore", "HarvestContacts", 0),
    ],
    "copilot": [
        ("SW", r"Policies\Microsoft\Windows\WindowsCopilot", "TurnOffWindowsCopilot", 1),
        ("DU", r"Software\Policies\Microsoft\Windows\WindowsCopilot", "TurnOffWindowsCopilot", 1),
        ("SW", r"Policies\Microsoft\Windows\WindowsAI", "DisableAIDataAnalysis", 1),
        ("DU", r"Software\Policies\Microsoft\Windows\WindowsAI", "DisableAIDataAnalysis", 1),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced", "ShowCopilotButton", 0),
    ],
    "widgets": [
        ("SW", r"Policies\Microsoft\Dsh", "AllowNewsAndInterests", 0),
    ],
    "search": [
        ("DU", r"Software\Policies\Microsoft\Windows\Explorer", "DisableSearchBoxSuggestions", 1),
        ("SW", r"Policies\Microsoft\Windows\Windows Search", "AllowCloudSearch", 0),
        ("SW", r"Policies\Microsoft\Windows\Windows Search", "EnableDynamicContentInWSB", 0),
    ],
    "onedrive": [
        ("SW", r"Policies\Microsoft\Windows\OneDrive", "DisableFileSyncNGSC", 1),
    ],
    "edge": [
        ("SW", r"Policies\Microsoft\Edge", "HideFirstRunExperience", 1),
        ("SW", r"Policies\Microsoft\Edge", "HubsSidebarEnabled", 0),
        ("SW", r"Policies\Microsoft\Edge", "ShowRecommendationsEnabled", 0),
        ("SW", r"Policies\Microsoft\Edge", "UserFeedbackAllowed", 0),
        ("SW", r"Policies\Microsoft\Edge", "SpotlightExperiencesAndRecommendationsEnabled", 0),
    ],
    "oobe": [
        ("SW", r"Policies\Microsoft\Windows\OOBE", "DisablePrivacyExperience", 1),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\UserProfileEngagement", "ScoobeSystemSettingEnabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\ContentDeliveryManager", "SubscribedContent-310093Enabled", 0),
        ("DU", r"Software\Microsoft\Windows\CurrentVersion\Explorer\Advanced", "TaskbarMn", 0),
        ("SW", r"Policies\Microsoft\Windows\Windows Chat", "ChatIcon", 3),
    ],
    "hardware-bypass": [
        ("SY", r"Setup\LabConfig", "BypassCPUCheck", 1),
        ("SY", r"Setup\LabConfig", "BypassRAMCheck", 1),
        ("SY", r"Setup\LabConfig", "BypassSecureBootCheck", 1),
        ("SY", r"Setup\LabConfig", "BypassStorageCheck", 1),
        ("SY", r"Setup\LabConfig", "BypassTPMCheck", 1),
        ("SY", r"Setup\MoSetup", "AllowUpgradesWithUnsupportedTPMOrCPU", 1),
        ("DU", r"Control Panel\UnsupportedHardwareNotificationCache", "SV1", 0),
        ("DU", r"Control Panel\UnsupportedHardwareNotificationCache", "SV2", 0),
    ],
    "reserved-storage": [
        ("SW", r"Microsoft\Windows\CurrentVersion\ReserveManager", "ShippedWithReserves", 0),
    ],
    "device-encryption": [
        ("SY", r"{CS}\Control\BitLocker", "PreventDeviceEncryption", 1),
    ],
}

# OfflineDataCleaner.cs — RemoveRedundantData targets.
# (path, servicing_sensitive, prefix_filter or None, extensions or None)
REDUNDANT_TARGETS = [
    (r"Windows\SoftwareDistribution\Download", True, None, None),
    (r"Windows\Temp", True, None, None),
    (r"Users\Default\AppData\Local\Temp", True, None, None),
    (r"Windows\Logs\CBS", True, "CbsPersist_", (".cab", ".log")),
    (r"Windows\Logs\DISM", False, None, (".bak",)),
    (r"Windows\MEMORY.DMP", False, None, None),      # single file
    (r"Windows\Minidump", False, None, (".dmp",)),
    (r"ProgramData\Microsoft\Windows\WER\ReportArchive", False, None, None),
    (r"ProgramData\Microsoft\Windows\WER\ReportQueue", False, None, None),
]

# Native payload expert sets (FilePayloadCatalog.cs Folders subset).
NATIVE_PAYLOAD = {
    "remove-wow64": [r"Windows\SysWOW64"],
    "remove-ime-files": [r"Windows\System32\InputMethod", r"Windows\IME"],
    "remove-speech-files": [r"Windows\Speech", r"Windows\Speech_OneCore", r"Windows\OCR"],
    "remove-print-drivers": [],  # DriverStore print* scan, handled specially
    "remove-extra-media": [r"Windows\Web", r"Windows\Media", r"Windows\Cursors", r"Windows\Help"],
    # remove-desktop-netfx: v1 warn-skip (needs precise Framework vs runtime split)
}

KNOWN_IDS = (set(APP_CATALOG) | {"edge-files", "onedrive-files"} |
             set(CAPABILITY_TOKENS) | set(FEATURE_TOKENS) | set(POLICY_CATALOG) |
             set(NATIVE_PAYLOAD) | {"cleanup", "edge"})


# ---------------------------------------------------------------------------
# helpers
# ---------------------------------------------------------------------------

class Report:
    def __init__(self):
        self.options = {}
        self.warnings = []
        self.unknown_options = []

    def option(self, oid, kind, status, detail, **extra):
        self.options[oid] = {"kind": kind, "status": status, "detail": detail, **extra}

    def to_dict(self):
        applied = sum(1 for o in self.options.values() if o["status"] == "applied")
        failed = sum(1 for o in self.options.values() if o["status"] == "failed")
        skipped = sum(1 for o in self.options.values() if o["status"] in ("skipped", "skipped-warn"))
        return {
            "options": self.options,
            "unknown_options": self.unknown_options,
            "warnings": self.warnings,
            "summary": {"applied": applied, "failed": failed, "skipped": skipped,
                        "total": len(self.options)},
        }


def _safe(vol, rel):
    """Containment guard: every touched path must resolve under --vol.

    rel uses Windows separator style (mirrors on-volume layout); normalize
    to POSIX before joining — CI runs on Linux where a backslash is a legal
    filename character, NOT a separator (run 51572781234: literal-backslash
    directory names made the entire trim layer silently no-op)."""
    full = os.path.normpath(os.path.join(vol, rel.replace("\\", "/")))
    if os.path.commonpath([full, vol]) != vol:
        die(f"path escape refused: {rel}")
    return full


def _dir_bytes(path):
    total = 0
    for root, _dirs, files in os.walk(path):
        for fn in files:
            try:
                total += os.path.getsize(os.path.join(root, fn))
            except OSError:
                pass
    return total


def delete_tree(path, stats):
    if os.path.isdir(path):
        stats["dirs"] += 1
        stats["bytes"] += _dir_bytes(path)
        n_files = sum(len(fs) for _r, _d, fs in os.walk(path))
        stats["files"] += n_files
        shutil.rmtree(path, ignore_errors=False)
        return True
    return False


def delete_file(path, stats):
    if os.path.isfile(path):
        stats["files"] += 1
        stats["bytes"] += os.path.getsize(path)
        os.remove(path)
        return True
    return False


# ---------------------------------------------------------------------------
# executors
# ---------------------------------------------------------------------------

def exec_app(vol, prefixes, rep, oid):
    """Delete provisioned appx payloads (WinSxS + WindowsApps + SystemApps)
    and clean the AppxAllUserStore registry subtree."""
    stats = {"dirs": 0, "files": 0, "bytes": 0}
    hits = []
    winsxs = _safe(vol, r"Windows\WinSxS")
    scan_roots = [winsxs,
                  _safe(vol, r"Program Files\WindowsApps"),
                  _safe(vol, r"Windows\SystemApps")]
    for root in scan_roots:
        if not os.path.isdir(root):
            continue
        try:
            entries = os.listdir(root)
        except OSError as e:
            rep.warnings.append(f"{oid}: cannot list {root}: {e}")
            continue
        for name in entries:
            low = name.lower()
            for pfx in prefixes:
                if low.startswith(pfx.lower() + "_") or low == pfx.lower():
                    full = os.path.join(root, name)
                    if delete_tree(full, stats):
                        hits.append(f"{root}\\{name}")
                    break
    # registry cleanup: AppxAllUserStore subtree, prefix-matching subkeys
    sw_path = _safe(vol, r"Windows\System32\config\SOFTWARE")
    keys_deleted = []
    if os.path.isfile(sw_path):
        base = r"Microsoft\Windows\CurrentVersion\Appx\AppxAllUserStore"
        hive = open_hive(sw_path)
        try:
            _appx_cleanup(hive, base, prefixes, keys_deleted)
        finally:
            hive.close()
    n = stats["dirs"]
    if n == 0 and not keys_deleted:
        rep.option(oid, "app", "skipped", "no matching payload in this image (expected on LTSC)")
    else:
        rep.option(oid, "app", "applied",
                   f"deleted {stats['dirs']} package dirs ({stats['bytes']} bytes), "
                   f"{len(keys_deleted)} registry subkeys",
                   targets=hits[:50], keys_deleted=keys_deleted[:50],
                   files=stats["files"], bytes_freed=stats["bytes"])


def _appx_cleanup(hive, base, prefixes, deleted):
    """Recursively delete AppxAllUserStore subkeys whose name contains a
    package-family prefix. Depth-limited (2) to stay in the documented mirror."""
    try:
        subs = hive.list_subkeys(base)
    except Exception as e:
        return
    for name in subs:
        child = base + "\\" + name
        low = name.lower()
        if any(pfx.lower() in low for pfx in prefixes):
            # delete this key's own subtree (parent-relative delete)
            parent, _sep, leaf = child.rpartition("\\")
            if hive.delete_subkey(parent, leaf):
                deleted.append(child)
            continue
        if child.count("\\") - base.count("\\") < 2:
            _appx_cleanup(hive, child, prefixes, deleted)


def exec_edge_files(vol, rep):
    stats = {"dirs": 0, "files": 0, "bytes": 0}
    hits = []
    for rel in EDGE_DIRS:
        full = _safe(vol, rel)
        if delete_tree(full, stats):
            hits.append(rel)
    # uninstall entries (identity-checked)
    sw_path = _safe(vol, r"Windows\System32\config\SOFTWARE")
    removed_keys = []
    if os.path.isfile(sw_path):
        hive = open_hive(sw_path)
        try:
            for root in EDGE_UNINSTALL_ROOTS:
                try:
                    subs = hive.list_subkeys(root)
                except Exception:
                    continue
                for name in subs:
                    if name.lower() not in {k.lower() for k in EDGE_UNINSTALL}:
                        continue
                    keypath = root + "\\" + name
                    dn = hive.get_value(keypath, "DisplayName")
                    pub = hive.get_value(keypath, "Publisher")
                    dn_str = dn[1].decode("utf-16-le", "ignore").rstrip("\0") if dn and dn[0] == REG_SZ else ""
                    pub_str = pub[1].decode("utf-16-le", "ignore").rstrip("\0") if pub and pub[0] == REG_SZ else ""
                    canonical = next((k for k in EDGE_UNINSTALL if k.lower() == name.lower()), None)
                    if canonical is None:
                        continue
                    allowed = EDGE_UNINSTALL[canonical]
                    if dn_str in allowed and pub_str.lower() == "microsoft corporation":
                        parent, _s, leaf = keypath.rpartition("\\")
                        if hive.delete_subkey(parent, leaf):
                            removed_keys.append(keypath)
                    else:
                        rep.warnings.append(
                            f"edge-files: retained uninstall entry {keypath} "
                            f"(identity mismatch: DisplayName={dn_str!r} Publisher={pub_str!r})")
        finally:
            hive.close()
    if stats["dirs"] == 0 and stats["files"] == 0 and not removed_keys:
        rep.option("edge-files", "file", "skipped", "no Edge/WebView2 payload in this image")
    else:
        rep.option("edge-files", "file", "applied",
                   f"deleted {stats['dirs']} dirs ({stats['bytes']} bytes), "
                   f"{len(removed_keys)} uninstall entries",
                   targets=hits, keys_deleted=removed_keys, files=stats["files"],
                   bytes_freed=stats["bytes"])


def exec_onedrive_files(vol, rep):
    stats = {"dirs": 0, "files": 0, "bytes": 0}
    hits = []
    for rel in ONEDRIVE_FILES:
        if delete_file(_safe(vol, rel), stats):
            hits.append(rel)
    for rel in ONEDRIVE_DIRS:
        if delete_tree(_safe(vol, rel), stats):
            hits.append(rel)
    if not hits:
        rep.option("onedrive-files", "file", "skipped", "no OneDrive binaries in this image (LTSC: expected)")
    else:
        rep.option("onedrive-files", "file", "applied",
                   f"deleted {stats['files']} files + {stats['dirs']} dirs ({stats['bytes']} bytes)",
                   targets=hits, bytes_freed=stats["bytes"])


def _scan_winsxs(vol, tokens, oid, rep, kind):
    stats = {"dirs": 0, "files": 0, "bytes": 0}
    hits = []
    root = _safe(vol, r"Windows\WinSxS")
    if not os.path.isdir(root):
        rep.option(oid, kind, "skipped", "WinSxS not found")
        return
    low_tokens = [t.lower() for t in tokens]
    try:
        entries = os.listdir(root)
    except OSError as e:
        rep.option(oid, kind, "failed", f"WinSxS list error: {e}")
        return
    for name in entries:
        low = name.lower()
        if any(tok in low for tok in low_tokens):
            full = os.path.join(root, name)
            if delete_tree(full, stats):
                hits.append(name)
    if not hits:
        rep.option(oid, kind, "skipped", "no matching WinSxS payload in this image")
    else:
        rep.option(oid, kind, "applied",
                   f"deleted {stats['dirs']} payload dirs ({stats['bytes']} bytes); "
                   "CBS manifests retained (offline N/A) — servicing orphans, "
                   "non-security channel; first-boot Windows Update may re-derive",
                   targets=hits[:80], files=stats["files"], bytes_freed=stats["bytes"])


def exec_capability(vol, tokens, rep, oid):
    _scan_winsxs(vol, tokens, oid, rep, "capability")


def exec_feature(vol, tokens, rep, oid):
    _scan_winsxs(vol, tokens, oid, rep, "feature")


def exec_policy(vol, entries, rep, oid, cs):
    """entries: list of (hive, key, name, value)."""
    hives = {}
    paths = {
        "SW": r"Windows\System32\config\SOFTWARE",
        "SY": r"Windows\System32\config\SYSTEM",
        "DU": r"Users\Default\NTUSER.DAT",
    }
    opened = {}
    for h in ("SW", "SY", "DU"):
        p = _safe(vol, paths[h])
        if os.path.isfile(p):
            opened[h] = (p, open_hive(p))
    written, failed = [], []
    try:
        for hive_id, key, name, value in entries:
            if hive_id not in opened:
                failed.append(f"{hive_id}:{key}\\{name} (hive missing)")
                continue
            k = key.replace("{CS}", cs)
            try:
                opened[hive_id][1].set_value(k, name, value, REG_DWORD)
                written.append(f"{hive_id}:{k}\\{name}={value}")
            except Exception as e:
                failed.append(f"{hive_id}:{k}\\{name}: {e}")
    finally:
        for _p, h in opened.values():
            try:
                h.close()
            except Exception:
                pass
    if failed and not written:
        rep.option(oid, "policy", "failed", f"all writes failed: {failed[:3]}")
    else:
        if failed:
            rep.warnings.append(f"{oid}: partial policy failures: {failed[:5]}")
        rep.option(oid, "policy", "applied",
                   f"{len(written)} DWORD values written" +
                   (f" ({len(failed)} failed)" if failed else ""),
                   keys_written=written[:80], failures=failed[:10])


def exec_redundant(vol, rep, sw_hive_path):
    """OfflineDataCleaner port with pending-servicing guard."""
    pending = None
    for marker in (r"Windows\WinSxS\pending.xml", r"Windows\WinSxS\reboot.xml"):
        if os.path.isfile(_safe(vol, marker)):
            pending = marker
            break
    if pending is None and os.path.isfile(sw_hive_path):
        hive = open_hive(sw_hive_path)
        try:
            cbs = r"Microsoft\Windows\CurrentVersion\Component Based Servicing"
            for sub in (cbs + "\\RebootPending", cbs + "\\PackagesPending",
                        cbs + "\\RebootInProgress",
                        r"Microsoft\Windows\CurrentVersion\WindowsUpdate\Auto Update\RebootRequired"):
                if hive.get_value(sub, None) is not None or _key_exists(hive, sub):
                    pending = sub
                    break
        except Exception:
            pending = "unknown (hive read error)"
        finally:
            hive.close()
    stats = {"dirs": 0, "files": 0, "bytes": 0}
    removed, retained = [], []
    for rel, sensitive, prefix, exts in REDUNDANT_TARGETS:
        full = _safe(vol, rel)
        if sensitive and pending:
            retained.append(f"{rel} (pending servicing: {pending})")
            continue
        if os.path.isfile(full):
            if delete_file(full, stats):
                removed.append(rel)
            continue
        if not os.path.isdir(full):
            continue
        # directory target: delete filtered children, keep the root
        try:
            entries = os.listdir(full)
        except OSError as e:
            rep.warnings.append(f"redundant-data: cannot list {rel}: {e}")
            continue
        for name in entries:
            if prefix and not name.startswith(prefix):
                continue
            p = os.path.join(full, name)
            if exts:
                if os.path.isfile(p) and os.path.splitext(name)[1].lower() in exts:
                    if delete_file(p, stats):
                        removed.append(rel + "\\" + name)
                elif os.path.isdir(p):
                    if delete_tree(p, stats):
                        removed.append(rel + "\\" + name)
            else:
                # directory target without extension filter: delete file
                # children too (tiny11builder OfflineDataCleaner semantics);
                # delete_tree alone silently skipped files.
                if os.path.isfile(p):
                    if delete_file(p, stats):
                        removed.append(rel + "\\" + name)
                elif delete_tree(p, stats):
                    removed.append(rel + "\\" + name)
    if not removed:
        rep.option("remove-redundant-data", "data", "skipped",
                   "no redundant payload present" + (f" (pending servicing: {pending})" if pending else ""))
    else:
        if retained:
            rep.warnings.append(f"redundant-data retained (pending servicing): {retained}")
        rep.option("remove-redundant-data", "data", "applied",
                   f"removed {stats['files']} files / {stats['dirs']} dirs ({stats['bytes']} bytes)",
                   targets=removed[:80], bytes_freed=stats["bytes"])


def _key_exists(hive, path):
    try:
        return bool(hive.list_subkeys(path))
    except Exception:
        return False


def exec_native(vol, oid, rep):
    if oid == "remove-print-drivers":
        root = _safe(vol, r"Windows\System32\DriverStore\FileRepository")
        stats = {"dirs": 0, "files": 0, "bytes": 0}
        hits = []
        if os.path.isdir(root):
            for name in os.listdir(root):
                if "print" in name.lower():
                    if delete_tree(os.path.join(root, name), stats):
                        hits.append(name)
        if hits:
            rep.option(oid, "native", "applied", f"deleted {stats['dirs']} print driver dirs",
                       targets=hits[:40], bytes_freed=stats["bytes"])
        else:
            rep.option(oid, "native", "skipped", "no print driver payload")
        return
    dirs = NATIVE_PAYLOAD.get(oid)
    if not dirs:
        rep.option(oid, "native", "skipped-warn", "not implemented in v1 (expert set; needs precise payload split)")
        return
    stats = {"dirs": 0, "files": 0, "bytes": 0}
    hits = []
    for rel in dirs:
        if delete_tree(_safe(vol, rel), stats):
            hits.append(rel)
    if hits:
        rep.option(oid, "native", "applied", f"deleted {stats['dirs']} dirs ({stats['bytes']} bytes)",
                   targets=hits, bytes_freed=stats["bytes"])
    else:
        rep.option(oid, "native", "skipped", "payload absent")


# ---------------------------------------------------------------------------
# main
# ---------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--vol", required=True, help="mounted NTFS volume root")
    ap.add_argument("--config", required=True, help="tiny11.json")
    ap.add_argument("--iso", default=None, help="extracted ISO root (NetFx3 sxs staging)")
    ap.add_argument("--report", required=True)
    args = ap.parse_args()

    vol = os.path.abspath(args.vol)
    if not os.path.isdir(_safe(vol, "Windows")):
        die(f"--vol does not look like a mounted Windows volume: {vol}")

    cfg = common.read_json(args.config)
    if cfg.get("SchemaVersion") != 1:
        die("config SchemaVersion != 1")
    selected = cfg.get("SelectedOptions") or []
    if not isinstance(selected, list):
        die("SelectedOptions must be a list")

    sw_path = _safe(vol, r"Windows\System32\config\SOFTWARE")
    sy_path = _safe(vol, r"Windows\System32\config\SYSTEM")

    rep = Report()

    # resolve active ControlSet once (SYSTEM hive)
    cs = "ControlSet001"
    if os.path.isfile(sy_path):
        sy_hive = open_hive(sy_path)
        try:
            cs = control_set(sy_hive)
        finally:
            sy_hive.close()
    log(f"active ControlSet = {cs}")

    # NetFx3 guard (do-not-trim; stage ISO sxs for first-boot enable)
    if cfg.get("EnableNetFx3"):
        fx = _safe(vol, r"Windows\Microsoft.NET")
        present = os.path.isdir(fx)
        staged = False
        if args.iso:
            sxs = os.path.join(args.iso, "sources", "sxs")
            if os.path.isdir(sxs):
                dst = _safe(vol, r"caihong\netfx3\sxs")
                try:
                    shutil.copytree(sxs, dst, dirs_exist_ok=True)
                    staged = True
                    log(f"NetFx3 sxs staged to C:\\caihong\\netfx3\\sxs for first-boot DISM enable")
                except Exception as e:
                    rep.warnings.append(f"EnableNetFx3: sxs staging failed: {e}")
            else:
                rep.warnings.append("EnableNetFx3: ISO has no sources\\sxs payload")
        rep.option("EnableNetFx3", "guard", "applied" if (present or staged) else "skipped",
                   f"NetFx3 payload present={present}; sxs staged={staged} "
                   "(first-boot: DISM /Online /Enable-Feature /FeatureName:NetFx3 /All /LimitAccess /Source:C:\\caihong\\netfx3\\sxs)")

    # PreferLocalAccount -> BypassNRO (OfflineRegistry.cs semantics)
    if cfg.get("PreferLocalAccount"):
        if os.path.isfile(sw_path):
            hive = open_hive(sw_path)
            try:
                hive.set_value(r"Microsoft\Windows\CurrentVersion\OOBE", "BypassNRO", 1, REG_DWORD)
            finally:
                hive.close()
            rep.option("PreferLocalAccount", "policy", "applied",
                       "SW OOBE\\BypassNRO=1 (+ bake layer autologon)")
        else:
            rep.option("PreferLocalAccount", "policy", "failed", "SOFTWARE hive missing")

    # option dispatch
    for oid in selected:
        if oid in rep.options or oid in ("EnableNetFx3", "PreferLocalAccount"):
            continue  # flag-style options handled above
        try:
            if oid in APP_CATALOG:
                exec_app(vol, APP_CATALOG[oid], rep, oid)
            elif oid == "edge-files":
                exec_edge_files(vol, rep)
            elif oid == "onedrive-files":
                exec_onedrive_files(vol, rep)
            elif oid in CAPABILITY_TOKENS:
                exec_capability(vol, CAPABILITY_TOKENS[oid], rep, oid)
            elif oid in FEATURE_TOKENS:
                exec_feature(vol, FEATURE_TOKENS[oid], rep, oid)
            elif oid in POLICY_CATALOG:
                exec_policy(vol, POLICY_CATALOG[oid], rep, oid, cs)
            elif oid in NATIVE_PAYLOAD:
                exec_native(vol, oid, rep)
            elif oid == "cleanup":
                rep.option(oid, "servicing", "skipped-warn",
                           "DISM /StartComponentCleanup not replicable offline (CBS); "
                           "CompactInstallation remains the volume lever")
            elif oid == "edge":
                # 'edge' policy id exists in the catalog; POLICY_CATALOG has it.
                rep.option(oid, "policy", "skipped", "unreachable")
            else:
                rep.unknown_options.append(oid)
                log(f"WARNING: unknown option '{oid}' — skipped (user ruling: skip+warn, no hard error)")
        except Exception as e:
            rep.option(oid, "unknown", "failed", f"exception: {e!r}")
            rep.warnings.append(f"{oid} failed (non-blocking): {e!r}")

    # RemoveRedundantData flag
    if cfg.get("RemoveRedundantData"):
        try:
            exec_redundant(vol, rep, sw_path)
        except Exception as e:
            rep.option("remove-redundant-data", "data", "failed", f"exception: {e!r}")
            rep.warnings.append(f"remove-redundant-data failed (non-blocking): {e!r}")

    # CompactInstallation flag -> bake layer records it
    rep.option("CompactInstallation", "flag", "recorded",
               "honored by bake layer: first-boot compact.exe /CompactOS:always")

    common.write_json(args.report, rep.to_dict())
    log(f"trim report: {args.report}")
    s = rep.to_dict()["summary"]
    log(f"summary: applied={s['applied']} failed={s['failed']} skipped={s['skipped']} "
        f"unknown={len(rep.unknown_options)}")


if __name__ == "__main__":
    main()
