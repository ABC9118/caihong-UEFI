/*
 * caihong minimal MCFG compile smoke skeleton.
 *
 * Candidate evidence:
 * - PCIe0 enabled: ECAM candidate 0x60100000 / 0x100000
 * - PCIe1 disabled in DT: ECAM candidate 0x40100000 / 0x100000
 *
 * PCIe0 ECAM and root-complex segment/bus mapping still need UEFI/PCIe
 * enumeration validation. PCIe1 must not be added until enabled and verified.
 */
DefinitionBlock ("MCFG.aml", "MCFG", 1, "CAIHONG", "CAIHONG", 0x20261218)
{
}
