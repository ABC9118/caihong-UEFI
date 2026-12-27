# caihong 单菜单定案（2026-12-22 定案；2026-12-23 增补 §8.2 语义与裁定；2026-12-23 晚 SimpleInit 路线撤销；2026-12-26 GUI 批裁定追记）

> 本文档是 `tools/menu/` 的设计依据（修复原悬空引用）。事实源与既定架构见 `docs/combined-boot-menu-plan.md`（§8 三层架构），本文只记录菜单定案与后续裁定，不重复其推导。
>
> **2026-12-23 晚裁定（用户「SimpleInit 不做了」）：UEFI 菜单层 = Mu 原生 BDS BootManagerMenu（三仓同设备实证，蓝图 §2.5）；SimpleInit 集成路线整体撤销，R0 关闭；G4 ACPI PCD = R1 评估后补。下文 SimpleInit 相关表述按日志忠实原则保留原文，以本裁定为准。**
>
> **2026-12-26 GUI 批裁定（用户四问，见 §10）：L1 菜单层 = Mu 原生自研图形菜单应用 CaiHongBootMenu（BSD 新写，PCD 交换接管三条入口）；simple-init 维持撤销；pre-kernel 侧 = 图形 picker（v7）；触摸后置；UEFI Fastboot = 阻塞声明。**

## 1. 原则

1. **唯一菜单、选一次**：ESP `\EFI\BOOT\BOOTAA64.EFI` = 图形菜单（BigfootACA/simple-init，AARCH64 UEFI 应用，GPL-3.0 上游，二进制不进本仓，CI 构建）；菜单只列 `bootmanifest.toml` 里的系统，不出现第二层选择。**〔2026-12-23 晚裁定：SimpleInit 路线撤销；菜单层=Mu 原生 BDS BootManagerMenu，ESP BOOTAA64.EFI 零改动；菜单真源=boot options+BDS_Menu.cfg（R3 建立），bootmanifest.toml 工具链暂停〕**
2. **真源唯一**：`tools/menu/bootmanifest.toml` 是唯一真源；`gen_menu_cfg.py` 编译成 ESP `\simpleinit.uefi.cfg`，生成物禁止手改。
3. **默认项由菜单持有**（plan §8.2）：不需要安卓 app，不需要 Windows/Android 侧任何「修复默认启动」入口。
4. **菜单层实现**（2026-12-23 晚裁定）：Mu 原生 BDS BootManagerMenu（三仓同设备实证，蓝图 §2.5）；SimpleInit 集成撤销；`tools/menu` 工具链暂停启用（保留作历史与取证参照），§8 部署节按此理解。
   **〔2026-12-26 GUI 批追记：菜单层再升级为 Mu 原生自研图形菜单应用 CaiHongBootMenu——仍非 simple-init；stock 文本 BootManagerMenuApp 保留在 FD 作回滚形态；ESP 零改动不变〕**

## 2. 三层架构（plan §8.2 摘要）

1. **请求页**（boot 分区 `0x23F1000`，扇区 73608，4 KiB）= 持久化的默认目标。格式 `CHSB`+target（0=Android，1=UEFI）+~target+seq；**magic 不符、全零、半写、垃圾值一律退回 Android**（任何异常不变砖）。R2 升级 NEXTv1 式双页 CRC32+seq+generation。
   **〔2026-12-26 GUI 批 staged：CHSB2 = NEXTv1 语义（seq u64 防回退 + generation[16]=FD sha256 前 16 字节绑定 + CRC32）× 存储定页单页形态（双页仲裁 = SunUEFI 图像内嵌布局产物，我页写者 fsync+读回纪律等价覆盖）；v1 兼容映射；读不消费；写者三件 = packer（构建期）/bootswitch.ps1（Windows 工程通道）/CaiHongSetDefault（UEFI 产品通道，M4 载体）〕**
2. **选择器**（合体镜像内 64 KiB 槽，pre-kernel）= 读请求页决定跳原厂 stext 还是 BootShim；3 秒 SPMI 音量键窗口=本次覆盖。**它不写 UFS**（ABL 交接态重做 UFS 传输不稳），只读默认+逃逸。
   **〔2026-12-26 GUI 批 staged：v7 = 图形 picker（splash_region 逐字证明后绘制；3 秒；音量上=Android/音量下=UEFI；电源短按确认；导航重置倒计时；boot-only 不写页）+ FDT 门控（recovery/充电直通 > sunuefi.boot=uefi 强制 > 页默认）+ CHSB2 读者；fb 证明缺失/图形关闭 = 回落 v6 对称翻转键窗（plan M3 行「取不到 fb 自动回落 M2 行为」原话满足）〕**
3. **持久化写入者**（谁改默认项）：**UEFI 菜单内写**（产品入口，M4 验证后择为唯一用户路径）；Windows 裸写 `bootswitch.ps1`（工程/调试通道，非产品功能）；rooted `dd`（备用工程通道）。（BDS 路线下「UEFI 菜单内写」= BDS 期写请求页：图形菜单动作条目经 CaiHongSetDefault 透明派发，R3 架构不变；M4 UFS 写验证不变。）

## 3. 交互闭环

- 默认 Android 时想进 Windows → 开机 3 秒内图形 picker（音量下=UEFI，电源确认）→ UEFI 图形菜单 → 选 Windows，可选“设为默认”（写请求页+重启）。
- 默认 Windows 时想回 Android → 同样 picker（音量上=Android）→ 菜单选 Android（写 target=0+重启）。
- 全程不需要电脑、不需要安卓 app。菜单内“设为 default”语义=写请求页持久化+`ResetSystem()`（走原厂 ABL 路径，行为与冷启动一致，代价约 10 秒）；**不做 G2 原生交棒 shim**（从 UEFI 就地交回 Android 需自拼 DTB/bootconfig，脆弱且未验证；plan §8.2 已排除；manifest 中 `android-handoff` kind 与 G2 注释已于 2026-12-23 批 #81 清除）。
- **BDS 路线按键语义（2026-12-23 晚增补）**：进 UEFI 后按任意键（BDS KeyCallback 窗口）进菜单；不按键=直接默认 boot option（Windows）。两层按键=pre-kernel 选择器 3 秒逃逸窗（进 UEFI）+ BDS 按键窗口（进菜单）；KeyCallback force 配方（yake）留档暂不做。
  **〔GUI 批：pre-kernel 层 = 图形 picker（导航+确认，boot-only）；BDS 层 = 图形菜单（音量导航/电源确认/ESC/3 秒超时）；两层键语义一致〕**

## 4. 条目语义（manifest）

| id | kind | 语义 | 状态 |
|---|---|---|---|
| android | efi-app | ANDROID.EFI 薄应用：写请求页 target=0 + 重启（§8.2）。**不是** G2 交棒壳 | 占位（enabled=false），待 M4 后落地 |
| linux | efistub | UKI/efistub chainload | 占位（enabled=false），待 UKI/rootfs 落 ESP（裁定：协议层不扩 target） |
| windows | efi-app | chainload `\EFI\Microsoft\Boot\bootmgfw.efi` | **当前唯一启用条目** |

菜单默认 `windows`、timeout=15s；pre-kernel 选择器默认 Android（请求页异常回落）——两层默认有意不同：冷启动默认与原厂一致（Android），进 UEFI 后默认 Windows。

> 〔2026-12-23 晚裁定〕`bootmanifest.toml`/`gen_menu_cfg.py`/`deploy_menu.py` = SimpleInit 专用工具链，**暂停启用**（保留作历史与取证参照）；BDS 路线菜单真源 = boot options + BDS_Menu.cfg（裁剪版，R3 建立）。条目语义不变：android=ANDROID.EFI 薄应用（写页+重启）注册为 boot option；linux=UKI boot option（比 manifest efistub 更自然）；windows=bootmgfw 自动枚举。
> 〔2026-12-26 GUI 批追记：R3 钩子注册的 Android/Windows-default 动作条目（CaiHongSetDefault OptionalData '0'/'1'）+ Linux UKI 文件条目 = 图形菜单的条目来源，架构不变；图形菜单 = 通用渲染器 + EfiBootManagerBoot 派发，动作条目透明工作〕

## 5. 输入

- **音量键+电源键**（裁定 #4：触摸暂缓）。UEFI 侧：BDS 图形菜单走 `EFI_SIMPLE_TEXT_INPUT_PROTOCOL`（CaiHongSpmiKeys 已活体发布 ✓，100ms 轮询；STIEx/KeypadDevicePath 改绑 #102 闭合）；pre-kernel 侧：v7 picker = 音量上/下导航 + 电源确认（50Hz 采样 2 次消抖，和弦守卫，初始按住键无效）。
- 触摸：**后置**（2026-12-26 用户裁定「先做键，以后再做触摸」）——UEFI 侧菜单触摸输入 = AbsolutePointer 驱动新线（GENI/XPU 因素待评估；Windows 侧触摸富化批 T0'/T1 设备窗口先行）；pre-kernel picker 无触摸（PMIC 键即足）。
- USB 输入：USB 主机栈 inert，不依赖。

## 6. 异常与边界

- 请求页写坏/半写/非法 → 回落 Android（不变砖）；CHSB2 撕裂/CRC 失败/reserved 非零/seq 防回退 = 同类安全语义。
- 选择器 fb 解析失败（splash_region 证明缺失）→ 回落 v6 纯按键翻转行为（不画页）；**recovery/充电 bootmode → FDT 门控直通原厂内核（根治，不画页不轮询）**。
- **recovery 边界**（`docs/combined-boot-menu-plan.md` 实测记录）：target=1 期间 `reboot recovery` 同样被选择器接管进 UEFI——用户文档（R4）注明「要进 recovery 先切 Android 默认」；**v7 FDT 门控后该边界根治**（bootmonitor.bootmode=recovery 优先直通）。
- 图形菜单侧：GOP 不可用 → 文本回落网格（同键语义）；派发失败 → 错误行 + 循环；ESC = 回 BDS 默认路径。

## 7. 撤销与不做的项

- **G2 原生交棒 shim**：撤销（§3）。
- **G3 NVRAM 菜单状态盘**：不做——菜单状态由 ESP cfg 持有（`confd` store），无需独立 NVRAM 状态盘。
- **双槽状态盘**：不做（无 `bootselect` 分区、`misc` 全零、`bootctl` 不可用——plan §8.1）。
- **Windows/Android 侧「修复默认启动」功能**：不做（2026-12-23 用户裁定）——改默认唯一入口=启动菜单。
- **SimpleInit 集成路线**：撤销（2026-12-23 晚用户裁定「SimpleInit 不做了」）——GPL-3.0 8MB 应用 + ESP cfg 部署链 + 崩溃未闭环风险；三仓实证的 Mu 原生 BDS BootManagerMenu 路线替代（蓝图 §2.5）。`build-simpleinit.yml` 闲置保留不删除（#82 ELF 归档=最后的取证增强）。**崩溃机制 2026-12-24 活体取证闭合**：退化环境 SetupKeypad 定位 SimpleTextIn 失败（Not Found，日志实证）→ 字符串构建路径收到近空指针 0xAF → `strlen(0xAF)` Data Abort（ELR 偏移 0x11EE4/FAR 0xAF，调用点 0x5f80 `bl strlen`，寄存器全转储+PDB 符号链归档，主仓 `docs/forensics-2026-12-24-live.md` §1）。
  **〔2026-12-26 维持：SunUEFI 全量取证后其 L1 = simple-init 产品树集成（13 补丁+prepare 脚本+ramlog+泵看门）= 撤销裁定新证据，ARCHIVE〕**
- **UEFI Fastboot 服务（SunUEFI 附属 GUI 功能）**：**阻塞声明**——USB host 栈 inert（XPU 墙类，蓝图 G8；SunUEFI piano USB 可用 ≠ caihong 可用）。不实现，留档。
- **NVRAM 分区文件化（SunUEFI PianoNvFile 类）**：R5 级长期观察（emu-variable 每开机重注册痛点），非 GUI 范围。

## 8. 部署与回滚

- 部署（SimpleInit 路线，**已暂停**）：`tools/menu/deploy_menu.py`（主机侧 adb+root）；ESP 布局与回滚见 `tools/menu/README.md`。**BDS 路线：ESP 零改动**（不替换 `\EFI\BOOT\BOOTAA64.EFI`；boot options 由 Mu BDS 自动枚举）。
- 构建（SimpleInit 路线，**已闲置保留**）：`.github/workflows/build-simpleinit.yml`（workflow_dispatch，上游 pin `3d66a6e78d519dd050fbebde4db6c5ac933f9aa4`，edk2 `fff6d812`，ubuntu-22.04；#82 起归档 ELF 中间件供取证）。
- 回滚史：12-22 SimpleInit 真机崩（ELR 偏移 0x11EE4/FAR 0xAF）当夜回滚；R0 取证与再定性见 PROJECT-STATE §7 #82 与 `docs/菜单蓝图-2026-12-23.md` §4。
- **GUI 批回滚（2026-12-26 staged）**：L1 = dsc `PcdBootManagerMenuFile` 单行还原 stock GUID（stock 文本菜单应用仍驻 FD）；L0 = 选择器 v6 二进制（CI nokeys/nographics 诊断件随时可产出重刷）；CHSB2 = 写者降级 v1 形态（packer --protocol chsb1 差异对照件已内置）过渡期已披露（v6 读 v2 页 = 安全回落 Android）。

## 9. 后续接入（按蓝图 R0–R5）

R0 关闭（SimpleInit 撤销，结论归档 §7 #82）→ R1 选择器图形化+FDT 门控（**GUI 批 staged 2026-12-26**）→ R2 请求页 NEXTv1+写入验收（**CHSB2 staged**；M4 设备窗口验证）→ R3 **BDS BootManagerMenu 启用**（#102 已入库；**GUI 批升级为 CaiHongBootMenu 图形应用**）→ R4 工程化（status 矩阵/THIRD_PARTY/刷入恢复文档/Releases）→ R5 可选增量（UKI boot option/APPv1 自包含/EbsMarker 多 winload/ramlog 崩溃取证/NVRAM 文件化观察）。

## 10. GUI 批裁定记录（2026-12-26，用户四问）

| # | 事项 | 裁定 |
|---|---|---|
| 1 | 范围 | **L0+L1+附属全量**（pre-kernel 图形 picker + UEFI 图形菜单 + 附属 gated）；交付 = 一次性全量 staging + 分批推荐写入 staging README（主对话分批审定应用） |
| 2 | L1 路线 | **Mu 原生自研最小图形菜单（BSD 新写）**——CaiHongBootMenu 应用（GOP 自绘卡片列表 + 超时进度条 + 键导航 + 动作透明派发 + CHSB2 只读信息行）；simple-init 维持 2026-12-23 撤销裁定（许可 GPL-3.0/LGPL-3.0 与公有 BSD 仓冲突 + 产品树集成深度 + 崩溃机制虽闭合但路线价值被 BDS 路线覆盖，SunUEFI 新证据反证） |
| 3 | 输入 | **键先行**（音量上下+电源；CaiHongSpmiKeys 已活证）；触摸后置（接口抽象，未来 AbsolutePointer 线接入不改渲染） |
| 4 | 附属 | Fastboot = 阻塞声明（USB inert）；ramlog/pre-kernel trace、earlycon 交换 =  deferred（地址安全类/内核版本敏感，staging 未决项如实声明）；检查点取证色块 = gated 默认关 |

> 批号建议：GUI 批 = 仓库批 **#138**（A 协议/C 选择器/B 图形菜单/D 附属 gated 四 sub-batch 推荐合批或按 staging README §分批计划；#135 = touch winbuild 批、#136 = winimg 批、#137 = R6-posture 新鲜镜像错药还原文档批均已占用）。
