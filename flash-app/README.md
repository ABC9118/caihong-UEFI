# caihong-flash-app 0.1（壳 + 只读探针）

> 安卓端 Windows 刷写 App 的 **0.1 工程骨架**：UI 壳（coui 2.3.0，平板优先 5 屏）
> **+ 三个只读探针**（root 授权测试 / 分区表 live 显示 / GitHub 镜像连接测试）。
> 写操作面（分区/GPT/刷写/合体修补/WIM/下载编排）全部经 `DeviceEngine` 接口隔离，
> 0.1 仅提供 `NoopDeviceEngine`（接口先行，BOOT-REPAIR §5.6）。

## 定位与风险面分类（0.1 口径）

- **UI 壳**：零写操作面（同 v1 裁定）。
- **只读探针**（0.1 新增，用户 2026-12-27 指示）：
  - **root 探针**：环境只读探测（File.exists 统计级）+ `su -c id` 授权测试。
    人闸双保险=按钮触发 + KernelSU/Magisk 系统授权框；**启动/compose 期零执行**。
  - **分区探针**：`/proc/partitions` 世界可读通道（零权限零 root）live 解析；
    by-name 枚举优雅降级；GPT 类型码/名称详情=root 门控走 `sgdisk --print`
    （设备自带 sgdisk 权威读，探测报告 §5.1 实证）。
  - **连接探针**：GitHub 端点预设 + 自定义 https URL，GET 取响应码即 disconnect
    （测试非下载器），超时 5s。
- **权限**：Manifest **唯一权限 INTERNET**（连接测试刚需；root 探针走运行时 su
  授权框，无 manifest 权限声明；分区探针零权限）。

## Root 执行通道安全架构（RootExec）

`engine/RootExec.kt` = 全工程**唯一**进程执行点（gen 断言守卫）：

1. 命令白名单 sealed `RootCommand`：仅 `SuId`（`su -c id`）与 `SgdiskPrint`
   （`sgdisk --print /dev/block/sda`）——白名单外命令编译期不可达；
2. 调用点仅两处（RootProbePanel / GptProbePanel），均在按钮 onClick 内；
3. 只读：白名单命令均为读探针，无写/刷/重启/挂载语义；
4. 超时 10s + `destroyForcibly` + 输出全量排空；无 su/拒绝=降级结果上屏，不抛异常。

## 构建

- **一切构建走 GitHub Actions**（仓库纪律：禁止本地/VM 构建产出）。CI=
  `.github/workflows/android-build.yml`（ubuntu-24.04 钉版；JDK 17；
  cmdline-tools 走 dl.google.com 官方渠道；Gradle 9.5.0 由入库 wrapper 自举
  （properties 钉 services.gradle.org 官方渠道）；单测+assembleDebug；
  artifact `caihong-app-shell-debug` 14d）。
- 本地仅允许 Android Studio 同步/编译用于 UI 开发验证（不产出发布物）。
- 版本口径：versionName **0.1** / versionCode 1；工具链=AGP 9.3.3（内建 Kotlin
  机制保留，kotlin-android 插件已移除；编译器经根 buildscript classpath pin
  KGP 2.4.10 override 内建下限 2.2.10——对齐 coui 2.3.0 aar 的 Kotlin 2.4.10
  编译基线，CI run 52054257105 实证内建 2.2.10 读 coui/stdb 2.4.10 metadata
  hard fail）/ Gradle 9.5.0（wrapper 入库钉）/ compose 编译器插件 2.4.10 /
  Compose 全线 1.11.1（androidx 系；coui 传递的 JB 基础线 foundation/runtime/ui
  经 configurations.all 组级 exclude 精确递归排除——同包名同类 duplicate D8
  必挂；material3-window-size-class 1.4.0 内核宿主显式钉单份补位，JB 1.9.0
  包装件随基础线排除；navigationevent/materialKolor 功能传递保留）/
  material3 1.4.0（源码 import androidx.compose.material3，coui 文档「宿主自备
  Material3」；选 1.4.0=其 compose 依赖线 1.8/1.9 低于工程钉 1.11.1，仲裁向上
  无漂移，1.5.0 会拉 1.12.0 不取）/ activity-compose 1.13.1 / coui 2.3.0
  （`-android` 坐标）；minSdk 29 / compileSdk 37（platform 包 ID 形态
  android-37.0，API 37 起 Google 不发裸 major ID）/ targetSdk 35（target 36
  排期=拍板项④另行）。
- 已知边界（2026-12-27 CI 六轮实证闭环）：coui 2.3.0 AAR metadata
  minCompileSdk=37（全版本线 1.0.0→2.3.0 实证）→ 工具链升代 AGP 9.3.3 /
  compileSdk 37 / Compose 1.11.1（coui POM 传递 foundation 1.11.1 同线）；
  KGP/compose 插件 2.4.10 经 buildscript classpath pin（AGP 9 官方 override
  路径）；**JB↔androidx 跨系运行时替换**（coui 编译基线 JB foundation 1.11.1 vs
  运行时 androidx foundation 1.11.1，同版本号同包名同 API）=CI 编译期背书+
   真机窗口运行时验证点（0.1 为壳+探针，UI 运行时验证随真机窗口）；coui
   experimental→pin+回归 fixture。第七至十一轮（run 52057167630→
   52062424876）CI 闭环：⑦口径 2 全组 exclude 误剪 window-size 内核
   1.4.0 致连锁误报→POM 全链实证收敛口径 2′（组级精确排除+window-size
   内核显式钉+material3 1.4.0 签名线对齐 coui 编译基线）⑧依赖面全通后剩
   staging 源码对 coui 2.3.0 API 形态假设错误七类（SnackbarHostState 双
   类型分裂/PreferenceCategory 错包 import×4/漏 import×2/NavigationBar
   items 形态/Checkbox checked 形态/TextButton 尾随 lambda/extended 图标
   扩展属性 receiver）——用户裁定 A 由执行对话直接修仓库源码（9 文件；
   coui 官方源签名/example demo/aar 类清单/编译器候选声明全链背书；
   staging 与 gen 脚本不动，返工结论另回分对话）⑨ShellApp/HomeScreen
   重写时误删 extended 图标 import（COUIIcons.X 扩展属性形态依赖
   import）恢复⑩@Composable context 违规三类全修（stringResource 入
   onClick/launch lambda×7 处模板预提+闭包捕获；remember 包
   COUIScrollBehavior/rememberTopAppBarState 双 @Composable 工厂改参数位
   内联构造；remember 包 @Composable segColor 改直接 map）⑪第十一轮全绿：
   单测 5/5+assembleDebug+artifact caihong-app-shell-debug 上传。

## 目录

```
flash-app/
├── app/src/main/AndroidManifest.xml        # 唯一权限 INTERNET；无方向锁
├── app/src/main/res/values[-zh]/strings.xml
├── app/src/main/kotlin/com/caihong/flashshell/
│   ├── MainActivity.kt
│   ├── ui/ShellApp.kt                      # 平板壳（Rail≥600dp/Bar 回落）
│   ├── ui/home/HomeScreen.kt               # 仪表盘+设备卡 live Build.* + 型号口径双行
│   ├── ui/partition/PartitionScreen.kt     # live /proc/partitions + fixture 回落
│   ├── ui/partition/PartitionLineView.kt   # 自绘线图 Canvas
│   ├── ui/flash/FlashWizardScreen.kt       # 4 步 mock + 15s 确认双闸
│   ├── ui/manage/ManageScreen.kt           # 状态/探针/操作三 Tab
│   ├── ui/manage/RootProbePanel.kt         # root 环境+授权测试（LoadingButton）
│   ├── ui/manage/GptProbePanel.kt          # sgdisk --print 解析（root 门控）
│   ├── ui/manage/MirrorProbePanel.kt       # GitHub 端点+自定义 https 连接测试
│   ├── ui/settings/SettingsScreen.kt       # SidePaneLayout+preference 三件套
│   ├── data/PartitionFixture.kt            # 17 分区 fixture（脱敏）
│   ├── data/PartitionMath.kt               # 预算/对齐/GB 纯函数
│   ├── data/LivePartitionSource.kt         # /proc/partitions+by-name+sgdisk 解析
│   └── engine/
│       ├── DeviceEngine.kt                 # 刷写事件流接口+Noop（v1.1+ 演进点）
│       ├── RootExec.kt                     # 唯一进程执行点（白名单只读）
│       ├── ProbeState.kt                   # 探针共享状态（rootOk/GPT 读回）
│       └── MirrorProbe.kt                  # https 连接测试（HttpURLConnection）
└── app/src/test/kotlin/.../PartitionMathTest.kt
```

## 测试

`./gradlew testDebugUnitTest`——PartitionMath 纯函数 5 用例；CI 同跑。

## 许可

- 本工程：BSD-2-Clause-Patent（同仓 LICENSE）。
- 第三方：coui Apache-2.0（NOTICE 列）；Compose/AndroidX/Kotlin Apache-2.0。
- 0.1 不捆绑任何引擎；v1.1+ 引擎捆绑（wimlib GPLv3+ 等）传达义务随该批裁定。
