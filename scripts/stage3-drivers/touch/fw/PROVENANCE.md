# fw/FW_NT36532_HUAXING.img — 来源与许可状态（已裁定 A：保持现状+文档化，2026-12-30）

- **内容**：Oplus 触摸固件容器（`FwUp` 头 0x50 + 250016B Novatek NT36532 级联 blob，headerEnd=0x200）。
- **来源**：caihong 设备 `/odm/firmware/tp/23926/FW_NT36532_HUAXING.img` 转储（厂商专有，非我方生成）。
- **校验**：size 250064B；sha256 `3e7ce017a2f8353f212a380eaa5d072135ba4e54a6690686a9aa3f7d37a751e1`；容器头 `FwUp`；`+0x50` 处 `00 02 00 00` 与 live DT `firmware-data-0` 属性前缀同族（noflash 变体，info 仓 evidence/78 L2303）——双源交叉一致。
- **用途**：`build.bat` → `gen_fw_blob.py` → `nvt_fw_blob.h`（构建时生成，**未入仓**）→ `caihongtouch.sys` 内嵌。无此文件 CI touch 构建断。
- **许可状态**：**已裁定 A（2026-12-30，用户拍板）=保持现状+本文档化**（#79 公开化审计待裁定项 ④ 同组：`vendor/boot/boot_b_stock.img.xz`、`acpi/ref/Lenovo-TB321FU-DSDT.aml`、本件）。公有仓先例类：`vendor/boot/boot_b_stock.img.xz` 为合体 boot 构建必需而提交；本件同为 touch 驱动 CI 构建必需。
- **选项（主对话裁定）**：
  - A 保持现状 + 本文档化（构建必需性 precedent 明确=vendor/boot xz）；
  - B 移入私有 caihong-info 仓 + 构建时注入（CI 需私有仓访问，政策成本）；
  - C 移出仓仅本地 staging（CI touch 线断，不推荐）。
- **裁定执行（2026-12-30）**：用户拍板 **A=保持现状+本文档化**，本文件即裁定载体，落 PROJECT-STATE #177。先例对齐：`vendor/boot/boot_b_stock.img.xz` 为合体 boot 构建必需而提交，本件为 touch 驱动 CI 构建必需（`build.bat`→`gen_fw_blob.py`→`nvt_fw_blob.h`→`caihongtouch.sys` 内嵌，缺之 CI touch 构建断），同类处置、留仓、不入私有仓。B（移私有仓+构建注入，CI 需私有仓访问）/C（移出仓仅本地 staging，CI touch 线断）均不取。裁定仅覆盖本镜像留仓形态；blob 本体仍厂商专有，#79 公开化审计纪律不变；`nvt_fw_blob.h` 仍构建时生成、不入仓。
- **家族对照（R3，2026-12-25）**：erhai（一加平板 2 Pro）FwUp 容器 odm/firmware/tp/24924/ 内 raw 镜像与工厂 `FW_NT36536_HUAXING_FAE.img` 逐字相同——HUAXING 固件家族跨设备同源（erhai=24924 厂包路径；本机=23926）。uke o82 变体 245760B（16 分区 cascade，ILM 95447@0x0/DLM 82079@0x100000）与我方 NvtDownloadFirmware parts[] 解析同构。**分歧警告**：NT36536 镜像头记录图与 NT36532 cascade 规则不同（尾元数据块；官方 nvt_fw_parse 拒识），本件为 NT36532 镜像，解析器不受影响；文件级完整性=字节和校验非 CRC（供应商模块反编译结论）。
