// chprobe - minimal KMDF ARM64 kernel driver. Purpose: prove the full
//   write -> build -> test-sign -> load -> deploy loop on caihong Windows, and
//   exercise the root-enumerated device pattern that every real peripheral driver
//   (HID touch, audio class stub, BT, etc.) will reuse. It does NOT touch real
//   hardware; on D0 it just logs. The SMC-to-Gunyah keep-alive is added in the
//   real dbgcap-style driver via a separate smc.asm (MSVC ARM64 has no inline asm).
//
// Build: build.bat (needs WDK + VS ARM64 build tools). Install: install-probe.ps1.

#include <ntddk.h>
#include <wdf.h>

static NTSTATUS ChEvtDeviceAdd (WDFDRIVER Driver, PWDFDEVICE_INIT Init);
static NTSTATUS ChEvtD0Entry   (WDFDEVICE Dev, WDF_POWER_DEVICE_STATE Prev, WDF_POWER_DEVICE_STATE New);

static NTSTATUS
ChEvtD0Entry (WDFDEVICE Dev, WDF_POWER_DEVICE_STATE Prev, WDF_POWER_DEVICE_STATE New)
{
  UNREFERENCED_PARAMETER (Dev);
  UNREFERENCED_PARAMETER (Prev);
  UNREFERENCED_PARAMETER (New);
  DbgPrint ("chprobe: D0 entry OK (KMDF load/deploy path proven)\n");
  return STATUS_SUCCESS;
}

static NTSTATUS
ChEvtDeviceAdd (WDFDRIVER Driver, PWDFDEVICE_INIT Init)
{
  WDFDEVICE                        dev;
  NTSTATUS                         st;
  WDF_PNPPOWER_EVENT_CALLBACKS     cb;
  UNREFERENCED_PARAMETER (Driver);

  WDF_PNPPOWER_EVENT_CALLBACKS_INIT (&cb);
  cb.EvtDeviceD0Entry = ChEvtD0Entry;
  WdfDeviceInitSetPnpPowerEventCallbacks (Init, &cb);

  st = WdfDeviceCreate (&Init, WDF_NO_OBJECT_ATTRIBUTES, &dev);
  if (NT_SUCCESS (st)) {
    DbgPrint ("chprobe: device created\n");
  }
  return st;
}

NTSTATUS
DriverEntry (PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegPath)
{
  WDF_DRIVER_CONFIG  cfg;
  NTSTATUS           st;

  WDF_DRIVER_CONFIG_INIT (&cfg, ChEvtDeviceAdd);
  st = WdfDriverCreate (DriverObject, RegPath, WDF_NO_OBJECT_ATTRIBUTES, &cfg, WDF_NO_HANDLE);
  DbgPrint ("chprobe: DriverEntry st=0x%x\n", st);
  return st;
}
