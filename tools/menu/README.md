# tools/menu — caihong 单菜单（SimpleInit 路线已撤销 2026-12-23 晚；工具链暂停启用）

> **路线状态（2026-12-23 晚用户裁定「SimpleInit 不做了」）：UEFI 菜单层=Mu 原生 BDS BootManagerMenu（三仓同设备实证，`docs/菜单蓝图-2026-12-23.md` §2.5）。本目录 bootmanifest/gen/deploy 工具链与 `.github/workflows/build-simpleinit.yml` 暂停启用/闲置保留（不删除，留作历史与取证参照）；当前状态以蓝图 + 定案文档 + PROJECT-STATE §7 #84 为准。参考仓库 URL 全表：蓝图 §2.6。**

设计依据：`../../docs/caihong-单菜单定案.md`（2026-12-22 定案；2026-12-23 增补 §8.2 语义与晚 SimpleInit 撤销裁定）。**唯一菜单、选一次**：
ESP `\EFI\BOOT\BOOTAA64.EFI` 是图形菜单（BigfootACA/simple-init，AARCH64 UEFI
应用）；菜单只列 `bootmanifest.toml` 里的系统，不再出现第二层选择。

## 文件

| 文件 | 作用 |
|---|---|
| `bootmanifest.toml` | ★唯一真源：菜单项、默认项、超时、定位（`@part_esp` 按 GPT 分区名 `esp`） |
| `gen_menu_cfg.py` | 把 manifest 编译成 `simpleinit.uefi.cfg`（禁止手改生成物） |
| `deploy_menu.py` | 主机侧（adb + root）部署：原 `BOOTAA64.EFI` 保存为 `\EFI\Microsoft\Boot\bootmgfw.efi`，装入 SimpleInit 并写 cfg/manifest |
| `.github/workflows/build-simpleinit.yml` | 从固定上游 commit 构建 `SimpleInitMain.efi`（GPL-3.0 上游，二进制不进本仓库） |

## ESP 发布布局（本阶段）

```text
ESP (GPT partname=esp, FAT32, sda15, 1 GiB)
├── EFI\BOOT\BOOTAA64.EFI          SimpleInitMain.efi（菜单）
├── EFI\Microsoft\Boot\bootmgfw.efi 原 BOOTAA64.EFI（Windows 11 菜单项目标）
├── EFI\Microsoft\Boot\BCD          现有 PE/Windows BCD（不动）
├── simpleinit.uefi.cfg            gen_menu_cfg.py 生成（ESP 根，confd 默认前缀 \simpleinit.uefi）
├── EFI\CAIHONG\bootmanifest.toml  真源副本
└── simpleinit.log                 SimpleInit 运行日志（logger.file_output）
```

`ANDROID.EFI`（§8.2 请求页写入+重启薄应用，非 G2 交棒）与 Linux UKI 尚未落地，manifest 中这两项
`enabled=false, show=false`，当前只有 **Windows 11** 可见并可启动。

## 构建 SimpleInit

```powershell
# GitHub Actions → build-simpleinit.yml → Run workflow（ref 默认固定 commit）
# 下载 artifact simpleinit-aarch64-<sha> 里的 SimpleInitMain.efi
```

上游固定：`BigfootACA/simple-init@3d66a6e78d519dd050fbebde4db6c5ac933f9aa4`，
edk2 `fff6d81270b57ee786ea18ad74f43149b9f03494`（ubuntu-22.04 runner，gcc-aarch64-linux-gnu）。

## 部署（设备在 Android，adb 在线）

```powershell
python tools/menu/deploy_menu.py --simpleinit C:\path\to\SimpleInitMain.efi
```

- 原 `BOOTAA64.EFI` 会保留为 `\EFI\Microsoft\Boot\bootmgfw.efi` 与主机备份
  `%TEMP%\qwenwork\bootaa64.windows.orig.efi`。
- 回滚：把 `\EFI\Microsoft\Boot\bootmgfw.efi` 复制回 `\EFI\BOOT\bootaa64.efi` 即可（无需刷机）。
- 测试用 `fastboot boot Mu-caihong-diagnostic-<sha>-DEBUG.img`（G1 已证：RAM boot 可用）。

## 已知限制 / 后续

- SimpleInit 输入依赖 UEFI 键盘/指针协议；当前测试仅验证渲染 + 超时自动启动
  （默认项，15 秒）。实体键（音量/电源）选择已由 CaiHongSpmiKeys→SimpleTextIn
  支持（simple-init 原生映射音量键）；触摸暂缓（用户 2026-12-23 裁定，先把
  按键适配好）；G2 原生交棒已撤销（§8.2 写请求页+重启取代）、G3 NVRAM/双槽
  状态盘不做（定案文档 §7）。
- 未启用 `boot.uefi_probe` / `boot.uefi_bootmenu`：防止 SimpleInit 自动把
  BCD/固件启动项再列一遍（违反"选一次"）。
