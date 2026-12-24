# 暂停交接备忘（2026-12-24）— 菜单线 R1 闭合处暂停，恢复点 = R3 设计

> 用户指示：暂停本处开发，过一会回来继续。本备忘 = 新会话零上下文恢复包（与 `docs/PROJECT-STATE.md` §0/§4.3/§7 #85–#89 配套）。
> **恢复第一步直接读 §7**。

## 0. 一句话状态

菜单线 R0（SimpleInit 撤销+崩溃机制）与 R1（BDS 枚举评估）已闭合归档；合体线 selector v5 四判据①③④真机通过（②待切页验证）；全部成果已提交**本地未推送**。暂停点 = **R3（UEFI 菜单层）设计开始前**。

## 1. git 快照（2026-12-24 收工时，逐项可核）

- 主仓 `ABC9118/caihong-UEFI`（本地标签 caihong-woa）：HEAD `f1e914a`（#89 本批=暂停备忘），**local ahead 9 origin/main，全部未推送**；工作树应干净。
  - 近期链：`04a9ab9` #84 撤销裁定 → `149c427` #85 活体取证 → `c70d904` #86 二次窗追记 → `a47b183` #87 四判据场记 → `f1e914a` #88 R1 评估闭合 → #89 本备忘。
- info 仓 `ABC9118/caihong-info`（本地标签 caihong-woa-info）：HEAD `4b77d70`（evidence 84），**ahead 4 未推送**；`MANIFEST.sha256` 205 条自校验 0 失配。
- **推送一律待用户明示「推送」**（拍板门控）。

## 2. 已闭合战线（证据指针，恢复时不必重推）

| 线 | 状态 | 证据 |
|---|---|---|
| 合体 boot v5 | request 模式活体闭环；四判据①③④通过（不按键进 Windows / 3s 音量下改道安卓单次不持久 / nokeys fastboot boot 无 900E） | info `evidence/83`；PROJECT-STATE #87 |
| 菜单线 R0 | SimpleInit 路线撤销（用户裁定）；崩溃机制闭合=SetupKeypad STI 失败→strlen(0xAF) Data Abort | `docs/forensics-2026-12-24-live.md` §1；#82/#85 |
| 菜单线 R1 | **BDS 条目枚举评估闭合**（核心结论见 §3 前言） | `docs/r1-bds-bootoption-eval.md`；info `evidence/84`（16 源件） |
| 活体取证 | 部署合体 boot_b 布局字节级破译+code1/FD iter 闭合+stock FD/BDS 架构（QcomBds/Ebl/BDS_Menu.cfg） | `docs/forensics-2026-12-24-live.md`；info `evidence/82` |

## 3. 恢复点 = R3 设计（主机侧，无需设备，无需用户在场即可做设计稿）

**R1 核心结论（喂给 R3）**：Android/Linux 条目 = **新建 Boot####（平台注册），不扩展 BmEnumerate**（BmEnumerate=整设备句柄扫描三轮，不扫 ESP 文件路径；调和语义=自动项 AutoCreate 标记/stale 删/用户项保护/新项追加 BootOrder 尾）。平台钩子 = `EDKII_PLATFORM_BOOT_MANAGER_PROTOCOL.RefreshAllBootOptions`，**Silicium 链未安装** → R3 = fork 平台库安装它。

设计对象：`caihongPkg/Library/CaiHongPlatformBootManagerLib`（DSC 键控 `PlatformBootManagerLib|` 覆盖 `SiliciumPkg/Library/BootManagerLib`）：

1. **保留** Silicium 行为：BeforeConsole（`MsBootOptionsLibRegisterDefaultBootOptions` + 控制台变量）、AfterConsole（GOP 后置+logo+键回调注册）、PriorityBoot（音量上→`MsBootOptionsLibGetBootManagerMenu`→启动）、WaitCallback（3s 倒计时画 `[Volume Up] Boot Manager`）。
2. **安装 RefreshAllBootOptions 钩子**追加我方条目：
   - Android = FV 驻留薄应用 Boot####（语义=写请求页 target=0 + 暖重启；复用 CHSB 页协议，boot_b 扇区 73608 起 4KiB）——非标准可启动映像，是动作型条目；
   - Linux = 文件型 Boot####（ESP `\EFI\Linux\UKI` EFI stub，或短路径 + `BmExpandMediaDevicePath` 的 `\EFI\BOOT\BOOTAA64.EFI` 回落）。
3. **替换 UnableToBoot**：现状=logo+Print+10s Stall+`EfiResetShutdown`（Silicium BootManager.c L200-224）→ 改为显示菜单/回落默认项（蓝图 R3「UnableToBoot 回落」）。
4. **输入集成**：`KeypadDevicePath`=厂商 GUID 硬件节点 `D7F58A0E-BED2-4B5A-BB43-8AB2-3DD0E2B0`（BootDevices.h）；键路径=按键→驱动信号 `gConnectConInEventGuid`（on-demand ConIn 连接，BdsEntry.c L64-84）→STIEx `RegisterKeyNotify(SCAN_UP)`→PriorityBoot。我方 CaiHongSpmiKeys 集成点=(i) 在匹配句柄装 STIEx 或 fork 改绑我方驱动实际路径；(ii) 按键事件信令。
5. **中文渲染**：菜单=标准 EDK2 **文本** BootManagerMenuApp（ConOut 网格，已在 FD；`PcdBootManagerMenuFile=0xDC5BC2EE-…`，`PcdPlatformBootTimeOut=3`）；中文=HII 字符串包+CJK 位图字体子项（默认 VGA 8x16 无中日韩字形）。
6. **持久默认态**：`PcdEmuVariableNvModeEnable=TRUE`（链 L83）→ Boot#### 不跨重启持久（=live uefivarstore 空根因）→ 条目每次开机 BeforeConsole/钩子内重注册；持久「默认系统」态只能落请求页 + M4 的 UEFI 侧回写（经我方 UFS/ScsiDisk 栈写 boot LUN，sde dd 写无痕已实证 iter3.75）。
7. **DSC/PCD**：`PlatformBootManagerLib|caihongPkg/...` 覆盖；`PcdPlatformBootTimeOut|3`；`PcdBootManagerInBootOrder|FALSE` 保持（菜单经超时/键进入）；`PcdConInConnectOnDemand` 拍板点见下。

**恢复时先向用户要的拍板点**：① lazy ConIn（TRUE 保留，需我方驱动事件信令）vs eager（FALSE，每次连输入设备）；② 菜单文案语言（中文=字体子项工作量）；③ Android 薄应用参数化（target 值/seq 协议复用 CHSB 魔数）；④ 条目去重策略（RegisterFvBootOption 的 ACTIVE 翻转技巧 vs 钩子内比对）。

## 4. 判据②（待用户，可与 R3 并行，互不阻塞）

- 设计路径：`tools/combined-boot/windows/bootswitch.ps1`（**管理员** PowerShell：`status` / `to-android` / `to-uefi`）；设备 Windows 侧可从公开仓 raw 取（仓已公开 #80）。
- 备用：我方 adb 写请求页（boot_b=sde48 扇区 73608 起 4KiB，u32@+4 改 0，+~target 自洽）——**写类操作，须用户明示授权**（一句「写」即可），未授权不执行。
- ②闭环后追记 evidence/83 对应行 + PROJECT-STATE。

## 5. 环境与陷阱（恢复必读，均为本会话实证）

- **bash 工具 = Windows PowerShell 5.1**：`$(...)` 子表达式劫持；`>` 重定向毁二进制（设备端 tar+adb pull 代替）；`curl` 是别名（用 `curl.exe`，但本环境出口受限→用 `gh api`）；`gh` 需 `-R` 或 git cwd；gh api 多参会被吞（query 拼进单个 URL 参数）。
- **python**：`C:\Users\ABC32\AppData\Local\Python\pythoncore-3.15-64\python.exe`（含 capstone/pefile/regipy；本机有 python，推翻旧认知）。
- **Mu 源 = CI 克隆，无本地 checkout**（旧记忆「Downloads\Mu」已证伪）。pin：Mu-Silicium `3aa95a72d469234755e2bcf2841ec6c0e83863e9`、Mu_Basecore `cfb93724a06ff86ff5ba971413368a7809ee42a5`（=构建链同 pin，build-uefi.yml L54 / build.sh L26）。取源：`gh api repos/<repo>/contents/<path>?ref=<pin>`（base64 解码）。
- **BmBoot.c 混合行尾**（2931×CRLF+2931×裸 CR）→ 读前归一化（证据 84 内 `BmBoot.norm.c` 为阅读副本）；任何 Edit 的 oldString **先 grep/Read 磁盘核验**（本会话 6+ 次锚点幻觉失败，grep 渲染≠磁盘字节）。
- **设备纪律**：不无人值守真机测试；刷分区/写类操作须用户明示+在场；叫测构建必给构建号（v5=`ee7ef6b`，run 51314745645）；adb 窗口由用户掌控（当前二窗在线，设备在 Android）。
- **许可红线**：Axiang BSD 可参照；Invoker GPL-2.0 只对照不抄码；面板 XML/uefiplat/BDS_Menu.cfg 内容=专有（小件副本仅入私有 info 仓）；SMBIOS 原厂标识不抄。

## 6. 数据位置

- 未脱敏原件（仓外，严禁入库）：`未脱敏\2026-12-24-adb-live\`（boot_b-live.img 全量 201MB+11 分区 dd+ESP 件+CI 产物 ee7ef6b-x 五变体+85 件 CI 诊断 FD+崩溃日志族）。
- info 仓：`evidence/82`（活体指纹+stock BDS 架构+支持件 15）、`evidence/83`（四判据场记）、`evidence/84-bds-r1-sources-20261224/`（R1 源件 16+README，pin 与用途全表）。
- 主仓：`docs/forensics-2026-12-24-live.md`、`docs/r1-bds-bootoption-eval.md`（R1 全文）、`docs/菜单蓝图-2026-12-23.md`（§4 R1/R3 已更新）、`docs/combined-boot-menu-plan.md`（M2 场记+撤销指针）、`docs/PROJECT-STATE.md`。
- 主机 temp（**会话级会被清，丢失无影响**）：抓取脚本 `r1_fetch*.py` 与源件副本——源件已全量归档 evidence/84。

## 7. 恢复第一步（按序，约 10 分钟）

1. 读两仓 `AGENTS.md`（交接清单）+ 确认三个内置 skill（memory-rules/tidy-up/memory-bootstrap）。
2. 读 `docs/PROJECT-STATE.md` §0 HEAD 行（应与 §1 一致）、§4.3 菜单线尾、§7 #85–#89。
3. 读本备忘 + `docs/r1-bds-bootoption-eval.md`（R1 全文证据）。
4. `git -C <两仓> status -sb` 核实工作树干净、ahead 数与 §1 一致。
5. 向用户回报：恢复点=R3 设计；待用户三项=判据②（脚本路径已给/adb 写页待授权）、推送（ahead 9/4）、R3 拍板点（§3 末）。
6. R3 设计稿先行（主机侧，无需设备）：`CaiHongPlatformBootManagerLib` 规格+条目语义+输入集成方案，贴用户审后再落码。

核对日期：2026-12-24。
