# WCN7850 Bluetooth on OnePlus Pad Pro (OPD2404 / SM8650) — bring-up findings

> 2027-01-01 实测记录（Windows 11 ARM64 26H2，build 26300）。蓝牙核在同一颗 Qualcomm **WCN7850**（UART 链路，UART14 @ 3.2 MHz）。
> 最终结果：**`tb710bt`（BTHX 下层过滤驱动）+ BthMini/BthPort 把控制器正常带起来（固件/NVM 下载 + `HCI_Reset`）→ 设置 → 蓝牙 →「添加设备」能打开 DevicesFlow 并扫描到周围设备；手机发起配对时平板弹出原生「为设备配对」PIN 确认窗，点「是」→ HCI `0x042C` → `Simple Pairing Complete status=0x00` → 配对成功、服务节点枚举**。
> 中途卡了很久的一段其实不是蓝牙：整盘 ACL 被洗成 `Everyone:FC`，UWP/AppContainer 读 `System32` 被拒（见 §3–§4）。

## 1. 驱动与固件（WCN7850 UART / `tb710bt`）

| 项 | 值 |
|---|---|
| 驱动 | `tb710bt` 1.0.0.12 —— BTHX lower filter（`LowerFilters` 挂在 BthMini 之下，`Include=bth.inf` / `Needs=BthMini.NT`），基于 Lenovo TB710FU（同 SM8650/WCN7850）的 BTHX 传输驱动修改 |
| 设备 | root 枚举 `ROOT\TB710BT`，`ClassGuid {e0cbf06c-cd8b-4647-bb8a-263b43f0f974}`（Bluetooth） |
| 固件 | `hmtbtfw20.tlv`（1155 段）+ `hmtnv20.bin`（1195 段）下载成功 → `HCI_Reset` 成功 → controller READY |
| 上层栈 | `BthMini` 10.0.26100.9444 / `BthPort` / `bthserv` 全部 Running；Bluetooth Enumerator、RFCOMM、BLE Enumerator 正常 |

让 BthMini 过校验的两个驱动侧改动：

- `BthMini.sys`（26100.9444）对 BTHX 能力字段做强校验：`MaxAclTransferInSize >= 0x103`、`ScoSupport == 2 (HCIBypass)`、`MaxScoChannels == 1`。旧值全 0 时报 `0xC0000182`（Code 10）并 `STOP_DEVICE`，随后 UART 传输看上去像“伪超时”。改成 `1025 / 2 / 1` 后设备 OK。
- INF 里 `AddService` 的 flags 必须是 `0x0`：写 `0x2` 会把这个 filter 注册成 devnode 的 function driver，把 BthMini 挤出驱动栈（实测 Code 10）。
- 注：`ScoSupport=2` 只是为了过校验而声明，SCO 音频通路**未验证**。

## 2. 现象：底层全通，只剩 UI 不动

- 设置 → 蓝牙 →「添加设备」：按钮可点但**没有任何反应**（无 HCI 命令、无新窗口）。
- 手机发起配对：推送平台日志里 `Windows.SystemToast.Bthprops` 通知已提交并 `delivered ... on session 1`，但屏幕上看不到确认框，HCI 一直等不到回复 → `Simple Pairing Complete status=0x05` 超时失败。

与此同时所有内置 UWP（Calculator / Photos / Store / 相机 / 记事本）也都激活失败。

## 3. 真根因：整盘 ACL 被洗成 `Everyone:FC` → AppContainer 被拒 `0x80070005`

- 失败链：UWP 激活走 AppModel；AppModel-Runtime 事件 203「在准备激活的过程中遇到错误 `0x80070057`」；进程 0.3–0.5 s 内崩，WER `e06d7363`（`KERNELBASE!RaiseException`）。
- LocalDumps 抓 mini dump：异常对象 `+0xc` 处 HRESULT = **`0x80070005` (E_ACCESSDENIED)**，栈在 WinRT HRESULT 检查 → 抛 `Platform::Exception`。
- ARM64 ProcMon 抓崩溃进程：它对 `C:\Windows\System32` 下 `ole32.dll`、`rpcss.dll`、`kernel.appcore.dll`、`Windows.UI.Xaml.dll`、`Windows.UI.dll`、`KernelBase.dll`、`netmsg.dll`、`zh-CN\KernelBase.dll.mui` 等**全部 ACCESS DENIED**。
- `icacls` 一看：`C:\Windows`（含 System32、WinMetadata、Fonts、WinSxS…）、`ProgramData\Microsoft\Windows\AppRepository`、`Program Files\WindowsApps` 的 ACL 只剩一条 `Everyone:(OI)(CI)(F)`（SDDL `O:BAG:BAD:P(A;OICI;FA;;;WD)`）。
- **UWP 的 AppContainer（lowbox）令牌不是 Everyone**：ACL 里没有 `ALL APPLICATION PACKAGES (AC)` / `ALL RESTRICTED (ARD)` 的读权限 → 读系统 DLL 被拒 → 每个 UWP 都在激活后半秒内崩。
- 推论：Settings 的「添加设备」（`DevicesFlow`）、配对确认弹窗（Toast/ShellExperienceHost）都依赖 UWP，所以一起瘫。`StateRepository` 的 `0x15 misuse` 日志是无害噪音（重建数据库无效且会清空包注册——不要做）。

## 4. 修复（全部 additive，可回滚）

1. 先补目录层：

   ```bat
   icacls C:\Windows /grant *S-1-15-2-1:(OI)(CI)(RX) *S-1-15-2-2:(OI)(CI)(RX)
   ```

   只对目录生效——**文件是显式 ACL，不吃继承**，直接 `/grant /T` 对文件没用。

2. **关键一步：让文件继承**（约 294 s，257 579 个文件成功，4 161 个失败「拒绝访问」，多为 WinSxS x86 / Tasks 等）：

   ```bat
   icacls C:\Windows /inheritance:e /T /C /Q
   ```

   之后 Calculator 能出窗。此时 Calculator 4→9 s 又崩在 `MrmCoreR`（异常 `0x4` + 参数 `0x80070005`）：ProcMon 抓到 split 资源包的 `resources.pri` **ACCESS DENIED** —— `*_neutral_split.*` 资源包不在 `Get-AppxPackage -AllUsers` 列表里，之前“按已注册包修 ACL”没有覆盖到。

3. 给这些目录套标准包 ACL 模板：16 个 `WindowsApps` 目录（96 文件）+ 11 个 `_split.*` 目录（66 文件）：

   ```
   D:AI(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)(A;OICI;0x1200A9;;;AC)(A;OICI;0x1200A9;;;S-1-15-2-2)(A;OICI;0x1200A9;;;BU)(XA;OICI;0x1200A9;;;BU;(WIN://SYSAPPID Contains "<PFM>"))
   ```

   （`<PFM>` 由包目录名推导：`<Name>_<Version>_<Arch>_<PublisherId>` → `<Name>_<PublisherId>`；文件 ACE 去掉 `OICI`。`AC`=ALL APPLICATION PACKAGES，`S-1-15-2-2`=ALL RESTRICTED。）

4. 之后 Calculator 稳定有窗口，ShellExperienceHost / DevicesFlow / Toast 恢复。

## 5. 验证（HCI 证据）

- **添加设备 → 扫描**：设置 → 蓝牙 →「添加设备」→ DevicesFlow（宿主 ShellExperienceHost）→「蓝牙」→ 扫描界面 →「显示所有设备」→ 列表出现多个周围设备；HCIRAW：`Inquiry (0x0401)` ×3、`LE Set Scan Enable (0x200C)`、`LE Advertising Report (0x3E)` 约 3300 条。
- **手机发起配对**：
  - `0x33 User Confirmation Request`（数值比较）→ 平板弹出原生「**为设备配对**」PIN 确认窗；
  - 用户点「是」→ HCI 命令 **`0x042C User Confirmation Request Reply`**；
  - **`0x36 Simple Pairing Complete status=0x00`** → `Link Key Notification` → `Encryption Change`；
  - PnP 出现该手机 + 服务节点：Avrcp / Object Push / PAN NAP / Phonebook PSE。
- ⚠️ 更正一个常见笔误：**`0x042C` 是 User Confirmation Request Reply（肯定），`0x042D` 是 Negative Reply（否定）**。

## 6. 遗留 / 注意

- 整盘仍基本是 `Everyone:FC`：只补了 `C:\Windows` 子树 + ~83 个包目录 + 16 个目录 + 66 个 split 文件，C:\Windows 另有 4161 个文件继承失败；`Program Files` / `ProgramData` / `Users` 未动 → 安全基线很弱，日常使用前建议全盘按标准模板恢复 ACL。
- 不要删/重建 `StateRepository` 数据库（与故障无关，且会清空包注册）。
- 调试期留下的 LocalDumps 注册表项（`HKLM\SOFTWARE\Microsoft\Windows\Windows Error Reporting\LocalDumps`）未清。
