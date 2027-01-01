// CRT-free native ARM64 D3D11 draw probe: offscreen fullscreen triangle vs swapchain fullscreen triangle.
// Answers: does Draw() render into (a) normal offscreen render target, (b) swapchain backbuffer?
#include <windows.h>
#include <stdint.h>
#include <stdarg.h>
#include <d3d11_1.h>
#include <dxgi1_6.h>

static HANDLE g_file = INVALID_HANDLE_VALUE;
static HANDLE g_std = INVALID_HANDLE_VALUE;

extern "C" {
void *memset(void *dst, int c, size_t n) { unsigned char *p = (unsigned char *)dst; for (size_t i = 0; i < n; i++) p[i] = (unsigned char)c; return dst; }
void *memcpy(void *dst, const void *src, size_t n) { unsigned char *d = (unsigned char *)dst; const unsigned char *s = (const unsigned char *)src; for (size_t i = 0; i < n; i++) d[i] = s[i]; return dst; }
size_t strlen(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
}
static int str_len(const char *s) { int n = 0; while (s && s[n]) n++; return n; }
static char *app(char *p, const char *s) { while (s && *s) *p++ = *s++; return p; }
static char *appu(char *p, uint64_t v) {
    char t[24]; int n = 0; do { t[n++] = (char)('0' + (int)(v % 10)); v /= 10; } while (v);
    while (n) *p++ = t[--n]; return p;
}
static char *apph(char *p, uint64_t v) {
    char t[20]; int n = 0; *p++ = '0'; *p++ = 'x';
    if (!v) { *p++ = '0'; return p; }
    while (v) { unsigned nib = (unsigned)(v & 0xf); t[n++] = (char)((nib < 10) ? ('0' + nib) : ('a' + nib - 10)); v >>= 4; }
    while (n) *p++ = t[--n];
    return p;
}
static void LogF(const char *fmt, ...) {
    char buf[1024]; char *p = buf; const char *f = fmt;
    va_list ap; va_start(ap, fmt);
    while (*f && (p - buf) < (int)sizeof(buf) - 64) {
        if (*f != '%') { *p++ = *f++; continue; }
        f++;
        if (*f == '%') { *p++ = *f++; continue; }
        if (*f == 's') { const char *s = va_arg(ap, const char *); p = app(p, s ? s : "(null)"); f++; }
        else if (*f == 'u') { p = appu(p, va_arg(ap, unsigned)); f++; }
        else if (*f == 'x' || *f == 'p') { uint64_t v = (*f == 'p') ? (uint64_t)(uintptr_t)va_arg(ap, void *) : (uint64_t)va_arg(ap, unsigned); p = apph(p, v); f++; }
        else { *p++ = '%'; if (*f) *p++ = *f++; }
    }
    va_end(ap); *p = 0;
    DWORD wr = 0;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), buf, (DWORD)str_len(buf), &wr, NULL);
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), "\r\n", 2, &wr, NULL);
    if (g_file != INVALID_HANDLE_VALUE) { WriteFile(g_file, buf, (DWORD)str_len(buf), &wr, NULL); WriteFile(g_file, "\r\n", 2, &wr, NULL); FlushFileBuffers(g_file); }
}

static double NowMs(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart * 1000.0 / (double)f.QuadPart; }

typedef HRESULT (WINAPI *PFN_CreateDXGIFactory1)(REFIID, void **);
typedef HRESULT (WINAPI *PFN_D3D11CreateDevice)(IDXGIAdapter *, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL *, UINT, UINT, ID3D11Device **, D3D_FEATURE_LEVEL *, ID3D11DeviceContext **);
typedef HRESULT (WINAPI *PFN_D3DCompile)(LPCVOID, SIZE_T, LPCSTR, const void *, void *, LPCSTR, LPCSTR, UINT, UINT, ID3DBlob **, ID3DBlob **);

static void LogMap(ID3D11DeviceContext *ctx, ID3D11Texture2D *stg, unsigned pitchRow, const char *tag) {
    D3D11_MAPPED_SUBRESOURCE mr; memset(&mr, 0, sizeof(mr));
    HRESULT hr = ctx->Map(stg, 0, D3D11_MAP_READ, 0, &mr);
    if (SUCCEEDED(hr) && mr.pData) {
        const unsigned char *p = (const unsigned char *)mr.pData + 128 * mr.RowPitch + 128 * 4;
        LogF("MAP %s hr=%x BGRA=%u,%u,%u,%u", tag, (unsigned)hr, p[0], p[1], p[2], p[3]);
        ctx->Unmap(stg, 0);
    } else LogF("MAP %s failed hr=%x", tag, (unsigned)hr);
}

extern "C" void entry_point(void) {
    g_file = CreateFileA("C:\\Users\\Public\\draw_probe.log", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    LogF("DrawProbe start");

    HINSTANCE hInst = GetModuleHandleA(NULL);
    WNDCLASSEXA wc; memset(&wc, 0, sizeof(wc)); wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcA; wc.hInstance = hInst; wc.lpszClassName = "DrawProbeWnd";
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    RegisterClassExA(&wc);
    DWORD style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
    RECT r = { 0, 0, 800, 600 }; AdjustWindowRectEx(&r, style, FALSE, 0);
    HWND hwnd = CreateWindowExA(0, "DrawProbeWnd", "DrawProbe", style, 80, 80, r.right - r.left, r.bottom - r.top, NULL, NULL, hInst, NULL);
    ShowWindow(hwnd, SW_SHOW); UpdateWindow(hwnd);

    HMODULE hD = LoadLibraryA("d3d11.dll"), hX = LoadLibraryA("dxgi.dll");
    PFN_D3D11CreateDevice pCreate = (PFN_D3D11CreateDevice)GetProcAddress(hD, "D3D11CreateDevice");
    PFN_CreateDXGIFactory1 pFact = (PFN_CreateDXGIFactory1)GetProcAddress(hX, "CreateDXGIFactory1");
    IDXGIFactory1 *fact = NULL; pFact(__uuidof(IDXGIFactory1), (void **)&fact);
    IDXGIAdapter1 *ad = NULL; fact->EnumAdapters1(0, &ad);
    D3D_FEATURE_LEVEL fls[] = { D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0 };
    ID3D11Device *dev = NULL; ID3D11DeviceContext *ctx = NULL; D3D_FEATURE_LEVEL got;
    HRESULT hr = pCreate(ad, D3D_DRIVER_TYPE_UNKNOWN, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT, fls, 2, D3D11_SDK_VERSION, &dev, &got, &ctx);
    LogF("device hr=%x", (unsigned)hr);

    IDXGIFactory2 *f2 = NULL; fact->QueryInterface(__uuidof(IDXGIFactory2), (void **)&f2);
    DXGI_SWAP_CHAIN_DESC1 scd; memset(&scd, 0, sizeof(scd));
    scd.Width = 800; scd.Height = 600; scd.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    scd.SampleDesc.Count = 1; scd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; scd.BufferCount = 2;
    scd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; scd.Scaling = DXGI_SCALING_STRETCH;
    IDXGISwapChain1 *sc = NULL;
    hr = f2->CreateSwapChainForHwnd(dev, hwnd, &scd, NULL, NULL, &sc);
    LogF("swapchain hr=%x", (unsigned)hr);
    ID3D11Texture2D *bb = NULL; sc->GetBuffer(0, __uuidof(ID3D11Texture2D), (void **)&bb);
    ID3D11RenderTargetView *bbRtv = NULL; dev->CreateRenderTargetView(bb, NULL, &bbRtv);

    // shaders
    HMODULE hc = LoadLibraryA("d3dcompiler_47.dll");
    PFN_D3DCompile pCompile = (PFN_D3DCompile)GetProcAddress(hc, "D3DCompile");
    const char *vsSrc = "float4 main(float3 pos : POSITION) : SV_Position { return float4(pos, 1.0); }";
    const char *psSrc = "float4 main() : SV_Target { return float4(1.0, 0.5, 0.0, 1.0); }";
    ID3DBlob *vsB = NULL, *psB = NULL, *eB = NULL;
    HRESULT r1 = pCompile(vsSrc, str_len(vsSrc), "vs", NULL, NULL, "main", "vs_4_0", 0, 0, &vsB, &eB);
    HRESULT r2 = pCompile(psSrc, str_len(psSrc), "ps", NULL, NULL, "main", "ps_4_0", 0, 0, &psB, &eB);
    LogF("compile vs=%x ps=%x", (unsigned)r1, (unsigned)r2);
    ID3D11VertexShader *vs = NULL; ID3D11PixelShader *ps = NULL;
    if (SUCCEEDED(r1) && SUCCEEDED(r2)) { dev->CreateVertexShader(vsB->GetBufferPointer(), vsB->GetBufferSize(), NULL, &vs); dev->CreatePixelShader(psB->GetBufferPointer(), psB->GetBufferSize(), NULL, &ps); }

    // offscreen RT
    D3D11_TEXTURE2D_DESC td; memset(&td, 0, sizeof(td));
    td.Width = 256; td.Height = 256; td.MipLevels = 1; td.ArraySize = 1; td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET;
    ID3D11Texture2D *rt = NULL, *stg = NULL; ID3D11RenderTargetView *rtRtv = NULL;
    dev->CreateTexture2D(&td, NULL, &rt); dev->CreateRenderTargetView(rt, NULL, &rtRtv);
    D3D11_TEXTURE2D_DESC sd = td; sd.Usage = D3D11_USAGE_STAGING; sd.BindFlags = 0; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    dev->CreateTexture2D(&sd, NULL, &stg);
    ID3D11Texture2D *bbStg = NULL;
    { D3D11_TEXTURE2D_DESC bd; bb->GetDesc(&bd); bd.Usage = D3D11_USAGE_STAGING; bd.BindFlags = 0; bd.CPUAccessFlags = D3D11_CPU_ACCESS_READ; dev->CreateTexture2D(&bd, NULL, &bbStg); }

    D3D11_INPUT_ELEMENT_DESC il[] = { { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 } };
    ID3D11InputLayout *ilObj = NULL;
    HRESULT hl = dev->CreateInputLayout(il, 1, vsB->GetBufferPointer(), vsB->GetBufferSize(), &ilObj);
    LogF("CreateInputLayout hr=%x il=%p", (unsigned)hl, (void *)ilObj);
    const float quad[18] = {
        -1.f,-1.f,0.f,  -1.f,1.f,0.f,   1.f,1.f,0.f,
        -1.f,-1.f,0.f,   1.f,1.f,0.f,   1.f,-1.f,0.f
    };
    D3D11_BUFFER_DESC bd; memset(&bd, 0, sizeof(bd)); bd.ByteWidth = sizeof(quad); bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA srd; memset(&srd, 0, sizeof(srd)); srd.pSysMem = quad;
    ID3D11Buffer *vb = NULL; HRESULT hv = dev->CreateBuffer(&bd, &srd, &vb);
    LogF("CreateVB hr=%x vb=%p", (unsigned)hv, (void *)vb);
    UINT stride = 12, offset = 0;

    const float blue[4] = { 0, 0, 1, 1 };
    // Offscreen Draw test (explicit Flush + readback)
    ctx->OMSetRenderTargets(1, &rtRtv, NULL); ctx->ClearRenderTargetView(rtRtv, blue);
    ctx->IASetInputLayout(ilObj); ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(vs, NULL, 0); ctx->PSSetShader(ps, NULL, 0);
    D3D11_VIEWPORT vp = { 0, 0, 256, 256, 0, 1 }; ctx->RSSetViewports(1, &vp);
    ctx->Draw(6, 0);
    ctx->CopyResource(stg, rt); ctx->Flush();
    LogMap(ctx, stg, 1024, "offscreen after Draw+Flush");

    // On-screen loop: clear blue + Draw fullscreen triangle (orange)
    unsigned frames = 0; int doneMap1 = 0, doneMap2 = 0;
    double t0 = NowMs();
    while (NowMs() - t0 < 20000.0) {
        MSG m; while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        ctx->OMSetRenderTargets(1, &bbRtv, NULL); ctx->ClearRenderTargetView(bbRtv, blue);
        ctx->IASetInputLayout(ilObj); ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs, NULL, 0); ctx->PSSetShader(ps, NULL, 0);
        D3D11_VIEWPORT vp2 = { 0, 0, 800, 600, 0, 1 }; ctx->RSSetViewports(1, &vp2);
        ctx->Draw(6, 0);
        if (!doneMap1) { ctx->CopyResource(bbStg, bb); ctx->Flush(); LogMap(ctx, bbStg, 0, "swapchain after Draw (no Present yet)"); doneMap1 = 1; }
        HRESULT hrP = sc->Present(0, 0);
        frames++;
        if (frames == 200 && !doneMap2) { ctx->CopyResource(bbStg, bb); ctx->Flush(); LogMap(ctx, bbStg, 0, "swapchain frame200"); doneMap2 = 1; }
        (void)hrP;
        Sleep(16);
    }
    LogF("done frames=%u", frames);
    ExitProcess(0);
}
