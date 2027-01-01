# scripts/stage3-drivers/touch — caihongtouch 触摸线状态

> 建立：2026-12-25（分对话触摸全链路调研 + 预工作批）。事实源：`docs/input-device-analysis.md`、`docs/gpu-multisystem-plan.md` §4.1、`docs/PROJECT-STATE.md` #105–#107、info 仓 evidence/77/78。

## 当前形态（一句话）

Novatek NT36532（in-cell，物理总线 SPI0/QUP1-SE4 @0x00A90000）→ **TLMM GPIO48-51 bit-bang SPI 运输层**（不碰 GCC/SE4/SMMU/DMA——GENI 路线已被 XPU 墙 + 900E 三连证伪）→ 4ms 轮询 EVENT_BUF → HID Hybrid-Mode 报告。**UEFI 侧零改动**（bit-bang 不需要 SE4 上电）。

## 版本状态机

| 版本 | 状态 | 内容 |
|---|---|---|
| 1.0.0.x | 已证伪 | GENI SE4 + GCC 投票路线（900E×2，XPU 墙） |
| 1.1.0.0 | 已证伪（根因非 XPU） | 纯 TLMM bit-bang，但 pin 页基址错误 `0x0F030000`（全局 tile） |
| 1.2.0.0 | 现役（探针 T0'） | pin 页 `0x0F130000` 修复 + `bb t1..t10` 逐写标记 + CFG/IO 读回；**bring-up 线程从未启动 = 纯探针** |
| 1.3.0.0 | 预工作 staging（本批） | T1 线程启动基础设施（`TOUCH_T1_LAUNCH` 编译门控，默认 0 = 探针行为不变）+ `SeReinit` sclkDiv 真实化 + `SpiErrors` 计数 + GENI 时代死常数/死字段清除 + 启动失败路径 StopFlag 兜底（PW-1）；R3 批：Lenovo 补丁 9 充电抗扰门控移植（`TOUCH_T1_NOISE` 默认 0）+ WDT/ESD 连续帧阈值 + id=30 帧跳过计数 + 自适应空闲轮询 + ~60s 健康行 + 电源回调实际注册（PW-9）+ DisplayOff 映射修复（st==2）+ 0x69 复位警示；批 3：启动充电 `OnAc` 状态自洽 + 健康行 `ac=` 字段 + `build.bat` T1 负检查（门控=0 机器证明）；见下 |
| 1.4.0.0 | touch-enrich staging（`分对话/预工作/touch-enrich/`，**未应用**） | P3 对拍修复（ungated，T1 线程内 dormant）：**帧级 id=30 状态帧跳过**（修 v1.3.0.0 继承的 mass-release 缺陷——整帧 DATA_PROTOCOL 状态帧按块跳过时解析成「全槽抬起」）+ id=31/0xFF 正常抬手通道重分类 + 电荷命令 2 字节形 `{0x53/0x51,0x00}` + rb==0x00 完成轮询（补丁 9 ①）+ eng/bl-reset 时序 10/5ms 对齐（sheng/Linux/参考共识）+ 下载失败只读诊断（BLD-CRC 标志 0x1FB533 + 金值/结果 CRC + SRAM 三窗回读）+ fwinfo pid 提取；富化（全门控默认 0，见下节门控表）：`TOUCH_RICH_REPORT` 屏键(id4)+笔(id5) 收集层 + 变长报告队列/IOCTL 长度联动、`TOUCH_T1_PEN` 被动笔块解析（pt[66..79] 双源假设形）+ 首 3 样取证、`TOUCH_T1_DOZE` 0xBF 下载尾序 + 3s 轻 doze 重发 + 唤醒后查、`TOUCH_T1_SLEEP` 显示关深睡 0x11 + 显示开重刷唤醒链；仲裁依据=`分对话/调研/touch/NT36532E-PROTOCOL-CROSSCHECK-2026-12-25.md` |
| 1.4.0.1 | WinPE ESP live-package probe | T0' gate 保持 0；日志首行增加 `T0 build v1.4.0.1 live-package probe` 指纹，用于证明实际加载的是 ESP 外部包而不是 WIM 旧烘入件。配套 `pe-touch-boot.cmd` / `pe-touch-live.ps1` / `pe-touch-watch.ps1` 实现一次 WIM 引导、后续仅替换 ESP 小包。 |
| 1.4.0.2 | T1 真机验证批 | 2026-12-28 真机 T0' 三判据通过（`bb t9` + 非全 FF raw id + `T0 chipid ok=1`；CI run 52307218076，ESP live 包指纹确认）后把 `TOUCH_T1_LAUNCH` 翻到 1；启动 `TouchThread`、固件下载与 4ms 坐标轮询。日志首行改为 `T1 build v1.4.0.2 live-package enabled`，其余噪声/doze/笔/富化门控保持 0。 |
| 1.4.0.3 | T1 生命周期修复批 | 真机在 WinPE live 更新阶段报 `0xCE DRIVER_UNLOADED_WITHOUT_CANCELLING_PENDING_OPERATIONS`（`caihongtouch.sys`）。本版移除带 `AddDevice` 的 PnP minidriver 上错误的空 `DriverUnload`；以 I/O cancel lock + 设备锁串行化挂起 HID read 的取消/完成所有权，计数到最终 `IofCompleteRequest` 才置排空事件；STOP/REMOVE 拒绝新 read，START 重置 `StopFlag`/`Removing`；`DEACTIVATE` 主动取消挂起 read。live 脚本改为先 `pnputil /disable-device ACPI\NVT36532\0`，确认停用后才无 `/force` 地卸旧包并 `enable-device`，删除危险的活跃态 `sc stop`。首次部署后补 harness v2：`Invoke-Capture` 直接驱动 .NET `Process` 获取可靠整数退出码，避免 WinPE 下 `Start-Process -PassThru` 返回空 `ExitCode` 导致成功停用后误 ABORT。 |
| 1.4.0.4 | 0x1E 持久日志诊断批 | harness v2 真正安装 v1.4.0.3 后，真机在 enable 阶段报 `0x1E KMODE_EXCEPTION_NOT_HANDLED`（`caihongtouch.sys`）；旧 watcher 在 enable 之后才启动，RAM 日志又随 bugcheck 丢失，ESP 未留下故障现场。本版由 live 脚本把 `\??\<ESP>\caihong\touch-live\driver-live.txt` 写入服务注册表 `LogPath`，驱动在 PASSIVE 级每次 flush 时直接覆盖写 ESP 并 `ZwFlushBuffersFile`；日志追加/快照用设备锁与同步事件串行化。T1 路径新增线程入口、`SeReinit`、reset、chip-id、固件解析计数、每区 `bin/sram/size`、SRAM 写完、auto-copy、boot-ready、reset-state、fwinfo 标记。harness 的 `run.txt` 改用 write-through + `Flush(true)`；RAM watcher 在 `enable-device` 前启动并缩到 10 ms，仍保留编号快照。 |
| 1.4.0.5 | 线程对象类型修正批 | v1.4.0.4 的 ESP 日志在 `T1 thread launch=0xC0000024` 给出 `STATUS_OBJECT_TYPE_MISMATCH`。WDK 声明是 `extern POBJECT_TYPE *PsThreadType`，反汇编证实旧调用只从导入槽取到 `PsThreadType` 变量地址，少了一层解引用；本版把声明改为 `POBJECT_TYPE *`，调用改传 `*PsThreadType`。同时增加 `ThreadDone` 通知事件：线程入口失败和正常退出均置位，`TouchStopHw` 及“创建成功但对象引用失败”的路径先等待线程结束，再释放对象或解除 MMIO 映射。日志指纹升为 `v1.4.0.5`。 |
| 1.4.0.6 | 下载后 0x1E 分段定位批 | v1.4.0.5 真机日志确认 `T1 thread launch=0x00000000`、`SeReinit ok`、固件下载与 `T1 dl fwinfo ok` 全部成功并打印 `NT36532 OK`，随后仍报 `0x1E KMODE_EXCEPTION_NOT_HANDLED`（`caihongtouch.sys`）。本版在 `NT36532 OK` 后先落 `T1 loop enter`，首 3 轮逐阶段落盘 `iter begin/end`、`timer begin/done`、`delay begin/done`、`read begin/ret`、`csum ret` 与首次 `push begin/done`，并在 10/25/100/250/500/1000/1250/1251/1500/2000/5000/10000/15000 轮追加检查点；`TouchInternalIoctl` 外层用无锁计数记录 HIDCLASS 进入/完成的 IOCTL 数、最后 code、输出长度与最大挂起 read 数，随轮询检查点写入持久日志。真实 `hidusb.sys` 反汇编已复核 `IRP.UserBuffer=+0x70`、`IRP.CurrentStackLocation=+0xB8` 与本驱动自制头一致。 |
| 1.4.0.7 | 首轮边界定位批 | v1.4.0.6 真机日志确认固件下载成功并新增落盘 `T1 loop enter`，但在第一条 `T1 iter=0001` 之前仍触发 `0x1E`。本版去掉 `TouchInternalIoctl` 在 `IofCompleteRequest` 返回后再更新 `HidFinished` 的访问；保留调用前无锁 `HidEntered/HidLastCode/HidLastOutLen` 快照。循环入口新增 `T1 loop body`、`T1 post-inc`、`T1 post-diag`、固定首行前缀 `T1 iter=0001 begin`、完整首轮行后的 `T1 iter=0001 committed` 与退出时 `T1 loop exit`，每一处均立即 `ZwFlushBuffersFile`，用于判定 `0x1E` 落在循环条件、计数、诊断分支、字段读取还是日志落盘。 |
| 1.4.0.8 | 停止/清理边界定位批 | v1.4.0.7 真机日志在 `T1 loop enter` 后立即出现 `T1 loop exit`，没有 `T1 loop body`，证明 `StopFlag` 在首次循环判断前已置位，故障落在 `TouchStopHw` 清理阶段，而非 SPI 读取或 HID 报告循环。本版逐项落盘 PnP minor、线程退出三步、`TouchStopHw` 的锁状态/回调注销/线程等待与对象解引用/挂起 IRP 取消与排空/定时器恢复/三次 MMIO 解映射；`TouchCancelAllPendingIrps` 增加取消开始、加锁释放、逐个 complete 前后与退出标记。INF `DriverVer` 同步为 1.4.0.8。 |
| 1.4.0.9–1.4.0.29 |  诊断/稳定性批（表未逐版补） | 依次：0x1E/0xCE 收尾、坐标映射与 mshidkmf 挂起修复（v1.4.0.11）、响应性与 idle-fill（.12/.13）、帧取证/fd-fe 重刷（.14/.15）、INT 门控与退回（.21/.23）、槽位持久化确认（.25）、冻结坐标安全网（.26）、逐帧 wndump（.27）、密集 INT 采样（.28）、1 ms 轮询 + 125 µs 采样（.29，用户确认「很跟手」）。逐版细节见 `docs/PROJECT-STATE.md` §7 #140–#176。 |
| 1.4.0.30 | INT 首帧确认批（上游 issue #2 发现 1） | 上游 ycccx 在 issue #2 记录：v1.4.0.29 的 2 帧 persistence 过滤会把**有效单帧点击**当噪声丢掉（`CandRun[s] < 2` → 没有 `EV tip`，应用收不到 down），且每次触摸首帧都被确认延迟吃掉一帧。本版：**INT 触发的读帧（`readViaInt`）首帧直接确认**（INT 门控已证明有触摸），自由轮询（门控关/无 INT 线）保留 2 帧过滤。日志指纹新增 `intconfirm`；`build.bat` 增 `SYS_HAS_INTCONFIRM_30` 串门。上游其余发现属固件/IC 侧（INT 空帧、快滑前段不上报、中途冻结 ~72 ms）不在驱动侧可修范围。 |
| 1.4.0.31 | 诊断扩容 + INT 空帧页重选重读（上游 issue #2 发现 2 新杠杆） | v1.4.0.30 真机日志（`driver-live.txt` 155 KB / 2835 行，48 个触点窗 + 13 次 `int nodata`）里所有日志帽都打满（`EV tip`/`susp first`/`int data` 停在 48/24），会话后半段盲；本版把帽抬高（EV 192、susp 160、int data 64、nodata 64、wndump 24 窗、gate 192、hold-refresh 64、FWmax 48、multi 32），并在 **INT 触发但帧全 FF** 时新增「重选 EVENT_BUF 页 + 3 ms 后再读一次」（计数 `rs=<try>/<ok>` 进健康行）。上游发现 1 的修复（v1.4.0.30 首帧确认）在本轮日志生效：`pd=0000`、`oor=0000` 无丢帧。 |
| 1.4.0.32 | 非阻塞 INT 门控 rearm（v1.4.0.31 真机日志的漏点真凶） | v1.4.0.31 会话（`driver-live.txt` 158 KB）里：50 次 `DU` 单击 + 12 组 `int nodata`，但**两次点击间隔只有 ~0.13 s**；每次触摸后门控要等 30 次空闲读 + `NvtArmIntGate` 的 8×`DelayMs(5)` 多数票（约 70 ms 盲区），快速连点时第二击常常落进盲区，连日志都不留。本版把多数票改成**每轮采样一次、8 轮摊开**（读帧不中断），空闲 rearm 阈值 30→12 读，盲区降到 ~20 ms；`arm abort (not idle)` 计数进 `ArmRetries`，门控日志加 `nb=1`。上版页重选重试 `rs=010/000`（16 次 0 成）确认无效，只留计数。 |
| 1.4.0.33 | 空帧后自由轮询宽限（v1.4.0.32 真机日志的剩余漏点） | v1.4.0.32 会话（123 KB）里 rearm 盲区已消失（松手 17 ms 就 `int gate on … nb=1`，`arm abort` 0），但快连点段 33 次里有 9 次是 `int nodata`（INT 拉高、EVENT_BUF 全 FF），`rs=014/000` 页重选重试仍无效。本版在空帧后开 **12 次读的自由轮询宽限窗**（约 12 ms，远低于 ~36 次空闲读的固件崩溃阈值），若固件稍后把帧写进缓冲而不再拉 INT 也能捞回来；健康行新增 `ng=<reads>/<hits>`。 |
| 1.4.0.34 | rearm 再压缩（最猛连点阵的尾巴） | v1.4.0.33 会话（104 KB）：`ng=0078/000` 宽限窗 0 救回；10 次 `int nodata` 里 9 次在 0–6 ms 内紧跟真帧（固件的「预告脉冲」，不算丢）；坐标步长对账约 2/41 次落空。用户指认丢点集中在**最快连点**段 → 把 rearm 自身再压：空闲计数 `FastIdleRun` 12→**2** 读、多数票 8→**4** 样本（≥2 高即 abort），盲区降到 ~5 ms。 |
| 1.4.0.35 | 日志负载试验（wndump 关、健康行放稀） | v1.4.0.34 会话（65 KB）：23 次落点 + 9 次 `int nodata` = 32 次，用户 20 多次漏约 10 次与 9 次空帧一一对应；12 ms 宽限、页重选重读都救不回（`ng=006C/000`、`rs=009/000`）。本版把循环里最重的日志 IO 关掉：逐帧 `wndump` 停用（cap 24→0）、健康行 2500→12000 tick，用来验证空帧是否与读取时序有关。指纹里是 `nowndump`。 |

## T0' → T1 闸门（硬件验证纪律，勿跳级）

1. 恢复部署（CI 产物 run 51605111921 或重建；`build.bat` -O0 + 源指纹 + 产物字符串自检全 HAS）。
2. 判据（`docs/gpu-multisystem-plan.md` §4.1）：日志到 `bb t9` + `T0 raw:` 非全 FF + `T0 chipid ok=1` = 运输层通。
3. 运输层通后：把 `caihongtouch.c` 的 `TOUCH_T1_LAUNCH` 从 0 翻到 1（`TouchStartHw` 在 chip-id 成功后启动 `TouchThread` = 固件下载闸门 + 坐标轮询），重建 + 版本号随批。**翻转前不得部署**。v1.4.0.1 的 T0' 已于 2026-12-28 真机通过，v1.4.0.2 已按本步骤启用。
4. 死信号定位：`bb t2..t8` 之间死 = pin tile 写被拦 → 转 UEFI 对线指示（DXE 期 TLMM pin mux + EBS 保活）；`t1` 后即死 = 映射问题；三证据通道全空 = 崩溃在驱动代码之前（PnP/ACPI 绑定/HID minidriver 注册阶段，用 `rd.ps1` PE 读出 + setupapi 日志定位）。

## 部署 / 回收

- 装：`puttouch.sh`（C:\caihongtouch\ + 双 Startup `ca.cmd`=ca11.cmd + keys ca11 副本）；ca11.cmd 装前 purge 旧 DriverStore 包（扫 `Windows\INF\oem*.inf` 内容）+ del 旧 sys + `sc delete`。**2026-12-26 起新刷路线**：winimg CI bake 层直接把签名包（sys/inf/cat/cer）烘入镜像 `C:\caihong\touch\`，首启 bake.cmd 执行 bcdedit 硬化+certutil+pnputil（ca11.cmd 语义的 CI 化）——重刷后无需任何设备侧部署脚本，puttouch/ca11 通道退役。
- **2026-12-26 深夜路线 2 变体（构建期离线预绑定，用户裁定）**：bake 层在镜像内直注 R6 已配置系统绑定形态——sys 递 `Windows\System32\drivers\` + SYSTEM hive 直注 `Services\caihongtouch`（Type=1 kernel/Start=3 demand/ErrorControl=1，ImagePath REG_EXPAND_SZ）+ `Enum\ACPI\NVT36532\0` 直引 `Driver=caihongtouch`/`UpperFilters=mshidkmdf`/`MultiportDevice=0`/`ClassGUID={745a17a0-…}`（HIDClass）+ 实证模板字段（Capabilities=48/HardwareID/ConfigFlags=64/ContainerID/Device Parameters，模板 = 真机已枚举记录 boot2 hive 逐值照抄）。**绑定时机 = 首启会话 0 PnP 枚举**（"previously installed"快路径直引，跳过 inf 匹配），早于会话 1 创建死点（#138）；DriverEntry 内 T0' 探针随加载即跑，log 落 `C:\Windows\caihongtouch.log`（**黑屏卷面可取证**）。`C:\caihong\touch\` 4 件 staging + bake.cmd step3 pnputil 保留 = 死点修复后 DriverStore 规范化（幂等更新，直引形态过渡到 DriverStore 形态）。
- 收：`gettouch.sh`（ntfs-3g ro C: 通道 + ESP vfat ro 通道，FAT32 硬崩幸存）。
- 回滚：删双 Startup `ca.cmd`；删 `C:\caihongtouch\`；`pnputil /delete-driver oem* /uninstall /force`；删 `System32\drivers\caihongtouch.sys*`（#107 现成路径）。**预绑定形态**（2026-12-26 深夜起构建态）= `Services\caihongtouch` 键 + `Enum\ACPI\NVT36532\0` 的 Driver/UpperFilters/MultiportDevice/ClassGUID 值——重刷新镜像即整体覆盖；ca11/bake pnputil 规范化后直引被 DriverStore 形态替换（无需手工清除）。
- 证书：**CI 产物自带同包 `caihongtouch-test.cer`**（`sign-package.ps1` 每次构建导出 ephemeral 证书）——部署必须用与 sys 同一次 CI 构建的 cer，不要用本地旧证书配 CI 新 sys（签名不匹配 = 加载失败）。

## WinPE ESP 热包测试（1.4.0.1 起）

每轮用 Dism++ 重做约 967 MB WIM 的等待不在驱动或设备侧，而在重复搬运不变的文件。高速回归改为一次 WIM 引导 + 每轮 ESP 小包：

1. 只做一次：把 CI artifact 中的 `pe-touch-boot.cmd` 放进 WIM 的 `Windows\System32\`，并在 `Windows\System32\winpeshl.ini` 的 `[LaunchApps]`、`wpeinit.exe` 之后加入一行 `%WINDIR%\System32\cmd.exe /c %WINDIR%\System32\caihong-touch-boot.cmd`。引导脚本自己挂载并定位 ESP，再执行 ESP 上的脚本，所以后续无需再改 WIM。
2. 每轮：把同一 CI artifact 的 `caihongtouch.{sys,inf,cat}`、`caihongtouch-test.cer`、`pe-touch-live.ps1`、`pe-touch-watch.ps1` 放到 ESP `\caihong\touch-live\`。`pe-touch-boot.cmd` 是唯一留在 WIM 的引导件。
3. 开机进 WinPE：`pe-touch-live.ps1` 在 RAM 中信任同包证书，先通过 PnP 停用 `ACPI\NVT36532\0`，确认设备已停后才清掉 WIM/WinPE 中旧 `caihongtouch` 包，再 `drvload` + `pnputil /add-driver /install` + `enable-device`，然后把 `pnputil`、`sc`、包哈希写到同目录 `run.txt`。不得在设备仍活跃时执行 `sc stop`、`/delete-driver /force` 或 `/uninstall /force`。
4. 驱动日志三通道：v1.4.0.4 起，live 脚本在 `enable-device` 前将 ESP 的 NT 路径写入服务键 `LogPath`；驱动每次阶段 flush 直接写 `driver-live.txt`，硬崩溃后仍在 FAT。`X:\Windows\caihongtouch.log` 保留作 RAM 回退；隐藏 watcher 也在 enable 前启动，以 10 ms 周期把 RAM 日志变化固化成 `driver-log-NNN.txt`，且自身用 write-through 落盘。v1.4.0.5 起同一条链路用于验证 `T1 thread launch=0x00000000` 与后续固件阶段。
5. 回 Android 后只读挂载 ESP，先看 `run.txt`、`watch-status.txt`、`driver-live.txt` 与最新的 `driver-log-NNN.txt`。T0' 三判据仍是 `bb t9` + `T0 raw` 非全 FF + `T0 chipid ok=1`；v1.4.0.1 已通过并据此启用 v1.4.0.2 的 T1，后续按 `T1 thread launch begin`、固件解析/分区标记、`T1 dl fwinfo`、`T1 health` 与实触报告判读。

判读时先核对 `run.txt` 的 `package sha256` 和驱动日志首行：T0 探针批为 `T0 build v1.4.0.1 live-package probe`，T1 验证批为 `T1 build v1.4.0.2 live-package enabled`，0xCE 修复批为 `T1 build v1.4.0.3 live-package enabled`，0x1E 诊断批为 `T1 build v1.4.0.4 live-package enabled log=esp`，线程对象修正批为 `T1 build v1.4.0.5 live-package enabled log=esp`，下载后定位批为 `T1 build v1.4.0.6 live-package enabled log=esp`，首轮边界定位批为 `T1 build v1.4.0.7 live-package enabled log=esp`，停止清理定位批为 `T1 build v1.4.0.8 live-package enabled log=esp`。若只有旧格式日志或 `log=ram`，说明持久路径没有生效；不能把该轮结果归给新包或把 RAM 日志缺失误判成驱动没执行。

## 已知缺口（按序）

1. T0' 运输层已于 2026-12-28 真机通过（CI run 52307218076 / v1.4.0.1：`bb t9` + 非全 FF raw id + `T0 chipid ok=1`，且新 ESP live 指纹命中）；v1.4.0.2 的 live 更新阶段被空 `DriverUnload` 触发的 0xCE 截断；v1.4.0.3 已消除 0xCE，但实际安装后在 enable 阶段触发 0x1E。v1.4.0.4 的持久日志把故障缩到 `T1 thread launch=0xC0000024`；v1.4.0.5 修正 `*PsThreadType` 并成功跑完 `SeReinit`/固件下载，日志到 `NT36532 OK` 后仍触发 0x1E；v1.4.0.6 已落盘 `T1 loop enter` 但未到首轮快照；v1.4.0.7 的 `T1 loop enter`/`T1 loop exit` 证明循环因 `StopFlag` 被整体跳过；v1.4.0.8 对 PnP 与停止清理逐调用落盘，待真机定位最后成功标记。
2. pen（`touchpanel_pen`/event8，OnePlus Pencil）与屏键（`touchpanel_kpd`）——**v1.4.0.0 富化批 staged**：笔=被动解析器（`TOUCH_T1_PEN`，pt[66..79] 双源假设形）+ stylus 收集层 id5（压感/倾斜/InRange/Tip/Barrel/Eraser 全形）；屏键=keypad 收集层 id4（`TOUCH_RICH_REPORT`）+ 队列/IOCTL 变长联动，**屏键帧 id 形状 = T1 捕获项**（Linux event7=kpd 节点存在但帧格式无本地证据，不伪造解析器——描述符+构造就位，捕获后一行接线）。
3. 充电抗扰主机命令（Lenovo 补丁 9：`EVENT_MAP_HOST_CMD 0x50←0x53/0x51` + `DATA_PROTOCOL (id=30)` 非坐标帧过滤）——**已门控移植入 staging（批 2，`TOUCH_T1_NOISE` 默认 0）**；寄存器 `0x1FB605`/命令语义 T1 通后复测。批 3 闭合启动发送与 `OnAc` 状态自洽（回调不投递初始状态）。
4. Trusted Touch（goodix 节点 qts/pVM 架构，novatek 主 IC 无 qts 属性）休眠中——远期。
5. fw 许可未决：见 `fw/PROVENANCE.md`（#79 待裁定项 ④ 同组）。
6. doze 主机命令——**v1.4.0.0 仲裁闭合**（P3 对拍 §3）：深睡=直接式 `0x11`（Linux nvt_ts suspend 四源权威）；轻 doze=0xBF`{0x01,0x02}` 厂商方言 + doze_delay(120)@0x113718 + 3s 无手指重发 + 唤醒后查（sheng 硬件验证行为学）。机制 staged（`TOUCH_T1_DOZE`；0xBF 方言对 HUAXING fw 适用性=T1 捕获裁定）；深睡链 staged（`TOUCH_T1_SLEEP`，省电 vs 点触唤醒交换已文档化）。
7. 自适应轮询（bring-up 4ms → 活跃 ~8-17ms 对齐 IC 扫描率、空闲降频类 UniXNU 1.5s/帧）——T1 通后调优。
8. 笔/触控板：sheng Focus Pen M80p（Sharky 驱动内，AGPL 机制参照）与 erhai NT36536 压感/倾斜（ErhaiPack 二进制/yzddmr6 macOS 开源端口）为对照源；事件流笔帧入口=DATA_PROTOCOL id=30 帧过滤（Lenovo 补丁 9 同源）。R3 对照：`分对话/调研/touch/TOUCH-SURVEY-R3-2026-12-25.md`。**v1.4.0.0 更新**：笔帧形状双源坐实（参考 ntinternal.c #if-0 块 + erhai NT36536 实测 = frame 字节 65 起 14B：formatId(0x01 坐标/0xFF 无/0xf0 id 帧)/x/y/pressure/tiltX/tiltY/btn1）→ 被动解析器 staged（`TOUCH_T1_PEN`；坐标=面板单位 ×10 进超采样逻辑空间，不翻转 Y——翻转=macOS 朝向特有）；笔扫描使能命令（0xBF 0x7F 子命令，erhai 形状）对 HUAXING fw 未验证 → 不 staged（工厂配置已流式笔帧，Linux touchpanel_pen/event8 活体证据）。
9. R3 批（已入 staging）：Lenovo 补丁 9 充电抗扰（ACDC 跟踪 + HOST_CMD 0x53/0x51，`TOUCH_T1_NOISE` 门控默认 0）+ WDT/ESD 连续帧阈值（0x77×3/0xFD-FE×10 + ACI 0x1FB605←0xA5 门控内）+ 自适应空闲轮询（4→50ms）+ ~60s 健康行 + 电源回调实际注册（PW-9 修复）+ 0x69 复位 LCD 黑屏警示（UniXNU NT36672A RFC）。doze 主机命令 id 仍待 Linux nvt 主源核对（助手 `NvtSendHostCommand` 已备，doze 路径未 staged）。**（v1.4.0.0 富化批注：doze id 仲裁已闭合——见上 #6；本批另修帧级 id=30 跳过缺失（mass-release 类缺陷，v1.3.0.0 继承自移植）与电荷 rb==0x00 轮询缺失，详见 P3 裁定书 §0-3。）**
10. INT 线（GPIO162）评估结论（批 3）：保持轮询模式为**有意选择**——IRQ 化需配置 GIC-700 + TLMM 中断 mux，同属「未验证寄存器面」风险类（GENI/GCC 路线同理被证伪）；工厂 `GpioInt` edge 形状已归档（TB321FU DSDT TSC1 参考）。T1 稳定后若报告延迟不达标再评估（远期 T2）。

## touch-enrich 门控表（v1.4.0.0 富化批，默认全 0）

| 门控 | 默认 | 内容 | 翻转时机（=设备窗口动作） |
|---|---|---|---|
| `TOUCH_RICH_REPORT` | 0 | 屏键(id4)+笔(id5) 顶层 HID 收集层（语义重建，非码抄）+ 变长报告队列/IOCTL 长度联动 | T0' 通后随 T1 评估；纯加性（默认构建描述符逐字节不变——enrich gen 脚本断言机器证明） |
| `TOUCH_T1_PEN` | 0 | 被动笔块解析器（pt[66..79]，erhai 实测/参考 #if-0 块双源形状）+ stylus 报告构造 + 首 3 样取证 | T1 捕获笔帧验证假设后翻（坐标=面板单位 ×10、不翻转 Y） |
| `TOUCH_T1_DOZE` | 0 | 0xBF 下载尾序（scan-mode 0x04/baseline 0x19/doze-delay 120@0x113718/doze 0x01-0x02，完成轮询）+ 3s 无手指轻 doze 重发 + 唤醒后查 | T1 通后；**0xBF 方言对 HUAXING fw 适用性 = T1 捕获裁定项**（piano THP 端口已移除 sheng doze 写 = fw 代数特定行为警示） |
| `TOUCH_T1_SLEEP` | 0 | 显示关深睡 0x11（直接式，Linux nvt_ts suspend 四源权威）+ 显示开重刷唤醒链（Linux resume 形状） | 产品决策：**省电 vs 点触唤醒**（深睡烧掉 MCU fw 状态，唤醒必须重刷；现役 DisplayOff 只停轮询不睡 IC = 点触唤醒保留） |

纪律：翻转 = T0' 运输层真机验证通过后的独立设备窗口动作（同 `TOUCH_T1_LAUNCH` 闸门）；`build.bat` 对 5 个门控字符串负检查（`SYS_MISSING_T1_PEN_SAMPLE_OK`/`T1_DOZE_RESEND_OK`/`T1_DL_TAIL_OK`/`T1_SLEEP_SEND_OK`/`T1_WAKE_REFLASH_OK`）给门控=0 机器证明。

## NOTICE（触摸线第三方参考语义）

- 协议/报告模型参考 = **仅语义重建，无码抄**：`主对话/仓库/nt36532e_win`（MIT，Bingxing Wang / LumiaWoA 遗产——屏键/stylus 收集层形状、报告字节布局、0xBF 命令帧形状）、UniXNU/ShengNovatekTouch（Apache-2.0——寄存器图三态仲裁、下载八阶段、custom-cmd 完成轮询、doze 行为学）、yzddmr6/onepluspad-2pro-macos erhai 触摸（BSD-2-Clause-Patent——笔块 14 字节形状实测）。我方驱动 = 自有 freestanding WDM 实现 + Lenovo TB710FU 遗产 + 上述语义重建（任务书 §5-6 合规姿态）。
- 固件：`fw/FW_NT36532_HUAXING.img` 许可未决（见 `fw/PROVENANCE.md`）；参考仓库 `firmware/*.bin` = Novatek 专有 blob，**不入我方仓**（任务书 §5-5）。
