# 2026-12-24 活体只读取证批（adb 窗口；菜单线/合体线/R0 收尾）

> 边界：全程 `adb shell` 只读（cat/dd if=/dev/block/.../mount -o ro/getevent -lp/getprop/dmesg），未刷写、未重启、未进 fastboot（启动铁律）；设备序列号等未脱敏原件一律在工作区根 `未脱敏/2026-12-24-adb-live/`（仓外，严禁入库），本文只载脱敏结论+sha256 指纹。adb 窗口于取证完成后关闭（用户预告无人值守）。
> 私有证据链同步：`caihong-info` 仓 `evidence/82-forensics-20261224-live.md`（含 deployed_facts.json 与 6 张 ACPI 表提取物）。**2026-12-25 审计勘误：evidence/82 当时未推（info 仓 origin/main=99f5339 无 82，git ls-remote 实证）；bundle 已 staging 于 分对话/预工作/uefi-image-bugfix/evidence-82-bundle/，待主对话审定推送。**

## 0. 结论速览

1. **SimpleInit 12-22 崩溃机制闭环（R0 终结）**：退化环境（零卷/零输入/零 cfg）下 `SetupKeypad: Failed to Locate STI Device Path!`（SimpleTextIn 定位失败，日志实证）→ 字符串构建路径收到近空指针 `0xAF` → `strlen(0xAF)` Data Abort（translation fault level 3）。崩溃件 sha256 与 ESP 残留件、CI 下载件逐字一致（`8CCE1F0C…`）。路线已撤销（批 #84），本批为归档级定性。
2. **部署合体 boot_b 布局字节级破译**：旧手工封装时代件（pre-#69 工具链）；请求页 `CHSB/target=1/~target/seq` 现存目标=UEFI；选择器槽=旧式 88B 无栈 trampoline+FD/SEC 元数据镜像；**Mu BootShim（112B，shim sha `678b328f…`=CI 件逐字相同）嵌在 FD 文件前缀 0x2f90**；FD 内层 FvNameGuid 与我方 FDF 逐字一致（G5 闭合）；部署 FD 的 FV 部分与全部 85 个 CI 诊断 FD 产物均不一致 → 手工封装时代本地/早期构建件（iter 定位=开放项）。
3. **G4 ACPI PCD 三件套活体定论**：部署 FD 内 ACPI 表族（DSDT=`CAIHG `/`CAIHDMI`、FACP/APIC/GTDT=`QCOM  `/`QCOMEDK2`、SSDT×2=`CAIHNG`）校验和全过，设备每日经此 FD 进 Windows → **启动链任何环节无 OEM ID 校验**；PCD 三件套=保真对齐非功能必需（维持「R1 评估后补」裁定，优先级下调）。
4. **stock BDS 行为模型实证**：uefivarstore 分区无任何 Boot 变量（空 varstore）；stock FD 经 **MsBootPolicy 固定路径** `\EFI\Microsoft\Boot\bootmgfw.efi` 启动 Windows（日志 `[Bds]Booting MsTemp` 实证）；ESP 无 `\EFI\Android`（R3 android 条目需新建 Boot#### 或扩展 BmEnumerate）；stock 启动存在 `Image start failed: Not Found`（自动枚举到缺失选项例证）与 `[Bds] Connect ConIn failed - Not Found`（无输入设备例证→R3 输入路径设计依据）。
5. **活体硬件常量**（菜单线/选择器 v5 输入）：splash_region=(0xd5100000, 0x2b00000) 43MB 保留区实证；SPMI/pwrkey/resin/gpio-keys 节点在活体 DTB 确认存在；面板 CSOT NT36532 2120×3000 dual DSC 144Hz（DRM card0-DSI-1 connected，模式表含 3000x2120@144）；触摸 novatek NT36532；GPU Adreno 750v2（12 档 231–903MHz）；内存图 16GB（含 0xd5100000 起 47MB 保留区）。

## 1. SimpleInit 崩溃机制（R0 归档）

- 崩溃上下文（`caihong-log-109.txt`，全 24K 环）：`Error: Image at 000D1C3D000 start failed: Not Found`、`SetupKeypad: Failed to Locate STI Device Path! Status = Not Found`、`UfsExecScsiCmds() fails with Target Failure`×8、`ScsiDisk: IsWriteProtected() fails`、`ConvertPages: failed to find range …`，随后 **ArmCpuDxe 异常全转储**（X0=0、**X1=X21=0xAF**、ELR `0xCC94BEE4`=SimpleInit 基址 `0xCC93A000`+`0x11EE4`、FAR `0xAF`、ESR EC=0x25/ISS=7 translation fault level 3、SPSR 0xA2000205）+ 栈链 + `ASSERT [ArmCpuDxe] CpuExceptionHandlerLib.c(438): ((BOOLEAN)(0==1))`。
- 符号链（转储内 PDB 路径）：SimpleInitMain → DxeCore → **MsBootPolicy → BdsDxe** → DxeCore = SimpleInit 作为 boot option 经 MsBootPolicy/BdsDxe 链被 StartImage 启动（与 ESP 部署形态一致）。
- 静态定位（本机 capstone/pefile，CI ELF 归档见 #82）：ELR 0x11EE4 = 长度 7 字节的 `strlen` 助手（`0x11edc: mov x1,x0; mov x0,#0; [0x11EE4] ldrb w2,[x1,x0]; cbnz; ret` 循环）；其调用者 `0x11ef8` = `strcmp(a,b)` 助手（4 个调用点：`0xb534/0xb5c0`（cfg 键解析，与 0x169000+0x925/0x967 常量比较）、`0xb718`（带引号字符串解析）、`0x165fe0`（状态机））；崩溃调用点 = **`0x5f80: bl strlen`**（LR=0xCC93FF84 吻合），位于字符串构建函数（长度钳环+追加循环）；`0x11e84` 附近 = 0x10 字节对象工厂（`bl 0xdf00` 分配、`[x7+4]=0`、`[x7+8]=0x10e00(x19)`）。
- 二进制内字符串证据：`SimpleTextInProtocol`@0x171249、`STI`@0x1b0fe6、`BootManagerMenu`@0x170845、`HotkeyBoot/RefreshAllBootOption/GetBootManagerMenu`（其动态协议定位表）——**SimpleInit 以名称字符串动态定位 SimpleTextIn**；退化环境无 ConIn → 定位失败 → 坏指针下传 → strlen(0xAF)。
- 结论：崩溃=退化环境交互（非应用侧必然缺陷，与 #82 再定性一致，机制升级为「STI 定位失败→字符串助手近空指针」）；正常 FD 复测已随路线撤销取消（#84）。

## 2. 部署合体 boot_b 活体布局（字节级；**首窗状态=旧手工封装 staged 件，当日二次窗用户已刷 CI v5 变体——活体状态转换见 §2.5**）

分区 sde48（boot_b，slot `_b` 活动），201,326,592 B：

| 偏移 | 内容 | 证据 |
|---|---|---|
| 0x0 | ANDROID! v4 头；`kernel_size=0x2812000`（合体值；boot_a=0x223ca00 stock） | rp_boot_b_hdr |
| 0x1000 | 原厂 GKI Image（code1 未读——adb 窗口关闭；行为推断=未激活，Android 每日正常启动） | 开放项① |
| 0x23F1000（扇区 73608） | **请求页**：`CHSB`+`target=1`+`~target=0xFFFFFFFE`+`seq=0x6b2ba8e4`，余零 | rp_boot_b_page |
| 0x2401000（64KiB 槽） | 旧式选择器：`0x3–0x58` = 88B 无栈 trampoline（= `chv_abort_go`+`chv_halt` 字节序，`adr/sub/add/ldp×3/mrs CurrentEL/cmp #4/#8/msr vbar_elX/msr daif/mov sp/br x10/wfi`）；`0x80–0x8A8` 数据槽=全零（运行时填装）；`0xf000–0xf2ff` = **FD 前缀镜像+SEC TE 段表镜像**（FD 定位/校验元数据） | lv_sel |
| 0x2411000（112B shim 槽） | **全零**（旧封装把 shim 嵌入 FD 前缀，本槽闲置） | lv_shim |
| 0x2411070 | **FD 件（4MiB）**：`[0x0–0x2f8f 零][0x2f90–0x2fff 112B Mu BootShim][0x3000– FVMAIN_COMPACT]` | lv_fd（拉取 3MiB，顶部 1MiB SECFV 未捕获——见开放项④） |

- FD 前缀 shim 逐字节 = Mu BootShim ABI（`ADR x1,_Payload`@0、`B`@4、`FD_BASE=0xA7100000`@8、`FD_SIZE=0x400000`@0x10、`ARMd`@0x38、拷贝循环 `mov x4,x1/mov x5,#0xA7100000/cmp/b.eq/mov x6,#0x400000/ldp-stp 16B/subs/b.ne`@0x2fd0、`BR x5`@0x2ff8），sha256 `678b328f7669a4422925e6b097b503d0c83d98eddfc42b81da3ac6d4a2f7496f` = **ee7ef6b CI 合体 json 的 shim_sha256 逐字相同**。
- FD 前 0x3000 = 旧式封装（零 pad+尾部 shim）；**CI 新封装 FD = FV@0x0 标准布局**（前端 0x3000+ 为 SEC 代码区，reset vector 在 FD 基址约定自洽）——封装风格代差实证。
- FV@0x3000：`_FVH`、FS GUID `78e58c8c-…`（FFS2）、声明 len 0x400000；文件① SEC（`FREEFORM_SUBTYPE_GUID` 244B 段 + **TE 映像 69,292B**）② FVIMG（`GUIDED EE4E5898-…LZMA` 679,505B → 解压 **3,797,000B 内层 FVMAIN**）。
- FV 入口分支：`FV+0x0` = `0x14000400`（B 指令）→ FV 头部即可执行入口（shim `BR x5`→FD 基址后落此分支）。
- 内层 FVMAIN：`FvNameGuid=ba59536dc112f24d8434f3a1d284653f` = **FDF `6D5359BA-12C1-4DF2-8434-F3A1D284653F` 逐字一致（G5 闭合）**；58 个 FFS 文件（模块指纹）：DevicePathDx/DiskIoDx/PartitionDx/EnglishDx/FatDx/**CaiHongUfsHc**/UfsPassThruDx/ScsiBus/ScsiDisk/**CaiHongSpmiKeys**/**CaiHongFdtDx**/BdsDx(379KB)/HiiDatabase/EmbeddedMonotonicCounter/SimpleTextInOutSerial/RealTimeClock/PrintDx/ConPlatformDx/ConSplitterDx/GraphicsConsoleDx/**SimpleFbDx**/DxeCore/PcdDx/ReportStatusCodeRouter/StatusCodeHandler/RuntimeDx/ArmCpuDx/ArmGicDx/Metronome/ArmTimer/ResetSystemRuntime/CapsuleRuntime/VariableRuntime/WatchdogTimer/SecurityStubDx/UsbBusDx/UsbKbDx/UsbMassStorageDx/Shell/AcpiViewApp/RamManagerDx/SmbiosDx/SmBiosTableDx/AcpiTableDx/AcpiPlatformDx/AcpiTable(freeform)/MassStorageDxe/BootGraphicsResourceTableDx/SetupBrowserDx/**BootManagerMenuApp**/MsBootPolicy/UFPLoader/ufpdevicef/BootLogo.bm/NoBootOS.bm/MassStorage.bm/**CaiHongDiag**。
- 部署 FD 全件 sha256 `96ea05b3031b315dad991cd149e17a2fc803705baa42e29326559fc61ff3cf8f`；FV 部分（0x3000 起 3MiB）`11336c26ed58f041552e274101b98c391668418f64ed91bfa8d59d172aeb4cb7`。

## 2.5 二次窗活体状态转换（2026-12-24 当日；用户刷入 CI v5 合体 + bootswitch 重写请求页）

> 首窗（本批前段）拉取的 `lv_sel/lv_shim/lv_fd/lv_fd4/deployed_facts.json` = **旧手工封装 staged 状态**（选择器=88B 无栈 trampoline+FD/SEC 镜像@0xf000、shim 槽空、FD=前缀封装件）；二次窗拉取的 `boot_b-live.img`（201,326,592B 全量）= **用户当日刷入的 CI v5 合体**。两状态并存于本批记录，勿混读。

- **刷入件 = ee7ef6b `caihong-combined-default-uefi` 家族变体**（与 CI 变体逐区域比对：header/选择器槽/shim 槽/FD 区/尾 **五区全部逐字相同**；**仅请求页 1 页不同**——刷入件页 seq=`42b82b6b`（CI 构建时戳），活体页 seq=`e4a82b6b`（bootswitch 事后重写，target=1 保持）。
- 活体 code1 = `B → krel 0x2400000`（选择器槽载入基址）= **request 模式激活**（boot_a 对照：code1=stock stext 未动）。
- 活体选择器槽 = v5 4272B 选择器（槽 sha `0d0df0cc…`=CI 逐字；反汇编实证：`adr x8,self; adr x10,#0x2401800(chv_vectors); mov x9,sp; str x9,[x10,#0x898]; mov x1,x8; mov x9,#0xfe00; add sp,x8,x9; b selector_main` + selector_main 内 `mov w11,#0x5342; movk w11,#0x4348,lsl#16` = CHSB 魔数构建 → 请求页读取逻辑=bootselect.c v5 逐字对应）。
- 活体 shim 槽 = 112B Mu BootShim（`678b328f…`，非空）；活体 FD 区 = **be8658e（iter3.83）诊断 FD 逐字**（区 sha `bf97fc7f…`=ee7ef6b json `fd_sha256` 逐字）——CI FD = 标准 `[FV@0]` 布局（FV 入口分支 `00040014`@0），**无前缀、无内嵌 shim**（首窗旧件的「前缀封装」=旧手工构建器风格，非 CI 风格）。
- 设备侧即时状态：刷机后已重启（`ro.boot.bootreason=reboot,userrequested`，slot `_b`，verifiedbootstate=orange），抓取时设备在 Android（输入节点列表活体）——**四判据测试由用户在设备侧进行中**（本批不打扰）。
- FD 入口约定悖论破解（对两状态通用）：**FD 基址执行约定 = FV 入口分支**——stock FD（ELF 封装，e_entry=0xA7000000=FD 基址）FV+0 = `da390014`（B 指令），我方 FD FV+0 = `00040014`（B 指令）→ Mu BootShim `BR x5→FD_BASE` 落地即 FV 入口分支→SEC，br-to-base 自洽（此前「执行 FV 头零」悖论不成立）。

## 3. 部署件 vs CI 对账

- ee7ef6b（build-combined-boot run 51314745645）五变体 json 全记录：stock boot_b sha `e4890b8e…`（与 EXPECTED_SHA 一致）、`fd_sha256=bf97fc7f5862eec5…`（=be8658e/iter3.83 诊断 FD 逐字）、shim 112B `678b328f…`、selector：request 变体 4272B `d5d0f535…`（v5）、nokeys 100B `ada59cfb…`、probwrite 112B `a8283681…`；布局常量 req@37687296/selector@37752832/shim@37818368/fd@37818480/payload_end=42012784/`new_kernel_size=42016768`（=部署件 kernel_size 逐字）。
- **部署选择器 88B ≠ 全部 CI selector 变体**（4272B/100B/112B）→ 部署选择器=pre-v3 旧件（git 史：99ab1f3 起 v3 才有栈；「old 76B/nokeys 88B were stackless」注释坐实）。
- **首窗旧件 FD FV 部分与 85 个 CI 诊断 FD 前 3MiB 逐字比对均不一致**（EDK2 构建非比特复现）；模块指纹 57/57 与 a41232b/abc5475/be8658e 三 iter 逐字相同 → 旧件 FD = be8658e 时代源码 iter 的 CI FD + 手工 0x3000 前缀封装；旧件比特级 iter=开放项②（低优先）。
- **二次窗活体 FD 区 = be8658e（iter3.83）诊断 FD 逐字**（区 sha `bf97fc7f…` = ee7ef6b json fd_sha256）→ **活体 FD iter 闭合**（ee7ef6b 合体消费的同一 FD）。
- 行为模型（自洽解释）：分区合体=**载荷 staged、未激活**（Android 每日正常启动 + Windows 日常走 RAM-boot `Mu-caihong-0.img` 流程）；请求页 target=1 为 v5 激活预写（bootswitch 12-23 写入）；code1 状态=开放项①。

## 4. ACPI 活体（G4 闭合）

- 部署 FD 内层 FVMAIN 的 AcpiTable freeform 文件内（校验和验证通过）：**DSDT**@内层 0x1ec70c len=456 rev2 `OEMID='CAIHG '` `TableId='CAIHDMI '` OemRev=0x20261220 Creator=INTL；**FACP**@0x1ec8d8 len=276 rev6 `QCOM  `/`QCOMEDK2` 0x8635；**SSDT-GPU0**@0x1ecefc len=208 `CAIHNG`；**SSDT-INPUT**@0x1ecfd0 len=455 `CAIHNG`；**APIC(MADT)**@0x1ecb3c len=728 rev5 `QCOM  `/`QCOMEDK2` 0x8650；**GTDT**@0x1ec9f0 len=156 `QCOM  `/`QCOMEDK2` 0x8635。（6 张表提取物**当时未推** info 仓 evidence/82——2026-12-25 审计核实；未脱敏提取物在本地 参考资料/实机会话-2026-12-24/boot/acpi_tables/，bundle 已 staging 待推。）
- stock 侧：uefi_a/b 分区（5MiB，a==b 逐字 `51054d83…`）= **ELF 封装**（PT_LOAD 3MiB FD@文件 0x1000→内存 0xA7000000，**e_entry=0xA7000000=FD 基址**；第二 PT_NULL 段 0x141c=元数据）。**stock FD 结构全解**：外层 FV（3MiB，无 FvNameGuid 扩展头）=[PAD 0xfa0][SEC 324KB（RAW 0xf34+TE 0x4e0cc）][FREEFORM `uefiplat.cf` 4KB 专有][FVIMG1 gzip-guided 3.9MB→DXE FV 56 文件][FVIMG2 gzip-guided 3.9MB→第二 FV 60+ 文件]。**stock 模块清单要点**：VerifiedBootDx/ShmBridgeDxe/ScmDxe/TzDxe/PsStateDx/HALIOMMU/PmicDx/ClockDx/SPM/ChipInfo/PlatformInfo/DALSysem/HWIODxe/DALTLM/Smem/CmdDb/Rpmh/Npa/ULog/Vcs/FeatureEnablerDx/DisplayDx(277KB)/GpiDx/**ButtonsDx（stock SPMI 键驱动）**/SP（stock SPMI）/Sdcc/UsbfnDwc3/Xhci/UsbBus/UsbKb/UsbMassStorage/UsbMsd/UsbDevice/**UsbConfigDx（=Invoker UsbCfg 唤醒协议的 stock 实证路径）**/PIL/PILProxy/SecRSA/ASN1X509/FvSimpleFileSystemDx/RmVm/OGaugeAuth/SerialPort/OplusSecurity/QcomCharger×2/Phoenix×2/OplusVibr/Tsens/Limits/DDRInfo/QcomBoardInfo/**FREEFORM 配置文件族：`BDS_Menu.cf`(3004B)/`SecParti.cf`(5044B)/`logo1.bm`/16 个面板 XML（含本机 `Panel_csot_nt36532_2120_3000_dual_dsc_144hz_vid.xml`）**+ 131KB 启动 app（UI 名「Eb…」）。**stock 无 BdsDxe/UiApp/BootManagerMenuApp/Shell** → stock BDS 架构=最小 DXE 派发+启动 app+**FV 内配置文件**（=SunUEFI/Silicium「BDS_Menu.cfg 入 FV」模式的 stock 原型，蓝图 G3 的参照原点）。**stock DSDT=运行时由 DT 生成**（FD 内无静态 DSDT；AcpiPlatform 从 ABL 保存的 FDT 派生——与 build.sh IortDtDxe 注释同源模式）→ G4 stock 值=生成器常量（=Invoker 模仿的 `QCOM  `/`QCOMEDK2`）。stock 提取物（专有，未脱敏/仓外）：`dd/stock-fd/`（BDS_Menu.cf/SecParti.cf/logo1.bm/面板 XML/uefiplat.cf/Eb app/stock 模块清单）；小件副本同步入 info 仓 evidence/82（私有仓相机 vendor 文件先例）。**〔2026-12-25 审计 BUG-6 返工勘误：此句「同步入 evidence/82」当时未推——info 仓 99f5339 无 evidence/82（审查层 git ls-tree 核实）；与 L4/L63/L110 同批更正，bundle 已 staging 待推。**〕

### 4.1 stock BDS 架构（R3 设计原点）

- **stock FD = Silicium 系**：BDS = `QcomBds`（pl1，119KB，GUID `81aa505a-aec3-0846-a0e3-41a2e69baf94`，固件日志 `[Bds]` 前缀即它）；启动 app = `Ebl`（高通 EDK2 bootloader，131KB，GUID `4a35ef3c-7a3b-1945-ad70-72a134698311`，pl1/pl2 双 FV 部署）；**无独立 BdsDxe/UiApp/BootManagerMenuApp/MsBootPolicy 模块**（Microsoft 启动策略内联于 QcomBds）。
- **`BDS_Menu.cfg`（2944B 文本 INI，FREEFORM GUID 族 `8e831da9-…`）= Silicium BdsDxe 的菜单配置文件**：`[BDS Menu]` 段 + `Indent/FirstRow/DefaultSelect` + 条目 `Label = "…"`/`App = <名>`/`Arg = "…"`；stock 条目 = Exit BDS Menu（App=Exit，条目 0 约定「do NOT change」）/Enable|Disable Secure Boot（SecurityToggleApp）/Enable|Disable Debug Policy（DebugPolicyToggleApp）/Config PPI display/Provision RPMB 等——**stock 菜单 = issuer 设置菜单（非 OS 选择器）**；OS 启动走 QcomBds 自动路径（MsTemp→bootmgfw）。FV 内配置文件族（同 FREEFORM GUID 族）含 48 个面板 XML + PanelSimConfig.csv + uefipil.cfg + QcomChargerCfg.cfg + logo1.bmp → **stock =「配置文件入 FV + FvSimpleFileSystem 读取」架构（SunUEFI 产品 FD 预处理模式的 stock 原型，蓝图 G3 的参照原点）**。
- **R3 设计输入**：①我方 BdsDx（379KB Silicium BdsDxe + PlatformBootManagerLib 覆盖）同款菜单机制可用（蓝图 G3「BDS_Menu.cfg 裁剪版入 FV」= stock 实证路径）②stock 菜单=设置类；我方菜单=OS 选择器类→条目枚举走 Boot####/BmEnumerate（R1 评估）+ QcomBds 自动路径对照③`SecParti.cfg`（4984B，RPMB/GPT 分区供给配置，TZ VersionNum 0x0100 门控）= stock 分区供给格式参考④ButtonsDxe（pl2，stock SPMI 键驱动）+ SPMI（总线，pl1）= 我方 CaiHongSpmiKeys 的 stock 对照⑤DisplayDxe（277KB + 面板 XML 族）= stock 显示路径（我方 SimpleFb 路线对照）⑥Ebl = stock 的 EDK2 shell/bootloader app（我方 Shell+BootManagerMenuApp 双 app 的 stock 对应物）。
- 结论：启动链无 OEM ID 校验（我方 `CAIHG` DSDT 每日进 Windows 实证）；Invoker 的 `PcdAcpiDefaultOemId "QCOM  "/OemTableId 0x2020303536384D53/OemRevision 0x8650` = 其产品 FD 保真模仿；我方 DPS 三件套当前未设（DSC 无此三项）——**维持 R1 评估后补，优先级下调为「保真对齐」**。

## 5. stock BDS / ESP / BCD 活体

- **uefivarstore（sde78，512KiB）dump：UTF-16 `BootOrder/Boot0000/…` 零命中 = 空 varstore**；uefi 分区无 `BootManagerMenu` 字符串命中。stock Windows 启动经 **MsBootPolicy 固定路径**（日志 `[Bds]Booting MsTemp` + `Loading driver … bootmgfw.efi`），不依赖 Boot#### 变量。
- ESP（sda15，只读挂载）现状：`\EFI\BOOT\BOOTAA64.EFI`=3,120,648B 原厂回滚件（=bootmgfw 同尺寸）；`\EFI\CAIHONG\SimpleInitMain.efi`（8,404,992B，sha `8CCE1F0C…`=崩溃件）+ `bootmanifest.toml` 残留；`simpleinit.uefi.cfg`；**无 `\EFI\Android`**；`\EFI\Windows-UEFI-CA-2023`；`drivers\caihongprobe`（触摸探针包）；BCD 树=标准 Windows 链（BootManager/Loader `{7619dcc8/9}`、Resume `{4636856n}`、Setup `{1afa9c49}`、memdiag `{9dea862c}` + 可疑自定义 `{e3d5269f-f004-11ee-81a3-a06ca33daf8d}`×3、「FirmwareModified」元素）；`\boot\boot.sdi`+`\sources\boot.wim`(1GB) 在 ESP。
- BCD 设备串：`Volume15\EFI\Microsoft\Boot\BCD`、`\EFI\Microsoft\Boot\bootmgfw.efi`、`\windows\system32\winload.efi`、`\sources\boot.wim`（Setup）。
- 请求页写者=Windows 侧 `bootswitch.ps1`（GPT 解析+magic 门控 raw writer，tools/combined-boot/windows/）。

## 6. 日志族与输入/显示/GPU 活体

- `caihong-log-109/109b`（12-22 崩溃窗口，全 24K 环）机制见 §1；`110–129/run` = 正常启动（`[Bds]Booting MsTemp`→bootmgfw→`[KEP] Winload .text Memory Range`）；伴生 UFS quirk（`UfsExecScsiCmds Target Failure`×8、`ScsiDisk IsWriteProtected Device Error`、`ConvertPages range` 失败）= 已知项。ESP 现行 `caihong-log.txt` 尾部 `[Bds] Connect ConIn failed - Not Found!!!`（stock FD 无输入设备的启动例证）。
- 输入节点（getevent -lp）：`pmic_pwrkey`(POWER)/`pmic_pwrkey_resin_bark`(POWER)/`pmic_resin`(VOLUP)/`gpio-keys`(VOLDOWN)/`pogo_wakeup`(POWER+028e/028f)/`Button Jack`(VOL±)/touchpanel(ABS_MT 21199×29999)/touchpanel_pen/Pencil/haptics —— SPMI 键食谱的活体节点证据。
- 显示：DRM card0-DP-1 disconnected、card0-DSI-1 connected（3000x2120x{30,48,50,60,90,120,144}vid）；`/sys/class/graphics` 不存在（无 fbdev 模拟，DRM-only——选择器 v5 帧缓冲探针走 DRM 或 FD 内 GOP）。
- GPU：kgsl-3d0 全在（`gpu_model=Adreno750v2`，频率表 231/310/366/422/500/578/629/680/720/770/834/903MHz，空载 366MHz）。
- 内存图（活体 DT chosen/memory）：RAM 0x880000000-0x8af700000 + 0x8b0000000-0x8b5f00000 + 0xa00000000-0xc00000000 + 0x8c0000000-0xa00000000 等（16GB）；**保留区 0xd5100000-0xd8000000(47MB)**；`reserved-memory/splash_region reg=(0xd5100000, 0x2b00000)`（43MB）+ `soc/disp_rdump_region@d5100000 reg=(0xd5100000, 0x800000)` —— splash/显示保留区基址实证（选择器 v5 帧缓冲探针目标）。
- 分区事实（by-name）：esp=sda15(1GiB)、uefi_a/b=sde1/sde36(5MiB)、uefivarstore=sde78(512KiB)、windows=sda17、boot_a/b=sde13/sde48、splash_odm=sda12、splash_a/b=sde29/sde63、xbl_a/b=sdb1/sdc1、abl_a/b=sde10/sde45、logdump=sde76、logfs=sde75、xbl_ramdump_a/b=sde30/sde64、xbl_sc_logs=sde88、dtbo_a/b=sde17/sde52。

## 7. 开放项（更新于二次窗后）

1. ~~code1 是否已 patch~~ **已闭合**：活体 code1=`B→选择器槽 krel 0x2400000`（request 模式激活；boot_a 对照=stock stext）。首窗旧状态的 code1 未拉取（页 2 不在首窗抓取范围）——旧 staged 件激活史=推断（行为模型=Android 每日正常启动，旧选择器 trampoline 静态数据槽为零，若旧 code1 已指 trampoline 则走 ABL 槽位回退/未激活；不影响活体结论）。
2. ~~部署 FD iter~~ **活体态闭合**（=be8658e/iter3.83 逐字）；首窗旧件 FD 的比特级 iter 仍开放（模块指纹=be8658e 时代源码；字节差异=EDK2 非比特复现或前缀封装重排，低优先）。
3. ~~Mu BootShim `BR x5→FD_BASE` 入口约定~~ **已闭合**：FD 基址执行约定=FV 入口分支（stock `da390014`@FV+0，我方 `00040014`@FV+0；stock ELF e_entry=0xA7000000=FD 基址实证）→ br-to-base 落地 FV 分支→SEC。
4. ~~部署 FD 顶部 1MiB 未捕获~~ **已闭合**：二次窗起活体=CI FD（FV@0 单 FV，无独立 SECFV 顶部区；SEC=外层 FV 首文件 TE 69KB）；CI 完整 4MiB FD 85 件本地全有。
5. 旧手工合体构建器脚本身份（git 史 2ed81a7 起为 CI 时代；此前本地脚本未入库）——不影响事实闭环，影响「复现」口径。
6. ~~四判据实测结果~~ **2026-12-24 当场回报：①③④ 通过**（① default-uefi 不按键冷启动直接进 Windows，无菜单画面=v5 纯后台跳转设计吻合，无 900E/橙屏；③ target=1 态 3 秒内按住音量下→本次改道进安卓、下次冷启动仍进 Windows=单次不持久吻合设计；④ nokeys 变体 fastboot boot RAM 零写入→直接进 Windows 无 900E）；**② default-android 待请求页切页**（bootswitch.ps1 用户未定位；切页=写类操作，待授权/用户自跑）——追记入 info 仓 `evidence/83-four-criteria-field-test-20261224.md`。

## 8. 产物位置（含状态标签）

- `boot/lv_sel.bin`、`lv_shim.bin`、`lv_fd.bin`、`lv_fd4.bin`、`deployed_facts.json`、`rp_boot_*` = **首窗旧手工封装 staged 状态**（历史件）。
- `boot/boot_b-live.img`（201,326,592B 全量）+ `live_code1_a/b.bin` = **二次窗活体状态**（用户刷入 CI v5 合体后；当前真源）。
- `ci-artifacts/ee7ef6b-x/` = CI ee7ef6b 五变体 img+json+sha256 清单（刷入件来源）；`ci-artifacts/fd-*/` = 4 件诊断 FD；`ci-artifacts/fds2/` = 85 件 CI 诊断 FD zip（iter 对账用）。
- `dd/` = 11 个分区 dump（uefi_a/b、uefivarstore、misc、devinfo、dip、abl_b、xbl_b、splash×2、dtbo_b、logdump 头、xbl_sc_logs、ramdump 头）。
- `staged/extracted/` = 历次暂存包（崩溃日志族 109–129、dt_full.txt、reqpage.bin、ct.sys、esp_head.bin 等）。
- `esp/` = ESP 关键件（caihong-log.txt、simpleinit.uefi.cfg、bootmanifest.toml、SimpleInitMain.efi、bcd、bootaa64、SecureBootRecovery）。
- `live_getprop.txt`、`live_partitions.txt`、`live_sda_layout.txt`、`live_drm.txt`、`live_keys2.txt` = 活体只读输出。

- 未脱敏原件（仓外严禁入库）：`未脱敏/2026-12-24-adb-live/`（boot/dd/esp/staged/extracted/ci-artifacts/fds2 子目录；含 85 件 CI FD zip、ee7ef6b 五变体 img+json、11 个分区 dump、崩溃日志族、请求页/选择器/FD 活体件）。
- 主仓：本文（脱敏结论）。
- info 仓（**待推**——2026-12-25 审计核实 origin/main=99f5339 无 evidence/82；bundle 已 staging 于 分对话/预工作/uefi-image-bugfix/evidence-82-bundle/）：`evidence/82-forensics-20261224-live.md` + `evidence/82-forensics-20261224-live/`（deployed_facts.json、6 张 ACPI 表、模块清单、布局常量）。
