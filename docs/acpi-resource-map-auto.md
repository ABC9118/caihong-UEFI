# caihong ACPI 资源映射（自动解析）

> 由 `scripts/parse_device_tree.py` 从只读导出的 `/proc/device-tree` 生成。
> 二进制 `reg/interrupts/ranges` 已按大端 u32 解码；这些是 DT 证据，不等于最终 ACPI 表值。
> 人工策展摘要见 `acpi-resource-map.md`；本文件只保留核心属性，全量数据见 CSV。

- CSV 全量结果：`release-repo/acpi/resource-map.csv`（8156 行）

## Boot

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/chosen/bootargs` | `bootargs` | string | `loglevel=6 kpti=0 log_buf_len=1M swiotlb=noforce kernel.panic_on_rcu_stall=1 fw_devlink.strict=1 service_locator.enable=1 rcupdate.rcu_expedited=1 rcu_nocbs=0-7 irqaffinity=0-1 cpufreq.default_governor=performance sysctl.kernel.sched_pelt_multiplier=4 no-steal-acc cgroup_disable=pressure cgroup.memory=nokmem,nosocket printk.console_no_auto_verbose=0 kasan=off service_locator.enable=1 loop.max_part=7 no-steal-acc can.stats_timer=0 ufs_qcom.crash_on_ber=n ftrace_dump_on_oops firmware_class.path...` |

## CPU

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/cpus/#address-cells` | `#address-cells` | u32 | `0x00000002(2)` |
| `/cpus/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/cpus/cpu@0/compatible` | `compatible` | string | `qcom,kryo` |
| `/cpus/cpu@0/enable-method` | `enable-method` | string | `psci` |
| `/cpus/cpu@0/l2-cache/compatible` | `compatible` | string | `arm,arch-cache` |
| `/cpus/cpu@0/l2-cache/l3-cache/compatible` | `compatible` | string | `arm,arch-cache` |
| `/cpus/cpu@0/reg` | `reg` | u32 | `0x00000000(0) 0x00000000(0)` |
| `/cpus/cpu@100/compatible` | `compatible` | string | `qcom,kryo` |
| `/cpus/cpu@100/enable-method` | `enable-method` | string | `psci` |
| `/cpus/cpu@100/reg` | `reg` | u32 | `0x00000000(0) 0x00000100(256)` |
| `/cpus/cpu@200/compatible` | `compatible` | string | `qcom,kryo` |
| `/cpus/cpu@200/enable-method` | `enable-method` | string | `psci` |
| `/cpus/cpu@200/l2-cache/compatible` | `compatible` | string | `arm,arch-cache` |
| `/cpus/cpu@200/reg` | `reg` | u32 | `0x00000000(0) 0x00000200(512)` |
| `/cpus/cpu@300/compatible` | `compatible` | string | `qcom,kryo` |
| `/cpus/cpu@300/enable-method` | `enable-method` | string | `psci` |
| `/cpus/cpu@300/l2-cache/compatible` | `compatible` | string | `arm,arch-cache` |
| `/cpus/cpu@300/reg` | `reg` | u32 | `0x00000000(0) 0x00000300(768)` |
| `/cpus/cpu@400/compatible` | `compatible` | string | `qcom,kryo` |
| `/cpus/cpu@400/enable-method` | `enable-method` | string | `psci` |
| `/cpus/cpu@400/l2-cache/compatible` | `compatible` | string | `arm,arch-cache` |
| `/cpus/cpu@400/reg` | `reg` | u32 | `0x00000000(0) 0x00000400(1024)` |
| `/cpus/cpu@500/compatible` | `compatible` | string | `qcom,kryo` |
| `/cpus/cpu@500/enable-method` | `enable-method` | string | `psci` |
| `/cpus/cpu@500/l2-cache/compatible` | `compatible` | string | `arm,arch-cache` |
| `/cpus/cpu@500/reg` | `reg` | u32 | `0x00000000(0) 0x00000500(1280)` |
| `/cpus/cpu@600/compatible` | `compatible` | string | `qcom,kryo` |
| `/cpus/cpu@600/enable-method` | `enable-method` | string | `psci` |
| `/cpus/cpu@600/l2-cache/compatible` | `compatible` | string | `arm,arch-cache` |
| `/cpus/cpu@600/reg` | `reg` | u32 | `0x00000000(0) 0x00000600(1536)` |
| `/cpus/cpu@700/compatible` | `compatible` | string | `qcom,kryo` |
| `/cpus/cpu@700/enable-method` | `enable-method` | string | `psci` |
| `/cpus/cpu@700/l2-cache/compatible` | `compatible` | string | `arm,arch-cache` |
| `/cpus/cpu@700/reg` | `reg` | u32 | `0x00000000(0) 0x00000700(1792)` |

## Camera

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/soc/qcom,cci0@ac15000/clock-names` | `clock-names` | string | `cci_0_clk_src \| cci_0_clk` |
| `/soc/qcom,cci0@ac15000/clocks` | `clocks` | u32 | `0x0000003b(59) 0x0000000b(11) 0x0000003b(59) 0x0000000a(10)` |
| `/soc/qcom,cci0@ac15000/compatible` | `compatible` | string | `qcom,cci \| simple-bus` |
| `/soc/qcom,cci0@ac15000/interrupt-names` | `interrupt-names` | string | `CCI0` |
| `/soc/qcom,cci0@ac15000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x000001aa(426) 0x00000001(1)` |
| `/soc/qcom,cci0@ac15000/qcom,actuator0/compatible` | `compatible` | string | `qcom,actuator` |
| `/soc/qcom,cci0@ac15000/qcom,actuator0/status` | `status` | string | `ok` |
| `/soc/qcom,cci0@ac15000/qcom,cam-sensor0/clock-names` | `clock-names` | string | `cam_clk` |
| `/soc/qcom,cci0@ac15000/qcom,cam-sensor0/clocks` | `clocks` | u32 | `0x0000003b(59) 0x00000062(98)` |
| `/soc/qcom,cci0@ac15000/qcom,cam-sensor0/compatible` | `compatible` | string | `qcom,cam-sensor` |
| `/soc/qcom,cci0@ac15000/qcom,cam-sensor0/gpios` | `gpios` | u32 | `0x000000c5(197) 0x00000065(101) 0x00000000(0) 0x000000c5(197) 0x00000052(82) 0x00000000(0)` |
| `/soc/qcom,cci0@ac15000/qcom,cam-sensor0/status` | `status` | string | `ok` |
| `/soc/qcom,cci0@ac15000/qcom,cam-sensor1/clock-names` | `clock-names` | string | `cam_clk` |
| `/soc/qcom,cci0@ac15000/qcom,cam-sensor1/clocks` | `clocks` | u32 | `0x0000003b(59) 0x00000068(104)` |
| `/soc/qcom,cci0@ac15000/qcom,cam-sensor1/compatible` | `compatible` | string | `qcom,cam-sensor` |
| `/soc/qcom,cci0@ac15000/qcom,cam-sensor1/gpios` | `gpios` | u32 | `0x000000c5(197) 0x00000068(104) 0x00000000(0) 0x000000c5(197) 0x00000007(7) 0x00000000(0)` |
| `/soc/qcom,cci0@ac15000/qcom,cam-sensor1/status` | `status` | string | `ok` |
| `/soc/qcom,cci0@ac15000/qcom,eeprom0/clock-names` | `clock-names` | string | `cam_clk` |
| `/soc/qcom,cci0@ac15000/qcom,eeprom0/clocks` | `clocks` | u32 | `0x0000003b(59) 0x00000062(98)` |
| `/soc/qcom,cci0@ac15000/qcom,eeprom0/compatible` | `compatible` | string | `qcom,eeprom` |
| `/soc/qcom,cci0@ac15000/qcom,eeprom0/gpios` | `gpios` | u32 | `0x000000c5(197) 0x00000065(101) 0x00000000(0) 0x000000c5(197) 0x00000052(82) 0x00000000(0)` |
| `/soc/qcom,cci0@ac15000/qcom,eeprom0/status` | `status` | string | `ok` |
| `/soc/qcom,cci0@ac15000/qcom,eeprom1/clock-names` | `clock-names` | string | `cam_clk` |
| `/soc/qcom,cci0@ac15000/qcom,eeprom1/clocks` | `clocks` | u32 | `0x0000003b(59) 0x00000068(104)` |
| `/soc/qcom,cci0@ac15000/qcom,eeprom1/compatible` | `compatible` | string | `qcom,eeprom` |
| `/soc/qcom,cci0@ac15000/qcom,eeprom1/gpios` | `gpios` | u32 | `0x000000c5(197) 0x00000068(104) 0x00000000(0) 0x000000c5(197) 0x00000007(7) 0x00000000(0)` |
| `/soc/qcom,cci0@ac15000/qcom,eeprom1/status` | `status` | string | `ok` |
| `/soc/qcom,cci0@ac15000/qcom,i2c_custom_mode/status` | `status` | string | `ok` |
| `/soc/qcom,cci0@ac15000/qcom,i2c_fast_mode/status` | `status` | string | `ok` |
| `/soc/qcom,cci0@ac15000/qcom,i2c_fast_plus_mode/status` | `status` | string | `ok` |
| `/soc/qcom,cci0@ac15000/qcom,i2c_standard_mode/status` | `status` | string | `ok` |
| `/soc/qcom,cci0@ac15000/reg` | `reg` | u32 | `0x0ac15000(180441088) 0x00001000(4096)` |
| `/soc/qcom,cci0@ac15000/status` | `status` | string | `ok` |
| `/soc/qcom,cci1@ac16000/clock-names` | `clock-names` | string | `cci_1_clk_src \| cci_1_clk` |
| `/soc/qcom,cci1@ac16000/clocks` | `clocks` | u32 | `0x0000003b(59) 0x0000000d(13) 0x0000003b(59) 0x0000000c(12)` |
| `/soc/qcom,cci1@ac16000/compatible` | `compatible` | string | `qcom,cci \| simple-bus` |
| `/soc/qcom,cci1@ac16000/interrupt-names` | `interrupt-names` | string | `CCI1` |
| `/soc/qcom,cci1@ac16000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x000001ab(427) 0x00000001(1)` |
| `/soc/qcom,cci1@ac16000/qcom,i2c_custom_mode/status` | `status` | string | `ok` |
| `/soc/qcom,cci1@ac16000/qcom,i2c_fast_mode/status` | `status` | string | `ok` |
| `/soc/qcom,cci1@ac16000/qcom,i2c_fast_plus_mode/status` | `status` | string | `ok` |
| `/soc/qcom,cci1@ac16000/qcom,i2c_standard_mode/status` | `status` | string | `ok` |
| `/soc/qcom,cci1@ac16000/reg` | `reg` | u32 | `0x0ac16000(180445184) 0x00001000(4096)` |
| `/soc/qcom,cci1@ac16000/status` | `status` | string | `ok` |
| `/soc/qcom,cci2@ac17000/clock-names` | `clock-names` | string | `cci_2_clk_src \| cci_2_clk` |
| `/soc/qcom,cci2@ac17000/clocks` | `clocks` | u32 | `0x0000003b(59) 0x0000000f(15) 0x0000003b(59) 0x0000000e(14)` |
| `/soc/qcom,cci2@ac17000/compatible` | `compatible` | string | `qcom,cci \| simple-bus` |
| `/soc/qcom,cci2@ac17000/interrupt-names` | `interrupt-names` | string | `CCI2` |
| `/soc/qcom,cci2@ac17000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x000001ac(428) 0x00000001(1)` |
| `/soc/qcom,cci2@ac17000/qcom,i2c_custom_mode/status` | `status` | string | `ok` |
| `/soc/qcom,cci2@ac17000/qcom,i2c_fast_mode/status` | `status` | string | `ok` |
| `/soc/qcom,cci2@ac17000/qcom,i2c_fast_plus_mode/status` | `status` | string | `ok` |
| `/soc/qcom,cci2@ac17000/qcom,i2c_standard_mode/status` | `status` | string | `ok` |
| `/soc/qcom,cci2@ac17000/reg` | `reg` | u32 | `0x0ac17000(180449280) 0x00001000(4096)` |
| `/soc/qcom,cci2@ac17000/status` | `status` | string | `ok` |

## Display

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/soc/qcom,mdss_mdp@ae00000/clock-names` | `clock-names` | string | `gcc_bus \| iface_clk \| branch_clk \| core_clk \| vsync_clk \| lut_clk` |
| `/soc/qcom,mdss_mdp@ae00000/clocks` | `clocks` | u32 | `0x0000002c(44) 0x00000012(18) 0x0000003c(60) 0x00000002(2) 0x0000003c(60) 0x0000003d(61) 0x0000003c(60) 0x0000003e(62) 0x0000003c(60) 0x00000049(73) 0x0000003c(60) 0x00000040(64)` |
| `/soc/qcom,mdss_mdp@ae00000/compatible` | `compatible` | string | `qcom,sde-kms` |
| `/soc/qcom,mdss_mdp@ae00000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000053(83) 0x00000004(4)` |
| `/soc/qcom,mdss_mdp@ae00000/qcom,platform-supply-entries/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,mdss_mdp@ae00000/qcom,platform-supply-entries/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,mdss_mdp@ae00000/qcom,platform-supply-entries/qcom,platform-supply-entry@0/reg` | `reg` | u32 | `0x00000000(0)` |
| `/soc/qcom,mdss_mdp@ae00000/reg` | `reg` | u32 | `0x0ae00000(182452224) 0x00084000(540672) 0x0aeb0000(183173120) 0x00002008(8200) 0x0af80000(184025088) 0x00007000(28672) 0x00400000(4194304) 0x00002000(8192)` |

## GIC/ITS

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/soc/interrupt-controller@17100000/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/interrupt-controller@17100000/#size-cells` | `#size-cells` | u32 | `0x00000001(1)` |
| `/soc/interrupt-controller@17100000/compatible` | `compatible` | string | `arm,gic-v3` |
| `/soc/interrupt-controller@17100000/interrupts` | `interrupts` | u32 | `0x00000001(1) 0x00000009(9) 0x00000004(4)` |
| `/soc/interrupt-controller@17100000/msi-controller@17140000/compatible` | `compatible` | string | `arm,gic-v3-its` |
| `/soc/interrupt-controller@17100000/msi-controller@17140000/reg` | `reg` | u32 | `0x17140000(387186688) 0x00020000(131072)` |
| `/soc/interrupt-controller@17100000/ranges` | `ranges` | empty | `` |
| `/soc/interrupt-controller@17100000/reg` | `reg` | u32 | `0x17100000(386924544) 0x00010000(65536) 0x17180000(387448832) 0x00200000(2097152)` |

## GPU

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/soc/qcom,kgsl-3d0@3d00000/clock-names` | `clock-names` | string | `gcc_gpu_memnoc_gfx \| gcc_gpu_snoc_dvm_gfx \| gpu_cc_ahb \| apb_pclk` |
| `/soc/qcom,kgsl-3d0@3d00000/clocks` | `clocks` | u32 | `0x0000002c(44) 0x00000025(37) 0x0000002c(44) 0x00000026(38) 0x0000004e(78) 0x00000000(0) 0x0000003f(63) 0x00000000(0)` |
| `/soc/qcom,kgsl-3d0@3d00000/compatible` | `compatible` | string | `qcom,adreno-gpu-gen7-9-1 \| qcom,kgsl-3d0` |
| `/soc/qcom,kgsl-3d0@3d00000/interrupt-names` | `interrupt-names` | string | `kgsl_3d0_irq` |
| `/soc/qcom,kgsl-3d0@3d00000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x0000012c(300) 0x00000004(4)` |
| `/soc/qcom,kgsl-3d0@3d00000/qcom,gpu-mempools/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,kgsl-3d0@3d00000/qcom,gpu-mempools/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,kgsl-3d0@3d00000/qcom,gpu-mempools/compatible` | `compatible` | string | `qcom,gpu-mempools` |
| `/soc/qcom,kgsl-3d0@3d00000/qcom,gpu-mempools/qcom,gpu-mempool@0/reg` | `reg` | u32 | `0x00000000(0)` |
| `/soc/qcom,kgsl-3d0@3d00000/qcom,gpu-mempools/qcom,gpu-mempool@1/reg` | `reg` | u32 | `0x00000001(1)` |
| `/soc/qcom,kgsl-3d0@3d00000/qcom,gpu-mempools/qcom,gpu-mempool@2/reg` | `reg` | u32 | `0x00000002(2)` |
| `/soc/qcom,kgsl-3d0@3d00000/qcom,gpu-mempools/qcom,gpu-mempool@3/reg` | `reg` | u32 | `0x00000003(3)` |
| `/soc/qcom,kgsl-3d0@3d00000/qcom,gpu-mempools/qcom,gpu-mempool@4/reg` | `reg` | u32 | `0x00000004(4)` |
| `/soc/qcom,kgsl-3d0@3d00000/qcom,gpu-mempools/qcom,gpu-mempool@5/reg` | `reg` | u32 | `0x00000005(5)` |
| `/soc/qcom,kgsl-3d0@3d00000/reg` | `reg` | u32 | `0x03d00000(63963136) 0x00040000(262144) 0x03d61000(64360448) 0x00003000(12288) 0x03d50000(64290816) 0x00010000(65536) 0x03d9e000(64610304) 0x00002000(8192) 0x10900000(277872640) 0x00080000(524288) 0x10048000(268730368) 0x00008000(32768) 0x10b05000(279990272) 0x00001000(4096)` |
| `/soc/qcom,kgsl-3d0@3d00000/status` | `status` | string | `ok` |

## Hypervisor

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/hypervisor/#address-cells` | `#address-cells` | u32 | `0x00000002(2)` |
| `/hypervisor/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/hypervisor/compatible` | `compatible` | string | `qcom,gunyah-hypervisor-1.0 \| qcom,gunyah-hypervisor \| simple-bus` |
| `/hypervisor/qcom,gh-watchdog/compatible` | `compatible` | string | `qcom,gh-watchdog` |
| `/hypervisor/qcom,gh-watchdog/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000000(0) 0x00000004(4)` |
| `/hypervisor/qcom,gunyah-vm/compatible` | `compatible` | string | `qcom,gunyah-vm-id-1.0 \| qcom,gunyah-vm-id` |
| `/hypervisor/qcom,gunyah-vm/qcom,vendor` | `qcom,vendor` | string | `Qualcomm` |
| `/hypervisor/qcom,gunyah-vm/qcom,vmid` | `qcom,vmid` | u32 | `0x00000003(3)` |
| `/hypervisor/qcom,resource-manager-rpc@ea6bd8b9992a805c/compatible` | `compatible` | string | `gunyah-resource-manager \| qcom,resource-manager-1-0 \| qcom,resource-manager \| qcom,gunyah-message-queue \| qcom,gunyah-capability` |
| `/hypervisor/qcom,resource-manager-rpc@ea6bd8b9992a805c/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x000003a0(928) 0x00000001(1) 0x00000000(0) 0x000003a1(929) 0x00000001(1)` |
| `/hypervisor/qcom,resource-manager-rpc@ea6bd8b9992a805c/qcom,free-irq-start` | `qcom,free-irq-start` | u32 | `0x000003c0(960)` |
| `/hypervisor/qcom,resource-manager-rpc@ea6bd8b9992a805c/qcom,is-full-duplex` | `qcom,is-full-duplex` | empty | `` |
| `/hypervisor/qcom,resource-manager-rpc@ea6bd8b9992a805c/qcom,rx-message-size` | `qcom,rx-message-size` | u32 | `0x000000f0(240)` |
| `/hypervisor/qcom,resource-manager-rpc@ea6bd8b9992a805c/qcom,rx-queue-depth` | `qcom,rx-queue-depth` | u32 | `0x00000008(8)` |
| `/hypervisor/qcom,resource-manager-rpc@ea6bd8b9992a805c/qcom,tx-message-size` | `qcom,tx-message-size` | u32 | `0x000000f0(240)` |
| `/hypervisor/qcom,resource-manager-rpc@ea6bd8b9992a805c/qcom,tx-queue-depth` | `qcom,tx-queue-depth` | u32 | `0x00000008(8)` |
| `/hypervisor/qcom,resource-manager-rpc@ea6bd8b9992a805c/reg` | `reg` | u32 | `0xea6bd8b9(3932936377) 0x992a805c(2569699420) 0xea6bd8b9(3932936377) 0x992a5635(2569688629)` |

## Memory

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/memory/reg` | `reg` | u32 | `0x00000000(0) 0x816e0000(2171469824) 0x00000000(0) 0x00320000(3276800) 0x00000000(0) 0x81cf5000(2177847296) 0x00000000(0) 0x0000b000(45056) 0x00000000(0) 0x81f20000(2180120576) 0x00000000(0) 0x00580000(5767168) 0x00000000(0) 0xd8800000(3632267264) 0x00000000(0) 0x00000000(0) 0x00000000(0) 0xe1bb0000(3787128832) 0x00000000(0) 0x1dc50000(499449856) 0x00000000(0) 0xffe00000(4292870144) 0x00000000(0) 0x00200000(2097152) 0x00000008(8) 0x80000000(2147483648) 0x00000000(0) 0x2f700000(795869184) 0x00...` |

## PCIe

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/soc/apps-smmu@15000000/pcie_qtb@16cd000/compatible` | `compatible` | string | `qcom,qsmmuv500-tbu \| qcom,qtb500` |
| `/soc/apps-smmu@15000000/pcie_qtb@16cd000/reg` | `reg` | u32 | `0x016cd000(23908352) 0x00001000(4096) 0x016c2000(23863296) 0x00001000(4096)` |
| `/soc/qcom,pcie0_msi@0x17110040/compatible` | `compatible` | string | `qcom,pci-msi` |
| `/soc/qcom,pcie0_msi@0x17110040/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000300(768) 0x00000001(1) 0x00000000(0) 0x00000301(769) 0x00000001(1) 0x00000000(0) 0x00000302(770) 0x00000001(1) 0x00000000(0) 0x00000303(771) 0x00000001(1) 0x00000000(0) 0x00000304(772) 0x00000001(1) 0x00000000(0) 0x00000305(773) 0x00000001(1) 0x00000000(0) 0x00000306(774) 0x00000001(1) 0x00000000(0) 0x00000307(775) 0x00000001(1) 0x00000000(0) 0x00000308(776) 0x00000001(1) 0x00000000(0) 0x00000309(777) 0x00000001(1) 0x00000000(0) 0x0000030a(778) 0x00000001(1) 0x00000000(0)...` |
| `/soc/qcom,pcie0_msi@0x17110040/reg` | `reg` | u32 | `0x17110040(386990144) 0x00000000(0)` |
| `/soc/qcom,pcie0_msi@0x17110040/status` | `status` | string | `disabled` |
| `/soc/qcom,pcie1_msi@0x17110040/compatible` | `compatible` | string | `qcom,pci-msi` |
| `/soc/qcom,pcie1_msi@0x17110040/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000320(800) 0x00000001(1) 0x00000000(0) 0x00000321(801) 0x00000001(1) 0x00000000(0) 0x00000322(802) 0x00000001(1) 0x00000000(0) 0x00000323(803) 0x00000001(1) 0x00000000(0) 0x00000324(804) 0x00000001(1) 0x00000000(0) 0x00000325(805) 0x00000001(1) 0x00000000(0) 0x00000326(806) 0x00000001(1) 0x00000000(0) 0x00000327(807) 0x00000001(1) 0x00000000(0) 0x00000328(808) 0x00000001(1) 0x00000000(0) 0x00000329(809) 0x00000001(1) 0x00000000(0) 0x0000032a(810) 0x00000001(1) 0x00000000(0)...` |
| `/soc/qcom,pcie1_msi@0x17110040/reg` | `reg` | u32 | `0x17110040(386990144) 0x00000000(0)` |
| `/soc/qcom,pcie1_msi@0x17110040/status` | `status` | string | `disabled` |
| `/soc/qcom,pcie@1c00000/#address-cells` | `#address-cells` | u32 | `0x00000003(3)` |
| `/soc/qcom,pcie@1c00000/#size-cells` | `#size-cells` | u32 | `0x00000002(2)` |
| `/soc/qcom,pcie@1c00000/clock-names` | `clock-names` | string | `gcc_cnoc_pcie_sf_axi_clk` |
| `/soc/qcom,pcie@1c00000/clocks` | `clocks` | u32 | `0x0000002c(44) 0x0000000b(11)` |
| `/soc/qcom,pcie@1c00000/compatible` | `compatible` | string | `qcom,pci-msm` |
| `/soc/qcom,pcie@1c00000/interrupt-names` | `interrupt-names` | string | `int_global_int \| int_a \| int_b \| int_c \| int_d` |
| `/soc/qcom,pcie@1c00000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x0000008c(140) 0x00000004(4) 0x00000000(0) 0x00000095(149) 0x00000004(4) 0x00000000(0) 0x00000096(150) 0x00000004(4) 0x00000000(0) 0x00000097(151) 0x00000004(4) 0x00000000(0) 0x00000098(152) 0x00000004(4)` |
| `/soc/qcom,pcie@1c00000/pcie0_rp/#address-cells` | `#address-cells` | u32 | `0x00000005(5)` |
| `/soc/qcom,pcie@1c00000/pcie0_rp/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,pcie@1c00000/pcie0_rp/cnss_pci0/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,pcie@1c00000/pcie0_rp/cnss_pci0/#size-cells` | `#size-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,pcie@1c00000/pcie0_rp/cnss_pci0/cnss_pci_iommu_group0/qcom,iommu-dma` | `qcom,iommu-dma` | string | `fastmap` |
| `/soc/qcom,pcie@1c00000/pcie0_rp/cnss_pci0/reg` | `reg` | u32 | `0x00000000(0) 0x00000000(0) 0x00000000(0) 0x00000000(0) 0x00000000(0)` |
| `/soc/qcom,pcie@1c00000/pcie0_rp/reg` | `reg` | u32 | `0x00000000(0) 0x00000000(0) 0x00000000(0) 0x00000000(0) 0x00000000(0)` |
| `/soc/qcom,pcie@1c00000/ranges` | `ranges` | u32 | `0x01000000(16777216) 0x00000000(0) 0x60200000(1612709888) 0x60200000(1612709888) 0x00000000(0) 0x00100000(1048576) 0x02000000(33554432) 0x00000000(0) 0x60300000(1613758464) 0x60300000(1613758464) 0x00000000(0) 0x03d00000(63963136)` |
| `/soc/qcom,pcie@1c00000/reg` | `reg` | u32 | `0x01c00000(29360128) 0x00003000(12288) 0x01c06000(29384704) 0x00002000(8192) 0x60000000(1610612736) 0x00000f1d(3869) 0x60000f20(1610616608) 0x000000a8(168) 0x60001000(1610616832) 0x00001000(4096) 0x60100000(1611661312) 0x00100000(1048576) 0x01d07000(30437376) 0x00007000(28672)` |
| `/soc/qcom,pcie@1c08000/#address-cells` | `#address-cells` | u32 | `0x00000003(3)` |
| `/soc/qcom,pcie@1c08000/#size-cells` | `#size-cells` | u32 | `0x00000002(2)` |
| `/soc/qcom,pcie@1c08000/clock-names` | `clock-names` | string | `pcie_pipe_clk \| pcie_ref_clk_src \| pcie_aux_clk \| pcie_cfg_ahb_clk \| pcie_mstr_axi_clk \| pcie_slv_axi_clk \| pcie_clkref_en \| pcie_slv_q2a_axi_clk \| pcie_rate_change_clk \| gcc_ddrss_pcie_sf_qtb_clk \| pcie_aggre_noc_axi_clk \| gcc_cnoc_pcie_sf_axi_clk \| pcie_pipe_clk_mux \| pcie_pipe_clk_ext_src \| pcie_phy_aux_clk` |
| `/soc/qcom,pcie@1c08000/clocks` | `clocks` | u32 | `0x0000002c(44) 0x00000039(57) 0x0000002d(45) 0x00000000(0) 0x0000002c(44) 0x00000031(49) 0x0000002c(44) 0x00000033(51) 0x0000002c(44) 0x00000034(52) 0x0000002c(44) 0x0000003b(59) 0x00000056(86) 0x00000001(1) 0x0000002c(44) 0x0000003c(60) 0x0000002c(44) 0x00000037(55) 0x0000002c(44) 0x0000000f(15) 0x0000002c(44) 0x00000000(0) 0x0000002c(44) 0x0000000b(11) 0x0000002c(44) 0x0000003a(58) 0x00000049(73) 0x0000002c(44) 0x00000035(53)` |
| `/soc/qcom,pcie@1c08000/compatible` | `compatible` | string | `qcom,pci-msm` |
| `/soc/qcom,pcie@1c08000/interrupt-names` | `interrupt-names` | string | `int_global_int \| int_a \| int_b \| int_c \| int_d` |
| `/soc/qcom,pcie@1c08000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000132(306) 0x00000004(4) 0x00000000(0) 0x000001b2(434) 0x00000004(4) 0x00000000(0) 0x000001b3(435) 0x00000004(4) 0x00000000(0) 0x000001b6(438) 0x00000004(4) 0x00000000(0) 0x000001b7(439) 0x00000004(4)` |
| `/soc/qcom,pcie@1c08000/pcie1_rp/reg` | `reg` | u32 | `0x00000000(0) 0x00000000(0) 0x00000000(0) 0x00000000(0) 0x00000000(0)` |
| `/soc/qcom,pcie@1c08000/ranges` | `ranges` | u32 | `0x01000000(16777216) 0x00000000(0) 0x40200000(1075838976) 0x40200000(1075838976) 0x00000000(0) 0x00100000(1048576) 0x02000000(33554432) 0x00000000(0) 0x40300000(1076887552) 0x40300000(1076887552) 0x00000000(0) 0x1fd00000(533725184)` |
| `/soc/qcom,pcie@1c08000/reg` | `reg` | u32 | `0x01c08000(29392896) 0x00003000(12288) 0x01c0e000(29417472) 0x00002000(8192) 0x40000000(1073741824) 0x00000f1d(3869) 0x40000f20(1073745696) 0x000000a8(168) 0x40001000(1073745920) 0x00001000(4096) 0x40100000(1074790400) 0x00100000(1048576)` |
| `/soc/qcom,pcie@1c08000/status` | `status` | string | `disabled` |

## PDC

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/soc/interrupt-controller@b220000/compatible` | `compatible` | string | `qcom,pineapple-pdc \| qcom,pdc` |
| `/soc/interrupt-controller@b220000/reg` | `reg` | u32 | `0x0b220000(186777600) 0x00010000(65536) 0x174000f0(390070512) 0x00000064(100)` |

## ReservedMemory

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/reserved-memory/#address-cells` | `#address-cells` | u32 | `0x00000002(2)` |
| `/reserved-memory/#size-cells` | `#size-cells` | u32 | `0x00000002(2)` |
| `/reserved-memory/adsp_heap_region/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/adsp_mhi_region@81f00000/reg` | `reg` | u32 | `0x00000000(0) 0x81f00000(2179989504) 0x00000000(0) 0x00020000(131072)` |
| `/reserved-memory/adspslpi_region@9df00000/reg` | `reg` | u32 | `0x00000000(0) 0x9df00000(2649751552) 0x00000000(0) 0x05280000(86507520)` |
| `/reserved-memory/aop_cmd_db_region@81c60000/compatible` | `compatible` | string | `qcom,cmd-db` |
| `/reserved-memory/aop_cmd_db_region@81c60000/reg` | `reg` | u32 | `0x00000000(0) 0x81c60000(2177236992) 0x00000000(0) 0x00020000(131072)` |
| `/reserved-memory/aop_tme_uefi_merged_region@81c80000/reg` | `reg` | u32 | `0x00000000(0) 0x81c80000(2177368064) 0x00000000(0) 0x00074000(475136)` |
| `/reserved-memory/botloader_mem@0x81CE4000/reg` | `reg` | u32 | `0x00000000(0) 0x81ce4000(2177777664) 0x00000000(0) 0x00010000(65536)` |
| `/reserved-memory/camera_region@9b300000/reg` | `reg` | u32 | `0x00000000(0) 0x9b300000(2603614208) 0x00000000(0) 0x00800000(8388608)` |
| `/reserved-memory/cdsp_eva_region/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/cdsp_region@9ca00000/reg` | `reg` | u32 | `0x00000000(0) 0x9ca00000(2627731456) 0x00000000(0) 0x01400000(20971520)` |
| `/reserved-memory/chipinfo_region@81cf4000/reg` | `reg` | u32 | `0x00000000(0) 0x81cf4000(2177843200) 0x00000000(0) 0x00001000(4096)` |
| `/reserved-memory/cnss_wlan_region/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/cpusys_vm_region@80e00000/reg` | `reg` | u32 | `0x00000000(0) 0x80e00000(2162163712) 0x00000000(0) 0x00400000(4194304)` |
| `/reserved-memory/cvp_region@9c300000/reg` | `reg` | u32 | `0x00000000(0) 0x9c300000(2620391424) 0x00000000(0) 0x00700000(7340032)` |
| `/reserved-memory/demura_region_0/reg` | `reg` | u32 | `0x00000000(0) 0x00000000(0) 0x00000000(0) 0x00000000(0)` |
| `/reserved-memory/demura_region_1/reg` | `reg` | u32 | `0x00000000(0) 0x00000000(0) 0x00000000(0) 0x00000000(0)` |
| `/reserved-memory/device_info_mem@0xA4F00000/reg` | `reg` | u32 | `0x00000000(0) 0xa4f00000(2767192064) 0x00000000(0) 0x00008000(32768)` |
| `/reserved-memory/global_sync_region@82600000/reg` | `reg` | u32 | `0x00000000(0) 0x82600000(2187329536) 0x00000000(0) 0x00100000(1048576)` |
| `/reserved-memory/gpu_microcode_region@9b09a000/reg` | `reg` | u32 | `0x00000000(0) 0x9b09a000(2601099264) 0x00000000(0) 0x00002000(8192)` |
| `/reserved-memory/gunyah_hyp_region@80000000/reg` | `reg` | u32 | `0x00000000(0) 0x80000000(2147483648) 0x00000000(0) 0x00e00000(14680064)` |
| `/reserved-memory/hwfence-shmem/reg` | `reg` | u32 | `0x00000000(0) 0xd4e23000(3571593216) 0x00000000(0) 0x002dd000(3002368)` |
| `/reserved-memory/ipa_fw_region@9b080000/reg` | `reg` | u32 | `0x00000000(0) 0x9b080000(2600992768) 0x00000000(0) 0x00010000(65536)` |
| `/reserved-memory/ipa_gsi_region@9b090000/reg` | `reg` | u32 | `0x00000000(0) 0x9b090000(2601058304) 0x00000000(0) 0x0000a000(40960)` |
| `/reserved-memory/linux,cma/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/llcc_lpi_region@ff800000/reg` | `reg` | u32 | `0x00000000(0) 0xff800000(4286578688) 0x00000000(0) 0x00600000(6291456)` |
| `/reserved-memory/lost_reg_mem/reg` | `reg` | u32 | `0x00000000(0) 0x9b09c000(2601107456) 0x00000000(0) 0x00004000(16384)` |
| `/reserved-memory/mem_dump_region/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/mpss_dsm_region@86b00000/reg` | `reg` | u32 | `0x00000000(0) 0x86b00000(2259681280) 0x00000000(0) 0x04900000(76546048)` |
| `/reserved-memory/mpss_dsm_region@86b00000/status` | `status` | string | `disabled` |
| `/reserved-memory/mpss_dsm_region_2@8b400000/reg` | `reg` | u32 | `0x00000000(0) 0x8b400000(2336227328) 0x00000000(0) 0x00800000(8388608)` |
| `/reserved-memory/mpss_dsm_region_2@8b400000/status` | `status` | string | `disabled` |
| `/reserved-memory/mpss_region@8bc00000/reg` | `reg` | u32 | `0x00000000(0) 0x8bc00000(2344615936) 0x00000000(0) 0x0f400000(255852544)` |
| `/reserved-memory/mpss_region@8bc00000/status` | `status` | string | `disabled` |
| `/reserved-memory/non_secure_display_region/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/oem_vm_region@f7c00000/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/oem_vm_region@f7c00000/reg` | `reg` | u32 | `0x00000000(0) 0xf7c00000(4156555264) 0x00000000(0) 0x04c00000(79691776)` |
| `/reserved-memory/pvmfw_region@0x824a0000/reg` | `reg` | u32 | `0x00000000(0) 0x824a0000(2185887744) 0x00000000(0) 0x00100000(1048576)` |
| `/reserved-memory/q6_adsp_dtb_region@9de80000/reg` | `reg` | u32 | `0x00000000(0) 0x9de80000(2649227264) 0x00000000(0) 0x00080000(524288)` |
| `/reserved-memory/q6_cdsp_dtb_region@9de00000/reg` | `reg` | u32 | `0x00000000(0) 0x9de00000(2648702976) 0x00000000(0) 0x00080000(524288)` |
| `/reserved-memory/q6_mpss_dtb_region@9b000000/reg` | `reg` | u32 | `0x00000000(0) 0x9b000000(2600468480) 0x00000000(0) 0x00080000(524288)` |
| `/reserved-memory/qdss_region@82800000/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/qdss_region@82800000/reg` | `reg` | u32 | `0x00000000(0) 0x82800000(2189426688) 0x00000000(0) 0x02000000(33554432)` |
| `/reserved-memory/qlink_logging_region@84800000/reg` | `reg` | u32 | `0x00000000(0) 0x84800000(2222981120) 0x00000000(0) 0x00200000(2097152)` |
| `/reserved-memory/qmc_dma_region/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/qseecom_region/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/qseecom_ta_region/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/ramoops_region/compatible` | `compatible` | string | `ramoops` |
| `/reserved-memory/ranges` | `ranges` | empty | `` |
| `/reserved-memory/secure_cdsp_region/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/smem_region@81d00000/compatible` | `compatible` | string | `qcom,smem` |
| `/reserved-memory/smem_region@81d00000/reg` | `reg` | u32 | `0x00000000(0) 0x81d00000(2177892352) 0x00000000(0) 0x00200000(2097152)` |
| `/reserved-memory/sp_region/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/splash_region/reg` | `reg` | u32 | `0x00000000(0) 0xd5100000(3574595584) 0x00000000(0) 0x02b00000(45088768)` |
| `/reserved-memory/spss_region_region@9b0a0000/reg` | `reg` | u32 | `0x00000000(0) 0x9b0a0000(2601123840) 0x00000000(0) 0x001e0000(1966080)` |
| `/reserved-memory/spu_secure_shared_memory_region@9b280000/reg` | `reg` | u32 | `0x00000000(0) 0x9b280000(2603089920) 0x00000000(0) 0x00060000(393216)` |
| `/reserved-memory/spu_secure_shared_memory_region@9b2e0000/reg` | `reg` | u32 | `0x00000000(0) 0x9b2e0000(2603483136) 0x00000000(0) 0x00020000(131072)` |
| `/reserved-memory/trust_ui_vm_region@f3800000/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/trust_ui_vm_region@f3800000/reg` | `reg` | u32 | `0x00000000(0) 0xf3800000(4085252096) 0x00000000(0) 0x04400000(71303168)` |
| `/reserved-memory/tz_merged_region@d8000000/reg` | `reg` | u32 | `0x00000000(0) 0xd8000000(3623878656) 0x00000000(0) 0x00800000(8388608)` |
| `/reserved-memory/tz_stat_region@82700000/reg` | `reg` | u32 | `0x00000000(0) 0x82700000(2188378112) 0x00000000(0) 0x00100000(1048576)` |
| `/reserved-memory/va_md_mem_region/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/video_region@9bb00000/reg` | `reg` | u32 | `0x00000000(0) 0x9bb00000(2612002816) 0x00000000(0) 0x00800000(8388608)` |
| `/reserved-memory/vm_comm_mem_region/compatible` | `compatible` | string | `shared-dma-pool` |
| `/reserved-memory/xbl_aop_merged_region@81a00000/reg` | `reg` | u32 | `0x00000000(0) 0x81a00000(2174746624) 0x00000000(0) 0x00260000(2490368)` |

## SMMU

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/soc/apps-smmu@15000000/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/apps-smmu@15000000/#size-cells` | `#size-cells` | u32 | `0x00000001(1)` |
| `/soc/apps-smmu@15000000/anoc_1_qtb@16f1000/compatible` | `compatible` | string | `qcom,qsmmuv500-tbu \| qcom,qtb500` |
| `/soc/apps-smmu@15000000/anoc_1_qtb@16f1000/reg` | `reg` | u32 | `0x016f1000(24055808) 0x00001000(4096) 0x016e1100(23990528) 0x00001000(4096)` |
| `/soc/apps-smmu@15000000/anoc_2_qtb@171a000/compatible` | `compatible` | string | `qcom,qsmmuv500-tbu \| qcom,qtb500` |
| `/soc/apps-smmu@15000000/anoc_2_qtb@171a000/reg` | `reg` | u32 | `0x0171a000(24223744) 0x00001000(4096) 0x01701000(24121344) 0x00001000(4096)` |
| `/soc/apps-smmu@15000000/cam_hf_qtb@17d2000/compatible` | `compatible` | string | `qcom,qsmmuv500-tbu \| qcom,qtb500` |
| `/soc/apps-smmu@15000000/cam_hf_qtb@17d2000/reg` | `reg` | u32 | `0x017d2000(24977408) 0x00001000(4096) 0x01782000(24649728) 0x00001000(4096)` |
| `/soc/apps-smmu@15000000/compatible` | `compatible` | string | `qcom,qsmmu-v500` |
| `/soc/apps-smmu@15000000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000041(65) 0x00000004(4) 0x00000000(0) 0x00000061(97) 0x00000004(4) 0x00000000(0) 0x00000062(98) 0x00000004(4) 0x00000000(0) 0x00000063(99) 0x00000004(4) 0x00000000(0) 0x00000064(100) 0x00000004(4) 0x00000000(0) 0x00000065(101) 0x00000004(4) 0x00000000(0) 0x00000066(102) 0x00000004(4) 0x00000000(0) 0x00000067(103) 0x00000004(4) 0x00000000(0) 0x00000068(104) 0x00000004(4) 0x00000000(0) 0x00000069(105) 0x00000004(4) 0x00000000(0) 0x0000006a(106) 0x00000004(4) 0x00000000(0) 0x0...` |
| `/soc/apps-smmu@15000000/lpass_qtb@7b3000/compatible` | `compatible` | string | `qcom,qsmmuv500-tbu \| qcom,qtb500` |
| `/soc/apps-smmu@15000000/lpass_qtb@7b3000/reg` | `reg` | u32 | `0x007b3000(8073216) 0x00001000(4096) 0x007be000(8118272) 0x00001000(4096)` |
| `/soc/apps-smmu@15000000/mdp_hf_qtb@17d0000/compatible` | `compatible` | string | `qcom,qsmmuv500-tbu \| qcom,qtb500` |
| `/soc/apps-smmu@15000000/mdp_hf_qtb@17d0000/reg` | `reg` | u32 | `0x017d0000(24969216) 0x00001000(4096) 0x01782000(24649728) 0x00001000(4096)` |
| `/soc/apps-smmu@15000000/nsp_qtb@7d3000/compatible` | `compatible` | string | `qcom,qsmmuv500-tbu \| qcom,qtb500` |
| `/soc/apps-smmu@15000000/nsp_qtb@7d3000/reg` | `reg` | u32 | `0x007d3000(8204288) 0x00001000(4096) 0x007df000(8253440) 0x00001000(4096)` |
| `/soc/apps-smmu@15000000/ranges` | `ranges` | empty | `` |
| `/soc/apps-smmu@15000000/reg` | `reg` | u32 | `0x15000000(352321536) 0x00100000(1048576) 0x151fe000(354410496) 0x00000040(64)` |
| `/soc/apps-smmu@15000000/sf_qtb@17d1000/compatible` | `compatible` | string | `qcom,qsmmuv500-tbu \| qcom,qtb500` |
| `/soc/apps-smmu@15000000/sf_qtb@17d1000/reg` | `reg` | u32 | `0x017d1000(24973312) 0x00001000(4096) 0x01782000(24649728) 0x00001000(4096)` |
| `/soc/kgsl-smmu@3da0000/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/kgsl-smmu@3da0000/#size-cells` | `#size-cells` | u32 | `0x00000001(1)` |
| `/soc/kgsl-smmu@3da0000/clock-names` | `clock-names` | string | `gpu_cc_hlos1_vote_gpu_smmu \| gcc_gpu_memnoc_gfx \| gcc_gpu_snoc_dvm_gfx \| gpu_cc_ahb` |
| `/soc/kgsl-smmu@3da0000/clocks` | `clocks` | u32 | `0x0000004e(78) 0x00000012(18) 0x0000002c(44) 0x00000025(37) 0x0000002c(44) 0x00000026(38) 0x0000004e(78) 0x00000000(0)` |
| `/soc/kgsl-smmu@3da0000/compatible` | `compatible` | string | `qcom,qsmmu-v500 \| qcom,adreno-smmu` |
| `/soc/kgsl-smmu@3da0000/gpu_qtb@3de8000/compatible` | `compatible` | string | `qcom,qsmmuv500-tbu \| qcom,qtb500` |
| `/soc/kgsl-smmu@3da0000/gpu_qtb@3de8000/reg` | `reg` | u32 | `0x03de8000(64913408) 0x00001000(4096) 0x03dec000(64929792) 0x00001000(4096)` |
| `/soc/kgsl-smmu@3da0000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x000002a1(673) 0x00000004(4) 0x00000000(0) 0x000002a5(677) 0x00000004(4) 0x00000000(0) 0x000002a6(678) 0x00000004(4) 0x00000000(0) 0x000002a7(679) 0x00000004(4) 0x00000000(0) 0x000002a8(680) 0x00000004(4) 0x00000000(0) 0x000002a9(681) 0x00000004(4) 0x00000000(0) 0x000002aa(682) 0x00000004(4) 0x00000000(0) 0x000002ab(683) 0x00000004(4) 0x00000000(0) 0x000002ac(684) 0x00000004(4) 0x00000000(0) 0x000002ad(685) 0x00000004(4) 0x00000000(0) 0x000002ae(686) 0x00000004(4) 0x00000000(0)...` |
| `/soc/kgsl-smmu@3da0000/ranges` | `ranges` | empty | `` |
| `/soc/kgsl-smmu@3da0000/reg` | `reg` | u32 | `0x03da0000(64618496) 0x00040000(262144) 0x03de6000(64905216) 0x00000040(64)` |
| `/soc/kgsl-smmu@3da0000/vdd-supply` | `vdd-supply` | u32 | `0x000000f9(249)` |
| `/soc/qcom,kgsl-iommu@3da0000/compatible` | `compatible` | string | `qcom,kgsl-smmu-v2` |
| `/soc/qcom,kgsl-iommu@3da0000/gfx3d_lpac/compatible` | `compatible` | string | `qcom,smmu-kgsl-cb` |
| `/soc/qcom,kgsl-iommu@3da0000/gfx3d_lpac/iommus` | `iommus` | u32 | `0x000000ff(255) 0x00000001(1) 0x00000000(0)` |
| `/soc/qcom,kgsl-iommu@3da0000/gfx3d_lpac/qcom,iommu-dma` | `qcom,iommu-dma` | string | `disabled` |
| `/soc/qcom,kgsl-iommu@3da0000/gfx3d_secure/compatible` | `compatible` | string | `qcom,smmu-kgsl-cb` |
| `/soc/qcom,kgsl-iommu@3da0000/gfx3d_secure/iommus` | `iommus` | u32 | `0x000000ff(255) 0x00000002(2) 0x00000000(0)` |
| `/soc/qcom,kgsl-iommu@3da0000/gfx3d_secure/qcom,iommu-dma` | `qcom,iommu-dma` | string | `disabled` |
| `/soc/qcom,kgsl-iommu@3da0000/gfx3d_user/compatible` | `compatible` | string | `qcom,smmu-kgsl-cb` |
| `/soc/qcom,kgsl-iommu@3da0000/gfx3d_user/iommus` | `iommus` | u32 | `0x000000ff(255) 0x00000000(0) 0x00000000(0)` |
| `/soc/qcom,kgsl-iommu@3da0000/gfx3d_user/qcom,iommu-dma` | `qcom,iommu-dma` | string | `disabled` |
| `/soc/qcom,kgsl-iommu@3da0000/reg` | `reg` | u32 | `0x03da0000(64618496) 0x00040000(262144)` |
| `/soc/ssusb@a600000/dwc3@a600000/iommus` | `iommus` | u32 | `0x00000052(82) 0x00000040(64) 0x00000000(0)` |
| `/soc/ssusb@a600000/dwc3@a600000/qcom,iommu-dma` | `qcom,iommu-dma` | string | `atomic` |

## SPMI/PMIC

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/soc/qcom,spmi@c42d000/#address-cells` | `#address-cells` | u32 | `0x00000002(2)` |
| `/soc/qcom,spmi@c42d000/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/compatible` | `compatible` | string | `qcom,spmi-pmic-arb` |
| `/soc/qcom,spmi@c42d000/interrupt-names` | `interrupt-names` | string | `periph_irq` |
| `/soc/qcom,spmi@c42d000/qcom,pm8010@c/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8010@c/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8010@c/compatible` | `compatible` | string | `qcom,spmi-pmic` |
| `/soc/qcom,spmi@c42d000/qcom,pm8010@c/pm8010m-temp-alarm@2400/compatible` | `compatible` | string | `qcom,spmi-temp-alarm` |
| `/soc/qcom,spmi@c42d000/qcom,pm8010@c/pm8010m-temp-alarm@2400/interrupts` | `interrupts` | u32 | `0x0000000c(12) 0x00000024(36) 0x00000000(0) 0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8010@c/pm8010m-temp-alarm@2400/reg` | `reg` | u32 | `0x00002400(9216)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8010@c/reg` | `reg` | u32 | `0x0000000c(12) 0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8010@d/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8010@d/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8010@d/compatible` | `compatible` | string | `qcom,spmi-pmic` |
| `/soc/qcom,spmi@c42d000/qcom,pm8010@d/pm8010n-temp-alarm@2400/compatible` | `compatible` | string | `qcom,spmi-temp-alarm` |
| `/soc/qcom,spmi@c42d000/qcom,pm8010@d/pm8010n-temp-alarm@2400/interrupts` | `interrupts` | u32 | `0x0000000d(13) 0x00000024(36) 0x00000000(0) 0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8010@d/pm8010n-temp-alarm@2400/reg` | `reg` | u32 | `0x00002400(9216)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8010@d/reg` | `reg` | u32 | `0x0000000d(13) 0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/bcl@4700/compatible` | `compatible` | string | `qcom,bcl-v5` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/bcl@4700/interrupt-names` | `interrupt-names` | string | `bcl-lvl0 \| bcl-lvl1 \| bcl-lvl2` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/bcl@4700/interrupts` | `interrupts` | u32 | `0x00000001(1) 0x00000047(71) 0x00000000(0) 0x00000000(0) 0x00000001(1) 0x00000047(71) 0x00000001(1) 0x00000000(0) 0x00000001(1) 0x00000047(71) 0x00000002(2) 0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/bcl@4700/reg` | `reg` | u32 | `0x00004700(18176) 0x00000100(256)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/compatible` | `compatible` | string | `qcom,spmi-pmic` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/pinctrl@8800/compatible` | `compatible` | string | `qcom,pm8550-gpio` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/pinctrl@8800/reg` | `reg` | u32 | `0x00008800(34816)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/pm8550-temp-alarm@a00/compatible` | `compatible` | string | `qcom,spmi-temp-alarm` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/pm8550-temp-alarm@a00/interrupts` | `interrupts` | u32 | `0x00000001(1) 0x0000000a(10) 0x00000000(0) 0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/pm8550-temp-alarm@a00/reg` | `reg` | u32 | `0x00000a00(2560)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/pwms@e800/compatible` | `compatible` | string | `qcom,pwm-lpg` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/pwms@e800/reg` | `reg` | u32 | `0x0000e800(59392)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/pwms@eb00/compatible` | `compatible` | string | `qcom,pwm-lpg` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/pwms@eb00/reg` | `reg` | u32 | `0x0000eb00(60160)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/qcom,flash_led@ee00/compatible` | `compatible` | string | `qcom,pm8350c-flash-led` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/qcom,flash_led@ee00/interrupt-names` | `interrupt-names` | string | `led-fault-irq \| all-ramp-down-done-irq \| all-ramp-up-done-irq` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/qcom,flash_led@ee00/interrupts` | `interrupts` | u32 | `0x00000001(1) 0x000000ee(238) 0x00000000(0) 0x00000001(1) 0x00000001(1) 0x000000ee(238) 0x00000003(3) 0x00000001(1) 0x00000001(1) 0x000000ee(238) 0x00000004(4) 0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/qcom,flash_led@ee00/reg` | `reg` | u32 | `0x0000ee00(60928)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/qcom,flash_led@ee00/status` | `status` | string | `ok` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/qcom,leds@ef00/compatible` | `compatible` | string | `qcom,tri-led` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/qcom,leds@ef00/reg` | `reg` | u32 | `0x0000ef00(61184)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550@1/reg` | `reg` | u32 | `0x00000001(1) 0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/bcl-soc/compatible` | `compatible` | string | `qcom,msm-bcl-soc` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/bcl@4700/compatible` | `compatible` | string | `qcom,bcl-v5` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/bcl@4700/interrupt-names` | `interrupt-names` | string | `bcl-lvl0 \| bcl-lvl1 \| bcl-lvl2` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/bcl@4700/interrupts` | `interrupts` | u32 | `0x00000007(7) 0x00000047(71) 0x00000000(0) 0x00000000(0) 0x00000007(7) 0x00000047(71) 0x00000001(1) 0x00000000(0) 0x00000007(7) 0x00000047(71) 0x00000002(2) 0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/bcl@4700/reg` | `reg` | u32 | `0x00004700(18176) 0x00000100(256)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/compatible` | `compatible` | string | `qcom,spmi-pmic` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/pinctrl@8800/compatible` | `compatible` | string | `qcom,pm8550b-gpio` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/pinctrl@8800/reg` | `reg` | u32 | `0x00008800(34816)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/pm8550b-temp-alarm-lite@c00/compatible` | `compatible` | string | `qcom,spmi-temp-alarm` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/pm8550b-temp-alarm-lite@c00/interrupts` | `interrupts` | u32 | `0x00000007(7) 0x0000000c(12) 0x00000000(0) 0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/pm8550b-temp-alarm-lite@c00/reg` | `reg` | u32 | `0x00000c00(3072)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/pm8550b-temp-alarm@a00/compatible` | `compatible` | string | `qcom,spmi-temp-alarm` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/pm8550b-temp-alarm@a00/interrupts` | `interrupts` | u32 | `0x00000007(7) 0x0000000a(10) 0x00000000(0) 0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/pm8550b-temp-alarm@a00/reg` | `reg` | u32 | `0x00000a00(2560)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/qcom,hv-haptics@f000/compatible` | `compatible` | string | `qcom,hv-haptics` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/qcom,hv-haptics@f000/interrupt-names` | `interrupt-names` | string | `fifo-empty` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/qcom,hv-haptics@f000/interrupts` | `interrupts` | u32 | `0x00000007(7) 0x000000f0(240) 0x00000001(1) 0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/qcom,hv-haptics@f000/reg` | `reg` | u32 | `0x0000f000(61440) 0x0000f100(61696) 0x0000f200(61952)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/reg` | `reg` | u32 | `0x00000007(7) 0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550ve@8/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550ve@8/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550ve@8/compatible` | `compatible` | string | `qcom,spmi-pmic` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550ve@8/pinctrl@8800/compatible` | `compatible` | string | `qcom,pm8550ve-gpio` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550ve@8/pinctrl@8800/reg` | `reg` | u32 | `0x00008800(34816)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550ve@8/pm8550ve-temp-alarm@a00/compatible` | `compatible` | string | `qcom,spmi-temp-alarm` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550ve@8/pm8550ve-temp-alarm@a00/interrupts` | `interrupts` | u32 | `0x00000008(8) 0x0000000a(10) 0x00000000(0) 0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550ve@8/pm8550ve-temp-alarm@a00/reg` | `reg` | u32 | `0x00000a00(2560)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550ve@8/reg` | `reg` | u32 | `0x00000008(8) 0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@2/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@2/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@2/compatible` | `compatible` | string | `qcom,spmi-pmic` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@2/pinctrl@8800/compatible` | `compatible` | string | `qcom,pm8550vs-gpio` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@2/pinctrl@8800/reg` | `reg` | u32 | `0x00008800(34816)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@2/pm8550vs-c-temp-alarm@a00/compatible` | `compatible` | string | `qcom,spmi-temp-alarm` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@2/pm8550vs-c-temp-alarm@a00/interrupts` | `interrupts` | u32 | `0x00000002(2) 0x0000000a(10) 0x00000000(0) 0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@2/pm8550vs-c-temp-alarm@a00/reg` | `reg` | u32 | `0x00000a00(2560)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@2/reg` | `reg` | u32 | `0x00000002(2) 0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@3/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@3/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@3/compatible` | `compatible` | string | `qcom,spmi-pmic` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@3/pinctrl@8800/compatible` | `compatible` | string | `qcom,pm8550vs-gpio` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@3/pinctrl@8800/reg` | `reg` | u32 | `0x00008800(34816)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@3/pm8550vs-d-temp-alarm@a00/compatible` | `compatible` | string | `qcom,spmi-temp-alarm` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@3/pm8550vs-d-temp-alarm@a00/interrupts` | `interrupts` | u32 | `0x00000003(3) 0x0000000a(10) 0x00000000(0) 0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@3/pm8550vs-d-temp-alarm@a00/reg` | `reg` | u32 | `0x00000a00(2560)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@3/reg` | `reg` | u32 | `0x00000003(3) 0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@4/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@4/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@4/compatible` | `compatible` | string | `qcom,spmi-pmic` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@4/pinctrl@8800/compatible` | `compatible` | string | `qcom,pm8550vs-gpio` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@4/pinctrl@8800/reg` | `reg` | u32 | `0x00008800(34816)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@4/pm8550vs-e-temp-alarm@a00/compatible` | `compatible` | string | `qcom,spmi-temp-alarm` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@4/pm8550vs-e-temp-alarm@a00/interrupts` | `interrupts` | u32 | `0x00000004(4) 0x0000000a(10) 0x00000000(0) 0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@4/pm8550vs-e-temp-alarm@a00/reg` | `reg` | u32 | `0x00000a00(2560)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@4/reg` | `reg` | u32 | `0x00000004(4) 0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@6/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@6/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@6/compatible` | `compatible` | string | `qcom,spmi-pmic` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@6/pinctrl@8800/compatible` | `compatible` | string | `qcom,pm8550vs-gpio` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@6/pinctrl@8800/reg` | `reg` | u32 | `0x00008800(34816)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@6/pm8550vs-g-temp-alarm@a00/compatible` | `compatible` | string | `qcom,spmi-temp-alarm` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@6/pm8550vs-g-temp-alarm@a00/interrupts` | `interrupts` | u32 | `0x00000006(6) 0x0000000a(10) 0x00000000(0) 0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@6/pm8550vs-g-temp-alarm@a00/reg` | `reg` | u32 | `0x00000a00(2560)` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550vs@6/reg` | `reg` | u32 | `0x00000006(6) 0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/compatible` | `compatible` | string | `qcom,spmi-pmic` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/oplus-ocp-dev@8200/compatible` | `compatible` | string | `oplus,pmic-ocp-device` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/oplus-ocp-dev@8200/reg` | `reg` | u32 | `0x00008200(33280)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/pinctrl@b800/compatible` | `compatible` | string | `qcom,pmk8550-gpio` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/pinctrl@b800/reg` | `reg` | u32 | `0x0000b800(47104)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/pon_hlos@1300/compatible` | `compatible` | string | `qcom,pm8998-pon` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/pon_hlos@1300/pwrkey/compatible` | `compatible` | string | `qcom,pmk8350-pwrkey` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/pon_hlos@1300/pwrkey/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000013(19) 0x00000007(7) 0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/pon_hlos@1300/pwrkey-resin/compatible` | `compatible` | string | `qcom,pmk8350-pwrkey-resin` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/pon_hlos@1300/pwrkey-resin/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000013(19) 0x00000002(2) 0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/pon_hlos@1300/reg` | `reg` | u32 | `0x00001300(4864) 0x00000800(2048)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/pon_hlos@1300/resin/compatible` | `compatible` | string | `qcom,pmk8350-resin` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/pon_hlos@1300/resin/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000013(19) 0x00000006(6) 0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/pon_pbs@800/compatible` | `compatible` | string | `qcom,qpnp-power-on` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/pon_pbs@800/reg` | `reg` | u32 | `0x00000800(2048)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/pon_pmicwd@800/compatible` | `compatible` | string | `oplus,pmicwd_qpnp-power-on` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/qcom,pwms@e800/compatible` | `compatible` | string | `qcom,pwm-lpg` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/qcom,pwms@e800/reg` | `reg` | u32 | `0x0000e800(59392)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/qcom,pwms@e800/status` | `status` | string | `disabled` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/qcom,pwms@e900/compatible` | `compatible` | string | `qcom,pwm-lpg` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/qcom,pwms@e900/reg` | `reg` | u32 | `0x0000e900(59648)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/qcom,pwms@e900/status` | `status` | string | `disabled` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/reg` | `reg` | u32 | `0x00000000(0) 0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/rtc@6100/compatible` | `compatible` | string | `qcom,pmk8350-rtc` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/rtc@6100/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000062(98) 0x00000001(1) 0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/rtc@6100/reg` | `reg` | u32 | `0x00006100(24832) 0x00006200(25088)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7000/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7000/#size-cells` | `#size-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7000/compatible` | `compatible` | string | `qcom,spmi-sdam` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7000/ocp-log@76/reg` | `reg` | u32 | `0x00000076(118) 0x00000006(6)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7000/reg` | `reg` | u32 | `0x00007000(28672)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7000/smb1510_present@5d/reg` | `reg` | u32 | `0x0000005d(93) 0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7100/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7100/#size-cells` | `#size-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7100/alarm-log@76/reg` | `reg` | u32 | `0x00000076(118) 0x00000006(6)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7100/compatible` | `compatible` | string | `qcom,spmi-sdam` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7100/fmd-set@9a/reg` | `reg` | u32 | `0x0000009a(154) 0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7100/reg` | `reg` | u32 | `0x00007100(28928)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7100/restart@48/reg` | `reg` | u32 | `0x00000048(72) 0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7100/wr_thermal-flag@58/reg` | `reg` | u32 | `0x00000058(88) 0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7400/compatible` | `compatible` | string | `qcom,spmi-sdam` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7400/reg` | `reg` | u32 | `0x00007400(29696)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7500/compatible` | `compatible` | string | `qcom,spmi-sdam` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7500/reg` | `reg` | u32 | `0x00007500(29952)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7c00/compatible` | `compatible` | string | `qcom,spmi-sdam` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7c00/reg` | `reg` | u32 | `0x00007c00(31744)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7d00/compatible` | `compatible` | string | `qcom,spmi-sdam` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@7d00/reg` | `reg` | u32 | `0x00007d00(32000)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@8400/compatible` | `compatible` | string | `qcom,spmi-sdam` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@8400/reg` | `reg` | u32 | `0x00008400(33792)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@8500/compatible` | `compatible` | string | `qcom,spmi-sdam` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@8500/reg` | `reg` | u32 | `0x00008500(34048)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@9800/compatible` | `compatible` | string | `qcom,spmi-sdam` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@9800/reg` | `reg` | u32 | `0x00009800(38912)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@9a00/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@9a00/#size-cells` | `#size-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@9a00/compatible` | `compatible` | string | `qcom,spmi-sdam` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@9a00/reg` | `reg` | u32 | `0x00009a00(39424)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@9d00/compatible` | `compatible` | string | `qcom,spmi-sdam` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@9d00/reg` | `reg` | u32 | `0x00009d00(40192)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@a000/compatible` | `compatible` | string | `qcom,spmi-sdam` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@a000/reg` | `reg` | u32 | `0x0000a000(40960)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@a400/compatible` | `compatible` | string | `qcom,spmi-sdam` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@a400/reg` | `reg` | u32 | `0x0000a400(41984)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@b600/compatible` | `compatible` | string | `qcom,spmi-sdam` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@b600/reg` | `reg` | u32 | `0x0000b600(46592)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/batt_con_therm_adc/reg` | `reg` | u32 | `0x0000014b(331)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/compatible` | `compatible` | string | `qcom,spmi-adc5-gen3` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/interrupt-names` | `interrupt-names` | string | `adc-sdam0 \| adc-sdam1` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000090(144) 0x00000001(1) 0x00000001(1) 0x00000000(0) 0x00000091(145) 0x00000001(1) 0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550_cam_flash_therm/reg` | `reg` | u32 | `0x00000145(325)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550_die_temp/reg` | `reg` | u32 | `0x00000103(259)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550_msm_therm/reg` | `reg` | u32 | `0x00000144(324)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550_offset_ref/reg` | `reg` | u32 | `0x00000100(256)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550_pa_therm1/reg` | `reg` | u32 | `0x00000147(327)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550_pa_therm_2/reg` | `reg` | u32 | `0x0000014a(330)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550_rear_tof_therm/reg` | `reg` | u32 | `0x00000148(328)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550_vph_pwr/reg` | `reg` | u32 | `0x0000018e(398)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550_vref_1p25/reg` | `reg` | u32 | `0x00000101(257)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550_wlan_therm/reg` | `reg` | u32 | `0x00000146(326)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550b_batt_therm/reg` | `reg` | u32 | `0x00000744(1860)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550b_chg_temp/reg` | `reg` | u32 | `0x00000710(1808)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550b_die_temp/reg` | `reg` | u32 | `0x00000703(1795)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550b_ichg_fb/reg` | `reg` | u32 | `0x000007a1(1953)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550b_iin_fb/reg` | `reg` | u32 | `0x00000717(1815)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550b_lite_die_temp/reg` | `reg` | u32 | `0x00000718(1816)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550b_offset_ref/reg` | `reg` | u32 | `0x00000700(1792)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550b_vbat_sns_qbg/reg` | `reg` | u32 | `0x0000078f(1935)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550b_vph_pwr/reg` | `reg` | u32 | `0x0000078e(1934)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550b_vref_1p25/reg` | `reg` | u32 | `0x00000701(1793)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550b_wls_therm/reg` | `reg` | u32 | `0x00000749(1865)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550ve_die_temp/reg` | `reg` | u32 | `0x00000803(2051)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550vs_c_die_temp/reg` | `reg` | u32 | `0x00000203(515)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550vs_d_die_temp/reg` | `reg` | u32 | `0x00000303(771)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550vs_e_die_temp/reg` | `reg` | u32 | `0x00000403(1027)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550vs_g_die_temp/reg` | `reg` | u32 | `0x00000603(1539)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pmk8550_die_temp/reg` | `reg` | u32 | `0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pmk8550_offset_ref/reg` | `reg` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pmk8550_vref_1p25/reg` | `reg` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pmk8550_xo_therm/reg` | `reg` | u32 | `0x00000044(68)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/reg` | `reg` | u32 | `0x00009000(36864) 0x00009100(37120)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/subboard_temp_adc/reg` | `reg` | u32 | `0x0000074c(1868)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/svooc_mos_btb_therm/reg` | `reg` | u32 | `0x0000014d(333)` |
| `/soc/qcom,spmi@c42d000/qcom,pmr735d@a/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmr735d@a/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/qcom,pmr735d@a/compatible` | `compatible` | string | `qcom,spmi-pmic` |
| `/soc/qcom,spmi@c42d000/qcom,pmr735d@a/pinctrl@8800/compatible` | `compatible` | string | `qcom,pmr735d-gpio` |
| `/soc/qcom,spmi@c42d000/qcom,pmr735d@a/pinctrl@8800/reg` | `reg` | u32 | `0x00008800(34816)` |
| `/soc/qcom,spmi@c42d000/qcom,pmr735d@a/pmr735d-temp-alarm@a00/compatible` | `compatible` | string | `qcom,spmi-temp-alarm` |
| `/soc/qcom,spmi@c42d000/qcom,pmr735d@a/pmr735d-temp-alarm@a00/interrupts` | `interrupts` | u32 | `0x0000000a(10) 0x0000000a(10) 0x00000000(0) 0x00000003(3)` |
| `/soc/qcom,spmi@c42d000/qcom,pmr735d@a/pmr735d-temp-alarm@a00/reg` | `reg` | u32 | `0x00000a00(2560)` |
| `/soc/qcom,spmi@c42d000/qcom,pmr735d@a/reg` | `reg` | u32 | `0x0000000a(10) 0x00000000(0)` |
| `/soc/qcom,spmi@c42d000/reg` | `reg` | u32 | `0x0c42d000(205705216) 0x00004000(16384) 0x0c400000(205520896) 0x00003000(12288) 0x0c500000(206569472) 0x00400000(4194304) 0x0c440000(205783040) 0x00080000(524288) 0x0c4c0000(206307328) 0x00010000(65536)` |
| `/soc/qcom,spmi@c432000/#address-cells` | `#address-cells` | u32 | `0x00000002(2)` |
| `/soc/qcom,spmi@c432000/#size-cells` | `#size-cells` | u32 | `0x00000000(0)` |
| `/soc/qcom,spmi@c432000/compatible` | `compatible` | string | `qcom,spmi-pmic-arb` |
| `/soc/qcom,spmi@c432000/interrupt-names` | `interrupt-names` | string | `periph_irq` |
| `/soc/qcom,spmi@c432000/reg` | `reg` | u32 | `0x0c432000(205725696) 0x00004000(16384) 0x0c400000(205520896) 0x00003000(12288) 0x0c500000(206569472) 0x00400000(4194304) 0x0c440000(205783040) 0x00080000(524288) 0x0c4d0000(206372864) 0x00010000(65536)` |
| `/soc/qcom,spmi@c432000/status` | `status` | string | `disabled` |

## Thermal

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/soc/tsens0@c228000/compatible` | `compatible` | string | `qcom,tsens-v2` |
| `/soc/tsens0@c228000/interrupt-names` | `interrupt-names` | string | `uplow \| critical` |
| `/soc/tsens0@c228000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x000001fa(506) 0x00000004(4) 0x00000000(0) 0x00000280(640) 0x00000004(4)` |
| `/soc/tsens0@c228000/reg` | `reg` | u32 | `0x0c228000(203587584) 0x000001ff(511) 0x0c222000(203563008) 0x000001ff(511)` |
| `/soc/tsens1@c229000/compatible` | `compatible` | string | `qcom,tsens-v2` |
| `/soc/tsens1@c229000/interrupt-names` | `interrupt-names` | string | `uplow \| critical` |
| `/soc/tsens1@c229000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x000001fb(507) 0x00000004(4) 0x00000000(0) 0x00000281(641) 0x00000004(4)` |
| `/soc/tsens1@c229000/reg` | `reg` | u32 | `0x0c229000(203591680) 0x000001ff(511) 0x0c223000(203567104) 0x000001ff(511)` |
| `/soc/tsens2@c22a000/compatible` | `compatible` | string | `qcom,tsens-v2` |
| `/soc/tsens2@c22a000/interrupt-names` | `interrupt-names` | string | `uplow \| critical` |
| `/soc/tsens2@c22a000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x000001fc(508) 0x00000004(4) 0x00000000(0) 0x00000282(642) 0x00000004(4)` |
| `/soc/tsens2@c22a000/reg` | `reg` | u32 | `0x0c22a000(203595776) 0x000001ff(511) 0x0c224000(203571200) 0x000001ff(511)` |

## Timer

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/soc/qcom,gh-qtimer@17425000/compatible` | `compatible` | string | `qcom,gh-qtmr` |
| `/soc/qcom,gh-qtimer@17425000/interrupt-names` | `interrupt-names` | string | `qcom,qtmr-intr` |
| `/soc/qcom,gh-qtimer@17425000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x0000000a(10) 0x00000004(4)` |
| `/soc/qcom,gh-qtimer@17425000/reg` | `reg` | u32 | `0x17425000(390221824) 0x00001000(4096)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@9a00/sqm-timer@b8/reg` | `reg` | u32 | `0x000000b8(184) 0x00000002(2)` |
| `/soc/timer/compatible` | `compatible` | string | `arm,armv8-timer` |
| `/soc/timer/interrupts` | `interrupts` | u32 | `0x00000001(1) 0x0000000d(13) 0x0000ff08(65288) 0x00000001(1) 0x0000000e(14) 0x0000ff08(65288) 0x00000001(1) 0x0000000b(11) 0x0000ff08(65288) 0x00000001(1) 0x0000000c(12) 0x0000ff08(65288)` |
| `/soc/timer@17420000/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/timer@17420000/#size-cells` | `#size-cells` | u32 | `0x00000001(1)` |
| `/soc/timer@17420000/compatible` | `compatible` | string | `arm,armv7-timer-mem` |
| `/soc/timer@17420000/frame@17421000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000008(8) 0x00000004(4) 0x00000000(0) 0x00000006(6) 0x00000004(4)` |
| `/soc/timer@17420000/frame@17421000/reg` | `reg` | u32 | `0x17421000(390205440) 0x00001000(4096) 0x17422000(390209536) 0x00001000(4096)` |
| `/soc/timer@17420000/frame@17423000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000009(9) 0x00000004(4)` |
| `/soc/timer@17420000/frame@17423000/reg` | `reg` | u32 | `0x17423000(390213632) 0x00001000(4096)` |
| `/soc/timer@17420000/frame@17423000/status` | `status` | string | `disabled` |
| `/soc/timer@17420000/frame@17425000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x0000000a(10) 0x00000004(4)` |
| `/soc/timer@17420000/frame@17425000/reg` | `reg` | u32 | `0x17425000(390221824) 0x00001000(4096)` |
| `/soc/timer@17420000/frame@17425000/status` | `status` | string | `disabled` |
| `/soc/timer@17420000/frame@17427000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x0000000b(11) 0x00000004(4)` |
| `/soc/timer@17420000/frame@17427000/reg` | `reg` | u32 | `0x17427000(390230016) 0x00001000(4096)` |
| `/soc/timer@17420000/frame@17427000/status` | `status` | string | `disabled` |
| `/soc/timer@17420000/frame@17429000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x0000000c(12) 0x00000004(4)` |
| `/soc/timer@17420000/frame@17429000/reg` | `reg` | u32 | `0x17429000(390238208) 0x00001000(4096)` |
| `/soc/timer@17420000/frame@17429000/status` | `status` | string | `disabled` |
| `/soc/timer@17420000/frame@1742b000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x0000000d(13) 0x00000004(4)` |
| `/soc/timer@17420000/frame@1742b000/reg` | `reg` | u32 | `0x1742b000(390246400) 0x00001000(4096)` |
| `/soc/timer@17420000/frame@1742b000/status` | `status` | string | `disabled` |
| `/soc/timer@17420000/frame@1742d000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x0000000e(14) 0x00000004(4)` |
| `/soc/timer@17420000/frame@1742d000/reg` | `reg` | u32 | `0x1742d000(390254592) 0x00001000(4096)` |
| `/soc/timer@17420000/frame@1742d000/status` | `status` | string | `disabled` |
| `/soc/timer@17420000/ranges` | `ranges` | empty | `` |
| `/soc/timer@17420000/reg` | `reg` | u32 | `0x17420000(390201344) 0x00001000(4096)` |

## UFS

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/soc/ufshc@1d84000/clock-names` | `clock-names` | string | `core_clk \| bus_aggr_clk \| iface_clk \| core_clk_unipro \| core_clk_ice \| ref_clk \| tx_lane0_sync_clk \| rx_lane0_sync_clk \| rx_lane1_sync_clk` |
| `/soc/ufshc@1d84000/clocks` | `clocks` | u32 | `0x0000002c(44) 0x0000009e(158) 0x0000002c(44) 0x00000001(1) 0x0000002c(44) 0x0000009d(157) 0x0000002c(44) 0x000000ad(173) 0x0000002c(44) 0x000000a1(161) 0x0000002d(45) 0x00000004(4) 0x0000002c(44) 0x000000ab(171) 0x0000002c(44) 0x000000a7(167) 0x0000002c(44) 0x000000a9(169)` |
| `/soc/ufshc@1d84000/compatible` | `compatible` | string | `qcom,ufshc` |
| `/soc/ufshc@1d84000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000109(265) 0x00000004(4)` |
| `/soc/ufshc@1d84000/iommus` | `iommus` | u32 | `0x00000052(82) 0x00000060(96) 0x00000000(0)` |
| `/soc/ufshc@1d84000/phy-names` | `phy-names` | string | `ufsphy` |
| `/soc/ufshc@1d84000/phys` | `phys` | u32 | `0x00000058(88)` |
| `/soc/ufshc@1d84000/qcom,iommu-dma` | `qcom,iommu-dma` | string | `fastmap` |
| `/soc/ufshc@1d84000/reg` | `reg` | u32 | `0x01d84000(30949376) 0x00003000(12288) 0x01d88000(30965760) 0x00008000(32768) 0x01d90000(30998528) 0x00009000(36864) 0x01da5000(31084544) 0x00002000(8192) 0x01da4000(31080448) 0x00000010(16)` |
| `/soc/ufshc@1d84000/reset-gpios` | `reset-gpios` | u32 | `0x000000c5(197) 0x000000d2(210) 0x00000001(1)` |
| `/soc/ufshc@1d84000/status` | `status` | string | `ok` |
| `/soc/ufsphy_mem@1d80000/clock-names` | `clock-names` | string | `ref_clk_src \| ref_aux_clk \| qref_clk \| rx_sym0_mux_clk \| rx_sym1_mux_clk \| tx_sym0_mux_clk \| rx_sym0_phy_clk \| rx_sym1_phy_clk \| tx_sym0_phy_clk` |
| `/soc/ufsphy_mem@1d80000/clocks` | `clocks` | u32 | `0x0000002d(45) 0x0000001b(27) 0x0000002c(44) 0x000000a4(164) 0x00000056(86) 0x00000002(2) 0x0000002c(44) 0x000000a8(168) 0x0000002c(44) 0x000000aa(170) 0x0000002c(44) 0x000000ac(172) 0x0000002c(44) 0x000000a7(167) 0x0000002c(44) 0x000000a9(169) 0x0000002c(44) 0x000000ab(171)` |
| `/soc/ufsphy_mem@1d80000/compatible` | `compatible` | string | `qcom,ufs-phy-qmp-v4-pineapple` |
| `/soc/ufsphy_mem@1d80000/reg` | `reg` | u32 | `0x01d80000(30932992) 0x00002000(8192)` |
| `/soc/ufsphy_mem@1d80000/status` | `status` | string | `ok` |

## USB

| DT 路径 | 属性 | 类型 | 值 |
|---|---|---|---|
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/qcom,eusb2-repeater@fd00/compatible` | `compatible` | string | `qcom,pmic-eusb2-repeater` |
| `/soc/qcom,spmi@c42d000/qcom,pm8550b@7/qcom,eusb2-repeater@fd00/reg` | `reg` | u32 | `0x0000fd00(64768)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/sdam@b600/usb-mode@50/reg` | `reg` | u32 | `0x00000050(80) 0x00000001(1)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/pm8550b_usb_therm/reg` | `reg` | u32 | `0x00000747(1863)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/usb_con_therm_adc/reg` | `reg` | u32 | `0x00000747(1863)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/usb_temp_adc_l/reg` | `reg` | u32 | `0x0000074b(1867)` |
| `/soc/qcom,spmi@c42d000/qcom,pmk8550@0/vadc@9000/usb_temp_adc_r/reg` | `reg` | u32 | `0x00000749(1865)` |
| `/soc/ssusb@a600000/#address-cells` | `#address-cells` | u32 | `0x00000001(1)` |
| `/soc/ssusb@a600000/#size-cells` | `#size-cells` | u32 | `0x00000001(1)` |
| `/soc/ssusb@a600000/clock-names` | `clock-names` | string | `core_clk \| iface_clk \| bus_aggr_clk \| utmi_clk \| sleep_clk` |
| `/soc/ssusb@a600000/clocks` | `clocks` | u32 | `0x0000002c(44) 0x000000b0(176) 0x0000002c(44) 0x0000000a(10) 0x0000002c(44) 0x00000003(3) 0x0000002c(44) 0x000000b2(178) 0x0000002c(44) 0x000000b5(181)` |
| `/soc/ssusb@a600000/compatible` | `compatible` | string | `qcom,dwc-usb3-msm` |
| `/soc/ssusb@a600000/dwc3@a600000/compatible` | `compatible` | string | `snps,dwc3` |
| `/soc/ssusb@a600000/dwc3@a600000/dr_mode` | `dr_mode` | string | `otg` |
| `/soc/ssusb@a600000/dwc3@a600000/interrupts` | `interrupts` | u32 | `0x00000000(0) 0x00000085(133) 0x00000004(4)` |
| `/soc/ssusb@a600000/dwc3@a600000/maximum-speed` | `maximum-speed` | string | `super-speed` |
| `/soc/ssusb@a600000/dwc3@a600000/reg` | `reg` | u32 | `0x0a600000(174063616) 0x0000d93c(55612)` |
| `/soc/ssusb@a600000/dwc3@a600000/usb-role-switch` | `usb-role-switch` | empty | `` |
| `/soc/ssusb@a600000/interrupt-names` | `interrupt-names` | string | `pwr_event_irq \| dp_hs_phy_irq \| dm_hs_phy_irq \| ss_phy_irq` |
| `/soc/ssusb@a600000/qcom,use-eusb2-phy` | `qcom,use-eusb2-phy` | empty | `` |
| `/soc/ssusb@a600000/ranges` | `ranges` | empty | `` |
| `/soc/ssusb@a600000/reg` | `reg` | u32 | `0x0a600000(174063616) 0x00100000(1048576) 0x01fc6000(33316864) 0x00000004(4)` |
| `/soc/ssusb@a600000/usb-role-switch` | `usb-role-switch` | empty | `` |
