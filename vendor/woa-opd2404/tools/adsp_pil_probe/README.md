# adsp_pil_probe：OPD2404（SM8650）ADSP PIL 启动 + GLINK/GPR 控制通道验证工具（M1–M2）

> 实测状态：在一加平板 Pro（OPD2404，Windows 11 ARM64 26H2，caihong UEFI）上完成 stage 1–9 冷启动，ADSP 固件通过 SMP2P 报告 `slave-kernel = 0x6`（`kReady | kHandover`，`kFatal = 0`）；随后 stage 14–16 在真机打通 GLINK（`PMIC_RTR_ADSP_APPS` READY → `adsp_apps` OPEN 成功）并收到 GPR 纯查询 `APM_CMD_GET_SPF_STATE` 的固件应答（payload word0 = 1，SPF ONLINE，token 0x77 原样回显）。**尚未配置音频端口/功放，尚未扬声器出声。**
> 驱动设计：PnP 启动**完全不碰 ADSP 硬件**，所有动作只由用户态 `adsp_ctl.exe run <stage>` 按步触发，前一步失败拒绝进入下一步；每步落盘 checkpoint。

## 前置条件
1. 固件：从本机 Android `/vendor/firmware_mnt/image/` 取出原厂 `adsp.mdt`、`adsp.b00..b56`、`adsp_dtb.mdt`、`adsp_dtb.b00..b02`，放到 `C:\caihong\adsp\fw\`（必须使用该设备自己的厂商签名固件）。
2. 头文件/依赖：`QcomScm.h`、`QcomRpmh.h`、`QcomRpmh.c` 取自 UniXNU `UniXNU/UniXNU-sm8550-common`（BSD-2-Clause-Patent）；最小 ntoskrnl 声明（`win_nt_min.h` / `winsheng_klog.h`，或使用仓库 `QcomIris` 工具链中的同类最小头）。用 `build.sh` 交叉编译 `tb710adsp.sys` 与 `adsp_ctl.exe`。
3. 开启 `testsigning`，自签 `tb710adsp.sys` 和 `tb710adsp.cat` 后通过 `pnputil /add-driver` + 软节点 `ROOT\TB710ADSP`（硬件 ID `ROOT\TB710ADSP`）安装，再用 `UpdateDriverForPlugAndPlayDevices`（FORCE）或重启绑定。
4. 每次重装/重启 PnP 驱动会使驱动内 `done_mask` 归零，需重新按 `1 -> 2 -> 3 -> 4 -> 5 -> 6 -> 7 -> 8 -> 9` 顺序执行。**注意：驱动重装后如果 ADSP 仍在运行（上一次 stage 1–9 已把它拉起来），不要在同一 boot 里直接重跑 stage 1–9**——实测在 ADSP 活着时重跑 stage 6（`PAS_AUTH_AND_RESET(36)`）会令整机硬挂（SCM/TZ 调用不返回，无 bugcheck dump）。正确做法：重启设备（重新 RAM 引导一个全新 Windows）后再从 stage 1 顺序跑。stage 9 在 `AUTH_AND_RESET(1)` 前（DSP halted）会把 SMEM item 478 的 GLINK 索引 d[0..3] 清零（对应 UniXNU `startGlink(false)` 的做法），保证 ADSP 重启后 GLINK ring 从 0 开始。
5. stage 14–16（GLINK/GPR）依赖驱动内的 `QcomGlink.c/.h`（本目录自带，BSD-2-Clause-Patent，来源于 UniXNU 并加了一个小的“晚到 OPEN_ACK”扩展）。`build.sh` 需要把 `QcomGlink.c` 编译并链接进 `tb710adsp.sys`。

## 阶段说明与实测记录（2027-01-01）
| Stage | 动作 | 实测结果 |
|---|---|---|
| `status` | 只读 SMEM（仅查 APPS↔ADSP 和 GLOBAL `0xFFFE` 两个安全分区） | `rc=0` |
| `run 1` | 在 APPS↔ADSP SMEM 分配/初始化 item 429 SMP2P（`master-kernel`），IPCC `0x00030002` kick | `rc=0` |
| `run 2` | AOSS QMP（`0x0C300000`）通道 OPEN（从 `0xFFFF0000` DOWN 握手到 OPEN），发送 `{class: image, res: load_state, name: adsp, val: on}` | `rc=0`，5 ms 内被 AOP 取走 |
| `run 3` | RPMh TCS1（RSC base `0x17A20000` + `0xD00`，stride `0x2A0`）投票 `lcx`/`lmx`（`level_index(0x180)`）与 `xo=3` | `rc=0`，TCS1 done 位置位 |
| `run 4` | PAS 36（`adsp_dtb`）`INIT_IMAGE` + `MEM_SETUP`（base `0x9DE80000`，span `0xE000`） | `x0=x1=0`（可重定位镜像必须 `MEM_SETUP`） |
| `run 5` | 写 DTB `.b01` 段到 `0x9DE80000`（WriteCombined） | 首字回读 `0x4C474643`（`CFGL`） |
| `run 6` | `PAS_AUTH_AND_RESET(36)` | `x0=x1=0` |
| `run 7` | PAS 1（`adsp`）`INIT_IMAGE` + `MEM_SETUP`（base `0x9DF00000`，span `0x5280000`） | `x0=x1=0` |
| `run 8` | 写 55 个 PT_LOAD 段（`ph[1]..ph[55]` ↔ `.b01..b55`，纯 BSS 段清零）到 `0x9DF00000` | 首字 `0x5800C00E` 与本地固件一致 |
| `run 9` | `PAS_AUTH_AND_RESET(1)`（ADSP 上电解复位） | `x0=x1=0` |
| `run 10` | SMP2P 特性协商 / restart ACK 并读取 `slave-kernel` | `ex0 = 0x00000006`（`kReady(0x2)\|kHandover(0x4)`，无 Fatal） |
| `run 12` | 只读 QMP 探针（独立诊断用） | `rc=0` |
| `run 13` | 只读检查 APPS↔ADSP SMEM 分区 item 与 GLINK 描述符 | `rc=0`（启动后可见 ADSP 分配了 item 443 和 RX FIFO 480；480 首帧为 ADSP 发来的 GLINK VERSION：`w0=0x00010000` `w1=0x7`，d[3]=8） |
| `run 14` | GLINK 初始化（SMEM 478 描述符 d[1]/d[0]/d[3]/d[2] + FIFO 479/480）+ **只注册被动通道 `PMIC_RTR_ADSP_APPS`**（initiator=0，等对端 OPEN 再回 OPEN_ACK 并发的本地 OPEN），轮询 ≤4 s；用 item 443 `slave-kernel` 的 kReady 位确认 ADSP 活着 | `rc=0`：`PMIC_RTR_ADSP_APPS UP lcid=1 rcid=8`，`sent=1 ack=1 rem=1 up=1 rint=6`（6 个 remote intents），`ver=1/1` |
| `run 15` | 确认 PMIC READY（up + remote intents>0）后才注册 `adsp_apps`（initiator=1）并打开；若 ADSP 早已发过它的 OPEN（在 stage 14 被当 unknown 记录），用记录的 rcid 补发 `OPEN_ACK`（晚到 ACK） | `rc=0`：`late ack adsp_apps rcid=6` → `adsp_apps UP lcid=2 rcid=6`，`rint=48` |
| `run 16` | 在 `adsp_apps` 上发 GPR 纯查询 `APM_CMD_GET_SPF_STATE`（24 B 头：`w0=(6<<4)\|(total<<8)`、`byte4=2(ADSP)`、`byte5=3(APPS)`、`src_port=0x2000`、`dest_port=1`、`token=0x77`、`opcode=0x01001021`），等固件应答 | `rc=0`：`rx len=28 tok=0x77 op=0x02001007 w[0]=0x1`（`APM_CMD_RSP_GET_SPF_STATE`，SPF state=1 ONLINE；`adsp_ctl` 输出 `ex0=0x02001007 ex1=0x00000001`） |

> stage 14–16 全程未配置任何 audio 端口、未触碰功放；M2 验收时 Wi-Fi / 蓝牙 / 触控 / GPU 设备状态均正常。

## 重要踩坑记录（对其它移植者也有参考价值）
1. **SMEM 跨分区读取触发 `0x124`（`WHEA_UNCORRECTABLE_ERROR`，参数 `0x11`）**：SMEM 里其它子系统私有分区受 XPU 硬件保护，遍历全部 TOC 分区读数据会触发 External Abort（SError）直接蓝屏。只能查本机 APPS↔ADSP 和 GLOBAL（host id `0xFFFE`）等明确授权的分区。
2. **可重定位镜像必须调 `PAS_MEM_SETUP`**：本机 `adsp.mdt` 和 `adsp_dtb.mdt` 的 PT_LOAD 段 `p_flags` 均含 `0x08000000`（`QCOM_MDT_RELOCATABLE`），在 `INIT_IMAGE` 后必须调 `PAS_MEM_SETUP(pas, base, span)`，否则可信固件认证/启动上下文不完整。段放置地址按 `base + (pa - minPa)`（relocatable）规则。
3. **用户态程序要用标准 CRT 工具链编译**：ARM64 上手工 freestanding msvc clang 链出的 EXE 若缺 `.pdata`/`.reloc` 节会直接报 `0xC000007B` 无法加载；用 `llvm-mingw` 的 `aarch64-w64-mingw32-clang` 编标准 `main()` 最稳妥。
4. **NT 文件读 EOF**：`ZwReadFile` 读到文件末尾返回 `STATUS_END_OF_FILE (0xC0000011)`（`NT_SUCCESS` 为假），不要把已读字节当失败丢弃；先 `ZwQueryInformationFile(FileStandardInformation)` 取文件精确大小。
5. **ADSP 在 GLINK VERSION 后会主动广播一批通道 OPEN（含 `adsp_apps`）**：实测 ADSP 冷启后，发完 VERSION 会主动给 `pcie_drv`、`mhi_sat`、`IPCRTR`、`LOOPBACK_CTL_LPASS`、`fastrpcglink-apps-dsp`、`adsp_apps`、`PMIC_LOGS_ADSP_APPS`、`PMIC_RTR_ADSP_APPS` 发 OPEN。若当时只注册了 PMIC（按“PMIC READY 后才开 adsp_apps”的规则），`adsp_apps` 的 OPEN 会被当 unknown 丢弃——之后我们主动发 OPEN 时 ADSP 只回 OPEN_ACK，不会重发它自己的 OPEN，通道永远半开（`ack=1 rem=0`）。解决办法：在 GLINK 状态机里记录 unknown OPEN 的 `name→rcid`，通道注册后用该 rcid 补发 `OPEN_ACK`（`QcomGlink.c` 的 `qcom_glink_unknown_rcid()` / `qcom_glink_ack_late_open()`；stage 15 还带 RX ring 旧字节扫描兜底）。
6. **不要在 ADSP 仍在运行时重跑 PAS INIT/AUTH（stage 4–9）**：见「前置条件 4」。stage 6（`PAS_AUTH_AND_RESET(36)`）在 ADSP 活着时会挂死整机（SCM/TZ 不返回，step 文件停在 `auth36_smc_before`，无 bugcheck dump）；stage 9 的 GLINK 索引清零也只在 DSP halted 时才安全。
7. **驱动重装后可直接接管还在运行的 ADSP 的 GLINK**：stage 14 以 SMEM item 443 `slave-kernel` 的 kReady 位自检，不依赖 g_DoneMask；但驱动卸载会清掉驱动内 GLINK 状态机的内存状态（已建立的通道/远端 intent 列表），若要重做 GLINK 握手必须让 ADSP 重新冷启（重启设备 → 新 RAM boot → stage 1–9）。
