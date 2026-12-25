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
 * 输出：
 *   - EFI_SIMPLE_TEXT_INPUT_PROTOCOL（poll 式，100ms 定时器采样，上升
 *     沿入队，释放前不重复）：电源 -> Unicode 0x0D（确认/Enter）；
 *     音量上 -> SCAN_UP；音量下 -> SCAN_DOWN。
 *   - R3 菜单线（批 #102，2026-12-24）增量——输入集成闭合（设计稿 §7）：
 *     1) 设备路径改绑 KeypadDevicePath（厂商 GUID 硬件节点
 *        D7F58A0E-BED2-4B5A-BB43-8AB2-3DD0E2B0，与 Silicium
 *        BootDevices.h 同值）——stock BeforeConsole 写的 ConIn 变量
 *        从此解析到本驱动句柄，闭合 live "[Bds] Connect ConIn failed"；
 *     2) 同句柄加装 EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL（STIEx）——
 *        菜单内导航（BootManagerMenuApp 用 ConIn 2.0 API，SimpleTextIn
 *        保留）+ stock KeyCallback RegisterKeyNotify(SCAN_UP) 进菜单
 *        窗口（R1 评估 §6 键路径全链）；
 *     3) 按键入队时信令 gConnectConInEventGuid（MdeModulePkg
 *        Guid/ConnectConInEvent.h，db4e8151-…）——lazy ConIn
 *        on-demand 连接触发（PcdConInConnectOnDemand=TRUE 拍板①）；
 *     4) STIEx RegisterKeyNotify 维护通知列表（精确匹配语义：注册
 *        {CHAR_NULL, SCAN_UP, 状态掩码全 0} 只匹配音量上；EDK2 完整
 *        Toggle/Shift 掩码语义首版不实现，注释留档）。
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
#include <Protocol/SimpleTextInEx.h>
#include <Guid/ConnectConInEvent.h>

#define CH_ARB_CORE       0x0C400000ULL
#define CH_ARB_CFG        0x0C42D000ULL
#define CH_ARB_OBS        0x0C440000ULL
#define CH_PPID_PON       0x013U      // PMK8550 PON (SID 0)
#define CH_PPID_GPIO6     0x18DU      // PM8550 GPIO6 (SID 1)
#define CH_KEYS_QUEUE     8
#define CH_KEYS_POLL_MS   100
#define CH_KEYS_NOTIFY_MAX 4          // STIEx 通知槽（stock KeyCallback 占 1）

// 采样位图：bit0 电源 / bit1 音量上 / bit2 音量下
STATIC UINT8  mChKeysLast = 0;    // 上一拍“已确认”状态（边沿基准）
STATIC UINT8  mChKeysPrev = 0;    // 上一拍原始采样（去抖机）
STATIC UINT8  mChKeysSame = 0;    // 连续一致计数（2-of-2 去抖）
STATIC BOOLEAN mChKeysOk = FALSE;
STATIC UINT16 mChPonApid = 0;
STATIC UINT16 mChGpioApid = 0;

STATIC EFI_INPUT_KEY mChKeyQueue[CH_KEYS_QUEUE];
STATIC UINTN mChKeyHead = 0;
STATIC UINTN mChKeyTail = 0;
STATIC UINTN mChKeyCount = 0;
STATIC EFI_EVENT mChKeysWaitEvent = NULL;
STATIC EFI_EVENT mChKeysTimerEvent = NULL;
STATIC EFI_EVENT mChKeysConInEvent = NULL;   // gConnectConInEventGuid 组成员

STATIC EFI_SIMPLE_TEXT_INPUT_PROTOCOL mChKeysConIn = {
  NULL,   // Reset (bound below)
  NULL    // ReadKeyStroke (bound below)
};

STATIC EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL mChKeysConInEx = {
  NULL,   // Reset
  NULL,   // ReadKeyStrokeEx
  NULL,   // SetState
  NULL,   // RegisterKeyNotify
  NULL,   // UnregisterKeyNotify
  NULL    // WaitForKeyEx (bound below)
};

// STIEx 键通知槽（RegisterKeyNotify 维护；精确匹配派发）。
STATIC struct {
  EFI_KEY_DATA            KeyData;
  EFI_KEY_NOTIFY_FUNCTION Function;
  EFI_HANDLE              Handle;
  BOOLEAN                 Used;
} mChKeysNotifies[CH_KEYS_NOTIFY_MAX];

//
// KeypadDevicePath = Silicium BootDevices.h 同值厂商 GUID 硬件节点
//   （D7F58A0E-BED2-4B5A-BB43-8AB2-3DD0E2B0）：stock ConIn 变量与
//   Silicium KeyCallback SetupKeypad 的定位路径都指它（R1 评估 §6）。
//   本驱动改绑此前为本地 GUID 节点——R3 输入集成的核心改动。
//
STATIC CONST EFI_GUID gChKeypadDevicePathGuid = {
  0xD7F58A0E, 0xBED2, 0x4B5A, { 0xBB, 0x43, 0x8A, 0xB2, 0x3D, 0xD0, 0xE2, 0xB0 }
};

STATIC
VOID
ChKeysDispatchNotify (
  IN CONST EFI_INPUT_KEY *Key
  )
{
  UINTN I;

  // STIEx 通知派发：精确匹配（注册 KeyData 的 UnicodeChar/ScanCode
  // 全等；KeyState 掩码全 0 = 精确语义——stock KeyCallback 注册
  // {CHAR_NULL, SCAN_UP, 0, 0} 即只匹配音量上）。EDK2 完整匹配语义
  // （含 Toggle/Shift 掩码）首版不实现，注释留档。
  for (I = 0; I < CH_KEYS_NOTIFY_MAX; I++) {
    if (!mChKeysNotifies[I].Used || mChKeysNotifies[I].Function == NULL) {
      continue;
    }
    if (mChKeysNotifies[I].KeyData.Key.UnicodeChar == Key->UnicodeChar &&
        mChKeysNotifies[I].KeyData.Key.ScanCode == Key->ScanCode) {
      mChKeysNotifies[I].Function (&mChKeysNotifies[I].KeyData);
    }
  }
}

// CreateEventEx 组事件要求 EVT_NOTIFY_SIGNAL 的 NotifyFunction 非 NULL
// （Mu_Basecore@cfb93724 MdeModulePkg/Core/Dxe/Event/Event.c CoreCreateEvent
// L432-441 校验实证；Mu 内部 idle loop 注册 gIdleLoopEventGuid 同款空回调
// 形态 EfiEventEmptyFunction）。本回调无动作——事件仅用于
// gConnectConInEventGuid 组成员身份：按键入队 ChKeysPush 的 SignalEvent
// 经组播（CoreSignalEvent L557-565：EVT_EXFLAG_EVENT_GROUP 成员→
// CoreNotifySignalList 组内全触发）唤起 BdsDxe 的 on-demand ConIn 连接
// 回调（MuBdsEntry.c L903-915 同组注册，有回调）。
STATIC
VOID
EFIAPI
ChKeysEmptyNotify (
  IN EFI_EVENT  Event,
  IN VOID       *Context
  )
{
  (VOID)Event;
  (VOID)Context;
}

STATIC
VOID
ChKeysPush (
  IN EFI_INPUT_KEY *Key
  )
{
  if (mChKeyCount >= CH_KEYS_QUEUE) {
    // 满则覆盖最旧（头推进）：菜单语义下最新意图优先——修复前静默
    // return 会丢键（键事件洪水期电源确认 0x0D 被挤掉 = 无法确认根因）
    mChKeyHead = (mChKeyHead + 1) % CH_KEYS_QUEUE;
    mChKeyCount--;
  }
  mChKeyQueue[mChKeyTail] = *Key;
  mChKeyTail = (mChKeyTail + 1) % CH_KEYS_QUEUE;
  mChKeyCount++;
  // bring-up 取证：每键入队打环（ring 24KB 满即冻结，按键量级无害）
  DEBUG ((DEBUG_ERROR, "ChKeys: push unicode=%04x scan=%04x\n",
          Key->UnicodeChar, Key->ScanCode));
  if (mChKeysWaitEvent != NULL) {
    gBS->SignalEvent (mChKeysWaitEvent);
  }
  // R3 增量：STIEx 通知派发（stock KeyCallback SCAN_UP 窗口经此触发）
  //          + lazy ConIn on-demand 连接事件组信令。
  ChKeysDispatchNotify (Key);
  if (mChKeysConInEvent != NULL) {
    gBS->SignalEvent (mChKeysConInEvent);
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
// R4 键稳定性批（2026-12-25 实机乱跳报告；getevent ground truth 证
//   Linux 侧三键 DOWN/UP 全干净→根因全在本驱动采样逻辑）：
//   - 2-of-2 去抖：RT_STS 为裸引脚态，机械 bounce 跨 poll 边界产生假
//     边沿（乱跳根因）；原始采样连续 2 拍一致才确认状态迁移
//   - 读失败安全：ChKeysReadByte 失败本拍按“全释放”推进状态机（旧码
//     早退冻结 mChKeysLast = 漏按/连按根因）
//   - 队列满覆盖最旧（见 ChKeysPush）：键事件洪水不再挤掉电源确认 0x0D
//
STATIC
VOID
EFIAPI
ChKeysTimerCallback (
  IN EFI_EVENT Event,
  IN VOID      *Context
  )
{
  UINT8 Pon, Gpio, Now;
  EFI_INPUT_KEY Key;
  (VOID)Event; (VOID)Context;

  if (!mChKeysOk) {
    return;
  }
  Pon = 0;
  Gpio = 0;
  if (!ChKeysReadByte (mChPonApid, 0x1310, &Pon) ||
      !ChKeysReadByte (mChGpioApid, 0x8D10, &Gpio)) {
    // 读失败 = 本拍按全释放处理（旧码早退冻结边沿 = 漏按根因）
    Now = 0;
  } else {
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
  }

  // 2-of-2 去抖：原始采样变化即重置计数；连续 2 拍一致（200ms）才确认
  if (Now != mChKeysPrev) {
    mChKeysPrev = Now;
    mChKeysSame = 1;
    return;
  }
  if (mChKeysSame < 2) {
    mChKeysSame++;
    return;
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
  IN EFI_EVENT Event,
  IN VOID      *Context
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
  mChKeysPrev = 0;
  mChKeysSame = 0;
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
// STIEx 实例（同句柄加装；语义与 SimpleTextIn 队列同源）：
//   Reset/ReadKeyStrokeEx = 队列语义直转；SetState = 不支持（无
//   Shift/Toggle 状态跟踪——SPMI observer 只读 RT_STS）；
//   RegisterKeyNotify/UnregisterKeyNotify = 固定槽数组；
//   WaitForKeyEx = 与 WaitForKey 同事件（键入队即信号）。
//
STATIC
EFI_STATUS
EFIAPI
ChKeysResetEx (
  IN EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL  *This,
  IN BOOLEAN                             ExtendedVerification
  )
{
  (VOID)This; (VOID)ExtendedVerification;
  mChKeyHead = 0;
  mChKeyTail = 0;
  mChKeyCount = 0;
  mChKeysLast = 0;
  mChKeysPrev = 0;
  mChKeysSame = 0;
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
ChKeysReadKeyStrokeEx (
  IN  EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL  *This,
  OUT EFI_KEY_DATA                       *KeyData
  )
{
  EFI_STATUS Status;
  (VOID)This;
  if (KeyData == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  Status = ChKeysReadKeyStroke (&mChKeysConIn, &KeyData->Key);
  if (EFI_ERROR (Status)) {
    return Status;
  }
  ZeroMem (&KeyData->KeyState, sizeof (KeyData->KeyState));
  return EFI_SUCCESS;
}

STATIC
EFI_STATUS
EFIAPI
ChKeysSetState (
  IN     EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL  *This,
  IN OUT EFI_KEY_TOGGLE_STATE               *KeyToggleState
  )
{
  (VOID)This; (VOID)KeyToggleState;
  return EFI_UNSUPPORTED;
}

STATIC
EFI_STATUS
EFIAPI
ChKeysRegisterKeyNotify (
  IN  EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL  *This,
  IN  EFI_KEY_DATA                       *KeyData,
  IN  EFI_KEY_NOTIFY_FUNCTION            NotifyFunction,
  OUT EFI_HANDLE                         *NotifyHandle
  )
{
  UINTN I;
  (VOID)This;
  if (KeyData == NULL || NotifyFunction == NULL || NotifyHandle == NULL) {
    return EFI_INVALID_PARAMETER;
  }
  for (I = 0; I < CH_KEYS_NOTIFY_MAX; I++) {
    if (mChKeysNotifies[I].Used) {
      continue;
    }
    mChKeysNotifies[I].KeyData  = *KeyData;
    mChKeysNotifies[I].Function = NotifyFunction;
    mChKeysNotifies[I].Handle   = (EFI_HANDLE)(UINTN)(I + 1);   // 槽索引作不透明句柄
    mChKeysNotifies[I].Used     = TRUE;
    *NotifyHandle = mChKeysNotifies[I].Handle;
    return EFI_SUCCESS;
  }
  return EFI_OUT_OF_RESOURCES;
}

STATIC
EFI_STATUS
EFIAPI
ChKeysUnregisterKeyNotify (
  IN EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL  *This,
  IN EFI_HANDLE                          NotifyHandle
  )
{
  UINTN I;
  (VOID)This;
  for (I = 0; I < CH_KEYS_NOTIFY_MAX; I++) {
    if (mChKeysNotifies[I].Used && mChKeysNotifies[I].Handle == NotifyHandle) {
      mChKeysNotifies[I].Used = FALSE;
      return EFI_SUCCESS;
    }
  }
  return EFI_NOT_FOUND;
}

//
// 虚拟输入设备路径 = KeypadDevicePath 同形（厂商 GUID 硬件节点，
// 见上方 gChKeypadDevicePathGuid 注释）。
//
STATIC struct {
  VENDOR_DEVICE_PATH        Vendor;
  EFI_DEVICE_PATH_PROTOCOL  End;
} mChKeysDp = {
  {
    { HARDWARE_DEVICE_PATH, HW_VENDOR_DP, { sizeof (VENDOR_DEVICE_PATH), 0 } },
    gChKeypadDevicePathGuid
  },
  {
    END_DEVICE_PATH_TYPE, END_ENTIRE_DEVICE_PATH_SUBTYPE,
    { sizeof (EFI_DEVICE_PATH_PROTOCOL), 0 }
  }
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

  // lazy ConIn on-demand 连接事件组（MdeModulePkg Guid/ConnectConInEvent.h，
  // 令牌 gConnectConInEventGuid 由 MdeModulePkg.dec 声明，inf [Guids]
  // 引用）。BdsDxe 注册的 BdsDxeOnConnectConInCallBack 经此触发
  // （MuBdsEntry.c L903-915）。best-effort：失败仅 DEBUG，驱动其余
  // 功能不受影响（菜单 App ConnectAll 仍兜底连接）。
  Status = gBS->CreateEventEx (
                  EVT_NOTIFY_SIGNAL,
                  TPL_CALLBACK,
                  ChKeysEmptyNotify,
                  NULL,
                  &gConnectConInEventGuid,
                  &mChKeysConInEvent
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "CaiHongSpmiKeys: CreateEventEx ConIn group %r (best-effort)\n", Status));
    mChKeysConInEvent = NULL;
  }

  mChKeysConIn.Reset = ChKeysReset;
  mChKeysConIn.ReadKeyStroke = ChKeysReadKeyStroke;
  mChKeysConIn.WaitForKey = mChKeysWaitEvent;

  mChKeysConInEx.Reset = ChKeysResetEx;
  mChKeysConInEx.ReadKeyStrokeEx = ChKeysReadKeyStrokeEx;
  mChKeysConInEx.SetState = ChKeysSetState;
  mChKeysConInEx.RegisterKeyNotify = ChKeysRegisterKeyNotify;
  mChKeysConInEx.UnregisterKeyNotify = ChKeysUnregisterKeyNotify;
  mChKeysConInEx.WaitForKeyEx = mChKeysWaitEvent;

  // 虚拟输入设备：KeypadDevicePath 同形节点 + SimpleTextIn(2.0) +
  // SimpleTextInputEx，安装于新句柄。ConIn 变量（stock BeforeConsole
  // 已写 KeypadDevicePath）从此解析到本句柄；ConSplitter 聚合双协议
  // （与 UsbKbDxe 同形）。
  Status = gBS->InstallMultipleProtocolInterfaces (
                  &Handle,
                  &gEfiDevicePathProtocolGuid,      &mChKeysDp,
                  &gEfiSimpleTextInProtocolGuid,    &mChKeysConIn,
                  &gEfiSimpleTextInputExProtocolGuid, &mChKeysConInEx,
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
