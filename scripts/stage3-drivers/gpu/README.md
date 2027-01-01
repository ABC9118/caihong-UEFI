# stage3-drivers/gpu — Adreno750 PE 实时测试包（OPD2404）

GPU 驱动来源：`deinthoedoka/TB710FU-WOA` `drivers/tb710gpu`（锚点
`8fa14c359f61d23d89373e99fcbf7c0a1309e008`）+ ycccx 的 11 个 OPD2404 补丁
（`vendor/woa-opd2404/patches/gpu/` 0001–0011（0011 = DFPS 刷新率切换修复），
已在锚点上 `git am` 零冲突）。

## 产物与部署

1. CI workflow `build-woa-drivers`（gpu-driver job）产出 `gpu-opd2404`：
   `Adreno750.sys` + `Adreno750.inf`（KMD-only PE 变体，源自
   `Adreno750-pe.inf`，去掉全部 UMD 载荷）+ `Adreno750.cat` + 测试证书 `.cer`。
2. 整包拷到 ESP：`%ESP%\caihong\gpu-live\`（证书/inf/sys/cat 平铺在包根）。
3. PE 内手动运行（或按 touch/usbphy 同款 stub 接 winpeshl）：

```
powershell -NoProfile -ExecutionPolicy Bypass -File S:\caihong\gpu-live\pe-gpu-live.ps1
```

测 GPU 前建议加 `-DisableUsbphy`：把 `..\usbphy-live\pe-usbphy-live.ps1` 改名为
`.disabled`，防止下次 PE 启动 dispatcher 又把 usbphy 装回来抢节点。

## 节点冲突（重要）

`Adreno750` 绑定 `ACPI\QCOM0750`——正是 `caihongusbphy`/`caihongprobe` 借用的
SSDT_gpu 节点。harness 会先 purge 这两个包再装 GPU；USB 线测试暂停期间跑本
harness 是安全顺序。恢复 USB 线：重装 usbphy 包 + 把 `.disabled` 改回原名。

## 判据（PE 内能证明什么）

WinPE 没有 dxgmms2/D3D 栈，WDDM KMD 在 PE 里的证据上限是：

- `pnputil /add-driver` exit=0，`ACPI\QCOM0750` 节点绑定无 ProblemCode；
- `sc query Adreno750` = RUNNING；
- 驱动日志出现：`log.c` 硬写 `\??\C:\Users\Public\adreno750.log`，PE 无 C:，
  harness 会 best-effort `subst C:` 到 ramdisk 目录让日志落地
  （`driver-log.txt`）；
- 无 bugcheck（跑完 harness 系统还在 = T0' 级通过）。

面板初始化/扫描输出/GravityMark 这类完整验证需要完整 Windows 会话
（ycccx 实证：D3D11 3150 / Vulkan 3929），不在本 PE 包范围内。

## 证据回收

`run.txt`（全程日志）、`setupapi-pre-install.log` / `setupapi-after-install.log` /
`setupapi.dev.log`、`driver-log.txt`（若驱动日志落地）。全部落在 ESP 包目录。

## 回滚

`pnputil /delete-driver oemNN.inf /uninstall`（NN 见 run.txt 的 enum-drivers 段）；
需要恢复 USB 线时按上节反向操作。ESP 上只增不改系统文件。

## 完整 Windows 重测（阶段 5）

PE 包只证明 KMD 装得上；出图、刷新率、基准要在完整 Windows 里做：

1. 驱动：完整 Windows 需要 **UMD + 固件**（`adreno740_d3d11umd.dll`、`vulkan_freedreno.dll`、
   `adreno740_ogl.dll`、`freedreno_icd.{aarch64,x86}.json`、`gmu_gen70900.bin` /
   `gen70900_zap.mbn` / `gen70900_sqe.fw`）——本分支 CI 的 `gpu-opd2404` 是 KMD-only；
   第三方二进制不在仓库，主机参考包在
   `参考资料/厂商参考-联想小新/woa初版驱动/woa-drivers/tb710gpu/pkg/`。
2. 探针：CI `build-woa-probes` 的 `gpu-probes-arm64`（`DrawProbe.exe`、`VkProbe.exe`、
   `GlProbe.exe`、`PresentTest.exe`、`RefreshProbe.exe`）拷到任意目录，
   `powershell -NoProfile -ExecutionPolicy Bypass -File .\run-probes.ps1 [-IncludeRefresh]`。
   `-IncludeRefresh` 会跑 `RefreshProbe`（切 7 档刷新率并恢复 120 Hz，需盯屏幕）。
   结果在 `probe-results\summary.txt` 与各 `*.log`。
3. 判据见 `docs/woa-driver-test-sequence.md` §5：D3D11 呈现/绘制、Vulkan swapchain、
   OpenGL WGL、7 档刷新率回读、GravityMark（D3D11 3150 / Vulkan 3929）。
