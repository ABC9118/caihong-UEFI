# caihong-flash-app 0.2（v0.2 返工批 1：设计基座 + 壳级重做 + root 入口闸）

> 安卓端 Windows 刷写 App 的 **v0.2 第一批**（用户 2026-12-27 裁定蓝图批 0+1 合并交付=第一个可装机增量）：
> 设计基座（效果层接缝/材质模糊提供者/动效基座）+ 壳级重做（coui 凝光模糊顶栏/三态导航/root 冷启动闸）
> + 五屏接线 + 读数口径修正 + live 读失败根因修复。**视觉重做（首页饼图双栏/分区页三区域/向导新流程）= 批 2–4**。

## v0.2 批 1 闭环记录（2026-12-27，CI 轮 1–3）

- **交付**：本地三提交链 `af0e44f`（基础件）→ `2583281`（壳+五屏+字符串）→ `72785ce`（轮 1 六编译错修）→ `ebfd149`（轮 2 live 根因修）；
  CI 轮 3 **run 52079734364 SUCCESS**（12 单测 + assembleDebug + artifact `caihong-app-shell-debug` 上传）。
- **轮 1 六编译错**（全修）：emptyList infix-to 推断（显式 `emptyList<ProcRow>()`）/ StaggerItem content 须
  `AnimatedVisibilityScope` receiver / 首页 tailBytes Int×Int→Long（`.toLong()`）/ 设置 pane 深层 lambda 调
  `@Composable groupTitles()`（hoist 到 Column 直接内容级）/ RootGate sealed-when else 分支读 `message`
  （改 Denied/Failed 穷尽分支）/ 误删 `manage_ntfs_done` 字符串（恢复）。
- **轮 2 两测试挂 = live 读失败真根因实证**（无需真机日志，代码+测试定案）：分区名 regex `^sd\d+$`
  对真实名 `sda1`（sd+盘字母+分区号）**零匹配** → `sdaPartitions()` 恒空 → ≥13 行阈值门静默吞掉 →
  一直 fixture 回落 = 用户报「分区表分页显示 live 读失败」。修=三通道共用 `SDA_NAME_RE = ^sd[a-z]\d+$`
  （proc/sysfs/by-name）+ 形态守卫测试 + 二级通道 `/sys/block/sda` 枚举 + 失败诊断计数上屏。
- **读数口径修正**（用户裁定）：型号=`ro.vendor.product.oem`（原厂值，BuildPropSource 世界可读通道，零权限零 root）；
  系统版本=`ro.build.display.id`（此前误读 Android 版本）；/data 可用=StatFs live（标签=安卓系统可用）；
  GPT 数字=sgdisk 通道（读回前 fixture 如实标注）。删 ABI/CPU/内存/by-name 节点/读取通道/Windows fixture 行/首页按钮 tiles。
- **安全面变更（用户裁定）**：冷启动自动 `su -c id` 入口闸（RootGate）——未授权=引导页+重试按钮，主界面不可达；
  KernelSU/Magisk 系统授权框始终是人闸（首次允许后记住）。RootExec 白名单/只读/超时纪律不变，调用点增 RootGate。

## 定位与风险面分类（v0.2 批 1 口径）

- **UI 壳 + 设计基座**：零写操作面（同 v1 裁定）。
- **只读探针**：root（冷启动闸 + 管理模式手动探针）/ 分区表 live（一级 /proc/partitions → 二级
  /sys/block/sda → fixture 回落 + 诊断上屏）/ GPT 详情（root 门控 sgdisk --print）/ 镜像连接（GitHub 端点预设）。
- **效果层**：coui 材质模糊（coui-blur 2.3.0，API 33+ AGSL；31–32 库内 RenderEffectCompat；29–30/无 shader
  设备=coui 原生不透明回落）；设置页可整体开关（液态玻璃库后续按 EffectLayer 接缝接入，不动五屏）。
- **权限**：Manifest 唯一权限 INTERNET 不变；root 探针走运行时 su 授权框（无 manifest 权限声明）。

## 构建

- **一切构建走 GitHub Actions**（仓库纪律：禁止本地/VM 构建产出）。CI=`.github/workflows/android-build.yml`
  （ubuntu-24.04；JDK 17；单测+assembleDebug；artifact `caihong-app-shell-debug` 14d）。
- 工具链口径同 0.1（AGP 9.3.3 内建 Kotlin 2.4.10 / Gradle 9.5.0 / compileSdk 37 / Compose 1.11.1 /
  material3 1.4.0 / coui 2.3.0 三坐标 + **coui-blur-android 2.3.0 新增**）。
- **coui-blur minSdk 33 > 工程 29 的处理**：manifest `tools:overrideLibrary="io.github.suqi8.coui.kmp.blur"`
  放行合并；运行时全部模糊路径经 `isRuntimeShaderSupported()` 门控（API<33 设备模糊路径类不触发=零崩溃面）；
  传递面 coui-shader 2.3.0（能力探测所在）随 coui-blur POM 自动带入。
- 版本口径：versionName **0.2** / versionCode 2。

## 目录

```
flash-app/
├── app/src/main/AndroidManifest.xml        # 唯一权限 INTERNET；coui-blur overrideLibrary
├── app/src/main/res/values[-zh]/strings.xml
├── app/src/main/kotlin/com/caihong/flashshell/
│   ├── MainActivity.kt
│   ├── ui/ShellApp.kt                      # 壳：效果层注入+页记录+三态导航+RootGate 包裹
│   ├── ui/shell/RootGate.kt                # root 冷启动闸（引导页+重试）
│   ├── ui/shell/ShellTopBar.kt             # coui 凝光模糊顶栏（TopAppBarGlow，glow 非空抑 divider）
│   ├── ui/designsystem/                    # v0.2 设计基座
│   │   ├── EffectLayer.kt                  # 效果层枚举+LocalEffectLayer/LocalPageBackdrop+pageRecorder
│   │   ├── BlurProviders.kt                # coui 材质模糊三提供者（view/popup/panel）+注入点
│   │   └── MotionKit.kt                    # 动效基座（StaggerItem 入场级联）
│   ├── ui/home/HomeScreen.kt               # 口径修正+状态卡迁入+级联入场（视觉重做=批 2）
│   ├── ui/partition/PartitionScreen.kt     # 二级通道回落链+诊断上屏（三区域重做=批 3）
│   ├── ui/partition/PartitionLineView.kt   # 自绘线图 Canvas（批 3 升级全表形态）
│   ├── ui/flash/FlashWizardScreen.kt       # 壳接线（新流程=批 4）
│   ├── ui/manage/ManageScreen.kt           # SegmentButton 双 tab+安卓/Windows 分组（GPT 备份引导/镜像延迟测试）
│   ├── ui/manage/RootProbePanel.kt         # root 环境+授权测试
│   ├── ui/manage/GptProbePanel.kt          # sgdisk --print 解析（root 门控）
│   ├── ui/manage/MirrorProbePanel.kt       # GitHub 端点+自定义 https 连接测试
│   ├── ui/settings/SettingsScreen.kt       # 白块修+导航形态/效果层双偏好
│   ├── data/PartitionFixture.kt            # 17 分区 fixture（脱敏）
│   ├── data/PartitionMath.kt               # 预算/对齐/GB 纯函数
│   ├── data/LivePartitionSource.kt         # proc→sysfs→fixture 三级+SDA_NAME_RE 形态守卫+诊断
│   ├── data/BuildPropSource.kt             # build.prop 只读通道（display.id/oem 属性）
│   └── engine/
│       ├── DeviceEngine.kt                 # 刷写事件流接口+Noop（v1.1+ 演进点）
│       ├── RootExec.kt                     # 唯一进程执行点（白名单只读；调用点含 RootGate）
│       ├── RootProbe.kt                    # root 探针组件（IO 调度，闸与探针页共用）
│       ├── ProbeState.kt                   # 探针共享状态
│       └── MirrorProbe.kt                  # https 连接测试
└── app/src/test/kotlin/.../data/           # PartitionMath 5 + BuildProp 3 + LivePartition 4 = 12 用例
```

## 测试

`./gradlew testDebugUnitTest`——12 用例（PartitionMath 5 / BuildPropSource 3 / LivePartitionSource 4
含分区名形态守卫）；CI 同跑。

## 真机验证点（批 1 用户装机清单）

1. 冷启动 root 闸：su 授权框→进入主界面；拒绝→引导页+重试（主界面不可达）。
2. 顶栏：coui 凝光模糊（API 36 本机应渲染）、无分界 divider、顶部信息不再裁切。
3. 导航三态：设置→界面→导航形态（侧栏/悬浮底栏/自动）；悬浮底栏=56dp 胶囊坐系统栏上 8dp+底部渐隐 scrim。
4. 管理模式：SegmentButton（探针/操作）、安卓操作/Windows 操作分组、无默认启动槽、状态卡在首页。
5. 设置：左白块消失；导航形态/效果层双偏好可切（效果层关=全不透明）。
6. 首页：型号=oem 属性原厂值、系统版本=display.id、/data=StatFs live、GPT 行 fixture 标注。
7. 分区表：live /proc/partitions 17 行（regex 根因修后）；失败时二级通道+诊断计数上屏。

## 许可

- 本工程：BSD-2-Clause-Patent（同仓 LICENSE）。
- 第三方：coui Apache-2.0（NOTICE 列）；Compose/AndroidX/Kotlin Apache-2.0。
- 0.2 不捆绑任何引擎；v1.1+ 引擎捆绑（wimlib GPLv3+ 等）传达义务随该批裁定。
