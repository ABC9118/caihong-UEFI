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
# TODO（迭代 2，uefi-gate）：若决定嵌入红acted DTB 供 DtPlatformDxe 使用，
# 在此处追加（GUID 25462CDA-221F-47DF-AC1D-259CFAA4E326）：
#   FILE FREEFORM = 25462CDA-221F-47DF-AC1D-259CFAA4E326 {
#     SECTION RAW = caihongPkg/FdtBlob/caihong.dtb
#     SECTION UI = "DeviceTreeBlob"
#   }
# 嵌入前需先完成红acted DTB 的策展（当前库根只有 .tar 归档）。
