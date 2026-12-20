CHOSEN: stdout-path: /soc/qcom,qupv3_2_geni_se@8c0000/qcom,qup_uart@89c000:115200n8 | bootargs head: loglevel=6 kpti=0 log_buf_len=1M swiotlb=noforce kernel.panic_on_rcu_stall=1 fw_devlink.strict=1 service_locator.enable=1 rcupdate.rcu_expedited=1 rcu_nocbs=0-7
CPU: /cpus/cpu@0 | reg: 0x0 0x0 | enable: psci
CPU: /cpus/cpu@0/l2-cache | reg: - | enable: 
CPU: /cpus/cpu@0/l2-cache/l3-cache | reg: - | enable: 
CPU: /cpus/cpu@100 | reg: 0x0 0x100 | enable: psci
CPU: /cpus/cpu@200 | reg: 0x0 0x200 | enable: psci
CPU: /cpus/cpu@200/l2-cache | reg: - | enable: 
CPU: /cpus/cpu@300 | reg: 0x0 0x300 | enable: psci
CPU: /cpus/cpu@300/l2-cache | reg: - | enable: 
CPU: /cpus/cpu@400 | reg: 0x0 0x400 | enable: psci
CPU: /cpus/cpu@400/l2-cache | reg: - | enable: 
CPU: /cpus/cpu@500 | reg: 0x0 0x500 | enable: psci
CPU: /cpus/cpu@500/l2-cache | reg: - | enable: 
CPU: /cpus/cpu@600 | reg: 0x0 0x600 | enable: psci
CPU: /cpus/cpu@600/l2-cache | reg: - | enable: 
CPU: /cpus/cpu@700 | reg: 0x0 0x700 | enable: psci
CPU: /cpus/cpu@700/l2-cache | reg: - | enable: 
PSCI: /soc/psci | compat: arm,psci-1.0 | method: smc | suspend: - | off: - | on: - | affinf: - | sys_off: - | sys_reset: -
GICD: /soc/interrupt-controller@17100000 | reg: 0x17100000 0x10000 0x17180000 0x200000 | ext-data: - | #int-cells: 
ITS: /soc/interrupt-controller@17100000/msi-controller@17140000 | reg: 0x17140000 0x20000 | msi-controller: true
PCIE: /soc/interconnect@16c0000 | qcom,pineapple-pcie_anoc | reg: 0x16c0000 0x12200 | bus-range: - | domain: -
PCIE: /soc/crm@1d01000 | qcom,pcie-crm | reg: 0x1d01000 0x3000 0x1d04800 0x800 0x1d05000 0x2000 0x1d04000 0x800 | bus-range: - | domain: -
UFS: /soc/ufshc@1d84000 | qcom,ufshc | reg: 0x1d84000 0x3000 0x1d88000 0x8000
GPU: /soc/qcom,kgsl-3d0@3d00000 | qcom,adreno-gpu-gen7-9-1 | reg0: 0x3d00000 0x40000 0x3d61000 0x3000
SMMU: /soc/kgsl-smmu@3da0000 | qcom,qsmmu-v500 | reg: 0x3da0000 0x40000 0x3de6000 0x40
GPU: /soc/kgsl-smmu@3da0000 | qcom,qsmmu-v500 | reg0: 0x3da0000 0x40000 0x3de6000 0x40
SMMU: /soc/kgsl-smmu@3da0000/gpu_qtb@3de8000 | qcom,qsmmuv500-tbu | reg: 0x3de8000 0x1000 0x3dec000 0x1000
SMMU: /soc/ubwcp-smmu@179a0000 | qcom,qsmmu-v500 | reg: 0x179a0000 0x10000
SMMU: /soc/ubwcp-smmu@179a0000/ubwcp_qtb@179e8000 | qcom,qsmmuv500-tbu | reg: 0x179e8000 0x1000 0x179ec000 0x1000
SMMU: /soc/apps-smmu@15000000 | qcom,qsmmu-v500 | reg: 0x15000000 0x100000 0x151fe000 0x40
SMMU: /soc/apps-smmu@15000000/anoc_1_qtb@16f1000 | qcom,qsmmuv500-tbu | reg: 0x16f1000 0x1000 0x16e1100 0x1000
SMMU: /soc/apps-smmu@15000000/anoc_2_qtb@171a000 | qcom,qsmmuv500-tbu | reg: 0x171a000 0x1000 0x1701000 0x1000
SMMU: /soc/apps-smmu@15000000/cam_hf_qtb@17d2000 | qcom,qsmmuv500-tbu | reg: 0x17d2000 0x1000 0x1782000 0x1000
SMMU: /soc/apps-smmu@15000000/nsp_qtb@7d3000 | qcom,qsmmuv500-tbu | reg: 0x7d3000 0x1000 0x7df000 0x1000
SMMU: /soc/apps-smmu@15000000/lpass_qtb@7b3000 | qcom,qsmmuv500-tbu | reg: 0x7b3000 0x1000 0x7be000 0x1000
SMMU: /soc/apps-smmu@15000000/pcie_qtb@16cd000 | qcom,qsmmuv500-tbu | reg: 0x16cd000 0x1000 0x16c2000 0x1000
SMMU: /soc/apps-smmu@15000000/sf_qtb@17d1000 | qcom,qsmmuv500-tbu | reg: 0x17d1000 0x1000 0x1782000 0x1000
SMMU: /soc/apps-smmu@15000000/mdp_hf_qtb@17d0000 | qcom,qsmmuv500-tbu | reg: 0x17d0000 0x1000 0x1782000 0x1000
UART(dbg): /soc/qcom,qupv3_2_geni_se@8c0000/qcom,qup_uart@89c000 | reg: 0x89c000 0x4000 | clock-freq: -
SMMU: /soc/qcom,kgsl-iommu@3da0000 | qcom,kgsl-smmu-v2 | reg: 0x3da0000 0x40000
GPU: /soc/qcom,kgsl-iommu@3da0000 | qcom,kgsl-smmu-v2 | reg0: 0x3da0000 0x40000
---
来源：Android /sys/firmware/fdt（live.fdt 1131738B sha256 b4cc451e0ec4cf20e5a3204518ac77faf6d4d7f38b23bb02e97bba08691eea9a，2026-12-20 root 提取）
解析注记：DTB 头 size_dt_struct/size_dt_strings 互换（ABL quirk）——必须用 off_dt_strings 定界结构块（否则仅得 1022/5115 节点）
补充（同轮深挖）：UFS /soc/ufshc@1d84000 qcom,ufshc reg 0x1d84000/0x3000+0x1d88000/0x8000；apps-smmu /soc/apps-smmu@15000000 qcom,qsmmu-v500 reg 0x15000000/0x100000+0x151fe000/0x40；GPU /soc/qcom,kgsl-3d0@3d00000 adreno-gpu-gen7-9-1；UART(SPCR) /soc/qcom,qupv3_2_geni_se@8c0000/qcom,qup_uart@89c000 reg 0x89c000/0x4000（stdout-path 115200n8）；PCIe RC0 /soc/qcom,pcie@1c00000 qcom,pci-msm domain0 ECAM 0x60000000(+0x60100000/0x100000, pcie_sm 0x1d07000/0x7000)；RC1 @1c08000 domain1 0x40000000；/memory 14 分片组（含 0x880000000+0x2f700000、0xa00000000+0x200000000 高带）；CPU MPIDR 0x0,0x100..0x700 enable=psci；PSCI 1.0 smc；GICD 0x17100000/0x10000 GICR 0x17180000/0x200000 ITS 0x17140000/0x20000 msi-controller=true
