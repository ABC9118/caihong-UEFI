/*
 * caihong minimal MADT compile smoke skeleton.
 *
 * Candidate evidence from stage 1A:
 * - 8 GICC MPIDR candidates: 0x00000000 .. 0x00000700
 * - GICD: 0x17100000 / 0x10000
 * - GICR: 0x17180000 / 0x200000, stride still unverified
 * - ITS:  0x17140000 / 0x20000
 *
 * The empty table below is for CI syntax validation only and must not be used
 * to boot Windows. GICC UID/enabled flags, GICR stride and ITS type require
 * upstream/reference validation before generating a real MADT.
 */
DefinitionBlock ("MADT.aml", "APIC", 1, "CAIHONG", "CAIHONG", 0x20261218)
{
}
