# Windows 镜像首启进桌面净解（R6 姿势）— ISO bake 层规范

- **日期**：2026-12-25
- **状态**：实机验证进桌面（OnePlus Pad Pro / OPD2513 / serial REDACTED_SERIAL）
- **验证产物**：CI 镜像 winimg-20261225-0c84d55（sda17 sparseflash 直写+三重验证）
- **固件谱系**：FD = build-uefi run 51607664794（head `1e7fcc7`，2026-12-24 构建）；合体 run 51776959844；本地仓库 HEAD `04c8b93`
- **目标**：并入 winimg/ISO 构建的 bake 层（apply wim 后、封盘前执行 §3，验证 §4）

---

## 1. 净解（一句话）

LTSC 媒体捕获态镜像 = **specialize 半程污染 + setupinfo queue-lost 黑板 + 内置 Administrator 禁用 + SpBcd 专项**。specialize 完成路径不可修（queue-lost 结构性坏死），只能整体跳过。桌面净解 = bake 层做五件事：

1. SYSTEM hive 状态机归一：`GeneralizationState=7` + `ChildCompletion\setup.exe=3` + `OOBEInProgress=0` + `SystemSetupInProgress=0`（inline DWORD，同尺寸字节编辑）
2. `Setup\CmdLine` REG_SZ 改写：`oobe\windeploy.exe` → `cmd /c C:\oc.cmd`（同数据格内改写+pad 零，datalen 38→34）
3. 卷根 staged `C:\oc.cmd`：活体激活 Administrator + 写 Winlogon 自动登录 + 清 Setup 决策键 + 自动重启
4. unattend 双份（Panther + Sysprep）携带 oobeSystem AutoLogon Administrator + FirstLogonCommands 加固脚本
5. ESP 摘除 boot.wim PE 掩体（→ `boot.wim.hold`）；BCD 不动

首启决策点执行 CmdLine → oc.cmd → 自动重启 → 二启 winlogon 自动登录进桌面 → FirstLogonCommands 完成烘入加固（证书/keys 服务/compact/NetFx3/CaiHongLoop）。

## 2. 根因链（为什么必须这么做）

### 2.1 镜像捕获态污染（媒体 build 期 specialize 半程被捕获）
- 卷内 SYSTEM hive 烘着 `GeneralizationState=6 / setup.exe=1 / OOBEInProgress=1 / SystemSetupInProgress=1`
- windeploy 首启见非法中间态：pass1 深跑 setup.exe（GC 日志增长、evtx 90 秒事务、SCM 7045）→ 失败 → 状态打回 6 → pass2 以 `0x8030000C` 退出
- boot#1 对话框"Windows 安装程序无法将 Windows 配置为在此计算机的硬件上运行" = specialize 失败表象

### 2.2 specialize 完成路径结构性坏死（queue-lost 类）
- `C:\Windows\Panther\setupinfo` 黑板 8448B 近全零（仅 DRBKLBSM 头）= setup.exe 内部队列丢失，秒退 0x6
- 主 Panther 日志零增长、GC 只有 windeploy 两轮 = setup.exe 文件日志通道同样坏
- 结论：specialize **不可修**，只能跳过（v1 #65→#67 同款结论）

### 2.3 SpBcd 专项（boot#1 对话框直接触发点）
- 镜像烘入的 `Specialize.xml`（21099B，37 个 imaging 块）含 SpBcd runSynchronous：对新 ESP 分区 GUID 重烘焙 BCD 的 bcdedit 调用，实机失败
- bake 层处置：剥离该专项（本次实机验证用的 20007B nospbcd 版 md5 `15C6439E64A1C23CA232BE470BF70C9B`；specialize 跳过后该文件不被读取，但剥离防回归姿势被改回）

### 2.4 内置 Administrator 禁用
- 媒体 capisp `DisableAdministratorIfApplicable` 捕获态 → SAM 中 RID500 禁用
- 即使绕过 OOBE，winlogon 自动登录仍会失败 → 必须激活（主路径 = oc.cmd 活体 `net user Administrator /active:yes`；可选冗余 = bake 层离线 SAM 预激活，见 §3.4）

### 2.5 内核带偶发挂死（偶发项，非镜像成因）
- 历史 4 次实机启动 2 过 2 挂：KEP 之后、EventLog 服务之前死亡，**卷零写入**（hive seq 不变、evtx/Panther/GC 零增长）= 死亡发生在任何 Windows 侧日志通道之前
- 性质：UFS/SMMU 余量类慢性（v1 工作期同款 UFS Target Failure 噪声），靠冷断电 30 秒 + 重试管理
- **非 UEFI 回归**（已证）：当前固件环与 v1 工作期环（caihong-log-128）在内存图（61/60 条同构）、MAT（PRESENT + 9 张 cfg 表）、SMMU Sec stash（PRE/POST 全字段）、UFS HC 寄存器（CAP=0xF5C7031F/VER=0x400/As64=1/COH CR0=0x00240406/Cb=6）上**逐字一致**；唯一差异 = [5c] 段末 Sec 阶段 CB0 可读性 nibble（0x7 vs 0xF，非挂死类字段）

### 2.6 诊断侧陷阱（已排除，防回归）
- **BCD 旧 GUID 重定向论**：死。旧 GPT 解析 == 新 GPT，设备元素引用本来就对（BCD 无需改）
- **触摸驱动挂死论**：死。卷内无 SPI 控制器驱动（spldr/qcspi 缺），SSDT input 节点绑不上总线驱动
- **storufs 补丁臂**：死。本构建 storufs.sys（md5 F46A9AF9…，inbox 原件）零个 `blr x8`，v1 配方不适用
- **removememory**：死。v1 #42-43 已证 2GB 残窗 LTSC 到不了 storport
- **脏 hive + LOG 在场做 inline 编辑**：死。LOG 回放吃补丁（R1 教训）；脏 hive 摘 LOG = winload 拒载 `0xc000014c`（R3 教训）。纪律 = **只在干净 hive（seq1==seq2）上做 inline 编辑**
- **ESP boot.wim PE 掩体**：早期已摘（→ boot.wim.hold），否则 PE 兜底项掩盖真实失败

## 3. bake 层配方（离线；卷 apply 后、封盘前）

> 所有 hive 编辑 = 同尺寸 inline 字节编辑；编辑前后 seq 不变（干净 hive 保持干净，winload 不回放）。偏移量为本次镜像实例实测值，**bake 实现必须按 vk 名扫描定位，不得硬编码偏移**。

### 3.1 SYSTEM hive 状态机归一（`Windows/System32/config/SYSTEM`）

| 键 | 值 | 改动 | 本次实例定位 |
|---|---|---|---|
| `Setup\Status\SysprepStatus\GeneralizationState` | DWORD | 6→7（跳过 specialize） | vk cell 0x33eaec，数据 @+8 = 0x33eaf4 |
| `Setup\Status\ChildCompletion\setup.exe` | DWORD | 1→3 | vk cell 0x778f2c，数据 @0x778f34 |
| `Setup\OOBEInProgress` | DWORD | 1→0 | vk cell 0x33e6fc，数据 @0x33e704 |
| `Setup\SystemSetupInProgress` | DWORD | 1→0 | vk cell 0x33e8d4，数据 @0x33e8dc |
| `Setup\CmdLine` | REG_SZ | `oobe\windeploy.exe`(38B UTF-16) → `cmd /c C:\oc.cmd`(34B) | vk cell 0x33e678，数据格 @0x33e698（38B 格内改写+4 字节零 pad，datalen 38→34） |

- 基线要求：`seq1==seq2`（regf 头 +0x4/+0x8）。脏 hive 先按 §2.6 纪律处置（摘 LOG 或回放后重取基线）
- 门：头块 0x1000 字节一致；diff 仅上述区域；seq 不变；记录产物 md5
- 本次实例产物 md5：4-DWORD 版（r4）`654E3201E1E659538479D681FEB5F44D` → +state7/flag3（r6）`480D0731EFC800B489B9F5BC6FB2C16A` → +CmdLine（r6b，**最终推卷版**）`5FF4FA183FEB5CC49BAEEDA6E7FC5939`

### 3.2 卷根 staged `C:\oc.cmd`（本次 1288B，md5 `F5298E39BAA1F3B8754165792A66EEE4`）

```cmd
@echo off
rem caihong R6 oc.cmd (v1 #66 proven posture): activate Administrator, write Winlogon
rem autologon, clear Setup decision keys, reboot. Runs as SYSTEM from Setup\CmdLine.
set LOG=C:\oc.log
echo == oc.cmd %date% %time% >> %LOG%
net user Administrator /active:yes >> %LOG% 2>&1
echo net_rc=%ERRORLEVEL% >> %LOG%
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" /v AutoAdminLogon /t REG_SZ /d "1" /f >> %LOG% 2>&1
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" /v DefaultUserName /t REG_SZ /d "Administrator" /f >> %LOG% 2>&1
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" /v DefaultPassword /t REG_SZ /d "" /f >> %LOG% 2>&1
reg add "HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Winlogon" /v DefaultDomainName /t REG_SZ /d "%COMPUTERNAME%" /f >> %LOG% 2>&1
reg add "HKLM\SYSTEM\Setup" /v OOBEInProgress /t REG_DWORD /d 0 /f >> %LOG% 2>&1
reg add "HKLM\SYSTEM\Setup" /v SystemSetupInProgress /t REG_DWORD /d 0 /f >> %LOG% 2>&1
reg add "HKLM\SYSTEM\Setup" /v SetupType /t REG_DWORD /d 0 /f >> %LOG% 2>&1
reg add "HKLM\SYSTEM\Setup" /v CmdLine /t REG_SZ /d "" /f >> %LOG% 2>&1
reg add "HKLM\SYSTEM\Setup\Status\ChildCompletion" /v setup.exe /t REG_DWORD /d 3 /f >> %LOG% 2>&1
echo oc_done >> %LOG%
shutdown /r /t 2
```

要点：以 SYSTEM 身份从 setup 决策点执行；写 Winlogon 自动登录四件套（含 `DefaultDomainName=%COMPUTERNAME%`——unattend AutoLogon 块缺省该项的兜底）；清 Setup 决策键防 CmdLine 每启动重放；`shutdown /r /t 2` 自动重启。

### 3.3 unattend 双份（2150B，`C:\Windows\Panther\unattend.xml` + `C:\Windows\System32\Sysprep\autounattend.xml`）

- **oobeSystem pass**（首登载体，必须）：`Shell-Setup` 的 `OOBE` 隐藏块 + `AutoLogon`（Enabled=true / Username=Administrator / 空密码 / LogonCount=3）+ `FirstLogonCommands` → `cmd /c C:\caihong\bake.cmd`
- **specialize pass**（保留备用）：`Microsoft-Windows-Deployment` 的 `RunSynchronous` → `cmd /c C:\caihong\spec.cmd`（非跳过姿势下的激活路径；R6 姿势下不执行）
- bake.cmd 内容（首登加固，CI 现有 staging 保留）：测试证书入 Root/TrustedPublisher、caihongkeys 内核服务（demand→system）、bcdedit bootstatuspolicy ignoreallfailures + recoveryenabled No、Compact OS once（2-5 分钟，首登看似卡住属正常）、NetFx3 离线 enable、CaiHongLoop onstart 任务 + 立即跑一轮 recon

### 3.4 SAM Administrator 预激活（可选冗余保险）
- 主路径 = oc.cmd 活体 `net user`（v1 #66 已证）。保险路径 = bake 层离线清 RID500 用户 F 值数据 +0x38 flags 的 0x4 disable 位（同尺寸 1 字节编辑；SAM 基线须干净 seq1==seq2）
- 本次实机未采用（活体路径已足够）

### 3.5 Specialize.xml 剥离
- 不烘入含 SpBcd runSynchronous 专项的 specialize unattend（或烘入前剥除该专项块）
- 实机验证姿势：20007B nospbcd 版（md5 `15C6439E64A1C23CA232BE470BF70C9B`）； specialize 跳走后该文件不被读取，剥离为防回归

### 3.6 ESP 姿势
- `sources\boot.wim` → `boot.wim.hold`（摘 WinPE 兜底掩体；本次 hold 件 1,010,360,750B）
- **BCD 不动**：default=`{7605273d-fd4f-11f1-8f88-b025aa7c651f}`（win11 条目），设备元素引用卷 GUID `REDACTED_GUID_WINDOWS_PART` + 磁盘 GUID `REDACTED_GUID_DISK`；功能验证 = 实机 5 连 bootmgr→winload 交接成功
- EFI\CAIHONG\ SimpleInit 选择器保留（已知行为：每启动固件把请求页默认切 Android，Windows 需选择器手选；3 秒选择器窗口）

### 3.7 卷布局备注（本次实测）
- 卷根 = C:\ 本体（Windows/Users/Program Files/caihong/hiberfil.sys 直接在根）；config = `C:\Windows\System32\config`
- hiberfil.sys 存在（媒体捕获带入）；bake 可选剥除以省空间，无功能影响

## 4. bake 后验证门（CI 可自动化）

1. 卷 SYSTEM md5 == bake 产物记录值（本次 `5FF4FA183FEB5CC49BAEEDA6E7FC5939`）
2. hive 值扫描：GenState=7 / setup.exe=3 / OOBEInProgress=0 / SystemSetupInProgress=0 / CmdLine=`cmd /c C:\oc.cmd`
3. 卷根存在 oc.cmd（md5 `F5298E39BAA1F3B8754165792A66EEE4`）；`C:\caihong\` 全套 staged（spec/bake/loop.cmd + keys\ + netfx3\ + stage3\）
4. unattend 双份 2150B 在 Panther 与 Sysprep；Specialize.xml 不存在（或已剥 SpBcd）
5. ESP：`sources\boot.wim.hold` 存在且 `sources\boot.wim` 不存在；BCD 引用 GUID 与卷 GPT 一致
6. 记录全部 md5 进构建清单

## 5. 实机首启验收协议

1. **冷断电 30 秒**（UFS 余量复位，对抗体核带偶发挂死）→ 开机 → 固件选择器选 Windows
2. 预期序列：
   - 固件环 → `[KEP] Winload .text Memory Range` → **内核带**（硬币区：挂死则冷断电重试，历史 2/4；连续两次挂死 = 升级固件线，见 §6）
   - 带过 → setup 决策点执行 CmdLine → **oc.cmd 无声运行 30-60 秒（屏幕可能全黑，属预期）→ 自动重启一次（设计内）**
   - 二启 → 决策键已清 → winlogon 自动登录 Administrator → FirstLogonCommands bake.cmd（compact 2-5 分钟，桌面看似卡住属正常）→ **桌面**
3. 验收证据：`C:\oc.log`（net_rc=0 / oc_done）、`C:\caihong\bake.log`、事件日志、桌面截图
4. 失败模式处置：
   - 内核带挂死（零日志）→ 冷断电重试
   - 对话框/PE → 检查 §4 门 2/5（状态机或 ESP 姿势回退）
   - 登录界面而非自动登录 → 检查 oc.cmd 是否执行（C:\oc.log）与 Winlogon 值

## 6. 已知余量与后续线

- **内核带偶发挂死** = UFS/SMMU 余量类慢性（v1 工作期同款；本次 2 过 2 挂后冷启动重试通过）。确定性修复在固件侧：EBS/handoff 迭代线（仓库侧工程，非 bake 层）
- **非回归证据锚点**（防后续误判）：当前合体固件环 vs v1 工作期环 128，内存图/MAT/SMMU stash/UFS HC 寄存器逐字一致；[5c] 末 flags nibble 0x7（现）vs 0xF（v1 好期）= Sec 阶段 CB0 可读性差异，非挂死类
- **固件日志纪律**：RAM 环 24KB 满后冻结；KEP 后打印永不落盘，不能凭日志缺行断定代码没跑

## 7. 证据锚点（本次会话）

- 分区：esp=sda15 / msr=sda16 / windows=sda17（160,694,272,000B）；windows GUID `REDACTED_GUID_WINDOWS_PART`；disk GUID `REDACTED_GUID_DISK`；ESP GUID `REDACTED_GUID_ESP`
- 关键 md5：SYSTEM.r6b `5FF4FA183FEB5CC49BAEEDA6E7FC5939` / oc.cmd `F5298E39BAA1F3B8754165792A66EEE4` / Specialize.nospbcd `15C6439E64A1C23CA232BE470BF70C9B` / ESP BCD `74B7BA3A07FC5815C5461036AF0B1D24`（20480B，R-era 快照 `751085205BD51D9951CF4361A8A8A5A0`，12 字节良性 delta = seq 提交+根键时间戳+两处小数据）
- hive 值扫描纪律：inline DWORD 在 vk+8；REG_SZ 数据格 = 独立数据细胞（vk+8 datalen / vk+12 dataoff，dataoff 相对首 hbin 0x1000）
- 启动史：boot#1 对话框（SpBcd 败）→ boot#2 windeploy 两轮+LOG 回放吃补丁（0x8030000C）→ boot#3 脏 hive 摘 LOG（0xc000014c）→ boot#4 干净 hive 转完圈黑屏 → boot#5 日志复位转圈卡死（#4/#5 卷零写入 = 内核带死亡）→ R6 首启冷断电后进桌面
- 设备端备份（/data/local/tmp/）：SYSTEM.hiv.orig-v1 / SYSTEM.hiv.r4.bak / SYSTEM.hiv.r6b / Specialize.xml.orig-v1 / oc.cmd 等

## 8. CI 集成检查单（加到 ISO/winimg 构建的步骤序）

1. apply install.wim 到 windows 分区（现有流程不变）
2. **hive 状态机归一 + CmdLine 改写**（§3.1，干净基线上做）
3. **staged oc.cmd 到卷根**（§3.2）+ 现有 caihong\ staging 复核（§3.3）
4. **unattend 双份**到位（§3.3）
5. **Specialize.xml SpBcd 剥离**（§3.5）
6. **ESP**：格式化 + 播种（现有）+ boot.wim→hold（§3.6）
7. （可选）SAM Administrator 预激活（§3.4）
8. 跑 §4 验证门全绿 → 封盘
9. 实机验收按 §5 协议；记录首启结果进构建清单

---

*本文档 = 2026-12-25 实机会话 R6 净解留档。后续并入 ISO 构建时按 §8 落地；winimg v2 刻录模型裁定（2026-12-24 用户拍板）为本规范的上游布局约定。*
