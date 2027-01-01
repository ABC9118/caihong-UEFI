// CRT-free native ARM64 minimal Vulkan present probe (loads vulkan-1.dll dynamically).
// Creates a Win32 window + VkSurfaceKHR + VkSwapchainKHR and presents solid-color frames via
// vkCmdClearColorImage, logging every step's VkResult so we can tell where Vulkan breaks on
// OPD2404 (device lost at first present vs fine for simple apps).
#include <windows.h>
#include <stdint.h>
#include <stdarg.h>
#define VK_NO_PROTOTYPES
#define VK_USE_PLATFORM_WIN32_KHR
#include <vulkan/vulkan.h>

static HANDLE g_file = INVALID_HANDLE_VALUE;
static char g_tag[64] = "vk";
static int g_width = 800, g_height = 600;
static uint32_t g_rr = 0xFF, g_gg = 0x00, g_bb = 0x00;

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
size_t strlen(const char *s) { size_t n = 0; while (s && s[n]) n++; return n; }
}
static int str_len(const char *s) { int n = 0; while (s && s[n]) n++; return n; }
static int str_eq(const char *a, const char *b) { if (!a || !b) return 0; while (*a && *b) { if (*a != *b) return 0; a++; b++; } return *a == 0 && *b == 0; }
static int parse_uint(const char *s, unsigned *out) {
    if (!s || !*s) return 0; unsigned v = 0; int any = 0;
    while (*s >= '0' && *s <= '9') { v = v * 10u + (unsigned)(*s - '0'); any = 1; s++; }
    if (!any) return 0; *out = v; return 1;
}
static char *append_str(char *p, const char *s) { while (s && *s) *p++ = *s++; return p; }
static char *append_u64_dec(char *p, uint64_t v) {
    char tmp[24]; int n = 0; do { tmp[n++] = (char)('0' + (v % 10)); v /= 10; } while (v);
    while (n > 0) *p++ = tmp[--n]; return p;
}
static char *append_hex(char *p, uint64_t v) {
    char tmp[20]; int n = 0;
    *p++ = '0'; *p++ = 'x';
    if (!v) { *p++ = '0'; return p; }
    while (v) { unsigned nib = (unsigned)(v & 0xf); tmp[n++] = (char)((nib < 10) ? ('0' + nib) : ('a' + nib - 10)); v >>= 4; }
    while (n) *p++ = tmp[--n];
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
    char buf[1024]; char *p = buf; const char *f = fmt;
    va_list ap; va_start(ap, fmt);
    while (*f && (p - buf) < (int)sizeof(buf) - 64) {
        if (*f != '%') { *p++ = *f++; continue; }
        f++;
        if (*f == '%') { *p++ = *f++; continue; }
        int is_ll = 0;
        if (f[0] == 'l' && f[1] == 'l') { is_ll = 1; f += 2; } else if (f[0] == 'l') { f += 1; }
        if (*f == 's') { const char *s = va_arg(ap, const char *); p = append_str(p, s ? s : "(null)"); f++; }
        else if (*f == 'u') { uint64_t v = is_ll ? va_arg(ap, uint64_t) : (uint64_t)va_arg(ap, unsigned); p = append_u64_dec(p, v); f++; }
        else if (*f == 'd') { int v = va_arg(ap, int); if (v < 0) { *p++ = '-'; v = -v; } p = append_u64_dec(p, (uint64_t)v); f++; }
        else if (*f == 'x' || *f == 'p') { uint64_t v = (*f == 'p') ? (uint64_t)(uintptr_t)va_arg(ap, void *) : (uint64_t)va_arg(ap, unsigned); p = append_hex(p, v); f++; }
        else { *p++ = '%'; if (*f) *p++ = *f++; }
    }
    va_end(ap);
    *p = 0;
    LogRaw(buf);
}

static double NowMs(void) {
    LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}

extern "C" void entry_point(void) {
    const char *logPath = "C:\\Users\\Public\\vk_test.log";
    int seconds = 30;
    LPWSTR cmd = GetCommandLineW();
    if (cmd) {
        static char cl[1024];
        int n = WideCharToMultiByte(CP_UTF8, 0, cmd, -1, cl, sizeof(cl), NULL, NULL);
        if (n > 0) {
            char *argv[32]; int argc = 0; char *s = cl;
            while (*s && argc < 32) {
                while (*s == ' ' || *s == '\t') s++;
                if (!*s) break;
                argv[argc++] = s;
                while (*s && *s != ' ' && *s != '\t') s++;
                if (*s) { *s = 0; s++; }
            }
            for (int i = 1; i + 1 < argc; i++) {
                if (str_eq(argv[i], "--log")) logPath = argv[i + 1];
                else if (str_eq(argv[i], "--seconds")) { unsigned v; if (parse_uint(argv[i + 1], &v)) seconds = (int)v; }
                else if (str_eq(argv[i], "--w")) { unsigned v; if (parse_uint(argv[i + 1], &v)) g_width = (int)v; }
                else if (str_eq(argv[i], "--h")) { unsigned v; if (parse_uint(argv[i + 1], &v)) g_height = (int)v; }
                else if (str_eq(argv[i], "--tag")) {
                    int k = 0; const char *t = argv[i + 1]; while (t[k] && k < 63) { g_tag[k] = t[k]; k++; } g_tag[k] = 0;
                } else if (str_eq(argv[i], "--color")) {
                    unsigned v = 0; const char *h = argv[i + 1];
                    while (*h) { char c = *h; unsigned d = 0; if (c >= '0' && c <= '9') d = (unsigned)(c - '0'); else if (c >= 'a' && c <= 'f') d = (unsigned)(c - 'a' + 10); else if (c >= 'A' && c <= 'F') d = (unsigned)(c - 'A' + 10); v = v * 16u + d; h++; }
                    g_rr = (v >> 16) & 0xFF; g_gg = (v >> 8) & 0xFF; g_bb = v & 0xFF;
                }
            }
        }
    }
    g_file = CreateFileA(logPath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    LogF("[%s] VkProbe start %ux%u color=%02x%02x%02x sec=%d", g_tag, g_width, g_height, g_rr, g_gg, g_bb, seconds);

    HINSTANCE hInst = GetModuleHandleA(NULL);
    WNDCLASSEXA wc; memset(&wc, 0, sizeof(wc)); wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = DefWindowProcA; wc.hInstance = hInst; wc.lpszClassName = "VkProbeWnd";
    wc.hCursor = LoadCursorA(NULL, (LPCSTR)IDC_ARROW);
    RegisterClassExA(&wc);
    DWORD style = WS_OVERLAPPEDWINDOW | WS_VISIBLE;
    RECT r; r.left = 0; r.top = 0; r.right = g_width; r.bottom = g_height;
    AdjustWindowRectEx(&r, style, FALSE, 0);
    HWND hwnd = CreateWindowExA(0, "VkProbeWnd", "VkProbe", style, 140, 140, r.right - r.left, r.bottom - r.top, NULL, NULL, hInst, NULL);
    LogF("[%s] hwnd=%p", g_tag, (void *)hwnd);
    ShowWindow(hwnd, SW_SHOW); UpdateWindow(hwnd);

    HMODULE hv = LoadLibraryA("vulkan-1.dll");
    LogF("[%s] LoadLibrary vulkan-1.dll = %p", g_tag, (void *)hv);
    if (!hv) ExitProcess(2);
    PFN_vkGetInstanceProcAddr pfnGIPA = (PFN_vkGetInstanceProcAddr)GetProcAddress(hv, "vkGetInstanceProcAddr");
    if (!pfnGIPA) { LogF("[%s] no vkGetInstanceProcAddr", g_tag); ExitProcess(3); }

    PFN_vkCreateInstance vkCreateInstance = (PFN_vkCreateInstance)pfnGIPA(NULL, "vkCreateInstance");
    VkApplicationInfo appInfo; memset(&appInfo, 0, sizeof(appInfo));
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "VkProbe";
    appInfo.apiVersion = VK_API_VERSION_1_1;
    const char *instExts[] = { VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_WIN32_SURFACE_EXTENSION_NAME };
    VkInstanceCreateInfo ici; memset(&ici, 0, sizeof(ici));
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &appInfo; ici.enabledExtensionCount = 2; ici.ppEnabledExtensionNames = instExts;
    VkInstance instance = VK_NULL_HANDLE;
    VkResult res = vkCreateInstance(&ici, NULL, &instance);
    LogF("[%s] vkCreateInstance res=%d inst=%p", g_tag, (int)res, (void *)(uintptr_t)instance);
    if (res != VK_SUCCESS) ExitProcess(4);

    #define GETI(name) PFN_##name name = (PFN_##name)pfnGIPA(instance, #name)
    GETI(vkEnumeratePhysicalDevices); GETI(vkGetPhysicalDeviceProperties); GETI(vkGetPhysicalDeviceQueueFamilyProperties);
    GETI(vkGetPhysicalDeviceSurfaceSupportKHR); GETI(vkGetPhysicalDeviceSurfaceFormatsKHR); GETI(vkGetPhysicalDeviceSurfaceCapabilitiesKHR);
    GETI(vkCreateDevice); GETI(vkCreateWin32SurfaceKHR);
    if (!vkEnumeratePhysicalDevices || !vkCreateDevice || !vkCreateWin32SurfaceKHR) { LogF("[%s] missing inst fns", g_tag); ExitProcess(5); }

    VkWin32SurfaceCreateInfoKHR sci; memset(&sci, 0, sizeof(sci));
    sci.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
    sci.hinstance = hInst; sci.hwnd = hwnd;
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    res = vkCreateWin32SurfaceKHR(instance, &sci, NULL, &surface);
    LogF("[%s] vkCreateWin32SurfaceKHR res=%d", g_tag, (int)res);
    if (res != VK_SUCCESS) ExitProcess(6);

    uint32_t pdCount = 0;
    vkEnumeratePhysicalDevices(instance, &pdCount, NULL);
    LogF("[%s] phys dev count=%u", g_tag, pdCount);
    if (!pdCount) ExitProcess(7);
    VkPhysicalDevice pds[8];
    { uint32_t want = pdCount > 8 ? 8 : pdCount; vkEnumeratePhysicalDevices(instance, &want, pds); pdCount = want; }
    VkPhysicalDevice phys = VK_NULL_HANDLE; uint32_t qf = 0; int haveQf = 0;
    for (uint32_t i = 0; i < pdCount && i < 8; i++) {
        VkPhysicalDeviceProperties pp; memset(&pp, 0, sizeof(pp));
        vkGetPhysicalDeviceProperties(pds[i], &pp);
        LogF("[%s] pd[%u] '%s' type=%u vendor=0x%x device=0x%x api=0x%x", g_tag, i, pp.deviceName, (unsigned)pp.deviceType, pp.vendorID, pp.deviceID, pp.apiVersion);
        uint32_t qcnt = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(pds[i], &qcnt, NULL);
        VkQueueFamilyProperties qfp[32];
        if (qcnt > 32) qcnt = 32;
        vkGetPhysicalDeviceQueueFamilyProperties(pds[i], &qcnt, qfp);
        for (uint32_t q = 0; q < qcnt; q++) {
            if (qfp[q].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                VkBool32 support = 0;
                vkGetPhysicalDeviceSurfaceSupportKHR(pds[i], q, surface, &support);
                LogF("[%s] pd[%u] qf=%u graphics flags=0x%x present=%u", g_tag, i, q, qfp[q].queueFlags, support);
                if (support && !haveQf) { phys = pds[i]; qf = q; haveQf = 1; }
            }
        }
    }
    if (!phys) { LogF("[%s] no present-capable graphics queue", g_tag); ExitProcess(8); }

    VkSurfaceCapabilitiesKHR caps; memset(&caps, 0, sizeof(caps));
    vkGetPhysicalDeviceSurfaceCapabilitiesKHR(phys, surface, &caps);
    LogF("[%s] surface caps minImg=%u maxImg=%u extent=%ux%u curExt=%ux%u transforms=0x%x",
         g_tag, caps.minImageCount, caps.maxImageCount, caps.minImageExtent.width, caps.minImageExtent.height, caps.currentExtent.width, caps.currentExtent.height, (unsigned)caps.supportedTransforms);

    uint32_t fmtCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(phys, surface, &fmtCount, NULL);
    VkSurfaceFormatKHR fmts[32]; if (fmtCount > 32) fmtCount = 32;
    if (fmtCount) vkGetPhysicalDeviceSurfaceFormatsKHR(phys, surface, &fmtCount, fmts);
    VkFormat fmt = VK_FORMAT_B8G8R8A8_UNORM; VkColorSpaceKHR cs = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    for (uint32_t f = 0; f < fmtCount && f < 8; f++) LogF("[%s] fmt[%u] = %d cs=%d", g_tag, f, (int)fmts[f].format, (int)fmts[f].colorSpace);
    for (uint32_t f = 0; f < fmtCount; f++) if (fmts[f].format == VK_FORMAT_B8G8R8A8_UNORM) { fmt = fmts[f].format; cs = fmts[f].colorSpace; }

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci; memset(&qci, 0, sizeof(qci));
    qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO; qci.queueFamilyIndex = qf; qci.queueCount = 1; qci.pQueuePriorities = &prio;
    const char *devExts[] = { VK_KHR_SWAPCHAIN_EXTENSION_NAME };
    VkDeviceCreateInfo dci; memset(&dci, 0, sizeof(dci));
    dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO; dci.queueCreateInfoCount = 1; dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = 1; dci.ppEnabledExtensionNames = devExts;
    VkDevice dev = VK_NULL_HANDLE;
    res = vkCreateDevice(phys, &dci, NULL, &dev);
    LogF("[%s] vkCreateDevice res=%d dev=%p", g_tag, (int)res, (void *)(uintptr_t)dev);
    if (res != VK_SUCCESS) ExitProcess(9);

    PFN_vkGetDeviceProcAddr pfnGDPA = (PFN_vkGetDeviceProcAddr)pfnGIPA(instance, "vkGetDeviceProcAddr");
    LogF("[%s] vkGetDeviceProcAddr=%p", g_tag, (void *)(uintptr_t)pfnGDPA);
    if (!pfnGDPA) ExitProcess(11);
    #define GETD(name) PFN_##name name = (PFN_##name)pfnGDPA(dev, #name)
    GETD(vkGetDeviceProcAddr); GETD(vkGetDeviceQueue); GETD(vkCreateSwapchainKHR); GETD(vkGetSwapchainImagesKHR);
    GETD(vkCreateImageView); GETD(vkCreateCommandPool); GETD(vkAllocateCommandBuffers); GETD(vkBeginCommandBuffer);
    GETD(vkEndCommandBuffer); GETD(vkResetCommandBuffer); GETD(vkCmdPipelineBarrier); GETD(vkCmdClearColorImage);
    GETD(vkQueueSubmit); GETD(vkAcquireNextImageKHR); GETD(vkQueuePresentKHR); GETD(vkDeviceWaitIdle); GETD(vkQueueWaitIdle);
    GETD(vkCreateSemaphore);

    VkQueue queue = VK_NULL_HANDLE; vkGetDeviceQueue(dev, qf, 0, &queue);
    uint32_t minImg = caps.minImageCount + 1;
    if (caps.maxImageCount > 0 && minImg > caps.maxImageCount) minImg = caps.maxImageCount;
    VkSwapchainCreateInfoKHR swci; memset(&swci, 0, sizeof(swci));
    swci.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR; swci.surface = surface;
    swci.minImageCount = minImg; swci.imageFormat = fmt; swci.imageColorSpace = cs;
    swci.imageExtent.width = (uint32_t)g_width; swci.imageExtent.height = (uint32_t)g_height;
    swci.imageArrayLayers = 1; swci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    swci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE; swci.preTransform = caps.currentTransform;
    swci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR; swci.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    swci.clipped = VK_TRUE;
    VkSwapchainKHR sc = VK_NULL_HANDLE;
    res = vkCreateSwapchainKHR(dev, &swci, NULL, &sc);
    LogF("[%s] vkCreateSwapchainKHR res=%d count=%u fmt=%d present=FIFO", g_tag, (int)res, minImg, (int)fmt);
    if (res != VK_SUCCESS) ExitProcess(10);

    uint32_t imgCount = 0; vkGetSwapchainImagesKHR(dev, sc, &imgCount, NULL);
    if (imgCount > 8) imgCount = 8;
    VkImage imgs[8]; vkGetSwapchainImagesKHR(dev, sc, &imgCount, imgs);
    LogF("[%s] swapchain images=%u", g_tag, imgCount);

    VkCommandPool cmdPool = VK_NULL_HANDLE;
    VkCommandPoolCreateInfo cpci; memset(&cpci, 0, sizeof(cpci));
    cpci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO; cpci.queueFamilyIndex = qf; cpci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    vkCreateCommandPool(dev, &cpci, NULL, &cmdPool);
    VkCommandBuffer cb = VK_NULL_HANDLE;
    VkCommandBufferAllocateInfo cbai; memset(&cbai, 0, sizeof(cbai));
    cbai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO; cbai.commandPool = cmdPool; cbai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY; cbai.commandBufferCount = 1;
    vkAllocateCommandBuffers(dev, &cbai, &cb);

    VkSemaphoreCreateInfo semi; memset(&semi, 0, sizeof(semi)); semi.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    VkSemaphore semAcq = VK_NULL_HANDLE, semRen = VK_NULL_HANDLE;
    vkCreateSemaphore(dev, &semi, NULL, &semAcq); vkCreateSemaphore(dev, &semi, NULL, &semRen);
    LogF("[%s] cb=%p semAcq=%p semRen=%p", g_tag, (void *)(uintptr_t)cb, (void *)(uintptr_t)semAcq, (void *)(uintptr_t)semRen);

    VkClearColorValue clear; clear.float32[0] = (float)g_rr / 255.0f; clear.float32[1] = (float)g_gg / 255.0f; clear.float32[2] = (float)g_bb / 255.0f; clear.float32[3] = 1.0f;
    VkImageSubresourceRange range; memset(&range, 0, sizeof(range)); range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT; range.levelCount = 1; range.layerCount = 1;

    double t0 = NowMs(); unsigned frames = 0, okFrames = 0; uint32_t lastAcq = 0, lastPres = 0;
    double nextLog = 2000.0;
    while ((NowMs() - t0) < (double)seconds * 1000.0) {
        MSG msg; while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) { TranslateMessage(&msg); DispatchMessageA(&msg); }
        uint32_t idx = 0;
        VkResult ra = vkAcquireNextImageKHR(dev, sc, 100000000ULL, semAcq, VK_NULL_HANDLE, &idx);
        lastAcq = (uint32_t)ra;
        if (ra == VK_ERROR_DEVICE_LOST) { LogF("[%s] ACQUIRE DEVICE LOST at frame=%u", g_tag, frames); break; }
        if (ra != VK_SUCCESS && ra != VK_SUBOPTIMAL_KHR) { LogF("[%s] acquire err res=%d frames=%u", g_tag, (int)ra, frames); Sleep(100); frames++; continue; }

        vkResetCommandBuffer(cb, 0);
        VkCommandBufferBeginInfo bi; memset(&bi, 0, sizeof(bi)); bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        vkBeginCommandBuffer(cb, &bi);
        VkImageMemoryBarrier b1; memset(&b1, 0, sizeof(b1));
        b1.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER; b1.srcAccessMask = 0; b1.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b1.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; b1.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; b1.image = imgs[idx]; b1.subresourceRange = range;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &b1);
        vkCmdClearColorImage(cb, imgs[idx], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear, 1, &range);
        VkImageMemoryBarrier b2; memset(&b2, 0, sizeof(b2));
        b2.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER; b2.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; b2.dstAccessMask = 0;
        b2.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL; b2.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR; b2.image = imgs[idx]; b2.subresourceRange = range;
        vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, NULL, 0, NULL, 1, &b2);
        vkEndCommandBuffer(cb);

        VkSubmitInfo si; memset(&si, 0, sizeof(si)); si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        VkSemaphore waitSem = semAcq; VkPipelineStageFlags wstage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        VkSemaphore sigSem = semRen;
        si.waitSemaphoreCount = 1; si.pWaitSemaphores = &waitSem; si.pWaitDstStageMask = &wstage;
        si.commandBufferCount = 1; si.pCommandBuffers = &cb; si.signalSemaphoreCount = 1; si.pSignalSemaphores = &sigSem;
        VkResult rs = vkQueueSubmit(queue, 1, &si, VK_NULL_HANDLE);
        if (rs == VK_ERROR_DEVICE_LOST) { LogF("[%s] SUBMIT DEVICE LOST at frame=%u", g_tag, frames); break; }

        VkSwapchainKHR scList = sc;
        VkPresentInfoKHR pi; memset(&pi, 0, sizeof(pi)); pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        pi.waitSemaphoreCount = 1; pi.pWaitSemaphores = &semRen; pi.swapchainCount = 1; pi.pSwapchains = &scList; pi.pImageIndices = &idx;
        VkResult rp = vkQueuePresentKHR(queue, &pi);
        lastPres = (uint32_t)rp;
        frames++;
        if (rp == VK_SUCCESS) okFrames++;
        if (rp == VK_ERROR_DEVICE_LOST) { LogF("[%s] PRESENT DEVICE LOST at frame=%u (submit res=%d)", g_tag, frames, (int)rs); break; }
        double el = NowMs() - t0;
        if (el >= nextLog) {
            LogF("[%s] t=%dms frames=%u ok=%u lastAcq=%d lastPres=%d", g_tag, (int)el, frames, okFrames, (int)(int32_t)lastAcq, (int)(int32_t)lastPres);
            nextLog += 2000.0;
        }
    }
    LogF("[%s] done frames=%u ok=%u lastAcq=%d lastPres=%d", g_tag, frames, okFrames, (int)(int32_t)lastAcq, (int)(int32_t)lastPres);
    ExitProcess(0);
}
