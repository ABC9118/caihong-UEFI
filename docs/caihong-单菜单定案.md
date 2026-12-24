# caihong 单菜单定案（2026-12-22 定案；2026-12-23 增补 §8.2 语义与裁定；2026-12-23 晚 SimpleInit 路线撤销）

> 本文档是 `tools/menu/` 的设计依据（修复原悬空引用）。事实源与既定架构见 `docs/combined-boot-menu-plan.md`（§8 三层架构），本文只记录菜单定案与后续裁定，不重复其推导。
>
> **2026-12-23 晚裁定（用户「SimpleInit 不做了」）：UEFI 菜单层 = Mu 原生 BDS BootManagerMenu（三仓同设备实证，蓝图 §2.5）；SimpleInit 集成路线整体撤销，R0 关闭；G4 ACPI PCD = R1 评估后补。下文 SimpleInit 相关表述按日志忠实原则保留原文，以本裁定为准。**

## 1. 原则

1. **唯一菜单、选一次**：ESP `\EFI\BOOT\BOOTAA64.EFI` = 图形菜单（BigfootACA/simple-init，AARCH64 UEFI 应用，GPL-3.0 上游，二进制不进本仓，CI 构建）；菜单只列 `bootmanifest.toml` 里的系统，不出现第二层选择。**〔2026-12-23 晚裁定：SimpleInit 路线撤销；菜单层=Mu 原生 BDS BootManagerMenu，ESP BOOTAA64.EFI 零改动；菜单真源=boot options+BDS_Menu.cfg（R3 建立），bootmanifest.toml 工具链暂停〕**
2. **真源唯一**：`tools/menu/bootmanifest.toml` 是唯一真源；`gen_menu_cfg.py` 编译成 ESP `\simpleinit.uefi.cfg`，生成物禁止手改。
3. **默认项由菜单持有**（plan §8.2）：不需要安卓 app，不需要 Windows/Android 侧任何「修复默认启动」入口。
4. **菜单层实现**（2026-12-23 晚裁定）：Mu 原生 BDS BootManagerMenu（三仓同设备实证，蓝图 §2.5）；SimpleInit 集成撤销；`tools/menu` 工具链暂停启用（保留作历史与取证参照），§8 部署节按此理解。

## 2. 三层架构（plan §8.2 摘要）

1. **请求页**（boot 分区 `0x23F1000`，扇区 73608，4 KiB）= 持久化的默认目标。格式 `CHSB`+target（0=Android，1=UEFI）+~target+seq；**magic 不符、全零、半写、垃圾值一律退回 Android**（任何异常不变砖）。R2 升级 NEXTv1 式双页 CRC32+seq+generation。
2. **选择器**（合体镜像内 64 KiB 槽，pre-kernel）= 读请求页决定跳原厂 stext 还是 BootShim；3 秒 SPMI 音量键窗口=本次覆盖。**它不写 UFS**（ABL 交接态重做 UFS 传输不稳），只读默认+逃逸。
3. **持久化写入者**（谁改默认项）：**UEFI 菜单内写**（产品入口，M4 验证后择为唯一用户路径）；Windows 裸写 `bootswitch.ps1`（工程/调试通道，非产品功能）；rooted `dd`（备用工程通道）。（BDS 路线下「UEFI 菜单内写」= BDS 期写请求页：BootManagerMenuApp 扩展或 BDS 定制代码，R3 评估；M4 UFS 写验证不变。）

## 3. 交互闭环

- 默认 Android 时想进 Windows → 开机 3 秒内按住音量上（逃逸窗）→ UEFI 菜单 → 选 Windows，可选「设为默认」（写请求页+重启）。
- 默认 Windows 时想回 Android → 同样逃逸窗 → 菜单选 Android（写 target=0+重启）。
- 全程不需要电脑、不需要安卓 app。菜单内「设为 default」语义=写请求页持久化+`ResetSystem()`（走原厂 ABL 路径，行为与冷启动一致，代价约 10 秒）；**不做 G2 原生交棒 shim**（从 UEFI 就地交回 Android 需自拼 DTB/bootconfig，脆弱且未验证——plan §8.2 已排除；manifest 中 `android-handoff` kind 与 G2 注释已于 2026-12-23 批 #81 清除）。
- **BDS 路线按键语义（2026-12-23 晚增补）**：进 UEFI 后按任意键（BDS KeyCallback 窗口）进图形菜单；不按键=直接默认 boot option（Windows）。两层按键=pre-kernel 选择器 3 秒逃逸窗（进 UEFI）+ BDS 按键窗口（进菜单）；KeyCallback force 配方（yake）留档暂不做。

## 4. 条目语义（manifest）

| id | kind | 语义 | 状态 |
|---|---|---|---|
| android | efi-app | ANDROID.EFI 薄应用：写请求页 target=0 + 重启（§8.2）。**不是** G2 交棒壳 | 占位（enabled=false），待 M4 后落地 |
| linux | efistub | UKI/efistub chainload | 占位（enabled=false），待 UKI/rootfs 落 ESP（裁定：协议层不扩 target） |
| windows | efi-app | chainload `\EFI\Microsoft\Boot\bootmgfw.efi` | **当前唯一启用条目** |

菜单默认 `windows`、timeout=15s；pre-kernel 选择器默认 Android（请求页异常回落）——两层默认有意不同：冷启动默认与原厂一致（Android），进 UEFI 后默认 Windows。

> 〔2026-12-23 晚裁定〕`bootmanifest.toml`/`gen_menu_cfg.py`/`deploy_menu.py` = SimpleInit 专用工具链，**暂停启用**（保留作历史与取证参照）；BDS 路线菜单真源 = boot options + BDS_Menu.cfg（裁剪版，R3 建立）。条目语义不变：android=ANDROID.EFI 薄应用（写页+重启）注册为 boot option；linux=UKI boot option（比 manifest efistub 更自然）；windows=bootmgfw 自动枚举。

## 5. 输入

- **音量键+电源键**（裁定 #4：触摸暂缓）。UEFI 侧：BDS BootManagerMenu 走 `EFI_SIMPLE_TEXT_INPUT_PROTOCOL`（CaiHongSpmiKeys 已活体发布 ✓，100ms 轮询；原 simple-init 音量键映射句按日志忠实保留）；pre-kernel 侧：v5 选择器 3 秒 SPMI 逃逸窗。
- 触摸：simple-init 的 `EFI_ABSOLUTE_POINTER_PROTOCOL` 驱动就绪，我方 FD 无触摸（触摸线挂起中），菜单先不支持触屏。
- USB 输入：USB 主机栈 inert，不依赖。

## 6. 异常与边界

- 请求页写坏/半写/非法 → 回落 Android（不变砖）；选择器 fb 解析失败 → 回落纯按键行为（v5）。
- **recovery 边界**（`docs/combined-boot-menu-plan.md` 实测记录）：target=1 期间 `reboot recovery` 同样被选择器接管进 UEFI——**要进 recovery 必须先切回 Android 默认**；fastboot 永远可用。写入用户文档（R4）。R1 的 FDT bootargs 门控（`bootmonitor.bootmode=recovery/poweroff_cg` 优先直通原厂内核）根治此边界。
- 充电/原厂特殊 bootmode 同理直通（R1 FDT walker 门控）。

## 7. 撤销与不做的项

- **G2 原生交棒 shim**：撤销（§3）。
- **G3 NVRAM 菜单状态盘**：不做——菜单状态由 ESP cfg 持有（`confd` store），无需独立 NVRAM 状态盘。
- **双槽状态盘**：不做（无 `bootselect` 分区、`misc` 全零、`bootctl` 不可用——plan §8.1）。
- **Windows/Android 侧「修复默认启动」功能**：不做（2026-12-23 用户裁定）——改默认唯一入口=启动菜单。
- **SimpleInit 集成路线**：撤销（2026-12-23 晚用户裁定「SimpleInit 不做了」）——GPL-3.0 8MB 应用 + ESP cfg 部署链 + 崩溃未闭环风险；三仓实证的 Mu 原生 BDS BootManagerMenu 路线替代（蓝图 §2.5）。`build-simpleinit.yml` 闲置保留不删除（#82 ELF 归档=最后的取证增强）。**崩溃机制 2026-12-24 活体取证闭合**：退化环境 SetupKeypad 定位 SimpleTextIn 失败（Not Found，日志实证）→ 字符串构建路径收到近空指针 0xAF → `strlen(0xAF)` Data Abort（ELR 偏移 0x11EE4/FAR 0xAF，调用点 0x5f80 `bl strlen`，寄存器全转储+PDB 符号链归档，主仓 `docs/forensics-2026-12-24-live.md` §1）。

## 8. 部署与回滚

- 部署（SimpleInit 路线，**已暂停**）：`tools/menu/deploy_menu.py`（主机侧 adb+root）；ESP 布局与回滚见 `tools/menu/README.md`。**BDS 路线：ESP 零改动**（不替换 `\EFI\BOOT\BOOTAA64.EFI`；boot options 由 Mu BDS 自动枚举）。
- 构建（SimpleInit 路线，**已闲置保留**）：`.github/workflows/build-simpleinit.yml`（workflow_dispatch，上游 pin `3d66a6e78d519dd050fbebde4db6c5ac933f9aa4`，edk2 `fff6d812`，ubuntu-22.04；#82 起归档 ELF 中间件供取证）。
- 回滚史：12-22 SimpleInit 真机崩（ELR 偏移 0x11EE4/FAR 0xAF）当夜回滚；R0 取证与再定性见 PROJECT-STATE §7 #82 与 `docs/菜单蓝图-2026-12-23.md` §4。

## 9. 后续接入（按蓝图 R0–R5）

R0 关闭（SimpleInit 撤销，结论归档 §7 #82）→ R1 选择器图形化+FDT 门控（G4 ACPI PCD 评估后补）→ R2 请求页 NEXTv1+写入验收 → R3 **BDS BootManagerMenu 启用**（条目枚举+KeyCallback+定制+BDS_Menu.cfg；android 薄应用注册为 boot option）→ R4 工程化（status 矩阵/THIRD_PARTY/刷入恢复文档/Releases）→ R5 可选增量（UKI boot option/APPv1 自包含/EbsMarker 多 winload/ramlog）。
