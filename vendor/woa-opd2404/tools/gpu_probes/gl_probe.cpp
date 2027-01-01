// CRT-free native ARM64 minimal OpenGL (WGL) present probe (uses system opengl32 -> registered ICD).
// Opens an 800x600 window, creates a legacy OpenGL context, clears to a color each frame and
// calls SwapBuffers. Logs SwapBuffers count and window info; screenshots confirm visibility.
#include <windows.h>
#include <stdint.h>
#include <stdarg.h>

static HANDLE g_file = INVALID_HANDLE_VALUE;
extern "C" {
void *memset(void *dst, int c, size_t n) { unsigned char *p = (unsigned char *)dst; for (size_t i = 0; i < n; i++) p[i] = (unsigned char)c; return dst; }
void *memcpy(void *dst, const void *src, size_t n) { unsigned char *d = (unsigned char *)dst; const unsigned char *s = (const unsigned char *)src; for (size_t i = 0; i < n; i++) d[i] = s[i]; return dst; }
}
static int str_len(const char *s) { int n = 0; while (s && s[n]) n++; return n; }
static char *app(char *p, const char *s) { while (s && *s) *p++ = *s++; return p; }
static char *appu(char *p, unsigned v) {
    char t[16]; int n = 0; do { t[n++] = (char)('0' + (v % 10)); v /= 10; } while (v);
    while (n) *p++ = t[--n]; return p;
}
static char *apph(char *p, uint64_t v) {
    char t[20]; int n = 0; *p++ = '0'; *p++ = 'x';
    if (!v) { *p++ = '0'; return p; }
    while (v) { unsigned nib = (unsigned)(v & 0xf); t[n++] = (char)((nib < 10) ? ('0' + nib) : ('a' + nib - 10)); v >>= 4; }
    while (n) *p++ = t[--n];
    return p;
}
static void LogRaw(const char *s) {
    DWORD wr = 0;
    if (g_file != INVALID_HANDLE_VALUE) {
        WriteFile(g_file, s, (DWORD)str_len(s), &wr, NULL);
        WriteFile(g_file, "\r\n", 2, &wr, NULL);
        FlushFileBuffers(g_file);
    }
}
static void LogF(const char *fmt, ...) {
    char buf[512]; char *p = buf; const char *f = fmt;
    va_list ap; va_start(ap, fmt);
    while (*f && (p - buf) < (int)sizeof(buf) - 64) {
        if (*f != '%') { *p++ = *f++; continue; }
        f++;
        if (*f == '%') { *p++ = *f++; continue; }
        if (*f == 's') { const char *s = va_arg(ap, const char *); p = app(p, s ? s : "(null)"); f++; }
        else if (*f == 'u' || *f == 'd') { unsigned v = va_arg(ap, unsigned); p = appu(p, v); f++; }
        else if (*f == 'x' || *f == 'p') { uint64_t v = (*f == 'p') ? (uint64_t)(uintptr_t)va_arg(ap, void *) : (uint64_t)va_arg(ap, unsigned); p = apph(p, v); f++; }
        else { *p++ = '%'; if (*f) *p++ = *f++; }
    }
    va_end(ap); *p = 0;
    LogRaw(buf);
}

extern "C" void entry_point(void) {
    const char *logPath = "C:\\Users\\Public\\gl_probe.log";
    int seconds = 25;
    LPWSTR cmd = GetCommandLineW();
    if (cmd) {
        static char cl[512];
        int n = WideCharToMultiByte(CP_UTF8, 0, cmd, -1, cl, sizeof(cl), NULL, NULL);
        if (n > 0) {
            for (int i = 0; cl[i] && cl[i + 10]; i++) {
                if (cl[i] == '-' && cl[i + 1] == '-' && cl[i + 2] == 's') { int j = i + 10; if (cl[i + 10] == ' ') j = i + 10; }
            }
            /* simple: --seconds N */
            for (int i = 0; cl[i]; i++) {
                if (cl[i] == '-' && cl[i + 1] == '-' && cl[i + 2] == 's' && cl[i + 8] == ' ') {
                    int v = 0, j = i + 9;
                    while (cl[j] >= '0' && cl[j] <= '9') { v = v * 10 + (cl[j] - '0'); j++; }
                    if (v > 0) seconds = v;
                }
            }
        }
    }
    g_file = CreateFileA(logPath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    LogF("GL probe start sec=%u", (unsigned)seconds);

    HINSTANCE hInst = GetModuleHandleA(NULL);
    WNDCLASSEXA wc; memset(&wc, 0, sizeof(wc)); wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcA; wc.hInstance = hInst; wc.lpszClassName = "GlProbeWnd";
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    RegisterClassExA(&wc);
    DWORD style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
    RECT r = { 0, 0, 800, 600 }; AdjustWindowRectEx(&r, style, FALSE, 0);
    HWND hwnd = CreateWindowExA(0, "GlProbeWnd", "GlProbe", style, 150, 150, r.right - r.left, r.bottom - r.top, NULL, NULL, hInst, NULL);
    ShowWindow(hwnd, SW_SHOW); UpdateWindow(hwnd);
    HDC hdc = GetDC(hwnd);
    LogF("hwnd=%p hdc=%p", (void *)hwnd, (void *)hdc);

    HMODULE gl = LoadLibraryA("opengl32.dll");
    HMODULE gdi = GetModuleHandleA("gdi32.dll");
    if (!gdi) gdi = LoadLibraryA("gdi32.dll");
    LogF("opengl32=%p gdi32=%p", (void *)gl, (void *)gdi);
    if (!gl || !gdi || !hdc) ExitProcess(2);

    typedef BOOL (WINAPI *PFN_CPF)(HDC, const PIXELFORMATDESCRIPTOR *);
    typedef int (WINAPI *PFN_GPF)(HDC);
    typedef BOOL (WINAPI *PFN_SPF)(HDC, int, const PIXELFORMATDESCRIPTOR *);
    typedef HGLRC (WINAPI *PFN_WCC)(HDC);
    typedef BOOL (WINAPI *PFN_WMC)(HDC, HGLRC);
    typedef BOOL (WINAPI *PFN_SB)(HDC);
    typedef void (APIENTRY *PFN_GC)(float, float, float, float);
    typedef void (APIENTRY *PFN_GI)(unsigned int);

    PFN_CPF pCPF = (PFN_CPF)GetProcAddress(gdi, "ChoosePixelFormat");
    PFN_SPF pSPF = (PFN_SPF)GetProcAddress(gdi, "SetPixelFormat");
    PFN_GPF pGPF = (PFN_GPF)GetProcAddress(gdi, "GetPixelFormat");
    PFN_WCC pWCC = (PFN_WCC)GetProcAddress(gl, "wglCreateContext");
    PFN_WMC pWMC = (PFN_WMC)GetProcAddress(gl, "wglMakeCurrent");
    PFN_SB pSB = (PFN_SB)GetProcAddress(gdi, "SwapBuffers");
    PFN_GC pGC = (PFN_GC)GetProcAddress(gl, "glClearColor");
    PFN_GI pGI = (PFN_GI)GetProcAddress(gl, "glClear");
    LogF("procs CPF=%p SPF=%p WCC=%p SB=%p GC=%p GI=%p", (void *)pCPF, (void *)pSPF, (void *)pWCC, (void *)pSB, (void *)pGC, (void *)pGI);
    if (!pCPF || !pSPF || !pWCC || !pWMC || !pSB) ExitProcess(3);

    PIXELFORMATDESCRIPTOR pfd; memset(&pfd, 0, sizeof(pfd));
    pfd.nSize = sizeof(pfd); pfd.nVersion = 1;
    pfd.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL | PFD_DOUBLEBUFFER;
    pfd.iPixelType = PFD_TYPE_RGBA; pfd.cColorBits = 32; pfd.cDepthBits = 24; pfd.iLayerType = PFD_MAIN_PLANE;
    int pf = pCPF(hdc, &pfd);
    LogF("ChoosePixelFormat=%d", pf);
    if (!pf) ExitProcess(4);
    BOOL spf = pSPF(hdc, pf, &pfd);
    LogF("SetPixelFormat=%d err=%u", (unsigned)spf, GetLastError());
    HGLRC ctx = pWCC(hdc);
    LogF("wglCreateContext=%p", (void *)ctx);
    if (!ctx) ExitProcess(5);
    BOOL wmc = pWMC(hdc, ctx);
    LogF("wglMakeCurrent=%d", (unsigned)wmc);

    unsigned long frames = 0;
    for (int t = 0; t < seconds * 10; t++) {
        MSG msg; while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        if (pGC && pGI) { pGC(0.2f, 0.9f, 0.3f, 1.0f); pGI(0x4000); }
        BOOL sb = pSB(hdc);
        if (!sb) LogF("SwapBuffers failed frame=%u err=%u", frames, GetLastError());
        frames++;
        Sleep(90);
    }
    LogF("GL probe done frames=%u", frames);
    ExitProcess(0);
}
