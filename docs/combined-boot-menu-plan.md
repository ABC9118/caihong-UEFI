# caihong 多系统启动菜单 —— 具体实施方案（待拍板）

> 2026-12-23 · 设备：OnePlus Pad Pro `caihong`（SM8650，OPD2404/OP5D77L1；getprop 读数 OPD2513/OP6547L1=移植系统属性非真值）
> 目标：**不接电脑也能在 Android ↔ Windows(UEFI) 之间选择**，并让后续 UEFI 迭代尽量不再需要刷分区。
> 参考：联想 Y900 `TB522FU-UEFI`（mojito，合体 BOOT）、小米平板 6S Pro `SharkyWoA/UEFI-sheng`（Sharky Boot Menu + 非活动槽刷 UEFI）、联想小新 TB710FU（UEFI 以 **文件** 形式放 ESP 迭代）、一加平板 2 Pro `erhai`（仍是 `fastboot boot`，需电脑）。

---

## 1. 本机事实（已实测，方案建立在这些之上）

| 事实 | 值 / 证据 |
|---|---|
| Bootloader | **`unlocked:yes`**（`docs/device-fastboot-getvar-20261220.txt`）；`variant: SMP UFS`，`logical/erase-block-size = 0x1000`（4Kn） |
| A/B 槽位 | 当前活动槽 = **`_b`**（`ro.boot.slot_suffix=_b`） |
| 关键分区 | `boot_a=sde13`、`boot_b=sde48`、`uefi_a=sde1`、`uefi_b=sde36`、`abl_a=sde10`、`abl_b=sde45`、`misc=sda3`、ESP=`sda15`、Windows=`sda17` |
| boot 分区可写性 | **已推翻旧结论**：`sde`（LUN4）块层 `ro=0`，2026-12-23 实测从 Android rooted `dd` 写 boot_b 的 0x23F1000 处 4 KiB → `drop_caches` 后读回一致；还原零后**整分区 sha256 与原厂完全相同**（e4890b8e…）。所以“只能 fastboot/EDL 写、dd 被静默丢弃”是错的，**免电脑改默认项成立**（尚未验证的只剩“断电重启后仍生效”这一点） |
| 原厂 boot 备份 | **已有**：`镜像/boot-dtb-20261220/boot_b.img`（工作区，仓外），201,326,592 B（整分区），`ANDROID!` v4，`kernel_size=35,899,904`，arm64 Image（`ARMd` 魔数） |
| 我们的 UEFI 镜像 | `Mu-caihong-diagnostic-*.img`：`ANDROID!` v4，`kernel=670,303`（= BootShim + FD），由 `uefi/scripts/build.sh` 的 `caihong.toml [boot_shim]+[boot_image]` 产出 → 现在靠 `fastboot boot` 加载 |
| ESP 现状 | 0.9 GB，**仅剩 10 MB**（`sources/boot.wim` 占 986 MB）；已含 `EFI\CAIHONG\SimpleInitMain.efi`（8.2 MB）、`simpleinit.uefi.cfg`、`bootmgfw.efi` |
| UEFI 内已有菜单 | `simpleinit.uefi.cfg`：`boot.title="选择系统"`、`default="windows"`、`timeout=15`，且**已预留 android 条目**（`mode=9`、`efi_file=\EFI\Android\ANDROID.EFI`、当前 `enabled=false`） |
| 按键读取能力 | 已验证：UEFI `CaiHongSpmiKeys` 与 Windows `caihongkeys.sys` 都通过 SPMI observer 只读拿到 PON(PPID 0x013, RT_STS 0x1310 bit7/bit6) 与 GPIO6(PPID 0x18D, 0x8D10 bit0)，**不需要任何时钟/中断**（正是 mojito 选择器的做法） |

**唯一真正的缺口**：进 UEFI 必须 `fastboot boot`（需要电脑）。一旦进了 UEFI，回 Android 反而是 trivial 的（重启即可，因为 Android 在原厂 boot_b 里）。

---

## 2. 四家路线对照

| 项目 | 引导入口做法 | 对 caihong 的可用性 |
|---|---|---|
| **联想 Y900 mojito** | **合体 BOOT**：`boot_a` 保留原厂 GKI 内核，只把第一条指令（code1）改成跳选择器；同一镜像尾部追加 请求页(4 KiB) + 选择器(64 KiB) + BootShim(560 B) + 产品 FD(3 MiB) + APP 载荷；请求页 magic `MOJREQ1\0`+target 决定默认；选择器在 ABL framebuffer 上画 3 秒菜单，直接读 SPMI 按键；AVB/footer 原样保留；写通道只能 EDL(LUN4) | **最贴合**：我们同样是 UFS boot LUN、同样有原厂 boot 备份、同样已有 BootShim+FD、同样已能只读 SPMI 按键 |
| **小米 sheng（SharkyWoA）** | 把 UEFI 镜像刷到 **非活动 boot 槽** 并 `set-active`；或 WinPE 内 “原地更新已有 UEFI 槽位 + 100% 回读校验”；开机进 **Sharky Boot Menu**（Windows / HyperOS） | 可行但更绕：我们 slot a 的 `vendor_boot_a/init_boot_a` 与 b 是否同步未知；“回 Android”依赖切槽/菜单 |
| **联想小新 TB710FU** | UEFI 固件以 **文件** 形式放在 ESP：`\EFI\WOA\mu-p1-win11.bin`（24 MB FV），作者迭代 = **直接覆盖该文件**，不重刷分区 | **最值得抄的“迭代方式”**：把易变的东西（ACPI 覆盖表、菜单、驱动、证书）搬到 ESP 文件，UEFI 核心改动才需要 fastboot |
| **一加平板 2 Pro erhai** | 仍然 `fastboot boot erhai-uefi-v21.img`（每次需电脑） | 就是我们现在的状态，不解决痛点 |

---

## 3. 候选方案

### 方案 A（推荐）：合体 BOOT 写 `boot_b`（mojito 式），分 4 个里程碑推进

镜像布局（在原厂 `boot_b.img` 的 boot image 内做加法，不动 super/vbmeta/dtbo/vendor_boot）：

```
原厂 BOOT v4 头        （只把 kernel_size 扩大到覆盖尾部载荷）
0x1000                原厂 Android 内核 Image（34.2 MiB，仅改第一条指令 code1 → 跳选择器）
kernel 尾 + 0x0000    请求页 4 KiB：magic "CHREQ1\0" + target(u32) + seq(u32)   全零 = 默认 Android
kernel 尾 + 0x1000    选择器（64 KiB 槽：代码 + 私有栈）
kernel 尾 + 0x11000   BootShim（≈560 B，ARM\x64 头）
kernel 尾 + ...       我们的 FD（当前仅 ~0.65 MiB）
（尾部原厂 AVB vbmeta / footer 原样保留，逐字节不动）
```

选择器行为（与 mojito 一致，且全部能力我们都已验证过）：
1. 保存 `x0..x3`、`SP`、`DAIF`，切到自己的栈；
2. 读请求页：`target=1` → 默认 UEFI；否则默认 Android；
3. 3 秒窗口：`PON RT_STS bit6 (RESIN/音量上)` 按下 → UEFI；`bit7 (KPDPWR/电源)` → 确认；不按 → 原默认；
4. 走 Android 分支：跳 `原厂 stext`（寄存器/DTB 原样交回）；走 UEFI 分支：跳 BootShim → 把 FD 搬到固定地址 → 进 EDK2 → SimpleInit 菜单 → `bootmgfw.efi`；
5. M1/M2 阶段可以**不画图形**（纯按键+超时），M3 再从 ABL 交接的 DTB `chosen`/framebuffer 节点取基址画菜单（mojito 用的是 `0xFC800000` 3840×2560，caihong 需实测；我们 UEFI 侧已有 `Display_Reserved 0xD5100000` 的 splash 线索）。

**默认项怎么改（不需要电脑）**：请求页在 boot LUN 上，Android 写不进去；但 **我们的 UEFI 有 UFS 驱动（`CaiHongUfsHc`）**，所以在 SimpleInit 菜单里加一项“设为默认：Android / Windows”，由 UEFI 直接写请求页扇区并回读校验 —— 这条是 mojito 用 EDL 才能做的事，我们能做成设备端可改。

**回滚**：`fastboot flash boot_b 镜像\boot-dtb-20261220\boot_b.img`（原厂整分区镜像已在手，解锁态 + fastboot 可用，**不需要 EDL**）。

风险与缓解：

| 风险 | 缓解 |
|---|---|
| 选择器把 Android 分支跳错 → Android 起不来 | M1 先做“**透明直通**”版本（选择器只跳原厂 stext，不画不判），确认 Android 100% 正常后再加逻辑 |
| 改 `kernel_size` 后 ABL 加载行为变化 | 按 mojito 做法：载荷落在内核 BSS/DTB/initrd 之后；ABL 按 kernel_size 读取；M1 用回读+实机验证 |
| AVB/OTA | 解锁态不校验 boot 签名；OTA 会覆盖 boot_b（届时重新生成合体镜像即可，文档写明） |
| 请求页写坏 | 全零即“默认 Android”，且选择器对 magic 不合法一律回落 Android |

### 方案 B（保守替代）：UEFI 刷到 `boot_a` + `--set-active=a`（Sharky 式）
- 原厂 `boot_b` 一字节不动 → Android 保底最硬。
- 但：切槽要 PC（除非 UEFI 里能写 ABL 的槽位元数据，未验证）；slot a 的 `vendor_boot_a/init_boot_a` 与 b 是否同版本未知，Android 分支可能起不来 → “回 Android”实际靠“切回 slot b”。
- 结论：**只在你不想动当前槽时选它**，日常体验不如 A。

### 方案 C（零刷写，立即可做）：把“需要电脑”这件事做顺
- Android 端一键进 fastboot（`adb reboot bootloader` / 音量下+电源），PC 端一个 `.bat`：自动从 CI 取最新 `Mu-caihong-*.img` 并 `fastboot boot`；
- UEFI 内 SimpleInit 菜单把 `android` 条目打开（语义=普通重启回 Android），`default`/`timeout` 调好；
- Windows 内加“重启回 Android”快捷方式。
- 优点：零风险；缺点：**每次进 Windows 仍需电脑**（不解决痛点）。

### 方案 D（不推荐）：替换 `uefi_a/uefi_b` 或 `abl_a/abl_b` 分区
- 那是原厂固件卷，写坏后 Android 的引导链整体消失，且只能 EDL/9008 救（我们没有验证过 caihong 的 EDL programmer）→ 砖机风险最高，收益不比 A 大。

### 方案 E（建议与 A 并行做的“迭代提速”项，抄联想小新）
- 把**易变资产**从 FD 里搬到 ESP 文件：ACPI/SSDT 覆盖表、SimpleInit 配置与 UI、驱动包、证书、诊断脚本；
- FD 本体（我们只有 ~0.65 MB）继续随合体镜像走 fastboot；
- 效果：以后绝大多数改动 = 从 Windows/Android 拷一个文件，**不用 fastboot、不用重刷**；
- 前置：ESP 只剩 10 MB，需要先把 `sources\boot.wim`（986 MB，PE 安装已完成使命）挪走。

---

## 4. 里程碑（方案 A + E）

| 里程碑 | 内容 | 通过标准 |
|---|---|---|
| **M0 准备（零风险）** | 校验 `boot_b.img` 备份 sha256；确认 `fastboot devices/flash` 通路；把 `boot.wim` 移出 ESP 并留档；在 CI 增加 `build-combined-boot.yml`（纯 Python 重排 boot_b：改 kernel_size、尾部追加载荷、patch code1、输出前后 sha256 与布局 JSON） | CI 产出 `caihong-combined-boot.img`，且脚本能“仅重排不改动”还原出与原 boot_b 逐字节一致的镜像（自检） |
| **M1 透明直通** | 选择器 = 立即跳原厂 stext；刷 `boot_b` | Android 正常开机进系统（与刷前无差别）；`fastboot flash boot_b <原厂>` 回滚演练一次成功 |
| **M2 按键选择（无图形）** | 3 秒窗口 + SPMI 按键判定 + 请求页默认；UEFI 分支接现有 BootShim+FD | 不按键 → Android；按住音量上 → UEFI → SimpleInit → Windows；两条路径各 3 次成功。**【2026-12-24 真机结果（CI `ee7ef6b` default-uefi 变体活体，选择器 v5）**：①default-uefi 不按键冷启动→直接 Windows ✓；③3 秒内按住**音量下**→本次改道进安卓、下次冷启动仍进 Windows（单次不持久）✓；④nokeys 变体 fastboot boot（RAM 零写入）→直接 Windows 无 900E ✓；②default-android 待请求页切页验证。**注：v5 逃逸键=音量下（或电源），非本表原写的音量上**；M2 字段闭环 3/4，详见 info 仓 `evidence/83`】** |
| **M3 图形菜单（可选）** | 从 DTB 取 ABL framebuffer，画“Android / Windows”两项、音量键切换、电源确认 | 屏幕可见菜单，选择正确；取不到 fb 时自动回落 M2 行为 |
| **M4 UEFI 侧写默认项** | SimpleInit 加“设为默认 Android/Windows”，由 UEFI 写请求页扇区 + 回读 | 设备端可改默认，无需电脑 |
| **M5（方案 E）** | SSDT/ACPI 覆盖表 + 菜单资源改为 ESP 文件加载 | 改 ACPI 表只需拷文件并重启，验证生效 |

> **2026-12-24 追记**：M2 四判据 3/4 真机通过（info 仓 `evidence/83-four-criteria-field-test-20261224.md`；②待请求页切页验证）。M3/M4/M5 行的 SimpleInit 框架已随 2026-12-23 晚裁定撤销（用户「SimpleInit 不做了」）——图形菜单层改由 Mu 原生 BDS BootManagerMenu 实现（`docs/菜单蓝图-2026-12-23.md` §4 R3 + `docs/caihong-单菜单定案.md` + PROJECT-STATE #84）；M3–M5 行原文按日志忠实原则保留，以蓝图/定案为准。

---

## 5. 需要你拍板的 5 个点

1. **是否授权一次性 `fastboot flash boot_b`（方案 A）**？回滚材料齐（原厂整分区镜像 + 解锁 + fastboot），boot LUN 无法从 Android 写，所以这一步必须你在电脑旁做一次。若不想动当前槽 → 退到方案 B 或 C。
2. **M2 先做“无图形 3 秒按键窗口”可以吗**？（图形菜单留到 M3，避免第一版就被 framebuffer 细节卡住）
3. **ESP 里的 `sources\boot.wim`（986 MB）能否移走/删除**？（PE 安装已结束；我会先备份到工作区再动）
4. **默认项写入走 UEFI 侧（M4）是否要做**？（这是“设备端可改默认系统”的关键，且我们已有 UFS 驱动）
5. **触摸 bit-bang 线是否先挂起**？我建议先做多系统：它能直接省掉“每次测试都要接电脑 fastboot boot”，后续无论触摸还是 GPU 的迭代成本都会显著下降。

---

## 6. 附：本次触摸 900E 的新证据（与方案无关，但记录以免重复踩）

- 第 3 次（1.1.0.0，纯 TLMM bit-bang，无 GCC/SMMU）**仍然 900E**；且：
  - `C:\Windows\caihongtouch.log` 不存在；
  - 服务键 `HKLM\SYSTEM\CurrentControlSet\Services\caihongtouch` 里**没有** `Phase/LogCreateSt/LogWriteSt`；
  - `System32\drivers\` 里**没有**新的 `caihongtouch.sys`（只有旧的 `.off`）；
  - 但 `Windows\INF\oem2.inf` 已生成、`caihongkeys.log` 是本次开机写的 → 系统确实起来了、装包动作发生了。
- 因此**不能断定是 TLMM 写触发的**，也可能是“设备启动/装包路径本身”就崩（例如 ACPI 资源/绑定阶段）。
- 更正：我上一份文档写“TLMM 已被现有驱动写过、按键驱动也长期读写 TLMM”是**错的**——`caihongkeys` 只读 SPMI，从未写 TLMM；`caihongtouch` 此前从未成功启动过。caihong 上“从非安全态写 TLMM 引脚寄存器”**至今没有被任何成功先例证明**（UEFI 侧也只对 TLMM 做只读导出：`MemoryMapLib` 里 TLMM 是 NS_DEVICE，`CaiHongDiag` 仅导出原始窗口）。
- 下一步（若继续触摸线）：驱动改为**双通道落盘**——同时写 `C:\Windows\caihongtouch.log` 和 **ESP 上的 `X:\caihongtouch.log`**（FAT 元数据几乎即时落盘，比 NTFS 缓存更能扛住 900E），并在 `DriverEntry / AddDevice / START irp / 每一个 TLMM 写` 前后各打一条标记；脚本侧在 `pnputil` 前后也打点。这样**一次开机**就能区分“驱动根本没跑”还是“某个 TLMM 写触发”。

---

## 7. 拍板结果（2026-12-23 已确认）

| # | 结论 |
|---|---|
| 1 | **授权一次性 `fastboot flash boot_b`**；boot 的改造产物由 GitHub Actions 产出，原厂镜像压缩后入库（见 §9） |
| 2 | M2 先做无图形的 3 秒按键窗口 ✅ |
| 3 | ESP 内 `sources\boot.wim`（986 MB）**可以移走**，先备份再动 |
| 4 | 要做“设备端可改默认系统”，但**不做安卓 app**：默认项由启动菜单自己持有（修订见 §8） |
| 5 | 触摸线**挂起** |

---

## 8. 本轮新增事实与设计修订（菜单自持默认项）

### 8.1 新增实测事实

| 事实 | 值 / 证据 |
|---|---|
| 两槽同镜像 | `boot_a`(sde13) 与 `boot_b`(sde48) **sha256 完全一致** = `e4890b8e56832c75a9a6f8d583c8dbb3d120464a9e725aa4bd15afc412ee0ee9`；`镜像/boot-dtb-20261220/boot_b.img` 与之也一致（之前“备份可疑”是我按错字段偏移解析所致，文件本身没问题） |
| 分区尺寸 | 192 MiB = 201,326,592 B |
| boot 头 v4 字段位置 | `kernel_size @0x08`、`header_size @0x14 = 1584`、`header_version @0x28 = 4`（与 mojito 脚本一致；ramdisk 相关字段本机为 0/未用，GKI 的 ramdisk 在 `init_boot`） |
| 原厂内核段 | 文件 `0x1000` 起，`kernel_size = 35,899,904`（0x223CA00），是**原始 arm64 Image**（首 2 字节 `MZ`，非 gzip）；`image_size`（内存跨度 span）= `0x23F0000`；`code1 = 0x1470EBF0` → stext krel `0x1C3AFC4` |
| AVB | 末尾 64 B `AVBf v1.0`，内嵌 vbmeta blob 在 `0x223E000` 长 `2496`；**`0x223E9C0` 之后到 footer 之前共 156 MiB 实测全零** |
| 载荷落点 | 请求页 `0x23F1000`（扇区 **73608**）→ 选择器槽 `0x2401000`(64 KiB) → BootShim `0x2411000` → FD `0x2411070` → 结束 `0x2812000`；合体后 `kernel_size = 42,016,768`，仍远小于分区 |
| Mu BootShim | **112 字节**，与 mojito 的 `mojito_bootshim_embed.S` 同一 ABI：`0x00 ADR x1,_Payload`、`0x04 B +60`（入口 0x40）、`0x08 FD_BASE 0xA7100000`、`0x10 FD_SIZE 0x400000`、`0x38 "ARM\x64"`，尾部是 `CMP/B.EQ + LDP/STP/SUBS/B.NE` 拷贝循环 + `BR x5`。逐条指令已按真机字节反推校验，**位置无关 → 可整块搬进合体镜像**，FD 必须紧跟其后 |
| boot 分区可从 Android 写 | 见 §1 修订行：rooted `dd` 写 4 KiB → 读回一致 → 还原后整分区 sha256 未变 |
| 槽位切换通道 | **无 `bootselect` 分区**；`misc = sda3` 全零；`bootctl`（KernelSU 带）报 `Error getting bootctrl v1.0 module` → **`bootctl set-active-boot-slot` 这条路不可用**，不做“双槽不同默认”方案 |

### 8.2 设计修订：默认项由菜单持有，不需要安卓 app

三层，各司其职：

1. **请求页（boot 分区 `0x23F1000`，4 KiB）** = 持久化的“默认进哪个系统”。
   格式：`u32 magic='CHSB'(0x43485342)` / `u32 target`（0=Android，1=UEFI）/ `u32 ~target`（自校验）/ `u32 seq`。
   **magic 不符、全零、半写、垃圾值一律退回 Android** —— 任何异常都不会把设备变成砖。
   **〔GUI 批 2026-12-26 staged：协议升级 CHSB2 = 同页 v2 记录（ver/size/seq u64/generation[16]=FD sha256 前 16 字节/crc32/reserved 零），v1 兼容映射；定案 §2.1 钦定 R2 形态 = SunUEFI NEXTv1 语义 × 存储定页位置〕**
2. **选择器（64 KiB 槽，pre-kernel 运行）** = 读请求页决定跳原厂 stext 还是跳 BootShim；M2 再加 3 秒 PMIC 音量键窗口，按住即**本次覆盖**默认项进菜单。
   它**不写 UFS**（ABL 交接态下重做 UFS 传输不稳），所以它是“读默认 + 逃逸”，不负责持久化。
   **〔GUI 批：v7 = 图形 picker（splash_region 逐字证明后）+ FDT 门控（recovery/充电直通根治）+ CHSB2 读者；fb 证明缺失 = 回落 v6 对称翻转键行为〕**
3. **持久化写入者**（谁改默认项）按可靠性排序：
   - **Windows 裸写**（首选）：`\\.\PhysicalDriveN` 定位 boot_b 的 GPT 分区后写 `0x23F1000`。我们的存储链路在 Windows 已实际工作（C:/X: 都能读写），这是最稳的免电脑通道，且可以直接做成菜单/命令行工具，**不需要安卓 app**。
   - **UEFI 菜单内写**（待验证）：Mu 的 UFS 驱动读写在 caihong 上尚未实测；能写就成了“菜单里直接设默认”，与 8.2(2) 的按键窗口合起来完全自洽。这是 M4 的验证内容，不是前提。
   - **rooted `dd`**（备用，已证明可写）。

于是交互闭环是：
- 默认 Android 时想进 Windows → 开机按住音量上（3 秒窗口）→ UEFI 菜单 → 选 Windows，并可选“设为默认”（写请求页 + 重启）。
- 默认 Windows 时想回 Android → 同样按住音量上 → 菜单选 Android（写 target=0 + 重启）。
- 全程不需要电脑，也不需要安卓 app。

> 为什么“设为默认”用**重启**而不是就地交接：从 UEFI 直接把已启动的 UEFI 环境交回 Android 内核需要自己拼 DTB/bootconfig，脆弱且未验证；而写请求页 + `ResetSystem()` 走的是原厂 ABL 路径，行为与冷启动一致，代价约 10 秒。

### 8.3 与 mojito 的两点差异（不要照抄的地方）

- mojito 的 BootShim 是 560 B（带 EMBEDv1 记录、把 APP 载荷也交出去），我们是 Mu 原生 112 B，只搬 FD → 我们不需要 APP 记录；FD 内的 SimpleInit 已把菜单配置放在 ESP（`simpleinit.uefi.cfg` 已有“选择系统”条目），菜单逻辑应放 UEFI 侧而不是 pre-kernel 侧。
- mojito 只能靠 EDL 写请求页；我们已证明可裸写，所以“改默认”不必重刷分区、也不必切槽。

---

## 9. 已落地工件（本轮）

| 路径 | 内容 |
|---|---|
| `vendor/boot/boot_b_stock.img.xz` | 原厂整分区 192 MiB → **10,352,776 B（9.87 MiB）**，xz -9e，**远低于 GitHub 100 MiB 限制**；解压自检逐字节一致 |
| `vendor/boot/MANIFEST.json` | 来源、双槽一致、raw/xz 双 sha256、完整布局（含请求页扇区号）、可写性证据、只读基线声明 |
| `tools/combined-boot/combine_caihong_boot.py` | 纯标准库（Windows/CI 同一份）：解析+校验原厂镜像、四种模式 `verify/append/uefi/request`、组装后逐字节自检（原厂内核字节、vbmeta blob、AVB footer、载荷回读、code1 目标）、输出布局 JSON。指令编码只用已按真机 BootShim 逐位对齐验证过的 `B/MOVZ/SUBS/BR/LDP/STP`；`ADR`、`LDR-literal` 域位置本地无法验证，故需要读内存地址的逻辑一律交给 CI clang（见 selector），脚本不手写 |
| `tools/combined-boot/extract_mu_shim.py` | 从 `Mu-caihong-diagnostic-*.img`（gzip 的 kernel 段）里按 FD 定位切出 BootShim 并做结构校验；本地实测输出与手工切片 **sha256 一致** |
| `tools/combined-boot/selector/bootselect.c` + 模块族（`chv_fdt`/`chv_chsb2`/`chv_keys`/`chv_picker`/`chv_font`）+ `Makefile` | 请求页选择器 v7：`adr` 取自身 PC 反推段基址 → **CHSB2 页仲裁（v2 记录全检 + v1 兼容映射）** → **FDT 门控**（`bootmonitor.bootmode=recovery/poweroff_cg` 直通原厂 > `sunuefi.boot=uefi` 强制 > 页默认；splash_region/SPMI 节点逐字证明）→ **图形 picker**（3 秒；音量上=Android/音量下=UEFI；电源短按确认；导航重置倒计时；boot-only）或回落 **v6 对称翻转键窗**；异常/垃圾 = Android 基线；`make check` 校验尺寸 ≤ 64 KiB、`_start` 在偏移 0；`make host-test` 跑 CHSB2/walker 宿主断言（CI 步） |
| `.github/workflows/build-combined-boot.yml` | 解 xz → 对 MANIFEST 双 sha256 → 自动定位最近一次 `build-uefi` run 取 `.fd`/`.img` → 抽 shim → `verify` 出布局 → 用布局常量编 selector（图形/无图形/无键/写探针四诊断变体）→ **宿主逻辑单测步** → 产出 **7 个变体**（append / uefi-always / default-android / default-uefi / default-uefi-nokeys / probwrite / default-uefi-nographics）+ sha256 + summary 里的刷写与回滚说明 |

本地已跑通并独立复核（用另一套逻辑重读产物）：

- `append` 变体：`code1` 仍指 `0x1C3AFC4`、原厂内核字节逐字节相同、请求页 = `CHSB`+target 0+反码、vbmeta/footer 不变、`kernel_size = 0x2811000`。
- `uefi-always` 变体：`code1 → 0x2410000`（= BootShim 入口），shim 头 `ADR/B + FD_BASE + ARMd` 就位，FD 在 `0x2411070`，`kernel_size = 0x2812000`，footer/vbmeta 不变。
- `request` 变体：无 selector 时按设计拒绝（本地无 AArch64 工具链，必须在 CI 编译）。

> 注：上段“本地复核”记录为 M0/M1 期（CHSB v1 形态）；GUI 批起请求页 = CHSB2 v2 记录（同一 self-check 逻辑，协议字段升级，CI 步断言覆盖）。

---

## 10. 修订后的里程碑

| 里程碑 | 内容 | 通过标准 | 状态 |
|---|---|---|---|
| **M0** | 原厂基线入库 + 组装器自检（无损重排、布局常量、shim 抽取） | 脚本证明“不加载荷时能逐字节还原原厂” | **本轮完成** |
| **M1** | `append` 变体（只追加载荷、改 kernel_size，code1 不动）刷 `boot_b` | Android 开机与刷前无差别（含 AVB orange state 是否放行） | 待 CI 产物 + 你授权刷 |
| **M1b** | `uefi-always` 变体 | 开机直接进我们的 UEFI 画面 → 证明 FD 从合体位置可用 | 待 M1 通过 |
| **M1.5** | `default-android/uefi` 变体（请求页选择器，无按键） | 写请求页 target 即可切默认，断电重启后仍生效 | 待 M1b 通过 |
| **M2** | 选择器加 3 秒 SPMI 音量键窗口（逃逸通道） | 不按键走默认；按住音量上强制进 UEFI；各 3 次成功 | ✅（v5/v6 真机闭合；v7 保留键路径为回落） |
| **M3** | UEFI 侧图形菜单（复用 `simpleinit.uefi.cfg` 的“选择系统”框架） | 屏幕可见 Android/Windows 两项，音量键选、电源键确认 | **GUI 批 staged（2026-12-26）**：L0 选择器 v7 图形 picker + L1 CaiHongBootMenu 图形菜单（Mu 原生自研，PCD 交换）；判据/回滚 = staging README；待 CI + 设备窗口 |
| **M4** | 菜单里“设为默认”：Windows 裸写通道（首选）+ UEFI UFS 写（验证后择优） | 设备端可改默认项，全程不接电脑、不装 app | **写者侧 GUI 批 staged**（CHSB2 三写者：packer/bootswitch/CaiHongSetDefault；菜单信息行只读）；M4 = UEFI UFS 写活体验证不变（设备窗口判据） |
| **M5** | 易变资产（ACPI 覆盖表 / 菜单配置 / 证书）搬 ESP 文件；`boot.wim` 移出 | 改这些只拷文件重启 | |

## 10.5 CI 首跑记录（2026-12-23，run `51270696732`，commit `2ed81a7`）

13 步全绿，产物 zip 67.33 MiB（artifact `caihong-combined-boot-2ed81a7…`）。

| 变体 | kernel_size | sha256（前 16） | 刷后预期 |
|---|---|---|---|
| `append` | 0x2811000 | `498f565ef2f1906a` | 与刷前完全等价的 Android（回归基线） |
| `uefi-always` | 0x2812000 | `124bcf33b64c45c5` | 开机直进我们的 UEFI |
| `default-android` | 0x2812000 | `6733297568275ae0` | 默认 Android；写请求页 target=1 → UEFI |
| `default-uefi` | 0x2812000 | `d9a7bc9088daa077` | 默认 UEFI→Windows |

请求页扇区统一 **73608**；选择器 blob **76 字节**，首字 `adr x8, #0`（自取 PC）。

首跑踩掉并修好的 3 个真 bug（都已进仓，避免下次重复）：

1. `GITHUB_TOKEN` 只给 `contents: read` → 跨 workflow 取 artifact 需 **`actions: read`**。
2. Makefile 里 `CC ?= clang` 不生效：`CC` 是 make **内建变量**（值 `cc`），`?=` 见其“已定义”就跳过 → 用宿主 x86 gcc 编 aarch64。改为 `SEL_*` 命名 + **探针守卫**（编一个空函数再看 ELF `Machine`；注意 `clang -dumpmachine` 报的是宿主三元组，不能用它判交叉）。
3. `ld.lld --image-base=0` 仍把 `_start` 放在 `0x10120` → `objcopy -O binary` 导出的 blob 开头不是代码。加显式 `selector.ld` 把 `.text` 钉在 0，并校验 `blob[0:4] == .text[0:4]`。

## 11. 回滚
1. **随时可回原厂**：`xz -dc vendor/boot/boot_b_stock.img.xz > boot_b_stock.img` → `fastboot flash boot_b boot_b_stock.img` → 期望 sha256 `e4890b8e…`（可再 `dd` 回读校验）。设备已解锁、两槽同镜像，所以只要 fastboot 通路在，boot 这一层不会丢系统。
2. **若 `fastboot flash boot_b` 后 ABL 拒启（AVB 不放行）**：这是 M1 的主要风险。退路按序：
   a) 刷回原厂 boot_b，改走 **方案 B**（UEFI 放 `boot_a` + 切活动槽，原厂 `_b` 一动不动）；
   b) 或一并刷 `vbmeta_b`（`--disable-verification`），注意 vbmeta 也在 `sde`，需同一次 fastboot 会话完成；
   c) 最后手段 EDL。
3. **若请求页断电后失效**（说明写只进了缓存）：持久化改由 UEFI 侧完成，或退回“每次用按键窗口”的 M2-only 形态。

## 12. M2 实测记录（2026-12-23，真机闭环）

### 12.1 已验证事实
1. **免重刷切换（Android→Windows）**：boot_b 刷 `default-android` 后，Android 侧 `dd` 写请求页 target=1 → 冷启动 → selector 读页 → shim → FD → **Windows 正常启动**。写持久化成立（跨冷启动）。
2. **反向回退**：重刷 `default-android.img` 即回安卓（请求页随整分区重置为 target=0）——PC 兜底路径 OK。
3. **新发现的边界：recovery 也被选择器接管**。`reboot recovery` 同样走 boot_b 加载内核 → selector → target=1 时直接进 UEFI。**target=0 时 recovery 正常进入**（已实测：recovery 界面出现）。结论：**要进 recovery，必须先切回 Android 默认**。这不影响救援（fastboot 永远可用），但必须写进用户文档。
4. 布局口径最终钉死（对 stock v4 镜像逐字节复核）：boot header `@0`（`kernel_size@8=0x223CA00`，`header_version@40=4`），**kernel 数据 @分区偏移 `0x1000`**，Image 头 `ARMd@0x1038`，原厂 code1=`0x1470EBF0` → stext `+0x1C3AFC4`，请求页绝对偏移 = `0x1000+0x23F0000 = 0x23F1000`（4KiB 页号 9201 / 扇区 73608）。

### 12.2 Windows 侧回写工具 `tools/combined-boot/windows/bootswitch.ps1`
- 用途：在设备跑的 Windows 里裸写请求页 target=0，重启回安卓——**闭环最后一块，免 PC**。
- 依据：Windows 内 UFS LUN 以 SCSI PhysicalDrive 呈现且可写（rm9 时代 Windows 安装器曾改写 GPT 的反证 + `storage-guard` 记录）。
- 安全设计：自解析 GPT 定位 `boot_a/boot_b`；须同时满足 分区名命中 + 起点 `ANDROID!` 魔数 + 请求页 CHSB/target/~target 自洽 + 尺寸足够，否则拒写（原厂 boot 全零页自动跳过，防误伤）；写后立即回读校验；只动那 4 KiB。
- 本机干跑通过（提权扫全盘、无 boot 分区时正确报 exit 2）。真机验收见下。
- **〔GUI 批：CHSB2 升级——v2 记录写出（seq u64/generation 绑定/CRC32），v1 页保留 generation 按分区内 FD 区现算 sha256[:16]，status 显示协议代际；过渡语义见 workflow summary〕**

### 12.3 待办（M2 收尾 → M3）
1. **真机跑 `bootswitch.ps1 status` + `to-android -Reboot`**：证明 Windows→Android 免 PC 回写。
2. selector 加 3 秒音量键逃逸窗口（SPMI 直读配方需重新定位，仓库内无现成命中）。
3. 菜单化：UEFI 内“设为默认”动作 + Windows 端快捷方式封装 bootswitch。
4. recovery 边界写进面向用户的说明（target=1 期间 recovery 不可达）。

### 12.4 GUI 批闭合记录（2026-12-26，staged）
1. **§12.3-2 逃逸窗** ✅ v6 对称翻转（`f1199f3` 真机活证）+ v7 图形 picker（音量上/下导航 + 电源确认，boot-only 语义与 v6 一致）。
2. **§12.3-3 菜单化** ✅ staged：L1 `CaiHongBootMenu` 图形菜单（动作条目 = CaiHongSetDefault 透明派生；Windows 端 bootswitch 已有）= “菜单里设为默认”产品形态；M4 UFS 写活体验证 = 设备窗口判据（不变砖语义已设计：拒绝/失败 = Print + Shutdown）。
3. **§12.3-4 recovery 边界** ✅ v7 FDT 门控直通根治（`bootmonitor.bootmode=recovery/poweroff_cg` 优先于请求页与 picker，直通原厂内核）——原“要进 recovery 必须先切默认”的用户说明义务随门控活证而消（文档保留历史记录）。
4. **§12.3-1 bootswitch 真机**：CHSB2 升级后判据 = status 显示 CHSB2 代际 + to-android/to-uefi 写后冷启动生效（与 M4 同批设备窗口合批）。

