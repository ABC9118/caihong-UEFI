# caihong-flash-app 0.2（v0.2 批 A：Glasmio 迁移基线 + 自适应空壳 + D4 剥离）

> 安卓端 Windows 刷写 App 的 **v0.2 方向修正批 A**（用户 2026-12-27 裁定：批 1 coui 壳真机翻车——滑动失效/错位/控件显示错误——后弃 coui 全家桶、弃 skill 指导，改拆 Glasmio 0.1.7 示例 APP 的平板布局）：
> 工具链升代对齐 Glasmio 编译基线 + coui 全撤 + Glasmio 自适应导航空壳（五目的地占位）+ D4 Apple 美术品剥离。**五屏内容迁移=批 B–E**；批 1 历史口径见 PROJECT-STATE #147 与蓝图 §0（日志忠实，不改写）。

## v0.2 批 A 闭环记录（2026-12-27，CI 轮 15–19）

- **交付**：本地提交链 `122318b`（构建基线升代）→ `86f761c`（Glasmio 壳+五屏占位+coui UI 层删除）→ `2d003b2`（轮 16 修）→ `26353b7`（轮 17 修）→ `13f8fee`（D4 剥离）→ `e4d4150`（轮 19 修）；
  CI 轮 17 **run 52088503255 SUCCESS** @26353b7 + 轮 19 **run 52089326702 SUCCESS** @e4d41509（12 单测 + assembleDebug + artifact `caihong-app-shell-debug` 上传）。
- **轮 15 fail**（run 52087657300）：`LocalGlassColors` import 路径错——符号在 glasmio-**core** 的 GlassTokens.kt（compositionLocalOf），非 glass 包根；Glasmio sample 用 `core.*` wildcard import 掩盖了该路径差异。
- **轮 16 fail**（run 52088024896）：①ShellApp 漏 `fillMaxWidth` import；②`GlasmioActivityIndicator` unresolved——**0.1.7 ui AAR（499 类）无 ActivityIndicator 类**（源码 main 领先发布面）且 `GlasmioProgressView` 仅 determinate。处置=GateChecking 过渡用 material3 CircularProgressIndicator（蓝图风险 R10；上游发布原生指示器后切换）。
- **轮 18 fail**（run 52089153633）：D4 本地 repo 声明在 settings 脚本编译期失败——`rootProject.file()` 在 settings.gradle.kts 不可用（settings 委托无 rootProject 绑定）→ `rootDir.resolve("repo")`。
- **热修轮（用户装机报「闪退打不开」+体积过大，CI 轮 20–23）**：
  - **闪退根因**=上游 Glasmio 0.1.7 打包缺陷：scaffold 7 类+ui 21 类字节码引用 `SfIcon`/`GlasmioIconResolver`（icons 模块类），但两 `.module` 漏列 glasmio-icons 且 AAR 未重定位该类 → 消费者首帧 `NoClassDefFoundError`（壳首帧 AdaptiveNavigationScaffold→GlassBottomBar/Sidebar→SfIcon 命中）。
  - **修复**=D2-B 修正落地：`flash-app/repo/` 增 stripped glasmio-icons 0.1.7（23 类 0.24MB；SF Symbols 几何 sfc ~70MB+Apple png 全剔；pom/module 逐字复制中央；默认 `MaterialGlasmioIconResolver` 以 material-icons-extended 向量兜底渲染符号名——正合 D2-B「不运 SF Symbols 几何」裁定；批 B 换我方自有向量 resolver）。
  - **体积**：debug artifact 早期件 91.56MB → **19.93MB**（轮 23，ABI 过滤 arm64 主力贡献）；**release 件 3MB**（R8 全树剪枝+shrinkResources+arm64，首轮 50 tasks 全绿）——30MB 裁定双口径超额达成；占位期口径，批 B-E 内容迁移后复验。
  - 轮 21=无签名 release 不产出 APK（AGP 9）→release 复用 debug 签名；轮 22=审计步 ls 路径翻倍假红（job working-directory=flash-app）→find+fail-fast；**轮 23 run 52095627914 SUCCESS @2408014，artifact 17970542875（19.93MB，含闪退修复）**。
  - 提交：`8a2fdc2`（stripped icons+R8+abiFilters+审计步）→`953c23d`（release 签名）→`2408014`（审计步路径）。
- **D4 剥离落地**（vendored repackage）：`flash-app/repo/` 本地 maven 托管 stripped glasmio-ui 0.1.7——删 `res/drawable-nodpi-v4/glasmio_tapback_*.webp`×6（Apple 条款美术品，组件未引用；aar 4.46MB→2.26MB）；pom/module 逐字复制 Maven Central 原件（传递面不变，仅 aar 二进制少 6 个未引用资源）；settings 本地 repo 首位声明（同坐标本地优先）。glasmio-icons AAR 整体不消费（D2-B 自有向量路线），其 listening png×4+adaptive_audio 暴露面随不消费消除。

## v0.2 批 B 闭环记录（2026-12-27 深夜，CI 轮 27–38；run 52110145644 SUCCESS @6f7338a；23 测试+双构建+artifact）

- **交付**：首页迁移（Glasmio 页范式）——折叠大标题（设备型号口径，字号随滚动收缩）+root 徽标+刷新 header 动作；≥720dp 双栏/窄窗堆叠：左 Android 设备卡（型号/系统版本/Android/data 可用/root 状态），右 Windows 卷卡（自绘 donut：点按段高亮+中心详情切换+四组图例+等宽数字+iOS 系统色板；GPT 口径读数行）；诊断 footer（通道/proc/sysfs/by-name/尺寸 live 对齐 fixture 几何如实标注）；读数单源 HomeReadings 组装函数（批 C/D/E 同口径消费）；HomeMath 纯函数+JVM 测试（总量 23 用例）；GlasmioCard 载体+StaggerItem 入场。
- **真机修复链（轮 27–38）**：①上游 stripped icons .module 把 material-icons-extended 声明 runtime-only→显式依赖；②Image/Icon 路线=foundation.Image+rememberVectorPainter（miuix 传递带入 material 主件致 material.Icon 解析坑；Icons.Default.Build 非 Construct）；③DonutView 重写（类型/语法错）；④ESP/Windows fixture 索引 15/17（原 14/16 取错=userdata/msr）；⑤**build.prop 文件通道 SELinux 拒（run-as 实证 Permission denied——批 1 世界可读假设推翻）→BuildPropSource 改 SystemProperties 反射口径**；⑥**ro.vendor.product.oem app 属性区不可见（run-as getprop 空 vs shell OPD2404）→RootCommand.GetpropOem root 通道补读**（白名单形态守卫 RootCommandTest）；⑦标题 null 兜底分流；⑧顶部 statusBarsPadding 留白（用户报任务栏遮挡）；⑨**持久 debug keystore 入库**（CI 临时 keystore 跨 run 签名不稳=重装重授权循环根因；signingConfigs getByName('debug') 覆盖）。
- **真机实证（OPD2513/SDK 37/SukiSU，用户授权）**：大标题 OPD2404、副标题 OPD2513_17.0.2.300(CN01)·Android 17、型号 OPD2404、系统版本 live、ESP 1.0 GiB、Windows 149.7 GiB、donut 中心 99%、ROOT 徽标、顶部留白、玻璃卡、零 FATAL。
- 提交链：1151643→9342f11→18e0549→1ce2e61→9526331→5ce6760→ed96f70→a0d39a8→5bfedc5→dfa217e→6341095→6f7338a。

## v0.2 批 C-1 闭环记录（2026-12-27，CI 轮 39–42；run 52115346544/52116596013 SUCCESS @aea6e46/05921d1；nav3 壳集成）

- **交付**：ShellApp 从 when-route 切换升级为 navigation3 场景模型（sample 范式裁剪）——每根 tab 独立 SnapshotStateList 栈+entry key 持久化（rememberSaveable listSaver，String 键）；rememberDecoratedNavEntries+rememberSaveableStateHolderNavEntryDecorator+GlasmioDecoratedNavDisplay；GlasmioNavHeaderMotion 驱动 GlasmioNavigationScaffold header（GlasmioHeaderSpec 标题；scrollState 联动随批 CD）；operationFor Push/Pop/Tab 三分（key 根归属 substringBefore('#')，detail key=route#UUID 形态）；根 tab fade/detail iOS slide（glasmio scaffold.navigation iosTransitionSpec 套件）/swipe back/predictive pop；ShellSidebar 独立文件（selectTab by String route）；占位五屏零改动。
- **关键实证（iOS 过渡套件包位）**：iosTransitionSpec/iosPopTransitionSpec/iosPredictivePopTransitionSpec=glasmio-scaffold 自实现（IosNavigationMotion.kt，包 io.github.neoruaa.glasmio.scaffold.navigation）；miuix-navigation3-ui-android:0.9.3 AAR（64 类）仅含 androidx.navigation3.ui.NavDisplay/scene 基类；官方 androidx.navigation3:navigation3-ui:1.2.0 亦不含 iOS 套件（多余声明已撤，避与 miuix 件同包双份类）。
- **真机实证（OPD2513 横屏 3000x2120 TopTabs）**：侧栏常显（initiallyExpanded=true 裁定——平板工作台主形态；五目的地 material 向量行全渲染=批 B1 图标路线存续）；tap 分区表行→选中高亮转移+占位页渲染=nav3 tab 切换闭环；顶栏 live 型号 OPD2404+ROOT 徽标；零 FATAL；install -r 覆盖安装 Success=持久 debug keystore 成效（SukiSU 重授权循环消除）。
- 提交链：1063659（nav3 接壳）→0541dc3（NavEntry 工厂+String 键 savers）→aea6e46（iOS 套件 import 换包+撤 navigation3-ui）→05921d1（initiallyExpanded=true 侧栏常显）。
- **合批裁定（用户 2026-12-27）**：批 B/C 合批（BC=首页已交付+分区页主体一批记录一验）、批 C/D 合批（CD=分区页深度面+刷写向导一批）；分区页屏只做一次，深度面（split view/header search/swipe actions/骨架）随向导批推进。

## 定位与风险面分类（v0.2 批 A/B/C 口径）

- **UI 壳**：Glasmio 0.1.7 自适应导航（零写操作面同 v1 裁定）。玻璃=Glasmio 自研 shader 管线（glasmio-glass 原生 `.so`；API 31/32 降级玻璃，AGSL 折射需 API 33+；本机 API 36 全特效）。
- **只读探针**：root（冷启动闸+管理手动探针）/ 分区表 live（proc→sysfs→fixture 三级回落+诊断上屏）/ GPT 详情（root 门控 sgdisk）/ 镜像连接——引擎与数据层零动（批 1 存活，含 `SDA_NAME_RE` live 根因修复）。
- **写操作面**：仍零（向导 Noop mock 随批 D 事务模型落地；GPT 写入+自动备份+安全点中断=批 D）。
- **权限**：Manifest 唯一权限 INTERNET 不变；root 探针走运行时 su 授权框（无 manifest 权限声明）。

## 构建

- **一切构建走 GitHub Actions**（仓库纪律：禁止本地/VM 构建产出）。CI=`.github/workflows/android-build.yml`（ubuntu-24.04；**JDK 21**；单测+assembleDebug；artifact `caihong-app-shell-debug` 14d）。
- 工具链口径（批 A 升代对齐 Glasmio 0.1.7 编译基线）：AGP 9.4.1 / KGP 2.4.21 / Gradle wrapper 9.6.0 / compileSdk 37.1（`release(37){minorApiLevel=1}` DSL）/ minSdk **31**（D1）/ targetSdk 35 / compose 随 **compose-bom 2026.09.00** 仲裁（1.11.1 钉解除；其 `.module` endorseStrictVersions）/ foundation 1.12.1 / material3 1.4.0（宿主文本件基线保留）。
- 依赖：`io.github.neoruaa.glasmio:glasmio-scaffold:0.1.7` + `glasmio-preference:0.1.7`（suffix-less 中央坐标；ui/core/glass 传递）+ 本地 repo stripped glasmio-ui（D4）。传递面监控：miuix-navigation3-ui 0.9.3 + miuix-ui 0.9.3（scaffold 传递，R3）、sh.calvin.reorderable 3.1.0（ui runtime）、navigation3-runtime 1.2.0、navigationevent-compose 1.1.2。
- **体积口径（用户裁定 30MB）**：release=R8 minify+shrinkResources+arm64-v8a 单 ABI（**实测 3MB**）；debug 诊断件=未优化形态但同 ABI 过滤（**实测 artifact 19.93MB**）。占位期口径；批 B-E 内容迁移后复验（预算余量大）。
- 版本口径：versionName **0.2** / versionCode 2。

## 目录

```
flash-app/
├── repo/io/github/neoruaa/glasmio/glasmio-ui/0.1.7/   # D4 stripped 件（tapback×6 已剔；pom/module 逐字复制中央）
├── app/src/main/AndroidManifest.xml        # 唯一权限 INTERNET；coui overrideLibrary 已撤
├── app/src/main/res/values[-zh]/strings.xml
├── app/src/main/kotlin/com/caihong/flashshell/
│   ├── MainActivity.kt
│   ├── ui/ShellApp.kt                      # 壳：GlasmioTheme+AdaptiveNavigationScaffold 全自适应+RootGate 包裹
│   ├── ui/shell/RootGate.kt                # root 冷启动闸（探针逻辑逐字保留；Glasmio UI）
│   ├── ui/shell/PlaceholderScreen.kt       # 批 A 占位页体（PageBody+60 行滑动回归载体）
│   ├── ui/home/HomeScreen.kt               # 占位（批 B：双栏+donut 交互化+读数单源）
│   ├── ui/partition/PartitionScreen.kt     # 占位（批 C：三区域+header search+swipe actions+split view 自实现）
│   ├── ui/flash/FlashWizardScreen.kt       # 占位（批 D：七步事务流+GPT 方案编辑器）
│   ├── ui/manage/ManageScreen.kt           # 占位（批 E：分段过滤+分组操作+下载管理入口）
│   ├── ui/settings/SettingsScreen.kt       # 占位（批 E：glasmio-preference 直映+玻璃偏好两性）
│   ├── ui/designsystem/MotionKit.kt        # 动效基座（StaggerItem 入场级联，纯 androidx animation，保留）
│   ├── data/PartitionFixture.kt            # 17 分区 fixture（脱敏）
│   ├── data/PartitionMath.kt               # 预算/对齐/GB 纯函数
│   ├── data/LivePartitionSource.kt         # proc→sysfs→fixture 三级+SDA_NAME_RE 形态守卫+诊断
│   ├── data/BuildPropSource.kt             # build.prop 只读通道（display.id/oem 属性）
│   └── engine/                             # RootExec/RootProbe/ProbeState/MirrorProbe/DeviceEngine（零动）
└── app/src/test/kotlin/.../data/           # PartitionMath 5 + BuildProp 3 + LivePartition 4 = 12 用例
```

批 1 删除面（glasmio 迁移）：ui/designsystem/{EffectLayer,BlurProviders}.kt（Glasmio 原生玻璃替代）、ui/shell/ShellTopBar.kt（GlasmioNavigationScaffold header 替代，批 B 接）、ui/manage/{RootProbe,GptProbe,MirrorProbe}Panel.kt（批 E 按 Glasmio 重做，探针逻辑 engine 层存活）、ui/partition/PartitionLineView.kt（coui 色板引用，批 C 按 Glasmio 色板重建）。

## 测试

`./gradlew testDebugUnitTest`——12 用例（PartitionMath 5 / BuildPropSource 3 / LivePartitionSource 4 含分区名形态守卫）；CI 同跑（数据层零动，批 A 全绿）。

## 真机验证点（批 A 装机清单）

> **装机件=轮 23 artifact（run 52095627914，caihong-app-shell-debug，19.93MB，artifact ID 17970542875）——含闪退修复（stripped glasmio-icons）。早期 91MB 件为未 ABI 过滤口径，勿用。**

1. **首启不再闪退**（轮 23 件=NoClassDefFoundError 修复件）：冷启动 root 闸：su 授权框→进入壳；拒绝→引导页（玻璃卡+证据行+重试按钮），主界面不可达。
2. 自适应导航：宽屏 TopTabs+可折叠侧栏（280–400dp 弹簧，UIKit 口径）；窄屏 BottomBar；**短横屏（高<600dp）Horizontal bottom bar+状态栏隐藏**（平板横屏刷机场景原生支持）。
3. 侧栏五目的地切换；侧栏展开状态持久化+旋转存活；导航项列宽变化时保持挂载。
4. **占位页 60 行列表滑动+iOS 回弹 fling**（批 1 滑动故障对照面——回归 FIRST）。
5. 玻璃渲染观感：页背景 groupedBackground、侧栏/底栏玻璃材质、连续圆角（占位期侧栏文字行为过渡形态）。
6. 深色跟随系统；系统排版（D3）。
7. 依赖面：APK 体积与 miuix/reorderable 传递件存在性确认（R3 监控项）。

## 许可

- 本工程：BSD-2-Clause-Patent（同仓 LICENSE）。
- 第三方：**Glasmio 0.1.7 Apache-2.0**（NEORUAA；自研 shader 管线复刻 iOS 27 材质，不执行 Apple Metal 二进制）；coui 2.3.0 已全撤；Compose/AndroidX/Kotlin/navigation3/miuix/reorderable Apache-2.0。
- **D4 披露**：glasmio-ui 原件含 Apple 条款 tapback 美术品 webp×6——本工程消费本地 stripped 件（已剔除，组件未引用）；glasmio-icons（SF Symbols 几何+listening 美术品）整体不消费（D2-B 自有向量路线，批 B 图标落地）。
- 0.2 不捆绑引擎；v1.1+ wimlib GPLv3+ 传达义务随引擎批裁定。
