# R1 评估：Mu BDS 启动选项枚举与条目注册机制（主机侧源评估）

> 菜单线 R1（蓝图 §4）：定 Android/Linux 条目 = 新建 Boot#### 还是扩展 BmEnumerate；G4 PCD 对齐定案。
> 2026-12-24 完成。全部结论钉死在构建链实际使用的上游 commit 上，源件归档于 caihong-info `evidence/84-bds-r1-sources-20261224/`。

## 0. Pin 与方法

- Mu-Silicium：`Project-Silicium/Mu-Silicium@3aa95a72d469234755e2bcf2841ec6c0e83863e9`（`.github/workflows/build-uefi.yml` L54、`uefi/scripts/build.sh` L26 同 pin）。
- Mu_Basecore 子模块：`microsoft/mu_basecore@cfb93724a06ff86ff5ba971413368a7809ee42a5`（Mu-Silicium 树根 submodule pin；与 `uefi/caihongPkg/caihong.dsc` 注释「Mu_Basecore pin（cfb93724）」一致）。
- 方法：`gh api repos/<repo>/contents/<path>?ref=<pin>` 取源（BmBoot.c 等），本地逐函数读。gh contents API 的 query 必须并入单个 URL 参数（PS 5.1 下 `--jq`/多参拆分踩坑已绕过）。
- 我方 FD 的库绑定实况（`SiliciumPkg.dsc.inc`，include 链 LanaiPkg→QcomPkg→SiliciumPkg 最后生效）：
  `PlatformBootManagerLib|SiliciumPkg/Library/BootManagerLib/BootManagerLib.inf`、`DeviceBootManagerLib|SiliciumNullPkg/.../PlatformBootManagerLibNull.inf`（NULL）、`PlatformBootOptionsLib|NULL`、`MsBootOptionsLib|SiliciumPkg/Library/MsBootOptionsLib`、`MsBootPolicyLib|SiliciumPkg/Library/MsBootPolicyLib`、`UefiBootManagerLib|MdeModulePkg 标准`。组件链含 `BdsDxe.inf`、`PcBdsPkg/MsBootPolicy/MsBootPolicy.inf`、`BootManagerMenuApp.inf`（L470-507）。

## 1. BmEnumerateBootOptions = 整设备句柄扫描（mu_basecore BmBoot.c L4655-5083）

三轮扫描，**不扫 ESP 文件路径**：
1. **BlockIo 句柄**（可移动优先序，Removable 0/1 两轮）：跳过 LogicalPartition；跳过介质缺席的可移动设备；`BmGetBootDescription(handle)==NULL` 则跳过（即该介质须呈现可启动描述）；选项 DevicePath = **整设备短路径**（`DevicePathFromHandle`，无文件节点）。
2. **非 BlockIo 的 SimpleFileSystem 句柄**（RAM 盘等）：同上。
3. **LoadFile 协议句柄**：跳过 BootManagerMenu 文件路径（`BmIsBootManagerMenuFilePath`，L3701：FvFile 节点 GUID==PcdBootManagerMenuFile）。

结论：**`\EFI\Android\*.efi`、UKI 文件永远不会经自动枚举成项**；自动项 = 整设备（介质级）选项。

## 2. EfiBootManagerRefreshAllBootOption 调和语义（BmBoot.c L5097-5307）

1. 自动枚举（BmEnumerateBootOptions）→ 全部标记 `OptionalData=mBmAutoCreateBootOptionGuid`（「BDS 自动创建」）。
2. 定位 `EDKII_PLATFORM_BOOT_MANAGER_PROTOCOL` → 若安装则调 `RefreshAllBootOptions(自动项, Nv项 → 更新集)`——**平台可整体改写选项集**（mu_basecore `MdeModulePkg/Include/Protocol/PlatformBootManager.h`）。
3. NvBootOptions = 现有 Boot#### 变量。
4. **删除**：Nv 中带 AutoCreate 标记且已不在自动集的项（L5237-5263）；**注释明示**（L5241-5245）：「Only check those added by BDS ... so that the boot options added by end-user or OS installer won't be deleted」——用户/OS 安装程序项受保护。
5. **新增**：自动集中不在 Nv 的项经 `EfiBootManagerAddLoadOptionVariable(&opt, (UINTN)-1)` 追加（L5273-5287，BootOrder 尾部）。

## 3. 平台扩展点现状：Silicium 未安装该协议

`SiliciumPkg/Library/BootManagerLib/BootManagerLib.inf` 的 [Protocols] 仅 gKeypadDeviceProtocolGuid/gEfiGraphicsOutputProtocolGuid/gEfiSimpleTextInputExProtocolGuid——**未安装 EDKII_PLATFORM_BOOT_MANAGER_PROTOCOL**。即今日我方 FD 内：无平台 RefreshAllBootOptions 钩子，选项集 = BeforeConsole 的 MsBootOptionsLib 注册 + 自动枚举 + Nv。

## 4. 现行注册先例：MsBootOptionsLibRegisterDefaultBootOptions（SiliciumPkg/Library/MsBootOptionsLib/MsBootOptionsLib.c）

BeforeConsole 调用（L48 BootManager.c→L240-262）：
- `RegisterFvBootOption(&gMsBootPolicyFileGuid, L"Internal Storage", -1, ACTIVE, OptionalData="SSD")` —— **Windows 条目 = FV 内 MsBootPolicy 应用 + 参数**（非 ESP 文件路径！）；
- 同法 `L"USB Storage"`（参数 "USB"）；
- `PcdUfpLoaderFile` → `L"FFU Mode"`（HIDDEN）；
- `GetPlatformBootOptions`（PlatformBootOptionsLib=NULL 绑定 → 无平台额外项）。

`RegisterFvBootOption`（L169-236）：`CreateFvBootOption`（FvFile 设备路径=已加载镜像设备句柄+FW_VOL_FILEPATH 节点；描述取 FV UI 段）→ `EfiBootManagerFindLoadOption` 去重（ACTIVE 翻转技巧）→ 新项 `EfiBootManagerAddLoadOptionVariable(-1)` 追加。

## 5. BDS 主流程挂点（mu_basecore BdsEntry.c）

`BdsEntry`（L701-1175）顺序：
- L720 `PlatformBootManagerBdsEntry()`（MU_CHANGE 00076；Silicium 实现=SetupSecureBoot+UpdateAcpiTables(AcpiTableUpdateLib=NULL→no-op)+DeviceBootManagerBdsEntry）
- L750 `BootTimeOut=PcdGet16(PcdPlatformBootTimeOut)`（链上=**3 秒**，SiliciumPkg.dsc.inc L89）
- L767-770 **lazy-ConIn（PcdConInConnectOnDemand=TRUE，链上 L102）隐式禁用 BDS 通用热键**
- L788-789 缓存 BootNext（防平台 API 写入被本次消费）
- L901-913 建 gConnectConInEvent（按需 ConIn）
- L927 `PlatformBootManagerBeforeConsole()` → 注册默认 Boot#### + 控制台变量（ConIn=KeypadDevicePath/ConOut+ErrOut=DisplayDevicePath，BootDevices.h）
- L948-952 连 ConOut/ErrOut；**ConIn 不连**（lazy）
- L972 `PlatformBootManagerAfterConsole()` → GOP 后置、启动 logo、**RegisterKeyCallback**（音量上）
- L1033 `EfiBootManagerGetBootManagerMenu`（菜单项取自 Nv 或 `BmRegisterBootManagerMenu` 新建：LoadFile 句柄或 PcdBootManagerMenuFile 指定的 FV 文件，PcdBootManagerMenuFile=0xDC5BC2EE-…，链 L90）
- L1058-1069 BootFwUi → 连 ConIn → 进菜单
- **L1095 `PlatformBootManagerPriorityBoot(&BootNext)`**（MU_CHANGE 00076「硬按键启动选择」=音量上钩子）
- L1119 BootNext 项启动 + ProcessBootCompletion
- L1143 `BootBootOptions`（L372-432：逐项 EfiBootManagerBoot；某项成功返回且菜单在 → L431-432 进菜单）
- **L1175 `PlatformBootManagerUnableToBoot()`**

## 6. 输入链与 live 「Connect ConIn failed」根因

- Silicium KeyCallback.c：`SetupKeypad`（L32-73）= 定位 KeypadDevicePath 上的 SimpleTextInEx；失败仅 `DEBUG` 报错并**优雅返回**（不崩溃）——注意：**同一字符串 「SetupKeypad: Failed to Locate STI Device Path」 也存在于 stock BDS 链**；12-22 SimpleInit 崩溃日志里的该行经 R0 二进制级闭环（ELR/FAR 在 SimpleInit 镜像内、调用点 `bl strlen`）归属 SimpleInit 无误，但该日志行本身在 stock 链也打印——live 环境无 STI/keypad 驱动装到 KeypadDevicePath 上，stock BDS 与 SimpleInit 都命中，stock 优雅降级、SimpleInit 崩溃（R0 结论的旁证强化）。
- BdsEntry.c L64-84：`BdsDxeOnConnectConInCallBack` → `PlatformBootManagerOnDemandConInConnect()` → `EfiBootManagerConnectConsoleVariable(ConIn)` 失败打印 `[Bds] Connect ConIn failed - %r`——**即 ESP 日志尾行**。根因：ConIn 变量指向 KeypadDevicePath（厂商 GUID 硬件节点 `D7F58A0E-BED2-4B5A-BB43-8AB2-3DD0E2B0`，BootDevices.h L31-51），开源构建无驱动在其上装 STIEx（stock 用专有 ButtonsDxe）。
- 键路径全貌：按键 → (需驱动信号 `gConnectConInEventGuid` 触发 on-demand ConIn 连接) → STIEx `RegisterKeyNotify(SCAN_UP)`（KeyCallback.c L75-95）→ `mEnterBootManager=TRUE` → PriorityBoot（L146-171）→ `MsBootOptionsLibGetBootManagerMenu` → `EfiBootManagerBoot`。
- 我方 CaiHongSpmiKeys 驱动的 R3 集成点：(i) 在匹配 KeypadDevicePath 的句柄装 STIEx（或 fork 的 BootManagerLib 改绑我方驱动实际路径）；(ii) 按键时信号 gConnectConInEventGuid。

## 7. UnableToBoot 现状与 R3 替换要求

Silicium BootManager.c L200-224：`DisplayBootGraphic(BG_NO_BOOT_OS)` + `Print "No Operating System Found!"` + `Stall(10s)` + **`ResetSystem(EfiResetShutdown)`** + CpuDeadLoop。**R3 必须 fork 替换**：无法启动时显示菜单/回落默认项，而非关机——否则菜单层无兜底（蓝图 R3「UnableToBoot 回落」）。

## 8. 变量持久性：PcdEmuVariableNvModeEnable=TRUE（链 L83）

Boot#### 运行期创建、**不跨重启持久**（emu-variable；PcdMaxVariableSize=0x2000）——这是 live「uefivarstore 空（无 Boot 变量）」的根因，stock 同树同设置。推论：
- R3 条目必须**每次开机在 BeforeConsole/RefreshAllBootOptions 重注册**（MsBootOptionsLib 模式）；
- 持久「默认系统」态只能落在请求页（boot_b 扇区 73608 起 4KiB，选择器已消费）+ M4 的 UEFI 侧回写（经我方 UFS/ScsiDisk 栈写 boot LUN——iter3.75 已实证 sde 可 dd 写）。

## 9. 菜单应用：BootManagerMenuApp（已在 FD 内）

- 链组件 L507 `MdeModulePkg/Application/BootManagerMenuApp/BootManagerMenuApp.inf`；PcdBootManagerMenuFile=0xDC5BC2EE-F267-954D-B1D5-F81B2039D11D（L90）。
- 源（mu_basecore 同 pin）：**标准 EDK2 文本菜单**——ConOut 网格绘制（PrintStringAt/PrintCharAt），Up/Down 选择、Enter 确认、超时（PcdPlatformBootTimeOut=3s）启动默认项；等待期 Silicium WaitCallback 每秒在屏幕底部画 `[Volume Up] Boot Manager`（BootManager.c L175-198）。
- 「图形菜单」= GraphicsConsoleDxe 在 GOP 上渲染 ConOut 文本（SimpleFbDxe 提供 GOP）；**中文渲染 = HII 字符串包 + CJK 字体**（默认 VGA 8x16 字体无中日韩字形——R3 子项，蓝图已列）。
- PcdBootManagerInBootOrder=FALSE（L91）：菜单不进 BootOrder，经超时/键进入——保持。

## 10. G4 PCD 对齐定案

活体已证部署 FD 内 ACPI 表族校验和全过、启动链无 OEM 校验（forensics-2026-12-24-live §4 ④）→ **PCD 对齐 = 保真非功能必需**（维持 R0 批裁定）。链上已设 PcdAcpiDefaultOemId "QCOM  "/OemTableId "LANAI"/rev（LanaiPkg.dsc.inc L34-35、QcomPkg.dsc.inc L19）；板级静态表（DSDT CAIHG 等）经 AcpiTables.inf 嵌入不走这些 PCD。菜单相关我方应显式设：PcdPlatformBootTimeOut(3)、PcdBootManagerMenuFile（链已设）、PcdBootManagerInBootOrder=FALSE、PcdConInConnectOnDemand（TRUE 保留=lazy ConIn 需我方驱动事件信令；FALSE=eager ConIn——R3 拍板点）。

## 11. R1 结论

**Android/Linux 条目 = 新建 Boot####（平台注册），不是扩展 BmEnumerate。** 依据：§1（自动枚举=整设备介质级，不扫文件路径）；§2（调和语义保护用户项、清理 stale 自动项）；§4（MsBootOptionsLib 注册先例——Windows 条目本身就是 FV 应用 Boot####）。

实现路线（按上游 sanctioned 程度排序）：
- **(a) 推荐**：fork PlatformBootManagerLib 为 `caihongPkg/Library/CaiHongPlatformBootManagerLib`（保留 Silicium BeforeConsole/AfterConsole/PriorityBoot/WaitCallback 行为，替换 UnableToBoot），**安装 EDKII_PLATFORM_BOOT_MANAGER_PROTOCOL.RefreshAllBootOptions** 追加我方条目（带 AutoCreate 标记→随介质出现/消失自动增删，契合 UKI/可移动场景）；DSC 键控 `PlatformBootManagerLib|` 覆盖。
- (b) 简化：BeforeConsole 照 MsBootOptionsLib 模式直接 RegisterFvBootOption/文件型项（无 AutoCreate 标记→被当用户项永不清 stale，亦可接受）。

条目语义（喂给 R3）：
- **Windows**：保持 MsBootPolicy FV 应用项（"Internal Storage" SSD / "USB Storage"）——不动；
- **Android**：FV 驻留薄应用（写请求页 target=0 + 暖重启 = M4 概念；非标准可启动映像）；
- **Linux/UKI**：文件型 Boot####（ESP `\EFI\Linux\UKI` EFI stub，或短路径 + BmExpandMediaDevicePath 的 `\EFI\BOOT\BOOTAA64.EFI` 回落）。

## 12. R3 设计输入清单（主机侧已完成的部分）

1. fork 平台 BootManagerLib（§3/§5/§7）：装 RefreshAllBootOptions 钩子；UnableToBoot 改菜单回落；PriorityBoot 保留音量上→菜单；WaitCallback 组合消息保留或改文案。
2. 输入集成（§6）：CaiHongSpmiKeys 装 STIEx 于 KeypadDevicePath（或改绑）+ 信号 gConnectConInEventGuid；或评估 PcdConInConnectOnDemand=FALSE（eager ConIn，代价=每次启动连输入设备）。
3. 条目注册（§4/§8）：BeforeConsole 重注册（emu-variable 不持久）；Android 薄应用 + UKI 文件项。
4. 菜单 UI（§9）：BootManagerMenuApp 文本菜单已在 FD；中文=HII 字符串包+CJK 字体子项。
5. 持久默认态（§8）：请求页回写（M4）。
6. 源件证据：caihong-info `evidence/84-bds-r1-sources-20261224/`（16 件，含 BmBoot.c 归一化件——上游文件为混合行尾，归一化仅作阅读副本）。

核对日期：2026-12-24。
