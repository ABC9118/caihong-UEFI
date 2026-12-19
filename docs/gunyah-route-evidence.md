# caihong Gunyah 路线真机只读证据（G1/G2）

> 日期：2026-12-18  
> 设备：一加平板 Pro `caihong` / SM8650 / Pineapple  
> 证据来源：私有信息库 `evidence/66-gunyah-readonly-inventory.txt` 至 `evidence/71-mnt-vm.txt`，以及 `scripts/collect-gunyah-*.sh`、`scripts/collect-qvirtmgr-*.sh`、`scripts/collect-mnt-vm.sh`。  
> 安全边界：仅使用 `id/ls/find/cat/od/strings/getprop/ps/mount/stat/sgdisk --info` 等只读命令；未 `dd` 读取 `hyp/vm-bootsys/pvmfw/vm-data/vm-persist`，未写分区、未重启、未修改 VM 状态。

## 1. 结论摘要

1. **Gunyah 在本机不是未启用的空节点**。内核已加载 `gunyah_loader`、`gh_rm_drv`、`gh_msgq`、`gh_arm_drv`、`gh_ctrl`、`gh_dbl`、`gh_irq_lend`、`gh_mem_notifier`、`qrtr_gunyah`、`hvc_gunyah` 等模块。
2. **Resource Manager 消息队列在线**：DT 中 RM RPC 节点使用 GICv3 960/961（原始 SPI 928/929），真机 `/proc/interrupts` 可见 `gh_msgq_tx`、`gh_msgq_rx`。
3. **当前至少 `trustedvm` 正在运行**：`vendor.qvirtmgr.trustedvm.status=RUNNING`，`vendor.qti.qvirt-service_rs` 进程 PID 1185 在线；`oemvm` 与 `cpusys_vm` 为 `NOT_STARTED`。
4. **配置中的 VM 均为 `loader_type=secured`**：`trustedvm`、`oemvm`、`cpusys_vm` 都走 secured loader 描述。这意味着“任意 Windows guest 直接加载”不能仅凭 `/dev/gunyah` 节点推断，仍需验证签名、授权、RM 资源分配和 loader 策略。
5. **Gunyah 已参与显示/触摸/多媒体等资源借用**：`gh_irq_lend` 被 `msm_drm`、`goodix_ts` 使用；`gh_mem_notifier` 被 `msm_drm`、`goodix_ts`、`gh_tlmm_vm_mem_access` 使用；`gh_msgq` 被 `msm_drm`、`msm_eva`、`smmu_proxy_dlkm` 等使用。
6. **Gunyah Windows 路线仍未闭环**：尚未取得 RM 版本/能力协议、VM 镜像格式、secured loader 签名链、guest 内存/中断/PCIe/UFS/USB 归属和自定义 VM 启动授权。当前证据只支持“该设备存在活跃 Gunyah 生产栈”，不支持“可直接把 Windows 作为 guest 启动”。

## 2. 设备树与中断证据

### 2.1 Hypervisor 节点

`/proc/device-tree/hypervisor`：

- `compatible`：
  - `qcom,gunyah-hypervisor-1.0`
  - `qcom,gunyah-hypervisor`
  - `simple-bus`
- `#address-cells = 2`，`#size-cells = 0`。
- 子节点：
  - `qcom,gunyah-vm`
  - `qcom,resource-manager-rpc@ea6bd8b9992a805c`
  - `qcom,gh-watchdog`

`qcom,gunyah-vm`：

- `compatible = qcom,gunyah-vm-id-1.0, qcom,gunyah-vm-id`
- `qcom,vendor = Qualcomm`
- `qcom,vmid = 3`

### 2.2 Resource Manager RPC

`qcom,resource-manager-rpc@ea6bd8b9992a805c`：

- `compatible` 包含：
  - `gunyah-resource-manager`
  - `qcom,resource-manager-1-0`
  - `qcom,resource-manager`
  - `qcom,gunyah-message-queue`
  - `qcom,gunyah-capability`
- 中断原始单元：`0x3a0`（928）和 `0x3a1`（929），flags 为 1；按本项目已验证的 DT SPI → GICv3 硬件号规则 `N+32`，对应 GICv3 960/961。
- `qcom,free-irq-start = 0x3c0`（960）。
- `qcom,rx-message-size = 0xf0`（240），`qcom,tx-message-size = 0xf0`（240）。
- `qcom,rx-queue-depth = 8`，`qcom,tx-queue-depth = 8`。
- `qcom,is-full-duplex` 存在但长度为 0。
- `reg` 中两个 64-bit 原始值为 `ea6bd8b9992a805c` 与 `ea6bd8b9992a5635`；在未确认 Gunyah 消息队列地址编码前，不把它们直接解释成普通 MMIO 物理地址。

真机 `/proc/interrupts`：

```text
GICv3  960 Edge  gh_msgq_tx
GICv3  961 Edge  gh_msgq_rx
```

### 2.3 Watchdog

`qcom,gh-watchdog`：

- `compatible = qcom,gh-watchdog`
- sysfs 驱动为 `gh-watchdog`，`disable=0`，`wakeup_enable=1`。

## 3. 保留内存与相关分区

### 3.1 DT reserved-memory

| 区域 | 基址 | 大小 | 观察 |
|---|---:|---:|---|
| `gunyah_hyp_region@80000000` | `0x80000000` | 14 MiB（`0xe00000`） | `no-map` |
| `cpusys_vm_region@80e00000` | `0x80e00000` | 4 MiB（`0x400000`） | `no-map` |
| `pvmfw_region@0x824a0000` | `0x824a0000` | 1 MiB（`0x100000`） | `no-map` |
| `trust_ui_vm_region@f3800000` | `0xf3800000` | 68 MiB（`0x4400000`） | `shared-dma-pool`、`reusable`、alignment 4 MiB |
| `oem_vm_region@f7c00000` | `0xf7c00000` | 76 MiB（`0x4c00000`） | `shared-dma-pool`、`reusable`、alignment 4 MiB |
| `vm_comm_mem_region` | 动态分配 | 4 MiB（`0x400000`） | `shared-dma-pool`、`reusable`、`alloc-ranges=0..0xffffffff` |

这些区域证明 Gunyah/VM 内存布局已在 DT 中预留，但不能仅凭 reserved-memory 判定 Windows guest 可获得其中哪一段。

### 3.2 分区名与大小（仅 `sgdisk --info` 元数据）

| 分区 | 设备 | 大小 | 备注 |
|---|---|---:|---|
| `hyp_a` / `hyp_b` | `sde5` / `sde40` | 8 MiB / 8 MiB | `hyp_b` GPT 类型显示为 Android QHEE/hyp |
| `pvmfw_a` / `pvmfw_b` | `sde34` / `sde68` | 1 MiB / 1 MiB | pVM firmware |
| `vm-bootsys_a` / `vm-bootsys_b` | `sde21` / `sde56` | 537.1 MiB / 537.1 MiB | VM boot system 镜像区，未读取内容 |
| `vm-data` | `sde80` | 32.6 MiB | 普通 GPT 类型 |
| `vm-persist` | `sde81` | 120 MiB | 普通 GPT 类型 |
| `spunvm` | `sde85` | 32 MiB | 真机挂载为 vfat，当前目录为空 |
| `uefi_a` / `uefi_b` | `sde1` / `sde36` | 5 MiB / 5 MiB | `uefi_b` GPT 类型显示为 Android APPSBL |
| `uefisecapp_a` / `uefisecapp_b` | `sde18` / `sde53` | 2 MiB / 2 MiB | UEFI secure app |
| `ueivarstore` | `sde78` | 512 KiB | UEFI 变量存储 |

本轮没有对 `hyp_*`、`pvmfw_*`、`vm-bootsys_*`、`vm-data`、`vm-persist` 执行 `dd`。若后续需要只读导出这些分区，必须单独说明范围、哈希、存储位置和恢复路径，并等待明确授权。

## 4. 运行时服务与配置

### 4.1 进程与属性

- `vendor.qti.qvirt-service_rs`：PID 1185，PPID 1，可执行文件 `/product/bin/vendor.qti.qvirt-service_rs`。
- `vendor.vm-mgr` 服务在 `/vendor/etc/init/vmmgr.rc` 中定义为 `oneshot`、`disabled`；当前未观察到 `vmmgr` 进程。
- 属性：
  - `vendor.qvirtmgr.trustedvm.status=RUNNING`
  - `vendor.qvirtmgr.oemvm.status=NOT_STARTED`
  - `vendor.qvirtmgr.cpusys_vm.status=NOT_STARTED`
  - `ro.boot.hypervisor.protected_vm.supported=0`
  - `ro.surface_flinger.protected_contents=true`

`ro.boot.hypervisor.protected_vm.supported=0` 不能单独解释为“Gunyah 未启用”或“trustedvm 不是安全 VM”，因为同机存在活跃 RM、secured loader 和 RUNNING 的 `trustedvm`。该属性的具体语义需要结合 QCOM/qvirtmgr 版本和公开资料继续核实。

### 4.2 `/vendor/etc/qvirtmgr-vndr.json`

配置版本 `major_number=2`、`minor_number=0`，定义三个 VM：

| VM | `loader_type` | enable | autostart | 磁盘/标签 |
|---|---|---:|---:|---|
| `trustedvm` | `secured` | true | true | `/product/vm-system/trustedvm/system.img` label 10，只读；`/mnt/product/vm-persist/trustedvm/persist.img` label 11，读写 |
| `oemvm` | `secured` | false | true | `/product/vm-system/oemvm/system.img` label 13，只读 |
| `cpusys_vm` | `secured` | false | true | 无磁盘，`no_fs_dependency=true` |

三个 VM 均配置 `pre_boot_ops=create`、`boot_ops=start`、`try_count=3`、`boot_wait_time=2`、`legacy=true`。

`/vendor/etc/vmmgr.conf` 仅包含：

```text
name:trustedvm;enable:1;
```

### 4.3 配置路径与当前挂载不一致

配置声明的 `/product/vm-system/...` 在当前 Android 全局挂载命名空间中不存在：

- `/product` 是 `dm-3` 上的只读 EROFS。
- `/product/vm-system` 不存在。
- `/mnt/product/vm-persist` 存在但为空目录。
- `qvirt-service_rs` 与全局命名空间一致，`/proc/1185/root/product/vm-system` 也不存在。
- 服务进程未打开明显的 VM 镜像/块设备 fd。
- `/mnt/vm` 是 7.5 GiB tmpfs，当前只有空目录 `/mnt/vm/early`。
- `/mnt/vendor/spunvm` 挂载 `sde85` vfat，当前为空。

这说明运行时镜像可能由 Gunyah loader 直接从 `vm-bootsys_*` 等分区加载，或使用了未在当前命名空间暴露的运行时路径；**不能据此断言 VM 镜像不存在**。该点列为 G3 待核实项。

## 5. 内核模块与资源借用

已加载的关键 Gunyah 模块包括：

- `gunyah_loader`
- `gh_rm_drv`
- `gh_msgq`
- `gh_arm_drv`
- `gh_ctrl`
- `gh_dbl`
- `gh_irq_lend`
- `gh_mem_notifier`
- `gh_virt_wdt`
- `gh_tlmm_vm_mem_access`
- `gh_cpusys_vm_mem_access`
- `qrtr_gunyah`
- `hvc_gunyah`
- `gunyah_qcom`
- `gh_rm_booster`
- `gh_panic_notifier`

依赖关系显示 Gunyah 已接入生产图形/触摸/多媒体路径：

- `gh_irq_lend` 被 `msm_drm`、`goodix_ts` 使用。
- `gh_mem_notifier` 被 `msm_drm`、`goodix_ts`、`gh_tlmm_vm_mem_access` 使用。
- `gh_msgq` 被 `msm_drm`、`msm_eva`、`smmu_proxy_dlkm`、`mem_buf_msgq` 使用。
- `gh_cpusys_vm_mem_access` 被 `msm_hw_fence` 使用。
- `gh_virt_wdt` 被 `qcom_wdt_core` 使用。

`/dev/mem_buf_vm` 下存在 15 个只读字符设备（major 502），名称包括：

- `qcom,hlos`
- `qcom,trusted_vm`
- `qcom,oemvm`
- `qcom,cp_touch`
- `qcom,cp_pixel`
- `qcom,cp_non_pixel`
- `qcom,cp_bitstream`
- `qcom,cp_camera`
- `qcom,cp_camera_preview`
- `qcom,cp_sec_display`
- `qcom,cp_spss_sp`
- `qcom,cp_spss_sp_shared`
- `qcom,cp_spss_hlos_shared`
- `qcom,cp_cdsp`
- `qcom,cp_app`
- `qcom,self`

这进一步说明 Gunyah 内存缓冲/资源借用覆盖触摸、显示、相机、SPSS、CDSP 等子系统。

## 6. 对 Gunyah guest Windows 路线的影响

### 已降低的不确定性

- 设备确实具备 Gunyah EL2/Resource Manager 运行栈。
- RM 消息队列、中断、watchdog、secure VM loader 和内存缓冲设备均存在。
- 存在 `hyp`、`pvmfw`、`vm-bootsys`、`vm-data`、`vm-persist`、`spunvm` 等专用分区。
- `trustedvm` 已运行，说明厂商 VM 启动链不是纯静态 DT 占位。

### 仍未闭环的关键门槛

1. **自定义 guest 启动授权**：`secured` loader 是否允许加载非厂商签名 Windows guest，还是只接受 QCOM/OPPO 签名镜像。
2. **RM 能力与协议版本**：`qcom,resource-manager-1-0`、`gunyah-resource-manager` 的实际协议、VM 创建/启动/资源授权接口尚未从用户态或公开资料闭环。
3. **VM 镜像格式**：`vm-bootsys_a/b` 是 Android VM 系统镜像、Gunyah 镜像容器还是其他格式，尚未只读解析；本轮未导出。
4. **资源归属**：GIC/ITS、PCIe0/Wi-Fi、UFS、USB、显示、触摸、音频、相机、PMIC 中哪些可借给 Windows guest，哪些已被 `trustedvm`/HLOS 占用。
5. **内存布局**：`gunyah_hyp_region`、`cpusys_vm_region`、`oem_vm_region`、`trust_ui_vm_region`、`vm_comm_mem_region` 与实际 guest 内存分配的关系未闭环。
6. **启动与恢复**：若修改 `hyp`、`pvmfw`、`vm-bootsys`、`vm-data`、`vm-persist` 或 VM 配置，需要完整备份、9008/EDL/Sahara 恢复路径和明确授权；当前未授权。

## 7. 下一步建议

- **G3 只读静态分析（已完成本地初稿）**：对照同 SM8650 `rm9` 的 Gunyah guest 公开资料、QCOM Gunyah/Resource Manager 文档和本机 `qvirtmgr-vndr.json`，形成 P1/P2 启动路径、guest 资源矩阵和 G4 取证门，见 [`gunyah-g3-static-analysis.md`](./gunyah-g3-static-analysis.md)。
- **G4 可选真机取证（需单独授权）**：在不刷写的前提下，评估是否允许只读导出 `hyp_b`、`pvmfw_b`、`vm-bootsys_b` 的头部/哈希或完整镜像；导出前必须明确大小、存储位置、SHA256 和删除策略。
- **主线不阻塞**：原生 Mu-Silicium/UEFI + ACPI 静态骨架继续推进；Gunyah 证据同时作为备选路线和资源映射交叉验证。
- **禁止事项**：在未完成备份、方案评审和明确“推/刷写”授权前，不写 `hyp_*`、`pvmfw_*`、`vm-bootsys_*`、`vm-data`、`vm-persist`、`uefi_*`、GPT 或 UFS。
