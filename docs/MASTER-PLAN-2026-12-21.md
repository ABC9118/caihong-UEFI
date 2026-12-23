# caihong（OnePlus Pad Pro / OPD2513 / SM8650）Windows on ARM 开发总计划

> 版本：2026-12-21 v1（全新重做）
> 状态：**本计划取代**此前的阶段 1C/2/3/4 路线、`docs/archive/roadmap.md`、`docs/stage3-peripheral-bringup-plan.md`、`docs/stage4-gpu-bringup-prep.md` 中的优先级与推进顺序。旧文档保留为资料与证据索引，不再作为执行顺序依据。
> 依据：两个私有仓库当前 HEAD（`caihong-woa` `a955d7a`、`caihong-woa-info` `5b7a05b`）、本地 `仓库/caihong-woa/` 全部文档与脚本、`C:\Users\ABC32\caihong-woa-readonly\厂商\联想小新\` 资料包（12 个 zip，703 MB）、2026-12-21 真机 adb（root）实测、GitHub 公开仓库与网页检索。
> **2026-12-23 状态注记（memory-bootstrap 加）**：优先级与边界仍生效；§2 现状快照（基于 `a955d7a`/`5b7a05b`）与部分待办已被 12-22→12-23 进展超越——完整 Windows 已进桌面（PROJECT-STATE §7 #67）、触控/按键部署链就绪（#68）、合体 boot M0–M2 落地 + 请求页切换真机实证（#69）、selector v5（#70）、输入/GPU/多系统三分析收编 docs/（#71/#72）。**当前进度与前沿一律以 `docs/PROJECT-STATE.md` §0/§4.3 为准。**

---

## 1. 目标与工作边界

### 1.1 最终目标（用户已确认的范围）

- **日用级 Windows 11 ARM64** 在 caihong 上运行：能稳定进桌面、能操作、能联网、能充电、能回 Android。
- **必须工作**：启动/存储安全、显示（先 GOP 出画面，后 GPU 真加速）、触摸、按键、Wi-Fi、蓝牙、音频、电池/热管理。
- **GPU**：目标不是“能出画面”，而是高负载下 Adreno 750 真正参与渲染；路线为**移植**现成 Windows 驱动，不自写。
- **排除**：相机（用户明确不需要）；modem/基带（不需要）。传感器、手写笔、NFC、外接显示为加分项。
- **安全目标**：Android 必须保持可启动；任何实验不得破坏 LUN0 上 Android 分区与 LUN4 启动链。

### 1.2 本机镜像与工具

| 项 | 值 | 出处/备注 |
|---|---|---|
| WinPE | 28000（BYDJ PE v4.0.3） | `D:\agent工作区\PE\BYDJ-PE-v4.0.3.iso`，ESP 已部署 |
| 完整 Windows | 11 Enterprise LTSC 26300 ARM64 | `D:\agent工作区\ISO\zh-cn_windows_11_enterprise_ltsc_2026_arm64_dvd.iso`（7,816,478,720 B） |
| 已 apply 的 Windows 卷 | `D:\agent工作区\winbuild\windows-ntfs.raw`（42,947,575,808 B，裸 NTFS，偏移 0 为 NTFS 引导扇区） | 已含 SanPolicy/SetupComplete 痕迹（本计划编写时 mmap 扫描到 `SanPolicy`、`SetupComplete.cmd`）。**尚未刷入 sda17** |
| Python | `C:\Users\ABC32\AppData\Local\Python\pythoncore-3.15-64\python.exe` | — |
| ADB/Fastboot | `C:\platform-tools-latest-windows\platform-tools\` | 设备 `6b0b02a` |

### 1.3 工作方式约束（用户 2026-12-21 明确）

1. **助手不允许执行 boot/reboot 镜像**；所有镜像启动由用户手动完成。
2. 助手可以推送代码；**推送后严禁等待构建**，立即做其他工作或汇报；构建成败由用户告知。
3. 要求用户测试构建时，**必须给出构建号 / run 号**。
4. **非必要不允许盲猜**；必须推测时明确标注“推测”并征得同意。
5. 设备 adb 在线期间可随时只读收集数据（本轮已收集，见 §2）。
6. 汇报固定两段式：“我现在做了什么” + “接下来打算做什么”；汇报前先更新 `docs/PROJECT-STATE.md`。

---

## 2. 现状快照（2026-12-21 实测与仓库证据）

### 2.1 真机 adb 实测（本次采集，root）

| 项 | 实测值 |
|---|---|
| 设备 | `OPD2513` / `OP6547L1`，`ro.build.display.id=OPD2513_17.0.2.300(CN01)`，slot `_b`，`verifiedbootstate=orange`，adb root（KernelSU） |
| 内核 | `6.1.157-android14-11-o-g0b12acfd4d40`，Android 17 |
| SoC | SM8650 Pineapple，2×A520 + 5×A720 + 1×X4，16GB LPDDR5X |
| GPU | `gpu_model=Adreno750v2`，`qcom,chipid=0x43051401`；频率 12 档 `903/834/770/720/680/629/578/500/422/366/310/231 MHz`；KGSL 节点 `3d00000.qcom,kgsl-3d0`；KGSL-SMMU `kgsl-smmu@3da0000`（`qcom,qsmmu-v500 qcom,adreno-smmu`） |
| 显示 | `msm_drm`，`qcom,mdss_mdp@ae00000`；面板 `csot_nt36532_2120_3000_dual_dsc_144hz_vid`；DSI ctrl `ae94000/ae96000`，PHY `ae95500/ae97500` |
| 触摸 | `spi0.0` modalias `spi:nf_nt36532`；挂 `ac0000.qcom,qupv3_1_geni_se@ac0000/a90000.spi`；input `touchpanel`/`touchpanel_kpd`/`touchpanel_pen` + UHID `OnePlus Pencil`；固件目录 `/odm/firmware/tp/23926/`（`FW_NT36532_HUAXING.img` 250,064 B） |
| 音频 | ALSA card0 `pineapple-mtp-snd-card`；I2C `13-000e wcd939x-i2c`；I2C 4/7 上 6 颗 `aw882xx_smartpa`（0x34/0x35/0x37 ×2） |
| 背光 | `ktz8866-i2c-slave` @ i2c-12/14 0x11 |
| 蓝牙 | DT `soc/bt_kiwi` compatible `qcom,kiwi`；UART 节点 `898000.qcom,qup_uart`（另有 `89c000` 调试控制台、`a9c000`）；`/vendor/bt_firmware/image/` 有 `hmtbtfw20.tlv`、`hmtbtfw10.tlv`、`hmtnv20.*`；内核模块 `btpower.ko`、`qbt_handler.ko`、`cnss2.ko` 等；有 `qcom,qbt_handler`、`soc:bt_kiwi` |
| Wi-Fi | PCIe `0000:01:00.0` `17cb:1107`（WCN7850），上游桥 `0000:00:00.0` `17cb:0113`；`wlan0` 在线；内核 `cnss2.ko`/`icnss2.ko` |
| USB | `ssusb@a600000` / `dwc3`，QSCRATCH `0x0A6F8800`；内核 `dwc3-msm.ko`、`phy-msm-snps-eusb2.ko`、`phy-msm-ssusb-qmp.ko` |
| 电源/热 | `battery` 94% 4.321 V；`ucsi-source-psy-soc:qcom,pmic_glink:qcom,ucsi1`；热区 `pm8550-bcl-lvl0/1` 等；内核 `pmic_glink.ko`、`qcom_glink*.ko`、`qcom_q6v5_pas.ko`（ADSP）、`adsp_loader_dlkm.ko` |
| 输入按键 | `gpio-keys`(input0)、`pmic_pwrkey`(input2)、`pmic_resin`(input3) 等（SPMI `c42d000.qcom,spmi` PMK8550 PON） |
| UFS | `sgdisk --print /dev/block/sda`：472.2 GiB，4K 扇区；sda13 super 14 GiB、sda14 userdata 306.8 GiB、**sda15 esp 1 GiB EF00**、sda16 msr 16 MiB、**sda17 windows 149.7 GiB 0700**；sde 为 Android 启动链（A/B）；6 LUN |
| Windows 分区 | `sda17` 首 512B 全零（**尚未刷入**） |
| ESP | `sda15`：`efi/`、`boot/`、`bootmgr.efi`、`sources/boot.wim`（988,477,464 B，2026-12-21 21:37，含 hwprobe TLMM 驱动与 `probe-run.cmd` v4）、`drivers/`；`EFI/Microsoft/Boot/BCD` md5 `f34818f664a6bab04c6e0ba5e1d305fa`（默认项 `Windows Setup`=PE，`testsigning`/`nointegritychecks`=Yes） |
| GPU 固件 | `/vendor/firmware/`：`gen70900_aqe.fw`、`gen70900_sqe.fw`、`gen70900_zap.mbn`、`gmu_gen70900.bin`（另有 gen71100 系列） |
| 内核模块 | `/vendor/lib/modules/` 含 `msm_kgsl.ko`、`msm_drm.ko`、`msm_video.ko`、`wcd939x_dlkm.ko`、`wsa884x_dlkm.ko`、`oplus_audio_aw882xx.ko`、`oplus_audio_tfa98xx_v6.ko`、`q6_dlkm.ko`、`audio_prm_dlkm.ko` 等 |

> 采集脚本与原始输出：本轮未入库（`%TEMP%\qwenwork\collect20261221.sh/.out`）。需要归档时整理进 `release-repo/docs/device-adb-20261221/`。

### 2.2 仓库与已有成果

| 领域 | 状态 | 证据 |
|---|---|---|
| UEFI | Mu-Silicium 板级；WinPE 桌面已达成（iter3.45/run#85/`0b8fe35`）；UFS bounce、ACTLR=0、gFdtTableGuid、giulia ACPI 表、PPTT 生成器、SMBIOS、按键 SPMI、RfsProtection no-op | `docs/stage1c-real-device-evidence.md` §AV、`docs/PROJECT-STATE.md` §7 |
| ACPI | `SSDT_input`（含 TSC1 touch + CLKC/GIO0）、`SSDT_gpu`（`QCOM0750`）、`AcpiTables.inf` 已接入；MADT/FADT/GTDT/DSDT(giulia 353B)/PPTT | `acpi/asl/`、`uefi/caihongPkg/AcpiTables/AcpiTables.inf` |
| 诊断 | `CaiHongDiag` 只读诊断、`caihongprobe.sys`（v1.0.0.4 TLMM-only，CI 已构建签名，run `50811894642`） | `scripts/stage3-drivers/hwprobe/` |
| 触摸驱动 | `caihongtouch.sys` 已从 `tb710touch` 移植（3000×2120、本机固件、ACPI\NVT36532）、CI 构建签名、WinPE 注入钩子 | `scripts/stage3-drivers/touch/`、`docs/stage3-usb-touch-input-porting.md` |
| USB PHY | `CaiHongUsbPhy` iter3.47 真机崩（XPU 拦 GCC/TCSR 裸写）→ iter3.48 下线，源码保留 | 同上 |
| Windows 镜像 | `windows-ntfs.raw` 已备（42.9 GB，裸 NTFS）；未刷 sda17 | `docs/stage3-install-boot-plan.md`、本计划 §1.2 |
| ESP 控制面 | `scripts/stage3-esp-bootstrap/caihong/`（run/recon/gpu）已烘进镜像（SetupComplete → CaiHongLoop） | 本轮 mmap 验证 raw 内含 `SanPolicy`、`SetupComplete.cmd`；`CaiHongLoop` 字符串未直接命中（需首启验证） |
| 联想 TB710FU 包 | 12 zip 全量分析；驱动源码/二进制在 `%TEMP%\qwenwork\woa-all\woa-drivers\`（原包在工作区 `厂商/联想小新/`） | `docs/lenovo-tb710fu-package-analysis.md` |
| 证据库 | 01–76 证据整理完毕；info 库 HEAD `5b7a05b` | — |

### 2.3 同 SoC / 同类参考项目（本轮重新核对）

| 项目 | 平台 | 关键状态 | 对本机的意义 |
|---|---|---|---|
| `0Re0-8192/rm9-windows-arm64`（真机红魔 9 Pro，SM8650） | SM8650 | **2026-11 状态**：启动 Windows 11 ARM64（28000 / 24H2 26100 VHDX）；UFS 六 LUN + 写保护；8 核；GOP 桌面（无 GPU 驱动）；触摸 HID + 电源/音量键；电池/热（ADSP+TSENS+断电）；USB device/host；**Wi-Fi WCN7850 可用**；未做：GPU/音频/蓝牙/相机/传感器 | **同 SoC 最强证据**：Wi-Fi、热/电、USB、输入可沿用其方法；也确认 GPU/音频/蓝牙在 SM8650 上没有现成开源方案 |
| `Stvev25/giulia-uefi-acpi`（SM8650） | SM8650 | WinPE 到 cmd；完整 Windows 26300 内核早期挂起；KEP 26300 需补 semester | 我们 PE 已通，但**完整 Windows 首启仍可能在早期内核挂**，需预留诊断方案 |
| `Axiang-dev/uefi-caihong` | 同设备 OPD2404 | 厂商二进制 UEFI 链；BDS 菜单；Internal Storage 可见 | 参考（闭源二进制，不直接用） |
| `yake1145141/caihong-uefi-bringup` | 同设备 OPD2404 | 失败地图/硬件矩阵/ACPI 补丁 | 参考 |
| `upstream-ref/oneplus-open-windows`（SM8550 OnePlus Open，包内） | SM8550 | 文档声称：OpenBtTransport（WCN7850 蓝牙经 SE14 UART）冷启可用；OpenAudio（WCD938x+TFA 走 ADSP AudioReach/TDM）出声；OpenUsbHost（PNP0D10 + PMIC_GLINK VBUS）；OpenPowerLpi（C2/DRIPS）；Turnip/DXVK 尝试；GPU 加速仍在实验 | 方法论与驱动骨架价值最高（尤其蓝牙/音频/电源），数值必须按 SM8650/caihong 重测 |
| `WOA-Project/windows_silicon_qcom_lanai` | SM8650 | README 仍写 “Currently non functional — consider everything”；仓库 11.7 KB | 官方 BSP 侧仍无驱动可等 |
| `WOA-Project/Qualcomm-Reference-Drivers` | 笔记本平台 | 目录：1000/7180/7280/8180/8280/8380/8380PA/8480 等，**无 SM8650/Lanai**；Snapdragon X1/X2 是不同 GPU（X1-85/X2）与音频栈 | 不能直接取 SM8650 驱动；可作为通用 Qualcomm 驱动/安装方法参考 |
| GitHub 第三方 WCN7850 Win10 项目（`dhindsii79/QcProbe-Win10-WCN785`、`angeldead888/wcn7850-win10-driver`、`pyetrosafe/win10-wdi-ncm865-wifi`，2026-12 活跃） | WCN7850 | x64 Win10 逆向 WDI 驱动，测试签名，不带固件 | 仅作研究参考；非 ARM64，不满足本机需求 |
| 其它 | — | `qiunixing/llama.cpp` OpenCL 文档列 Adreno 750 为支持设备；Turnip 社区支持 Adreno 750（Android/Linux） | 说明 GPU ISA/软件栈有社区基础，但 Windows KMD 仍只有 Lenovo 包来源 |

### 2.4 联想 TB710FU 包中可直接利用的资产（同 SM8650）

| 资产 | 绑定/范围 | 可移植性判断 |
|---|---|---|
| `tb710gpu`（`Adreno750.sys` 242,176 B 最新版；源码 `hw.c/disp.c/msm.c/ddi.c/a740_sched.c`；UMD `adreno740_d3d11/12umd.dll`、`vulkan_freedreno.dll`、`adreno740_ogl.dll`；固件 `gmu_gen70900.bin`/`gen70900_zap.mbn`/`gen70900_sqe.fw`） | `ACPI\QCOM0750`、`ACPI\TB710GPU`；Class=Display；WDDM 2.7；不依赖 IORT（自管 KGSL SMMU CB） | **高价值但需大改**：`disp.c` 硬编码 TB710 面板 3200×2000、DSI 时序、SY7758 GPIO 背光；`ddi.c` 报 `A750.TB710FU.2026`、内存频率 3.2 GHz。caihong 需改为 3000×2120 双 DSI DSC、`htotal=1738/vtotal=2356@120Hz`、KTZ8866 I2C 背光；GPU 常量（chipid、12 档、KGSL/SMMU 基址）与本机实测一致 |
| `tb710gpuprobe`（11.5 KB 只读探针） | 读 cmd-db RPMh/ARC 与 DPU 时序实验 | 可先借其只读部分验证寄存器窗口/频率（须先改成本机安全域） |
| `tb710wcn`（42 KB 源码 + INF：`ACPI\TBI0001`） | WCN7850 MBI 中断桥（GICv3-MBI、ACPI→PCI 资源） | 机制适用；caihong MBI 同为 `0x17110040`；仍需 PCIe/MCFG/供电/IRQ 适配。另有 `patch_qcwlan.py` 与 `wcn7850/` 固件目录 |
| `tb710touch`/`tb710bt` | NT36532 / WCN7850 BT | touch 已移植为 `caihongtouch`；BT 可参考其固件下载逻辑（caihong 固件 `hmtbtfw20.tlv` 已在机内） |
| `tb710keys`（SPMI Observer + 自旋锁 + 保留位校验） | `ROOT\TB710KEYS`、`ACPI\TB710001` | 机制适用；caihong APID 已实测（PON=533、GPIO6=559）；UEFI 已有 `CaiHongSpmiKeys`，Windows 侧需类似驱动 |
| `tb710batt`（GLINK/IPCRTR/SMEM；eUSB2 0x7FD 禁区） | `ROOT\TB710BATT` | 机制参考；SMEM/IPCC/PMIC 值需本机核对；**0x7FD 禁区**写入电池驱动设计约束 |
| `tb710bl` | SY7758 GPIO 位敲 | **不适用**：caihong 是 KTZ8866 I2C@0x11，需新写 |
| `tb710cpu` / `tb710pep` | RPMh Command DB + DRV2 TCS、EPSS/PEP | RPMh 地址可参考；EPSS 档位必须用本机值（A720m 3148.8 等） |
| `tb710sensors`（`frpc.h`、`lanai_*` 注册表） | ADSP FastRPC + HID | 平台名 lanai 一致，参考价值高 |
| `tb710audio` | 仅 1 个文件 | **无直接价值**；改看 oneplus-open-windows `OpenAudio` 与 `open_audio.cpp` |
| `win-ssh`（OpenSSH-ARM64 + 安装脚本） | — | 可烤进 PE/Windows，但需先有 USB 网卡/设备链路或网络；当前 PE 无网络栈 |
| `wdk-arm64` / `wdk-26100` | 头/库 | CI 已等价具备 |

### 2.5 旧计划中必须抛弃/修正的结论

| 旧说法 | 新证据/修正 |
|---|---|
| GPU 没有 Windows 驱动，只能自写或放弃 | 小新包内有 `Adreno750.sys` 源码与 UMD，`ACPI\QCOM0750` 绑定，同 SM8650；改为“移植 Adreno750 KMD + 重写显示/背光部分” |
| GPU 必须先做 IORT/SMMU | 该驱动的 `ddi.c` 明确 `IoMmuSupported=0`、自管 KGSL SMMU CB；IORT 对 GPU 不是前置（对其他需要 IOMMU 的设备仍是） |
| GPU `_HID=QCOM8075`（来自 TB321FU） | `Adreno750.inf` 实际绑 `ACPI\QCOM0750`（+`ACPI\TB710GPU`）；`SSDT_gpu.asl` 已用 `QCOM0750` |
| 触摸是 I2C 或 HID-over-I2C/SPI 通用设备 | 实测 `spi0.0` `spi:nf_nt36532`，Novatek 私有协议，走 VHF 桥驱动 + UEFI SE4 时钟/复用 |
| UEFI 可以裸写 GCC/TCSR 起 USB 时钟 | iter3.47 真机 Synchronous Exception：XPU 锁时钟；USB/外设时钟不能由 UEFI 裸写，须走 SCM/QUP 协议或交给 Windows 驱动 |
| 先做 GPU，或把音频/蓝牙视为“无解” | 日用必需的外设按“依赖链 + 一次成功概率”排：触摸/输入与 Wi-Fi 先于蓝牙与音频；GPU 单独长线并行；音频要求存在但难度最高之一 |
| 旧阶段编号（1C→2→3→4）线性推进 | 改为**按依赖和一次成功率排序的任务池**（§5），系统首启、固件安全、驱动移植可并行但互相设门 |

---

## 3. 难度评估方法

### 3.1 评级标准

- **难度 D1–D5**：D1=机械改动/已有半成品；D2=小量新代码+明确验证；D3=跨模块集成/需真机探针定位；D4=大段驱动移植或逆向；D5=架构级、存在未解问题。
- **一次成功率**：高（≥70% 首轮可成）/ 中（30–70%，通常需 1–2 轮修正）/ 低（<30%，先做探针/预研）。
- **前置依赖**：必须先完成的任务编号。
- **风险**：变砖、蓝屏/硬崩（0x124/900E）、不可逆写、数据丢失。

### 3.2 总体判断

- 最容易且应最先清的：**取证/诊断管线、文档/备份、PE 下只读探针**。
- 系统层的最大不确定点：**完整 Windows 26300 能否越过内核早期**（giulia 同 SoC 卡在此处；rm9 能进但需要 MuChain 的看门狗/热/电/内存图等一整包支撑）。
- 最大工程量：**GPU KMD 移植（含面板/背光重写）** 与 **音频（ADSP AudioReach + WCD9395 + AW882xx）**。
- 蓝牙和 Wi-Fi 都有可参考的同芯片实战代码，属于“难但路径清楚”。

---

## 4. 红线与安全门（任何任务不得绕过）

1. **禁止无人值守运行完整 Windows**：rm9 曾因无热管理把电池烤鼓（`rm9 docs/safety-lessons.md` §1）。首启前必须具备：短时人工看守 + 温度监测手段 + 看门狗/热保护方案（至少能断电/回 Android）。无保护前最多做几分钟的有人值守测试。
2. **存储防线**：
   - 只写 `sda17 (windows)` 与 `sda15 (esp)`；严禁触碰 `sda13/14/16`、`sde*`（Android 启动链）、`sdb/sdc/sdd/sdf`。
   - 保留 `sda`/`sde` GPT 头尾备份（工作区 `回滚/sda-gpt-backup-20261220/`，仓外）；改动前先校验备份。
   - 镜像已烘 `SanPolicy=4`（本轮 mmap 验证 raw 含 `SanPolicy` 与 `SetupComplete.cmd`；`CaiHongLoop` 需首启确认）。
   - 固件侧 UFS 上电写保护（目标 `CH_UFS_WP_LUN_MASK=0x10`，锁 LUN4；默认禁用，经真机验证后启用）+ `NOWP.TXT` 旁路。
3. **XPU**：UEFI 不裸写 GCC/TCSR 外设时钟（已实测崩）。需要时钟就查 SCM/QUP 协议或留给 Windows 驱动。
4. **禁止 EDL 工具**（旧文档已判定：EDL 非安全网，刷写会破坏安全状态）。
5. **测试签名**：BCD 需 `testsigning on` + 根证书入 Store；改 BCD 前备份。
6. **禁止盲猜**：所有写寄存器/刷写任务必须先有只读探针或源码/文档证据；推测必须在文档中显式标注。
7. **助手不 boot 镜像**；推送后不等待构建；测试请求附构建号。

---

## 5. 任务清单（按类别分开，类别内按“一次成功率”从高到低）

> 记号：D=难度；P=一次成功率；依赖=前置任务；可离线=不需要真机即可准备。

### 5.1 A 类：工具 / 取证 / 流程（最易）

| ID | 任务 | D | P | 依赖 | 可离线 | 验收/产出 |
|---|---|---|---|---|---|---|
| A1 | 完成 hwprobe TLMM 管线验证（v1.0.0.4 已在 ESP boot.wim）：用户手动启动 PE，拍 `CAIHONG-v4` 窗口；按结果决定加域 | D1 | 高 | — | 部分 | 屏幕出现 `---- region TLMM`、`caihongprobe start/done`；或给出 `PNPUTIL-EXIT` 失败原因 |
| A2 | 归档本轮 adb 采集，并补全采集脚本（保留 `collect20261221`），更新证据索引 | D1 | 高 | — | 是 | `docs/device-adb-20261221/` + MANIFEST |
| A3 | 核对 `windows-ntfs.raw` 安全项：确认 SanPolicy=4、SetupComplete/loop 内容；记录验证命令 | D1 | 高 | — | 是 | 文档记录 + 通过/不通过证据（已在 raw 扫到文本，需功能验证） |
| A4 | hwprobe 逐域增量（TLMM → SPMI → PMICSTAT → SE4）：每域一个 CI 构建（给构建号），用户手动启动，屏读日志 | D2 | 中高 | A1 | 是（改码） | 各域有日志且不触发不可捕获 SEA；确定可读域清单 |
| A5 | 健康检查：CI/文档/提交纪律；同步 PROJECT-STATE；检查旧文档过时条目 | D1 | 高 | — | 是 | 每次汇报前完成 |
| A6 | （可选）预研 PE/Windows 远程取证通道：`win-ssh` 烤入 boot.wim（需先有 USB 网络/以太网；当前 PE 无网络栈，单独不生效） | D3 | 中 | C3/USB | 是 | 仅在网络链路存在后验证 SSH |

### 5.2 B 类：UEFI / ACPI / 固件（按成功率）

| ID | 任务 | D | P | 依赖 | 可离线 | 验收/要点 |
|---|---|---|---|---|---|---|
| B1 | 固件安全/恢复门：EBS hook 实现 Gunyah 看门狗心跳（若本机需要）、UFS 上电写保护（掩码 `0x10`）、`NOWP.TXT`；默认关闭/可旁路，先 CI 编过 | D3 | 中 | — | 是（需查 SMC 语义/对照 rm9） | 构建产物 + 真机验证钩子执行且不破坏 Android；为完整 Windows 首启的前置安全门 |
| B2 | 验证现有 `CaiHongSpmiKeys` 的 ConIn 是否被 bootmgr/winload 读到；必要时加最小 `CaiHongBootSel` | D2 | 中高 | — | 是 | BCD 菜单可用物理键选择（菜单项 PE/Windows） |
| B3 | 触摸 UEFI 前置：用 **QUPFirmware 协议**（优先）或可行 SCM 路线取得 QUP1 SE4，配置 SPI master 12 MHz/CS0，TLMM 配 GPIO161 reset、GPIO162 IRQ、GPIO51 CS，EBS 后不关 | D3 | 中 | A4 中 SE4 探针结果 | 是（代码）+ 设备 | PE 内 `caihongtouch.sys` 能枚举/读到触控数据（`rd.cmd` 输出） |
| B4 | 核查 ACPI 当前表：MADT/FACP/GTDT/DSDT(353B)/MCFG/PPTT/SSDT_input/SSDT_gpu；补齐 SPI4/TSC1 `_CRS` 与 GPU `_CRS` 的一致性；清理遗留未验证窗口 | D2 | 中高 | — | 是 | `docs/` 审计表 + iasl 编译通过 |
| B5 | 完整 DSDT 与热/电/PCIe/WCN/BT 节点：以本机 DT + rm9 `tools/acpi` 生成器为骨架，补 battery/thermal、PCIe0 root complex、WCN（`tb710wcn` 需要 ACPI 节点）、BT UART；避免 giulia 精简 DSDT 不足 | D4 | 中低 | D 类驱动需求 | 是（模板）+ 真机 | 首启后设备枚举、日志无 ACPI 错；逐个节点增量验证 |
| B6 | FFU/UEFI 类：解析小新 `mu-p1-win11.bin`（已在 CI `fv-analyze` job 做过）确认无额外 ACPI/上电代码（旧分析：无 ACPI 签名） | D2 | 高 | — | 是 | 已有分析记录，保持归档 |

### 5.3 C 类：Windows 系统安装 / 启动 / 基础可用（按成功率）

| ID | 任务 | D | P | 依赖 | 可离线 | 验收/要点 |
|---|---|---|---|---|---|---|
| C1 | **完整 Windows 26300 首次刷入与首启**：用户手动 `fastboot flash windows windows-ntfs.raw`（或确认的等价命令）；短时有人值守首启；Android → ESP `caihong/logs/recon.txt` 回读 | D2 | 中 | A3、B1 至少软件层、设备在线 | 否 | 出现桌面/登录或至少 winload→内核日志；`recon.txt` 写出；温度可控 |
| C2 | 若首启卡死/黑屏：建立内核诊断（KD over USB/网络 或 `bootlog`/minidump 方案）；对照 giulia 的 26300 早期挂与 rm9 的 MuChain 必备项（watchdog/battery/thermal/memory map） | D4 | 中低 | C1 | 部分 | 得到明确停点（无 ntbtlog/无 USB/黑屏 vs BSOD 码）并定位一项根因 |
| C3 | ESP 控制平面验证：`SetupComplete`→`CaiHongLoop`→`S:\caihong\run.cmd` 实际执行；`skip.txt/stage.txt/reboot.txt` 约定生效；`recon` 采集全量 | D2 | 中高 | C1 | 是 | ESP `caihong/logs/*.txt` 可在 Android 读取；staged 脚本可远程迭代 |
| C4 | 电源/热/电池基础安全驱动或 ACPI：至少能读电池温度并在过热时让系统重启/断电（参考 rm9 dbgcap 与 tb710batt 的 0x7FD 约束）；补齐 CPU governor/PEP 前先保障安全 | D4 | 中低 | C1/C3 | 部分 | 温度读数有效；超温保护实测（短时安全测试） |
| C5 | USB device 调试链路（PC-link）或可用网络（等 Wi-Fi 任务）替代屏拍；参考 rm9 `tools/pc-link` 与 oneplus-open `OpenUsbHost` | D3 | 中 | C1、B4/B5 | 部分 | PC 与设备可双向执行/取文件 |
| C6 | 按键→Windows 输入：Windows 侧 SPMI PON/GPIO 按键驱动（`tb710keys` 思路）或 ACPI 按钮；验证锁屏/电源/音量 | D3 | 中高 | C1 | 是 | 按键事件在 Windows 可见/可操作 |
| C7 | 显示/GOP 校验：确认当前 GOP 分辨率/像素格式匹配面板 3000×2120（或旋转后）与 winload 基础显示；记录 DWM 是否走 CPU | D2 | 中高 | C1 | 是 | `dxdiag`/Device Manager 无显示异常；分辨率正确 |

### 5.4 D 类：Windows 驱动移植（按一次成功率从高到低）

| ID | 任务 | D | P | 依赖 | 参考源 | 验收/要点 |
|---|---|---|---|---|---|---|
| D1 | **触控 Windows 端**：`caihongtouch.sys` 已在手；在 PE 验证（B3）通过后，按 test-signing 装入完整 Windows，验证触摸/笔 | D2 | 中高 | B3、C1 | `scripts/stage3-drivers/touch/`、`tb710touch` 最新补丁（噪声帧/充电抗干扰） | 设备管理器/`rd.cmd` 无问题码；触摸坐标与多指正常；再合入补丁 9 的 AC/DC 抗干扰 |
| D2 | **背光 KTZ8866**：新写 I2C/直接 MMIO 驱动（i2c-12/14 @0x11，max 2047）；或先验证现有 Windows 通用 I2C 控制器（ACPI QCOM8053）是否可用；参考 oneplus `OpenPanelBl` 探针结构 | D3 | 中 | C1/B4、I2C 控制器 | `tb710bl`（仅机制）、`OpenPanelBl` | 亮度可调、无闪烁；不依赖 TB710 的 SY7758 |
| D3 | **Wi-Fi WCN7850**：移植/复用 `tb710wcn`（MBI 桥）+ `patch_qcwlan.py` 改 INF + `wcn7850/` 固件；按 rm9 `wifi-bringup` 配 PCIe0 供电/PHY/MCFG/IRQ；关 ASPM/D3Cold 等 | D4 | 中 | B5（DSDT）、C1 | rm9 `docs/wifi-bringup.md`、`tb710wcn`、`wcn7850/` | 关联并拿 IP/ping；事件日志无 PCIe/电源错误 |
| D4 | **蓝牙 WCN7850**：把 `OpenBtTransport`（SM8550 工作版）与 `tb710bt` 思路落到 caihong：UART `0x898000`（SE2）、IRQ 493、固件 `hmtbtfw20.tlv`、GPIO 唤醒/使能；确认时钟/复用/使能极性与 PMIC；注意无独立 BT 电源轨 | D4 | 中低 | B5、C1 | oneplus-open `OpenBtTransport`/`OpenBtUart`、`tb710bt` | HCI 起来、设备管理器出现蓝牙、可扫描/配对 |
| D5 | **USB Host/Device**：ACPI `PNP0D10` + `OpenUsbHost` 思路 + QSCRATCH VBUS override（Windows 侧通过 SCM/PMIC_GLINK 切角色）；不可在 UEFI 裸写时钟 | D4 | 中低 | B5、C1 | oneplus `OpenUsbHost`、rm9 `usbreplay_part.c` | USB 键鼠/U 盘枚举；或设备模式 link 可用 |
| D6 | **GPU 真加速**：先只读探针（GMU/SMMU/CB/寄存器窗口）；再部署 `Adreno750.sys` + UMD + 固件，确保 `ACPI\QCOM0750` 绑定；改 `disp.c` 为 caihong 面板（3000×2120 双 DSI DSC、时序/7 档刷新率）与 KTZ8866 背光；验证 DWM 合成与 D3D/OGL；逐步用 DXDIAG/GPU 占用率/渲染压力验证 | D5 | 低 | B4、C1、D2 | `tb710gpu/` 源码与二进制（最新版 p11 242,176 B）、`oneplus-open-windows` GPU 经验 | 设备管理器 Adreno750 正常启动；GPU 频率随负载变化；DWM 硬件合成；高负载测试无 fault |
| D7 | **音频**：WCD9395（I2C 13-0x0e）+ 6×AW882xx（i2c-4/7）+ AudioReach/ADSP（`qcom_q6v5_pas`/glink/PRM）+ SMMU/SoundWire/TDM；参考 `OpenAudio`（SM8550 WCD938x+TFA 出声）与 `tb710sensors` 的 ADSP 经验；先做 ALSA 式探针/寄存器验证，再 WaveRT/portcls 端点 | D5 | 低 | C1、B5、ADSP/GLINK/SMMU 通路 | oneplus `OpenAudio`/`AUDIO.md`、`wcd939x` 内核模块/DT | 内部扬声器出声；音量/静音可用；不炸音/不卡死 |
| D8 | **电源/热/调度完善**：CaiHong 版 `dbgcap`（看门狗+温控+软件 governor）或 tb710pep（EPSS 本机表）；DDR/RPMh 调频 | D4 | 中低 | C1、C4 | rm9 `drivers/dbgcap`、`tb710cpu/tb710pep` | CPU 频率随负载变化；空闲温度可控；过温自动降/重启 |
| D9 | **传感器/手写笔/附加**（可选）：`tb710sensors`（ADSP FastRPC/HID）+ `lanai_*` 注册表；手写笔 UHID；返回 Android 的双启动脚本 | D3 | 中 | C1/C3 | `tb710sensors` | 传感器在设备管理器可见；加分项，不阻塞日用 |

### 5.5 按“一次成功概率”综合排序（依赖合并后的推荐序列）

1. A1（TLMM 管线验证；已部署，只需用户手动启动 + 拍屏）
2. A2/A3/A5（归档、raw 安全项核验、文档同步）
3. A4（hwprobe 逐域：SPMI/PMICSTAT/SE4）
4. B4（ACPI 现状审计）+ B2（按键 ConIn）
5. B1（EBS 安全钩子：watchdog/UFS WP）+ C1（Windows 首启，安全门后）
6. C3（ESP 控制面核实）+ C6/C7（按键/显示核验）
7. B3 → D1（触摸：先 UEFI SE4，再 Windows 驱动）
8. D2（KTZ8866 背光）→ D3（Wi-Fi）→ D4（蓝牙）
9. D5（USB Host/Device）与 D8（电源/热/调度）并行
10. D6（GPU KMD 移植）与 D7（音频）长线并行；两者互不阻塞，但都依赖 C1 稳定系统与可调试通道

> 说明：这是“成功概率优先”的排序；若用户明确要求先摸 GPU，D6 可提前到 C1 之后并行探针（只读探针风险低）。

---

## 6. 逐项详细设计与验收

### 6.1 A1/A4：hwprobe 探针管线

- 现状：`caihongprobe.sys` v1.0.0.4 只探 `0x00F10000`（TLMM，0x20000，12 个偏移），`OpenLog` 写 `\SystemRoot\caihongprobe.log`（PE 为 `X:\Windows\...`），`FlushLog` 后读屏。ESP `boot.wim` 已含 `probe-run.cmd` v4（`StartUp.cmd` 钩子，`pnputil /add-driver ... /install` + 屏幕输出 + diskpart 侦察）。
- 要做的：
  1. 用户手动启动 PE（本次会话助手不再 boot）。拍 `CAIHONG-v4` 窗口：`===PROBE-LOG-BEGIN===`/`NO-PROBE-LOG`、`PNPUTIL-EXIT=`、`===DISKS/VOLUMES/SCAN===`。
  2. 若 TLMM 成功：在 `caihongprobe.c` 的 `Regions[]` 逐域加入 `SPMI ARB (0xC42D000)` → `PMICSTAT (0xC4C0000)` → `SE4 (0xA90000)`，每次只加一个并单独构建；`f5861ad` 已确认未上电域读会不可捕获 SEA，因此每加一个域必须一次构建一次验证；有风险域加前先加 `FlushLog` 头。
  3. 若 `pnputil` 失败：看 tail；可能原因（须按输出确认，不猜）：测试签名未生效、INF 硬件 ID 不在 ACPI（确认 `SSDT_gpu` 是否进入当前 UEFI 镜像）、`pnputil` 语法在 PE 版本差异。
- 验收：屏幕日志能给出至少 TLMM 的 12 个寄存器值；每个新增域有单独的成功/失败记录与日志行。

### 6.2 B1：固件安全钩子（建议在 C1 前完成）

- 内容：在 `CaiHongUfsHc` 或新 DXE 驱动里包一层 `gBS->ExitBootServices`；调用真 EBS 前：
  - 若启用：对 UFS 发 QUERY(SET_FLAG, Idn=3 fPowerOnWPEn)，掩码 `0x10`（LUN4）；存在 `\NOWP.TXT` 时跳过。
  - Gunyah 看门狗心跳：按 rm9 `MuChain.c` 的 `GH_WDT_PING`（SMC `0x86000007`）方式；是否本机需要须先确认 SMC 不被拦截、并对照本机 `qcom,gh-watchdog` DT 节点。
- 依据：rm9 `src/muchain/MuChain.c`、`docs/gpt-incident.md`、`docs/safety-lessons.md`；我们旧文档 `stage3-peripheral-bringup-plan.md` §3/§4。
- 风险：错写 SMC/掩码可导致无法启动或 UFS 只读。要求：默认禁用/开关可旁路；先在调试构建中只读验证 SMC 返回值与 UFS 查询返回值；用户手动启动。
- 验收：日志/屏幕显示 EBS 钩子已执行及返回值；Android 仍可正常启动；再启用 WP 后验证 LUN4 写保护生效且 Windows 不受影响。

### 6.3 B3/D1：触摸完整链路

- 事实：`caihongtouch.c` 只碰 `0xA90000`（GENI SE4）、TLMM GPIO161/162；`tb710touch.c` 从不写时钟 → 依赖 UEFI 已开 QUP1 SE4 时钟/引脚复用（小新作者 UEFI 做了，caihong UEFI 没做）。
- 方案顺序：
  1. 在 Mu-Silicium 树中查 `QUPFirmware` 协议/实例是否存在（XBL/ABL 提供？），以及 giulia/yake/Axiang 是否有 SM8650 QUP1 SE4 初始化先例（公开仓库检索/本地临时参考树）。
  2. 用 QUPFirmware 协议取 SE4，配 SPI master（12 MHz、CS0、TLMM 四线 + GPIO161/162/51），EBS 后不关（不做裸 GCC/TCSR 写）。
  3. 若 QUPFirmware 不可得：查 SCM/clock 服务是否能合法配置；否则把触摸前置换到 Windows 侧（由 Windows 驱动经 SCM/时钟驱动初始化），但 UEFI 侧仍要验证 XPU 边界。**禁止**回到裸写 GCC/TCSR。
- 验收：PE 中运行 `rd.cmd`/`caihongtouch` 有设备节点/输入数据；进 Windows 后触摸可点击。若仅 Windows 可用，PE 不算失败，但需记录。

### 6.4 C1：完整 Windows 首次启动

- 前置：确认 B1 软件层、`windows-ntfs.raw` 安全项、设备温度低、有人值守、能回 Android（长按电源/强制断电）。
- 步骤（用户在设备侧/PC 侧执行刷写与启动）：
  1. 备份并校验 `sda` GPT（已有备份）；复核 raw 大小 42,947,575,808 B。
  2. 按 `stage3-install-boot-plan.md` §1.1 将 raw 写入 `windows` 分区（仅 sda17）。
  3. 手动启动 Windows（用户操作），短测（目标 < 5–10 分钟），观察：是否进桌面/登录、是否黑屏、是否重启回 Android、是否 900E/BSOD。
  4. 回 Android 后挂载 ESP 读取 `caihong/logs/recon.txt`（若 SetupComplete/loop 生效）。
- 判读分支：
  - 进桌面：C3/C6/C7 接着做；再推进驱动。
  - 黑屏/无日志：按 giulia 早期内核挂查（KEP semester、MADT/FACP/DSDT、内存图、watchdog）。
  - 900E/重启：查热/电/看门狗与 ACPI 表。
- 关键风险：rm9 安全教训——无热管理会烤电池；不要在无保护下长时间跑。

### 6.5 D6：GPU 移植工作分解（最容易低估）

1. 只读探针：先用 `caihongprobe` 的只读框架（不碰未上电域）或移植 `tb710gpuprobe` 的只读部分，确认 GPU/GMU/GPUCC/KGSL-SMMU 窗口、时钟/电源状态可从 Windows 侧读取；记录 GMEM/CU 拓扑（驱动内部 `a740` 常量与本机 chipid 一致）。
2. 驱动装载：将 `Adreno750.sys`（取最新版 242,176 B，对应 p11 版本）、INF（保留 `ACPI\QCOM0750`）、UMD DLL、firmware（`gmu_gen70900.bin`/`gen70900_zap.mbn`/`gen70900_sqe.fw`）装入 `System32\drivers\adreno750\` 及 INF 指定位置；测试签名。
3. 第一部分：让设备绑定并启动（StartDevice）成功，确认 GMU 固件加载、GPU 时钟投票、KGSL SMMU CB 初始化；通过日志 `/gmu_log.txt`（驱动日志路径需确认）和 PnP 状态/事件 411 判断。
4. 第二部分：显示接管。`disp.c` 是 TB710 专用（3200×2000、DSI 时序、SY7758 背光）；caihong 必须替换为：面板 3000×2120 双 DSI DSC 时序（`htotal=1738`、`vtotal=2356@120Hz`、bitclk 1,254,876,800、7 档刷新率）、FB 地址/内存图匹配我们 UEFI（GOP FB 位于 `Display_Reserved`，实测 `0xD5100000`）；背光改 KTZ8866（先可空实现/固定亮度）。若显示接管失败，优先退回 GOP 桌面（软件合成）而不要卡死在显示。
5. 第三部分：3D 加速验证（D3D11/12/OGL UMD 与 WDDM 调度）；用 GPU 频率/占用率/温度与一个简单 D3D 负载验证“真在渲染”。
6. 风险：大段多文件驱动移植，`disp.c` 与 `ddi.c` 与 `hw.c` 相关性强；作者源码=初版、二进制=最新版，改前必须核对版本（DriverVer / 文件大小）；不可照搬 TB710 的面板/背光/电源 GPIO 常量。

### 6.6 D7：音频工作分解

- 已知：caihong 声卡 `pineapple-mtp-snd-card`；codec `WCD9395`（i2c 13-0e）；6× `AW882xx`（i2c-4/7 0x34/0x35/0x37）；ADSP `qcom_q6v5_pas`、`q6_dlkm`、`audio_prm_dlkm`、`wsa884x_dlkm`、`wcd939x_dlkm`；`/vendor/firmware` 有 ADSP 镜像（待列具体文件名）。
- 参考：oneplus-open `OpenAudio`（SM8550：WaveRT、ADSP AudioReach graph `WR_SHARED_MEM_EP → GAIN → TDM_SINK`、GLINK、apps-SMMU CB、PRM 时钟、SMMU AP 权限 `0x743`、最多 3 个 in-flight 缓冲）；caihong 需要改用 WCD9395/AW882xx 对应的 TDM/通道与功放初始化序列（AW882xx 与 TFA9873 不同）。
- 路径：先只读/探针验证 ADSP 可用、GPR/GLINK 通道、apps-SMMU；再做最小出声（测试音经 TDM/I2S 到 AW882xx）；最后封装 WaveRT/portcls 端点与音量。不要一开始写完整音频栈。

### 6.7 D3/D4：Wi-Fi 与蓝牙（共用 WCN7850）

- Wi-Fi：rm9 已在同 SoC 走通（PCIe0 + MCFG + PHY 表 + 供电/使能 + WCN7850 驱动/固件）；我们可先移植其 PCIe 初始化经验（ACPI MCFG 已有 `MCFG.aml`，需核对其内容与本机 `1c00000` 对齐），再用联想 `tb710wcn`（MBI 中断桥）+ `patch_qcwlan.py` + `wcn7850/` 固件；注意 `17cb:1107`、MBI `0x17110040` 相同；无 WCN 独立电源轨 → 关 ASPM/D3Cold（补丁 4）。
- 蓝牙：caihong DT `bt_kiwi`、UART `0x898000`（SE2）、`hmtbtfw20.tlv`；oneplus-open `OpenBtTransport` 是 WCN7850 蓝牙在 Windows 上的可参考实现（SM8550 SE14/GPIO 不同），Lenovo `tb710bt` 有固件下载优化；关键是 UART 时钟/复用、BT_EN、唤醒 GPIO、GCC 投票（Windows 侧经 SCM/时钟驱动而非 UEFI 裸写）。先做 HCI 可见，再配对。

### 6.8 D2：背光 KTZ8866

- 本机 `i2c-12/14 @0x11`，max 2047；与 TB710 的 SY7758 GPIO 位敲完全不同。
- 需要一条可用的 I2C 主机访问路径（Windows Qualcomm I2C 控制器驱动 ACPI `QCOM8053` 是否存在？或自写 GENI I2C 控制驱动，避免 XPU 裸写）。先只读探针读 KTZ8866 型号/寄存器确认，再写出驱动；`DPU/DCS 0x51` 也可作为亮度通道候选，但须实测面板是否支持。
- 验收：背光可调、重启后默认亮度正常、不黑屏。

---

## 7. 验收矩阵（总览）

| 子系统 | 当前已证 | 下一道门 | 验收方法 |
|---|---|---|---|
| 启动/PE | WinPE 桌面（run#85） | 完整 Windows 26300 首启 | 屏幕/日志/ESP recon |
| 存储安全 | 6 LUN 拓扑、GUID 唯一、SanPolicy=4 烘入、GPT 备份、UFS WP 钩子方案 | WP 钩子真机验证 | 启动后 Android 可达、LUN4 只读验证 |
| 按键 | UEFI SPMI 键驱动已实现 | bootmgr ConIn + Windows 按键驱动 | 菜单选择/按键事件 |
| 显示 | GOP 桌面 | 正确分辨率/刷新率；后续 GPU 接管 | 分辨率检查、DWM 合成、GPU 频率 |
| 触摸 | `caihongtouch` 已移植构建 | UEFI SE4 上电 + PE/Windows 实测 | `rd.cmd`/触摸事件 |
| Wi-Fi | 硬件/PCIe 地址确认；rm9 同 SoC 配方 | 驱动+PCIe 供电/中断 | 关联/获取 IP/ping |
| 蓝牙 | UART/firmware/DT 确认；参考实现存在 | 驱动+UART/时钟使能 | HCI/配对扫描 |
| 音频 | WCD9395/AW882xx/ADSP 节点确认 | ADSP→TDM→AW882xx 出声 | 播放测试音/音量 |
| GPU | `Adreno750` 源/二进制/固件/绑定 ID/频率表齐 | 显示重写 + KMD 启动 + 3D 负载 | PnP 状态、GPU 占用/频率、渲染测试 |
| 电源/热 | adb 可读电池/热区；参考实现存在 | Windows 侧电池/热驱动 + 看门狗保护 | 温度读数、过温保护 |
| USB | PHY 驱动崩已下线；参考实现存在 | Windows 侧角色切换/主机枚举 | 设备管理器/外设枚举 |

---

## 8. 主要风险与未解问题（显式标注）

1. **完整 Windows 首启失败模式未知**（推测：giulia 同 SoC 早期内核挂；本机 PE 已通，但仍需实测确认）。
2. **看门狗语义/是否需要**：rm9 证明 SM8650 Windows 需要 Gunyah watchdog 续命；caihong 是否同样、SMC 是否可用，待固件验证（推测可能相同，需真机/日志确认）。
3. **QPUD/XPU**：SE4 时钟能否通过 QUPFirmware 拿到，未验证；若不可得，触摸路线需要重排（需先探明，不许盲写时钟）。
4. **GPU 驱动版本一致性**：源码 vs 二进制不同步；TB710 显示/背光硬编码；GPU 驱动需要改动的范围可能比预期大。
5. **音频栈**：SM8650 WCD9395 + AW882xx 的 Windows 组合在公开资料中无现成实现；oneplus 的 SM8550 方案仅作方法参考，AW882xx 协议与 TDM 路由需要从本机 DT/内核模块/ADSP 侧实测补齐。
6. **温度与电池安全**：任何完整 Windows 长时间测试都可能损坏硬件；必须先有温度监控与保护。
7. **第三方驱动来源**：Wi-Fi/BT 的 WCN7850 Windows 驱动来自 Lenovo 包（作者适配，来源/许可需留意）；公开 WCN7850 x64 逆向驱动不是 ARM64，不能直接用于本机。
8. **数据完整性**：`probe-run.cmd` v4 的 diskpart 侦察在 PE 无 UFS 驱动时看不到盘（已实测 PE 不挂 ESP/Windows 卷）；因此 ESP 旁路写入不可依赖，当前以屏幕照片为确证。

---

## 9. 参考来源

### 本地仓库/文档
- `docs/PROJECT-STATE.md`（进度交接）、`docs/stage1c-real-device-evidence.md` §AV（WinPE 达成）、`docs/stage3-caihong-device-facts.md`、`docs/stage3-install-boot-plan.md`、`docs/stage3-usb-touch-input-porting.md`、`docs/stage4-gpu-bringup-prep.md`、`docs/stage4-driver-porting-acpi.md`、`docs/lenovo-tb710fu-package-analysis.md`
- `acpi/asl/SSDT_gpu.asl`、`acpi/asl/SSDT_input.asl`、`uefi/caihongPkg/AcpiTables/AcpiTables.inf`
- `scripts/stage3-drivers/hwprobe/`、`scripts/stage3-drivers/touch/`、`scripts/stage3-esp-bootstrap/`、`scripts/pe/`
- 真机 adb 采集（本轮，`collect20261221.sh/.out`；待归档 `docs/device-adb-20261221/`）
- 独立资料包解压：`%TEMP%\qwenwork\woa-all\woa-drivers\`（tb710gpu / tb710wcn / tb710touch / tb710keys / tb710batt / tb710sensors / upstream-ref 等）

### GitHub 公开参考
- https://github.com/0Re0-8192/rm9-windows-arm64 （同 SM8650；`README.md` 状态表 2026-11；`docs/wifi-bringup.md`；`docs/safety-lessons.md`；`src/muchain/MuChain.c`；`tools/acpi/*`）
- https://github.com/Stvev25/giulia-uefi-acpi （同 SM8650；WinPE 通、完整 Windows 26300 早期挂）
- https://github.com/Axiang-dev/uefi-caihong 、https://github.com/yake1145141/caihong-uefi-bringup （同设备 OPD2404）
- https://github.com/WOA-Project/windows_silicon_qcom_lanai （仍 “non functional”）
- https://github.com/WOA-Project/Qualcomm-Reference-Drivers （平台目录无 SM8650/Lanai）
- 包内 `upstream-ref/oneplus-open-windows`（SM8550；`docs/AUDIO.md`、`docs/TOUCH.md`、`docs/ROADMAP_DAILY_DRIVER.md`、`drivers/bluetooth/OpenBtTransport/`、`drivers/audio/OpenAudio/`、`drivers/usb/OpenUsbHost/`）
- GitHub 检索到的第三方 WCN7850 Win10 项目（仅研究参考，x64）：`dhindsii79/QcProbe-Win10-WCN785`、`angeldead888/wcn7850-win10-driver`、`pyetrosafe/win10-wdi-ncm865-wifi`
- https://github.com/ggml-org/llama.cpp/blob/master/docs/backend/OPENCL.md （Adreno 750 OpenCL 支持列表；非 Windows 驱动来源）

---

## 10. 维护约定

- 本计划执行过程中，每完成一个任务：更新 `docs/PROJECT-STATE.md` §0/§4/§7，并在本文件对应任务上标注结果（或把结果写入独立证据文档并在此引用）。
- 任何与实测冲突的条目：以真机 adb/UEFI/Windows 日志为准，修改本计划并说明原因。
- 未验证推测必须保留“推测/待验证”字样。
