/*
 * caihongkeys-helper.c - user-mode half of the Phase 1 SPMI key input path.
 *
 * Drains PRESS/RELEASE events from \\.\CaiHongKeys (caihongkeys.sys) and turns
 * each completed press into a keystroke via SendInput:
 *   short press (< hold_ms)  -> ini key <KEY>_SHORT
 *   long press  (>= hold_ms) -> ini key <KEY>_LONG
 *
 * Defaults (caihongkeys.ini next to the exe overrides them):
 *   PWR     short Enter      long Esc
 *   VOLUP   short Shift+Tab  long Backspace
 *   VOLDOWN short Tab        long Down
 *
 * Options in [options]: hold_ms (600), max_pwr_hold_ms (3000, longer power
 * holds are ignored so an accidental power-button hold never types), poll_ms
 * (10), osk (1 = launch C:\Windows\System32\osk.exe once the shell is up).
 *
 * Flags: --stats (print driver state to log/console and exit),
 *        --no-input (log only, never SendInput), --no-osk.
 *
 * Log: caihongkeys-helper.log next to the exe.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "caihongkeys_ioctl.h"

typedef struct {
    const WCHAR *name;
    unsigned int bit;
    WCHAR shortAct[48];
    WCHAR longAct[48];
} KEYMAP;

static KEYMAP g_map[3] = {
    { L"PWR",     CAIHONGKEYS_KEY_POWER,   L"Enter",     L"Esc"       },
    { L"VOLUP",   CAIHONGKEYS_KEY_VOLUP,   L"Shift+Tab", L"Backspace" },
    { L"VOLDOWN", CAIHONGKEYS_KEY_VOLDOWN, L"Tab",       L"Down"      },
};

static WCHAR  g_exeDir[MAX_PATH];
static WCHAR  g_iniPath[MAX_PATH];
static WCHAR  g_logPath[MAX_PATH];
static WCHAR  g_scratch[MAX_PATH];
static HANDLE g_logFile = INVALID_HANDLE_VALUE;
static BOOL   g_console = FALSE;

typedef struct { const WCHAR *name; WORD vk; BYTE scan; BOOL ext; } KEYDEF;
static const KEYDEF g_keydefs[] = {
    { L"ENTER",    VK_RETURN,  0x1C, FALSE },
    { L"ESC",      VK_ESCAPE,  0x01, FALSE },
    { L"TAB",      VK_TAB,     0x0F, FALSE },
    { L"BACKSPACE",VK_BACK,    0x0E, FALSE },
    { L"SPACE",    VK_SPACE,   0x39, FALSE },
    { L"UP",       VK_UP,      0x48, TRUE  },
    { L"DOWN",     VK_DOWN,    0x50, TRUE  },
    { L"LEFT",     VK_LEFT,    0x4B, TRUE  },
    { L"RIGHT",    VK_RIGHT,   0x4D, TRUE  },
    { L"DELETE",   VK_DELETE,  0x53, TRUE  },
    { L"HOME",     VK_HOME,    0x47, TRUE  },
    { L"END",      VK_END,     0x4F, TRUE  },
    { L"PAGEUP",   VK_PRIOR,   0x49, TRUE  },
    { L"PAGEDOWN", VK_NEXT,    0x51, TRUE  },
    { L"SHIFT",    VK_SHIFT,   0x2A, FALSE },
    { L"CTRL",     VK_CONTROL, 0x1D, FALSE },
    { L"ALT",      VK_MENU,    0x38, FALSE },
    { L"WIN",      VK_LWIN,    0x5B, TRUE  },
};

/* -------------------------------------------------------------- logging -- */

static void WriteLine(HANDLE h, const WCHAR *s, int n)
{
    DWORD w = 0;
    if (h != NULL && h != INVALID_HANDLE_VALUE && n > 0) WriteFile(h, s, (DWORD)n * sizeof(WCHAR), &w, NULL);
}

static void OutStr(const WCHAR *s)
{
    int n = 0;
    while (s[n]) n++;
    WriteLine(g_logFile, s, n);
    if (g_console) WriteLine(GetStdHandle(STD_OUTPUT_HANDLE), s, n);
}

static void LogLine(const WCHAR *s)
{
    SYSTEMTIME st;
    WCHAR line[1100];
    int n;
    GetLocalTime(&st);
    n = wsprintfW(line, L"%02u:%02u:%02u.%03u %s\r\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, s);
    if (n <= 0) return;
    OutStr(line);
}

static void LogKv(const WCHAR *label, unsigned int v, BOOL hex)
{
    WCHAR b[160];
    if (hex) wsprintfW(b, L"%s=0x%08X", label, v);
    else     wsprintfW(b, L"%s=%u", label, v);
    LogLine(b);
}

/* ---------------------------------------------------------------- helper -- */

static int InStr(const WCHAR *hay, const WCHAR *needle)
{
    int i, j;
    for (i = 0; hay[i]; i++) {
        for (j = 0; needle[j] && hay[i + j] == needle[j]; j++) { }
        if (!needle[j]) return 1;
    }
    return 0;
}

static const KEYDEF *FindKey(const WCHAR *name)
{
    size_t i;
    for (i = 0; i < sizeof(g_keydefs) / sizeof(g_keydefs[0]); i++) {
        if (lstrcmpiW(g_keydefs[i].name, name) == 0) return &g_keydefs[i];
    }
    return NULL;
}

static void InjectAction(const WCHAR *act)
{
    WCHAR buf[96];
    WCHAR *tok[6];
    const KEYDEF *defs[6];
    INPUT in[16];
    int ntok = 0, i, total = 0;
    WCHAR *p = buf;
    WCHAR msg[160];

    lstrcpynW(buf, act, 96);
    while (*p && ntok < 6) {
        while (*p == L' ' || *p == L'+') p++;
        if (!*p) break;
        tok[ntok++] = p;
        while (*p && *p != L'+') p++;
        if (*p == L'+') { *p = 0; p++; }
    }
    if (ntok == 0) return;
    for (i = 0; i < ntok; i++) {
        defs[i] = FindKey(tok[i]);
        if (!defs[i]) {
            wsprintfW(msg, L"unknown action token '%s' in '%s'", tok[i], act);
            LogLine(msg);
            return;
        }
    }
    ZeroMemory(in, sizeof(in));
    for (i = 0; i < ntok && total < 16; i++, total++) {
        in[total].type = INPUT_KEYBOARD;
        in[total].ki.wVk = defs[i]->vk;
        in[total].ki.wScan = defs[i]->scan;
        in[total].ki.dwFlags = KEYEVENTF_SCANCODE | (defs[i]->ext ? KEYEVENTF_EXTENDEDKEY : 0);
    }
    for (i = ntok - 1; i >= 0 && total < 16; i--, total++) {
        in[total].type = INPUT_KEYBOARD;
        in[total].ki.wVk = defs[i]->vk;
        in[total].ki.wScan = defs[i]->scan;
        in[total].ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP | (defs[i]->ext ? KEYEVENTF_EXTENDEDKEY : 0);
    }
    if (!SendInput((UINT)total, in, sizeof(INPUT))) {
        wsprintfW(msg, L"SendInput failed err=%lu", GetLastError());
        LogLine(msg);
    }
}

static void MaybeStartOsk(void)
{
    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    const WCHAR *osk = L"C:\\Windows\\System32\\osk.exe";
    int i;
    WCHAR msg[200];

    for (i = 0; i < 40; i++) {
        if (GetShellWindow() != NULL) break;
        Sleep(500);
    }
    if (GetShellWindow() == NULL) LogLine(L"shell window not seen yet, trying osk anyway");
    if (GetFileAttributesW(osk) == INVALID_FILE_ATTRIBUTES) {
        LogLine(L"osk.exe not found - skip");
        return;
    }
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    if (CreateProcessW(osk, NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        LogLine(L"osk launched");
    } else {
        wsprintfW(msg, L"osk launch failed err=%lu", GetLastError());
        LogLine(msg);
    }
}

static void LogState(const CAIHONGKEYS_STATE *s)
{
    WCHAR b[200];
    wsprintfW(b, L"state magic=0x%08X ver=%u spmiOk=%u ponApid=%u gpioApid=%u arbVer=0x%08X",
              s->Magic, s->Version, s->SpmiOk, s->PonApid, s->GpioApid, s->ArbVersion);
    LogLine(b);
    wsprintfW(b, L"state raw=0x%X stable=0x%X samples=%u errs=%u lastErrSt=0x%08X press(pwr/up/down)=%u/%u/%u pending=%u uptimeMs=%u",
              s->RawBits, s->StableBits, s->SampleCount, s->ErrCount, s->LastErrState,
              s->PressCount[0], s->PressCount[1], s->PressCount[2], s->PendingEvents, s->UptimeMs);
    LogLine(b);
}

static int FindKeyIndex(unsigned int keyBit)
{
    int i;
    for (i = 0; i < 3; i++) if (g_map[i].bit == keyBit) return i;
    return -1;
}

/* ------------------------------------------------------------------ main -- */

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE hp, PWSTR cmd, int show)
{
    HANDLE h = INVALID_HANDLE_VALUE, mtx = NULL;
    WCHAR cmdCopy[512];
    WCHAR msg[256];
    BOOL noInput = FALSE, noOsk = FALSE, stats = FALSE;
    unsigned int holdMs = 600, maxPwrHoldMs = 3000, pollMs = 10, wantOsk = 1;
    int i, tryNo, fails = 0;
    CAIHONGKEYS_EVENT evbuf[CAIHONGKEYS_MAX_EVENTS];

    UNREFERENCED_PARAMETER(hi);
    UNREFERENCED_PARAMETER(hp);
    UNREFERENCED_PARAMETER(show);

    lstrcpynW(g_exeDir, L"C:\\caihong\\keys", MAX_PATH);
    if (GetModuleFileNameW(NULL, g_scratch, MAX_PATH) > 0) {
        for (i = 0; g_scratch[i]; i++) { }
        while (i > 0 && g_scratch[i - 1] != L'\\' && g_scratch[i - 1] != L'/') i--;
        if (i > 0) {
            lstrcpynW(g_exeDir, g_scratch, i + 1);
            if (i > 0 && g_exeDir[i - 1] == L'\\') g_exeDir[i - 1] = 0;
        }
    }
    wsprintfW(g_iniPath, L"%s\\caihongkeys.ini", g_exeDir);
    wsprintfW(g_logPath, L"%s\\caihongkeys-helper.log", g_exeDir);

    lstrcpynW(cmdCopy, cmd ? cmd : L"", 512);
    if (InStr(cmdCopy, L"--no-input")) noInput = TRUE;
    if (InStr(cmdCopy, L"--no-osk"))   noOsk = TRUE;
    if (InStr(cmdCopy, L"--stats"))    stats = TRUE;

    g_logFile = CreateFileW(g_logPath, FILE_APPEND_DATA | SYNCHRONIZE,
                            FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL, NULL);
    if (stats || InStr(cmdCopy, L"--console")) {
        if (AttachConsole(ATTACH_PARENT_PROCESS)) g_console = TRUE;
    }

    if (!stats) {
        /* single instance: a second copy would type every key twice */
        mtx = CreateMutexW(NULL, TRUE, L"Global\\CaiHongKeysHelper");
        if (mtx && GetLastError() == ERROR_ALREADY_EXISTS) {
            LogLine(L"another caihongkeys-helper is already running - exit");
            return 0;
        }
    }

    LogLine(L"=== caihongkeys-helper start ===");
    wsprintfW(msg, L"exe dir=%s ini=%s", g_exeDir, g_iniPath);
    LogLine(msg);

    {
        WCHAR defShort[3][48], defLong[3][48];
        static const WCHAR *sKeys[3]  = { L"PWR_SHORT", L"VOLUP_SHORT", L"VOLDOWN_SHORT" };
        static const WCHAR *lKeys[3]  = { L"PWR_LONG",  L"VOLUP_LONG",  L"VOLDOWN_LONG"  };
        for (i = 0; i < 3; i++) {
            lstrcpynW(defShort[i], g_map[i].shortAct, 48);
            lstrcpynW(defLong[i], g_map[i].longAct, 48);
        }
        /* load defaults from code, ini wins when present */
        for (i = 0; i < 3; i++) {
            GetPrivateProfileStringW(L"map", sKeys[i], defShort[i], g_map[i].shortAct, 48, g_iniPath);
            GetPrivateProfileStringW(L"map", lKeys[i], defLong[i], g_map[i].longAct, 48, g_iniPath);
        }
    }
    holdMs       = (unsigned int)GetPrivateProfileIntW(L"options", L"hold_ms", 600, g_iniPath);
    maxPwrHoldMs = (unsigned int)GetPrivateProfileIntW(L"options", L"max_pwr_hold_ms", 3000, g_iniPath);
    pollMs       = (unsigned int)GetPrivateProfileIntW(L"options", L"poll_ms", 10, g_iniPath);
    wantOsk      = (unsigned int)GetPrivateProfileIntW(L"options", L"osk", 1, g_iniPath);
    if (holdMs < 100) holdMs = 100;
    if (pollMs < 5 || pollMs > 200) pollMs = 10;

    wsprintfW(msg, L"map PWR=%s/%s VOLUP=%s/%s VOLDOWN=%s/%s hold_ms=%u max_pwr_hold_ms=%u osk=%u noInput=%u",
              g_map[0].shortAct, g_map[0].longAct, g_map[1].shortAct, g_map[1].longAct,
              g_map[2].shortAct, g_map[2].longAct, holdMs, maxPwrHoldMs, wantOsk, noInput);
    LogLine(msg);

    /* open the control device; the driver may come up a little after logon */
    for (tryNo = 0; tryNo < 300; tryNo++) {
        h = CreateFileW(CAIHONGKEYS_WIN32_NAME, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL,
                        OPEN_EXISTING, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) break;
        if ((tryNo % 15) == 0) {
            wsprintfW(msg, L"waiting for %s err=%lu", CAIHONGKEYS_WIN32_NAME, GetLastError());
            LogLine(msg);
        }
        Sleep(1000);
    }
    if (h == INVALID_HANDLE_VALUE) {
        LogLine(L"device not available after 300 s - exit");
        return 1;
    }
    LogLine(L"device opened");

    if (stats) {
        CAIHONGKEYS_STATE s;
        DWORD got = 0;
        ZeroMemory(&s, sizeof(s));
        if (DeviceIoControl(h, CAIHONGKEYS_IOCTL_GET_STATE, NULL, 0, &s, sizeof(s), &got, NULL)) {
            LogState(&s);
            return 0;
        }
        wsprintfW(msg, L"GET_STATE failed err=%lu", GetLastError());
        LogLine(msg);
        return 2;
    }

    if (noOsk == FALSE && wantOsk) MaybeStartOsk();

    LogLine(L"event loop start");
    for (;;) {
        DWORD got = 0;
        unsigned int n, k;
        if (!DeviceIoControl(h, CAIHONGKEYS_IOCTL_GET_EVENTS, NULL, 0, evbuf, sizeof(evbuf), &got, NULL)) {
            fails++;
            if (fails <= 5) {
                wsprintfW(msg, L"GET_EVENTS failed err=%lu", GetLastError());
                LogLine(msg);
            }
            Sleep(200);
            continue;
        }
        fails = 0;
        n = got / (unsigned int)sizeof(CAIHONGKEYS_EVENT);
        for (k = 0; k < n; k++) {
            CAIHONGKEYS_EVENT *ev = &evbuf[k];
            int idx = FindKeyIndex(ev->Key);
            if (idx < 0) continue;
            if (ev->Type == CAIHONGKEYS_EVT_PRESS) {
                wsprintfW(msg, L"ev %s press", g_map[idx].name);
                LogLine(msg);
            } else if (ev->Type == CAIHONGKEYS_EVT_RELEASE) {
                const WCHAR *act = NULL;
                if (ev->Key == CAIHONGKEYS_KEY_POWER && ev->DurationMs > maxPwrHoldMs) {
                    wsprintfW(msg, L"ev %s release dur=%u ms > max_pwr_hold_ms, ignored", g_map[idx].name, ev->DurationMs);
                    LogLine(msg);
                    continue;
                }
                act = (ev->DurationMs >= holdMs) ? g_map[idx].longAct : g_map[idx].shortAct;
                wsprintfW(msg, L"ev %s release dur=%u ms -> %s%s", g_map[idx].name, ev->DurationMs, act,
                          noInput ? L" (no-input)" : L"");
                LogLine(msg);
                if (act[0] && !noInput) InjectAction(act);
            }
        }
        Sleep(pollMs);
    }
}
