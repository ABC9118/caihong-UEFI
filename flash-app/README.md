# caihong-flash-app 0.2（v0.2 批 A 基线 + 批 BC：五屏框架 + Glasmio 原生壳）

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

## v0.2 批 BC 闭环记录（2026-12-27~28，CI 轮 44–53；提交链 badc795→696e6f2→fc7d5e9→a4dd460→0a7da10→8c9802d→5d4b718→5c26ba5→69517c5→70e1252→4484820；用户合批裁定 BC/CD）

- **分区页主体（轮 44–48）**：三区域（PinnedListPage 折叠大标题；概览卡 donut/读数/GPT 口径/诊断 footer；四组 GlasmioGroupedList 行；详情 push key=Partition#<号>，壳 header leading 自绘返回向量——GlasmioListRow 0.1.7 onClick 真机黑盒规避）；数据层 PartitionGroups（分组/详情 key/几何线段纯函数+6 测试）/PartitionReadings（live 三级回落+索引对齐+诊断组装）；修复链=Int 常量 toLong×3/测试 emptyList 显式类型化/**partition_diag 串加通道位**（轮 46 真机 FATAL IllegalFormatConversionException at PartitionDiagnosticFooter:308——footer 在 LazyColumn 末尾滑过半程才组合=占位期隐藏崩）。真机实证：分区页列表+footer 通道/proc/sysfs/by-name 格式正确+「GPT 口径：root sgdisk --print」=sgdebug root 通道成功。
- **框架批（轮 49–51）**：五屏框架一次搭好（用户裁定）——顶/底 tab bar+侧栏汉堡贯通；分区页宽屏 split view（≥1000×700dp 左 38% 列表/右 62% 概览+详情）；刷写向导七步事务流骨架（Intro 15s 倒计时+NTFS 确认门控/Target 预算门 PartitionMath.budget/Source/Manifest/Download GlasmioProgressView Bar/Execute 锁定不可回退/Verify 完成态+危险确认对话框；FlashWizardSteps 门控纯函数+6 测试）；管理模式（自绘分段——上游 GlasmioSegmentedControl 0.1.7 指示块溢出父容器 bug 实机坐实；探针行 RootProbe.verify/SgdiskPrint 读回/MirrorProbe.test）；设置页（GlasmioPreferenceEntry+Switch 行组）。
- **形态批（轮 52–53）**：用户 7 项观感裁定落地——侧栏玻璃化重写（标题头+GlasmioSidebarToggleIcon 收起+连续圆角行）、tab bar 汉堡槽+边缘高光、split 双 LazyColumn 独立滚动、概览二选一=donut（PartitionLineView 删）、折叠断点 32dp、根 tab 壳去双标题、NTFS 行玻璃 Switch 化。
- **fixup8（4484820）**：轮 53 真机 FATAL「Vertically scrollable component was measured with an infinity maximum height」——split 双 LazyColumn 在 PinnedListPage LazyListScope item 内 Row fillMaxSize 无界高崩；修复=宽屏 split 独立 Column 布局出 PinnedListPage 作用域（自绘 PartitionPageHeader+Row weight(1f) 有限高+双 LazyColumn fillMaxHeight）；ShellApp 传 sidebarTransition=SplitView（关 Automatic morph 侧栏↔顶栏互斥——横屏侧栏常显+顶 bar 共存）。
- **上游化批（用户裁定「凡能用 glasmio 控件的就用 glasmio 控件，双栏没有才自己做」）**：顶/底导航=GlasmioNavigationBar 原生（GlasmioTabItem+SfSymbol 五目的地 House/Layers/Download/Ellipsis/Gearshape；onExpand=内置汉堡槽接 toggleSidebar）；侧栏=GlasmioSidebarToolbar+GlasmioSidebarRow symbol 重载上游组装；Screen enum sfSymbol 化；自绘 GlassTabBar 退役 git rm；stripped glasmio-icons 本地件退役 git rm（中央原版完整件恢复——SfIcon 链原生工作，默认 MaterialGlasmioIconResolver 仍 material 向量兜底）；**保留自绘的正当例外**（上游 broken/无双栏）：GlassListRow（GlasmioListRow onClick 真机无响应黑盒）、自绘分段（GlasmioSegmentedControl 指示块溢出）、split view（上游无双栏）、GlasmioHeaderAction content lambda 自控返回向量。上游 API 实证法=解压 classes.jar per-class bytes grep（zip 压缩 bytes grep 假阴性教训）；GlasmioNavigationBar/TabItem/SidebarRow symbol 重载/SidebarToolbar/IconButton/SfSymbol enum 全签名逐项核实。
- **真机实证（OPD2513 横屏 3000x2120）**：顶胶囊五 tab+汉堡 clickable [609,113][735,239] 就位、玻璃观感媒体认可、split 双栏渲染、侧栏五行向量图标全渲染+tap 分区表行选中转移=nav3 tab 闭环、分区页三区域+footer 格式正确+root sgdisk 通道成功、零 FATAL（轮 42（C-1）/46/48/51/53 各节点）。CI 闭合=轮 54–57 三轮编译外科修复链（fixup9 ShellApp fillMaxWidth×2 import 漏+PartitionScreen weight import 误补；fixup10 weight scope=PartitionSplitPane modifier 参数上移+调用处 ColumnScope 传 Modifier.weight(1f)；fixup11 尾随 lambda 参数序 onSelect 放最后）；末端 **run 52213152104 SUCCESS @bd7f210**（轮 57：35 单测+assembleDebug+assembleRelease+size 审计+artifact `caihong-app-shell-debug`）。
- **fixup12（用户第二轮装机反馈批，eb93817，run 62 SUCCESS）**：①侧栏/顶栏互斥——撤 fixup8 SplitView（源码坐实 SplitView 态 progress 被 snapTo(0f) 恒 0、侧栏全宽覆盖内容=遮挡根因；Automatic usesTabMorph=原生互斥+scrim+BackHandler+contentInset），initiallyExpanded true→false（启动顶栏常态）；②「侧栏收回后弹不出来」根因=顶栏误用 GlasmioNavigationBar（onExpand=bar compact 展开语义，compactProgress 恒 0 时 dormant，无侧栏触发源）——顶栏换 GlasmioTabBar（sample 同款，onSidebarToggle=toggleSidebar 首位汉堡槽；尾随 search 项=上游结构强制，CD 批 header search 接面）；③标题=首页/分区表/部署/管理/设置（zh 四键+en Deploy；截断随短标签解决——自然宽度+Ellipsis）；④ManageScreen 分段换上游 GlasmioSegmentedControl（同签名+fillMaxWidth 约束，自绘退役）；⑤ShellIconResolver 补上游映射缺口（sidebar.*→Menu/download→Download，否则落 Widgets 四格块）。
- **fixup13（体积专项，cc0c2dc，run 63 SUCCESS）**：packaging.resources.excludes 对 AAR assets 无效（AGP 口径=Java resources only，APK 中央目录实证 73 个 sfc 全在包内）→撤；stripped glasmio-icons 件自 git 历史 6d3bfcb^ 恢复（0.24MB vs 中央 71.4MB，类全保留）；workflow 双 artifact（debug 诊断+release 交付——debug dex~73MB 未 minify 不可达 30-40MB 裁定）；**体积结果=release APK 4.3MB（目标 30-40MB 超额达成）**，debug 21MB；交付口径=release 件（持久 debug keystore 签名，覆盖安装不重授权）。
- **欠账（随批 CD）**：分区详情 split 态选择同步、header search（GlasmioTabBar 尾随 search 项已就位接面）、swipe actions、骨架屏、向导事务流深化（下载/校验/写入真引擎接面）、管理模式探针结果上屏细化、设置页偏好接线。

## 定位与风险面分类（v0.2 批 A/B/BC 口径）

- **UI 壳**：Glasmio 0.1.7 自适应导航（零写操作面同 v1 裁定）。玻璃=Glasmio 自研 shader 管线（glasmio-glass 原生 `.so`；API 31/32 降级玻璃，AGSL 折射需 API 33+；本机 API 36 全特效）。
- **只读探针**：root（冷启动闸+管理手动探针）/ 分区表 live（proc→sysfs→fixture 三级回落+诊断上屏）/ GPT 详情（root 门控 sgdisk）/ 镜像连接——引擎与数据层零动（批 1 存活，含 `SDA_NAME_RE` live 根因修复）。
- **写操作面**：仍零（向导 Noop mock 随批 D 事务模型落地；GPT 写入+自动备份+安全点中断=批 D）。
- **权限**：Manifest 唯一权限 INTERNET 不变；root 探针走运行时 su 授权框（无 manifest 权限声明）。

## 构建

- **一切构建走 GitHub Actions**（仓库纪律：禁止本地/VM 构建产出）。CI=`.github/workflows/android-build.yml`（ubuntu-24.04；**JDK 21**；单测+assembleDebug；artifact `caihong-app-shell-debug` 14d）。
- 工具链口径（批 A 升代对齐 Glasmio 0.1.7 编译基线）：AGP 9.4.1 / KGP 2.4.21 / Gradle wrapper 9.6.0 / compileSdk 37.1（`release(37){minorApiLevel=1}` DSL）/ minSdk **31**（D1）/ targetSdk 35 / compose 随 **compose-bom 2026.09.00** 仲裁（1.11.1 钉解除；其 `.module` endorseStrictVersions）/ foundation 1.12.1 / material3 1.4.0（宿主文本件基线保留）。
- 依赖：`io.github.neoruaa.glasmio:glasmio-scaffold:0.1.7` + `glasmio-preference:0.1.7`（suffix-less 中央坐标；ui/core/glass 传递）+ 本地 repo stripped glasmio-ui（D4 tapback 美术品剥离）+ **glasmio-icons:0.1.7 中央原版完整件**（批 BC 上游化——stripped 本地件退役；SfSymbol 原生面；体积口径放宽见下）。传递面监控：miuix-navigation3-ui 0.9.3 + miuix-ui 0.9.3（scaffold 传递，R3）、sh.calvin.reorderable 3.1.0（ui runtime）、navigation3-runtime 1.2.0、navigationevent-compose 1.1.2。
- **体积口径（用户 2026-12-27 裁定「先不强求 30MB」）**：release=R8 minify+shrinkResources+arm64-v8a 单 ABI；批 A 实测 3MB（占位期）；**批 BC 上游化恢复 glasmio-icons 中央完整件后 release 体积增大**（sfc 几何 assets 70MB 级随 AAR 打包——R8/shrinkResources 不剪 assets），精确口径以 CI assembleRelease 步 du 审计为准（workflow size audit 步为信息性无 fail-fast 阈值）。
- 版本口径：versionName **0.2** / versionCode 2。

## 目录

```
flash-app/
├── repo/io/github/neoruaa/glasmio/glasmio-ui/0.1.7/   # D4 stripped 件（tapback×6 已剔；pom/module 逐字复制中央）
├── app/src/main/AndroidManifest.xml        # 唯一权限 INTERNET；coui overrideLibrary 已撤
├── app/src/main/res/values[-zh]/strings.xml
├── app/src/main/kotlin/com/caihong/flashshell/
│   ├── MainActivity.kt
│   ├── ui/ShellApp.kt                      # 壳：nav3 场景模型（每 tab 独立栈+String 键持久化）+上游 GlasmioNavigationBar 顶/底两落位+SplitView 侧栏共存
│   ├── ui/shell/RootGate.kt                # root 冷启动闸（探针逻辑逐字保留；Glasmio UI）
│   ├── ui/shell/ShellSidebar.kt            # 侧栏=GlasmioSidebarToolbar+GlasmioSidebarRow(symbol) 上游组装
│   ├── ui/shell/GlassRows.kt               # 自绘行基建（GlassListRow onClick 黑盒规避/GlassReadoutRow/GlassTypeSwatch）
│   ├── ui/shell/PlaceholderScreen.kt       # 批 A 占位页体（PageBody+60 行滑动回归载体）
│   ├── ui/home/HomeScreen.kt               # 批 B：双栏+donut 交互化+读数单源
│   ├── ui/partition/PartitionScreen.kt     # 批 BC：三区域+详情 push+宽屏 split 双 LazyColumn 独立滚动+donut 概览
│   ├── ui/flash/FlashWizardScreen.kt       # 批 BC 框架：七步事务流骨架（Intro/Target/Source/Manifest/Download/Execute/Verify+门控纯函数）
│   ├── ui/manage/ManageScreen.kt           # 批 BC 框架：自绘分段（上游指示块溢出规避）+探针行（root/sgdisk/mirror）
│   ├── ui/settings/SettingsScreen.kt       # 批 BC 框架：GlasmioPreferenceEntry+Switch 行组
│   ├── ui/designsystem/MotionKit.kt        # 动效基座（StaggerItem 入场级联，纯 androidx animation，保留）
│   ├── data/PartitionFixture.kt            # 17 分区 fixture（脱敏）
│   ├── data/PartitionGroups.kt             # 分组/详情 key/几何线段纯函数（批 BC）
│   ├── data/PartitionReadings.kt           # live 读数组装（三级回落+索引对齐+诊断，批 BC）
│   ├── data/PartitionMath.kt               # 预算/对齐/GB 纯函数
│   ├── data/LivePartitionSource.kt         # proc→sysfs→fixture 三级+SDA_NAME_RE 形态守卫+诊断
│   ├── data/BuildPropSource.kt             # build.prop 只读通道（display.id/oem 属性）
│   └── engine/                             # RootExec/RootProbe/ProbeState/MirrorProbe/DeviceEngine（零动）
└── app/src/test/kotlin/.../                # 35 用例（PartitionMath 5/BuildProp 3/LivePartition 4/HomeMath 8/PartitionGroups 6/FlashWizardSteps 6/RootCommand 3）
```

批 1 删除面（glasmio 迁移）：ui/designsystem/{EffectLayer,BlurProviders}.kt（Glasmio 原生玻璃替代）、ui/shell/ShellTopBar.kt（GlasmioNavigationScaffold header 替代，批 B 接）、ui/manage/{RootProbe,GptProbe,MirrorProbe}Panel.kt（批 E 按 Glasmio 重做，探针逻辑 engine 层存活）。
批 BC 增删面：ui/partition/PartitionLineView.kt 正式删除（用户裁定概览二选一=donut，split view 不画线段）、ui/shell/GlassTabBar.kt 删除（上游 GlasmioNavigationBar 原生替代）、repo/.../glasmio-icons/ stripped 本地件删除（中央原版完整件恢复，SfSymbol 原生面工作）；新增 ui/shell/{ShellSidebar,GlassRows}.kt、ui/partition/{PartitionGroups,PartitionReadings}.kt（PartitionScreen 重写为三区域+split）。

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
- **D4 披露**：glasmio-ui 原件含 Apple 条款 tapback 美术品 webp×6——本工程消费本地 stripped 件（已剔除，组件未引用）。glasmio-icons 批 BC 起消费**中央原版完整件**（SF Symbols 几何 sfc assets 随包——用户裁定体积放宽；默认 MaterialGlasmioIconResolver 仍以 material-icons-extended 向量兜底渲染符号名，不执行 Apple 字体/美术品管线）。
- 0.2 不捆绑引擎；v1.1+ wimlib GPLv3+ 传达义务随引擎批裁定。
