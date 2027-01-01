# caihong 诊断 UEFI — RAW 自由格式文件（阶段 1C 骨架）
#
# 本板级包不携带任何厂商专有 RAW 文件。
# 第三方工程（Axiang-dev/uefi-caihong）RAW.inc 引用的
# Binaries/caihong/RawFiles/*（BDS_Menu.cfg、面板 Panel_*.xml、
# SecParti.cfg 等）属厂商专有配置，不复制到本库。
#
# 上游 SiliciumPkg/Extra.fdf.inc 已经提供开源资源：
#   BootLogo.bmp / NoBootOS.bmp / MassStorage.bmp（经 PCD 引用）
# 因此板级 RAW 段为空。
#
# 2027-01-01 USB A 路线（用户明示）：原厂 ADSP PIL 配置。
# FULL_ADSP_DTB -> FULL_ADSP，读取活动 modem 槽的
# \image\adsp_dtb.mdt / \image\adsp.mdt。GUID 取自原厂 stock_pl2.bin
# FFS 文件头；只读配置，不含密钥。
FILE FREEFORM = 21E9BDD9-6C3F-4F10-84A5-BBEC322741F1 {
  SECTION UI = "uefipil.cfg"
  SECTION RAW = caihongPkg/Binaries/RawFiles/uefipil.cfg
}
#
# 2027-01-01 USB A 路线第二轮：两个原厂 PIL 可执行不再作为 DXE 驱动打包
# （binary-only INF 的 DEPEX 过不了 GenFds），改为 FREEFORM + PE32 节，
# 由 CaiHongAdspPilDxe 在 BDS 应用级用 LoadImage/StartImage 现场拉起。
# FFS 文件 GUID 与原厂 stock_pl2.bin 逐字一致。
FILE FREEFORM = 8CF9C920-D5E6-4DAC-BEF9-6E6A4EEC7ADD {
  SECTION UI = "PILProxyDxe"
  SECTION PE32 = caihongPkg/Binaries/QcomPkg/Drivers/PILProxyDxe/PILProxyDxe.efi
}
FILE FREEFORM = 1D317734-4083-47C6-83EA-E3A42F2A6BFF {
  SECTION UI = "PILDxe"
  SECTION PE32 = caihongPkg/Binaries/QcomPkg/Drivers/PILDxe/PILDxe.efi
}
#
# TODO（迭代 2，uefi-gate）：若决定嵌入红acted DTB 供 DtPlatformDxe 使用，
# 在此处追加（GUID 25462CDA-221F-47DF-AC1D-259CFAA4E326）：
#   FILE FREEFORM = 25462CDA-221F-47DF-AC1D-259CFAA4E326 {
#     SECTION RAW = caihongPkg/FdtBlob/caihong.dtb
#     SECTION UI = "DeviceTreeBlob"
#   }
# 嵌入前需先完成红acted DTB 的策展（当前库根只有 .tar 归档）。
