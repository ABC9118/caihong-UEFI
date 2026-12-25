# scripts/stage3-drivers/touch — caihongtouch 触摸线状态

> 建立：2026-12-25（分对话触摸全链路调研 + 预工作批）。事实源：`docs/input-device-analysis.md`、`docs/gpu-multisystem-plan.md` §4.1、`docs/PROJECT-STATE.md` #105–#107、info 仓 evidence/77/78。

## 当前形态（一句话）

Novatek NT36532（in-cell，物理总线 SPI0/QUP1-SE4 @0x00A90000）→ **TLMM GPIO48-51 bit-bang SPI 运输层**（不碰 GCC/SE4/SMMU/DMA——GENI 路线已被 XPU 墙 + 900E 三连证伪）→ 4ms 轮询 EVENT_BUF → HID Hybrid-Mode 报告。**UEFI 侧零改动**（bit-bang 不需要 SE4 上电）。

## 版本状态机

| 版本 | 状态 | 内容 |
|---|---|---|
| 1.0.0.x | 已证伪 | GENI SE4 + GCC 投票路线（900E×2，XPU 墙） |
| 1.1.0.0 | 已证伪（根因非 XPU） | 纯 TLMM bit-bang，但 pin 页基址错误 `0x0F030000`（全局 tile） |
| 1.2.0.0 | 现役（探针 T0'） | pin 页 `0x0F130000` 修复 + `bb t1..t10` 逐写标记 + CFG/IO 读回；**bring-up 线程从未启动 = 纯探针** |
| 1.3.0.0 | 预工作 staging（本批） | T1 线程启动基础设施（`TOUCH_T1_LAUNCH` 编译门控，默认 0 = 探针行为不变）+ `SeReinit` sclkDiv 真实化 + `SpiErrors` 计数 + GENI 时代死常数/死字段清除 + 启动失败路径 StopFlag 兜底（PW-1）；R3 批：Lenovo 补丁 9 充电抗扰门控移植（`TOUCH_T1_NOISE` 默认 0）+ WDT/ESD 连续帧阈值 + id=30 帧跳过计数 + 自适应空闲轮询 + ~60s 健康行 + 电源回调实际注册（PW-9）+ DisplayOff 映射修复（st==2）+ 0x69 复位警示；批 3：启动充电 `OnAc` 状态自洽 + 健康行 `ac=` 字段 + `build.bat` T1 负检查（门控=0 机器证明）；见下 |

## T0' → T1 闸门（硬件验证纪律，勿跳级）

1. 恢复部署（CI 产物 run 51605111921 或重建；`build.bat` -O0 + 源指纹 + 产物字符串自检全 HAS）。
2. 判据（`docs/gpu-multisystem-plan.md` §4.1）：日志到 `bb t9` + `T0 raw:` 非全 FF + `T0 chipid ok=1` = 运输层通。
3. 运输层通后：把 `caihongtouch.c` 的 `TOUCH_T1_LAUNCH` 从 0 翻到 1（`TouchStartHw` 在 chip-id 成功后启动 `TouchThread` = 固件下载闸门 + 坐标轮询），重建 + 版本号随批。**翻转前不得部署**。
4. 死信号定位：`bb t2..t8` 之间死 = pin tile 写被拦 → 转 UEFI 对线指示（DXE 期 TLMM pin mux + EBS 保活）；`t1` 后即死 = 映射问题；三证据通道全空 = 崩溃在驱动代码之前（PnP/ACPI 绑定/HID minidriver 注册阶段，用 `rd.ps1` PE 读出 + setupapi 日志定位）。

## 部署 / 回收

- 装：`puttouch.sh`（C:\caihongtouch\ + 双 Startup `ca.cmd`=ca11.cmd + keys ca11 副本）；ca11.cmd 装前 purge 旧 DriverStore 包（扫 `Windows\INF\oem*.inf` 内容）+ del 旧 sys + `sc delete`。
- 收：`gettouch.sh`（ntfs-3g ro C: 通道 + ESP vfat ro 通道，FAT32 硬崩幸存）。
- 回滚：删双 Startup `ca.cmd`；删 `C:\caihongtouch\`；`pnputil /delete-driver oem* /uninstall /force`；删 `System32\drivers\caihongtouch.sys*`（#107 现成路径）。
- 证书：**CI 产物自带同包 `caihongtouch-test.cer`**（`sign-package.ps1` 每次构建导出 ephemeral 证书）——部署必须用与 sys 同一次 CI 构建的 cer，不要用本地旧证书配 CI 新 sys（签名不匹配 = 加载失败）。

## 已知缺口（按序）

1. T0' 运输层从未真机走过（2026-12-24 部署批在验证前被环境干净裁定拆除，恢复路径见上）。
2. pen（`touchpanel_pen`/event8，OnePlus Pencil）与屏键（`touchpanel_kpd`）未映射——T1 通后按需。
3. 充电抗扰主机命令（Lenovo 补丁 9：`EVENT_MAP_HOST_CMD 0x50←0x53/0x51` + `DATA_PROTOCOL (id=30)` 非坐标帧过滤）——**已门控移植入 staging（批 2，`TOUCH_T1_NOISE` 默认 0）**；寄存器 `0x1FB605`/命令语义 T1 通后复测。批 3 闭合启动发送与 `OnAc` 状态自洽（回调不投递初始状态）。
4. Trusted Touch（goodix 节点 qts/pVM 架构，novatek 主 IC 无 qts 属性）休眠中——远期。
5. fw 许可未决：见 `fw/PROVENANCE.md`（#79 待裁定项 ④ 同组）。
6. doze 主机命令（无手指 3s 重发 + 唤醒后查）——协议行为学 hardware-verified（UniXNU-sheng），命令 id 待对 Linux nvt 主源核对；`NvtSendHostCommand` 助手已就位（批 2），id 核对后一行命令即可移植。
7. 自适应轮询（bring-up 4ms → 活跃 ~8-17ms 对齐 IC 扫描率、空闲降频类 UniXNU 1.5s/帧）——T1 通后调优。
8. 笔/触控板：sheng Focus Pen M80p（Sharky 驱动内，AGPL 机制参照）与 erhai NT36536 压感/倾斜（ErhaiPack 二进制/yzddmr6 macOS 开源端口）为对照源；事件流笔帧入口=DATA_PROTOCOL id=30 帧过滤（Lenovo 补丁 9 同源）。R3 对照：`分对话/调研/touch/TOUCH-SURVEY-R3-2026-12-25.md`。
9. R3 批（已入 staging）：Lenovo 补丁 9 充电抗扰（ACDC 跟踪 + HOST_CMD 0x53/0x51，`TOUCH_T1_NOISE` 门控默认 0）+ WDT/ESD 连续帧阈值（0x77×3/0xFD-FE×10 + ACI 0x1FB605←0xA5 门控内）+ 自适应空闲轮询（4→50ms）+ ~60s 健康行 + 电源回调实际注册（PW-9 修复）+ 0x69 复位 LCD 黑屏警示（UniXNU NT36672A RFC）。doze 主机命令 id 仍待 Linux nvt 主源核对（助手 `NvtSendHostCommand` 已备，doze 路径未 staged）。
10. INT 线（GPIO162）评估结论（批 3）：保持轮询模式为**有意选择**——IRQ 化需配置 GIC-700 + TLMM 中断 mux，同属「未验证寄存器面」风险类（GENI/GCC 路线同理被证伪）；工厂 `GpioInt` edge 形状已归档（TB321FU DSDT TSC1 参考）。T1 稳定后若报告延迟不达标再评估（远期 T2）。
