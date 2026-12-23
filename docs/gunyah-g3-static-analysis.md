# caihong Gunyah G3 静态对照分析：guest 资源模型与启动门

> 日期：2026-12-18  
> 设备：一加平板 Pro `caihong` / SM8650 / Pineapple / Adreno 750v2  
> 状态：G3 本地工作稿，尚未提交；本文不构成刷写、分区读取或 VM 启动授权。  
> 本地证据：信息库 `evidence/66-gunyah-readonly-inventory.txt` 至 `evidence/72-gunyah-g3-live-check.txt`，以及 `scripts/collect-gunyah-*.sh`。  
> 关联文档：[`gunyah-route-evidence.md`](./gunyah-route-evidence.md)、[`boot-routes-comparison.md`](./boot-routes-comparison.md)、[`uefi-acpi-plan.md`](./archive/uefi-acpi-plan.md)。

## 1. G3 结论先行

1. **`caihong` 的 Gunyah 生产栈是活跃的，但这不等同于可以直接启动 Windows guest。** 本机已有 RM 消息队列、`gh_rm_core.0` 辅助设备、`/dev/gunyah`、`/dev/qgunyah`、QRTR OEM/TUI 通道、`mem_buf_vm` 内存缓冲设备、`gh_irq_lend`/`gh_mem_notifier` 资源借用和 RUNNING 的 `trustedvm`。
2. **G3 不锁死路线。** 原生 Mu-Silicium/UEFI + ACPI 主线继续推进；Gunyah guest 路线作为并行备选和资源交叉验证，不提前二选一刷写。
3. **存在两类不同的 guest 启动假设，不能混为一谈：**
   - **P1：`rm9` 式自定义 UEFI 启动器 + 出厂 Gunyah guest。** 同 SM8650、同 WCN7850/PCIe0 参考价值高；但 `caihong` 的 A/B 槽位、`uefi_*`、verified boot、qvirtmgr 和分区布局均不能直接照搬。
   - **P2：厂商 qvirtmgr/secured loader 启动 VM。** 本机 `/vendor/etc/qvirtmgr-vndr.json` 中三个 VM 均为 `loader_type=secured`，当前仅 `trustedvm=RUNNING`；没有证据表明它接受非厂商签名的 Windows 镜像或允许任意资源授权。
4. **Gunyah guest 的 ACPI/中断模型不能照抄 Android DT。** Gunyah 拥有 EL2，并虚拟化 GIC/ITS；Android DT 中的 GICD/GICR/ITS、SPI、SMMU stream ID 是 HLOS 视图。`rm9` 已记录 guest 内直接发送 ITS 表变更命令可能导致 stall，后续必须以 RM/guest UEFI/真机日志重新确认。
5. **首个 Gunyah 真机目标仍应是隔离 UEFI Shell/最小 PE，而不是 Windows 桌面。** 该目标不得访问真实 UFS GPT，不得接管电池/热/看门狗，不得写 `hyp/pvmfw/vm-bootsys/vm-data/vm-persist/uefi`。
6. **G3 只完成静态基线和资源缺口清单。** RM 协议版本、secured loader 签名策略、自定义 VM 创建接口、guest 内存/中断/PCIe/UFS 授权和 `vm-bootsys` 镜像格式仍需 G4 只读取证或公开源码对照闭环。

---

## 2. 公开 Gunyah 模型对照

### 2.1 通用 Gunyah 架构

公开资料对 Gunyah 的描述一致：

- Gunyah 是 Type-1 hypervisor，核心运行在 EL2，不依赖下层 OS 内核完成核心虚拟化功能。
- Resource Manager（RM）是独立的特权 EL1 VM，负责 VM 生命周期、内存捐赠/借用/共享策略、中断路由和系统事件转发。
- 每个 VM 通过 capability ID 访问资源；消息队列是低容量 IPC，单条消息上限 240 字节，全双工通道通常由一对单向队列组成。
- Gunyah 提供 CPU 定时器、中断控制器、PSCI、消息队列/门铃、共享内存和 virtio 等虚拟平台能力；设备直通/半虚拟化由 RM 策略和具体平台实现决定。

### 2.2 通用 Linux/crosvm 模型不等于本机 qvirtmgr 模型

Qualcomm 公开 Linux BSP 文档描述了通过 `/dev/gunyah` 与内核 Gunyah VM manager 交互、由 crosvm 创建 guest 的路径，例如 `--hypervisor gunyah --protected-vm-without-firmware`。这是通用 BSP/开发模型。

`caihong` 真机上的生产 Android 栈还包含：

- `vendor.qti.qvirt-service_rs`（PID 1185）；
- `/vendor/etc/qvirtmgr-vndr.json` 的 `secured` loader 描述；
- `trustedvm/oemvm/cpusys_vm` 状态机；
- `hyp_a/b`、`pvmfw_a/b`、`vm-bootsys_a/b`、`vm-data`、`vm-persist`、`spunvm` 等分区；
- `/dev/qgunyah`（major 10:111，mode `crw-------`）这一 root-only 厂商接口。

因此，不能因为存在 `/dev/gunyah` 就推断可以用通用 crosvm 命令在生产 Android 上直接创建 Windows VM。`/dev/qgunyah` 和 qvirtmgr 的具体 ioctl/协议在本轮没有逆向，也不应在未授权情况下进行模糊测试。

### 2.3 QTVM 与 AVF/pVM firmware 两种受保护 VM 模型

Qualcomm 公开博客区分了两类受保护 VM：

| 模型 | 镜像认证/启动特征 | 对 caihong 的参考意义 |
|---|---|---|
| QTVM / Qualcomm Trusted VM | 主执行镜像由 Qualcomm 工具签名，hypervisor 确保镜像由 TrustZone 验证后启动；镜像可含静态 DT，资源和 vCPU 数量偏静态 | 与本机 `loader_type=secured`、`pvmfw`、`trustedvm`、静态 reserved-memory 的组合高度相似，但不能据此断言完全相同 |
| Google AVF / pVM firmware | hypervisor 不强制认证 VM 主镜像；由 VM 内运行的 pVM firmware 配合 Boot Certificate Chain 完成验证，DT 可在运行时生成 | 解释 `pvmfw` 分区和 BCC 概念；但本机 qvirtmgr 配置是否走 AVF 兼容路径仍未确认 |

`caihong` 的 `secured` 字段是强线索，不是完整签名链证据。G4 前不得声称“任意 Windows guest 可被 secured loader 接受”。

---

## 3. caihong G3 运行时补充证据

### 3.1 RM 与设备节点

`evidence/72-gunyah-g3-live-check.txt` 新增以下只读事实：

- `/sys/class/misc/gunyah` 符号链接到：
  `/sys/devices/platform/hypervisor/hypervisor:qcom,resource-manager-rpc@ea6bd8b9992a805c/misc/gunyah`。
- 该 misc 设备 `MAJOR=10 MINOR=120 DEVNAME=gunyah`，与 `/dev/gunyah` 一致。
- RM RPC 下存在辅助设备 `gunyah.gh_rm_core.0`，已绑定驱动 `gh_rm_drv.gh_rm_driver`。
- `/sys/class/misc/qgunyah` 指向 `/sys/devices/virtual/misc/qgunyah`，`MAJOR=10 MINOR=111 DEVNAME=qgunyah`。
- `/sys/bus/gunyah` 目录在当前内核中没有暴露；`gh_rm_drv`、`gh_msgq`、`gh_arm_drv` 等模块也没有可读取的 parameters 目录。这只表示当前 sysfs 暴露面有限，不代表 Gunyah 未启用。

### 3.2 QRTR 与 panic 通知

平台设备中存在：

- `/sys/devices/platform/soc/soc:qcom,qrtr-gunyah-oemvm`，驱动 `qcom_gunyah_qrtr`，DT compatible `qcom,qrtr-gunyah`；
- `/sys/devices/platform/soc/soc:qcom,qrtr-gunyah-tuivm`，驱动 `qcom_gunyah_qrtr`，DT compatible `qcom,qrtr-gunyah`；
- `/sys/devices/platform/soc/soc:qcom,gunyah-panic-notifier`，驱动 `gh_panic_notifier`，DT compatible `qcom,gh-panic-notifier`。

`oemvm`/`tuivm` 命名说明存在面向 OEM VM 和 TUI/Trusted UI VM 的 QRTR 通道设备；但通道是否已建立、对端 VM 是否运行，需要 QRTR 用户态、`/proc` 或内核日志进一步确认。当前 qvirt 属性只明确 `trustedvm=RUNNING`，`oemvm` 与 `cpusys_vm=NOT_STARTED`。

### 3.3 内存缓冲与资源借用

`/dev/mem_buf_vm` 下仍为 15 个 major 502 只读字符设备：

`qcom,hlos`、`qcom,trusted_vm`、`qcom,oemvm`、`qcom,cp_touch`、`qcom,cp_bitstream`、`qcom,cp_pixel`、`qcom,cp_non_pixel`、`qcom,cp_camera`、`qcom,cp_camera_preview`、`qcom,cp_sec_display`、`qcom,cp_spss_sp`、`qcom,cp_spss_sp_shared`、`qcom,cp_spss_hlos_shared`、`qcom,cp_cdsp`、`qcom,cp_app`、`qcom,self` 中实际列出 15 个设备节点。

结合 G1/G2 已确认的模块依赖：

- `gh_irq_lend` 被 `msm_drm`、`goodix_ts` 使用；
- `gh_mem_notifier` 被 `msm_drm`、`goodix_ts`、`gh_tlmm_vm_mem_access` 使用；
- `gh_msgq` 被 `msm_drm`、`msm_eva`、`smmu_proxy_dlkm`、`mem_buf_msgq` 使用；
- `gh_cpusys_vm_mem_access` 被 `msm_hw_fence` 使用；
- `gh_virt_wdt` 被 `qcom_wdt_core` 使用。

这说明 Gunyah 已接入显示、触摸、多媒体、内存缓冲和看门狗路径，而不是孤立的 DT 节点。

---

## 4. 与 `rm9-windows-arm64` 的静态对照

### 4.1 可复用的同 SoC 参考

`rm9`（RedMagic 9 Pro / NX769J / SM8650）公开记录显示：

- Windows 11 ARM64 作为出厂 Gunyah hypervisor 的 guest 运行在 EL1，替代 Android 通常占据的运行位置；不是 Android 内部普通虚拟机。
- Gunyah 仍拥有 EL2，并虚拟化 GIC 和 ITS；项目没有替换 Gunyah。
- 启动链使用 Android 侧 `su -c boot_windows.sh` arm 一个位于 `boot_a` 的 Mu-based UEFI 启动器；该 UEFI 运行一次并启动 Windows，Windows 会话结束后回到 Android。
- UEFI 阶段的 MuChain 负责 PCIe0/WLAN 上电、UFS 写保护、ADSP 电池状态、触摸探测和 Gunyah watchdog 保活等 Windows 无法自行完成的工作。
- ACPI 侧由 `tools/acpi` 生成/补丁电池、热、PCI root complex、MCFG、IORT/ITS 和中断设备 `RM9I0001`。
- WCN7850/PCI ID `17CB:1107` 位于 PCIe0；其 Wi-Fi 中断路径在 Gunyah guest 下遇到 ITS 限制，最终使用 MBI frame + 普通 SPI + `RM9I0001` 驱动绕行。
- 安全记录包括 UFS 全 LUN GPT 被重写后 EDL 恢复、Windows 挂起导致电池过热、watchdog 后进入 Qualcomm dump mode（USB `19D2:0112`）而非普通 EDL。

### 4.2 不能直接照搬的差异

| 维度 | `rm9` 公开实现 | `caihong` 已观察事实 | 处理原则 |
|---|---|---|---|
| SoC | SM8650 / Pineapple | `ro.soc.model=SM8650`、DT `pineapple` | 同代参考，但寄存器/板级配置需本机验证 |
| 启动槽位 | `boot_a` 放一次性 Mu UEFI；`vendor_boot_a` 是被 ramdisk fstab 使用的 ext4 组件 | 当前日常槽位为 `_b`；已只读导出 `boot_b`/`dtbo_b`，未发现可直接反编译的明文 DTB magic | 不复制 `boot_a` 布局；先做只读启动链分析 |
| UEFI 分区 | 自定义 Mu UEFI 启动器 | `uefi_a/b` 各 5MiB、`uefisecapp_a/b` 各 2MiB、`ueivarstore` 512KiB | 需 G4 只读头部/哈希或 fastboot 信息，不能假设可替换 |
| VM 管理 | 自定义 UEFI/启动脚本与 stock Gunyah guest 模型 | 另有生产 qvirtmgr、secured loader、`qgunyah`、QRTR 和 `vm-bootsys` 分区 | P1/P2 两条路径分别验证 |
| 无线 | WCN7850 `17CB:1107`，PCIe0 | 同样 PCIe0 启用，Wi-Fi `0000:01:00.0`，PCI ID `17CB:1107` | 可优先对照，但 MBI 地址/vector/ITS 行为必须本机验证 |
| 显示 | UEFI GOP CPU 渲染，无 GPU 驱动 | MDSS/DSI 面板 3000×2120@144Hz，Adreno 750v2 | 早期目标仍是 GOP/Framebuffer，不假设 GPU 可用 |
| 安全状态 | 作者在特定设备上完成实验 | `ro.boot.flash.locked=1`、verifiedboot green、user build、SELinux Enforcing；ADB root 来自 KSU | 不能假设官方解锁或可刷写自定义 UEFI |
| 完成度 | Windows 桌面、触摸、Wi-Fi、电池/热等部分可用；GPU/音频/BT/相机/modem 未完成 | 尚无 Windows guest 或 UEFI 启动证据 | 只借方法和风险清单，不搬镜像/AML/偏移 |

### 4.3 `rm9` Wi-Fi/GIC 教训对 caihong 的直接影响

`rm9` 文档记录的关键 guest 中断约束包括：

- Windows HAL 通过 GIC ITS 编程 MSI 时，某些改变 ITS 表的命令（MAPD、MAPC、MAPTI、DISCARD）在 Gunyah guest 中可能导致 ITS stall 和 CPU 死等。
- 根端口 MSI 注销时可能触发 hypervisor “unimplemented”，并在关机/重启阶段造成挂起；`rm9` 的绕行是让根端口使用 INTx，不注册根端口 MSI。
- 其最终 Wi-Fi 中断绕行使用 GIC MBI frame `0x17110040`、MSI data `800+vector`，在 guest 中表现为 SPI 800–811，再由 ACPI 设备 `RM9I0001` 和小驱动接入。

这些地址和 vector 是 `rm9` 板级结果，**不能直接写入 `caihong` ACPI**。但它们给出 G3 检查项：

1. `caihong` guest 视图中的 GICD/GICR/ITS 基址和 stride 是否与 Android HLOS DT 相同；
2. Gunyah 是否允许 guest 直接写 ITS 表，还是只允许 RM 代理；
3. PCIe0 根端口/端点的 MSI、INTx、MBI 和 SMMU stream ID 如何映射；
4. MCFG/ECAM、`_PRT`、IORT/ITS 和 guest ACPI 中断设备应如何组合；
5. 关机/重启时是否需要避免根端口 MSI 注销路径。

---

## 5. Guest 资源模型矩阵

| 资源 | `caihong` 本机证据 | Gunyah guest 含义 | G3 状态/下一步 |
|---|---|---|---|
| CPU | DT 8 核，MPIDR 候选 `0x000/0x100/.../0x700` | Gunyah 调度 vCPU；guest 拓扑/MPIDR 应由 RM/guest UEFI 提供，不能直接把 DT 当 guest MADT | 需 UEFI/真机确认；MADT GICC 候选保持 `uefi-gate` |
| GIC/ITS | GICD `0x17100000`、GICR `0x17180000`、ITS `0x17140000`；GICR stride `0x40000` 已由 DT 字节闭合 | Gunyah 虚拟化 GIC/ITS；Android DT 是 HLOS 视图；guest 可能有不同 GICR/ITS/中断号 | 禁止照搬；G4/UEFI 日志和 RM 能力确认 |
| 架构定时器 | `/soc/timer`，19.2MHz，PPI 13/14/11/12 | guest 通常使用虚拟定时器；GTDT 需按 guest UEFI/hypervisor 视图生成 | 候选表保留，待 UEFI 门控 |
| 内存 | MemTotal 约 15.16GiB；`gunyah_hyp_region` 14MiB、`oem_vm_region` 76MiB、`trust_ui_vm_region` 68MiB 等 | RM 拥有/捐赠/借用内存；reserved-memory 不等于 Windows guest 可用内存 | 需 RM 内存授权和 guest UEFI 内存图 |
| PCIe0/Wi-Fi | PCIe0 启用，ECAM 候选 `0x60100000/0x100000`，Wi-Fi `17CB:1107`，SMMU/ITS map 线索 | 端点可能被直通/借给 guest，但需 RM 授权、SMMU 映射和 guest ACPI/MCFG/IORT | 优先对照 `rm9`，但地址/stream/vector 本机验证 |
| UFS | 控制器 `1d84000.ufshc`，6 个 LUN，主寄存器 `0x1d84000`，raw SPI 265→GIC 297 | Android/HLOS 通常持有 UFS；Windows guest 不应直接重写 GPT；需写保护和外部镜像方案 | 任何 guest PE 前必须有 UFS WP/GPT 备份/恢复 |
| USB | `a600000.dwc3`，OTG、SuperSpeed、role switch，raw SPI 133→165 | 设备/主机模式和 PHY/role 归属需 RM/UEFI 确认；可作为早期诊断链路候选 | 只读检查 role/PHY，不先刷写 |
| 显示 | MDSS `0xae00000`，DSI ctrl0/1、双 DSC 面板 3000×2120@144Hz | `rm9` 早期使用 UEFI GOP CPU 渲染；`caihong` 需先获得 framebuffer/GOP，不假设 GPU/MDSS 直通 | 原生 UEFI 与 guest UEFI 都先做 GOP 门控 |
| 触摸 | `goodix_ts` 使用 `gh_irq_lend`/`gh_mem_notifier`；面板触摸 `novatek,nf_nt36532` | 触摸资源可能已借给 trusted VM 或由 Gunyah 代理；guest HID 需 UEFI/ACPI/驱动路径 | 早期可只做按键/USB HID，触摸后置 |
| PMIC/SPMI | 活动 SPMI `c42d000`，PMK8550/PM8550 等多颗 PMIC | guest 访问 SPMI/PMIC 需 RM/安全域授权；电池/按键/电源不能直接裸读 | 与 `rm9` 电池/按键方案对照，需本机验证 |
| 热 | TSENS0/1/2，TSENS1 raw SPI 507/641→539/673 | guest 热设备和温度切断需独立实现；不能依赖 Windows PPM | 无人值守前必须有硬件/软件切断 |
| 看门狗 | `qcom,gh-watchdog`，sysfs `gh-watchdog`，`disable=0`；`gh_virt_wdt` 被 `qcom_wdt_core` 使用 | `rm9` 经验是 Windows 内核需通过 SMC 保活 Gunyah watchdog；HVC 不一定到达 | 需确认 `caihong` watchdog 调用约定和超时/复位行为 |
| 音频 | WCD939x、6 路 AW882xx smartPA | 早期不纳入 guest 最小目标；需 codec/PA/clock/中断授权 | G5 之后 |
| 相机 | 后摄 SC1320CS、前摄 SC820CS，CCI/CSIPHY 拓扑已交叉验证 | 相机资源涉及安全 VM/CCI/CSIPHY，guest 直通复杂度高 | 不进入早期目标 |
| 蓝牙 | BT 5.4，`hamilton` 固件 | 与 Wi-Fi 同属连接子系统但驱动/固件路径不同 | 后置 |
| GPU | Adreno 750v2，`3d00000.qcom,kgsl-3d0` | `rm9` 未做 GPU；Gunyah/SMMU/显示虚拟化会进一步增加难度 | 早期不承诺 |
| Modem/蜂窝 | 本轮未完成专用取证 | 不假设可直通或可在 Windows guest 使用 | 后置且需单独取证 |

---

## 6. 两条 guest 启动路径的阶段门

### 6.1 P1：`rm9` 式自定义 UEFI 启动器

**支持线索：**

- 同 SM8650/Pineapple；
- 同 WCN7850/PCIe0 组合；
- `caihong` 存在 `uefi_a/b`、`uefisecapp_a/b`、`ueivarstore` 和 Gunyah 生产栈；
- `rm9` 已证明同 SoC 可在出厂 Gunyah 上启动 Windows 11 ARM64。

**未闭环门：**

1. 官方 bootloader 解锁/secure boot/verified boot 状态；当前 `ro.boot.flash.locked=1`、verifiedboot green。
2. `uefi_a/b`、`uefisecapp_a/b`、`boot_a/b`、`vendor_boot_a/b` 的实际启动链和签名校验。
3. 自定义 Mu-Silicium UEFI 应放在哪个槽位/分区，是否会被 ABL/UEFI secure app 拒绝。
4. UEFI 如何创建或切换到 Windows Gunyah guest，是否需要 RM 消息、secured loader 或厂商启动脚本。
5. `caihong` 的 PCIe0、UFS、SPMI、TSENS、watchdog、显示和触摸初始化序列；不能复制 `rm9` 寄存器值。
6. A/B 槽位回滚、`vendor_boot` fstab、Gpt 保护和 EDL/Sahara 恢复。

### 6.2 P2：qvirtmgr/secured loader 路径

**支持线索：**

- `/vendor/etc/qvirtmgr-vndr.json` 定义 `trustedvm/oemvm/cpusys_vm`；
- 三个 VM 均为 `loader_type=secured`；
- `trustedvm` 当前 RUNNING，`vendor.qti.qvirt-service_rs` 在线；
- 存在 `hyp`、`pvmfw`、`vm-bootsys`、`vm-data`、`vm-persist`、`spunvm` 分区；
- `pvmfw_region` 1MiB 与 `pvmfw_a/b` 1MiB 大小一致；
- `qrtr-gunyah-oemvm/tuivm` 平台设备存在。

**未闭环门：**

1. `secured` loader 的签名链、证书和允许的 VM 镜像格式；
2. `vendor.qti.qvirt-service_rs` 与 `/dev/qgunyah` 的 RM/loader 协议；
3. `vm-bootsys_a/b` 是 Android VM 系统镜像、Gunyah 容器还是签名启动镜像；
4. `oemvm`/`cpusys_vm` 配置禁用但存在设备节点的原因；
5. 是否允许创建第三方 Windows VM，还是只允许 QCOM/OPPO 签名的固定 VM；
6. VM 的 CPU、内存、GIC/ITS、PCIe、UFS、USB、显示和输入资源授权矩阵。

### 6.3 与原生 UEFI 路线的关系

原生 Mu-Silicium/UEFI + ACPI 主线不依赖先决定 P1/P2：

- 阶段 1A/1B 的 DT 资源表、候选 ACPI 字段、ASL CI 骨架仍可继续；
- Gunyah 证据可用于交叉验证 GIC/ITS、PCIe、内存、watchdog、显示和中断归属；
- 若 P1 成立，原生 UEFI 资产可部分复用于 guest UEFI；
- 若 P2 成立，ACPI 需额外加入 Gunyah/RM/半虚拟化设备和 guest 中断模型；
- 若两条 Gunyah 路径均被锁定，原生 UEFI 路线仍保留为独立备选，但真机刷写风险同样需要安全门。

---

## 7. 安全与恢复门

### 7.1 当前安全状态

- `ro.boot.flash.locked=1`；
- `ro.boot.verifiedbootstate=green`，但 `/chosen/bootargs` 中曾出现 `oplusboot.verifiedbootstate=orange`，来源冲突仍未解释；
- `ro.build.type=user`、`ro.debuggable=0`、SELinux Enforcing；
- 当前 ADB root 来自 `u:r:ksu:s0`，不等于官方 bootloader 解锁；
- 本轮仅对 `boot_b`、`dtbo_b` 做过只读导出，未写任何分区。

### 7.2 任何 guest PE 前必须具备

1. 完整 UFS/GPT 备份和逐 LUN 写保护方案；`rm9` 曾因 Windows 启动重写所有 LUN GPT 而进入 EDL 恢复。
2. `hyp/pvmfw/vm-bootsys/vm-data/vm-persist/uefi/uefisecapp/ueivarstore` 的只读备份或哈希基线；未授权前不读取、不导出、不写入。
3. A/B 槽位切换和 Android 回滚验证；不能只依赖 Windows 内重启。
4. Gunyah watchdog 保活/超时复位验证；`rm9` 经验表明 HVC 不一定能到达 watchdog，可能需要 SMC。
5. 电池温度切断、CPU 热保护和无人值守超时重启；`rm9` 曾发生 Windows 挂起后电池鼓包。
6. PC 侧恢复检测：区分普通 EDL/Sahara 与 Qualcomm dump mode（`rm9` 记录 USB `19D2:0112`），避免误用 EDL 工具。
7. Windows 镜像离线备份、更新阻断和 BCD/ESP 备份；`rm9` 曾因 Windows Update 替换 loader/CI 策略导致不可启动。
8. 值守条件：首次 UEFI Shell/GOP/最小 PE 必须有人在设备旁，准备长按电源、Sahara/EDL 和槽位回滚。

### 7.3 G4 可选只读取证命令

以下命令仅为方案，**当前未执行**；重启 bootloader 或导出分区前必须单独授权。

只读属性复核（不重启、不写分区）：

```powershell
C:\Users\ABC32\Downloads\tools\adb.exe shell getprop ro.boot.verifiedbootstate ro.boot.flash.locked ro.boot.vbmeta.device_state ro.boot.slot_suffix ro.boot.dtb_idx ro.boot.dtbo_idx
```

若用户单独授权重启到 bootloader，可执行：

```powershell
C:\Users\ABC32\Downloads\tools\adb.exe reboot bootloader
# 进入 fastboot 后使用对应 platform-tools 的 fastboot：
fastboot getvar all
```

若用户单独授权只读导出 `hyp_b`、`pvmfw_b`、`vm-bootsys_b`，应先确认大小、磁盘剩余空间、SHA256、拉取目录和设备端临时文件删除策略。示例（未授权，禁止直接执行）：

```powershell
# 仅示例：必须先获得明确授权，并确认 sde 分区号与大小
C:\Users\ABC32\Downloads\tools\adb.exe shell "dd if=/dev/block/sde40 bs=1M count=8 of=/sdcard/hyp_b.img && sha256sum /sdcard/hyp_b.img"
C:\Users\ABC32\Downloads\tools\adb.exe pull /sdcard/hyp_b.img C:\Users\ABC32\caihong-woa-readonly\device-readonly\gunyah\hyp_b.img
C:\Users\ABC32\Downloads\tools\adb.exe shell rm /sdcard/hyp_b.img
```

`vm-bootsys_b` 约 537.1MiB，完整导出前必须确认本地 40GB 上限和归档策略；也可先只导出头部 4KiB/1MiB 做 magic/容器识别，但仍需明确授权。

---

## 8. G3 完成项与下一步

### 8.1 本轮已完成

- 对照 `rm9` README、boot-flow、Wi-Fi bring-up 和 safety lessons；
- 对照 Qualcomm Gunyah 公开文档、QCOM AVF/QTVM 博客和 Linux Gunyah RM 邮件资料；
- 新增 `evidence/72-gunyah-g3-live-check.txt` 与 `scripts/collect-gunyah-g3-sysfs.sh`；
- 确认本机 RM core、`/dev/gunyah`、`/dev/qgunyah`、QRTR OEM/TUI、panic notifier 和 mem_buf_vm 的运行时视图；
- 形成 P1/P2 启动路径、资源矩阵、安全门和 G4 取证清单。

### 8.2 建议下一步

1. **主线不阻塞**：继续填充阶段 1B 的 MADT/GTDT/FADT/MCFG/DSDT 候选结构，并核验 `7d9f183` 触发的 Actions 运行结果。
2. **G4 最小只读门**：优先做不重启、不读分区的补充取证；若需要 `fastboot getvar all` 或 `hyp/pvmfw/vm-bootsys` 导出，再单独向用户申请。
3. **P1/P2 静态源码对照**：在 GitHub Actions 或本地文本层面继续阅读 `rm9` 的 `src/muchain`、`tools/acpi`、`tools/uefi-patch` 目录结构；只做源码阅读，不本地构建。
4. **ACPI 候选表补充**：把 `rm9` 的 MBI/SPI、根端口 INTx、MCFG bus 偏移和 Gunyah guest ITS 风险作为“参考候选/未验证”行加入阶段 1B CSV，不把 `rm9` 数值标成 `caihong` 事实。
5. **提交边界**：`66–72` 号证据、六个 Gunyah 采集脚本、G3 文档和阶段 1B 候选表目前保留本地；等用户明确说“推”后再统一提交信息库/发布库。

## 9. 参考来源

- <https://github.com/0Re0-8192/rm9-windows-arm64>
- <https://raw.githubusercontent.com/0Re0-8192/rm9-windows-arm64/main/README.md>
- <https://raw.githubusercontent.com/0Re0-8192/rm9-windows-arm64/main/docs/boot-flow.md>
- <https://raw.githubusercontent.com/0Re0-8192/rm9-windows-arm64/main/docs/wifi-bringup.md>
- <https://raw.githubusercontent.com/0Re0-8192/rm9-windows-arm64/main/docs/safety-lessons.md>
- <https://docs.qualcomm.com/bundle/publicresource/topics/80-70029-3/virtualization.html>
- <https://www.qualcomm.com/developer/blog/2024/01/gunyah-hypervisor-software-supporting-protected-vms-android-virtualization-framework>
- <https://www.qualcomm.com/developer/blog/2024/08/learn-about-gunyah--qualcomm-s-open-source--lightweight-hypervis>
- <https://lkml.org/lkml/2022/11/21/677>
