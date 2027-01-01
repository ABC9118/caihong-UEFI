// CRT-free native ARM64 API maturity probe for OPD2404 GPU:
//  A) D3D12 device creation + clear blue + fence + readback (via d3d12.dll)
//  B) Panel backlight via DxgkDdiSetBrightness (IOCTL_VIDEO_SET_DISPLAY_BRIGHTNESS on \\.\DISPLAY1)
//  C) Refresh-rate mode switching on 3000x2120 (ChangeDisplaySettingsEx + readback of current mode)
#include <windows.h>
#include <stdint.h>
#include <stdarg.h>
#include <d3d12.h>
#include <dxgi1_6.h>

static HANDLE g_file = INVALID_HANDLE_VALUE;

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
        else if (*f == 'd') { int v = va_arg(ap, int); if (v < 0) { *p++ = '-'; p = appu(p, (unsigned)(-v)); } else p = appu(p, (unsigned)v); f++; }
        else if (*f == 'x' || *f == 'p') { uint64_t v = (*f == 'p') ? (uint64_t)(uintptr_t)va_arg(ap, void *) : (uint64_t)va_arg(ap, unsigned); p = apph(p, v); f++; }
        else { *p++ = '%'; if (*f) *p++ = *f++; }
    }
    va_end(ap); *p = 0;
    DWORD wr = 0;
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), buf, (DWORD)str_len(buf), &wr, NULL);
    WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), "\r\n", 2, &wr, NULL);
    if (g_file != INVALID_HANDLE_VALUE) { WriteFile(g_file, buf, (DWORD)str_len(buf), &wr, NULL); WriteFile(g_file, "\r\n", 2, &wr, NULL); FlushFileBuffers(g_file); }
}

#define IOCTL_VIDEO_SET_DISPLAY_BRIGHTNESS 0x23049Cu
#define IOCTL_VIDEO_QUERY_DISPLAY_BRIGHTNESS 0x230498u

typedef HRESULT (WINAPI *PFN_D3D12CreateDevice)(IUnknown *, D3D_FEATURE_LEVEL, REFIID, void **);

static void TestD3D12(void) {
    LogF("=== A) D3D12 test ===");
    HMODULE hD12 = LoadLibraryA("d3d12.dll");
    HMODULE hX = LoadLibraryA("dxgi.dll");
    LogF("LoadLibrary d3d12=%p dxgi=%p", (void *)hD12, (void *)hX);
    if (!hD12) return;
    PFN_D3D12CreateDevice pCreate = (PFN_D3D12CreateDevice)GetProcAddress(hD12, "D3D12CreateDevice");
    typedef HRESULT (WINAPI *PFN_CreateDXGIFactory1)(REFIID, void **);
    PFN_CreateDXGIFactory1 pFact = (PFN_CreateDXGIFactory1)GetProcAddress(hX, "CreateDXGIFactory1");
    IDXGIFactory1 *fact = NULL; pFact(__uuidof(IDXGIFactory1), (void **)&fact);
    IDXGIAdapter1 *ad = NULL; fact->EnumAdapters1(0, &ad);
    ID3D12Device *dev = NULL;
    HRESULT hr = pCreate ? pCreate(ad, D3D_FEATURE_LEVEL_11_0, __uuidof(ID3D12Device), (void **)&dev) : E_FAIL;
    LogF("D3D12CreateDevice hr=%x dev=%p", (unsigned)hr, (void *)dev);
    if (FAILED(hr) || !dev) return;

    ID3D12CommandQueue *q = NULL; ID3D12CommandAllocator *alloc = NULL; ID3D12GraphicsCommandList *list = NULL;
    ID3D12Resource *rt = NULL, *rb = NULL; ID3D12DescriptorHeap *heap = NULL; ID3D12Fence *fence = NULL; HANDLE ev = NULL;
    D3D12_COMMAND_QUEUE_DESC qd = { D3D12_COMMAND_LIST_TYPE_DIRECT, 0, D3D12_COMMAND_QUEUE_FLAG_NONE, 0 };
    LogF("Q hr=%x", (unsigned)dev->CreateCommandQueue(&qd, __uuidof(ID3D12CommandQueue), (void **)&q));
    LogF("Alloc hr=%x", (unsigned)dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, __uuidof(ID3D12CommandAllocator), (void **)&alloc));
    LogF("List hr=%x", (unsigned)dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc, NULL, __uuidof(ID3D12GraphicsCommandList), (void **)&list));
    D3D12_HEAP_PROPERTIES hp; memset(&hp, 0, sizeof(hp)); hp.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC rd; memset(&rd, 0, sizeof(rd));
    rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D; rd.Width = 256; rd.Height = 256; rd.DepthOrArraySize = 1; rd.MipLevels = 1;
    rd.Format = DXGI_FORMAT_R8G8B8A8_UNORM; rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_UNKNOWN; rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
    LogF("RT hr=%x", (unsigned)dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_RENDER_TARGET, NULL, __uuidof(ID3D12Resource), (void **)&rt));
    D3D12_HEAP_PROPERTIES hpRb = hp; hpRb.Type = D3D12_HEAP_TYPE_READBACK;
    rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = 256 * 1024; rd.Height = 1; rd.Format = DXGI_FORMAT_UNKNOWN; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR; rd.Flags = D3D12_RESOURCE_FLAG_NONE;
    LogF("RB hr=%x", (unsigned)dev->CreateCommittedResource(&hpRb, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, NULL, __uuidof(ID3D12Resource), (void **)&rb));
    D3D12_DESCRIPTOR_HEAP_DESC hd = { D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1, D3D12_DESCRIPTOR_HEAP_FLAG_NONE, 0 };
    dev->CreateDescriptorHeap(&hd, __uuidof(ID3D12DescriptorHeap), (void **)&heap);
    dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), (void **)&fence);
    ev = CreateEventA(NULL, FALSE, FALSE, NULL);

    if (q && alloc && list && rt && rb && heap && fence && ev) {
        D3D12_CPU_DESCRIPTOR_HANDLE cpuH = heap->GetCPUDescriptorHandleForHeapStart();
        dev->CreateRenderTargetView(rt, NULL, cpuH);
        alloc->Reset(); list->Reset(alloc, NULL);
        const float blue[4] = { 0.0f, 0.0f, 1.0f, 1.0f };
        list->OMSetRenderTargets(1, &cpuH, FALSE, NULL); list->ClearRenderTargetView(cpuH, blue, 0, NULL);
        D3D12_RESOURCE_BARRIER bar; memset(&bar, 0, sizeof(bar));
        bar.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; bar.Transition.pResource = rt; bar.Transition.Subresource = 0;
        bar.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET; bar.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
        list->ResourceBarrier(1, &bar);
        D3D12_TEXTURE_COPY_LOCATION srcL, dstL; memset(&srcL, 0, sizeof(srcL)); memset(&dstL, 0, sizeof(dstL));
        srcL.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; srcL.pResource = rt; srcL.SubresourceIndex = 0;
        dstL.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; dstL.pResource = rb;
        dstL.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        dstL.PlacedFootprint.Footprint.Width = 256; dstL.PlacedFootprint.Footprint.Height = 256; dstL.PlacedFootprint.Footprint.Depth = 1; dstL.PlacedFootprint.Footprint.RowPitch = 1024;
        list->CopyTextureRegion(&dstL, 0, 0, 0, &srcL, NULL);
        bar.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE; bar.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
        list->ResourceBarrier(1, &bar); list->Close();
        q->ExecuteCommandLists(1, (ID3D12CommandList * const *)&list);
        fence->Signal(1); fence->SetEventOnCompletion(1, ev);
        DWORD wr = WaitForSingleObject(ev, 8000);
        LogF("Execute+Signal wait=%u completedFence=%u", (unsigned)wr, (unsigned)fence->GetCompletedValue());
        D3D12_RANGE rng = { 0, 256 * 1024 }; void *p = NULL;
        if (SUCCEEDED(rb->Map(0, &rng, &p)) && p) {
            const unsigned char *rC = (const unsigned char *)p + 128 * 1024 + 128 * 4;
            LogF("D3D12 clear(blue) readback BGRA=%u,%u,%u,%u", rC[0], rC[1], rC[2], rC[3]);
            rb->Unmap(0, NULL);
        } else LogF("D3D12 Map failed");
    }
    if (dev) dev->Release();
}

static void TestBrightness(void) {
    LogF("=== B) Brightness IOCTL test ===");
    HANDLE h = CreateFileW(L"\\\\.\\DISPLAY1", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    LogF("CreateFile DISPLAY1 h=%p err=%u", (void *)h, GetLastError());
    if (h == INVALID_HANDLE_VALUE) return;
    unsigned char q[3] = { 1, 0, 0 }; DWORD ret = 0;
    BOOL okq = DeviceIoControl(h, IOCTL_VIDEO_QUERY_DISPLAY_BRIGHTNESS, q, 3, q, 3, &ret, NULL);
    LogF("QueryBrightness ok=%u err=%u AC=%u DC=%u retBytes=%u", (unsigned)okq, GetLastError(), (unsigned)q[1], (unsigned)q[2], (unsigned)ret);
    const unsigned char levels[3] = { 90, 40, 75 };
    for (int i = 0; i < 3; i++) {
        unsigned char b[3] = { 3, levels[i], levels[i] };
        DWORD r2 = 0;
        BOOL ok = DeviceIoControl(h, IOCTL_VIDEO_SET_DISPLAY_BRIGHTNESS, b, 3, NULL, 0, &r2, NULL);
        unsigned char q2[3] = { 3, 0, 0 }; DWORD r3 = 0;
        DeviceIoControl(h, IOCTL_VIDEO_QUERY_DISPLAY_BRIGHTNESS, q2, 3, q2, 3, &r3, NULL);
        LogF("SetBrightness level=%u ok=%u err=%u | query ok=%u AC=%u DC=%u", (unsigned)levels[i], (unsigned)ok, GetLastError(), (unsigned)1, (unsigned)q2[1], (unsigned)q2[2]);
        Sleep(2000);
    }
    CloseHandle(h);
}

static void TestRefreshRates(void) {
    LogF("=== C) Refresh rate switch test ===");
    DEVMODEW dm; memset(&dm, 0, sizeof(dm)); dm.dmSize = sizeof(dm);
    for (unsigned i = 0; EnumDisplaySettingsW(NULL, i, &dm); i++) {
        if (dm.dmPelsWidth == 3000 && dm.dmPelsHeight == 2120) {
            LogF("mode idx=%u %ux%u freq=%u", i, (unsigned)dm.dmPelsWidth, (unsigned)dm.dmPelsHeight, (unsigned)dm.dmDisplayFrequency);
        }
    }
    const unsigned targetHz[5] = { 60, 90, 120, 144, 30 };
    for (int k = 0; k < 5; k++) {
        int best = -1; DWORD freq = 0;
        memset(&dm, 0, sizeof(dm)); dm.dmSize = sizeof(dm);
        for (unsigned i = 0; EnumDisplaySettingsW(NULL, i, &dm); i++) {
            if (dm.dmPelsWidth == 3000 && dm.dmPelsHeight == 2120 && dm.dmDisplayFrequency == targetHz[k]) {
                best = 1; freq = dm.dmDisplayFrequency; break;
            }
            memset(&dm, 0, sizeof(dm)); dm.dmSize = sizeof(dm);
        }
        if (!best) { LogF("target %u Hz mode not found in EnumDisplaySettings", targetHz[k]); continue; }
        LONG rc = ChangeDisplaySettingsExW(NULL, &dm, NULL, 0, NULL);
        Sleep(3000);
        DEVMODEW cur; memset(&cur, 0, sizeof(cur)); cur.dmSize = sizeof(cur);
        EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &cur);
        LogF("set %u Hz -> ChangeDisplaySettingsEx rc=%d, current now %ux%u freq=%u",
             targetHz[k], (int)rc, (unsigned)cur.dmPelsWidth, (unsigned)cur.dmPelsHeight, (unsigned)cur.dmDisplayFrequency);
    }
    // restore 120 Hz
    memset(&dm, 0, sizeof(dm)); dm.dmSize = sizeof(dm);
    for (unsigned i = 0; EnumDisplaySettingsW(NULL, i, &dm); i++) {
        if (dm.dmPelsWidth == 3000 && dm.dmPelsHeight == 2120 && dm.dmDisplayFrequency == 120) { ChangeDisplaySettingsExW(NULL, &dm, NULL, 0, NULL); break; }
        memset(&dm, 0, sizeof(dm)); dm.dmSize = sizeof(dm);
    }
    Sleep(3000);
    DEVMODEW cur; memset(&cur, 0, sizeof(cur)); cur.dmSize = sizeof(cur);
    EnumDisplaySettingsW(NULL, ENUM_CURRENT_SETTINGS, &cur);
    LogF("restore 120 -> current freq=%u", (unsigned)cur.dmDisplayFrequency);
}

extern "C" void entry_point(void) {
    g_file = CreateFileA("C:\\Users\\Public\\api_probe.log", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    LogF("API probe start");
    TestRefreshRates();
    LogF("API probe done");
    ExitProcess(0);
}
