# uefi/ — caihong 诊断 UEFI（阶段 1C）

基于 [Project-Silicium/Mu-Silicium](https://github.com/Project-Silicium/Mu-Silicium)（固定提交 `3aa95a72d469234755e2bcf2841ec6c0e83863e9`）的**开源-only**诊断 UEFI 板级覆盖层。目标设备：OnePlus Pad Pro（内部代号 `caihong`，SM8650/Pineapple）。

## 状态与边界

- **状态**：工程骨架 + Actions 构建流程。**从未在真机构建、从未启动、从未刷写**。
- **范围**：只出诊断镜像（UEFI Shell、GOP 帧缓冲、内存地图/ACPI/设备路径查看、BDS 菜单）。不装 Windows、不带厂商驱动、不打二进制补丁。
- **许可边界**：不复制、不打包任何厂商专有二进制（第三方工程的 `Binaries/`、面板 XML、`*.patched.efi` 均不入境）；复用上游 BSD-2-Clause-Patent 代码时保留归属。
- **硬件 bring-up 次序**（用户指定，2026-12-19）：**显示 > 触摸 > 蓝牙 > 其它**。本镜像对显示的贡献是 GOP/帧缓冲枚举与寄存器诊断输出；面板重新初始化属后续迭代（见下）。

## 仓库结构

```text
uefi/
  README.md                     本文件
  scripts/build.sh              构建编排（克隆 Mu-Silicium 固定提交 + 装入板级包 + 编译）
  Resources/Configs/caihong.toml  FD 基址/大小、输出格式（raw FD）
  caihongPkg/                   板级包（复制进 Mu 树的 Platforms/OnePlus/）
    README.md                   逐文件说明 + 证据状态表 + 已知缺口
    caihong.dsc / caihong.fdf
    DeviceBuild.py              stuart/edk2toolext 平台构建入口
    Include/{APRIORI,DXE,RAW}.inc
    Applications/CaiHongDiag/      只读诊断驱动（迭代 2，自动运行）
    Library/{MemoryMapLib,ConfigurationMapLib}/
.github/workflows/build-uefi.yml  Actions 手动触发编译 + 产物 + 来源摘要
```

## 构建

**只在 GitHub Actions 构建**（项目铁律 §2.3）：推 `uefi/` 与 workflow 后，`workflow_dispatch` 手动触发 `build-uefi.yml`。依赖安装只用 Ubuntu 官方软件源，不换镜像。

产物（artifact，保留 30 天）：
- `Mu-caihong-diagnostic-<short-sha>.fd`：原始 UEFI FD（**不是** Android boot 镜像）
- `SILICIUM_UEFI.fd`、SHA256 摘要、构建日志

⚠️ **产物标注**：未在本机验证、禁止直接刷入；`fastboot boot`/刷写属阶段 2，需单独授权（stage1c 方案 §4）。

## v1 诊断能力与已知缺口（诚实清单）

**具备（编译期确定）**：
- UEFI Shell 核心 + `AcpiViewApp`（ACPI 表查看/校验）+ `dp` 动态命令（设备路径树）
- GOP 帧缓冲（SimpleFbDxe，覆盖 `Display_Reserved` 0xD5100000/0x2B00000，dt-live）+ 图形控制台 + BDS 菜单
- 内存地图、GIC/定时器/PSCI 架构框架、IORT DT 生成、SMBIOS（中性字符串）
- 开源 USB 主机栈模块（UsbBus/UsbKb/UsbMassStorage）
- DEBUG 构建的帧内调试输出（FrameBufferSerialPortLib）
- **只读诊断驱动 CaiHongDiag（迭代 2）**：开机自动运行（v1 无输入通道——USB 主机/串口/触摸初始化均为厂商二进制专属），GOP/帧缓冲自检、内存与配置映射表运行时自检、GIC/GICR/ITS、SMMU、PCIe ECAM 枚举、TLMM、MDSS/DSI/USB/UFS/SPMI/UART 只读导出；屏幕分页轮播摘要，完整原始导出写入 `Display_Reserved+0x1C00000`（magic CHDD），摘要写入 `UEFI_Log` 区（magic CHLG）

**缺口（v1 不含，需后续迭代/阶段 2 决策）**：
- **面板初始化**：MDSS/DSI 初始化驱动为厂商二进制专属；SimpleFbDxe 只映射已存在的帧缓冲，不点亮面板。真机上帧缓冲是否有效属 uefi-gate。
- **USB 输入**：XHCI/PHY/时钟初始化为厂商二进制专属 → v1 真机上 USB 键盘预期不可用（用户约束：最多一把 USB 键盘、无鼠标）。
- **物理串口**：0x89c000 为 `qcom,qup_uart`（GENI，非 16550，evidence/16、26）；开源 16550 驱动不适用，厂商 SerialDxe 为二进制。迭代 2 起诊断结果经内存区导出（CHDD/CHLG）+ 帧缓冲轮播输出，不依赖串口；GENI UART 开源驱动评估仍属后续迭代。
- **UFS/EMMC/SD、触摸、音频、PMIC、时钟、SMMU/ITS 枚举**：均依赖厂商初始化驱动；v1 只做静态资源地图（`acpi/resource-map.csv`），真机枚举待迭代 2 的只读诊断驱动。
- **UEFI 内存地图修正**：MemoryMapLib 中 uefi-gate 候选值需在首版真机 dump 后回填（stage1c 方案 §3.4 门控）。

## 迭代计划

1. **迭代 1（已绿，run#4 `1061cb6`）**：Actions 编译绿灯 + FD ≤ 5 MiB（uefi_a/b 分区约束，evidence/73）+ 产物/摘要/溯源。
2. **迭代 2（已落地）**：只读诊断驱动 CaiHongDiag（自动运行，GOP 自检 + 安全段/外设段寄存器导出 + CHDD/CHLG 内存区导出）；workflow 增加 `target` 输入（RELEASE 默认/DEBUG 可选，DEBUG 启用帧内日志通道）；BUILDLOG artifact 路径修复（`with:path` 不展开 `$RUNNER_TEMP`，改用 `${{ runner.temp }}`）。待办：物理串口方案评估（GENI UART 开源驱动移植）；红acted DTB 策展与 DtPlatformDxe 嵌入评估。
3. **迭代 3+**：按显示>触摸>蓝牙次序的 bring-up 决策（厂商驱动许可/移植 vs 开源重写），每一步真机操作都需单独授权。

## 参考边界（可复用 vs 不可复用）

- **可复用**：Mu-Silicium 上游结构与构建方法（BSD-2-Clause-Patent）；giuliaPkg（同 SoC 板级包）的 DSC/FDF/库结构；第三方工程的工程方法与失败地图。
- **不可复用**：第三方 `Binaries/` 专有二进制与补丁、其 toml 中来自 OPD2404/Android 15-16 基线的打包参数、第三方 AML/偏移/驱动。其 `caihong.toml` 的 FD 布局（0xA7100000/0x400000）仅作 uefi-gate 候选。
- 详见 `docs/archive/stage1c-uefi-diagnostic-plan.md` §2。
