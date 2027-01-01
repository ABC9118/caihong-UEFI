// CRT-free native ARM64 D3D11 windowed present test (v2: dynamic load d3d11/dxgi; only kernel32+user32 static imports).
// Creates a Win32 window + DXGI swapchain (FLIP_DISCARD or BLT), clears it to a solid
// colour every frame, calls Present, and periodically reads back the backbuffer to
// distinguish "UMD rendered but DWM/scanout shows black" from "backbuffer itself is black".
// Compile with clang --target=aarch64-pc-windows-msvc + lld-link /NODEFAULTLIB /ENTRY:entry_point.
#include <windows.h>
#include <stdint.h>
#include <stdarg.h>
#include <d3d11_1.h>
#include <dxgi1_6.h>

typedef HRESULT (WINAPI *PFN_CreateDXGIFactory1)(REFIID riid, void **ppFactory);
typedef HRESULT (WINAPI *PFN_D3D11CreateDevice)(IDXGIAdapter *pAdapter, D3D_DRIVER_TYPE DriverType, HMODULE Software, UINT Flags,
    const D3D_FEATURE_LEVEL *pFeatureLevels, UINT FeatureLevels, UINT SDKVersion,
    ID3D11Device **ppDevice, D3D_FEATURE_LEVEL *pFeatureLevel, ID3D11DeviceContext **ppImmediateContext);

static HANDLE g_file = INVALID_HANDLE_VALUE;
static char g_tag[64] = "pt";
static const char * volatile g_reloc_anchor = "PresentTest-anchor";

extern "C" {
void *memset(void *dst, int c, size_t n) {
    unsigned char *p = (unsigned char *)dst;
    for (size_t i = 0; i < n; i++) p[i] = (unsigned char)c;
    return dst;
}
void *memcpy(void *dst, const void *src, size_t n) {
    unsigned char *d = (unsigned char *)dst;
    const unsigned char *s = (const unsigned char *)src;
    for (size_t i = 0; i < n; i++) d[i] = s[i];
    return dst;
}
size_t strlen(const char *s) {
    size_t n = 0; while (s && s[n]) n++;
    return n;
}
}

static int str_len(const char *s) { int n = 0; while (s && s[n]) n++; return n; }

static int str_eq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) { if (*a != *b) return 0; a++; b++; }
    return *a == 0 && *b == 0;
}

static int str_ieq(const char *a, const char *b) {
    if (!a || !b) return 0;
    while (*a && *b) {
        char ca = *a, cb = *b;
        if (ca >= 'A' && ca <= 'Z') ca += 32;
        if (cb >= 'A' && cb <= 'Z') cb += 32;
        if (ca != cb) return 0;
        a++; b++;
    }
    return *a == 0 && *b == 0;
}

static int parse_uint(const char *s, int base, unsigned *out) {
    if (!s || !*s) return 0;
    unsigned v = 0; int any = 0;
    while (*s) {
        char c = *s; unsigned d;
        if (c >= '0' && c <= '9') d = (unsigned)(c - '0');
        else if (base == 16 && c >= 'a' && c <= 'f') d = (unsigned)(c - 'a' + 10);
        else if (base == 16 && c >= 'A' && c <= 'F') d = (unsigned)(c - 'A' + 10);
        else break;
        v = v * (unsigned)base + d; any = 1; s++;
    }
    if (!any) return 0;
    *out = v;
    return 1;
}

static char *append_str(char *p, const char *s) {
    while (s && *s) *p++ = *s++;
    return p;
}

static char *append_u64_dec(char *p, uint64_t v) {
    char tmp[24];
    int n = 0;
    do { tmp[n++] = (char)('0' + (v % 10)); v /= 10; } while (v);
    while (n > 0) *p++ = tmp[--n];
    return p;
}

static void Log2(const char *s1, const char *s2) {
    DWORD wr = 0;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s1, (DWORD)str_len(s1), &wr, NULL);
    if (s2) WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), s2, (DWORD)str_len(s2), &wr, NULL);
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), "\r\n", 2, &wr, NULL);
    if (g_file != INVALID_HANDLE_VALUE) {
        WriteFile(g_file, s1, (DWORD)str_len(s1), &wr, NULL);
        if (s2) WriteFile(g_file, s2, (DWORD)str_len(s2), &wr, NULL);
        WriteFile(g_file, "\r\n", 2, &wr, NULL);
        FlushFileBuffers(g_file);
    }
}

static void LogF(const char *fmt, ...) {
    char buf[1024];
    char *p = buf;
    const char *f = fmt;
    va_list ap;
    va_start(ap, fmt);
    while (*f && (p - buf) < (int)sizeof(buf) - 64) {
        if (*f != '%') { *p++ = *f++; continue; }
        f++;
        if (*f == '%') { *p++ = *f++; continue; }
        int is_ll = 0;
        if (f[0] == 'l' && f[1] == 'l') { is_ll = 1; f += 2; }
        else if (f[0] == 'l') { f += 1; }
        if (*f == 's') {
            const char *s = va_arg(ap, const char *);
            p = append_str(p, s ? s : "(null)");
            f++;
        } else if (*f == 'u') {
            uint64_t v = is_ll ? va_arg(ap, uint64_t) : (uint64_t)va_arg(ap, unsigned);
            p = append_u64_dec(p, v);
            f++;
        } else if (*f == 'd') {
            int v = va_arg(ap, int);
            if (v < 0) { *p++ = '-'; v = -v; }
            p = append_u64_dec(p, (uint64_t)v);
            f++;
        } else if (*f == 'x' || *f == 'p') {
            uint64_t v = (*f == 'p') ? (uint64_t)(uintptr_t)va_arg(ap, void *) : (uint64_t)va_arg(ap, unsigned);
            *p++ = '0'; *p++ = 'x';
            if (v == 0) { *p++ = '0'; }
            else {
                char tmp[20]; int n = 0;
                while (v) { unsigned nib = (unsigned)(v & 0xf); tmp[n++] = (char)((nib < 10) ? ('0' + nib) : ('a' + nib - 10)); v >>= 4; }
                while (n) *p++ = tmp[--n];
            }
            f++;
        } else {
            *p++ = '%'; if (*f) *p++ = *f++;
        }
    }
    va_end(ap);
    *p = 0;
    Log2(buf, NULL);
}

static double NowMs(void) {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}

static void w_to_utf8(const wchar_t *w, char *out, int cap) {
    if (!w) { out[0] = 0; return; }
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, NULL, NULL);
    if (n <= 0) out[0] = 0;
}

static unsigned g_w = 800, g_h = 600;

static void ReadbackPixels(ID3D11Texture2D *bb, ID3D11Texture2D *stg, ID3D11DeviceContext *ctx, const char *when) {
    if (!bb || !stg || !ctx) return;
    ctx->CopyResource(stg, bb);
    D3D11_MAPPED_SUBRESOURCE mr;
    memset(&mr, 0, sizeof(mr));
    HRESULT hr = ctx->Map(stg, 0, D3D11_MAP_READ, 0, &mr);
    if (SUCCEEDED(hr) && mr.pData) {
        const unsigned char *row = (const unsigned char *)mr.pData + (g_h / 2) * mr.RowPitch;
        const unsigned char *p = row + (g_w / 2) * 4;
        const unsigned char *p0 = (const unsigned char *)mr.pData + 8 * mr.RowPitch + 8 * 4;
        LogF("[%s] readback(%s) hr=%x pitch=%u centerBGRA=%u,%u,%u,%u cornerBGRA=%u,%u,%u,%u",
             g_tag, when, (unsigned)hr, (unsigned)mr.RowPitch,
             (unsigned)p[0], (unsigned)p[1], (unsigned)p[2], (unsigned)p[3],
             (unsigned)p0[0], (unsigned)p0[1], (unsigned)p0[2], (unsigned)p0[3]);
        ctx->Unmap(stg, 0);
    } else {
        LogF("[%s] readback(%s) map failed hr=%x", g_tag, when, (unsigned)hr);
    }
}

extern "C" void entry_point(void) {
    const char *logPath = "C:\\Users\\Public\\present_test.log";
    int effectFlip = 1;
    int seconds = 30;
    int vsync = 0;
    int borderless = 0;
    int doReadback = 1;
    int tearing = 0;
    int fmtSel = 0;
    int effectSel = 0;
    int scaleSel = 0;
    int alphaSel = 0;
    unsigned color = 0xFF00FFu; /* R,G,B order parsed below */
    unsigned rr = 0xFF, gg = 0x00, bb = 0x00;
    int posX = 120, posY = 120;

    LPWSTR cmd = GetCommandLineW();
    if (cmd) {
        /* convert command line to UTF-8 and parse --key value tokens */
        static char cl[1024];
        int n = WideCharToMultiByte(CP_UTF8, 0, cmd, -1, cl, sizeof(cl), NULL, NULL);
        if (n <= 0) cl[0] = 0;
        char *argv[48];
        int argc = 0;
        char *s = cl;
        while (*s && argc < 48) {
            while (*s == ' ' || *s == '\t') s++;
            if (!*s) break;
            if (*s == '"') {
                s++; argv[argc++] = s;
                while (*s && *s != '"') s++;
                if (*s) { *s = 0; s++; }
            } else {
                argv[argc++] = s;
                while (*s && *s != ' ' && *s != '\t') s++;
                if (*s) { *s = 0; s++; }
            }
        }
        for (int i = 1; i + 1 < argc; i++) {
            if (str_eq(argv[i], "--effect")) effectFlip = str_ieq(argv[i + 1], "flip") ? 1 : 0;
            else if (str_eq(argv[i], "--seconds")) { unsigned v; if (parse_uint(argv[i + 1], 10, &v)) seconds = (int)v; }
            else if (str_eq(argv[i], "--w")) { unsigned v; if (parse_uint(argv[i + 1], 10, &v)) g_w = v; }
            else if (str_eq(argv[i], "--h")) { unsigned v; if (parse_uint(argv[i + 1], 10, &v)) g_h = v; }
            else if (str_eq(argv[i], "--vsync")) { unsigned v; if (parse_uint(argv[i + 1], 10, &v)) vsync = (int)v; }
            else if (str_eq(argv[i], "--borderless")) borderless = 1;
            else if (str_eq(argv[i], "--tearing")) tearing = 1;
            else if (str_eq(argv[i], "--seq")) effectSel = 1;
            else if (str_eq(argv[i], "--scale-none")) scaleSel = 1;
            else if (str_eq(argv[i], "--premul")) alphaSel = 1;
            else if (str_eq(argv[i], "--format")) { if (str_ieq(argv[i + 1], "rgba8")) fmtSel = 1; else if (str_ieq(argv[i + 1], "r10")) fmtSel = 2; }
            else if (str_eq(argv[i], "--readback")) { unsigned v; if (parse_uint(argv[i + 1], 10, &v)) doReadback = (int)v; }
            else if (str_eq(argv[i], "--log")) logPath = argv[i + 1];
            else if (str_eq(argv[i], "--tag")) {
                int k = 0; const char *t = argv[i + 1];
                while (t[k] && k < 63) { g_tag[k] = t[k]; k++; }
                g_tag[k] = 0;
            }
            else if (str_eq(argv[i], "--color")) {
                unsigned v;
                if (parse_uint(argv[i + 1], 16, &v)) { color = v; rr = (v >> 16) & 0xFF; gg = (v >> 8) & 0xFF; bb = v & 0xFF; }
            }
            else if (str_eq(argv[i], "--posx")) { unsigned v; if (parse_uint(argv[i + 1], 10, &v)) posX = (int)v; }
            else if (str_eq(argv[i], "--posy")) { unsigned v; if (parse_uint(argv[i + 1], 10, &v)) posY = (int)v; }
        }
    }

    g_file = CreateFileA(logPath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    LogF("[%s] anchor=%s", g_tag, g_reloc_anchor);
    LogF("==== PresentTest start tag=%s effect=%s fmtSel=%d seq=%d tear=%d scalenone=%d premul=%d %ux%u color=%06x vsync=%d borderless=%d ====",
         g_tag, effectFlip ? "flip" : "blt", fmtSel, effectSel, tearing, scaleSel, alphaSel, g_w, g_h, color, vsync, borderless);

    HINSTANCE hInst = GetModuleHandleA(NULL);
    WNDCLASSEXA wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = hInst;
    wc.lpszClassName = "PresentTestWnd";
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    ATOM at = RegisterClassExA(&wc);
    LogF("[%s] RegisterClass at=%u err=%u", g_tag, (unsigned)at, (unsigned)GetLastError());

    DWORD style = borderless ? (WS_POPUP | WS_VISIBLE) : (WS_OVERLAPPEDWINDOW | WS_VISIBLE);
    RECT r; r.left = 0; r.top = 0; r.right = (LONG)g_w; r.bottom = (LONG)g_h;
    AdjustWindowRectEx(&r, style, FALSE, 0);
    HWND hwnd = CreateWindowExA(0, "PresentTestWnd", "PresentTest", style, posX, posY,
                                r.right - r.left, r.bottom - r.top, NULL, NULL, hInst, NULL);
    LogF("[%s] CreateWindow hwnd=%p err=%u", g_tag, (void *)hwnd, (unsigned)GetLastError());
    if (!hwnd) { Log2("no window", NULL); ExitProcess(1); }
    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    RECT wr; wr.left = wr.top = wr.right = wr.bottom = 0; GetWindowRect(hwnd, &wr);
    LogF("[%s] window rect=%d,%d,%d,%d", g_tag, (int)wr.left, (int)wr.top, (int)wr.right, (int)wr.bottom);

    HMODULE hD3d11 = LoadLibraryA("d3d11.dll");
    HMODULE hDxgi = LoadLibraryA("dxgi.dll");
    LogF("[%s] LoadLibrary d3d11=%p dxgi=%p err=%u", g_tag, (void *)hD3d11, (void *)hDxgi, (unsigned)GetLastError());
    PFN_D3D11CreateDevice pD3D11CreateDevice = hD3d11 ? (PFN_D3D11CreateDevice)GetProcAddress(hD3d11, "D3D11CreateDevice") : NULL;
    PFN_CreateDXGIFactory1 pCreateDXGIFactory1 = hDxgi ? (PFN_CreateDXGIFactory1)GetProcAddress(hDxgi, "CreateDXGIFactory1") : NULL;
    LogF("[%s] proc D3D11CreateDevice=%p CreateDXGIFactory1=%p", g_tag, (void *)pD3D11CreateDevice, (void *)pCreateDXGIFactory1);
    if (!pD3D11CreateDevice || !pCreateDXGIFactory1) { Log2("proc missing", NULL); ExitProcess(2); }
    IDXGIFactory1 *fact = NULL;
    HRESULT hr = pCreateDXGIFactory1(__uuidof(IDXGIFactory1), (void **)&fact);
    LogF("[%s] CreateDXGIFactory1 hr=%x", g_tag, (unsigned)hr);
    if (FAILED(hr) || !fact) ExitProcess(2);

    IDXGIAdapter1 *hw = NULL;
    char hwName[128] = "unknown";
    for (UINT i = 0; i < 16; ++i) {
        IDXGIAdapter1 *ad = NULL;
        hr = fact->EnumAdapters1(i, &ad);
        if (hr == DXGI_ERROR_NOT_FOUND || FAILED(hr) || !ad) break;
        DXGI_ADAPTER_DESC1 d;
        memset(&d, 0, sizeof(d));
        ad->GetDesc1(&d);
        char nm[256]; w_to_utf8(d.Description, nm, sizeof(nm));
        LogF("[%s] Adapter[%u] '%s' vendor=0x%x dev=0x%x flags=0x%x", g_tag, i, nm, d.VendorId, d.DeviceId, d.Flags);
        if (!hw && (d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) == 0 && d.VendorId != 0x1414) {
            hw = ad;
            int k = 0; while (nm[k] && k < 127) { hwName[k] = nm[k]; k++; } hwName[k] = 0;
            continue;
        }
        ad->Release();
    }
    if (!hw) { Log2("no hardware adapter", NULL); ExitProcess(3); }

    D3D_FEATURE_LEVEL fls[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
    ID3D11Device *dev = NULL;
    ID3D11DeviceContext *ctx = NULL;
    D3D_FEATURE_LEVEL got = D3D_FEATURE_LEVEL_10_0;
    hr = pD3D11CreateDevice(hw, D3D_DRIVER_TYPE_UNKNOWN, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, fls, 4,
                           D3D11_SDK_VERSION, &dev, &got, &ctx);
    LogF("[%s] D3D11CreateDevice hr=%x fl=%x dev=%p ctx=%p", g_tag, (unsigned)hr, (unsigned)got, (void *)dev, (void *)ctx);
    if (FAILED(hr) || !dev || !ctx) ExitProcess(4);

    IDXGIFactory2 *fact2 = NULL;
    hr = fact->QueryInterface(__uuidof(IDXGIFactory2), (void **)&fact2);
    LogF("[%s] QI IDXGIFactory2 hr=%x", g_tag, (unsigned)hr);
    if (FAILED(hr) || !fact2) ExitProcess(5);

    DXGI_SWAP_CHAIN_DESC1 scd;
    memset(&scd, 0, sizeof(scd));
    scd.Width = g_w;
    scd.Height = g_h;
    scd.Format = (fmtSel == 1) ? DXGI_FORMAT_R8G8B8A8_UNORM : ((fmtSel == 2) ? DXGI_FORMAT_R10G10B10A2_UNORM : DXGI_FORMAT_B8G8R8A8_UNORM);
    scd.Stereo = FALSE;
    scd.SampleDesc.Count = 1;
    scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    scd.BufferCount = effectFlip ? 2 : 1;
    scd.Scaling = scaleSel ? DXGI_SCALING_NONE : DXGI_SCALING_STRETCH;
    scd.SwapEffect = effectSel ? DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL : (effectFlip ? DXGI_SWAP_EFFECT_FLIP_DISCARD : DXGI_SWAP_EFFECT_DISCARD);
    scd.AlphaMode = alphaSel ? DXGI_ALPHA_MODE_PREMULTIPLIED : DXGI_ALPHA_MODE_UNSPECIFIED;
    scd.Flags = tearing ? 0x200u : 0u;
    IDXGISwapChain1 *sc = NULL;
    hr = fact2->CreateSwapChainForHwnd(dev, hwnd, &scd, NULL, NULL, &sc);
    LogF("[%s] CreateSwapChainForHwnd hr=%x sc=%p", g_tag, (unsigned)hr, (void *)sc);
    if (FAILED(hr) || !sc) {
        LogF("[%s] swapchain failed, abort", g_tag);
        ExitProcess(6);
    }
    {
        DXGI_SWAP_CHAIN_DESC1 d1; memset(&d1, 0, sizeof(d1));
        sc->GetDesc1(&d1);
        LogF("[%s] swapchain desc %ux%u fmt=%u buffers=%u effect=%u scale=%u flags=0x%x",
             g_tag, d1.Width, d1.Height, (unsigned)d1.Format, d1.BufferCount, (unsigned)d1.SwapEffect, (unsigned)d1.Scaling, d1.Flags);
    }

    ID3D11Texture2D *bbtex = NULL;
    hr = sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bbtex);
    LogF("[%s] GetBuffer hr=%x tex=%p", g_tag, (unsigned)hr, (void *)bbtex);
    if (FAILED(hr) || !bbtex) ExitProcess(7);
    ID3D11RenderTargetView *rtv = NULL;
    hr = dev->CreateRenderTargetView(bbtex, NULL, &rtv);
    LogF("[%s] CreateRTV hr=%x rtv=%p", g_tag, (unsigned)hr, (void *)rtv);
    if (FAILED(hr) || !rtv) ExitProcess(8);

    ID3D11Texture2D *stg = NULL;
    {
        D3D11_TEXTURE2D_DESC td; memset(&td, 0, sizeof(td));
        bbtex->GetDesc(&td);
        LogF("[%s] backbuffer desc %ux%u fmt=%u usage=%u bind=0x%x misc=0x%x",
             g_tag, td.Width, td.Height, (unsigned)td.Format, (unsigned)td.Usage, td.BindFlags, td.MiscFlags);
        td.Usage = D3D11_USAGE_STAGING;
        td.BindFlags = 0;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        td.MiscFlags = 0;
        hr = dev->CreateTexture2D(&td, NULL, &stg);
        LogF("[%s] CreateStaging hr=%x stg=%p", g_tag, (unsigned)hr, (void *)stg);
    }

    const float col[4] = { rr / 255.0f, gg / 255.0f, bb / 255.0f, 1.0f };
    double t0 = NowMs();
    unsigned frames = 0, fails = 0, ok = 0;
    HRESULT lastHr = 0;
    int rb1 = 0, rb2 = 0;
    double nextLog = 2000.0;
    while ((NowMs() - t0) < (double)seconds * 1000.0) {
        MSG msg;
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        ctx->ClearRenderTargetView(rtv, col);
        HRESULT hrP = sc->Present(vsync ? 1u : 0u, (tearing && !vsync) ? 0x200u : 0u);
        frames++;
        if (SUCCEEDED(hrP)) ok++; else { fails++; lastHr = hrP; }
        if (doReadback && !rb1 && frames == 5) { ReadbackPixels(bbtex, stg, ctx, "frame5"); rb1 = 1; }
        double el = NowMs() - t0;
        if (el >= nextLog) {
            LogF("[%s] t=%dms frames=%u ok=%u fails=%u lastHr=%x", g_tag, (int)el, frames, ok, fails, (unsigned)lastHr);
            nextLog += 2000.0;
        }
        if (!vsync) Sleep(16);
    }
    if (doReadback && !rb2) { ReadbackPixels(bbtex, stg, ctx, "end"); rb2 = 1; }
    LogF("[%s] done frames=%u ok=%u fails=%u lastHr=%x elapsed=%dms", g_tag, frames, ok, fails, (unsigned)lastHr, (int)(NowMs() - t0));
    Log2("==== PresentTest end ====", NULL);
    if (g_file != INVALID_HANDLE_VALUE) CloseHandle(g_file);
    ExitProcess(0);
}
