# 合并镜像 → Windows 桌面全程留档（winimg R1–R6，2026-12-25 会话）

- **会话**：主对话（caihong-woa Windows 首启调试弧）
- **设备**：OnePlus Pad Pro / OPD2513 / SM8650(pineapple) / serial REDACTED_SERIAL / KSU root
- **目标**：CI 合并镜像 winimg-20261225-0c84d55 在该设备首次进入 Windows 桌面 —— **已达成（2026-12-25）**
- **关联文档**：净解 bake 规范 `winimg-R6-bake-netfix-2026-12-25.md`（ISO 构建集成用）；本篇 = 全程事实留档

---

## 0. 元信息与谱系

- 本地仓库 `主对话\仓库\caihong-UEFI` HEAD = `04c8b93`（"docs(PROJECT-STATE): winimg pipeline first full green closure run 51742857000"；其父 `0c84d55` = winbuild f2fs 修复，CI 产物名 winimg-20261225-**0c84d55** 即源于此 commit）
- UEFI 源构建：build-uefi run **51607664794**（head `1e7fcc7`，2026-12-24 构建）
- 合体 FD：run **51776959844**（2026-12-25，基于 04c8b93）
- 分区布局（实测 GPT）：esp=**sda15** / msr=sda16 / windows=**sda17**（160,694,272,000 B）
  - windows 分区 GUID `REDACTED_GUID_WINDOWS_PART`；disk GUID `REDACTED_GUID_DISK`；ESP GUID `REDACTED_GUID_ESP`
- 设备物理：MemTotal 15,894,320 kB（两段：低段 ~2GB + 高段 0x880000000–0xC00000000 14GB）；UEFI RTC 冻 2024-04-01（卷内日志日期全为 2024-04-01 属已知现象）；固件选择器每启动把请求页默认切 Android（Windows 需 3 秒选择器窗口手选）——已知行为非缺陷

## 1. 起点：合体镜像刷写闭环

- sda17 sparseflash 直写 Windows 镜像 + 三重验证（boot sector sha256 `5809574f…` 双侧一致等）
- ESP（sda15）格式化 + 播种 145 文件（bootmgr.efi、boot.wim、BCD、SimpleInit 选择器、证书目录等）
- 刷后设备停放安卓，adb 在线
- **boot#1 = 对话框**："Windows 安装程序无法将 Windows 配置为在此计算机的硬件上运行"

## 2. 诊断弧（按启动轮次）

### boot#1 → 引导链分析
- BCD 全元素解析：default=`{7605273d-fd4f-11f1-8f88-b025aa7c651f}`（win11 条目，bootmgr 元素 23000003 单引用指向它）；设备元素 11000001 内二进制含分区 GUID `REDACTED_GUID_WINDOWS_PART…` + 磁盘 GUID `REDACTED_GUID_DISK…` 与当前 GPT 一致
- **stale-GUID 重定向论死亡**：旧 GPT 解析 == 新 GPT（gpt4k.bin.old 实含当前 GUID），设备引用一直正确，BCD 无需改
- 根因定性（三角验证）：① 镜像烘入 Specialize.xml（21099B，37 个 imaging 块）含 **SpBcd 专项**（对新 ESP 分区 GUID 重烘焙 BCD 的 bcdedit 调用）② 卷内 SYSTEM hive 污染（GeneralizationState=6 / ChildCompletion\setup.exe=1 / OOBEInProgress=1 / SystemSetupInProgress=1 = 媒体捕获态）③ ESP boot.wim = WinPE 兜底掩体（掩盖真实失败）

### R1 推送 → boot#2（windeploy 两轮，LOG 回放吃补丁）
- 推送：Specialize.xml.nospbcd（20007B，SpBcd=0，imaging 37/37 平衡，md5 `15C6439E64A1C23CA232BE470BF70C9B`）+ SYSTEM.hiv.fixed（原基线 + 4 DWORD inline）+ ESP `sources\boot.wim`→`boot.wim.hold`
- boot#2：windeploy 跑起来（GC 日志增长）→ hive 被 SYSTEM.LOG 回放打回 6/1 → windeploy pass2 以 **0x8030000C**（invalid state）退出
- evtx 取证：setup.exe 深跑 90 秒（Appx ActivationStore 事务、SCM 7045、Edge/Defender 服务安装）；但主 Panther 日志零增长、GC 只两轮 → **setup.exe 文件日志通道坏**
- `Panther\setupinfo` 黑板 8448B 近全零（仅 DRBKLBSM 头）= **queue-lost 类**（v1 #65 同款）→ specialize 完成路径结构性坏死，不可修

### R3 → boot#3（脏 hive 摘 LOG = 0xc000014c）
- 再推 fixed1 + 摘除 SYSTEM.LOG1/LOG2 → winload 拒载脏 hive 无日志 → **0xc000014c** 恢复页
- 教训制度化：脏 hive（seq1≠seq2）+ LOG 在场 = 回放吃补丁；脏 hive 摘 LOG = 拒载；**只在干净 hive（seq1==seq2）上做 inline 编辑**

### R4 → boot#4（转完圈黑屏）
- 构建 r4 = boot#2 后 LOG 回放自洽的干净基线 r2（seq 279/279）+ 4 DWORD（GenState=4/setup.exe=0/OOBE=0/SysSetup=0；md5 `654E3201E1E659538479D681FEB5F44D`）
- boot#4：转圈完成 → 黑屏。**卷零写入**（hive seq 不变、evtx/Panther/GC/ntbtlog 零增长）

### R5 → boot#5（转圈卡死）
- LOG 名复位（干净 hive + LOG 任意 = 安全，R4/R5 实证）
- boot#5：转圈卡死，同样零写入
- **死亡带定位**：KEP（winload .text）之后、EventLog 服务之前 = 内核带；零日志 = 死亡发生在任何 Windows 侧日志通道建立前

### boot#4/#5 统一取证结论
- 4 次带测试 2 过 2 挂 = 偶发硬币；v1 工作期同款 UFS Target Failure 噪声 = UFS/SMMU 余量类慢性
- 镜像侧无确定性净解（storufs 补丁臂不可用、removememory 已死、触摸理论不可绑定）→ 转向"绕过 specialize + 首启命令姿势" + 接受带硬币（冷断电重试管理）

## 3. UEFI 判定（用户问"是不是 UEFI 的问题"）

- **环对照**：当前合体环（esp3）vs v1 工作期好环（caihong-log-128）
  - 内存图（Memory Allocation 列表）同构；MAT PRESENT + RTB 9 张 cfg 表（含 ACPI20/MAT）一致；RAM conv=3/maxfree=3/free A=0x816E0000 一致
  - SMMU Sec stash（[5c]）PRE/POST 全字段一致（PRE valid=6/SIDs 含 0x60、POST valid=2、UFS=0x0 翻译态、BYPASSED=0/KEPT=0）
  - UFS HC @0x01D84000 寄存器逐字一致（CAP=0xF5C7031F、0x20E0031F、VER=0x400、…HCS=0x10F…）
  - 唯一差异：[5c] 段末 flags nibble **0x7（现）vs 0xF（v1 好期）** = Sec 阶段 ABL CB0 可读性（TTBR0hi 可读位），非挂死类字段
- **结论：非 UEFI 回归**。合体 FD 谱系：build-uefi run 51607664794@`1e7fcc7`（12-24）→ 合体 run 51776959844（12-25）

## 4. 死路清单（离线证伪，留作防回归）

| 理论 | 证伪依据 |
|---|---|
| BCD 旧 GUID 重定向 | 旧 GPT 解析 == 新 GPT；设备引用一直正确 |
| 触摸驱动挂死（用户提议） | 卷内无 SPI 控制器驱动（spldr/qcspi 缺，DriverStore 仅 hidspi_km+qci2c_i）；SSDT input 节点绑不上总线驱动 |
| storufs 补丁臂 | 卷内 storufs.sys（md5 F46A9AF9… = inbox 原件）零个 `blr x8` 指令，v1 配方不适用；Guard-2 早退属 iter3.13 起设计 |
| removememory | v1 #42-43 已证 2GB 残窗 LTSC 到不了 storport；高段必须保留 |
| smmu.sys 缺失 = 回归点 | 镜像属性（卷+ntbtlog 双证无）；v1 工作期同样无 smmu.sys 且桌面达成 |
| 脏 hive + LOG 在场 inline 编辑 | LOG 回放吃补丁（R1） |
| 脏 hive 摘 LOG | winload 拒载 0xc000014c（R3） |

## 5. R6 净解（v1 #66 姿势复刻，PROJECT-STATE #66/#67 为机制证据）

### 设计推导
- specialize queue-lost 不可修 → **整体跳过**：GenState=7 + ChildCompletion\setup.exe=3（v1 #65 姿势）
- v1 #66 机制：`Setup\CmdLine` 值 = setup 决策点执行的命令；把 `oobe\windeploy.exe`(38B UTF-16) 改为 `cmd /c C:\oc.cmd`(34B) → 决策点执行 oc.cmd 而非 OOBE 启动
- oc.cmd 活体完成：net user 激活 Administrator + 写 Winlogon 自动登录四件套（含 DefaultDomainName=%COMPUTERNAME%，兜 unattend 缺项）+ 清 Setup 决策键防重放 + 自动重启
- 二启：决策键已清 → winlogon 自动登录 → FirstLogonCommands(bake.cmd) 加固 → 桌面
- SAM 离线预激活 = 可选冗余保险（本次因 regf 行走受阻未采用；活体 net user 已覆盖，v1 同款）

### 构建与门控
- r6 = r2 干净基线 + 4 DWORD（GenState 4→7 @0x33eaf4、setup.exe 0→3 @0x778f34、OOBE@0x33e704=0、SysSetup@0x33e8dc=0；seq 279/279 不变；md5 `480D0731EFC800B489B9F5BC6FB2C16A`）
- r6b = r6 + CmdLine 改写（vk cell 0x33e678 / 数据格 0x33e698；38B 格内 UTF-16 改写+零 pad；datalen 38→34；diff 19 字节全在 CmdLine 区域；md5 `5FF4FA183FEB5CC49BAEEDA6E7FC5939`）
- oc.cmd（1288B，md5 `F5298E39BAA1F3B8754165792A66EEE4`）

### 推送与预检插曲
- 预检实证修正：卷根 = C:\ 本体（Windows/Users/caihong/hiberfil.sys 直接在根；config = `Windows\System32\config`）；Specialize.xml 已不在卷上（boot#2 的 setup 消费掉，对 R6 无影响）
- ESP BCD md5 `74B7BA3A07FC5815C5461036AF0B1D24` vs R-era `751085205BD51D9951CF4361A8A8A5A0` = 12 字节良性 delta（seq 0x97→0xa6 干净提交 + 根键时间戳 + 两处小数据）；5 连 bootmgr→winload 交接功能验证 → BCD 不动
- 推送：ntfsfix -d → rw ntfs-3g(big_writes) → r4 备份（设备端 SYSTEM.hiv.r4.bak）→ 换 r6b hive + 卷根 oc.cmd → 双 md5 门 → sync → lazy umount

## 6. 桌面达成

- 协议：冷断电 30 秒（UFS 余量复位）→ 选择器选 Windows
- 序列：固件环 → KEP → 内核带（本次通过）→ 决策点执行 CmdLine → oc.cmd 无声 30-60 秒（屏幕全黑属预期）→ 自动重启（设计内）→ 二启自动登录 Administrator → bake.cmd（compact 2-5 分钟看似卡住=正常）→ **桌面（2026-12-25）**

## 7. 工件清单

### PC 侧（`D:\agent工作区\产物\flash\recon\`）
- `newwin\`：bcd_now.bin、Specialize.xml(21099)/.nospbcd(20007)、SYSTEM.hiv 原件/.fixed/.r4/.r6/.r6b、unattend.xml、Sysprep_autounattend.xml、spec.cmd、bake.cmd、loop.cmd、setupact.log、setuperr.log、setupinfo(8448B)、State.ini、bootmanifest.toml、simpleinit.uefi.cfg、caihong-log-128/129.txt
- `newwin2\`：SYSTEM.hiv.r2、ntbtlog.txt、UnattendGC\、gc\（windeploy 两轮日志）
- `newwin3\`：System.evtx(1,118,208B)、ntbtlog.txt、storufs.sys(125,944B)、setupinfo.r5、SAM.hiv(65,536B)、SECURITY.hiv、BCD.esp-now(20480B)
- `esp2/esp3_caihong-log.txt`：合体环日志（18,138B）
- 留档文档：`winimg-R6-bake-netfix-2026-12-25.md`（bake 规范）、本篇

### 设备侧（/data/local/tmp/）
- 备份：SYSTEM.hiv.orig-v1 / SYSTEM.hiv.fixed / SYSTEM.hiv.r3dirty.bak / SYSTEM.hiv.r4 / SYSTEM.hiv.r4.bak / SYSTEM.hiv.r6b / Specialize.xml{.orig,.orig-v1,.nospbcd} / Specialize.fixed.xml / oc.cmd
- 挂载点（须保持干净）：winro2 / winrw / espro2

### 卷/ESP 最终状态
- sda17：SYSTEM=r6b（md5 5FF4FA18…）、卷根 oc.cmd、caihong\{spec,bake,loop}.cmd+keys\+netfx3\+stage3\、unattend.xml×2（2150B，Panther+Sysprep）、Specialize.xml 不存在、hiberfil.sys 存在（可剥离）
- ESP：sources\boot.wim.hold（1,010,360,750B，无 boot.wim）、BCD 功能完好、EFI\CAIHONG\ SimpleInit 选择器 + bootmanifest.toml、根 bootmgr.efi + simpleinit.uefi.cfg + caihong-log.txt

## 8. 未尽事项

1. **内核带偶发挂死**（2/4 硬币）= UFS/SMMU 余量类慢性 → 确定性修复在固件侧 EBS/handoff 迭代线（仓库工程，非 bake 层）
2. **CI bake 集成**：按 bake 规范 §8 检查单并入 winimg/ISO 构建（hive 手术 + oc.cmd staging + unattend 双份 + SpBcd 剥离 + ESP hold + 验证门）
3. **仓库欠账**：fastboot 32 位支持、gptwrite 守卫、merge.ps1 cosmetic bug（历史遗留）
4. **记忆库占用 92%（9437/10240）** → 建议跑 tidy-up 瘦身
5. 设备端 C:\oc.log / C:\caihong\bake.log 可作首启验收证据回捞（可选）

## 9. 可复用纪律（教训）

- hive 手术只在干净基线（seq1==seq2）做；LOG 在场必回放、摘 LOG 必拒载
- regf 单元偏移相对首 hbin（base 0x1000）；SAM 根节点无名、子键表格式 li/lf/lh 须全支持
- NTFS-3g 挂载大小写敏感（路径用精确大小写）；ESP=FAT32 用 vfat 挂载非 ntfs-3g
- rw 挂载前必 ntfsfix -d；FUSE 排他用 `umount -l`
- PS 嵌套引号吃管道（su -c 用单引号外层+设备内双引号）；adb push/pull 中文路径可行
- 固件日志 RAM 环 24KB 满后冻结；KEP 后打印永不落盘，不能凭日志缺行断定代码没跑
- 预检门先于写入（本次 Specialize.xml 路径预检拦截了错误假设）；md5 双端门是推送闭环的底线

---

*留档范围：从合体镜像刷写（run 51776959844）到实机进入 Windows 桌面的完整 R1–R6 弧。事实源 = 本会话逐轮工具输出；关键 md5/偏移/run 编号如上。*
