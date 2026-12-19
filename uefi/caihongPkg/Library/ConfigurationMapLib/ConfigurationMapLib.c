// caihong 诊断 UEFI — 板级配置映射（阶段 1C 骨架）
//
// 条目继承上游 giuliaPkg ConfigurationMapLib，标注证据状态：
//   dt-live      本机证据直接确认（8 核：evidence/02/15/24）
//   dt-candidate 本机 DT 同构、未逐项闭合
//   uefi-gate    厂商/上游布局，本机 UEFI 未验证
// EnableShell=1：Shell 核心已入 FV（见 Include/DXE.inc）。
// EnableDisplayThread=1：参照第三方 caihong 工程对同面板的取值（候选）。

#include <Library/ConfigurationMapLib.h>

STATIC
EFI_CONFIGURATION_ENTRY_DESCRIPTOR
gConfigurationDescriptor[] = {
  // Configuration Map
  {"EnableShell", 0x1},                          // 诊断：Shell 入 FV
  {"SecPagePoolCount", 0x1800},                  // uefi-gate
  {"SharedIMEMBaseAddr", 0x14680000},            // uefi-gate
  {"DloadCookieAddr", 0x01FD9000},               // uefi-gate
  {"DloadCookieValue", 0x10},                    // uefi-gate
  {"SkipDBISetup", 0x0},                         // uefi-gate
  {"PilSubsysDbgCookieAddr", 0x146806DC},        // uefi-gate
  {"PilSubsysDbgCookieVal", 0x53444247},         // uefi-gate
  {"NumCpus", 8},                                // dt-live（2×A520+5×A720+1×X4）
  {"NumActiveCores", 8},                         // dt-live
  {"MaxLogFileSize", 0x400000},                  // uefi-gate
  {"UefiMemUseThreshold", 0xE1},                 // uefi-gate
  {"USBHS1_Config", 0x0},                        // uefi-gate
  {"UsbFnIoRevNum", 0x00010001},                 // uefi-gate
  {"PwrBtnShutdownFlag", 0x0},                   // uefi-gate
  {"Sdc1GpioConfigOn", 0x1E92},                  // uefi-gate（本机无 SD 槽证据，保留上游值）
  {"Sdc2GpioConfigOn", 0x1E92},                  // uefi-gate
  {"Sdc1GpioConfigOff", 0xA00},                  // uefi-gate
  {"Sdc2GpioConfigOff", 0xA00},                  // uefi-gate
  {"EnableSDHCSwitch", 0x1},                     // uefi-gate
  {"EnableUfsIOC", 1},                           // dt-candidate（UFS 存在 dt-live，IOC 配置候选）
  {"UfsSmmuConfigForOtherBootDev", 1},           // dt-candidate
  {"SecurityFlag", 0xC4},                        // uefi-gate
  {"DetectRetailUserAttentionHotkey", 0x00},     // uefi-gate
  {"DetectRetailUserAttentionHotkeyCode", 0x17}, // uefi-gate
  {"EnableOEMSetupAppInRetail", 0x0},            // uefi-gate
  {"EnableLogFsSyncInRetail", 0x0},              // uefi-gate
  {"EnableSecurityHoleForSplashPartition", 0x1}, // uefi-gate
  {"ShmBridgememSize", 0xA00000},                // uefi-gate
  {"EnableMultiThreading", 1},                   // dt-candidate
  {"EarlyInitCoreCnt", 2},                       // uefi-gate
  {"EnableUefiSecAppDebugLogDump", 0x0},         // uefi-gate
  {"AllowNonPersistentVarsInRetail", 0x1},       // uefi-gate
  {"EnableDisplayThread", 0x1},                  // dt-candidate（显示优先策略）
  {"EnableDisplayImageFv", 0x0},                 // uefi-gate
  {"DDRInfoNotifyFlag", 0x0},                    // uefi-gate
  {"EnableMultiCoreFvDecompression", 0},          // yake 同设备活体工作配方（多核预解压编排禁用；顺序解压路径由 PEI 内存分配输出缓冲）
  {"EnableVariablePolicyEngine", 0},             // uefi-gate
  {"EnableACPIFallback", 0x0},                   // uefi-gate
  {"DRAM_CLK_PERIOD_ADDR", 0x240BA050}           // uefi-gate
};

VOID
GetConfigurationMap (
  OUT EFI_CONFIGURATION_ENTRY_DESCRIPTOR **ConfigurationDescriptor,
  OUT UINT8                               *ConfigurationDescriptorCount)
{
  // Pass Data
  *ConfigurationDescriptor      = gConfigurationDescriptor;
  *ConfigurationDescriptorCount = ARRAY_SIZE (gConfigurationDescriptor);
}
