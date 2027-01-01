# UEFI 侧修改指导 — Windows 部署路径（flash-app）

> 2027-01-01 · L1 构建预研 · 事实基线 main `197f9768`（2026-12-30）
> 范围：flash-app（Android）「一键装 Windows」链路所需的 UEFI 侧改动 / 验证。
> 不做 macOS（2027-01-01 用户裁定）。核对日期：2027-01-01。

## 0. 结论

Windows 引导链在现有固件里已经闭合：
请求页（CHSB2）→ 选择器 v11 → BootShim → FD → BDS（CaiHongPlatformBootManagerLib）
→ MsBootPolicy → ESP `\EFI\Microsoft\Boot\bootmgfw.efi`。

因此 UEFI 侧**没有非做不可的大改**，只有 1 处建议改（U-3）、2 条验证（U-1/U-2）、
1 处可选（U-4）：

| 编号 | 事项 | 类型 |
|---|---|---|
| U-1 | efivars 变量运行时验证 | 验证（预计结论＝不可用；不改固件）|
| U-2 | ESP 卷枚举确认 | 验证（不改固件）|
| U-3 | 「Linux (UKI)」条目 `BOOTAA64.EFI` 回落与 Windows fallback 冲突 | 改（建议，单文件小改）|
| U-4 | （可选）增加 Windows ESP 文件条目 | 改（可选）|

## 1. 已具备、不用动的（源码事实）

- **合体 boot 选择器 v11**：`tools/combined-boot/selector/`，读 CHSB2 请求页
  （boot 分区相对 `0x23F1000` = LBA 73608，4 KiB 页内 64 B 记录：magic `CHSB` @0 /
  version 2 @4 / size 64 @8 / target @12（0=Android，1=UEFI）/ seq u64 @16 /
  generation[16] @24 / crc32 @40 / reserved[20] @44（全零））。
  常量与注释单一来源：`uefi/caihongPkg/Include/CombinedBoot.h`、
  `tools/combined-boot/selector/chv_chsb2.h`。
- **BDS 平台库**（`uefi/caihongPkg/Library/CaiHongPlatformBootManagerLib/`，R3 #102）：
  - 动作条目「Android (set default & reboot)」/「Windows (set default & reboot)」
    （OptionalData ASCII '0'/'1'，由薄应用 `CaiHongSetDefault` 写 CHSB2 + 暖重置）；
  - 文件条目「Linux (UKI)」：ESP `\EFI\Linux\UKI`，回落 `\EFI\BOOT\BOOTAA64.EFI`
    （CATEGORY_BOOT|ACTIVE + AutoCreate 标记，stale 自清）。
- **Windows 默认启动**：MsBootOptionsLib 的 MsBootPolicy（FV 应用「Internal Storage」）
  固定路径 `\EFI\Microsoft\Boot\bootmgfw.efi`（不依赖 Boot####）。
- **变量**：`caihong.dsc` `PcdEmuVariableNvModeEnable|TRUE` → Boot#### 不跨重启持久
  （`uefivarstore` 空是实证）；`PcdPlatformBootTimeOut|3`。

## 2. U-1 efivars 变量运行时验证（预计不可用，不改固件）

- 事实：设备 Android 为 DT 启动，`/sys/firmware/efi` 不存在
  （`docs/stage1c-real-device-evidence.md`）→ 无 efivarfs，app 侧 `UefiBootEntries`
  只读也拿不到运行时（NoRuntime）。
- 事实：固件是 emu variable（`PcdEmuVariableNvModeEnable=TRUE`），Boot#### 不持久。
- 结论：PLAN-05 §1「app 直接写 efivars」不成立，不做。默认启动切换走既有两条通道：
  1. Android root 对 boot 分区请求页裸写 CHSB2（与
     `tools/combined-boot/windows/bootswitch.ps1`、`CaiHongSetDefault` 同式：
     seq+1、generation 保留、crc32 重算、reserved 归零，只写 4 KiB）；
  2. UEFI 菜单动作条目「Windows (set default & reboot)」。
- 一次性验证（只读，设备窗口）：Android shell `ls /sys/firmware/efi` 预期不存在。
  若存在，再按 PLAN-05 §1 原步骤（写测试 Boot#### → 重启进 UEFI → 看 BDS 是否可见）
  决定是否放开。

## 3. U-2 ESP 卷枚举确认

- 现状（源码）：`ChAppendLinuxFileOption` 用 `LocateHandleBuffer(SimpleFileSystem)`
  逐卷扫描、首卷命中即停；Windows 走 MsBootPolicy 固定路径，不经该枚举。
- 结论：固件不改；app 必须**只保留一个 ESP**（现 sda15 / by-name `esp`，
  GPT 类型 `C12A7328-F81F-11D2-BA4B-00A0C93EC93B`），不要新建第二个 ESP。
- 验证：`sgdisk --print` 只应有一个 EF00 分区；`/dev/block/by-name/esp` 唯一。

## 4. U-3 `\EFI\BOOT\BOOTAA64.EFI` 回落冲突（建议改）

背景：PLAN-03 §2 让 app 装完 Windows 后写 `\EFI\Boot\BOOTAA64.efi` 作保底。
而 `ChAppendLinuxFileOption` 在找不到 `\EFI\Linux\UKI` 时会回落
`\EFI\BOOT\BOOTAA64.EFI`，并把条目命名为「Linux (UKI)」→ 菜单里会冒出一项
「Linux (UKI)」但实际启动的是 Windows 的 bootmgfw。

改法（`CaiHongPlatformBootManager.c` · `ChAppendLinuxFileOption`）：只注册
`\EFI\Linux\UKI`，删掉 BOOTAA64 回落分支：

```c
    if (!EFI_ERROR (Root->Open (Root, &File, L"\\EFI\\Linux\\UKI", EFI_FILE_MODE_READ, 0))) {
      FileName = L"\\EFI\\Linux\\UKI";
-   } else if (!EFI_ERROR (Root->Open (Root, &File, L"\\EFI\\BOOT\\BOOTAA64.EFI", EFI_FILE_MODE_READ, 0))) {
-     FileName = L"\\EFI\\BOOT\\BOOTAA64.EFI";
    }
```

替代方案：app 侧不写 BOOTAA64（两者选一；建议改固件这一行，因为 app 的保底写
值是 PLAN-03 明列的）。

## 5. U-4（可选）Windows ESP 文件条目

若希望菜单里直接出现「Windows Boot Manager」（而不是仅 MsBootPolicy 的
「Internal Storage」），可在同一 hook 里加一个同构文件条目：
`\EFI\Microsoft\Boot\bootmgfw.efi`（CATEGORY_BOOT|ACTIVE + AutoCreate 标记）。
不改也能启动（MsBootPolicy 固定路径已覆盖）→ 可不做。

## 6. 明确不改

- 选择器 target 值域（0=Android / 1=UEFI）：Windows 即 target=1，已够用；批 5
  「四选一菜单」不做。
- MsBootPolicy 条目、`CaiHongSetDefault`、CHSB2 协议、`PcdEmuVariableNvModeEnable`。
- 不新增 Boot#### 写入通道（U-1 已定性）。

## 7. 验证清单

| 项 | 判据 |
|---|---|
| U-1 | `ls /sys/firmware/efi` 不存在（或按 PLAN-05 §1 步骤验证）|
| U-2 | 仅一个 EF00 ESP（by-name `esp` 唯一）|
| U-3 | app 写 `\EFI\Boot\BOOTAA64.efi` 后打开菜单：不再出现名为 Linux 的条目（该条目仅当 `\EFI\Linux\UKI` 存在）|
| 端到端 | app 装完 Windows → 进 UEFI 菜单 → Windows 起 |

## 8. 关联

- `docs/r1-bds-bootoption-eval.md`、`docs/r3-bds-bootmanager-impl.md`、
  `docs/forensics-2026-12-24-live.md`
- `tools/combined-boot/windows/bootswitch.ps1`（Windows 侧请求页写者）
- `uefi/caihongPkg/Include/CombinedBoot.h`（协议常量）
