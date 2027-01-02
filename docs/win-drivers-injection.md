# Windows 驱动无输入注入方案（caihong 驱动包）

> 2027-01-02。目标：Android 侧投放 → Windows 启动时**无人值守**完成 4 个驱动包的导入，
> 且能**验证成功**。脚本 `win-drivers\install-drivers.ps1`（`-Auto` 模式）+ 触发三件套。

## 0. 一句话

把驱动包放到 `C:\Windows\caihong\win-drivers\`，由系统级入口（SetupComplete / RunOnce /
SYSTEM 计划任务）在启动时调 `install-drivers.ps1 -Auto`；脚本信任证书 → pnputil 装包 →
拷贝 GPU UMD/固件 → 校验 → 写结果 JSON 和 `drivers.done` 标记，全部通过才打勾，否则下次
开机再来。

## 1. 之前自动注入为什么容易失败（设计上逐个堵）

| 坑 | 应对 |
|---|---|
| 上下文不是管理员/SYSTEM（UAC 卡住或弹窗） | `-Auto` 只接受已提权上下文，非管理员直接退出 1（不弹窗）；入口选 SYSTEM（SetupComplete 或 `schtasks /ru SYSTEM`） |
| 跑得太早，PnP 还没枚举完 | `-Auto` 先等 PnP 就绪（`Get-PnpDevice` 轮询，最长 90 s） |
| PowerShell 5.1 把 UTF-8 无 BOM + 中文脚本读成乱码 → 语法错误 | 脚本**纯 ASCII**（这次 WiFi 自动注入的坑就是这个） |
| 测试签名驱动进不了内核 | 检查 `bcdedit` testsigning；未开则 `bcdedit /set testsigning on` 并记 `reboot-required` 到结果 |
| 证书没进机器存储 | 每个包先 `certutil -addstore Root` + `TrustedPublisher`，退出码进结果 |
| pnputil 偶发失败（设备还没就绪等） | 每个 inf 重试 3 次（间隔 5 s），每次退出码都写日志 |
| 失败静默，Android 侧看不到 | 全程写 `C:\Windows\caihong\install-drivers.log` + `driver-inject-result.json` |
| 重启后重复注入 | 幂等；全部通过后写 `C:\Windows\caihong\drivers.done`，`-Auto` 看到它直接 exit 0 |
| GPU 的 UMD/固件/注册表没人管 | 脚本负责：UMD→System32/SysWOW64，固件→`System32\drivers\adreno750\`，两条 Vulkan ICD 注册表 |

## 2. 目录与文件

Android 侧（离线，写 NTFS Windows 卷）：

```
\Windows\caihong\win-drivers\        <- 整个 win-drivers 包（4 个 inf+sys+cat、cer、UMD、固件、probes）
\Windows\Setup\Scripts\SetupComplete.cmd   <- 由 trigger-setup-complete.cmd 拷过去（安装完跑一次，SYSTEM）
```

Windows 侧运行期（脚本自建）：

```
\Windows\caihong\install-drivers.log
\Windows\caihong\driver-inject-result.json
\Windows\caihong\drivers.done
```

## 3. 触发方式（三选一，建议 SetupComplete 为主）

1. **SetupComplete.cmd**（首选，无 UI，SYSTEM，安装结束自动跑一次）：
   `trigger-setup-complete.cmd` 内容拷成 `C:\Windows\Setup\Scripts\SetupComplete.cmd`。
2. **RunOnce**（已装好的系统，管理员跑一次 `trigger-runonce.cmd`）。
3. **SYSTEM 计划任务**（开机就跑，`trigger-schtask.cmd`，`schtasks /sc onstart /ru SYSTEM`）。

三者都是调同一条命令：

```
powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File C:\Windows\caihong\win-drivers\install-drivers.ps1 -Auto
```

## 4. `-Auto` 的执行顺序（脚本内部）

1. 幂等检查：`drivers.done` + 上次结果 ok → exit 0。
2. `bcdedit` testsigning 检查（必要时打开并记 `reboot-required`）。
3. 等 PnP 就绪（≤90 s）。
4-1. touch：证书 → `pnputil /add-driver caihongtouch.inf /install`（重试 3 次）。
4-2. wifi：证书 → `tb710wcn.inf` + `qcwlanhmt8380.inf`（各重试 3 次）。
4-3. gpu：证书 → `Adreno750.inf`；UMD 拷贝 8 个 dll+json、固件 3 个文件、Vulkan ICD 两条 reg。
5. `pnputil /scan-devices`。
6. 校验：`pnputil /enum-drivers` 是否含各 `*.inf`；`Get-PnpDevice` 看
   `ACPI\NVT36532\0`（触摸）、`ACPI\QCOM0750\0`（GPU）状态是否 OK。
7. 写 `driver-inject-result.json`（每步 ok/detail）+ `drivers.done`（仅全绿时）。
8. 退出码 0（全绿）/ 1（有失败，下次启动再试）。

## 5. 已知前置（脚本之外、Android 侧要保证）

- **testsigning**：若首次启动时还是 OFF，脚本会把它打开但**需要重启一次**才生效；
  调用方（app）应在首次运行后重启一次，让 `-Auto` 在第二次启动补完。
- **Wi-Fi**：还需要 ESP 上的 `PcieWifiLoader` 链（PCIe0 上电 + WCN7850 SSDT → `ACPI\TBI0001`）；
  没有这个 ACPI 节点，wifi 两个包装了也不会 bind。
- 驱动包文件完整（`qcwlan\` 需整套固件文件），且路径一致。

## 6. 验证与回读

`driver-inject-result.json` 示例字段：`time / auto / only / testsigning / steps[] / ok`。
Android 侧下次挂载卷时读这三个文件即可判断是否需要再试。

## 7. 可维护版本：manifest 驱动 + 常驻开机任务（2027-01-02 追加）

需求从「首次安装时注入」扩到「用到一半也可以更新驱动 / 装新适配的硬件」→ 改设计：

- **`manifest.json`** 是唯一事实源：`{schema, packages:[{id, version, certs[], infs[], infNames[], nodes[], umd{}, firmware{}, reg[]}]}`。
  新增驱动 = 丢文件 + 加一条 manifest；更新驱动 = 改该包 `version`（或放一个 `force.flag`）。
- **`inject-drivers.ps1`**（新的注入器）：读 manifest → 对比 `C:\Windows\caihong\inject-state.json`
  里每包已生效的 version → 只处理「没装过 / 版本变了 / 校验不过」的包 → 安装 + 校验
  （`pnputil /enum-drivers` + `Get-PnpDevice` 的 nodes）→ 写回 state / `inject-result.json`。
  无 manifest 硬编码，纯 ASCII，`-Auto` 无人值守。
- **常驻触发**：`SetupComplete.cmd` 跑完第一次注入后顺便登记一个 SYSTEM 开机计划任务
  `caihong-drivers`（`schtasks /sc onstart /ru SYSTEM`）；从此**每次开机**都会跑一次
  （无事可做时秒过）。Android app 只要在关机状态下把新包/新 manifest 写进
  `\Windows\caihong\win-drivers\`，下次开机会自动应用——不必重装系统。
- 原有的 `install-drivers.ps1` 保留为手动/交互式兜底（不带 manifest 的目录也能用）。

流程小结：**掉新驱动 → 更新 manifest（或 force.flag）→ 下次开机的 SYSTEM 任务自动应用 → app 侧读
`inject-result.json` 确认**。
