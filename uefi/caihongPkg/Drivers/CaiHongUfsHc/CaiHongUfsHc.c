/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * caihong（OnePlus Pad Pro / SM8650 / pineapple）开源 UFS 主机控制器平台
 * 适配器 —— 阶段 2 批 2 存储链解锁（设备无关编写，真机 bring-up 验证）。
 *
 * 定位：激活上游 EDK2 存储栈（MdeModulePkg UfsPassThruDxe → ScsiBusDxe →
 *   ScsiDiskDxe → DiskIo/Partition/Fat，均在 Mu_Basecore@pin 存在并已入
 *   DXE 链），替代厂商 UFSDxe 二进制。本模块发布
 *   EDKII_UFS_HOST_CONTROLLER_PROTOCOL（MMIO/缓冲/映射服务）+
 *   EDKII_UFS_HC_PLATFORM_PROTOCOL（链路启动回调）+ 控制器设备路径。
 *
 * 寄存器/行为事实来源（同设备 conasg/pad2-os 的设备验证序列，GPL 源码
 *   仅作事实引用，本实现为 BSD 新写）：
 *   - UFS HCI MMIO 0x01D84000/0x3000（evidence/74 dt-live 别名 ufshc1 ✓；
 *     偏移映射与 edk2 IndustryStandard/UfsHci.h 逐字一致，无翻译层）；
 *   - GCC_UFS_GDSC 0x00177004（BIT31 导通）、GCC_UFS_AHB_CBCR 0x00177024
 *     （BIT31 halt / BIT1 HW_CTL / BIT0 enable）——真机首批 DT gcc 核对项；
 *   - apps_smmu GR0 0x15000000（evidence/74 ✓）、UFS SID 0x60；
 *   - ABL 把 UFS 留在 PowerDown（bCurrentPowerMode=0x33），唤醒链：
 *     NOP OUT → 查询 0x02 属性 → WLUN 0xD0 START STOP UNIT(PC=Active) →
 *     复核 0x11；
 *   - Hibern8 退出：仅 UTRLRDY=0 且 UCRDY=1 时发 UIC DME_HIBERNATE_EXIT；
 *   - EBS quiesce：doorbell 排空 → UTRLRSR/UTMRLRSR=0 → IE=0 → IS 清 →
 *     SMR 拆除（**不回写 0 到 CBAR[Cb]——Qualcomm HYP trap EL1 Stage-2
 *     CBAR 写 → 同步外部 abort**；SMR VALID=0 即断开）→ GCC AHB 恢复。
 *
 * 与 pad2-os 适配器的差异（bring-up 范围决策）：
 *   - 不实现 doorbell 写守卫（其默认只读为保护双启动 payload；本固件为
 *     bring-up 形态，Windows 安装期需要 UFS 写——后续如需 payload 保护
 *     再按其白名单模式加回）；
 *   - 不实现 Pad2Stop/追踪标记（其菜单基础设施）。
 *
 * 派发：APRIORI 最前（存储栈之前）；入口安装协议后 ConnectController
 *   (Recursive) 尝试早绑定；UfsPassThruDxe 未派发时由 BdsDxe ConnectAll
 *   兜底绑定（与上游平台模式一致）。
 */

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/CacheMaintenanceLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/IoLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiDriverEntryPoint.h>
#include <Protocol/DevicePath.h>
#include <Protocol/UfsHostController.h>
#include <Protocol/UfsHostControllerPlatform.h>

//
// 寄存器事实（证据见文件头；HCI 偏移与 IndustryStandard/UfsHci.h 一致）。
//
#define CH_UFS_MMIO_BASE        0x01D84000ULL
#define CH_UFS_MMIO_SIZE        0x3000ULL
#define CH_GCC_UFS_GDSC         0x00177004ULL   // BIT31 = GDSC on
#define CH_GCC_UFS_AHB_CBCR     0x00177024ULL   // BIT31 halt / BIT1 HW_CTL / BIT0 enable
#define CH_SMMU_GR0_BASE        0x15000000ULL   // apps_smmu global register 0
#define CH_UFS_SMMU_SID         0x0060U

// UFS HCI offsets (IndustryStandard/UfsHci.h)
#define CH_HC_IS                0x20
#define CH_HC_IE                0x24
#define CH_HC_HCS               0x30
#define CH_HC_HCE               0x34
#define CH_HC_UTRLBA            0x50
#define CH_HC_UTRLBAU           0x54
#define CH_HC_UTRLDBR           0x58
#define CH_HC_UTRLRSR           0x60
#define CH_HC_UTMLDBR           0x78
#define CH_HC_UTMRLRSR          0x80

// apps_smmu GR0 offsets
#define CH_SMMU_GR0_SMR         0x800           // + 4*slot
#define CH_SMMU_GR0_S2CR        0xC00           // + 4*slot

#define CH_UFS_MAX_BUFS         64

//
// iter3.41 —— >4GB UFS DMA 规避（run#77/78 真机裁决）。
//   事实链：boot.wim=906MB（ESP 实测），sub-4GB 最大连续块仅 704MB，装不下
//   → bootmgr 必然把 ramdisk 分配到 4GB 以上；UFS 处于 apps_smmu bypass
//   （identity）态，数据 buffer 走 PRDT 项寻址。低段（<4GB）读写全通（FAT
//   挂载、命令描述符 UTRLBA/UTRLBAU 64 位正常），唯独 wim 数据落到 >4GB 时
//   Check Condition（0xc0000185）→ 判定为 PRDT 数据地址高 32 位未被可靠使用
//   （或该路径 NoC 限制）。
//   修复：本适配器把所有 DMA 目标强制约束在 4GB 以下——common buffer（UTRD/
//   命令描述符列表）直接分配 <4GB；数据 buffer 若 ≥4GB 则用 <4GB bounce 中转，
//   由 CPU 负责 >4GB 段的搬运（CPU 经 MMU 访问高内存无碍）。不依赖 Mu_Basecore
//   打补丁、不碰 SMMU 页表，对"PRDT 截断"与"NoC 32 位"两种真因都成立。
//   代价：wim 读取多一次 CPU 拷贝（数百 MB，秒级），boot 阶段可接受。
//
#define CH_DMA_4G_LIMIT         0x100000000ULL

STATIC EFI_STATUS
ChUfsAllocBelow4G (
  IN  EFI_MEMORY_TYPE       MemoryType,
  IN  UINTN                 Pages,
  OUT EFI_PHYSICAL_ADDRESS *Address
  )
{
  EFI_PHYSICAL_ADDRESS  Top = CH_DMA_4G_LIMIT - 1;
  EFI_STATUS            Status;

  Status = gBS->AllocatePages (AllocateMaxAddress, MemoryType, Pages, &Top);
  *Address = Top;
  return Status;
}

STATIC BOOLEAN mChUfsInitialized  = FALSE;
STATIC BOOLEAN mChUfsAhbModified  = FALSE;
STATIC UINT32  mChUfsSavedAhb     = 0;
STATIC BOOLEAN mChUfsSmmuModified = FALSE;
STATIC UINT32  mChUfsSmmuSlot     = 0;
STATIC UINT32  mChUfsSavedSmr     = 0;
STATIC UINT32  mChUfsSavedS2cr    = 0;
STATIC BOOLEAN mChUfsDbrPending   = FALSE;
STATIC EFI_EVENT mChUfsEbsEvent   = NULL;

//
// iter3.46 —— EBS 存储安全 + 看门狗续命（设备无关编写；WP 默认关闭，待 caihong LUN dump 校准后启用）。
//   证据：0Re0-8192/rm9-windows-arm64 src/muchain/MuChain.c（同 SM8650，已真机验证）：
//     - UFS QUERY UPIU：byte0=0x16(QUERY_REQ)、byte3=tag、byte5=(READ?0x01:SET?0x81)、
//       byte12=function(5=READ_FLAG,6=SET_FLAG)、byte13=IDN；fPowerOnWPEn=IDN 3，置位即只读到下次复位；
//       成功判据 = 描述符 OCS(Utrd[2]&0xFF)==0；flag/attr 值在 response UPIU 的 Rsp[23]（与我方
//       ChUfsWakeFromPowerDown 读 bCurrentPowerMode 的 Rsp[23] 一致）。
//     - **绝不在 EBS hook 里 AllocatePages**（rm9 mInEbs 守卫）→ 我方把 one-shot UPIU 缓冲改为常驻。
//     - Gunyah 看门狗 SMC：GH_WDT_PING=0x86000007 / GH_WDT_CONTROL=0x86000005(Arg1 2=DISABLE,3=ENABLE)；
//       硬件上限 ~32s。rm9 LONGRUN keep-alive：EBS 时留活 + PING 给 Windows 新窗口（挂死→复位回 Android=安全）。
//
//   安全默认：CH_UFS_WP_LUN_MASK=0 —— **一个 LUN 都不锁**（未运行时验证）。
//   真机实测（docs/stage3-caihong-device-facts.md）：caihong 6 LUN，磁盘 GUID 全唯一（无 rm9 碰撞触发），
//   LUN0=sda=windows/super/userdata/esp（不可锁），**LUN4=sde=Android 启动链(boot/abl/dtbo/hyp/modem)**。
//   → 验证过的启用值 = **0x10（锁 LUN4 启动链）**，或更保守 0x3E（LUN1-5）。等设备在线、A 通过后启用。
//
#ifndef CH_UFS_WP_LUN_MASK
#define CH_UFS_WP_LUN_MASK  0x00U     // 0=off(默认); 0x10=LUN4启动链(已验证目标, 待设备测)
#endif

STATIC EFI_PHYSICAL_ADDRESS     mChQBuf       = 0;       // 常驻 2 页 one-shot UPIU 缓冲（EBS 期无分配）

typedef struct {
  VOID  *Addr;
  UINTN  Bytes;
} CH_UFS_BUF;

STATIC CH_UFS_BUF mChUfsBufs[CH_UFS_MAX_BUFS];

typedef struct {
  EDKII_UFS_HOST_CONTROLLER_OPERATION Op;
  VOID                                *HostAddress;
  UINTN                               Bytes;
  VOID                                *BounceBuf;
  UINTN                               BouncePages;
} CH_UFS_MAP;

//
// Controller device path（caihong 本地控制器标识 GUID，项目自生成——
// 非高通官方 GUID。UfsPassThruDxe 经 EDKII_UFS_HOST_CONTROLLER_PROTOCOL
// 绑定，不依赖 DP 形态；DP 仅用于控制器句柄标识）。
//
STATIC struct {
  VENDOR_DEVICE_PATH        Vendor;
  EFI_DEVICE_PATH_PROTOCOL  End;
} mChUfsDp = {
  {
    { HARDWARE_DEVICE_PATH, HW_VENDOR_DP, { sizeof (VENDOR_DEVICE_PATH), 0 } },
    { 0x2b5e1c4d, 0x9a7f, 0x4c3e, { 0x8b, 0x6d, 0x1f, 0x2e, 0x3a, 0x4b, 0x5c, 0x6d } }
  },
  { END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE, { sizeof (EFI_DEVICE_PATH_PROTOCOL), 0 } }
};

STATIC VOID
ChUfsSyncCommonBufs (
  IN BOOLEAN Clean
  )
{
  for (UINTN I = 0; I < CH_UFS_MAX_BUFS; ++I) {
    if (mChUfsBufs[I].Addr != NULL) {
      if (Clean) {
        WriteBackDataCacheRange (mChUfsBufs[I].Addr, mChUfsBufs[I].Bytes);
      } else {
        InvalidateDataCacheRange (mChUfsBufs[I].Addr, mChUfsBufs[I].Bytes);
      }
    }
  }
  __asm__ volatile ("dsb sy" ::: "memory");
}

//
// EDKII_UFS_HOST_CONTROLLER_PROTOCOL implementation.
//
STATIC EFI_STATUS EFIAPI
ChUfsGetMmioBar (
  IN  EDKII_UFS_HOST_CONTROLLER_PROTOCOL  *This,
  OUT UINTN                               *MmioBar
  )
{
  (VOID)This;
  if (MmioBar == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  *MmioBar = (UINTN)CH_UFS_MMIO_BASE;
  return EFI_SUCCESS;
}

STATIC EFI_STATUS EFIAPI
ChUfsAllocateBuffer (
  IN  EDKII_UFS_HOST_CONTROLLER_PROTOCOL  *This,
  IN  EFI_ALLOCATE_TYPE                   Type,
  IN  EFI_MEMORY_TYPE                     MemoryType,
  IN  UINTN                               Pages,
  OUT VOID                                **HostAddress,
  IN  UINT64                              Attributes
  )
{
  EFI_PHYSICAL_ADDRESS Addr = 0;
  EFI_STATUS Status;
  UINTN Bytes = EFI_PAGES_TO_SIZE (Pages);
  (VOID)This; (VOID)Type; (VOID)Attributes;
  if (HostAddress == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  // iter3.41: UTRD / command-descriptor common buffers must be <4GB so the
  //   controller's PRDT/list DMA never needs a >4GB data address.
  Status = ChUfsAllocBelow4G (MemoryType, Pages, &Addr);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  *HostAddress = (VOID *)(UINTN)Addr;
  ZeroMem (*HostAddress, Bytes);
  WriteBackDataCacheRange (*HostAddress, Bytes);
  for (UINTN I = 0; I < CH_UFS_MAX_BUFS; ++I) {
    if (mChUfsBufs[I].Addr == NULL) {
      mChUfsBufs[I].Addr  = *HostAddress;
      mChUfsBufs[I].Bytes = Bytes;
      return EFI_SUCCESS;
    }
  }
  gBS->FreePages (Addr, Pages);
  *HostAddress = NULL;
  return EFI_OUT_OF_RESOURCES;
}

STATIC EFI_STATUS EFIAPI
ChUfsFreeBuffer (
  IN EDKII_UFS_HOST_CONTROLLER_PROTOCOL  *This,
  IN UINTN                               Pages,
  IN VOID                                *HostAddress
  )
{
  (VOID)This;
  if (HostAddress == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  for (UINTN I = 0; I < CH_UFS_MAX_BUFS; ++I) {
    if (mChUfsBufs[I].Addr == HostAddress) {
      mChUfsBufs[I].Addr  = NULL;
      mChUfsBufs[I].Bytes = 0;
      break;
    }
  }
  return gBS->FreePages ((EFI_PHYSICAL_ADDRESS)(UINTN)HostAddress, Pages);
}

STATIC EFI_STATUS EFIAPI
ChUfsMap (
  IN  EDKII_UFS_HOST_CONTROLLER_PROTOCOL   *This,
  IN  EDKII_UFS_HOST_CONTROLLER_OPERATION  Operation,
  IN  VOID                                 *HostAddress,
  IN OUT UINTN                             *NumberOfBytes,
  OUT EFI_PHYSICAL_ADDRESS                 *DeviceAddress,
  OUT VOID                                 **Mapping
  )
{
  CH_UFS_MAP *M;
  (VOID)This;
  if (HostAddress == NULL || NumberOfBytes == NULL || DeviceAddress == NULL || Mapping == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  M = AllocatePool (sizeof (*M));
  if (M == NULL) {
    return EFI_OUT_OF_RESOURCES;
  }
  M->Op = Operation;
  M->HostAddress = HostAddress;
  M->Bytes = *NumberOfBytes;
  M->BounceBuf = NULL;
  M->BouncePages = 0;

  // iter3.41: bounce any DMA buffer that is unaligned OR reaches at/above 4GB.
  //   The bounce itself is allocated below 4GB so the controller's PRDT data
  //   address never exceeds 32 bits. CPU moves data to/from the (possibly
  //   >4GB) caller buffer. CommonBuffer (command descriptors) is already
  //   <4GB via ChUfsAllocateBuffer and must NOT be bounced (device writes the
  //   response in place).
  {
    BOOLEAN  Unaligned = (((UINTN)HostAddress | *NumberOfBytes) & 63U) != 0;
    BOOLEAN  Above4G   = ((UINT64)(UINTN)HostAddress + *NumberOfBytes) > CH_DMA_4G_LIMIT;
    BOOLEAN  NeedBounce = (Operation != EdkiiUfsHcOperationBusMasterCommonBuffer) &&
                          (Unaligned || Above4G);

    if (NeedBounce) {
      EFI_PHYSICAL_ADDRESS BouncePhys = 0;
      UINTN Pages = EFI_SIZE_TO_PAGES (*NumberOfBytes);
      if (Pages == 0) {
        Pages = 1;
      }
      if (EFI_ERROR (ChUfsAllocBelow4G (EfiBootServicesData, Pages, &BouncePhys))) {
        FreePool (M);
        return EFI_OUT_OF_RESOURCES;
      }
      M->BounceBuf   = (VOID *)(UINTN)BouncePhys;
      M->BouncePages = Pages;
      *DeviceAddress = BouncePhys;
      if (Operation == EdkiiUfsHcOperationBusMasterRead) {
        // Device reads FROM memory: stage caller data into the bounce now.
        CopyMem (M->BounceBuf, HostAddress, *NumberOfBytes);
        WriteBackDataCacheRange (M->BounceBuf, EFI_PAGES_TO_SIZE (Pages));
      } else {
        // Device writes TO memory: clean the bounce, copy back at Unmap.
        ZeroMem (M->BounceBuf, EFI_PAGES_TO_SIZE (Pages));
        WriteBackInvalidateDataCacheRange (M->BounceBuf, EFI_PAGES_TO_SIZE (Pages));
      }
    } else if (Operation == EdkiiUfsHcOperationBusMasterWrite) {
      WriteBackInvalidateDataCacheRange (HostAddress, *NumberOfBytes);
      *DeviceAddress = (EFI_PHYSICAL_ADDRESS)(UINTN)HostAddress;
    } else {
      // BusMasterRead / CommonBuffer, already <4GB and aligned: identity.
      WriteBackDataCacheRange (HostAddress, *NumberOfBytes);
      *DeviceAddress = (EFI_PHYSICAL_ADDRESS)(UINTN)HostAddress;
    }
  }
  __asm__ volatile ("dsb sy" ::: "memory");
  *Mapping = M;
  return EFI_SUCCESS;
}

STATIC EFI_STATUS EFIAPI
ChUfsUnmap (
  IN EDKII_UFS_HOST_CONTROLLER_PROTOCOL  *This,
  IN VOID                                *Mapping
  )
{
  CH_UFS_MAP *M = (CH_UFS_MAP *)Mapping;
  (VOID)This;
  if (M != NULL) {
    if (M->BounceBuf != NULL) {
      if (M->Op == EdkiiUfsHcOperationBusMasterWrite) {
        // Device wrote into the bounce: invalidate then copy back to caller
        //   buffer (which may be >4GB; CPU handles it).
        InvalidateDataCacheRange (M->BounceBuf, EFI_PAGES_TO_SIZE (M->BouncePages));
        __asm__ volatile ("dsb sy" ::: "memory");
        CopyMem (M->HostAddress, M->BounceBuf, M->Bytes);
      }
      gBS->FreePages ((EFI_PHYSICAL_ADDRESS)(UINTN)M->BounceBuf, M->BouncePages);
    } else if (M->Op == EdkiiUfsHcOperationBusMasterWrite ||
               M->Op == EdkiiUfsHcOperationBusMasterCommonBuffer) {
      InvalidateDataCacheRange (M->HostAddress, M->Bytes);
      __asm__ volatile ("dsb sy" ::: "memory");
    }
    FreePool (M);
  }
  return EFI_SUCCESS;
}

STATIC EFI_STATUS EFIAPI
ChUfsFlush (
  IN EDKII_UFS_HOST_CONTROLLER_PROTOCOL  *This
  )
{
  (VOID)This;
  __asm__ volatile ("dsb sy" ::: "memory");
  return EFI_SUCCESS;
}

STATIC EFI_STATUS
ChUfsMmioReadWrite (
  IN     EDKII_UFS_HOST_CONTROLLER_PROTOCOL_WIDTH  Width,
  IN     UINT64                                    Offset,
  IN     UINTN                                     Count,
  IN OUT VOID                                      *Buffer,
  IN     BOOLEAN                                   Write
  )
{
  UINTN WidthBytes;
  if (Buffer == NULL || Offset >= CH_UFS_MMIO_SIZE) {
    return EFI_INVALID_PARAMETER;
  }
  switch (Width) {
    case EfiUfsHcWidthUint8:  WidthBytes = 1; break;
    case EfiUfsHcWidthUint16: WidthBytes = 2; break;
    case EfiUfsHcWidthUint32: WidthBytes = 4; break;
    case EfiUfsHcWidthUint64: WidthBytes = 8; break;
    default: return EFI_INVALID_PARAMETER;
  }
  if (Offset + Count * WidthBytes > CH_UFS_MMIO_SIZE) {
    return EFI_INVALID_PARAMETER;
  }
  //
  // Doorbell cache synchronization（设备验证序列）：doorbell 写前回写公共
  // 缓冲；pending 期间 doorbell 读出 0标志完成并失效公共缓冲。
  //
  if (Write && Width == EfiUfsHcWidthUint32 && Count == 1 &&
      (Offset == CH_HC_UTRLDBR || Offset == CH_HC_UTMLDBR)) {
    ChUfsSyncCommonBufs (TRUE);
    mChUfsDbrPending = TRUE;
  }
  for (UINTN I = 0; I < Count; ++I) {
    UINTN Addr = (UINTN)(CH_UFS_MMIO_BASE + Offset + I * WidthBytes);
    if (Write) {
      switch (Width) {
        case EfiUfsHcWidthUint8:  MmioWrite8  (Addr, ((UINT8 *)Buffer)[I]);  break;
        case EfiUfsHcWidthUint16: MmioWrite16 (Addr, ((UINT16 *)Buffer)[I]); break;
        case EfiUfsHcWidthUint32: MmioWrite32 (Addr, ((UINT32 *)Buffer)[I]); break;
        case EfiUfsHcWidthUint64: MmioWrite64 (Addr, ((UINT64 *)Buffer)[I]); break;
        default: return EFI_INVALID_PARAMETER;
      }
    } else {
      switch (Width) {
        case EfiUfsHcWidthUint8:  ((UINT8 *)Buffer)[I]  = MmioRead8  (Addr); break;
        case EfiUfsHcWidthUint16: ((UINT16 *)Buffer)[I] = MmioRead16 (Addr); break;
        case EfiUfsHcWidthUint32: ((UINT32 *)Buffer)[I] = MmioRead32 (Addr); break;
        case EfiUfsHcWidthUint64: ((UINT64 *)Buffer)[I] = MmioRead64 (Addr); break;
        default: return EFI_INVALID_PARAMETER;
      }
    }
  }
  if (!Write && Width == EfiUfsHcWidthUint32 && Count == 1 &&
      (Offset == CH_HC_UTRLDBR || Offset == CH_HC_UTMLDBR) &&
      (*(UINT32 *)Buffer) == 0 && mChUfsDbrPending) {
    mChUfsDbrPending = FALSE;
    ChUfsSyncCommonBufs (FALSE);
  }
  return EFI_SUCCESS;
}

STATIC EFI_STATUS EFIAPI
ChUfsMmioRead (
  IN     EDKII_UFS_HOST_CONTROLLER_PROTOCOL       *This,
  IN     EDKII_UFS_HOST_CONTROLLER_PROTOCOL_WIDTH Width,
  IN     UINT64                                   Offset,
  IN     UINTN                                    Count,
  IN OUT VOID                                     *Buffer
  )
{
  (VOID)This;
  return ChUfsMmioReadWrite (Width, Offset, Count, Buffer, FALSE);
}

STATIC EFI_STATUS EFIAPI
ChUfsMmioWrite (
  IN     EDKII_UFS_HOST_CONTROLLER_PROTOCOL       *This,
  IN     EDKII_UFS_HOST_CONTROLLER_PROTOCOL_WIDTH Width,
  IN     UINT64                                   Offset,
  IN     UINTN                                    Count,
  IN OUT VOID                                     *Buffer
  )
{
  (VOID)This;
  return ChUfsMmioReadWrite (Width, Offset, Count, Buffer, TRUE);
}

STATIC EDKII_UFS_HOST_CONTROLLER_PROTOCOL mChUfsHc = {
  ChUfsGetMmioBar,
  ChUfsAllocateBuffer,
  ChUfsFreeBuffer,
  ChUfsMap,
  ChUfsUnmap,
  ChUfsFlush,
  ChUfsMmioRead,
  ChUfsMmioWrite
};

//
// EDKII_UFS_HC_PLATFORM_PROTOCOL：SkipHceReenable/SkipLinkStartup=TRUE
// 保留 ABL 链路状态；PreLinkStartup 回调仅在线路实际休眠时退出 Hibern8。
//
STATIC EFI_STATUS EFIAPI
ChUfsPlatformCb (
  IN     EFI_HANDLE                            ControllerHandle,
  IN     EDKII_UFS_HC_PLATFORM_CALLBACK_PHASE  Phase,
  IN OUT VOID                                  *CallbackData
  )
{
  EDKII_UFS_HC_DRIVER_INTERFACE *Ifc = (EDKII_UFS_HC_DRIVER_INTERFACE *)CallbackData;
  (VOID)ControllerHandle;
  if (Phase == EdkiiUfsHcPreLinkStartup && Ifc != NULL && Ifc->UfsExecUicCommand != NULL) {
    UINT32 Hcs = MmioRead32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_HCS));
    if (MmioRead32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTRLRSR)) & 1U) {
      MmioWrite32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTRLRSR), 0);
    }
    if (MmioRead32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTMRLRSR)) & 1U) {
      MmioWrite32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTMRLRSR), 0);
    }
    if ((Hcs & BIT3) && !(Hcs & BIT1)) {
      EDKII_UIC_COMMAND Cmd;
      ZeroMem (&Cmd, sizeof (Cmd));
      Cmd.Opcode = 0x17; // DME_HIBERNATE_EXIT
      (VOID)Ifc->UfsExecUicCommand (Ifc, &Cmd);
    }
  }
  return EFI_SUCCESS;
}

STATIC EDKII_UFS_HC_PLATFORM_PROTOCOL mChUfsPlatform = {
  EDKII_UFS_HC_PLATFORM_PROTOCOL_VERSION,
  NULL,                             // OverrideHcInfo
  ChUfsPlatformCb,
  EdkiiUfsCardRefClkFreqObsolete,   // preserve ABL reference clock config
  TRUE,                             // SkipHceReenable
  TRUE                              // SkipLinkStartup
};

//
// One-shot raw UTP transfer（NOP OUT / 标准查询 / SSU 唤醒）。
// UTRD + 256B UCD 双页；设备验证序列原样移植。
//
STATIC EFI_STATUS
ChUfsRawOneShot (
  IN  CONST UINT8  *ReqUpiu,
  IN  UINTN        ReqLen,
  OUT UINT8        *RspUpiu,
  IN  UINTN        RspLen,
  IN  UINTN        TimeoutUs
  )
{
  EFI_PHYSICAL_ADDRESS BufPhys = 0;
  UINT32   *Utrd;
  UINT8    *Ucd;
  UINT64   UcdPhys;
  UINT32   Dbr = 1;

  if (ReqLen > 128 || RspLen > 256) {
    return EFI_INVALID_PARAMETER;
  }
  // iter3.46: use the driver-persistent buffer. Never AllocatePages here — this path
  //   runs from the EBS wrapper too, where the heap is being torn down (rm9 mInEbs guard).
  if (mChQBuf == 0) {
    return EFI_NOT_READY;
  }
  BufPhys = mChQBuf;
  Utrd    = (UINT32 *)(UINTN)BufPhys;
  Ucd     = (UINT8 *)(UINTN)(BufPhys + 0x1000);
  UcdPhys = BufPhys + 0x1000;
  ZeroMem (Utrd, 0x2000);

  Utrd[0] = (1U << 28) | (1U << 24);  // CT=1 (UFS Storage), DD=00 (NoData), I=1
  Utrd[2] = 0x0FU;
  Utrd[4] = (UINT32)(UcdPhys & 0xFFFFFFFFULL);
  Utrd[5] = (UINT32)(UcdPhys >> 32);
  Utrd[6] = ((128U / 4U) << 16) | (UINT32)(((RspLen + 7U) & ~7U) / 4U);
  Utrd[7] = 0;
  CopyMem (Ucd, ReqUpiu, ReqLen);
  WriteBackDataCacheRange (Utrd, 0x2000);

  MmioWrite32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTRLRSR), 0);
  MmioWrite32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTMRLRSR), 0);
  for (UINTN W = 0; W < 1000 && (MmioRead32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTRLRSR)) & 1U); ++W) {
    gBS->Stall (10);
  }
  MmioWrite32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_IS), 0xFFFFFFFFU);
  MmioWrite32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTRLBA),  (UINT32)(BufPhys & 0xFFFFFFFFULL));
  MmioWrite32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTRLBAU), (UINT32)(BufPhys >> 32));
  MmioWrite32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTRLRSR), 1);
  __asm__ volatile ("dsb sy" ::: "memory");
  MmioWrite32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTRLDBR), 1);

  for (UINTN Elapsed = 0; Elapsed < TimeoutUs; Elapsed += 100) {
    Dbr = MmioRead32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTRLDBR));
    if ((Dbr & 1U) == 0) {
      break;
    }
    gBS->Stall (100);
  }
  InvalidateDataCacheRange (Utrd, 0x2000);
  __asm__ volatile ("dsb sy" ::: "memory");

  MmioWrite32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTRLRSR), 0);
  if ((Dbr & 1U) != 0) {
    return EFI_TIMEOUT;
  }
  if ((Utrd[2] & 0xFFU) != 0) {
    return EFI_DEVICE_ERROR;
  }
  if (RspUpiu != NULL && RspLen > 0) {
    CopyMem (RspUpiu, Ucd + 128, RspLen);
  }
  return EFI_SUCCESS;
}

STATIC EFI_STATUS
ChUfsWakeFromPowerDown (
  VOID
  )
{
  UINT8 Req[32], Rsp[64];
  EFI_STATUS St;

  // 1. NOP OUT sanity check
  ZeroMem (Req, sizeof (Req));
  Req[3] = 1;
  St = ChUfsRawOneShot (Req, 32, Rsp, 32, 200000);
  if (EFI_ERROR (St) || Rsp[0] != 0x20) {
    return EFI_ERROR (St) ? St : EFI_DEVICE_ERROR;
  }

  // 2. Query bCurrentPowerMode (attr 0x02): 0x11=Active, 0x22=Sleep, 0x33=PowerDown
  ZeroMem (Req, sizeof (Req));
  Req[0]  = 0x16;  // QUERY_REQ
  Req[3]  = 2;
  Req[5]  = 0x01;  // STD_READ_REQ
  Req[12] = 0x03;  // READ_ATTR
  Req[13] = 0x02;  // bCurrentPowerMode
  St = ChUfsRawOneShot (Req, 32, Rsp, 32, 200000);
  if (EFI_ERROR (St) || Rsp[0] != 0x36 || Rsp[6] != 0x00) {
    return EFI_ERROR (St) ? St : EFI_DEVICE_ERROR;
  }
  if (Rsp[23] == 0x11) {
    return EFI_SUCCESS;  // already UFS-Active
  }

  // 3. Wake to UFS-Active via SCSI START STOP UNIT (PC=1) on WLUN 0xD0
  ZeroMem (Req, sizeof (Req));
  Req[0]  = 0x01;  // COMMAND UPIU
  Req[2]  = 0xD0;  // WLUN 0xD0
  Req[3]  = 3;
  Req[16] = 0x1B;  // START STOP UNIT
  Req[20] = 0x10;  // PowerCondition = Active
  St = ChUfsRawOneShot (Req, 32, Rsp, 64, 5000000);
  if (EFI_ERROR (St) || Rsp[0] != 0x21 || Rsp[6] != 0x00 || Rsp[7] != 0x00) {
    return EFI_ERROR (St) ? St : EFI_DEVICE_ERROR;
  }

  // 4. Confirm bCurrentPowerMode == 0x11
  ZeroMem (Req, sizeof (Req));
  Req[0]  = 0x16;
  Req[3]  = 4;
  Req[5]  = 0x01;
  Req[12] = 0x03;
  Req[13] = 0x02;
  St = ChUfsRawOneShot (Req, 32, Rsp, 32, 200000);
  if (EFI_ERROR (St) || Rsp[0] != 0x36 || Rsp[6] != 0x00 || Rsp[23] != 0x11) {
    return EFI_ERROR (St) ? St : EFI_DEVICE_ERROR;
  }
  return EFI_SUCCESS;
}

STATIC EFI_STATUS
ChUfsSetupSmmuBypass (
  VOID
  )
{
  UINT32 Id0      = MmioRead32 ((UINTN)(CH_SMMU_GR0_BASE + 0x20));
  UINT32 Id1      = MmioRead32 ((UINTN)(CH_SMMU_GR0_BASE + 0x24));
  UINT32 NumSmrg  = Id0 & 0xFFU;
  UINT32 NumCb    = Id1 & 0xFFU;
  UINT32 PageSh   = (Id1 & BIT31) ? 16U : 12U;
  UINT32 NumPages = 1U << (((Id1 >> 28) & 7U) + 1U);
  UINT64 Gr1      = CH_SMMU_GR0_BASE + (1ULL << PageSh);
  UINT64 CbBase   = CH_SMMU_GR0_BASE + ((UINT64)NumPages << PageSh);

  if (NumSmrg == 0 || NumCb == 0) {
    return EFI_UNSUPPORTED;
  }

  // Never disturb an existing SMR that already covers UFS SID 0x60
  // (Display MDSS SMR[4] lives here — must stay untouched).
  for (UINT32 I = 0; I < NumSmrg && I < 128; ++I) {
    UINT32 Smr = MmioRead32 ((UINTN)(CH_SMMU_GR0_BASE + 0x800 + 4 * I));
    UINT32 Sid, Mask;
    if (!(Smr & BIT31)) {
      continue;
    }
    Sid  = Smr & 0x7FFFU;
    Mask = (Smr >> 16) & 0x7FFFU;
    if ((CH_UFS_SMMU_SID & ~Mask) == (Sid & ~Mask)) {
      return EFI_SUCCESS;
    }
  }

  // Highest unused SMR slot（SM8650 实测空闲 slot 106）。
  UINT32 Slot = 0xFFFFFFFFU;
  for (INT32 I = (INT32)NumSmrg - 1; I >= 0; --I) {
    if ((MmioRead32 ((UINTN)(CH_SMMU_GR0_BASE + 0x800 + 4 * (UINT32)I)) & BIT31) == 0) {
      Slot = (UINT32)I;
      break;
    }
  }
  if (Slot == 0xFFFFFFFFU) {
    return EFI_OUT_OF_RESOURCES;
  }

  mChUfsSmmuSlot  = Slot;
  mChUfsSavedSmr  = MmioRead32 ((UINTN)(CH_SMMU_GR0_BASE + 0x800 + 4 * Slot));
  mChUfsSavedS2cr = MmioRead32 ((UINTN)(CH_SMMU_GR0_BASE + 0xC00 + 4 * Slot));

  // S2CR_TYPE_BYPASS 直写优先；失败回退 Qualcomm bypass_quirk CB 路径。
  // iter3.61: 二次尝试 ARM SMMU v2 布局（qsmmu-v500 GR0 为 v2 寄存器：
  //   S2CR Type[1:0]，0b01=bypass；iter3.51 按 v3 布局写 [17:16] 被拒）。
  //   真 bypass 才能活到 Windows：PE wim 无 smmu.sys，交班 S2CR 原样继承，
  //   storufs 直连物理 DMA 不再依赖 CB70 quirk 语义。
  BOOLEAN  BypassOk = FALSE;
  MmioWrite32 ((UINTN)(CH_SMMU_GR0_BASE + 0xC00 + 4 * Slot), (1U << 16) | 0xFFU);
  if (((MmioRead32 ((UINTN)(CH_SMMU_GR0_BASE + 0xC00 + 4 * Slot)) >> 16) & 3U) == 1U) {
    BypassOk = TRUE;
    DEBUG ((DEBUG_ERROR, "CaiHongUfsHc: SMMU bypass via [17:16] layout slot %u\n", Slot));
  } else {
    MmioWrite32 ((UINTN)(CH_SMMU_GR0_BASE + 0xC00 + 4 * Slot), 0x1U);
    if ((MmioRead32 ((UINTN)(CH_SMMU_GR0_BASE + 0xC00 + 4 * Slot)) & 3U) == 1U) {
      BypassOk = TRUE;
      DEBUG ((DEBUG_ERROR, "CaiHongUfsHc: SMMU bypass via v2 [1:0] layout slot %u\n", Slot));
    }
  }
  if (BypassOk) {
    MmioWrite32 ((UINTN)(CH_SMMU_GR0_BASE + 0x800 + 4 * Slot), BIT31 | CH_UFS_SMMU_SID);
  } else {
    UINT32 Cb = NumCb - 1U;
    MmioWrite32 ((UINTN)(CbBase + ((UINT64)Cb << PageSh)), 0);              // CB_SCTLR = 0 (M=0 bypass)
    MmioWrite32 ((UINTN)(Gr1 + 4 * Cb), (1U << 16) | (0xFU << 12));          // S1_TRANS_S2_BYPASS | WB
    MmioWrite32 ((UINTN)(CH_SMMU_GR0_BASE + 0xC00 + 4 * Slot), Cb);
    MmioWrite32 ((UINTN)(CH_SMMU_GR0_BASE + 0x800 + 4 * Slot), BIT31 | CH_UFS_SMMU_SID);
  }
  __asm__ volatile ("dsb sy\n isb" ::: "memory");
  mChUfsSmmuModified = TRUE;
  return EFI_SUCCESS;
}

STATIC VOID
ChUfsQuiesceHardware (
  VOID
  )
{
  if (!mChUfsInitialized) {
    return;
  }
  mChUfsInitialized = FALSE;

  // 1. Drain active doorbells; stop transfer/task lists before memory reclaim.
  if ((MmioRead32 ((UINTN)CH_GCC_UFS_GDSC) & BIT31) != 0 &&
      (MmioRead32 ((UINTN)CH_GCC_UFS_AHB_CBCR) & BIT31) == 0) {
    for (UINTN W = 0; W < 2000; ++W) {
      UINT32 D1 = MmioRead32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTRLDBR));
      UINT32 D2 = MmioRead32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTMLDBR));
      if (D1 == 0 && D2 == 0) {
        break;
      }
      for (volatile UINTN Spin = 0; Spin < 500; ++Spin) {}
    }
    MmioWrite32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTRLRSR), 0);
    MmioWrite32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_UTMRLRSR), 0);
    MmioWrite32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_IE), 0);
    MmioWrite32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_IS), 0xFFFFFFFFU);
    __asm__ volatile ("dsb sy" ::: "memory");
  }

  // 2. Disconnect the apps_smmu UFS SMR (restore saved values).
  //    NEVER write 0 back to CBAR[Cb]: Qualcomm HYP traps EL1 Stage-2 CBAR
  //    writes with a Synchronous External Abort. SMR VALID=0 already
  //    disconnects the (idle, SCTLR=0) CB.
  if (mChUfsSmmuModified) {
    MmioWrite32 ((UINTN)(CH_SMMU_GR0_BASE + 0x800 + 4 * mChUfsSmmuSlot), mChUfsSavedSmr);
    MmioWrite32 ((UINTN)(CH_SMMU_GR0_BASE + 0xC00 + 4 * mChUfsSmmuSlot), mChUfsSavedS2cr);
    __asm__ volatile ("dsb sy\n isb" ::: "memory");
    mChUfsSmmuModified = FALSE;
  }

  // 3. Restore GCC AHB HW_CTL.
  if (mChUfsAhbModified) {
    MmioWrite32 ((UINTN)CH_GCC_UFS_AHB_CBCR, mChUfsSavedAhb & 0x3U);
    __asm__ volatile ("dsb sy" ::: "memory");
    mChUfsAhbModified = FALSE;
  }
}

STATIC EFI_STATUS ChUfsQueryFlag (IN UINT8 Idn, IN UINT8 Opcode, IN UINT8 LunSel, OUT UINT8 *Val);
STATIC VOID ChUfsGhWdtPing (VOID);

//
// iter3.48: EBS handling via the standard EVT_SIGNAL_EXIT_BOOT_SERVICES callback (NOT a
//   gBS->ExitBootServices pointer-wrap, which can fault under Mu boot-services-table protection).
//   Runs while boot services + the UFS controller are still live. (a) optional fPowerOnWPEn on
//   CH_UFS_WP_LUN_MASK LUNs (default 0 = none; SanPolicy=4 is the primary guard); (b) Gunyah
//   watchdog PING (hung Windows -> resets to Android = safe). Then quiesce the controller.
//
STATIC VOID EFIAPI
ChUfsOnExitBootServices (
  IN EFI_EVENT Event,
  IN VOID      *Context
  )
{
  (VOID)Event; (VOID)Context;

  if (CH_UFS_WP_LUN_MASK != 0) {
    UINT8  V;
    for (UINT8 Lun = 0; Lun < 6; ++Lun) {
      if ((CH_UFS_WP_LUN_MASK & (1U << Lun)) == 0) {
        continue;
      }
      EFI_STATUS Q = ChUfsQueryFlag (3, 6, Lun, &V);
      (VOID)Q; (VOID)V;
      DEBUG ((DEBUG_ERROR, "CaiHongUfsHc: EBS SET fPowerOnWPEn LUN%u %r\n", Lun, Q));
    }
  } else {
    DEBUG ((DEBUG_ERROR, "CaiHongUfsHc: EBS WP mask=0 (no LUN locked); SanPolicy=4 primary guard\n"));
  }

  // iter3.54 (full-Windows 900E fix): do NOT quiesce the UFS controller at EBS.
  //   Windows' inbox storufs takes over the controller UEFI left running (rm9 MuChain
  //   likewise never touches UTRLRSR/IE/SMMU at EBS). Disabling UTRLRSR/IE and restoring
  //   the SMMU SMR here made storufs hang right after the spinner -> watchdog bite -> 900E.
  //   ChUfsQuiesceHardware() is still used on init-failure paths only.
  // iter3.57: REMOVED the EBS GH_WDT_CONTROL(0x86000005, Arg1=2) disable call.
  //   Every boot with the new EBS (even PE without UFS0/storufs) froze at the spinner and
  //   no runtime log/ntbtlog was ever written -> the SMC likely never returned from EL3,
  //   hanging ExitBootServices. b4ffd07 (PING only) never hung. Keep only the proven
  //   GH_WDT_PING (0x86000007) for now; find a non-hanging way to stop the watchdog later.
  //
  // iter3.60 (full-Windows handoff): TB321FU (working SM8650) leaves GCC_UFS_AHB_CBCR =
  //   0x80000003 (HW control restored) at handoff, but ChUfsStart switched it to SW
  //   control ((Ahb & ~BIT1) | BIT0) and the iter3.54 no-quiesce EBS never writes it back
  //   -> our handoff shows 0x1 (probe v1.0.0.10, #107 PE). Restore the saved ABL value at
  //   EBS (clock keeps running, domain returns to HW control). SMMU CB70 quirk is left
  //   as-is (SCTLR=0 -> identity, matches effective TB behavior). This is the only delta.
  if (mChUfsAhbModified) {
    MmioWrite32 ((UINTN)CH_GCC_UFS_AHB_CBCR, mChUfsSavedAhb);
    __asm__ volatile ("dsb sy" ::: "memory");
    DEBUG ((DEBUG_ERROR, "CaiHongUfsHc: EBS restore AHB CBCR=0x%x\n", mChUfsSavedAhb));
    mChUfsAhbModified = FALSE;
  }

  ChUfsGhWdtPing ();
}

//
// iter3.46: UFS QUERY FLAG (read/set) via the persistent one-shot buffer.
//   rm9-verified byte layout (0Re0-8192/rm9-windows-arm64 MuChain.c:863). SET_FLAG has no value
//   byte (set == 1). Response flag value at Rsp[23] (== our wake path's bCurrentPowerMode offset).
//
STATIC EFI_STATUS
ChUfsQueryFlag (
  IN  UINT8  Idn,        // 3 = fPowerOnWPEn
  IN  UINT8  Opcode,     // 5 = READ_FLAG, 6 = SET_FLAG
  IN  UINT8  LunSel,     // UNIT descriptor selector = LUN index
  OUT UINT8  *Val        // may be NULL
  )
{
  UINT8       Req[32];
  UINT8       Rsp[64];
  EFI_STATUS  St;

  ZeroMem (Req, sizeof (Req));
  Req[0]  = 0x16;                          // QUERY_REQ UPIU
  Req[3]  = 0x5A;                          // task tag
  Req[5]  = (Opcode == 5) ? 0x01 : 0x81;   // standard read / write request
  Req[12] = Opcode;                        // query function
  Req[13] = Idn;                           // IDN
  Req[14] = LunSel;                        // selector = LUN
  Req[15] = 0x01;                          // length = 1
  St = ChUfsRawOneShot (Req, 32, Rsp, 64, 3000000);
  if (!EFI_ERROR (St) && Val != NULL) {
    *Val = Rsp[23];
  }
  return St;
}

//
// iter3.46: Gunyah hypervisor watchdog keep-alive via AArch64 SMC (rm9 LONGRUN path). Raw `smc #0`
//   (no ArmSmcLib dependency, matching this file's inline-asm style). Best-effort: if the platform
//   exposes no GH_WDT the SMC just returns an error in x0 and nothing else changes.
//   GH_WDT_PING function ID = 0x86000007 (x0).
//
STATIC VOID
ChUfsGhWdtPing (
  VOID
  )
{
  UINT64  X0 = 0x86000007ULL;   // GH_WDT_PING
  UINT64  X1 = 0;
  UINT64  X2 = 0;
  UINT64  X3 = 0;
  __asm__ volatile ("smc #0" : "+r" (X0), "+r" (X1), "+r" (X2), "+r" (X3) : : "memory");
  DEBUG ((DEBUG_ERROR, "CaiHongUfsHc: GH_WDT_PING ret=0x%lx\n", X0));
}

STATIC EFI_STATUS
ChUfsStart (
  OUT EFI_HANDLE *UfsControllerHandle
  )
{
  EFI_STATUS Status;
  UINT32 Gdsc, Ahb, Hce, Hcs;
  EFI_HANDLE Handle = NULL;

  if (UfsControllerHandle == NULL) {
    return EFI_INVALID_PARAMETER;
  }

  // 1. UFS GDSC must be on (ABL left it on); unhide the AHB clock if HW_CTL halted.
  Gdsc = MmioRead32 ((UINTN)CH_GCC_UFS_GDSC);
  if ((Gdsc & BIT31) == 0) {
    return EFI_NOT_READY;
  }
  Ahb = MmioRead32 ((UINTN)CH_GCC_UFS_AHB_CBCR);
  mChUfsSavedAhb = Ahb;
  if ((Ahb & BIT31) != 0 && (Ahb & BIT1) != 0) {
    MmioWrite32 ((UINTN)CH_GCC_UFS_AHB_CBCR, (Ahb & ~BIT1) | BIT0);
    mChUfsAhbModified = TRUE;
    for (UINTN T = 0; T < 100; ++T) {
      Ahb = MmioRead32 ((UINTN)CH_GCC_UFS_AHB_CBCR);
      if ((Ahb & BIT31) == 0) {
        break;
      }
      gBS->Stall (10);
    }
  }
  if ((Ahb & BIT31) != 0) {
    return EFI_NOT_READY;
  }

  // 2. Controller must be enabled and ready (ABL left it so).
  Hce = MmioRead32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_HCE));
  Hcs = MmioRead32 ((UINTN)(CH_UFS_MMIO_BASE + CH_HC_HCS));
  if ((Hce & BIT0) == 0 || (Hcs & BIT0) == 0) {
    return EFI_NOT_READY;
  }

  // 3. apps_smmu bypass for UFS SID 0x60 (identity DMA addressing).
  Status = ChUfsSetupSmmuBypass ();
  if (EFI_ERROR (Status)) {
    return Status;
  }
  mChUfsInitialized = TRUE;

  // iter3.46: allocate the driver-persistent one-shot UPIU buffer now (below 4GB, never freed),
  //   so both the wake sequence and the EBS WP query can issue UPIUs without heap allocation.
  if (mChQBuf == 0) {
    EFI_PHYSICAL_ADDRESS Qa = 0;
    if (!EFI_ERROR (ChUfsAllocBelow4G (EfiBootServicesData, 2, &Qa))) {
      mChQBuf = Qa;
      ZeroMem ((VOID *)(UINTN)mChQBuf, 0x2000);
    }
  }

  // 4. Quiesce before any OS runs.
  Status = gBS->CreateEvent (
                  EVT_SIGNAL_EXIT_BOOT_SERVICES,
                  TPL_NOTIFY,
                  ChUfsOnExitBootServices,
                  NULL,
                  &mChUfsEbsEvent
                  );
  if (EFI_ERROR (Status)) {
    ChUfsQuiesceHardware ();
    return Status;
  }

  // 5. Wake the UFS device from ABL's PowerDown (0x33) to Active (0x11).
  Status = ChUfsWakeFromPowerDown ();
  if (EFI_ERROR (Status)) {
    ChUfsQuiesceHardware ();
    return Status;
  }

  // 6. Publish HC + platform protocols + controller device path, then connect
  //    (UfsPassThruDxe binds via gEdkiiUfsHostControllerProtocolGuid).
  Status = gBS->InstallMultipleProtocolInterfaces (
                  &Handle,
                  &gEfiDevicePathProtocolGuid,             &mChUfsDp,
                  &gEdkiiUfsHostControllerProtocolGuid,    &mChUfsHc,
                  &gEdkiiUfsHcPlatformProtocolGuid,        &mChUfsPlatform,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    ChUfsQuiesceHardware ();
    return Status;
  }

  // run#40 真机裁决：APRIORI 顺序里 UfsPassThruDxe 在适配器**之后**派发，
  // 此刻 ConnectController 必返 EFI_NOT_FOUND（尚无驱动可绑）——旧实现
  // 将其视为失败并 quiesce（SMMU bypass 拆除 + AHB 恢复），但协议已安装
  // 在句柄上，后续 DxeCore/Bds ConnectAll 绑定时会拿到已拆毁的硬件态。
  // 正确语义：NOT_FOUND = 正常时序，控制器保持在线（唤醒链已活体走通：
  // GDSC/AHB/HCE/HCS/SMMU bypass/NOP/查询/SSU/复核全过），绑定由
  // CoreAllDriversConnected 与 Bds ConnectAll 完成（上游平台同模式）。
  Status = gBS->ConnectController (Handle, NULL, NULL, TRUE);
  if (EFI_ERROR (Status) && (Status != EFI_NOT_FOUND)) {
    ChUfsQuiesceHardware ();
    return Status;
  }

  *UfsControllerHandle = Handle;
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
CaiHongUfsHcEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS Status;
  EFI_HANDLE ControllerHandle = NULL;
  (VOID)ImageHandle; (VOID)SystemTable;

  Status = ChUfsStart (&ControllerHandle);
  DEBUG ((DEBUG_ERROR, "CaiHongUfsHc: start %r (handle 0x%p)\n", Status, ControllerHandle));
  return EFI_SUCCESS;
}
