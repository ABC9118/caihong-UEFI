# caihong Windows on ARM 启动路线对比：Mu-Silicium/UEFI 与 Gunyah guest

> 状态：初版已随 `4447d76`/`b796a58` 推送；G1/G2 真机补充见 [`gunyah-route-evidence.md`](./gunyah-route-evidence.md)，G3 静态对照见 [`gunyah-g3-static-analysis.md`](./gunyah-g3-static-analysis.md)；这些补充当前保留本地，尚未提交。
> 日期：2026-12-18。
> 目标设备：一加平板 Pro `caihong`，SM8650 / Pineapple，Adreno 750v2，16GB，UFS。
> 本文只做路线评估和阶段门设计；任何刷写、分区修改、Windows PE 启动都必须另行授权并准备救砖路径。

## 1. 结论先行

建议采用“**静态 ACPI/CI 主线 + Gunyah 只读可行性调研并行**”：

1. **主线先做原生 Mu-Silicium/UEFI 诊断路线的前置资产**：ACPI 骨架、资源表、GitHub Actions 校验、UEFI Shell/GOP 诊断方案。它不依赖立即刷写，也能服务于两条路线。
2. **并行做 Gunyah guest 路线的只读调研**：确认 `caihong` 的 Gunyah 版本、VM 配置、Resource Manager RPC、静态 VM 内存、PCIe/中断/存储虚拟化和 guest 镜像加载路径。
3. **不在阶段 1B 直接二选一刷写**。等 ACPI 骨架、GIC/ITS/PCIe/UFS 资源校验和 Gunyah 只读证据足够后，再决定首个真机诊断镜像走哪条路线。
4. 两条路线都必须先解决 **UFS/GPT 保护、看门狗、电池/热保护、A/B 槽位回滚、9008/EDL 恢复**。`rm9` 的事故证明这些不是后期优化项。

---

## 2. 路线 A：原生 Mu-Silicium/UEFI 诊断路线

### 2.1 定义

该路线以 **Mu-Silicium UEFI** 为核心，目标是：

1. 在 `caihong` 上构建可诊断的 UEFI 镜像；
2. 先验证 UEFI Shell、GOP framebuffer、内存地图、CPU/GIC/定时器、UFS/USB/PCIe 等基础资源；
3. 再通过 ACPI 表和 UEFI 平台驱动启动 WinPE；
4. 最后才尝试完整 Windows 内核、驱动和桌面体验。

这里的“原生”是 WOA 社区常用表述，指 **Mu-Silicium UEFI 直接提供 UEFI/ACPI 启动环境并尝试启动 Windows**；并不预先断言最终 EL2/hypervisor 状态。`caihong` 是否仍由厂商 Gunyah 占据 EL2，需要在 UEFI/真机日志中确认。

### 2.2 可复用参考

| 参考 | 可复用内容 | 限制 |
|---|---|---|
| `Stvev25/giulia-uefi-acpi` | 同 SM8650 的 Mu-Silicium + ACPI 工作流；MADT/FADT/GTDT 排错；GitHub Actions 矩阵；WinPE 启动经验 | 完整 Windows 安装后内核早期启动挂起；`giulia` 专属 AML、KEP 和补丁不能照搬 |
| `DianKuang0120/giulia-acpi-archive` | GICC UID/长度、GICR、ITS、GTDT NEL2、FADT 标志等修复清单 | 具体表值来自其他设备，必须按 `caihong` 验证 |
| `WOA-Project/windows_silicon_qcom_lanai` | SM8650/Lanai BSP 命名、资源和驱动线索 | 不是 `caihong` 可直接启动的 UEFI 或驱动包 |
| `SharkyWoA/SharkyWoA-sheng` | 平板 WOA 工程结构、安装器、GPT 保护、Actions 组织 | SM8550/Adreno 740 资源不能直接用于 SM8650 |
| `0Re0-8192/rm9-windows-arm64` | 同 SoC 的 UEFI 平台初始化、UFS 写保护、看门狗、电池/热、PCIe/WLAN、USB 链路和安全教训 | 其 Windows 运行在 Gunyah guest 模型中，不能把启动模型直接复制到原生路线 |

### 2.3 优点

- 与主流 WOA 工程结构一致，ACPI、UEFI、驱动、安装器和 Release 组织可复用性强。
- 阶段 1A/1B 的资源表、ASL/TDL 候选和 Actions 校验不依赖真机刷写，可先在 CI 中迭代。
- 调试链路相对标准：UEFI Shell、串口/文件日志、GOP、ACPI 反编译和 WinPE 都可作为门控。
- 若成功，最终发布形态更接近常规 Windows on ARM 移植，便于后续驱动和安装器维护。

### 2.4 主要风险与成本

- **平台初始化工作量大**：时钟、电源、SPMI/PMIC、PCIe、UFS、显示、USB、看门狗、电池/热等都需要 UEFI 侧 bring-up。`giulia` 经验显示，仅 ACPI 表正确并不足以让完整 Windows 内核启动。
- **完整 Windows 内核可能仍挂起**：`giulia` 已能启动 WinPE，但完整 Windows 在内核早期启动挂起；`caihong` 不能假设同 SoC 就有相同结果。
- **真机刷写风险高**：需要独立测试槽位、备份、回滚和 EDL/9008 恢复方案。
- **显示/触摸/音频/相机/电源等外设周期长**：早期目标应限制在 UEFI Shell/GOP/WinPE 诊断，而不是完整功能。
- **Gunyah/EL2 状态未知**：若厂商 hypervisor 锁定 EL2 或拦截部分资源，原生 UEFI 路线可能需要额外处理。

### 2.5 阶段门

1. **1A 资源冻结**：设备树、真机中断/iomem、boot/dtbo 导出、内存和保留区已完成。
2. **1B 静态 ACPI 骨架**：DSDT ASL 最小 CPU/PCIe0 候选 + MADT/GTDT/FADT/MCFG generic TDL 候选 + GitHub Actions `iasl`/`iasl -G` 校验。
3. **1C Mu-Silicium 诊断 UEFI**：只做 Shell/GOP/日志/内存地图/GIC/定时器诊断，不自动刷写。
4. **1D 真机 PE 门控**：备份、独立槽位、值守、EDL 恢复路径就绪后，先 UEFI Shell/GOP，再 WinPE。
5. **1E Windows 内核与驱动**：WinPE 可启动后再处理 KEP、BCD、IORT、早期驱动和外设。

---

## 3. 路线 B：Gunyah guest Windows 路线

### 3.1 定义

该路线保留厂商 **Gunyah hypervisor 的 EL2 所有权**，让 Windows 作为 Gunyah guest 在 EL1 运行。参考项目 `rm9` 的公开说明明确指出：

- Windows 运行在出厂 Gunyah hypervisor 的 guest 中，位于 EL1；
- 它替代 Android 通常占据的运行位置，**不是 Android 内部的一个普通虚拟机**；
- Gunyah 仍拥有 EL2，并虚拟化 GIC 和 ITS；
- 该项目没有尝试替换 Gunyah。

因此，`caihong` 的 Gunyah guest 路线不是“在 Android 里装一个虚拟机”，而是“通过 UEFI/启动脚本把 Windows 放到 Gunyah guest 运行位置”。

### 3.2 已有的 `caihong` 证据

| 证据 | 来源 | 含义 |
|---|---|---|
| `/hypervisor/qcom,gunyah-vm` | `/proc/device-tree` | 存在 Gunyah VM 描述，`qcom,vmid=3` |
| `qcom,free-irq-start=960` | DT 解析 | Gunyah VM 中断分配线索 |
| `gh_msgq_tx/rx` GICv3 960/961 | `/proc/interrupts` | Gunyah 消息队列中断已被当前内核使用 |
| `gunyah_hyp_region` 14MiB、`cpusys_vm_region` 4MiB、`oem_vm_region` 76MiB、`trust_ui_vm_region` 68MiB、`pvmfw_region` 1MiB | reserved-memory | 存在 hypervisor 与多个 VM/protected VM 静态内存布局 |
| `kvm-arm.mode=protected` | `/proc/cmdline` | 当前内核启用了受保护 KVM/虚拟化相关模式，需结合 Gunyah 进一步确认 |
| `/vendor/vm-system/oemvm/boot`、`/vendor/vm-system/trustedvm/boot` | `/proc/cmdline` firmware path | 厂商 OEM VM/Trusted VM 镜像路径线索 |

这些证据证明 `caihong` 的启动/虚拟化生态包含 Gunyah，但**不能证明 Windows guest 可直接加载**，也不能证明 `rm9` 的 guest 配置、资源管理器接口和 UEFI 补丁可复用。

#### 3.2.1 G1/G2 真机补充（2026-12-18）

完整证据见 [`gunyah-route-evidence.md`](./gunyah-route-evidence.md)，原始日志在信息库 `evidence/66-gunyah-readonly-inventory.txt` 至 `evidence/71-mnt-vm.txt`。

- Gunyah 内核栈已加载：`gunyah_loader`、`gh_rm_drv`、`gh_msgq`、`gh_irq_lend`、`gh_mem_notifier`、`qrtr_gunyah`、`hvc_gunyah` 等。
- RM 消息队列在线：GICv3 960/961 对应 `gh_msgq_tx/rx`；RM 节点消息大小 240 字节、队列深度 8。
- `vendor.qvirtmgr.trustedvm.status=RUNNING`，`oemvm` 与 `cpusys_vm` 为 `NOT_STARTED`；`vendor.qti.qvirt-service_rs` 正在运行。
- `/vendor/etc/qvirtmgr-vndr.json` 中三个 VM 均为 `loader_type=secured`；`trustedvm` 配置了只读 system 镜像和可写 persist 镜像，`oemvm`/`cpusys_vm` 默认禁用。
- 存在 `hyp_a/b`（8MiB）、`pvmfw_a/b`（1MiB）、`vm-bootsys_a/b`（537.1MiB）、`vm-data`（32.6MiB）、`vm-persist`（120MiB）、`spunvm`（32MiB）分区；本轮未读取这些分区内容。
- `/dev/mem_buf_vm` 暴露 15 个内存缓冲设备，覆盖 HLOS、trusted VM、OEM VM、触摸、显示、相机、SPSS、CDSP 等；`gh_irq_lend`/`gh_mem_notifier` 已被 `msm_drm`、`goodix_ts` 等使用。
- 配置中的 `/product/vm-system/...` 在当前 Android 命名空间不可见，运行时镜像加载路径仍需 G3 核实；不能据此断言镜像不存在。

### 3.3 优点

- `rm9` 与 `caihong` 同为 SM8650/Pineapple，且 `rm9` 已实现 Windows 11 ARM64 在 Gunyah guest 中启动，参考价值高。
- Gunyah 继续负责 EL2、GIC/ITS 虚拟化和部分平台隔离，可能减少裸机 UEFI 平台初始化工作量。
- 可参考 `rm9` 的 MuChain、UFS 写保护、看门狗保活、电池/温度、PCIe/WLAN、USB 链路和安全事故记录。
- 若 Android 与 Windows guest 可通过启动脚本切换，回滚路径可能比直接覆盖 Android 启动槽位更清晰；但仍需真机验证。

### 3.4 主要风险与成本

- **设备特异性强**：Gunyah 版本、VM ID、Resource Manager RPC、内存布局、中断/PCIe 直通、VM 镜像签名和加载策略都可能与 `rm9` 不同。
- **不是标准原生 WOA 发布形态**：Windows 运行在 hypervisor guest 中，驱动、中断、IOMMU、PCIe、电源和设备直通都可能需要 guest 适配。
- **GIC/ITS 虚拟化会改变 ACPI 设计**：MADT、ITS、IORT、MSI、PCIe 中断和 GICR 布局不能直接照抄原生 UEFI 表。
- **UFS/GPT 风险依然存在**：`rm9` 曾因 Windows 启动重写所有 LUN 的 GPT，最终需要 EDL 恢复；Gunyah 隔离不能替代 UFS 写保护和 GPT 守卫。
- **热/电池/看门狗风险依然存在**：`rm9` 曾出现 Windows 挂起后电池过热；guest 路线也必须有看门狗、温度切断和自动恢复。
- **可能受厂商锁定限制**：verified boot、secure boot、hypervisor 配置、VM 签名和 bootloader 解锁状态都可能阻止自定义 guest。
- **调试链路更复杂**：需要同时理解 Gunyah 资源管理器、guest UEFI、Windows ACPI、virtio/半虚拟化设备和物理设备直通。

### 3.5 阶段门

1. **G1 Gunyah 只读盘点（已完成 2026-12-18）**：节点、VM ID、RM RPC、消息队列、静态内存、中断、内核模块、`/dev/mem_buf_vm` 和相关分区元数据已取证。
2. **G2 启动链确认（部分完成）**：已确认 `trustedvm=RUNNING`、qvirt 服务、secured loader 描述和 VM 配置；自定义 guest 授权、实际镜像加载路径、RM 协议版本和可复用 UEFI/ABL 入口仍未闭环。
3. **G3 guest 资源模型（静态初稿已完成）**：CPU/GIC/ITS/内存/PCIe/UFS/USB/显示/输入/电源的虚拟化或直通方案；已对照 `rm9` 与 QCOM 公开资料，见 [`gunyah-g3-static-analysis.md`](./gunyah-g3-static-analysis.md)。RM 协议、secured loader 签名策略和 `vm-bootsys` 格式仍未闭环。
4. **G4 隔离测试 VM**：先运行 UEFI Shell/最小 PE，不访问真实 UFS GPT，不接管电池/热控制；进入前需完成 fastboot/分区只读取证和恢复方案。
5. **G5 Windows PE/内核门控**：在 UFS 写保护、GPT 备份、看门狗、热保护、EDL 恢复和值守条件满足后进行。

---

## 4. 两条路线横向对比

| 维度 | 路线 A：Mu-Silicium/UEFI 诊断 | 路线 B：Gunyah guest Windows |
|---|---|---|
| 核心启动模型 | Mu-Silicium UEFI + ACPI/UEFI 服务，目标直接启动 Windows | 厂商 Gunyah 保留 EL2，Windows 作为 EL1 guest 替代 Android 运行位置 |
| EL2/hypervisor | 需真机确认；可能仍受 Gunyah/固件影响 | 明确由 Gunyah 拥有 EL2，并虚拟化 GIC/ITS |
| ACPI 重点 | MADT/GTDT/FADT/MCFG/IORT/DSDT，按原生 WOA 模型 | 除标准表外，还需 guest 中断、ITS、PCIe、virtio/直通和资源管理器映射 |
| 参考成熟度 | `giulia` 可启动 WinPE，但完整 Windows 内核挂起；`lanai/sheng` 提供工程参考 | `rm9` 同 SoC 已启动完整 Windows 11 ARM64，但设备和 guest 配置高度专属 |
| 本地/CI 可推进度 | 高：资源表、ASL、Actions、UEFI 源码覆盖层均可先做 | 中：只读调研可做，但 guest 配置和加载必须依赖真机/厂商证据 |
| 平台初始化工作量 | 高：时钟、电源、PCIe、UFS、显示、USB、SPMI、看门狗等 | 中到高：部分 EL2/GIC/ITS 由 Gunyah 承担，但 guest 资源和设备直通仍需适配 |
| 驱动/发布形态 | 更接近标准 WOA，长期维护和驱动复用较好 | 更像厂商 hypervisor 上的 guest 移植，发布和驱动模型更受限 |
| 性能/设备访问 | 目标是直接硬件访问；早期仍受驱动完整度限制 | 受虚拟化、中断、IOMMU 和直通策略影响；GPU/音频/相机等可能更难 |
| 主要风险 | 完整内核挂起、平台初始化不足、刷写和 GPT/热安全 | Gunyah 配置/签名锁定、guest 资源隔离、虚拟化驱动和 UFS/GPT 安全 |
| 回滚方式 | 依赖 A/B 槽位、UEFI 镜像和备份；需独立测试槽位 | 理论上可通过 Android/guest 切换回滚，但仍需验证启动脚本和槽位 |
| 首个真机目标 | UEFI Shell/GOP/WinPE 诊断 | 隔离 Gunyah guest UEFI/Shell/最小 PE |
| 当前建议 | **主线前置资产，立即在 CI 推进** | **并行只读调研，不立即刷写** |

---

## 5. 本地编写资源与存储边界

用户关心本地存储空间；阶段 1B 的静态骨架不需要本地编译器：

- 本地只写 `*.asl`、`*.tdl`、`*.yml`、`*.md`、`*.csv`、Python/PowerShell/Shell 脚本和小型证据文本。
- 2026-12-18 实测项目总占用约 **303.76 MiB**：`device-readonly` 约 222.02 MiB，`release-repo` 约 1.95 MiB，信息库 `.git` 约 3.64 MiB。
- 大文件均未进入 Git：原始 `caihong-device-tree.tar`（工作区 `未脱敏/设备树原始.tar`，仓外）、`boot_b.img`（192MiB）与 `dtbo_b.img`（24MiB）（工作区 `镜像/boot-dtb-20261220/`，仓外）、解压后的 `device-tree/`（工作区 `未脱敏/设备树实时导出/`，仓外）；脱敏设备树 tar 和 8 个 DTBO 条目已作为小型证据入库。
- 总本地占用远低于 40GB 上限。
- `iasl` 编译、ACPI 校验和后续 Mu-Silicium 构建全部在 GitHub Actions 中执行；本地不安装工具链、不跑构建。
- 后续若下载 Actions 产物或 Release 镜像，再单独评估磁盘占用；不默认下载大镜像。

---

## 6. 建议的下一步

1. **阶段 1B 冒烟 CI 已恢复**：`7d9f183` 修复 OEM ID 与 AML 输出前缀后用户已确认绿灯；`f9e0e75` 已推送 MADT/GTDT/FADT/MCFG TDL、IORT 候选和 G1/G2/G3 文档，用户反馈 Actions #4 已完成，最终状态以 Actions 页面为准。
2. **G1/G2/G3 只读与静态对照已完成本地初稿**：证据见 [`gunyah-route-evidence.md`](./gunyah-route-evidence.md)，G3 对照见 [`gunyah-g3-static-analysis.md`](./gunyah-g3-static-analysis.md)；下一步是 G4 只读取证（需单独授权）和继续静态源码对照。
3. **阶段 1B 下一步**：DSDT 已在本地写入 8 个 CPU 与 PCIe0 最小 ASL 候选，等待推送后由 Actions 编译；随后按 UEFI MADT/GTDT/FADT/MCFG/IORT dump 修正 GICR、MPIDR、ITS、PCIe ECAM、PSCI/IORT 等待验证项，并补 UFS/USB/MDSS/SPMI/热设备 AML。
4. 任何真机刷写、测试槽位切换、Windows PE 启动、UFS/GPT 写操作、`hyp/pvmfw/vm-bootsys` 导出或修改都必须等待单独明确授权。

## 7. 参考来源

- <https://github.com/0Re0-8192/rm9-windows-arm64>
- <https://github.com/Stvev25/giulia-uefi-acpi>
- <https://github.com/DianKuang0120/giulia-acpi-archive>
- <https://github.com/WOA-Project/windows_silicon_qcom_lanai>
- <https://github.com/SharkyWoA/SharkyWoA-sheng>
