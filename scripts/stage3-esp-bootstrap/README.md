# stage3-esp-bootstrap — Windows 无输入控制平面（走 FAT ESP）

整机 Windows 起来后**没有键盘/触摸也能驱动它**：把控制平面放在 **ESP（FAT）**上，
从 Android 直接挂载 ESP 改文件即可下发指令、回收日志。机制（对标 rm9 `docs/boot-flow.md`，但更简单）：

```
首次开机：镜像里 C:\Windows\Setup\Scripts\SetupComplete.cmd  (Setup 末尾以 SYSTEM 运行，无需登录)
  ├─ mountvol S: /S                          把 ESP 挂成 S:
  ├─ 若 ESP 没有本包 → 从 C:\caihong\stage3\ 自动铺到 S:\caihong\
  ├─ schtasks /create CaiHongLoop /sc onstart /ru SYSTEM → 调 C:\caihong\loop.cmd
  │    (此后**每次开机**、任何登录前，以 SYSTEM 跑 S:\caihong\run.cmd)
  └─ 立刻跑一次 run.cmd

每开机：loop.cmd → S:\caihong\run.cmd（在 ESP 上，Android 可改）
  ├─ 有 skip.txt → 什么都不做（总闸）
  ├─ 读 stage.txt（默认 00）→ 跑对应脚本（00=recon，01=gpu）
  ├─ 输出全写 S:\caihong\logs\*.txt（Android 挂载 ESP 即可读）
  └─ 有 reboot.txt 才 shutdown /r（否则绝不自动重启，杜绝 boot 循环）
```

## 用法（设备回来后）
1. 刷 `windows-ntfs.raw` 到 sda17（见 stage3-install-boot-plan §1.1）。
2. ESP 里放本包：`release-repo\scripts\stage3-esp-bootstrap\caihong\*` → ESP 根目录的 `caihong\`。
   （其实不手动放也行：SetupComplete 会从镜像内 `C:\caihong\stage3\` 自动铺——但提前放更稳，且 `make-image.ps1` 已把本包打进镜像。）
3. 引导进 Windows。首个开机 SetupComplete 自动装好 loop + 跑 **recon**，把
   **GPU 枚举/驱动、每块盘 Offline/ReadOnly 态、分区 GPT GUID、BCD、缺失驱动清单** 写进 `S:\caihong\logs\recon.txt`。
4. 回 Android，`mount /dev/block/by-name/esp /mnt/esp && cat /mnt/esp/caihong/logs/recon.txt` 读结果。
5. 想跑下一步：改 `caihong\stage.txt`（如写 `01` 跑 gpu）；要重启就 `copy NUL caihong\reboot.txt`；要停就放 `skip.txt`。

## 文件
- `run.cmd`  分发器（读 stage.txt 选阶段，reboot 受控）。
- `recon.cmd` stage 00：全量体检（GPU + 存储拓扑 + 驱动 + BCD）。**回答本轮两大未知**。
- `gpu.cmd`  stage 01：显卡深挖（VideoController 全属性、Display PnP 问题码、dxdiag、非 OK 设备清单）。
- 约定：`skip.txt`=总停；`stage.txt`=选阶段；`reboot.txt`=跑完重启一次；`logs\*.done`=该阶段已跑标记。

## 安全
- **绝不自动重启**（除非有 reboot.txt）→ 不会 boot 循环。
- 只写 ESP（FAT）与本卷 logs；不碰 Android LUN 内容。
- 回 Android 依赖固件的引导选择（见 stage3-install-boot-plan §2.2 / A/B 槽，需设备确认）。
