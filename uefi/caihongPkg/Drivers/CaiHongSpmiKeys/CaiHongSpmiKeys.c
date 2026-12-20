/*
 * Copyright (c) 2026, caihong-woa project. All rights reserved.
 *
 * SPDX-License-Identifier: BSD-2-Clause-Patent
 *
 * caihong（OnePlus Pad Pro / SM8650 / pineapple）开源 SPMI observer 按键
 * 驱动 —— 阶段 2 批 2 输入解锁（设备无关编写，真机 bring-up 验证）。
 *
 * 定位：开机即用的最小输入通道。PMIC 仲裁器 v2 的 observer 通道对 EL1
 *   只读暴露 PMIC 寄存器（每 APID 一条 32 字节通道），本驱动只发一字节
 *   EXT_READL 命令读取 PMK8550 PON / PM8550 GPIO6 的 RT_STS——零 PMIC
 *   写、零 IRQ/时钟/仲裁器初始化（与 1C 只读纪律兼容的 bring-up 输入）。
 *
 * 寄存器/行为事实来源（同设备 conasg/pad2-os Pad2Keys.c，GPL 源码仅作
 *   事实引用，本实现为 BSD 新写；其派生自 SunUEFI EarlyKeys.c）：
 *   - 仲裁器：ARB_CORE 0x0C400000（version@0 = 0x7xxxxxxx，APID 数@4
 *     低 11 位）、ARB_CFG 0x0C42D000（owner@4*I 低 3 位 == 0 为 AP）、
 *     ARB_OBS 0x0C440000（通道 = 0x20*APID；命令字 (1<<27)|((addr&0xFF)<<4)；
 *     状态 @+8 bit0 done / bits1-3 error；数据 @+0x18）；
 *   - APID 搜索：ARB_CORE+0x2000+4*I 的 PPID 映射 ((Map>>8)&0xFFF) 匹配
 *     目标 PPID 且 ARB_CFG+4*I owner==0；
 *   - 按键（caihong 极性，pad2 设备实测）：
 *       PMK8550 PON   SID 0 / PPID 0x013 / RT_STS 0x1310：bit7 KPDPWR（电源）
 *                                                          bit6 RESIN（音量上）
 *       PM8550  GPIO6 SID 1 / PPID 0x18D / RT_STS 0x8D10：bit0 低有效（音量下）
 *
 * 输出：EFI_SIMPLE_TEXT_INPUT_PROTOCOL（poll 式，100ms 定时器采样，
 *   上升沿入队，释放前不重复）：
 *   电源  -> Unicode 0x0D（确认/Enter）
 *   音量上 -> SCAN_UP；音量下 -> SCAN_DOWN
 *   消费方：阶段 2 自绘菜单（LocateProtocol 直取）；控制台聚合走 Bds
 *   ConnectAll（与 SimpleTextInOutSerial 同模式，best-effort）。
 *
 * 风险与纪律：SPMI 仲裁器 MMIO 在 DXE 阶段的可访问性为本驱动首读
 *   （ARB_CORE version）——若真机在驱动派发处同步外部异常（SPMI XPU
 *   fault 类，shawude S3910 前例），即按双证纪律移除（halt 即证据）。
 *   MemoryMapLib 已补 SPMI_ARB_CORE/CFG/OBS 三行（dt-live）保证映射。
 */

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/DevicePathLib.h>
#include <Library/IoLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/UefiDriverEntryPoint.h>
#include <Protocol/DevicePath.h>
#include <Protocol/SimpleTextIn.h>

#define CH_ARB_CORE       0x0C400000ULL
#define CH_ARB_CFG        0x0C42D000ULL
#define CH_ARB_OBS        0x0C440000ULL
#define CH_PPID_PON       0x013U      // PMK8550 PON (SID 0)
#define CH_PPID_GPIO6     0x18DU      // PM8550 GPIO6 (SID 1)
#define CH_KEYS_QUEUE     4
#define CH_KEYS_POLL_MS   100

// 采样位图：bit0 电源 / bit1 音量上 / bit2 音量下
STATIC UINT8  mChKeysLast = 0;
STATIC BOOLEAN mChKeysOk = FALSE;
STATIC UINT16 mChPonApid = 0;
STATIC UINT16 mChGpioApid = 0;

STATIC EFI_INPUT_KEY mChKeyQueue[CH_KEYS_QUEUE];
STATIC UINTN mChKeyHead = 0;
STATIC UINTN mChKeyTail = 0;
STATIC UINTN mChKeyCount = 0;
STATIC EFI_EVENT mChKeysWaitEvent = NULL;
STATIC EFI_EVENT mChKeysTimerEvent = NULL;
STATIC EFI_SIMPLE_TEXT_INPUT_PROTOCOL mChKeysConIn = {
  NULL,   // Reset (bound below)
  NULL    // ReadKeyStroke (bound below)
};

STATIC
VOID
ChKeysPush (
  IN EFI_INPUT_KEY *Key
  )
{
  if (mChKeyCount >= CH_KEYS_QUEUE) {
    return;
  }
  mChKeyQueue[mChKeyTail] = *Key;
  mChKeyTail = (mChKeyTail + 1) % CH_KEYS_QUEUE;
  mChKeyCount++;
  if (mChKeysWaitEvent != NULL) {
    gBS->SignalEvent (mChKeysWaitEvent);
  }
}

//
// Observer 通道一字节 EXT_READL：写命令字一次，轮询状态（done/err），
// 读出数据。超时 ~1s（100us × 10000）。零 PMIC 写。
//
STATIC
BOOLEAN
ChKeysReadByte (
  IN  UINT16  Apid,
  IN  UINT16  Addr,
  OUT UINT8   *Value
  )
{
  UINT64 Channel = CH_ARB_OBS + 0x20ULL * Apid;
  UINT32 Command = (1U << 27) | ((UINT32)(Addr & 0xFFU) << 4);
  if (Apid >= 1024) {
    return FALSE;
  }
  MmioWrite32 ((UINTN)Channel, Command);
  for (UINTN Spin = 0; Spin < 10000; ++Spin) {
    UINT32 State = MmioRead32 ((UINTN)(Channel + 8));
    if (State & 1U) {
      if (State & 0xEU) {
        return FALSE;
      }
      *Value = (UINT8)MmioRead32 ((UINTN)(Channel + 0x18));
      return TRUE;
    }
    gBS->Stall (100);
  }
  return FALSE;
}

//
// APID 搜索：PPID 映射匹配且 owner == 0（AP）。
//
STATIC
BOOLEAN
ChKeysFindApid (
  IN  UINT16  Ppid,
  OUT UINT16  *Apid
  )
{
  UINT32 Version = MmioRead32 ((UINTN)CH_ARB_CORE);
  UINT32 Count   = MmioRead32 ((UINTN)(CH_ARB_CORE + 4)) & 0x7FFU;
  if (Version < 0x70000000U || Version >= 0x80000000U || Count == 0 || Count > 1024) {
    return FALSE;
  }
  for (UINT16 I = 0; I < (UINT16)Count; ++I) {
    UINT32 Map = MmioRead32 ((UINTN)(CH_ARB_CORE + 0x2000 + 4 * I));
    UINT32 Owner;
    if (Map == 0 || ((Map >> 8) & 0xFFFU) != Ppid) {
      continue;
    }
    Owner = MmioRead32 ((UINTN)(CH_ARB_CFG + 4 * I));
    if ((Owner & 7U) == 0) {
      *Apid = I;
      return TRUE;
    }
  }
  return FALSE;
}

//
// 100ms 采样：上升沿入队（电源=0x0D 确认；RESIN=上；GPIO6 低有效=下）。
//
STATIC
VOID
EFIAPI
ChKeysTimerCallback (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  UINT8 Pon, Gpio, Now;
  EFI_INPUT_KEY Key;
  (VOID)Event; (VOID)Context;

  if (!mChKeysOk) {
    return;
  }
  if (!ChKeysReadByte (mChPonApid, 0x1310, &Pon) ||
      !ChKeysReadByte (mChGpioApid, 0x8D10, &Gpio)) {
    return;
  }

  Now = 0;
  if ((Pon & 0x80U) != 0) {
    Now |= 0x01;  // KPDPWR (power)
  }
  if ((Pon & 0x40U) != 0) {
    Now |= 0x02;  // RESIN = volume up (caihong polarity)
  }
  if ((Gpio & 0x01U) == 0) {
    Now |= 0x04;  // GPIO6 active-low = volume down
  }

  // 每次推送前清零：EFI_INPUT_KEY 两字段互斥，否则音量键事件会残留
  // 电源键的 UnicodeChar=0x000D（消费者先解释 UnicodeChar）。
  if ((Now & 0x01U) != 0 && (mChKeysLast & 0x01U) == 0) {
    ZeroMem (&Key, sizeof (Key));
    Key.UnicodeChar = (CHAR16)0x000D;  // power = confirm/enter
    ChKeysPush (&Key);
  }
  if ((Now & 0x02U) != 0 && (mChKeysLast & 0x02U) == 0) {
    ZeroMem (&Key, sizeof (Key));
    Key.ScanCode = SCAN_UP;
    ChKeysPush (&Key);
  }
  if ((Now & 0x04U) != 0 && (mChKeysLast & 0x04U) == 0) {
    ZeroMem (&Key, sizeof (Key));
    Key.ScanCode = SCAN_DOWN;
    ChKeysPush (&Key);
  }
  mChKeysLast = Now;
}

// WaitForKey 通知桩：UEFI 规范规定 EVT_NOTIFY_WAIT 事件 NotifyFunction
// 为 NULL 即 EFI_INVALID_PARAMETER（run#40 真机 start Invalid Parameter
// 唯一根因）。真实唤醒由 ChKeysPush 的 SignalEvent 完成，桩本身无动作。
STATIC
VOID
EFIAPI
ChKeysWaitNotify (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  (VOID)Event; (VOID)Context;
}

STATIC
EFI_STATUS
EFIAPI
ChKeysReset (
  IN EFI_SIMPLE_TEXT_INPUT_PROTOCOL  *This,
  IN BOOLEAN                          ExtendedVerification
  )
{
  (VOID)This; (VOID)ExtendedVerification;
  mChKeyHead = 0;
  mChKeyTail = 0;
  mChKeyCount = 0;
  mChKeysLast = 0;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
ChKeysReadKeyStroke (
  IN  EFI_SIMPLE_TEXT_INPUT_PROTOCOL  *This,
  OUT EFI_INPUT_KEY                   *Key
  )
{
  (VOID)This;
  if (mChKeyCount == 0) {
    return EFI_NOT_READY;
  }
  *Key = mChKeyQueue[mChKeyHead];
  mChKeyHead = (mChKeyHead + 1) % CH_KEYS_QUEUE;
  mChKeyCount--;
  return EFI_SUCCESS;
}

//
// 虚拟输入设备路径（caihong 本地标识 GUID，项目自生成——非任何厂商
// 官方 GUID；控制台聚合 best-effort，阶段 2 菜单经 LocateProtocol
// 直取本协议，不依赖控制台变量）。
//
STATIC struct {
  VENDOR_DEVICE_PATH        Vendor;
  EFI_DEVICE_PATH_PROTOCOL  End;
} mChKeysDp = {
  {
    { HARDWARE_DEVICE_PATH, HW_VENDOR_DP, { sizeof (VENDOR_DEVICE_PATH), 0 } },
    { 0x1a2b3c4d, 0x5e6f, 0x4a7b, { 0x8c, 0x9d, 0x0e, 0x1f, 0x2a, 0x3b, 0x4c, 0x5d } }
  },
  { END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE, { sizeof (EFI_DEVICE_PATH_PROTOCOL), 0 } }
};

STATIC
EFI_STATUS
ChKeysStart (
  VOID
  )
{
  EFI_STATUS Status;
  EFI_HANDLE Handle = NULL;
  BOOLEAN PonFound, GpioFound;

  // 首读即探针：ARB_CORE version/registers 在 DXE 阶段的可访问性。
  PonFound = ChKeysFindApid (CH_PPID_PON, &mChPonApid);
  GpioFound = ChKeysFindApid (CH_PPID_GPIO6, &mChGpioApid);
  if (!PonFound || !GpioFound) {
    DEBUG ((DEBUG_ERROR, "CaiHongSpmiKeys: APID search failed (pon=%d gpio=%d)\n", PonFound, GpioFound));
    return EFI_NOT_FOUND;
  }
  mChKeysOk = TRUE;
  DEBUG ((DEBUG_ERROR, "CaiHongSpmiKeys: PON APID=%u GPIO6 APID=%u\n", mChPonApid, mChGpioApid));

  // Wait event（ReadKeyStroke 阻塞语义）：无回调——有键入队时由
  // ChKeysPush SignalEvent 触发。
  Status = gBS->CreateEvent (
                  EVT_NOTIFY_WAIT,
                  TPL_CALLBACK,
                  ChKeysWaitNotify,
                  NULL,
                  &mChKeysWaitEvent
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = gBS->CreateEvent (
                  EVT_TIMER | EVT_NOTIFY_SIGNAL,
                  TPL_CALLBACK,
                  (EFI_EVENT_NOTIFY)ChKeysTimerCallback,
                  NULL,
                  &mChKeysTimerEvent
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }
  Status = gBS->SetTimer (
                  mChKeysTimerEvent,
                  TimerPeriodic,
                  (UINT64)CH_KEYS_POLL_MS * 10000ULL   // 100ns 单位：1ms = 10000
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  mChKeysConIn.Reset = ChKeysReset;
  mChKeysConIn.ReadKeyStroke = ChKeysReadKeyStroke;
  mChKeysConIn.WaitForKey = mChKeysWaitEvent;

  // 虚拟输入设备：本地标识设备路径 + SimpleTextIn，安装于新句柄。
  // GUID 变量名 = gEfiSimpleTextInProtocolGuid（SimpleTextIn.h 声明；
  // 与协议类型名 EFI_SIMPLE_TEXT_INPUT_PROTOCOL 不同名，勿混）。
  Status = gBS->InstallMultipleProtocolInterfaces (
                  &Handle,
                  &gEfiDevicePathProtocolGuid,      &mChKeysDp,
                  &gEfiSimpleTextInProtocolGuid,    &mChKeysConIn,
                  NULL
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }
  (VOID)gBS->ConnectController (Handle, NULL, NULL, TRUE);
  return EFI_SUCCESS;
}

// 注：无 ChKeysStop——UEFI_DRIVER 无 unload 绑定，定时器/等待事件随驱动
//   终身（固件退出即销毁），无需关闭路径（run#37 -Werror,-Wunused-function
//   裁决：保留即死代码，删除）。

EFI_STATUS
EFIAPI
CaiHongSpmiKeysEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS Status;
  (VOID)ImageHandle; (VOID)SystemTable;

  Status = ChKeysStart ();
  if (EFI_ERROR (Status)) {
    // 探针失败 = SPMI 仲裁器 DXE 不可访问（XPU 类）——驱动惰性，
    // 不影响巡游（诊断页不依赖输入）；halt 风险已由首读探针承担。
    DEBUG ((DEBUG_ERROR, "CaiHongSpmiKeys: start %r\n", Status));
    return EFI_SUCCESS;
  }
  return EFI_SUCCESS;
}
