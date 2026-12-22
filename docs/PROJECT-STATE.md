# caihong WOA · 进度与交接备忘（PROJECT-STATE）

> **用途**：防止对话上下文丢失导致重复摸索。助手在**每次准备做工作汇报之前，必须先更新本文件**（追加，不静默重写历史决策）。
> **维护者**：QwenWork 助手 + 用户。本文件属于 `caihong-woa` 主仓库，随库同步到 GitHub。
> **最后更新**：2026-12-21 夜 CST（**全新总计划 `docs/MASTER-PLAN-2026-12-21.md` 已立**：取代旧阶段计划与旧优先级，任务按类别/一次成功率排序；新增本轮 adb 采集 `docs/device-adb-20261221/`；阶段 2 WinPE 桌面、Windows LTSC 镜像已备未刷、touch 驱动移植、小新 TB710FU 包分析、hwprobe TLMM v1.0.0.4 状态见下）
> **执行口径**：后续执行顺序以 `docs/MASTER-PLAN-2026-12-21.md` 为准；本文件 §4 的旧待办仅作历史索引，不再作为排序依据。

---

## 0. 当前进度速览（以 git / CI 为准，勿信文档里的“未提交”字样）

| 项 | 值 |
|---|---|
| 主仓库 `caihong-woa` HEAD | `a955d7a`（**已推 origin/main**；hwprobe TLMM-only v1.0.0.4；本地与远端同步。本文件随本次汇报另有本地 commit） |
| 证据库 `caihong-woa-info` HEAD | `5b7a05b`（远端已含；本地跟踪引用滞后显示 ahead 2，实际同步） |
| 可见性 | 两库均 **PRIVATE**；`caihong-woa` 转公开需单独确认（决策仍生效：保持私有直到首个可验证 Release） |
| CI | `build-drivers` 最新 run `50811894642` success（head `a955d7a`，caihongprobe v1.0.0.4）；`build-uefi` 最新产物 `Mu-caihong-diagnostic-b4ffd07-DEBUG.img`（2026-12-21 19:06 下载，本机真机启动用） |
| 阶段 | 0 完成；1A 9/9；1B 部分；**阶段 2 已完成：WinPE 桌面（iter3.45 / run#85 / `0b8fe35`，证据 §AV）**；**阶段 3 进行中**：Windows 11 LTSC 镜像已离线备好（`D:\agent工作区\winbuild\windows-ntfs.raw`，42,947,575,808 B，**未刷**，sda17 2026-12-21 实测仍全零）；WinPE 触控驱动 `caihongtouch` 已移植+CI 签名+注入链；ACPI P0 修复/PPTT 已接；**WinPE 只读寄存器探针 `caihongprobe` 迭代至 TLMM-only v1.0.0.4 并已进 boot.wim**；**阶段 4 准备**：小新 TB710FU 同 SoC 资料包全量分析（GPU Adreno750 WDDM 驱动带源码、binds `ACPI\QCOM0750`；音频/蓝牙/相机按用户范围：相机排除、modem 不需要） |
| 证据整理 | 编号 **01→76 已集中到 `evidence/`（80 个）**；`MANIFEST.sha256` 151 条自校验全过 |

一句话：**阶段 2（进 WinPE 桌面）已达成；阶段 3 已起步：完整 Windows LTSC 镜像已离线备好待刷 sda17；当前前沿 = WinPE 只读寄存器探针管线验证（TLMM-only v1.0.0.4 已注入 boot.wim、真机 PE 已启动，待读屏确认），随后按批次加回 SPMI/SE4/GPU 等域，为驱动提供本机实测真值。**

---

## 1. 环境与工具约束（用户交代，务必遵守）

### 1.1 GitHub 网络
- **沙箱与宿主机直连 github.com 都超时**。所有 git/gh 网络命令必须带 `HTTPS_PROXY=http://127.0.0.1:7890`（HTTP 同理）。
- 该代理是**宿主机回环**、`gh` 凭据也在**宿主账户**里 → `ls-remote / fetch / push / gh` **只能在宿主机执行**（沙箱内 127.0.0.1 不是宿主回环）。
- `gh` CLI：`C:\Program Files\GitHub CLI` 下 `gh.exe`（正确路径 `C:\Program Files\GitHub CLI\gh.exe`，v2.108.0），已登录 **ABC9118**（keyring，scopes `repo`/`workflow`/`read:org`/`gist`，token 自动刷新）。
- **git 全局 credential helper 未配置**，且不要改全局配置。推送用一次性助手：
  ```
  git -c 'credential.helper=!"C:/Program Files/GitHub CLI/gh.exe" auth git-credential' -c safe.directory='*' push origin main
  ```
  并加 `GIT_TERMINAL_PROMPT=0`、`export HTTPS_PROXY=http://127.0.0.1:7890`。

### 1.2 Windows 沙箱内跑 git 的坑
- 每个新 shell 的 `HOME`/`USERPROFILE` 会回到 `C:\Users\ABC32`，git 读父目录触发**越界拦截**（`SANDBOX_DIRECTORY_ACCESS_REQUIRED`，blocked path `\??\C:\Users\ABC32`）。
- 解法：把 `HOME`、`USERPROFILE`、`GIT_CONFIG_GLOBAL`、`GIT_CONFIG_SYSTEM` 重定向到工作区内（用一个空配置文件，如 `.git-cfg-empty`），并 `export GIT_CONFIG_COUNT=0` 或显式给 key/value；必要时 `--git-dir`/`-C` 指定。
- `find` / 多命令链 / `git status`（会写 index.lock）易触发拦截 → 拆成单条命令、用绝对路径、加 `--no-optional-locks` 更稳。
- 已封装 `scripts/gitw.sh`（沙箱专用，未入库）：`bash scripts/gitw.sh -C <repo> <git子命令>`。宿主机跑网络命令时**不要**用它（会覆盖宿主 HOME），改用干净环境 + `unset GIT_CONFIG_*`。

### 1.3 工作区布局
- `C:\Users\ABC32\caihong-woa-readonly\` **本身 = `caihong-woa-info`** 工作副本（根目录自带 `.git`，remote 指向 info 库）。
- `...\release-repo\` = 主仓库 `caihong-woa` 工作副本（自带 `.git`，被 info 库 `.gitignore` 排除）。**本文件就在这里的 `docs/`。**
- ~~`...\GitHub仓库克隆\`~~ 曾是 origin 基线只读参考副本，**已于 2026-12-19 删除**（回收站可恢复）。输出目录改为直接写进 `release-repo/` 对应位置。
- 本地只读工作目录还有：`device-readonly/`、`legacy-attachments/`（非编号归档）、`_local-raw/`（未脱敏原件，gitignore）、`caihong-device-tree.tar`（原始含序列号，gitignore）、`caihong-device-tree-redacted.tar`（入库）。
- 本地 ADB：`C:\Users\ABC32\Downloads\tools\adb.exe`（1.0.41 / 36.0.0-13206524），采集时 `u:r:ksu:s0`、Enforcing、`ro.debuggable=0`、`ro.secure=1`、`ro.build.type=user`。

---

## 2. 项目原则与铁律（用户反复强调，不可违背）

1. **硬件证据优先于系统属性**：机型以 DT model/总线证据为准；改写属性 `OPD2513 / OP6547L1` 不作机型依据。
2. **路线**：静态 ACPI 先行 + Mu-Silicium 诊断 UEFI 跟进 + 真机 PE 门控；**并行** Gunyah guest 只读调研；阶段 1B 不锁死二选一。
3. **一切编译走 GitHub Actions**：本地/VM 一律不装 `iasl`、不跑构建；Actions 内用官方源、**不换镜像**（仅下载 Release 资产可用镜像加速）。
4. **只读优先、写操作逐项授权**：不刷 `boot/vendor_boot/dtbo/uefi/vbmeta`、不压缩 `userdata`、不新建 Windows 分区、不无人值守测试 UEFI/Windows（首次真机必须有人值守 + 备 9008/EDL 救砖）。
5. **候选 ≠ 事实**：字段标 `dt-live / dt-candidate / uefi-gate / excluded / evidence-conflict`，禁止把 DT 值直接写成最终 AML。
6. **不同 SoC/GPU 的驱动不搬**：参考仓库只借方法与风险清单，不搬 AML/偏移/驱动。
7. **证据与代码分离 + 脱敏**：原始日志进 info 库并脱敏；发布库只放策展摘要与 CSV 快照。大文件不入库。
8. **编号即证据链**：`evidence/` 里 `01→76` 只追加、**不重排既有编号**；整理只做集中存放与去重。
9. **推送纪律（2026-12-19 起生效，用户明确指示）**：**除必须用 GitHub Actions 的任务（如编译、CI 校验，需推 workflow/触发构建）外，其它一律先不推 GitHub**。本地照常 commit；要推之前先征得用户同意。
10. **汇报格式（用户要求）**：每次汇报必须说清 **①现在做了什么 ②接下来打算做什么**。
11. **Windows 硬件修复优先级（2026-12-19 用户明确）**：**显示 > 触摸 > 蓝牙 > 其它硬件**。理由：无触摸无法配对蓝牙外设；无蓝牙外设进 Windows 后无法输入测试命令。外设约束：最多一把 USB 键盘、**无 USB 鼠标**、USB 能否用未定 → 可用性验证顺序 = 先看到画面（显示）→ 手点（触摸）→ 配蓝牙键盘。具体实施顺序助手可酌情微调，不必完全照搬。

---

## 3. 已确立的硬事实（已冻结，可直接复用）

### 3.1 方法论（最值钱的两条）
- **GIC ID = DT 原始 SPI + 32**：仅适用于 DT `interrupts` 第一单元为 0 的 SPI；已用 UFS(265→297)/USB(133→165)/TSENS1(507→539,641→673)/Gunyah RM(928/929→960/961)/GPU(300→332)/MDSS(83→115) 六处验证。**PPI / MSI / GPIO 不适用**；PCIe MSI 由 ITS 分配（Wi-Fi 为 `ITS-MSI 524288+`）。
- GICR stride `0x40000` 已由 DT 字节闭合（8×0x40000=0x200000），但**仍是 UEFI 层门槛**，未验。

### 3.2 关键资源（详见 docs/acpi-resource-map.md 与 evidence/63,64,65,74）
- SoC SM8650/Pineapple；CPU 2×A520 + 5×A720 + 1×X4（MIDR 0xd80/0xd81/0xd82），MPIDR `0x000…0x700`，`enable-method=psci`。
- GICv3：GICD `0x17100000/0x10000`、GICR `0x17180000/0x200000`、ITS `0x17140000/0x20000`。
- PCIe0 启用（ECAM `0x60100000`），PCIe1 `disabled` 排除；UFS `1d84000.ufshc`；USB `a600000.dwc3`；GPU Adreno 750v2 `3d00000`。
- 面板 `csot_nt36532_2120_3000_dual_dsc_144hz` 3000×2120；触摸 NT36532 SPI；音频 WCD939x + 6×AW882xx；Wi-Fi WCN7850(17CB:1107)/BT5.4。
- 存储 GPT：`sda`≈483 GiB（`sda14 userdata` 457.8 GiB）、`sde`≈3.9 GiB（A/B 槽、`boot_b=sde48`、`dtbo_b=sde52`、`uefi_a/b`、`hyp_a/b`、`pvmfw_a/b`、`vm-bootsys_a/b`）、`sdf` 572 MiB。

---

## 4. 未闭环 / 待办（按优先级）

1. **脱敏链路修复（转公开前必做，优先级最高）**
   - 现状：`caihong-woa/acpi/resource-map.csv` 第 2 行（`/chosen/bootargs`）含**未脱敏真实设备序列号**及 `oplus.avbkeysha256`、`oplusboot.prjname`，已在 GitHub 私有库上。
   - 根因：info 库 `scripts/parse_device_tree.py` 把原始 bootargs 直通写进 CSV。
   - 正确修法：**改脚本对 bootargs 正则脱敏 → 重跑 → 覆盖发布库 CSV**（只手改一行会在下次重跑再泄漏）。如需彻底去历史，考虑改写 `4447d76` 之后相关 blob。
2. **`.gitattributes` + 行尾归一**：info 库补 `* text=auto eol=lf` + 二进制标记，根治未来 LF/CRLF 漂移（本轮只重算了 MANIFEST，未 renormalize，避免大改）。
3. **当前前沿（2026-12-21 夜）：WinPE 只读探针管线验证 + 完整 Windows 首启准备**
   - 已达成（阶段 2）：iter3.41 bounce（UFS DMA <4GB）→ iter3.42 ACTLR errata=0 → iter3.43 gFdtTableGuid → iter3.44 MADT+FACP ← giulia → iter3.45 DSDT ← giulia 353B → **run#85（`0b8fe35`）WinPE 桌面**（证据 §AV）。
   - 阶段 3 准备：Windows 11 LTSC 镜像已离线 apply 成裸 NTFS `D:\agent工作区\winbuild\windows-ntfs.raw`（42,947,575,808 B），**尚未 fastboot flash 到 `windows`(sda17)**；sda17 实测仍全零。刷后需按 `docs/stage3-install-boot-plan.md` 做首启（勿无人值守：无电源/热管理）。
   - **hwprobe（当前正在验证）**：`scripts/stage3-drivers/hwprobe/caihongprobe.sys`（read-only，绑 `ACPI\QCOM0750`，日志 `\SystemRoot\caihongprobe.log`）。v5/v6 读未上电域触发不可捕获 SEA → BSOD 0x124，故改为增量：`f5861ad` v1.0.0.3 只探 AON 域（SE4/TLMM/SPMI/PMICSTAT），`a955d7a` v1.0.0.4 进一步**只探 TLMM** + `FlushLog`，验证「load→bind→ramdisk log→screen」全管线。boot.wim 已在 ESP（988,477,464 B，含 `probe-run.cmd` v4 + art3 驱动）；BCD 默认项=`Windows Setup`(PE)，`testsigning`/`nointegritychecks`=Yes。
   - **本轮动作**：设备在 Android（adb root）→ `adb reboot bootloader` → `fastboot boot Mu-caihong-diagnostic-b4ffd07-DEBUG.img`（已启动，无 adb/fastboot=PE 内核接管 USB）。**待用户拍屏**：PE 桌面 cmd 窗口标题 `CAIHONG-v4`，看 `===PROBE-LOG-BEGIN===` / `NO-PROBE-LOG`、`===DISKS===`/`===VOLUMES===`/`===SCAN===`、`PNPUTIL-EXIT=`。按结果：成功→ v1.0.0.5 加回 SPMI→PMICSTAT→SE4 逐域；失败→按 pnputil tail / 窗口标题定位。
   - 下一步（管线通后）：a) 逐域加回探针（每个域单独构建验证，SE4 需先解决 QUP1 SE4 上电）；b) 刷 Windows 镜像 + 首启；c) 触控 UEFI 侧 QUPFirmware/SE4 上电（tb710touch 不开时钟的根因）；d) GPU：deploy `Adreno750.sys`+UMD+固件，验证 ACPI\QCOM0750 绑定/GMU 启动。
4. **【历史】1C 诊断固件真机迭代（2026-12-19 → 12-20）**：全链活体已通（BootShim→SecMain→PEI→DxeCore→DXE 派发→CaiHongDiag 巡游）；迭代 3.1–3.6 修复链见 §7（内存校验器重叠/LZMA scratch 保险/APRIORI 漏打包/RamManagerDxe 厂商协议依赖/GICR rd1 stride 推断窗口/ITS 部分解码）。run#21 双证闭合 GOP+帧缓冲+内存表+配置表+GICD/GICR rd0；iter3.6（`62a8417` 已推，run#22 `50468583659` DEBUG 构建中）起窗口表执行**双证纪律**（DT 逐字 AND DXE 活体解码）。**硬件 bring-up 次序按 §2.11 显示优先**：GOP/面板第一梯队，触摸其次，蓝牙仅作为进 Windows 后输入手段。
5. **阶段 1A 剩余**：上游 SM8650 修复清单核对；SMMU stream ID/PMIC/电池/热/看门狗/按键/触摸中断与 GPIO 批量提取。
6. **G4（需单独授权）**：`fastboot getvar all`、`hyp/pvmfw/vm-bootsys` 头部只读取证。
7. **LICENSE / 版本策略**：两库都还没有；发 Release 前补。
8. **本地未入库产物（2026-12-20，info 库工作区未跟踪）**：`fdt-20261220/`（真机 live.fdt + facts.txt）、`sda-gpt-backup-20261220/`（sda 首尾 GPT 备份与修改版）、`tools/`（gdisk/parted 等 + `PE镜像/` BYDJ-PE v4.0.3.iso、优启通.iso）、`_local-raw/run73-log/`；是否入库待定。

---

## 5. 本文件如何被使用（给未来的我）

- **汇报进度前**：先更新 §0 速览、§4 待办（勾选/推进）、§7 变更日志，再本地 commit（**不 push**，除非该批工作需要 Actions）。
- 用户新交代的注意事项/约束 → 进 §1 或 §2。
- 已冻结的硬件事实 → 进 §3（细节仍写各 evidence/ 编号与 docs 专门文档，本处只留指针）。
- 若发现文档正文的“未提交/待推”标注与 `git log`/CI 冲突，**以 git/CI 为准**，并顺手修正该文档。

---

## 6. 踩坑记录（避免重造轮子）

- 沙箱 `git status` 会写 `.git/index.lock` → 触发越界拦截；只读用 `--no-optional-locks` + 重定向 HOME。
- 宿主 shell 会**继承会话内 export 的 `GIT_CONFIG_*`** → 跑 git 前先 `unset GIT_CONFIG_COUNT GIT_CONFIG_KEY_0 ... GIT_CONFIG_GLOBAL GIT_CONFIG_SYSTEM`，否则报 `missing config key GIT_CONFIG_KEY_0`。
- `gh` 不在 mingw PATH 上，须用绝对路径 `C:/Program Files/GitHub CLI/gh.exe`。
- `git ls-remote` 私有库无凭据会尝试读 `/dev/tty` 失败；网络一律走宿主 + gh 凭据助手，或直接用 `gh api`。
- 删除只用 `host_safe_delete`（回收站，可恢复）；**绝不**用 rm/Remove-Item。重排证据用 `git mv`（保留历史），未跟踪重复用回收站删。
- 沙箱偶发运行时故障（`qxc-runner.exe ENOENT`、"Unable to start the local workspace shell"、`.git/objects` `insufficient permission`）→ 恢复后先查 `git log`/`status` 确认哪步真正执行过，再补做，避免重复提交；故障期间 commit/push 直接走宿主机。
- git 凭据助手的 `!` 命令由 **cmd** 解析：`!/c/Program Files/...` 会报 `No such file or directory`，必须写 `-c 'credential.https://github.com.helper=!"C:/Program Files/GitHub CLI/gh.exe" auth git-credential'`（Windows 路径 + 双引号）。
- 本地模式参考抓取：`webfetch` 工具对 raw.githubusercontent.com 超时；用宿主机 `curl.exe`（**不是** PowerShell 别名 `curl`=Invoke-WebRequest）+ `HTTPS_PROXY=http://127.0.0.1:7890` 可用；`api.github.com` 未认证限流 60 次/小时（曾被打满）；`gh` 在新 shell 里未自动登录，需要时用 `gh auth git-credential` 一次性助手或先确认登录态。
- Mu-Silicium 真实路径（`3aa95a7`）：包根在 `Silicon/Qualcomm/`（QcomPkg、LanaiPkg）与 `Silicon/Silicium/`（SiliciumPkg）；DSC/FDF 里短名（`QcomPkg/...`、`SiliciumPkg/...`）靠 DeviceBuild.py 的 PackagesPath 解析。LanaiPkg 只有 dsc.inc + PlatformSecLib。
- Mu_Basecore（`cfb93724`）的 ShellPkg 是**精简核心**：Shell.inf 只消费 17 个库类、无内置 Level 命令集 → 诊断命令靠 AcpiViewApp（`ShellPkg/Application/AcpiViewApp`）+ `dp` 动态命令（`ShellPkg/DynamicCommand/DpDynamicCommand`）。库类名注意：`ShellLib`（不是 UefiShellLib）、`ShellCommandLib`、`HandleParsingLib`、`AcpiViewCommandLib`。
- 0x89c000 是 `qcom,qup_uart`（GENI 串口引擎，**非 16550**，evidence/16、26）→ 开源 16550 串口驱动不适用，v1 无物理串口，DEBUG 输出走帧内（FrameBufferSerialPortLib）。
- Mu-Silicium 专有 `Binaries` 子模块（Device-Binaries 库）与第三方工程的 `Binaries/caihong` 均不入本库；`DeviceBuild.py` 的 RequiredSubmodules 必须剔除 `Binaries`，否则 stuart update 会去克隆专有仓库。
- 本 harness（本地 PowerShell）git 推送：默认 HTTP/2 经代理报 `schannel: failed to receive handshake` → 加 `-c http.version=HTTP/1.1` 即通。
- 当前环境 gh 登录态丢失（无 hosts.yml），且凭据管理器令牌缺 `read:org` → `gh auth login --with-token` 校验失败。替代：仓库级 `git config credential.helper manager`（不动全局）复用凭据管理器条目推送；API/dispatch 用 `git credential fill` 取出的令牌 + `curl.exe` 调 api.github.com。
- PowerShell 5.1 把 `-d '{"ref":"main"}'` 内嵌双引号吞掉 → GitHub dispatch 报 `Problems parsing JSON`（400）。解决：JSON 先写临时文件，`curl.exe --data-binary "@file"`。
- GitHub Actions 手动触发：`POST /repos/<owner>/<repo>/actions/workflows/<id>/dispatches`，body `{"ref":"main"}`，令牌需 `workflow` scope（GCM 条目令牌满足）。
- **Mu 板级包根目录必须有 `.dec`**：edk2-pytool-library（0.23.17）`Edk2Path.GetContainingPackage()` 沿父目录向上找 `.dec` 来识别包，找不到返回 None → Mu_Basecore 的 DebugMacroCheck 构建插件在 PreBuild 阶段 `Path(None)` 崩溃（build-uefi run#1 失败根因）。上游 giuliaPkg 根的 giulia.dec 是 **0 字节占位**（只验存在不验内容）；本库补了最小有效声明 `caihongPkg/caihong.dec`。
- Mu_Basecore（`cfb93724`）自带 9 个开源子模块（brotli/libfdt/oniguruma 等），BaseTools 源码编译（BrotliCompress）需要它们 → build.sh 子模块初始化用 `--recursive`（仍只限 5 个开源路径，专有 Binaries 不碰）。
- Shell 三件套库绑定核验（Mu_Basecore `cfb93724`）：Shell.inf 消费 17 个库类，链上 SiliciumPkg.dsc.inc 已绑定其中 15 个（含 UefiApplicationEntryPoint/UefiDriverEntryPoint）；板级 DSC 只需补 ShellLib/ShellCommandLib/HandleParsingLib/AcpiViewCommandLib 4 个。AcpiViewApp 仅 5 个库类、dp 16 个，均被“链+DSC 补绑”覆盖。
- 用户直接提供 PAT 后经 `gh auth login --with-token` 入本机 gh 凭据库；git 推送用 `git credential approve` 写入 GCM。令牌不回显、不写入仓库。
- PyPI/raw.githubusercontent 经代理偶发 schannel 握手失败；`curl.exe --http1.1` 与 pypi.org JSON API 稳定。
- Mu **DSC `[Components]` 条目是裸路径**，不带 FDF 式 `INF ` 前缀；带前缀会被当作路径字面量 "INF"（报 `Failed to convert Edk2Relative Path ... Relative Path: INF`，run#3 失败根因）。FDF include 的 .inc 里 `INF` 语句带前缀，两者勿混。
- Mu/GenFds 规则：**FDF 引用的 INF 必须在 DSC `[Components]` 列出**，否则报 F001 "NOT found in DSC file"（run#2 失败根因）。链上 inc（LanaiPkg/QcomPkg/SiliciumPkg 的 .dsc.inc）[Components] 已覆盖开源模块全集；板级新增模块（Shell/AcpiViewApp/dp 三件套）必须在板级 DSC 显式声明。
- **板级包根目录必须有 `.dec`**（run#1 根因见上）：edk2-pytool-library `GetContainingPackage()` 只认直接含 `.dec` 的目录为包。
- 8 个 dtbo entry 是含 QC `__local_fixups__` 元数据的**完整变体 DTB**（~2600 节点/个，非小 overlay）；用自写 Node FDT 解析器全量解析（脚本在 TEMP/dtb-parse，未入库）；overlay phandle 占位 0xffffffff 由 fixup 修补，GPIO/中断结论取数值语义。
- 本 harness 控制台为 GBK：UTF-8 文件里的中文在 Select-String/Get-Content 输出中显示为乱码（δ�/���），**文件本身 UTF-8 有效**；判读用 `[System.IO.File]::ReadAllText` 等 .NET API，不要凭控制台输出判定编码。
- PowerShell 5.1 双引号字符串内 `"$i:"` 被解析为驱动器限定变量（报"无效的 ':'…使用 ${} 限定符"）；循环拼接用 `"${i}"` 或 `"$($i)"`。
- build-uefi 迭代节奏：run#1 缺 .dec → run#2 F001 Shell 未入 DSC 组件 → run#3 DSC 组件带 INF 前缀 → **run#4（`1061cb6`）RELEASE_CLANGPDB 全绿**；每轮约 3 分钟（克隆+子模块+venv+全量编译+GenFv+payload），故障定位快。
- v1 诊断固件**无输入通道**（USB 主机/XHCI、GENI 串口、触摸初始化均为厂商二进制专属）→ 诊断组件设计为 **depex=TRUE 开机自动运行 + FV 末尾排序**（SimpleFbDxe/控制台之后），输出走屏幕分页轮播 + 保留内存区原始导出（Display_Reserved 尾部 CHDD / UEFI_Log 区 CHLG），不依赖 Shell 交互、串口或存储。
- GitHub Actions `with: path:` **不展开 `$RUNNER_TEMP`**（字面量匹配不到文件）→ 用 `${{ runner.temp }}` 表达式；`$RUNNER_TEMP` 只在 `run:` shell 上下文有效。
- **C 源文件头注释必须用 `/* */`**（run#5 失败根因）：误把 INF/DSC 的 `#` 注释风格带进 `.c`（`##` → 1:1 "expected identifier or '('"；`# Copyright` → 3:4/5:4 "invalid preprocessing directive"）。INF/DSC/FDF/.inc 用 `#`，C 源用 `/* */`，勿混。
- **EDK2 SafeString 的 Size/DestMax 单位是「字符数」（含 NUL），不是字节**（Mu_Basecore `cfb93724` 的 `MdePkg/Library/BaseLib/SafeString.c`，StrCatS 文档："maximum number of Destination Unicode char"）。传 `sizeof(数组)`（字节）让守卫宽松一倍——内容有界时不溢出，但守卫失效；正确写法 `sizeof(X)/sizeof(X[0])`。
- **栈缓冲区 StrCatS 拼接前必须显式 NUL 终止**：padding/分隔符循环会覆盖之前的 `Tmp[j]=L'\0'`，StrCatS 靠扫描 Dest 的 NUL 定位末尾——未终止会扫到栈垃圾（UB）。内存表/配置表屏幕行各中过一次（run#5 复查发现，迭代 2 修复）。
- **Mu 平台 LZMA scratch 缺陷（真实存在，但非我机阻塞点——2026-12-19 纠正）**：原生 LzmaCustomDecompressLib 的 `SCRATCH_BUFFER_REQUEST_SIZE` 固定 64KB；iter 3.2b 起 build.sh 构建时 cp 修补版（scratch=MAX(64KB, 流内 alone 头字典+1MB)，yake 0003 同机制）覆盖 Mu_Basecore 钉住文件。**纠正**：run#12（无修复时）同样解压成功并走到 DxeCore 行——Sec.c 失败路径是先打 "Failed to Decompress FV!" 并提前 return，屏幕出现 DxeCore 行即证明 DecompressFirstFv 返回成功 → 我机压缩流的字典在原生 scratch 能力内；修复保留为 iter 3.3 后 FVMAIN 增大（约 8MB）的保险。真机 DxeCore-not-found 的阻塞根因是 APRIORI 漏打包（下条）。
- **Mu FDF APRIORI 段不打包 INF（run#12/16 共同死因，iter 3.3 修复）**：APRIORI 段只做 DXE 派发排序，GenFds 不把其中 INF 装进 FV；每个 APRIORI 模块必须在 FV 正文（我板 = `Include/DXE.inc`）再列一遍（上游 giulia 同款重复，其 DXE.inc 头两行即 DxeMain/Pcd）。漏列 → 模块被编译链接但无 FFS 文件 → LoadDxeCoreFromFv 报 Not Found。**审计法（不依赖真机）**：构建日志 GenFfs `-t` 调用直方图 = FV 内容静态审计——run#16 = DRIVER x25 + APPLICATION x6 + SECURITY_CORE x1 且无 DXE_CORE；25 恰 = DXE.inc(17)+FDF 正文(4)+Extra 链(4)，与"仅缺 APRIORI 集 13 模块"完全吻合。
- **开源-only Mu-Qcom 构建必须排除厂商协议依赖驱动（run#17 真机实测）**：RamManagerDxe 消费 RAM Partition Protocol（`gEfiRamPartitionProtocolGuid`，厂商 EnvDxe/SmemDxe 发布，开源树零发布方）→ 入口 LocateProtocol 失败 → ASSERT_EFI_ERROR 死循环（DEBUG 下；屏幕 ASSERT 行直接定位驱动）。排除流程：① 屏幕 ASSERT 行定位驱动 → ② GitHub code search 协议 GUID 审全树发布方（InstallProtocolInterface）→ ③ 无发布方则 FDF 排除，排除前审计该驱动消费的库类全树消费者唯一性（RamManagerLib 仅 RamManagerDxe 消费，移除零波及）→ ④ yake 同设备硬件 FDF 交叉验证。注意 giulia 含 RamManagerDxe 是因其构建带厂商 Binaries/，不可照搬。
- **Mu 的 NULL 类库绑定惯用法**：上游 .inf 可声明 `LIBRARY_CLASS = NULL` + CONSTRUCTOR（解压驱动注册等），平台 DSC 以 `NULL|<inf路径>` 绑定使构造器链入模块；SiliciumPkg.dsc.inc L385 的 LZMA 库即此模式——板级覆盖时绑定键必须同样写 NULL（写类名会因 .inf 未声明该类而构建失败）。
- **PowerShell `>` 重定向写 UTF-16LE**（run#14 失败根因）：`git show <pin>:<path> > file` 产出的文件是 UTF-16LE 带 BOM；Mu 的 OverrideValidation PreBuild 插件以 UTF-8 读平台文件直接 UnicodeDecodeError（0xff at position 0）。vendor/抓取上游文件到 overlay 时：curl -o（原始字节）或 .NET ReadAllBytes/WriteAllBytes 显式编码；落地后验证首字节（`/*`=2F 2A 或 `##`=23 23）；PS Set-Content -Encoding UTF8 会带 BOM（EDK2 容忍但 Python 校验器不报但应避免）——统一 UTF-8 无 BOM。
- **板级 DSC 不要叠加 `NULL|<inf>` 库覆盖**（run#15 失败根因）：上游链已把 LZMA 解压库绑在 NULL 类（SiliciumPkg.dsc.inc L385，构造器注册解压驱动的 Mu 惯用法）；板级再绑一个 NULL| 副本会把 vendor 库的 ExtractGuidedSectionLib 依赖**相位失配地注入 DXE 模块**（PrintDxe 链到 PEI 的 PrePiExtractGuidedSectionLib，GetFirstGuidHob/AllocatePool/BuildGuidDataHob 未定义，链接失败）。对上游文件的修复用"构建时 cp 覆盖子模块文件"（build.sh 步骤，yake patches 同款），不用板级库副本。

---

## 7. 变更日志

- **2026-12-19**：
  - 推送主仓库文档领先：`71c82f1`（stage1c/stage2 只读方案 + 上游源审计）、`9466d0c`（docs 引用改 evidence/ 布局，CI #6 绿）。
  - 推送 info 库：`d02747a`（新证据 66–76 + 9 采集脚本）、`60c6382`（编号证据整理）。
  - 证据整理：01→76 集中 `evidence/`（80 个）、去重、44 个根目录重复副本进回收站、3 个未脱敏原件进 `_local-raw/`、MANIFEST 重算 151/151 全过、两库文档路径引用统一。
  - 删除工作区根内的 `GitHub仓库克隆/` 参考副本目录。
  - 新建本进度交接文档。
  - 本文件首次入库并推送：`52f0ed7`（仅 docs/README，CI 无新 run，#6 仍最新绿）。
  - `a021252` 回写推送（沙箱故障恢复记录 + 凭据引号坑位）。
  - **助手正式接手**。新约定入 §2.9/§2.10：除需 Actions 外先不推 GitHub；汇报固定“做了什么/接下来做什么”格式。本条起仅本地 commit。
  - 本地文档提交 `8557c13`（接手+新约定，**未推送**，origin/main 仍在 `52f0ed7`，本地领先 1）。
  - 用户定硬件优先级入 §2.11（显示>触摸>蓝牙>其它）；§4.3 启动 1C。补删 `GitHub仓库克隆/` 残留空目录（上次删除只清了内容；已再进回收站）。
  - 环境注：本轮 harness 已切换为**本地 PowerShell**（不再是 VM 沙箱 + mcp workspace bash），git/网络命令直接宿主执行，仍需带代理。
  - **1C 骨架落地**（`uefi/` 全套 + `build-uefi.yml`）：Mu-Silicium 钉 `3aa95a7`；开源-only（剔除专有 Binaries 子模块）；输出 raw FD（`Mu-caihong-diagnostic-<sha>.fd`）；含 Shell 核心 + AcpiViewApp + dp；无物理串口（GENI UART 非 16550）；GOP=SimpleFbDxe 覆盖 Display_Reserved。与草案 stage1c 方案 §5.3 的偏差已回写该文档。
  - **用户授权推送**：`98b3bff` 已推 origin/main（`a021252..98b3bff`，HTTP/1.1 绕过代理 schannel 问题）；build-uefi run#1 已 workflow_dispatch 手动触发。
  - **run#1 失败（PreBuild）**：DebugMacroCheckBuildPlugin `Path(None)` 崩溃。根因：edk2-pytool-library `GetContainingPackage()` 只认直接含 `.dec` 的目录为包，caihongPkg 根缺 `.dec`（上游 giulia.dec 是 0 字节占位）。修复：新增 `caihongPkg/caihong.dec`；DXE.inc 补 HiiDatabaseDxe+EmbeddedMonotonicCounter（SiliciumPkg/Extra.fdf.inc 链引入的 SetupBrowserDxe/MsBootPolicy/BootManagerMenuApp 依赖 HII 协议）；build.sh 子模块初始化加 `--recursive`（Mu_Basecore 9 个开源子模块，BaseTools BrotliCompress 编译需要）+ cp 前清目标防嵌套。详见 §6 新坑位。
  - 用户直接提供 GitHub PAT → `gh auth login --with-token` 入本机 gh，`git credential approve` 入 GCM；推送/API/dispatch 恢复正常（令牌不回显、不入库）。PAT scope 实测：repo（推送成功）+ workflow（dispatch 成功）+ logs/read（日志读取成功）；缺 checks:read（annotations 403，无碍）。
  - **1C 首次构建全绿**：run#4（head `1061cb6`）RELEASE_CLANGPDB，`SILICIUM_UEFI.fd size: 4194304 bytes`（恰 4MiB，≤5MiB uefi 分区校验通过），`Mu-caihong-0.bin` sha256 `1faa8a228a3b47d28cbb8ab7a85b18a8d4c2646d9978479cf6175c239a2ec922`，artifact `Mu-caihong-diagnostic-1061cb69ae2395884ef242f151e412679bd2fb83.zip`（974KB，LZMA 压缩正常）。开源-only 骨架端到端编译通过（含 Shell 三件套、SimpleFb、我们的 MemoryMapLib/ConfigurationMapLib）。小跟进：workflow 的 BUILDLOG artifact 路径未命中（warn 级，非阻塞）。
  - **1A 收尾（9/9）**：新增 `docs/stage1a-sm8650-hardware-inventory.md`（PMIC 全型号表、按键三通道精确映射 pwrkey/resin/pm8550-GPIO6、SMMU 5 实例全景 + 9 个 QTB stream 表 + 设备 stream、显示面板完整时序/DSC/DFPS/KTZ8866 双路 BL、触摸双控制器互斥结构 + Trusted Touch VM GPIO 清单、BT=UART H4+btqca+HAMILTON 固件+GPIO16/17、音频 LPASS 宏地址表（ACIPA 输入）、pogo folio、Q2SPI、NFC）；`acpi/candidates/iort-candidate-fields.csv` 追加 QTB/GPU stream/ubwcp/cam/sde 行。
  - **1C 迭代 2 落地**（本批提交已推 main，run#5 验证中）：`caihongPkg/Applications/CaiHongDiag` 只读诊断驱动（开机自动运行设计见 §6 新坑位；GOP/帧缓冲自检、内存/配置映射表运行时自检、GIC/GICR/ITS/SMMU/PCIe ECAM/TLMM/MDSS/DSI/USB/UFS/SPMI/UART 原始导出；屏幕分页轮播 + CHDD/CHLG 双内存导出）；workflow 增 `target` 输入（RELEASE/DEBUG）+ BUILDLOG artifact 路径修复（`${{ runner.temp }}`）。寄存器窗口基址全部来自 1A 提取（dt-live/dtbo 标注）。
  - **run#5 失败（编译）→ 迭代 2 修复轮**：CaiHongDiag.c 5 个编译错误（.c 头误用 `#` 注释风格；`OutputString` 非 const 参数需 cast；PCIe Tag CHAR8→CHAR16 宽化）+ 代码复查发现 2 个潜在运行时 bug（内存/配置表屏幕行 StrCatS 前未 NUL 终止；StrCatS Size 误传字节数）+ 全部 StrCatS 调用统一为字符数单位。修复提交只含 `uefi/**`（已推 `0dee92d`），文档按 USER.md 收紧规则留本地。**run#6（50443201638，head `0dee92d`）RELEASE_CLANGPDB 全绿**：CaiHongDiag 编译/链接通过、`SILICIUM_UEFI.fd size: 4194304 bytes`（FVMAIN 对新驱动有余量）、`Mu-caihong-0.bin` sha256 `487a0974d70974a0d6ebfaceb3cd66c3db39237677417c7d448f2201dc34fb43`、artifact `Mu-caihong-diagnostic-0dee92d981399d54d8a283bac6659f6b2f2e87f2-RELEASE`（961KB）+ buildlog（80KB）；DEBUG 构建 run#7（50443733408）已 dispatch，验证帧内日志（FrameBufferSerialPortLib）通道。
  - **run#7（50443733408，head `0dee92d`）DEBUG_CLANGPDB 全绿**：DEBUG 目标 FD 同样 `4194304 bytes`（FrameBufferSerialPortLib 帧内日志通道 + DEBUG 版 CaiHongDiag/Shell 均入 FV 且有余量），`Mu-caihong-0.bin` sha256 `9266cff69cd71ebea4a1a2a514a6798e47eb6e13e6522fcb05bffce1d3b042a7`，artifact `Mu-caihong-diagnostic-0dee92d981399d54d8a283bac6659f6b2f2e87f2-DEBUG`（1134KB）。**迭代 2 双目标构建闭合**。
  - **真机活体验证轮次 1（adb root 只读，2026-12-19）**：设备 OPD2513 接入（adb root via KSU；locked/green 活体确认；cmdline orange 为静态模板残留）。A/B/C/D 组 + E/F/G 大部活体闭合：`docs/stage1c-real-device-evidence.md`（面板时序/DFPS/方向、touch novatek 全活体+goodix disabled、**BT=ttyHS0/SE2·0x898000（HAL fd 实证，SE1 候选作废）**、combo 17CB:1107@01:00.0 cnss_pci、按键三通道+gpio_keys 命名误导纠正、pogo ttyHS5/GPIO14/137/100、IORT 全 stream 活体、10 QTB 活体、reserved-memory 活体全表（新 20+ 区）、/proc/iomem 地面真值）。**三处 1A 修正**：ECAM 0x60100000→0x60300000、BT UART SE1→SE2、UFS IRQ 297→265。验证矩阵重写为活体状态版。
  - **迭代 2.1（`23bd865` 已推，run#8 50447409553 RELEASE 全绿）**：CaiHongDiag 按活体修正 ECAM 基址 0x60300000、新增 SE2/0x898000（BT ttyHS0）+0x89c000（控制台）窗口、SE1 改标 pogo、DIAG_VERSION 2.1。run#8 FD 用于 fastboot boot RAM 零写入测试（V-FLASH-1 放行门控即测试本身；屏幕巡游 9 页需用户在设备侧读屏）。
  - **fastboot 轮次 1（设备侧用户执行）**：`unlocked=yes`（props locked 为误报）、slot b；raw FD 经宿主 fastboot 自动包装后 ABL 接受但约 6 秒退回 fastboot 界面——**本机 ABL 只认 boot image v4 头**（第三方 bringup 同证）。botloader_log 驱动无可读节点，CHDD/CHLG 不能从 Android 回读。证据文档 §H。
  - **迭代 2.2（BootShim+mkbootimg v4 包装）**：caihong.toml 换 `[boot_shim]+[boot_image_kernel](gzip,append_dtb=false)+[boot_image](header_version=4)`（删 `[payload] raw`）；BootShim 为 Mu-Silicium 树内 vendored 目录（非子模块，build.sh 无需动），作 boot image kernel 并把 FD 复制到 0xA7100000 后跳转；workflow 产物增 `Mu-caihong-diagnostic-<sha>-<target>.img`；build.sh 上报 .img。**过程事故**：iter2.2 首次 commit 因 -m 多行消息含内嵌双引号被传输截断而失败，随后 push 误把未授权 docs 提交 `d35391e` 推上 origin（私有库，内容无敏感信息；已向用户透明报告），run#9 在旧 head 上误触发已取消。教训：commit 后必须验证退出码再 push；提交信息避免多行+内嵌引号。
  - **推送授权状态**：origin/main 已含 docs（d35391e 误推）+ 代码（23bd865、iter2.2）；此后 docs 默认只本地 commit，除非用户再次明确授权。
  - **真机 fastboot RAM 启动里程碑（2026-12-19）**：轮次 2（迭代 2.2 BootShim+mkbootimg v4 RELEASE .img）FD 链执行（fastboot/adb 会话消失=USB 接管）；轮次 3（run#11 DEBUG .img）**面板日志活体输出**（"Project Silicon for caihong-woa caihong diagnostic / Firmware Version 4.0 / PIL_Reserved 与 gpu_microcode Overlap!"）——BootShim→FD 入口→SecMain→PEI 全链打通，FrameBufferSerialPortLib 面板通道证实（按名定位 Display_Reserved 直接写 0xD5100000，不经 GOP）。死因=PEI 内存表校验器（SiliciumPkg MemoryInitPeiLib ValidateMemoryMap：排序后查 RAM 区重叠→CpuDeadLoop）在我们表的粗 PIL_Reserved 与误列的细 carved 区 gpu_microcode 重叠处 halt。**迭代 3.1（`d0e6398` 已推，run#12 50452361712 DEBUG 验证中）**：MemoryMapLib 删 gpu_microcode（细区不单列原则：UEFI 时代=ABL 粗粒度地图，第三方 yake 41 区/xbl_config 提取同构）；其余 RAM 区逐对不相交。证据文档 §I。
  - **真机轮 2（run#11/12 DEBUG 镜像）**：内存校验器过后 PEI 完成，死于 PeilessSec "Failed to load DXE Core from any FV"——根因=Mu 原生 LzmaCustomDecompressLib scratch 固定 64KB，本机 4MB FD 的 GenFds 16MB 字典解压时字典分配失败（SZ_ERROR_MEM→EFI_NOT_FOUND），giulia 3MB FD 不触发。**迭代 3.2（已推，run#14 DEBUG 验证中）**：vendor LzmaCustomDecompressLib 进 overlay（`caihongPkg/Library/LzmaCustomDecompressLib`，scratch 按流内字典派生，yake 0003 同源）+ DSC `NULL|` 绑定覆盖 + EnableMultiCoreFvDecompression=0（yake 同设备工作配方）。证据文档 §J。**过程事故 2**：vendor 的 19 个上游文件经 PS `git show >` 抓取成 UTF-16LE，run#14 被 Mu OverrideValidation PreBuild 插件（UTF-8 读文件）拒绝——已全部转 UTF-8无 BOM。**run#15 失败**：板级 `NULL|` 库覆盖把 vendor 库相位失配地注入 DXE 模块（PrintDxe 链接 PrePiExtractGuidedSectionLib，HobLib 符号未定义）——撤销 vendor 覆盖，改 build.sh 构建时 cp 修补版 LzmaDecompress.c 覆盖 Mu_Basecore 子模块钉住文件（`uefi/scripts/patched/`，yake 0003 同机制），run#16 验证中。
  - 新增静态文档（本地提交，未推）：`docs/stage1d-flash-package-prep.md`（fastboot boot RAM 零写入路径、分区地图、打包/刷写/EDL 门控、WinPE 开空清单）、`docs/verification-matrix.md`（A–G 组全部未闭合项总清单，每项标证据状态+验证方法+阶段门）。
  - **run#16（50456740718，head `6359b37` iter 3.2b）DEBUG 全绿，真机仍 DxeCore Not Found** → 构建日志静态审计锁定真根因：GenFfs `-t` 直方图无 `EFI_FV_FILETYPE_DXE_CORE`——DxeMain 被编译链接但从未打包进 FvMain（Mu FDF 语义：APRIORI 段只排序不打包；我板 DXE.inc 漏列 APRIORI 核心 13 模块）。**迭代 3.3（`441623c` 已推）**：DXE.inc 按 giulia 同序补齐 13 模块（DxeMain/Pcd/ReportStatusCodeRouter/StatusCodeHandler/RuntimeDxe/CpuDxe/ArmGicDxe/Metronome/TimerDxe/ResetSystem/Variable/Watchdog/SecurityStub）；LZMA guided 段保留（真机解压链路已证正常）；yake 的 FVMAIN 不压缩配方不迁移（其 Mu-Qcom fork 树特有问题，我机无 Decode 失败症状）。**run#17（50459101783，DEBUG）+ run#18（50459796965，RELEASE）双绿**：GenFfs 直方图均含 DXE_CORE x1（-g D6A2CB7F），DRIVER 25→37；FVMAIN DEBUG 3.73MB/RELEASE 2.9MB；FD 均恰 4MiB；DEBUG .img sha256 `fe47ee51...`（700416B）、RELEASE .img sha256 `3dcdfb33...`（573440B），宿主侧 v4 头+gzip 校验通过，已暂存待真机。证据文档 §K 含 §J 叙述纠正。
  - **run#17（50459101783，head `441623c`）真机启动里程碑**：DxeCore 进入 + DXE 派发按 APRIORI 顺序活体运行 + FV2 HOB 0xD216C000（解压后 FvMain 发布于 DXE Heap）；halt 于 RamManagerDxe（RAM Partition Protocol 开源树零发布方，ASSERT 死循环）。**迭代 3.4（`92dba02` 已推，run#19 50463412777 验证中）**：caihong.fdf 排除 RamManagerDxe（消费者全树唯一审计 + yake FDF 同配方）；下一轮预期越过 RamManager 进入 SimpleFb/控制台/诊断驱动派发，或暴露下一个厂商协议依赖。证据文档 §L。
  - **run#19（50463412777，head `92dba02`，DEBUG）真机**：诊断驱动入口 + 巡游 1–3 页活体通过；第 4 页 halt 于 GICR rd1 @0x171A0000 首字读取（X8=0x171A0000，PC CaiHongDiag+0x27D0，同步外部异常）——rd1 为 stride 推断窗口（非 DT 逐字），该帧 DXE 阶段不解码。**迭代 3.5（`cb18749` 已推）**：窗口表删 rd1（注释留证据），纪律「只导出 DT/cmdline 逐字地址」。run#21（50466623001，DEBUG）构建。
  - **run#21（50466623001，head `cb18749`，DEBUG .img）真机**（用户 6 张照片）：banner `2.2-stage1c-iter3.5` ✓；GOP ALIVE + 帧缓冲 0xD5100000 MATCH ✓；内存/配置表全过 ✓；GICD 16 字 ✓、GICR rd0 16 字 ✓（rd1 移除生效）；**ITS @0x17140000 打出 3 字后 halt**——FAR 0x1714000C（第 4 字），ESR 0x96000010（EC=0x25/ISS=0x10 同步外部异常），PC 同一 dump 循环 0xD1AC17D0。**关键结论：dt-live ≠ DXE 可解码**（ITS 是 DT 逐字地址但只解码前 12 字节；0x47000070 在 GICD/GICR/ITS +4 处别名，疑似厂商自定义 periph-id）。**迭代 3.6（`62a8417` 已推）**：窗口表纪律收紧为**双证**（DT 逐字 AND DXE 活体解码）；第 4 页仅留 GICD/GICR rd0，ITS/SMMU×2/kgsl/ubwcp/TLMM/PCIe ctrl×3 注释保留；第 5 页 ECAM、第 6 页外设段整段暂缓（哨兵行 + 屏显 deferred 标记）；PcieEnumerate #if 0；DIAG_VERSION 2.3。run#22（50468583659，DEBUG）dispatch 构建中。
  - 过程注：本轮 git push 首次失败（github.com:443 直连超时），用户侧代理恢复后重试成功；构建触发方式核实为 **workflow_dispatch 专属**（push 不自动触发，target 输入仅手动派发——派发 JSON 先写临时文件再 `--data-binary @file`，见 §6 PS 引号坑）。
  - **run#22（50468583659，head `62a8417`，DEBUG .img）真机自举里程碑**：**巡游 8 页全部走完无 ASSERT**——banner 2.3 ✓、GOP ALIVE+MATCH ✓、内存/配置表 ✓、第 4 页 GICD/GICR rd0 读通 + DEFERRED 哨兵 ✓、第 5/6 页 deferred 标记 ✓、第 7 页 CHLG 写入 ✓、第 8 页 END + **CHDD 0x8A6B @0xD6D00000（magic CHDD）+ CHLG @0x81CE4000** ✓。**stage1C 诊断证据目标达成（V-UEFI-10 live-closed）**。巡游后 Bds 阶段 halt：`PrepareRfsProtection` 缺 SCM 协议打印（非致命，RfsProtectionLib 构造器返回 SUCCESS）→ `ASSERT [dpDynamicCommand] AutoGen.c(380) Status=Not Found(0xE)` 死循环。**迭代 3.7（`f524954` 已推）**：DXE.inc 注释排除 DpDynamicCommand（DEPEX=TRUE 的 DXE_DRIVER，v1 无输入通道 Shell 不可达、dp 零诊断价值却 halt Bds；RamManagerDxe 排除法同款）。run#23（50471012950，DEBUG）dispatch 构建中。静态审计：派发尾 BootGraphicsResourceTableDxe/SetupBrowserDxe 全标准；QcomPkg PlatformBootManager.c 全 benign（UnableToBoot no-op）；USB 三驱动 depex 惰性——预期 run#23 真机走通 Bds 无 ASSERT（V-BDS-1）。
  - **迭代 3.8（`f7fb153` 已推，run#25 构建中）**：交叉比对审计（vayu/giulia/rm9/Renegade/SunUEFI + 用户指定的 shawude/oneplus13-sm8750-woa 与 zlj/onepluspad-2pro-woa(ErhaiPack)，证据 §P/§Q + `docs/stage1c-cross-repo-audit.md`）后按批 0 落地——DXE.inc +RealTimeClockRuntimeDxe（RealTimeClockLib=SiliciumNullPkg Null 实现）与 +CapsuleRuntimeDxe（CapsuleLib=DxeCapsuleLibNull）；库类/[Components] 经 SiliciumPkg.dsc.inc 链已声明映射，板级 DSC 无需改动；FvSimpleFileSystemDxe 核实不在 Mu_Basecore 裁剪树（raw 404 + Mu-Silicium 搜索为空）剔除。巡游实验项：**GICR rd1 @0x171C0000 活体候选**（giulia 同 SoC 硬件表 stride 0x40000 × 8 CPU = 0x200000 = 活体区域大小；iter3.5 删除的 0x171A0000 为 stride 0x20000 误推断）+ **ECAM @0x60300000 枚举恢复为活体实验**（基址内核活体验证，DXE 解码未验证，halt 即证据）。DIAG_VERSION 2.4-stage1c-iter3.8。静态预期 GenFfs DRIVER 35→37。过程注：run#24（50479100000）因推送/派发竞态构建 docs-only head 5f52bcc，已 API 取消，改派 run#25（f7fb153）。
  - **2026-12-20（据 git log 回填，接手同步）**：iter3.9→3.39 共 30+ 次提交，主线＝真机从「巡游闭合」一路推到「bootmgr 加载」：
    - run#29–#46：ECAM halt → 门控（iter3.12）；批 2 设备无关落地（iter3.13）；`[2b]` 页上线、x0=FDT 约定终结；Android 侧 live DTB 到手（`fdt-20261220/live.fdt`）；分区后首启；批 1 门控解除；PCD 修复。
    - run#49/#50 构建红 → iter3.22 修复；run#52 `[3c@EoD]` 崩溃（RSDP 误当 XSDT）→ iter3.23 修复。
    - **run#53（iter3.23）零崩溃 + bootmgr 首跑（里程碑）**，拦路＝BYDJ 桩 boot.sdi 卷太小；run#56/57 `[3d]` 探针上线，**BSOD 定案：内存图缺高段 14GB**；iter3.26 修内存图 → 错误码 `0xc0000017`→`0xc0000085`（run#58）。
    - run#59–61：Kernel/TZ_Tail 回收、`PlatformAssemblyInitialize` 链接失败、run#61 崩至 **900E DLOAD**（Lanai 跳过表被误改 0x28xx 致 MDP 失豁免）→ iter3.29 回退。
    - run#62 `[5b]` 裁决 **As64=1**；DXE 读 SMMU 总线异常 → `[5c]` 改 Sec 快照（iter3.30）；run#65 巡游全程到 END，stash 被 ClearFrameBuffer 抹除落网 → iter3.31 stash 迁 UEFI_Log 区 + ShotTag 拍照标记；run#67 `[5c]` 地面真值（PRE 6 valid SMR 含 UFS 0x60 attached；POST S2CR[0]=FAULT）→ 全 bypass（iter3.32）；run#68 900E → per-stream BYPASS（iter3.33）；run#69 仍 900E → **TYPE=1 语义修正，回退 run#67 语义 + 高段 Conv→Reserv（iter3.34）**。
    - **run#70–#74 + iter3.35–3.39**：见证据文档 §AP（bootmgr 加载、Check Condition 消失、ramdisk 连续性门槛、SMMU CB0 L1 探针与 `ChProbeRead32` 容错探针）。run#77（`a331fea`，DEBUG）已出产物，待真机。
    - 阶段 2/3 文档：`docs/stage2-prep.md`、`docs/stage2b-acpi-batch1.md`（MADT/FADT/GTDT 批 1 已 staged + 补丁脚本 + 审计工具）、`docs/stage3-uefi-options.md`、`docs/stage3-windows-plan.md`（giulia/rm9/SharkyWoA/uefi-caihong 参考地图、ACPI 批 2 DSDT 骨架、批 3 计划含 `HAS_ACTLR_EL1_UNIMPLEMENTED_ERRATA=0` 绑定修正）；真机新证据 `docs/device-adb-20261220/`、`docs/device-fastboot-getvar-20261220.txt`、`docs/fdt/`、`tools/dtb/caihong.dtb`。
    - 接手时同步：更新本文件 §0/§4/§7 与证据文档 §AP（仅本地提交，按 §2.9 不推）。
  - **2026-12-20 夜 · iter3.40（`c3fddd9`，run#78 DEBUG 绿，待真机）**：Sec 探针 v4（SMR/S2CR 原值、CB 头块、全 bank 扫描、L1 跳过清零）+ [5c] 12 行新打印；见 §4.3。过程注：本轮 git 推送遇代理 502，改走 GitHub Git Data API 提交（远端 `c3fddd9` 与本地 `7c3fb49` 同树 `d9a98b5`，网络恢复后 fetch+reset 即可对齐）。
  - **2026-12-20 夜 · run#77（`a331fea`，iter3.39）真机（11 张截图，见 §AQ）**：iter3.39 全程无 Sec 异常、巡游到 END；[5c] 给出 `ID1=0x60000047`、`CB0off=0x80000`（MAP=0x90 双证）、`1stFAULT=0xFF`、`CB0 CR=0x0A5F00E0 TCR=0 TTBR0=0 FLAGS=0x0F`；L1 行是残留内存（非描述符）；`0xc0000017` 消失、`ScsiDiskRead10 Check Condition` + Recovery `0xc0000185` 回归 ⇒ 连续性理论坐实。下一轮探针方向见 §4.3。
  - **2026-12-21（阶段 2 → 阶段 3/4 起步）**：
    - **WinPE 桌面达成（阶段 2 完成）**：iter3.41 bounce → 3.42 ACTLR=0 → 3.43 gFdtTableGuid → 3.44 MADT+FACP ← giulia → 3.45 DSDT ← giulia 353B → run#85（`0b8fe35`）WinPE 桌面（证据 §AV）。KEP Bromine offset 0x4D0 已实证。
    - 新增文档：`stage3-dailyuse-hardware-matrix.md`、`stage3-install-boot-plan.md`、`stage3-driver-sourcing-write-assessment.md`、`stage3-usb-touch-input-porting.md`、`stage4-driver-porting-acpi.md`、`stage4-gpu-bringup-prep.md`、`lenovo-tb710fu-package-analysis.md`。
    - **Windows 镜像已备**：LTSC install.wim（6.4GB 单 SKU）离线 apply → 裸 NTFS 卷 `D:\agent工作区\winbuild\windows-ntfs.raw`（42,947,575,808 B；VHD 有 MBR，不可直刷，已切裸卷）；**未刷**，sda17 实测仍全零。
    - **ACPI/P0**：`839a762` 修 ACPI `Interrupt()`=GIC INTID（DT SPI+32；SPI4 0x185、UR14 0x1ED、GPU 0x14C/0x73）、touch TSC1 `_CRS`、`SSDT_input`/`SSDT_gpu` 接入 AcpiTables（build.sh iasl）、`CaiHongSmBiosTableLib`（Type1/4/17）、删 IortDtDxe；`501d034` CaiHongRfsProtectionLib no-op；`fd3dff3` 新增 PPTT 生成器（1 pkg+4 clusters+8 CPU，无 cache 节点）接入 build.sh+AcpiTables.inf、小新 mu-p1-win11.bin FV 解析 CI job、storage-baseline gate、FdtRamManagerLib 无 saved-FDT 报 NOT_FOUND。
    - **触控**：`4aa4752` tb710touch → caihongtouch（3000×2120、本机 `FW_NT36532_HUAXING.img`、改 ID/日志名）+ CI 编译签名 + WinPE 注入链；后续 `60d99ef/7c3765a/fe2cab7/22cface/96d2685/7aa990b` 迭代 StartUp.cmd 钩子/ASCII 屏幕读数（PE 无 Consolas/Segoe 且本地化工具乱码）；`CaiHongUsbPhy` iter3.47 上线即崩（Synchronous Exception）→ iter3.48 下线（源码保留）。小新包结论：tb710touch 全程不开时钟（只碰 SE4 0xA90000 + GPIO161/162），须 UEFI 用 QUPFirmware 开 QUP1 SE4 时钟/复用并在 EBS 后保持。
    - **GPU**：小新包 `tb710gpu/Adreno750.sys` 为 freedreno/Mesa 基 WDDM 2.7（binds `ACPI\QCOM0750`+`ACPI\TB710GPU`），源码在包内；不依赖 IORT（自管 KGSL SMMU CB）；固件 `gmu_gen70900.bin/gen70900_zap.mbn/gen70900_sqe.fw`；与本机 DT 对照：KGSL 0x3D00000、KGSL-SMMU 0x3DA0000、GPU-QTB 0x3DE8000、MDSS 0xAE00000、IRQ 300/83 一致；**尚未部署/绑定测试**。
    - **hwprobe**：`caf9c7c` caihongprobe.sys（只读探针，绑 ACPI\QCOM0750）→ 多轮 CI 编译修复 → `1dabd37` 日志改 `\SystemRoot\caihongprobe.log` → `f5861ad` v1.0.0.3 PE-safe（去掉 GPU/GMU/MDP/SMMU；未上电域读=不可捕获 SEA→0x124 BSOD）→ `a955d7a` v1.0.0.4 **仅 TLMM** + FlushLog。PE 钩子：`7b39ab1`→`2f178e8`(v3 StartUp.cmd 锚点)→`76ba1db`(纯 ASCII 重写)→临时 v4（`probe-run.cmd`：diskpart 存储 recon + Phase P 在 PE 内 `pnputil /add-driver` 装载探针读屏；**本文件随本次同步进 repo**）。boot.wim 经 wimlib 原地替换驱动（art3，21:36）并推上 ESP（988,477,464 B，21:37）；BCD md5 `f34818f664a6bab04c6e0ba5e1d305fa`（默认 Windows Setup=PE，testsigning/nointegritychecks=Yes）。
    - **2026-12-21 夜真机动作**：adb root 在线 → `adb reboot bootloader` → `fastboot boot Mu-caihong-diagnostic-b4ffd07-DEBUG.img`（729,088 B）成功 → 无 adb/fastboot（PE 接管）。待读屏确认 TLMM 探针管线结果。
    - **2026-12-21 22:19 用户实测：PE 启动后控制台未出现即 BSOD `WHEA_UNCORRECTABLE_ERROR (0x124)` 并重启**。根因排查（代码/镜像/真机证据）：
      1. **boot.wim 的 DriverStore 里有 `caihongtouch.inf_arm64_adb5d12f5f470ada`，而当前 UEFI 的 `SSDT_input` 已加入 `TSC1 (NVT36532)` 节点** → PE 启动 PnP 自动匹配并加载 `caihongtouch.sys` → `TouchStartHw` 映射未上电的 SE4 `0xA90000`/GPIO161/162 并在线程里 `SeReinit` → 未上电域访问触发 SEA → 0x124（在 StartUp/桌面之前，故控制台未出现）。处理：本地 `boot.wim.next` 已用 wimlib 删除 DriverStore 的 caihongtouch 目录与 `.ini`（**待推送**；下次刷盘前）。
      2. **`caihongprobe.c` TLMM 基址笔误**：注释写 `0x0f100000`，代码写成 `0x00F10000`（少一位十六进制 0，落在 TLMM 之外）。真机 `/proc/iomem`：`0f000000-0fffffff : pinctrl@f000000`；`tb710touch` 的 GPIO161=`0x0F1A1000` ⇒ GPIO 块基址 `0x0F100000`。已修 `d4673ae`（v1.0.0.5，`0x0F100000`），CI build-drivers **run #24 / id 50821719879**（head `d4673ae`）。
      3. 后续动作：待 #24 成功 → 下载 artifact → 用 v1.0.0.5 sys/inf/cat 替换 `boot.wim.next` 的 `Program Files/StartAllBack/caihong/drivers` → 校验无 caihongtouch DriverStore → adb 推送 ESP → 再请用户手动启动 PE。
      4. **已完成（22:29）**：#24 success（`caihongprobe-arm64` artifact 17447525116）；v1.0.0.5 三件套（sys md5 `0E854E4D…`、inf `243E780A…`、cat `B628C0B5…`）已注入 `boot.wim.next`（991,275,382 B，md5 `803b1812b8208057c9ce710e031ddbd7`），DriverStore 无 `caihongtouch`；已推 ESP `/sources/boot.wim` 并双端 md5 一致。待用户手动启动 PE 拍 `CAIHONG-v4` 屏。
      5. **22:34 真机成功（用户照片）**：`CAIHONG-v4` 窗口出现；`PNPUTIL-EXIT=0`；`===PROBE-LOG-BEGIN=== ramdisk` → `caihongprobe start` → `---- region TLMM base=0x000000000F100000` 12 行值（`0x801,0,0x742,0,1,0x801,0,0,0,0,0,0`）→ `caihongprobe done`；`===DISKS===` 空、`===VOLUMES=== There are no volumes.`、`===SCAN=== ESP=NONE`（PE 仍看不到 UFS/ESP）。**管线（load→bind QCOM0750→ramdisk log→屏显）与 TLMM 读取实证通过；且移除 touch DriverStore 后不再 BSOD。** 唯一小瑕疵：`LogReg` 偏移只打 1 位十六进制，全显示 `+0x0`（已修为 4 位）。
      6. **下一轮（v1.0.0.7，按用户要求合并低风险项，减少重启）**：`31f646f`（v1.0.0.6 SPMI，run #25）被 `7d2c0b5` 取代；v1.0.0.7 一次构建/boot 读：TLMM（GPIO0 前 12 字 + GPIO51/161/162 各 4 字，map 0xC0000、24 offsets）+ `SPMI cnfg (0x0C42D000, 0x4000, 12)` + `PMICSTAT (0x0C4C0000, 0x10000, 12)`；偏移打印改为 5 位十六进制（覆盖 0xA200C）。CI build-drivers **run #26 / id 50824287134**（head `7d2c0b5`）**success**（artifact caihongprobe-arm64 `17448940080`；sys md5 `7CC628A8…`、inf `9FDF866E…`、cat `A57A0DFA…`）。已注入 `boot.wim.next`（992,212,486 B，md5 `934cd1cb9a3f30ad4720f2357b1a1337`，DriverStore 无 `caihongtouch`），已推 ESP `/sources/boot.wim` 双端 md5 一致（22:41）；待用户手动启动 PE 拍 `CAIHONG-v4`（TLMM 24 行 + SPMI + PMICSTAT）。
      7. **22:46 真机成功（用户照片，v1.0.0.7）**：无 BSOD，`caihongprobe done`。TLMM（照片顶部裁掉前 5 行，沿用上次 0x801/0/0x742/0/1；可见）：
         - GPIO51 页 `+0x33000=0x201, +0x33004=0, +0x33008=0x742, +0x3300C=0`
         - GPIO161 页 `+0xA1000=0x1, +0xA1004=0, +0xA1008=0x702, +0xA100C=0`
         - GPIO162 页 `+0xA2000=0x1, +0xA2004=0, +0xA2008=0x742, +0xA200C=0`
         - `SPMI base=0x000000000C42D000`：12 字全为 `0x00000004`（平值，原样记录，含义待核）
         - `PMICSTAT base=0x000000000C4C0000`：12 字全为 `0x00000000`（平值，原样记录，含义待核）
      8. **下一轮（v1.0.0.8）**：`5c94c07` 只加最后一块 `SE4 (0x00A90000, map 0x4000, Se4Offs 12)`，放 Regions 末尾；它是唯一未验证/可能未上电的块（若 BSOD，则前面的 TLMM/SPMI/PMICSTAT 结论仍由 v1.0.0.7 保留）。CI build-drivers **run #27 / id 50826067978**（head `5c94c07`）**success**（artifact `17448926499`；sys md5 `238D9EED…`、inf `0CC9E399…`、cat `DA049BE4…`）。已注入 `boot.wim.next`（993,149,786 B，md5 `adb2988a96d351d3e71644a98b3e51b2`，DriverStore 无 `caihongtouch`）并推 ESP `/sources/boot.wim`，双端 md5 一致（22:52）。待用户手动启动 PE 拍 `CAIHONG-v4`：看末尾 `---- region SE4 base=0x0000000000A90000` 及 12 行值；若 0x124 则证实 SE4 在 PE 未上电。
      9. **22:55 真机成功（用户照片，v1.0.0.8）**：无 BSOD，`caihongprobe done`。`SE4 base=0x0000000000A90000` 12 字：`+0x0=0x9, +0x4=0x9, +0x8=0, +0x18=0, +0x20=0, +0x60=0x1, +0x64=0x1, +0x270=0, +0x610=0, +0x614=0x33C0007E, +0x700=0, +0x728=0`。**结论：PE 内 SE4 GENI 寄存器可读、不触发 SEA**（时钟/传输能力仍待证）。同时再次确认 TLMM GPIO 页、SPMI（全 0x4）、PMICSTAT（全 0）与上轮一致。A1/A4 探针阶段完成。
      10. **23:00-23:0x 完整 Windows 首启前置（用户要求“1 2 你帮我做”）**：
          - **BCD 备份+Windows 启动项**：ESP `EFI/Microsoft/Boot/bcd` 原文件备份为同目录 `bcd.bak-20261221`（md5 `f34818f664a6bab04c6e0ba5e1d305fa`），主机副本 `%TEMP%\qwenwork\BCD.orig-20261221`。新 BCD（md5 `d271ef0e755a2b1e556c900c3b30e6b0`，已推 ESP，bcdedit 可解析）：
            - 新 `osloader` `{7605273d-fd4f-11f1-8f88-b025aa7c651f}` = “Windows 11”，`path \Windows\system32\winload.efi`、`systemroot \Windows`、`testsigning Yes`、`nointegritychecks Yes`、`inherit {bootloadersettings}`。
            - `device/osdevice` 二进制 qualified-partition 从主机 C: 的 GPT GUID 替换为真机 `sda` 磁盘 GUID `23E38A40-49D6-7D76-A436-D3E752F1A4F6` + `sda17` 分区 GUID `26E49D46-60D9-417B-BA39-292520713D69`（各 2 处，bcdedit 显示 `unknown` 属预期）。
            - `{bootmgr}`：`default {Windows}`、`displayorder {Windows} {PE(7619dcc9…)}`、`timeout 5`；PE 项完整保留。
          - **windows-ntfs.raw 安全项扫描（43,947,575,808 B，耗时 ~9 min 单遍）**：`SanPolicy`（UTF-16 @9499044616 + ASCII 2 处）、`SetupComplete.cmd`（UTF-16 3 处）、`CaiHongLoop`（ASCII 2 处）、`schtasks /create /tn CaiHongLoop`、`caihong\stage3`、`mountvol S: /S`、`winload.efi`/`bootmgfw.efi` 均在镜像内；与 `make-image.ps1` 烘入内容一致（SanPolicy=4 为离线 hive 写入，文本存在+脚本步骤≈已烘，值本身需首启后注册表复核）。
          - **UEFI EBS 钩子核对**：`CaiHongUfsHc.c` 的 EBS 回调（iter3.48，安全 `EVT_SIGNAL_EXIT_BOOT_SERVICES`）含 `CH_UFS_WP_LUN_MASK=0x00`（默认不锁 LUN）、`GH_WDT_PING`（SMC `0x86000007`）与 `ChUfsQuiesceHardware()`；`git merge-base --is-ancestor` 证实该文件最新提交 `7265c80` 是 b4ffd07 的祖先 → 当前使用的 `Mu-caihong-diagnostic-b4ffd07-DEBUG.img` 已含钩子。注意：WP 目前关闭（靠 SanPolicy=4 为主），首启后按需验证再启用 0x10；看门狗仅 EBS ping 一次，无 Windows 内续命。
      11. **23:2x 用户实测：刷入 windows 完整镜像后用 b4ffd07 启动，无菜单、转圈后黑屏 0x7B INACCESSIBLE_BOOT_DEVICE**。根因（证据）：`uefi/caihongPkg/AcpiTables/DSDT.aml` 仍是 giulia 最小版 **353 B，仅 CPU0-7（字符串可见，无 UFS0）**；`acpi/asl/DSDT.asl` v2（CPU0-7 + SMMU + UART + **UFS0 QCOM24A5 0x01D84000/0x1C000 GSI 0x129 DEV0 _ADR 0x08**，与 Lenovo TB321FU DSDT 一致）只进过 acpi-check，**build.sh 只编 SSDT_input/SSDT_gpu，从未把 DSDT.asl 编译成 DSDT.aml** → Windows 内核 `storufs` 无 ACPI UFS 节点可绑定 → 启动设备不可访问 0x7B（winload 用 UEFI UFSDxe 能加载，所以能转圈）。rm9 先例：其 Windows 用 inbox `storufs`，DSDT 有 UFS0（其 gpt-incident 记录 storufs 重写 GPT）。
      12. **修复 `fffe798`**：`build.sh` 的 iasl 循环改为 `for s in DSDT SSDT_input SSDT_gpu`（D 编译 `acpi/asl/DSDT.asl` 覆盖 353B DSDT.aml，仍为最小 DSDT 非 Lenovo 全量，避免 iter3.49 全量 DSDT→900E 回归）。已 dispatch `build-uefi` **run #102 / id 50835070832**（target=DEBUG，head `fffe798`，in_progress）。等用户告知成功 → 下载新 UEFI `.img` → 用户手动 fastboot boot（无需重刷 Windows，BCD 已是默认 Windows）。
      13. **23:4x 用户实测 run#102 新 UEFI（含 DSDT.asl v2：CPU0-7+SMMU+UART+UFS0）：转圈刚出现即卡死→黑屏→900E（DLOAD/dump），已回 Android adb**。判断：0x7B 消失说明 storufs 已绑定；卡死后 ~30s 进 900E = Gunyah 看门狗咬（rm9 safety-lessons：看门狗咬 → dump mode）。卡死根因（强证据，待本轮验证）：① EBS `ChUfsQuiesceHardware` 把 UTRLRSR/IE/IS 清掉、恢复 SMMU SMR/AHB → storufs 接管卡死（rm9 MuChain EBS 从不 quiesce UFS）；② 我们 EBS 只 PING 不 DISABLE，首次 Windows 无 dbgcap 续命，~30s 必被咬。
      14. **修复 `c30d38d`（run #103 / id 50836857772，target=DEBUG，in_progress）**：EBS 不再 quiesce（保留 SMMU bypass/控制器运行态，`ChUfsQuiesceHardware` 仅错误路径保留）；新增 `ChUfsGhWdtDisable`（SMC GH_WDT_CONTROL 0x86000005 Arg1=2，rm9 验证写法）在 EBS 关看门狗，仅用于有人值守短测；后续有 Windows 侧续命驱动再恢复看门狗。另：设备 Android 已回；`/proc/last_kmsg` 不存在、sda17 ntfs3 挂载报 No such device，无法取 Windows 侧 dump。
      15. **23:5x 用户实测 run#103 新 UEFI（c30d38d：去 quiesce + 关看门狗）：转圈约 10 秒后卡死，不黑屏不重启（看门狗已关，确认是 Windows 内核卡死而非 900E reset）**。说明去掉 quiesce 后比上轮（转圈瞬间→900E）走得更远，但仍卡在 storufs/内核阶段。为区分「storufs 在本机 UFS/ACPI 上卡死」还是「仅完整 26300 镜像卡死」，把 ESP BCD 临时改回默认 PE（`bcd.windefault-20261221` 备份 md5 d271…；当前 bcd md5 5c6b2459…，displayorder PE→Windows11），下一步用 run#103 UEFI 手动 boot PE 看 `CAIHONG-v4` 的 DISKS/VOLUMES/SCAN：若 PE 能见盘/见 ESP → storufs 在 PE 内核可用，问题在完整镜像侧；若 PE 也卡转圈 → storufs+UFS0 在本机即卡死。
      16. **run#103 新 UEFI 下 PE 也卡转圈（转圈更久）**：证实卡死不是完整 26300 镜像特有，而是新 DSDT 加入的节点在 Windows 内核（PE 同样 inbox storufs）触发。因 DSDT v2 一次加入 3 个节点（UFS0/SMMU PNP0C02/UART QCOM8056）而旧 353B 仅 CPU0-7，先做最小隔离：`38cbc14`（iter3.55）从 DSDT.asl 删除 SMMU 与 UART，仅留 CPU0-7 + UFS0；build-uefi **run #104 / id 50840788619**（head 38cbc14，in_progress）。BCD 当前默认 PE（md5 5c6b2459…）；#104 成功后用户手动 boot 看 PE：若 PE 恢复且 DISKS/VOLUMES 见 UFS → SMMU/UART 节点是元凶；若仍卡转圈 → 锁定 UFS0+storufs，下一步查 UFS 初始状态/SMMU/中断。
      17. **run#104 隔离结果（用户）：UFS0-only DSDT 下 PE 仍转圈很久后卡死** → 锁定 **UFS0 + inbox storufs**，与 SMMU/UART 节点、完整 Windows 镜像无关。外部参考：Nothing Phone (3a) WoA 记录（Mu-Silicium + 仅 CPU+UFS0 的 DSDT_Minimal，UFS0 _CRS 0x1D84000/0x15000, IRQ 0x129, _CCA 1, DEV0 _ADR 8，Device 已 started 后由 inbox storufs 工作；并指出 IRQ GSIV 写错会“初始化后每条命令超时”）；rm9 确认其 Windows 用 inbox storufs 且 DSDT UFS0 `_CCA 0`。下一步不盲改：`4a24cfc` 给 hwprobe v1.0.0.9 增加只读区 `SMMUGR0 0x15000000`（sCR0/ID0/ID1/SMR[0..6]/S2CR[0..6]）、`SMMUCB0 0x15080000`（SCTLR/TTBR/TCR/VTTBR…）、`UFSHC 0x1D84000`（CAP/VER/IS/IE/HCS/HCE/UTRLBA/UTRLRSR/UTMRL…），CI build-drivers **run #28 / id 50842792972**（head 4a24cfc，queued）。测定方法：用**旧 UEFI b4ffd07**（DSDT 无 UFS0，PE 仍能进桌面）+ boot.wim 换 v1.0.0.9 读屏，查清交班时 SMMU 对 SID 0x60 的真实状态（是否 SMR/S2CR、unmatched 行为）与 UFS HC 状态/中断，再决定修法。
      18. **#28 成功（2026-12-22 08:35）**：artifact `17456920671` = caihongprobe v1.0.0.9（sys md5 `304595D4…`、inf `A647F318…`、cat `C74A42A8…`）；已注入 `boot.wim.next`（994,087,328 B，md5 `50cc7604de23261857c7b3ebd2e33055`，无 caihongtouch DriverStore）并推 ESP `/sources/boot.wim`，双端 md5 一致。BCD 仍默认 PE（5c6b2459…）。待用户用旧 UEFI `Mu-caihong-diagnostic-b4ffd07-DEBUG.img` 启动 PE 拍新增 SMMUGR0/SMMUCB0/UFSHC 三段。
      19. **2026-12-22 08:43 用户拍得 b4ffd07 探针日志（PE 正常）**：`SMMUGR0` 照片顶部被裁（0x800/0x804/SMR0/SMR1 与 sCR0/ID0/ID1 不可见），可见：
          - SMR[2]=0x80, SMR[3]=0x40, **SMR[4]=0x80021C00（唯一 VALID，MDP）**, SMR[5]=0x480, SMR[6]=0
          - S2CR[0]=0x00020000(type2 FAULT), [1]=0x20001, [2]=0x20002, [3]=0x20003, **[4]=0x00000004(type0→CB4，MDP)**, [5]=0x20005, [6]=0x20000
          - SMMUCB0(CB0@0x15080000): SCTLR=0x0A9F00E0(M=0), +0x4=3, TTBCR2=0x60, TTBR0=0, TTBCR=0, FSR/0x58=0x400 → CB0 未启用（UFS 实际 unmatched 直通物理 DMA）
          - UFSHC@0x1D84000: CAP=0xF5C7031F, +4=0x20E0031F, VER=0x400, +0x10=0x01000000, +0x14=0x00010217, IS=0, IE=0, **HCS=0x10F, HCE=1**, UTRLBA=0xD1909000, UTRLBAU=0, UTRLDBR=0, UTRLRSR=0, UTMRLBA=0xD190A000, UTMRLDBR=0, UTMRLRSR=0
          → 交班时 UFS 控制器已 enabled/ready、run-stop 已清、IS/IE=0；SMMU 对 UFS 为 unmatched（实测 UEFI 能读盘，说明 unmatched 直通而非 fault）。
      20. **修复尝试 v1.0.5 UEFI `f94b703`（iter3.56）**：与 rm9（同 SM8650、Windows storufs 工作）DSDT 对齐：UFS0 `_CCA` 由 One 改 Zero（当前 UFS SMMU detached → 直通 DMA 非一致，避免 Windows 跳过缓存维护），`_CRS` len 由 0x1C000 改 0x15000（Nice/rm9/博客一致）。已 dispatch **build-uefi run #105 / id 50939252251**（target=DEBUG，head f94b703，in_progress）。BCD 仍默认 PE（5c6b2459…）；若 #105 后 PE 能见盘再切回默认 Windows 测完整首启。
      21. **2026-12-22 09:00**：#105 用户下载并测试，PE 仍卡转圈 → `_CCA Zero`/`_CRS 0x15000` 不是原因。**重大工具突破**：Android 自带 `/system_ext/bin/ntfs-3g`，可只读挂载 `sda17` 并读取 Windows 分区（此前以为不能）。已读到 `caihong/loop.cmd`（mountvol S: /S → S:\caihong\run.cmd）、`caihong/stage3/*`、`Windows/INF/storufs.inf`（Qualcomm 节：FeatureFlags=0x40000000、HSSeries=2）、`Windows/System32/config/SYSTEM`（可 pull 到 PC 离线分析）。无 ntbtlog/MEMORY.DMP（尚未开 bootlog）。
      22. **下一诊断（已就绪）**：从 Android 挂 ESP 备份当前 BCD 为 `bcd.pe-20261222`（5c6b2459…，PE 默认），用提权 bcdedit 把 BCD 改为：默认 Windows 11、`bootlog Yes`、`recoveryenabled No`、`bootstatuspolicy IgnoreAllFailures`，保留 PE 项；新 BCD md5 `820eefcc57f9c6bd8dc6d89ba3c6aafa` 已推 ESP（GUID 字节校验仍为 sda/26E49D46… 2 处）。请用户用 #105 的 UEFI（`Mu-caihong-diagnostic-f94b703-DEBUG.img`，默认直接进 Windows）启动，等卡死后长按回 Android；助手用 ntfs-3g 读 `Windows/ntbtlog.txt` 看最后加载到哪个驱动/停在哪，定位 storufs 卡点。
      23. **2026-12-22 09:03-09:10 复盘（关键转向）**：用户按 bootlog 配置启动，回 Android 后 ntfs-3g 挂载 sda17 发现 **`Windows/ntbtlog.txt` 不存在、sda17 上无任何新文件修改** → Windows 根本没跑到内核写日志阶段；结合 **b4ffd07（旧 EBS：只 PING）PE 正常**，而 #103+（新 EBS：删 quiesce + 加 `ChUfsGhWdtDisable` SMC `0x86000005` Arg1=2）之后**所有 PE 启动都卡转圈**（包括后来 DSDT 仅 UFS0）→ 推翻“必是 storufs”结论：**真正嫌疑 = EBS 里调用的 GH_WDT_CONTROL(0x86000005) SMC 不返回（卡死在 EL3），ExitBootServices 永不返回**；b4ffd07 证明 PING(0x86000007) 安全，DISABLE 未验证过。诊断模式 `bootlog` 测试的 BCD（820eef…）已备份为 `bcd.winlog-20261222`；当前 BCD md5 `d10af5506df73637813e01c2d6afeb6e`，默认 PE、保留 Windows 项 bootlog Yes。
      24. **修复 `eda9921`（iter3.57）**：删除 `ChUfsGhWdtDisable` 调用与函数（消除未验证的 EBS 0x86000005 SMC），只保留 b4ffd07 验证过的 `ChUfsGhWdtPing`；保留 no-quiesce + DSDT(UFS0-only, _CCA Zero, 0x15000)。已 dispatch build-uefi **run #106 / id 50942380050**（target=DEBUG，head eda9921，in_progress）。#106 成功→默认 PE 测试：若 PE 进桌面 → EBS SMC 就是元凶，再切 Windows 测首启；若仍卡 → 才回到 UFS0/storufs 路线。
      25. **#106（eda9921，去掉 SMC disable）PE 仍卡转圈** → SMC 不是（唯一）原因。目前 b4ffd07（旧 EBS 有 quiesce + 旧 353B DSDT）PE 正常；#104/#105/#106（新 EBS 无 quiesce + DSDT 含 UFS0）PE 都卡；#102（旧 EBS + DSDT v2）PE 900E。仍有两个混杂变量：DSDT UFS0 与 EBS 去 quiesce。**做纯隔离 run#107**：`abc5475` 把 build.sh 临时改回只编 SSDT（保留 353B 无 UFS0 DSDT），新 EBS（no-quiesce + ping only）不变；build-uefi **run #107 / id 50943298370**（head abc5475，in_progress）。若 #107 PE 进桌面 → EBS 无问题、锁定 UFS0/storufs；若仍卡 → 是去 quiesce 导致，恢复 quiesce 后再单测 UFS0。
      26. **#107（abc5475：353B 无 UFS0 DSDT + 新 EBS）PE 进桌面** → EBS（no-quiesce/ping-only）完全正常，**锁定 UFS0+storufs**。
      27. **找到同 SoC（SM8650 / Lenovo TB321FU）已解案例**：GitHub `FoskfDTestAccount/tb321fu-woa` 的 `docs/UFS-STORUFS-LAYOUT-20261114.md` / `UFS-SIGNED-STAGE-A-v1.md` / `UFS-BIND-1903-14037-ANALYSIS.md`：Windows inbox `storufs.sys` 的 Qualcomm post-link 路径会向 `mapped_base + 0x3744` 写寄存器（物理 0x1D87744，位于 live DT 的 ufs_mem(0x1D84000+0x3000) 与 ufs_ice(0x1D88000) 之间的未实现空洞）。ACPI 声明 0x3000 时 → 0x50 蓝屏；我们声明 0x15000 把它映射进窗口 → 访问空洞硬件 → 卡死（无 0x50）。**修复=把 storufs.sys 的 `blr x8`（RVA 0x10AF0 / 文件偏移 0xFEF0）改成 `nop`**；我们用 capstone 反汇编确认我们 Windows LTSC 26300 的 storufs.sys（10.0.26100.9278，sha256 0b4b46…）同一 RVA/偏移也是 `blr x8`（00 01 3F D6），已改成 `nop`（1F 20 03 D5，patched sha256 ec9e9cbb…，仅 4 字节差异）。已从 Android 用 ntfs-3g rw 将 `Windows/System32/drivers/storufs.sys`、DriverStore `storufs.inf_arm64_716a7b5d640d6f22/storufs.sys`、WinSxS `arm64_dual_storufs.inf_...9278/storufs.sys` 三处副本全部换成 patched（md5 5c598f8b… 一致）；原件备份 `/data/local/tmp/storufs.orig.sys`（md5 f46a9af9…）与主机 `%TEMP%\qwenwork\storufs\storufs.sys`。未做签名（依赖 BCD 已有 testsigning Yes + nointegritychecks Yes；若内核拒签会得到启动错误，再补测试签名+证书注入）。BCD 已推回 `BCD.winlog`（md5 820eefcc…，默认 Windows、bootlog Yes；原 PE 默认版备份 `bcd.pe-bootlog-20261222`）。下一步用 **#106 UEFI（eda9921：含 UFS0 DSDT）** 手动启动 Windows 验证。
      28. **首次补丁启动 → `0xC0000221 STATUS_IMAGE_CHECKSUM_MISMATCH`**：winload 校验 boot-start 驱动 PE 校验和；我们改了 4 字节但 PE OptionalHeader.CheckSum 仍是原值 0x2A0C0（已验证原算法等于原值）。已重算 patched 校验和 = 0x0002BEA3 写入 PE header offset 0x150（patched sha256 `b5e88ee1…`，md5 `5998440a185245e9773fe5bab5cd58ca`，三处副本同 md5 已更新）。下一步再用 #106 UEFI 默认 Windows 启动：若通过校验和但签名不被接受，会换报签名类错误（届时做测试签名+离线信任证书注入）。
      29. **补丁启动 → `0xC0000428 STATUS_INVALID_IMAGE_HASH`（签名不被接受）**：已做测试签名+离线信任注入：
          - 本机生成 CodeSigning 测试证书 CN=`caihong-woa-storufs-test`，thumbprint `6AA157B7A2B20957BEB3CD7DDA896A59E1D543A2`，有效期 2026-01-01→2028-01-01（覆盖设备 RTC 偏早）；`storufs-test.cer` 在 `%TEMP%\qwenwork\`。
          - 用 SDK `signtool.exe sign /sha1 … /fd SHA256 /ph` 给 patched `storufs.sys` 加嵌入签名（带 page hashes）：`storufs.signed.sys`，119,016 B，md5 `4852d6c2751660e78cc0cbeb6fd84c8a`，sha256 `fa6d4713…`；三处 Windows 副本已全部替换为该文件。
          - 离线证书注入：从 sda17 拉出 `SOFTWARE` hive（`SOFTWARE.orig.hive` 已备份在设备 `/data/local/tmp/` 与主机），`reg load HKLM\QWSW` 后用 CryptoAPI `CertOpenStore(CERT_STORE_PROV_REG)` + `CertAddEncodedCertificateToStore` 把证书加入 `Microsoft\SystemCertificates\Root` 与 `TrustedPublisher`（均返回 OK；TrustedPublisher 键原先不存在，已创建）；hive 写回 sda17 `Windows/System32/config/SOFTWARE`（md5 `302b53d2…`，74,448,896 B）。
          - BCD 仍为默认 Windows + testsigning Yes + nointegritychecks Yes + bootlog Yes（820eef…）。下次 #106 UEFI 启动验证签名是否通过。
      30. **签名后完整 Windows 启动仍卡转圈**（未再报 0xC0000428/C0000221 → 补丁驱动已被加载，但 storufs 仍卡住或另有卡点）。改用 PE 做可观测验证：PE boot.wim 自带 storufs 10.0.28000.1340（sha256 0accba37…，同 bug：RVA 0xD8A0 `blr x8`，对应 `mov w1,#0x1540`/`mov x8,#0x3744`）。已同样 patch（file offset 0xCCA0 → `nop`，重算 PE 校验和 0x1B7E0）并用同一测试证书 signtool /ph 签名（PE 版 signed md5 `63f43f1a45bdd2078ba1a53b0f8d81c6`，103,544 B）；从 boot.wim 提取 `Windows/System32/config/SOFTWARE` 用同一 addcert 脚本把证书加入 Root+TrustedPublisher（hive 内可搜到 thumbprint ASCII），再 wimlib 写回 `Windows/System32/drivers/storufs.sys` 与 DriverStore `storufs.inf_arm64_90e190141f0aaa94/storufs.sys` 两处；新 boot.wim md5 `3ba942c0561f44dfc84defd5866be933`（1,008,489,318 B，仍含 probe v1.0.0.9、无 caihongtouch DriverStore）已推 ESP。BCD 默认切回 PE（`d10af550…` = 原 `BCD.pe2`，Windows 项保留 bootlog Yes）。下一步用 #106 UEFI 启动 PE 验证：若 PE 进桌面并看到 UFS 盘 → 补丁有效、完整 Windows 卡点是另一问题；若 PE 仍卡 → storufs 还有其它越窗/初始化问题。
      31. **PE（boot.wim 已替换 patched+signed storufs 28000 + 注入证书）仍卡转圈** → 补丁/签名可能已生效，但还有其它问题。对照 TB321FU 成功现场：其 ACPI UFS0 `_CRS` 是 **0x3000**（只含 UFSHCI 寄存器），我们的是 **0x15000**（覆盖到 0x1D99000，包含 ICE 0x1D88000 / hwkm 0x1D90000 区间）；推测 storufs 因窗口过大去访问未上电的 ICE/空洞寄存器 → 卡死/SEA。修复 `32b6cf5`（iter3.59）：DSDT.asl UFS0 改回 `_CCA One` + `Memory32Fixed 0x01D84000, 0x00003000`（与 TB321FU patched-storufs 工作配置一致）；build.sh 恢复编译 DSDT.asl。已 dispatch build-uefi **run #108 / id 50947940277**（target=DEBUG，head 32b6cf5，queued）。当前 ESP boot.wim 已是 patched PE storufs + 证书；BCD 默认 PE。等 #108 成功后用其 UEFI 启动 PE 验证（若 PE 进桌面并见 UFS 盘 → 成功，再切 Windows 测完整首启）。
      32. **#108（0x3000 + _CCA One + patched/signed PE storufs + PE SOFTWARE 注入证书）PE 仍卡**。对照 TB321FU 成功时交班寄存器快照（`docs/UFS-HANDOFF-NEXT-HARNESS.md` L176-190）：GCC AHB 0x177024=`0x80000003`、AXI=`0x1`、UniPro=`0x1`、ICE=`0x4001`；UFSHC CAP=`0xF5C7031F`、VER=`0x400`、HCS=`0x10F`、HCE=`1`、IS=`0x400`、IE=`0`、UTRLDBR=`0`、**UTRRLRSR=`1`**、HW_VERSION=`0x60000000`。我们先前拿到的 UFSHC 数据来自 b4ffd07（旧 EBS 有 quiesce，UTRRLRSR=0/IS=0，不代表当前 no-quiesce EBS）。另注意我们 `CaiHongUfsHc.ChUfsStart` 会改 GCC_UFS_AHB_CBCR（清 HW_CTL bit1），可能与 stock 0x80000003 不同；SMMU slot106 的实际 SMR/S2CR 也尚未看过。已做聚焦探针 **v1.0.0.10（`8fa8e16`，build-drivers run #30 / id 50950318920，queued）**：输出压到 ~36 行只读 `GCCUFS`（0x177000+0x18/24/68/74/0/4）、`SMMUKEY`（sCR0/ID0/ID1/SMR[0,1,4,106]/S2CR[0,1,4,106]）、`SMMUCB0`(7)、`UFSHC`（CAP/VER/IS/IE/HCS/HCE/UTRLBA/UTRLDBR/UTRLRSR/UTMRLBA/UTMRLRSR/0xE4）。等 #30 成功 → 注入 boot.wim → 用 **#107 UEFI（abc5475，无 UFS0 DSDT，PE 可进桌面）** 启动读当前 no-quiesce EBS 的真实交班状态，与 TB321FU 快照逐项对比后修 UEFI 状态。
      33. **#30 success（2026-12-22 10:10）**：artifact caihongprobe-arm64 `17502457091` = v1.0.0.10（sys md5 `1F9233D2…`，10,648 B）；已注入 boot.wim（1,009,427,072 B，md5 `d666e360fa5370d416edb3f94b562b31`，仍含 patched+signed PE storufs、PE SOFTWARE 证书、无 caihongtouch）/ 推 ESP 双端一致。BCD 默认 PE（d10af…）。待用 #107 UEFI（abc5475）启动 PE 拍一屏（GCCUFS/SMMUKEY/SMMUCB0/UFSHC）。

      34. **2026-12-22 10:2x 用户发来 #107 UEFI（abc5475）+ 探针 v1.0.0.10 截图，已读图并与 TB321FU 快照对比**：
          - GCCUFS@0x177000：+0x18=0x1（AXI，同 TB）；+0x24=**0x1**（AHB CBCR，TB 为 0x80000003，少 HW_CTL bit31/bit1）；+0x68=0x1（UniPro，同）；+0x74=0x4001（ICE，同）；+0x0=0；+0x4=0xF822F800。
          - SMMUKEY@0x15000000：sCR0=0x00240406，ID0=0x4C017E6B，ID1=0x60000047；SMR[0]=0x60、SMR[1]=0x540、SMR[4]=0x80021C00（MDP valid）；**SMR[106]=0x80000060（valid SID 0x60）**；S2CR[0]=0x20000、[1]=0x20001、[4]=0x4；**S2CR[106]=0x00000046（type0 translation，指向 CB70，非 bypass）** —— 说明 ChUfsSetupSmmuBypass 走了 Qualcomm bypass_quirk 分支：CB70 SCTLR=0、GR1[70]=S1_TRANS_S2_BYPASS；UEFI 可读盘，但 Windows storufs 任意物理地址 DMA 是否可用未验证。
          - SMMUCB0(CB0) 同旧：SCTLR=0x0A9F00E0、TTBCR2=0x60、TTBR0/TTBCR=0。
          - UFSHC：CAP=0xF5C7031F、VER=0x400、**IS=0x00000001（TB=0x400）**、IE=0、HCS=0x10F、HCE=1、UTRLBA=0xD1909000、UTRLDBR=0、**UTRRLRSR=1（同 TB）**、UTMRLBA=0xD190A000、UTMRLRSR=1、HW_VERSION=0x60000000。
          - 结论：新 EBS 交接状态大头已对齐 TB321FU（HCE/HCS/UTRRLRSR/时钟/ICE），仍存差异为 AHB CBCR=0x1 vs 0x80000003、IS=0x1 vs 0x400、SMMU 用 CB70 quirk。下一步先做**不重建 UEFI 的快速隔离实验**：修改 PE boot.wim 中 storufs.inf（DriverStore 与 Windows/INF 两处）UfsQualcomm8996Install.HW.AddReg 的 FeatureFlags 0x40000000→0x00000000（保留 HSSeries=2），让 inbox storufs 走 generic 路径（跳过 0x10a00/0x10aa0 Qualcomm 初始化路径），配合已存在的 **#108 UEFI（32b6cf5，UFS0 _CCA One/0x3000）** 启动 PE：若 PE 能进桌面，则问题在 FeatureFlags Qualcomm 初始化路径而非 SMMU；若仍转圈，再改 UEFI SMMU/EBS 或 AHB。
          - 产物：%TEMP%\qwenwork\boot.wim.flags0（1,010,360,750 B；md5 待记）；已推设备 /data/local/tmp/esp/sources/boot.wim；BCD 仍默认 PE；#108 UEFI 镜像在 C:\Users\ABC32\Downloads\Compressed\Mu-caihong-diagnostic-32b6cf5...-DEBUG\Mu-caihong-diagnostic-32b6cf5-DEBUG.img。

      35. **2026-12-22 10:2x ?????caihong-?????.md???????????SimpleInit ????**?
          - ???ESP `\EFI\BOOT\BOOTAA64.EFI` ?? BigfootACA/simple-init????????? Windows boot manager ?? `\EFI\Microsoft\Boot\bootmgfw.efi` ?? Windows ??????manifest???????? `\simpleinit.uefi.cfg`?ESP ??confd ???? `\simpleinit.uefi`?? GPT ??? `esp` ????
          - ?? `.github/workflows/build-simpleinit.yml`?workflow_dispatch?ubuntu-22.04?GPL-3.0 ??????????simple-init ?? `3d66a6e78d519dd050fbebde4db6c5ac933f9aa4`?edk2 ?? `fff6d81270b57ee786ea18ad74f43149b9f03494`??? `libs/freetype` ??? + gcc-aarch64-linux-gnu??**run #1 / id 50954995265 ??**?artifact `simpleinit-aarch64-e7b945c80c73fc9ee101d3f57ebb834692c6755b` id `17504017426`?`SimpleInitMain.efi` 8,404,992 B?sha256 `8cce1f0c9e00740f4eec60ac04841e99417c46615894bfe82723253c0cf9ebc0`?PE32+ AArch64 EFI app?subsystem 0xA??`KernelFdtDxe.efi` 12,288 B?
          - ?? `tools/menu/bootmanifest.toml`??????menu title=?????default=windows?timeout=15s?language=zh_CN?uefi_probe=false?uefi_bootmenu=false??? android(ColorOS)/linux ? enabled=false show=false ???? windows=`\EFI\Microsoft\Boot\bootmgfw.efi` ????`tools/menu/gen_menu_cfg.py`??? `simpleinit.uefi.cfg`??`tools/menu/deploy_menu.py`?`tools/menu/README.md`?`.gitignore` ? `__pycache__/`?`tools/menu/*.generated`?
          - ??? ESP?sda15??? `/data/local/tmp/esp`??`/EFI/BOOT/BOOTAA64.EFI`=SimpleInitMain.efi?md5 `2191b526ae55fccf47e70bfef793e7d0`??`/EFI/Microsoft/Boot/bootmgfw.efi`=? bootaa64.efi?md5 `06676e8fc3e6e1bc9408dd99e1cd0399`?sha256 `a6a54c95f5d1c393553737ffeb00bd83e30f4b5b727111a047b878e7d4ef95f1`????? `%TEMP%\qwenwork\bootaa64.windows.orig.efi`??`/simpleinit.uefi.cfg`?md5 `a9d9e6b0ba48d4141f61b8a949ba9296`??`/EFI/CAIHONG/bootmanifest.toml`?ESP ?? 36M?97%??BCD??? PE??boot.wim?flags0/?? v4????
          - ???? `/EFI/Microsoft/Boot/bootmgfw.efi` ??? `/EFI/BOOT/bootaa64.efi` ???????? **#107 UEFI `Mu-caihong-diagnostic-abc5475-DEBUG.img`**?stock 353B DSDT?PE ????????? UEFI????????????????15s ??? Windows 11?? ? bootmgfw ? PE?CAIHONG-v4 ??????????/??????????????
          - ??UFS `CAIHG001` ???????#109 ???DSDT `_HID CAIHG001` + ufsbind.inf + probe-run v5???? `git stash`?`wip: ufs CAIHG001 manual-bind experiment (iter3.60, not built)`??????/????????????


## 2026-12-22 菜单回滚（rollback-menu）
- SimpleInit 在 #107 UEFI 下启动即异常：停在 "initializing"，屏幕报 Synchronous Exception at 0xCC94BEE4，未见菜单。
- 已恢复 ESP：\EFI\BOOT\BOOTAA64.EFI = bootmgfw.efi（md5 06676e8fc3e6e1bc9408dd99e1cd0399，与主体一致），Windows/PE 直启路径不变。
- SimpleInit 保留在 \EFI\CAIHONG\SimpleInitMain.efi；下一步计划：取证（整屏异常 dump，CI 归档 ELF 符号）→ 二分（空 cfg / 最小 BootApp）→ 决策继续调 SimpleInit 或转自制极简 BootMenu.efi。 **回滚已验证**：2026-12-22 abc5475 启动 PE 成功，直启链路恢复。
      35. **2026-12-22 11:5x #108 + flags0 boot.wim PE 仍转圈** → FeatureFlags Qualcomm 路径排除；卡点=新 no-quiesce EBS 交班状态。sda17 全量 md5 与 windows-ntfs.raw 差异复核=storufs 三处补丁+证书注入所致（非写坏，**禁止重刷 raw**，会洗掉补丁）。最小补丁 iter3.60 cdeb3d6：EBS 回调内回写 GCC_UFS_AHB_CBCR=mChUfsSavedAhb(0x80000003，恢复 HW_CTL，对齐 TB321FU 快照)；SMMU CB70 quirk 不动（SCTLR=0 等效直通，TB 无 SMMU 对照值）。build-uefi **run #109 / id 50967695634 success**（head cdeb3d62），img 已下载校验：C:\Users\ABC32\Downloads\Compressed\mu109\Mu-caihong-diagnostic-cdeb3d62b0bf0b4b51db4581b6a729b24b028044-DEBUG\Mu-caihong-diagnostic-cdeb3d6-DEBUG.img（729,088 B，sha256 2a3aff04… 一致）。验证链：先 #109 启 PE（应进桌面+看到 UFS 盘）；过则 BCD 默认切 {7605273d}（Windows 11，bootlog 早配好）测完整首启；再挂则下一杠杆=SMMU 真 bypass（S2CR[106]=0x3）或修 IS/其余 TB 差异。ESP SimpleInit 异常已取证：ELR 0xCC94BEE4 − 镜像基址 0xCC93A000 = **偏移 0x11EE4**，FAR=0xAF 空指针，待 CI 归档 ELF 定位源码行。
      36. **#109（head cdeb3d6）PE 仍转圈**。取证发现 caihong-log.txt 是 RAM 全缓冲每 boot 整写、24KB 环满后内容冻结（mtime 前进但字节不变）→ #108/#109 无 EBS 行**不代表补丁没跑**。已备份 24KB 并 truncate 清零；下轮验证必须**先关机冷启清 RAM 缓冲**再 fastboot boot #109：看 EBS restore AHB CBCR=0x80000003 行 + winload KEP 行 + 最后打印。若补丁确认跑了仍卡 → 下一隔离=wimlib delete boot.wim 内 Windows/System32/drivers/storufs.sys 再 #109（进桌面=卡点在 storufs 初始化本体，转 SMMU 真 bypass；仍转圈=ACPI/PnP 层，转 DSDT/IORT）。
      37. **冷启后新日志（15,130B）证实：#109 固件段全正常**（CaiHongUfsHc start Success → bootmgfw → KEP winload），但 EBS 之后的打印（含 iter3.60 回写行、历史上的 WP/GH_WDT_PING 行）**从不落盘**＝日志刷盘点在 KEP 前，EBS 路径无法经此文件取证，弃用。新线索：DXE 期反复 UfsExecScsiCmds Target Failure/IsWriteProtected Device Error（#107 也进桌面，暂判良性）。**已布二分实验**：oot.wim.nostorufs（md5 923f0d06…，= flags0 删除 System32\drivers\storufs.sys + DriverStore storufs.inf_arm64_90e190141f0aaa94 的 sys+inf）已替换 ESP sources\boot.wim（flags0 原件双备份：主机 boot.wim.flags0 + 设备 /data/local/tmp/boot.wim.flags0.bak），日志再清零。判据（用 #109 img 启动）：PE 进桌面 → 卡点在 storufs 驱动初始化本体 → 转 SMMU 真 bypass/深查 UFS 硬件态；仍转圈 → 卡点与 storufs 无关，转 ACPI/PnP（UFS0 存在本身）层排查。
      38. **nostorufs 实验通过：#109 + 无 storufs 的 PE 进桌面** → 卡点=storufs 驱动初始化本体（非 ACPI/PnP）。新假设（高置信）：**ACPI 缺 IORT**（caihong.fdf:75 iter3.51 起移除，DT 无 /soc/iort 节点）→ Windows smmu.sys 不加载 → storufs 直连物理 DMA，>4GB 必失败（UEFI 时代实证过同限制，我们一直手动 alloc<4GB 规避）→ doorbell 永不完成 → 挂死。TB321FU 正常=其厂商 UEFI 发 IORT，Windows 重映射。**决定性实验已部署**：BCD {default}(PE) 加 removememory=0x390000000（14.25GB，从顶端删，剩余 ~1.5GB 全 <4GB）+ bootlog Yes；boot.wim 恢复 flags0 版（md5 e56c40c8…，含 storufs）。判据：PE 进桌面+diskpart 见 UFS 盘 → DMA>4GB 假设成立 → 转入做 IORT（拿 TB321FU 的 ACPI 表做蓝本，iort-candidate-fields.csv 有基础）；仍转圈 → 假设证伪 → 回 SMMU bypass/驱动内二分（可再试删 wim 里 smmu 无关项/换 26100 原版未打补丁 storufs 单变量）。注意 truncmem 元素主机 bcdedit 不支持（报数据类型不识别），ARM 上勿再尝试。PE 内存被砍到 ~1.5GB，若出现 OOM 级失败要与 DMA 失败区分（可减小 removememory 重跑）。
      39. **2026-12-22 13:4x removememory 实验作废（设计失误）**：boot.wim 解压后 2,676,243,476 B≈2.5GB > 剩余 ~1.7GB → winload 展不开 ramdisk，卡死点提前到转圈前，与 DMA 无关。固件日志证实交班链正常（KEP Winload 后无打印=已知刷盘限制）。**新证据（同一日志 EoD ACPI recheck）**：XSDT 6 表=FACP/GTDT/APIC/PPTT/SSDT×2，**无 IORT**；且 boot.wim drivers 全文检索**无 smmu.sys** → PE 阶段无人重置 SMMU，交班 S2CR[106]=0x46（CB70 quirk，v3 布局 bypass 曾被拒）原样活进 Windows → storufs DMA 依赖高通私有 quirk 语义 → 挂死。修 law：iter3.61（head 91e0c3a）在 ChUfsSetupSmmuBypass 追加 **SMMU v2 布局 bypass 直写**（S2CR Type[1:0]=0b01，读回校验，两布局皆拒才回退 CB70 quirk）；DXE 期打印可落盘，成功时日志有 bypass via 行。BCD removememory 已删（marker7 流程，BCD.now 推回 ESP），boot.wim 已回 nostorufs（md5 923f0d06… 双端核）恢复稳定 PE 基线。build-uefi **run #110 / id 50985496221** 已派发（head 91e0c3a），不等待。验证序：#110 起 → ESP 换 flags0 wim（设备端 /data/local/tmp/boot.wim.flags0 就绪）→ 判据=PE 进桌面+diskpart 见 UFS 盘；若 DXE 都挂（无 logo）→ v2 写法令 UEFI 自毁 DMA，回滚该补丁转做 IORT 正规路线。
