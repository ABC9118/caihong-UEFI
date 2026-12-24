# R3 落码记录：Mu 原生 BDS BootManagerMenu 启用（批 #102）

> 2026-12-24。菜单线 R3（蓝图 §4 R3；恢复点=handoff-2026-12-24-pause §3）。
> 设计稿（用户已审+拍板）= 工作区 `UEFI/R3-design-CaiHongPlatformBootManagerLib.md`（本会话=并行开发线 A；设计稿含完整推导与源坐标，本记录只留落码不变量与裁定）。
> R1 评估=`docs/r1-bds-bootoption-eval.md`（+ info `evidence/84` pin 源归档）；三仓对照=`UEFI/三仓对照与可复用资产方案指导-2026-12-24.md`。

## 0. 批信息

| 项 | 值 |
|---|---|
| 主题 | R3 BDS 菜单启用：平台库 fork + RefreshAllBootOptions 钩子 + 动作薄应用 + 输入集成 |
| 用户拍板（8 项，2026-12-24，全按建议默认） | ①lazy ConIn ②菜单英文 ASCII ③单薄应用+OptionalData ④RegisterFvBootOption ACTIVE 翻转去重 ⑤ACPI 三件套=链默认值显式化 ⑥动作条目始终注册+失败语义兜底 ⑦请求页双槽都写 ⑧FD 断言 5MiB |
| 并发 | 多线程并行开发（本会话=菜单线；另一会话=winbuild/ISO 线）。**本批零触碰 ISO 工作流文件**（`.github/workflows/build-windows-image.yml`、`scripts/winbuild/*`、`docs/stage3-image-pipeline-blueprint.md`、`docs/windows-install-guide.md`、`config/tiny11.json`——git status/diff 实证仅本批清单文件）。批号撞号注记：winbuild 线下一批亦可能编号 #102，以主题区分，git log 为准 |
| 提交 | 批 #102 单提交 `1e93c9f` 已推 origin/main（用户明示推送；含文档闭环 `983b026`）；CI=build-uefi **手动 dispatch** 工作流（推送不自动触发） |
| 基础 HEAD | `75b21e1`（#101，winbuild 线，已推 origin/main；`git rev-parse HEAD origin/main` 同值实证） |

## 1. 文件清单

**新增（8=代码 7 + 本记录文档 1）**：
- `uefi/caihongPkg/Library/CaiHongPlatformBootManagerLib/CaiHongPlatformBootManager.c` — fork 主体：stock Silicium 行为逐字保留（Before/AfterConsole/PriorityBoot/WaitCallback/OnDemandConInConnect/ProcessBootCompletion/BdsEntry）；增量=BeforeConsole 装 `EDKII_PLATFORM_BOOT_MANAGER_PROTOCOL`（Revision=1）+ UnableToBoot 替换（菜单尝试→回落首 ACTIVE BOOT 项→30s 观察窗→Shutdown 原终态）+ 钩子实现。
- `.../CaiHongPlatformBootManager.h` — 键回调 ABI（同 Silicium BootManager.h 形）。
- `.../CaiHongKeyCallback.c` — Silicium KeyCallback BSD 移植（署名保留；SCAN_UP 过滤语义逐字；SetupKeypad 优雅降级）。
- `.../CaiHongPlatformBootManagerLib.inf` — LIBRARY_CLASS PlatformBootManagerLib|DXE_DRIVER；[Protocols] 6 枚（含 gEdkiiPlatformBootManagerProtocolGuid/gEfiSimpleFileSystemProtocolGuid/gEfiLoadedImageProtocolGuid）。
- `uefi/caihongPkg/Applications/CaiHongSetDefault/CaiHongSetDefault.c` — 动作薄应用（自识别 Boot#### OptionalData→GPT 自解析→三重门控+双槽写 CHSB 页→回读→暖重置；拒绝优先）。
- `.../CaiHongSetDefault.inf` — UEFI_APPLICATION。
- `uefi/caihongPkg/Include/CombinedBoot.h` — CHSB/布局常量+薄应用 FILE_GUID 单一来源。
- `uefi/caihongPkg/Include/` 位置即包 Include 目录（Mu 自动纳入包包含路径）。

**修改（4 代码；另随批改文档 2：`docs/README.md` 索引、`docs/PROJECT-STATE.md` §0+§7 #102 条目）**：
- `caihong.dsc` — [PcdsFixedAtBuild] +9 行（ACPI 三件套链默认显式 + TimeOut/MenuFile/InBootOrder/ConIn/EmuVariable 审计集）；[LibraryClasses] +PlatformBootManagerLib 覆盖；[Components] +薄应用 INF。
- `caihong.fdf` — FvMain +薄应用 INF（CaiHongDiag 前）。
- `Drivers/CaiHongSpmiKeys/CaiHongSpmiKeys.c` — R3 输入集成：设备路径改绑 KeypadDevicePath（D7F58A0E-BED2-4B5A-BB43-8AB2-3DD0E2B0）+同句柄加装 STIEx（Reset/ReadKeyStrokeEx/SetState=UNSUPPORTED/Register-UnregisterKeyNotify 精确匹配/WaitForKeyEx 同事件）+按键信令 gConnectConInEventGuid（CreateEventEx 组成员）+键通知派发（ChKeysDispatchNotify）。
- `Drivers/CaiHongSpmiKeys/CaiHongSpmiKeys.inf` — [Protocols] +gEfiSimpleTextInputExProtocolGuid；[Guids] +gConnectConInEventGuid；VERSION_STRING 0.2。

**未动**：APRIORI.inc/DXE.inc/RAW.inc/dec/toml/build.sh/Sec/库其余/AcpiTables（ACPI 三件套显式值=链默认，保真审计闭合，活体已证无 OEM 校验功能影响——#85 G4 裁定）。

## 2. 关键设计不变量（CI 失败回溯用）

1. **钩子契约**（evidence/84 MuPlatformBootManagerProtocol.h 逐字）：GUID `aa17add4-756c-460d-94b8-4388d7fb3e59`，Revision=1，单成员；输入数组调用方释放、输出数组平台分配调用方释放 → 钩子内深拷贝（ChDuplicateLoadOption），不与输入共享缓冲。
2. **条目类别**：动作项 `LOAD_OPTION_CATEGORY_APP|ACTIVE`（BootBootOptions L409-411 跳过非 BOOT 类→永不误入默认自动启动序列）；UKI 项 `CATEGORY_BOOT|ACTIVE`。
3. **AutoCreate 标记分配**：仅 Linux 文件项带 `mBmAutoCreateBootOptionGuid`（8108ac4e-…）OptionalData（介质驱动 stale 自清，BmBoot L5247-5263）；动作项不带（FV 恒在）。
4. **默认启动路径零回归**：BdsEntry 默认路径不调 RefreshAllBootOption（仅菜单 App L1034/UiApp 调）→ BeforeConsole 注册的 MsBootPolicy 两条不受影响；钩子不直接写 Nv（落 Nv 由 BmBoot 调和 L5273-5287 完成）。
5. **键路径三兜底**（R1 §6 + 设计稿 §7.3）：①KeyCallback SCAN_UP notify（STIEx 直注册，不依赖 ConIn 连接）②菜单 App L1033 ConnectAll 聚合 ③按键信令 gConnectConInEventGuid→BdsDxeOnConnectConInCallBack 连 ConIn 变量。ConIn 变量=KeypadDevicePath（stock BeforeConsole 已写）→ 解析到改绑后的驱动句柄。
6. **请求页写门控**（薄应用）：Gate D 尺寸≥kernel_size+页；Gate A 分区 LBA0=="ANDROID!"；Gate B code1（Image+0x08，分区字节偏移 FirstLBA*512+0x1008）为 B/BL 且目标落 [0x2400000, 0x2812000)；Gate C 页 CHSB 自洽或全零（+Gate B）。任一不过→跳过该分区（Print 原因）。写=磁盘句柄 raw BlockIo（RMW 按 Media->BlockSize 切片，ChReadBytes/ChWriteBytes 块粒度兼容）；只动 4KiB@LBA 73608（分区相对）；seq++ & 0x7FFFFFFF；回读逐字节比对。
7. **失败语义**：薄应用拒绝/零写入→Print+10s Stall+Shutdown（确定态不变砖）；部分写入→Print+Shutdown（防 split-brain）；全通过→Print+3s+WarmReset（ABL 路径，选择器消费）。
8. **许可**：库/键回调=结构参照 Silicium（BSD，署名头注）+增量自写；薄应用/输入集成=BSD 新写；GPL（Invoker）仅模式参照零代码；专有件零入境。

## 3. 拍板裁定落点

| # | 裁定 | 落点 |
|---|---|---|
| ① | lazy（PcdConInConnectOnDemand=TRUE 链默认，显式化） | dsc PCD 块 |
| ② | 英文 ASCII 条目名（"Android (set default & reboot)"/"Windows (set default & reboot)"/"Linux (UKI)"；ComboMessage 保留 stock 英文） | 库 .c |
| ③ | 单薄应用 CaiHongSetDefault + OptionalData '0'/'1' | 库 ChBuildActionOption + 应用自识别 |
| ④ | RegisterFvBootOption ACTIVE 翻转去重先例（对累计数组 FindLoadOption；Nv 调和去重靠 BmBoot） | 库 ChAppendActionOption |
| ⑤ | ACPI 三件套=链默认显式（"QCOM  "/0x20202049414E414C"LANAI   "/0x8650） | dsc PCD 块 |
| ⑥ | 动作条目始终注册；写失败=拒绝+Shutdown（不停机循环、不乱跳） | 应用入口 |
| ⑦ | boot_a/boot_b 双槽都写（bootswitch.ps1 同款） | 应用 ChLocateBootParts |
| ⑧ | FD≤5MiB 断言沿用 build.sh 既有检查 | （未改 build.sh） |

## 4. 静态自检（主机侧，2026-12-24；本地构建按 AGENTS §1 禁止——一切构建走 CI）

- chstaticcheck.py（临时脚本，未入库）：括号配对 4 文件 OK；残留禁用符号 0（EfiInitializeFwVolDevicepathNode/StrSize/StrnCpyS/旧设备路径 GUID）；全仓 16 INF FILE_GUID 唯一；DSC/FDF 引用闭合（应用 DSC✓FDF✓；库 DSC✓ 且不在 FDF）；keys inf 新令牌齐；CombinedBoot.h GUID 与应用 inf FILE_GUID 逐字一致（9F4B3C2D-5E6F-4A70-8B1C-3D4E5F607182）。
- PCD 区段归属核实：8 个显式 PCD 在链上均由 [PcdsFixedAtBuild] 设置（SiliciumPkg.dsc.inc L83-102、LanaiPkg.dsc.inc L30-35、QcomPkg.dsc.inc L15-19，evidence/84 本地归档逐字核实）→ 我方 DSC 同区段放置，类型匹配。
- 并发安全：git status/diff 实证本批仅触及 §1 清单文件；winbuild/ISO 线文件零触碰；工作树交接时干净（origin/main==HEAD==75b21e1）。

## 5. 构建与验证计划

- **CI**：build-uefi 为**手动 dispatch 工作流**（Actions 页 132 run 全 "Manually run" 实证；推送不自动触发——推送后需用户在 Actions 手动触发 DEBUG+RELEASE）；预期风险点低（新模块依赖面=标准库+链令牌；Mu 规则=FDF 引用 INF 必须 DSC 声明——已遵守）。
- **设备窗口 B1（一次合批，用户在场+授权）**：场记模板=设计稿 §11.2（8 项：不按键回归 Windows / 音量上进菜单 / 导航确认各 3 次 / 3s 超时 / Set-Windows-default 写页+暖重置 / Android 写页+暖重置（M4 闭合判据）/ Connect ConIn failed 消失 / 巡游不回归）。
- **M4 门控**：UEFI 侧 UFS 写从未活体验证——薄应用即 M4 载体；B1 项 6 失败时降级语义已设计（条目保留，失败=Print+Shutdown，菜单/Windows 回归不受影响）。
- **回退**：单批 revert（库覆盖一行注释即回 stock；薄应用/keys 扩展随批撤）；BDS 默认行为可配置回落（dsc 键控）。

## 6. 风险登记（增量）

| 风险 | 处置 |
|---|---|
| keys 改绑 KeypadDevicePath 后 ConSplitter 聚合异常 | B1 场记项 8（巡游）+ 项 7（ConIn 日志闭合）验证；回退=恢复本地 GUID 路径单文件 revert |
| gConnectConInEventGuid 令牌解析 | MdeModulePkg.dec 已声明（gh api pin 树核实 db4e8151-57ed-4bed-8833-6751b5d1a8d7）；若 CI 报未声明→inf [Guids] 降级为本地 STATIC GUID 定义（值已核实） |
| 薄应用 Boot#### 自识别（OptionalData 传递不经 EfiBootManagerBoot 参数） | 自读 BootOrder/Boot#### 变量+FilePath 匹配（标准 EDK2 模式，不依赖 PcBdsPkg/MsBootPolicy 未归档消费机制） |
| 请求页协议未来升级（R2 NEXTv1 双页 CRC） | CombinedBoot.h 常量集中；选择器 v5 消费端不变；R2=合体线独立决策 |
| 动作项误入默认序列 | CATEGORY_APP 位（BdsEntry L409-411 skip）+ UnableToBoot 回落显式过滤，双保险 |
| 撞号（winbuild 线 #102） | §0 注记；git log/主题区分 |

## 7. 指针

- 设计稿（含完整推导/源坐标/通过标准 9 条/B1 模板）：工作区 `UEFI/R3-design-CaiHongPlatformBootManagerLib.md`（仓外，本批未入仓——入仓待用户裁定）。
- 运行笔记（防上下文丢失）：工作区 `UEFI/NOTES-2026-12-24.md`。
- 上游源坐标：info `evidence/84-bds-r1-sources-20261224/`（16 件 pin 归档）。
- 合体线事实源：`docs/combined-boot-menu-plan.md`+`docs/caihong-单菜单定案.md`+`docs/forensics-2026-12-24-live.md` §2。

## 8. CI 迭代记录

- **首跑双失败（2026-12-24，DEBUG run 51595707305 / RELEASE 51595715117，均 ~2.5min 失败）**：同一根因 `CaiHongPlatformBootManager.c:66: fatal error: 'CombinedBoot.h' file not found`（CaiHongSetDefault.c:63 同病）。根因=包级头包含路径：caihong.dec 为最小 [Defines]（无 [Includes]，Mu 包发现锚点专用，grep 实证全树无模块引用），`Include/` 不在任何模块搜索路径；INF [Packages] 链本身正常（同文件 :64 `<Configuration/BootDevices.h>` 解析通过实证）。修复=两处 include 改相对包根带引号包含 `"../../Include/CombinedBoot.h"`（纯 C 语义确定性；Sec.c 本地头引号包含先例）。keys 驱动预扫无同病（未包含该头；keypad GUID 本地手搓非令牌；STIEx/ConIn 事件令牌 INF 已声明）。教训：主机静态检查不解析包含路径（盲区）→ CI 即编译器；新模块首跑预期 1–2 轮迭代。
- 修复批=仓库 #104（`fix(menu): resolve CombinedBoot.h include path via package-relative quoted include (batch #104)`）。
- **第二轮失败（run 51598146964/51598154627，~2.5min）**：同一模块链接失败 `lld-link: undefined symbol: _ModuleEntryPoint`（CaiHongSetDefault.dll）。根因=应用 INF 未对齐链内 UEFI_APPLICATION 先例（Mu-Silicium 顶树 SiliciumPkg/Applications/UFPLoader.inf、QcomPkg/Applications/MassStorage.inf，gh api pin 树逐字取证）：①缺 `UefiApplicationEntryPoint` 入口垫片库——链内 make 构建对所有模块统一 `/ENTRY:_ModuleEntryPoint` 链接，应用入口函数经该库 shim 调用（同包 CaiHongDiag 的 DXE_DRIVER+`UefiDriverEntryPoint` 同机制）；②`INF_VERSION=0x00010018` 非法值（先例全 `0x00010005`）。修复=INF 两处对齐先例。#104 包含修复实证生效（lib/keys/应用模块均编译通过，仅应用链接失败）。修复批=仓库 #105。
- **第三轮失败（run 51599630147/51599637616，~3min）**：仅 keys 驱动编译失败 `CaiHongSpmiKeys.c:63: fatal error: 'Protocol/SimpleTextInputEx.h' file not found`（lib/应用均已编译链接通过——INF 修复实证）。根因=头文件名幻觉：STIEx 协议头=`<Protocol/SimpleTextInEx.h>`（MdePkg），令牌名 `gEfiSimpleTextInputExProtocolGuid` 与文件名不同名；链内先例=stock Silicium KeyCallback.c（evidence/84 L11）与本仓 lib 版 KeyCallback.c（L34）均用 `SimpleTextInEx.h`。修复=keys .c 单行包含订正（#106）。
- **第四轮失败（run 51600944120/51600952465，~3min）**：仅 keys 驱动一处编译错误：`CaiHongSpmiKeys.c:528: incompatible function pointer types assigning to 'EFI_SET_STATE' (aka 'unsigned long long (*)(struct _EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL *, unsigned char *)') from 'EFI_STATUS (EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL *, UINT32)'`。根因=`ChKeysSetState` 签名第二参误写 `IN UINT32` 值参——`EFI_SET_STATE` typedef 期望 `EFI_KEY_TOGGLE_STATE *`（UINT8*）。修复=签名改 `IN OUT EFI_KEY_TOGGLE_STATE *KeyToggleState`（函数体不变，仍返 EFI_UNSUPPORTED）。同轮全日志失败清单=仅此一处（lib/应用/链其余模块全过）。修复批=仓库 #107。
- **CI 双绿（2026-12-24，head `1fd4181`）**：build-uefi 手动 dispatch DEBUG（run 51601941648）+RELEASE（run 51601949321）全绿；四轮迭代闭合（#104 包含路径→#105 应用入口垫片库+INF_VERSION→#106 STIEx 头文件名→#107 SetState 签名）。FD≤5MiB 断言通过（拍板⑧）。产物=`Mu-caihong-diagnostic-1fd4181-DEBUG.img/.fd`（artifact 前缀 Mu-caihong-diagnostic-1fd418116944f2cb6c929f52253952e299faaf4f-DEBUG）。**B1 设备窗口解锁**。
- **B1 夜场（2026-12-24）**：fastboot boot DEBUG 件（用户执行纪律后由会话侧 fastboot boot 一次）→ESP caihong-log.txt 取证=**UEFI 全链成功**（CaiHongSpmiKeys 加载→SPMI 探针成功 PON APID=533/GPIO6=559→ConSplitter/GraphicsConsole→`[Bds]Booting Internal Storage`→MsBootPolicy→bootmgfw→`[KEP] Winload .text Memory Range`）；用户报告项 3 现象=转圈前黑屏→900E（DLOAD）→回安卓。**900E 在 Windows loader 早期，UEFI 侧已过**；R3 通道排查（ACPI 三件套 PCD 消费面=链平台表且值=链默认/ASL 头 CAIHG 自带/BDS 输入已过/EBS 未碰）无因果通道→判定交复现+对照实验矩阵（E1 复现/E2 部署 FD 提取对照/E3 #109 修复件）。两个代码事实：①keys 探针成功=SPMI arbiter NS 可读（XPU 嫌疑排除，MemoryMapLib 三行映射双证有效）②`CreateEventEx ConIn group Invalid Parameter` 根因=Mu_Core Event.c L432-441 对 EVT_NOTIFY_SIGNAL 强制 NotifyFunction!=NULL（Mu idle loop 空回调先例）→#109 修复=本地空回调 ChKeysEmptyNotify（组播语义 CoreSignalEvent L557-565 证实，信令链 ChKeysPush L162-163 保持）。
- **修复批 #109**：keys .c 空回调+CreateEventEx 形态修正（ConIn 组播链闭合=场记项 7 前置）。
- **B1 环境排查批 #110（E2 对照同崩→环境定性）**：无 R3 件 be8658e 同样 900E+两件 UEFI 日志全链成功→FD/R3 无罪。环境根因链：PC 侧离线 hive 写（SYSTEM/SOFTWARE/BBI regf seq1=seq2+1 全脏+SYSTEM.LOG2 空+LOG 旧=离线形态；ESP bcd 20:01 PC 侧重建）→winload 早期 hive 恢复失败→0x74 类崩溃（DumpStack 历史 0x74/C000014C 实证该安装 hive 脆弱性）→黑屏（面板缺口）→看门狗 900E。责任域=触摸对话部署/还原链（ca14 段 sd_rc=1190 被计划关机打断=还原未收尾）。B1 场记暂停待环境还原，恢复后 E2 重 boot 验证→回矩阵。

核对日期：2026-12-24。
