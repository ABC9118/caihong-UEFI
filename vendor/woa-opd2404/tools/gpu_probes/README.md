# OPD2404 WoA GPU 自研验证小程序（源码）

这些是最小、零 CRT 依赖的 ARM64 测试程序，用来把「驱动本身能力」和「单个软件的特定用法」区分开。它们都是本项目自研代码（可自由使用，MIT/公共领域均可）。

| 文件 | 用途 |
|---|---|
| `present_test.cpp` | D3D11 窗口交换链呈现：支持 `--effect flip/blt`、`--seq`（FLIP_SEQUENTIAL）、`--format rgba8/r10`、`--scale-none`、`--borderless`、`--w/--h`、`--color RRGGBB` 参数；周期性回读 backbuffer 打印 BGRA 像素，便于判断「渲染结果」和「上屏结果」是否一致 |
| `draw_probe.cpp` | D3D11 标准顶点缓冲四边形 `Draw()`：离屏 RT 与 swapchain backbuffer 回读对比（注意：纯 `SV_VertexID` 无顶点缓冲的画法在该 UMD 下不出像素） |
| `vk_probe.cpp` | 极简 Vulkan 呈现（动态加载 `vulkan-1.dll`）：建 `VkSwapchainKHR`（FIFO）+ `vkCmdClearColorImage` 循环 present，打印每一步 `VkResult`。需要 Vulkan-Headers 头文件（KhronosGroup/Vulkan-Headers） |
| `gl_probe.cpp` | 极简 OpenGL WGL：系统 `opengl32.dll` → 驱动注册的 `adreno740_ogl.dll` ICD，`glClear` + `SwapBuffers`（`SwapBuffers` 从 `gdi32.dll` 获取） |
| `refresh_probe.cpp` | 面板刷新率切换：枚举 `3000×2120` 的 `dmDisplayFrequency` 档位并用 `ChangeDisplaySettingsExW` 切换、回读当前模式、最后恢复 120 Hz |

## 编译要点（重要的踩坑）

在 Linux/VM 上用 `clang` + `lld-link` 交叉编译 ARM64（WDK 26100 头文件与 `um/arm64/*.lib`）：

- 子系统版本必须写 **`6.02`**：**`/SUBSYSTEM:CONSOLE,10.00` 生成的 ARM64 exe 在本机直接报 `0xC000007B`（`STATUS_INVALID_IMAGE_FORMAT`）启动失败**，改为 `6.02` 即可正常运行。
- 自研 GUI 测试建议 **`/SUBSYSTEM:WINDOWS,6.02`**（不产生控制台窗口遮挡被测窗口）；命令行测试用 `/SUBSYSTEM:CONSOLE,6.02`。
- 零 CRT 入口链接参数：`/NOLOGO /NODEFAULTLIB /ENTRY:entry_point /MACHINE:ARM64`，链接 `kernel32.Lib` 等 WDK 导入库；D3D/DXGI 可静态链 `.lib` 也可 `LoadLibrary` 动态获取。
- 编译命令模板（`$C=/path/to/wdk`）：

```bash
clang-21 --target=aarch64-pc-windows-msvc -O2 -ffreestanding -fno-builtin \
  -fms-extensions -fms-compatibility \
  -ivfsoverlay "$C/../vfs.json" \
  -isystem "$C/Include/10.0.26100.0/shared" \
  -isystem "$C/Include/10.0.26100.0/um" -isystem "$C/Include/10.0.26100.0/ucrt" \
  -c present_test.cpp -o pt.obj
lld-link-21 /NOLOGO /NODEFAULTLIB /ENTRY:entry_point /SUBSYSTEM:CONSOLE,6.02 /MACHINE:ARM64 \
  /OUT:PresentTest.exe pt.obj \
  "$C/um/arm64/d3d11.lib" "$C/um/arm64/dxgi.lib" "$C/um/arm64/kernel32.Lib" "$C/um/arm64/User32.Lib"
```
