// iter3.31 batch-1 staged-table patcher (content-gated; no image change until
// the stage1c §3.4 gate lifts). Byte-level surgery per giulia-archive tooling:
//   MADT: strip the type-0x0E GICR discovery structure (giulia apictool strip
//         0x0E final shape; per-CPU GICRBase fields inside GICC already correct)
//   FADT: flags@0x70 -> 0x00300000 (HW_REDUCED bit20 + LP_S0 bit21 per their
//         facptool), ARM_BOOT_ARCH@129 -> 0x0002 (fix_fadt.py target), checksum
//   GTDT: adopt giulia's corrected 156B table verbatim (same SoC)
// Usage: node acpi-batch1-patch.js <dir> <giulia-gtdt.aml>
const fs = require('fs');
const dir = process.argv[2];
const gtdtSrc = process.argv[3];

function sumOk(b) { let s = 0; for (const x of b) s = (s + x) & 0xFF; return s === 0; }
function fixChecksum(b) { let s = 0; for (let i = 0; i < b.length; i++) if (i !== 9) s = (s + b[i]) & 0xFF; b[9] = (0x100 - s) & 0xFF; }

// ---- MADT: strip GICR (type 0x0E) ----
const madtPath = dir + '/MADT.aml';
let m = Buffer.from(fs.readFileSync(madtPath));
console.log('MADT in: len=' + m.length + ' checksum=' + (sumOk(m) ? 'ok' : 'BAD'));
let o = 44, stripStart = -1, stripLen = 0, nStruct = 0;
while (o + 2 <= m.length) {
  const t = m[o], len = m[o + 1];
  if (len < 2 || o + len > m.length) break;
  if (t === 0x0E) { stripStart = o; stripLen = len; }
  nStruct++;
  o += len;
}
if (stripStart < 0) { console.log('MADT: no GICR structure found - nothing to strip'); }
else {
  console.log(`MADT: stripping GICR struct at ${stripStart} len ${stripLen}`);
  m = Buffer.concat([m.slice(0, stripStart), m.slice(stripStart + stripLen)]);
  m.writeUInt32LE(m.length, 4);
  fixChecksum(m);
  fs.writeFileSync(madtPath, m);
  console.log('MADT out: len=' + m.length + ' checksum=' + (sumOk(m) ? 'ok' : 'BAD'));
}

// ---- FADT: flags@0x70, ARM_BOOT_ARCH@129 ----
const fadtPath = dir + '/FADT.aml';
const f = Buffer.from(fs.readFileSync(fadtPath));
console.log('FADT in: len=' + f.length + ' checksum=' + (sumOk(f) ? 'ok' : 'BAD') +
  ' flags@0x70=0x' + f.readUInt32LE(0x70).toString(16) +
  ' ARM_BOOT_ARCH@129=0x' + f.readUInt16LE(129).toString(16));
f.writeUInt32LE(0x00300000, 0x70);   // HW_REDUCED_ACPI (bit20) + LOW_POWER_S0_IDLE_CAPABLE (bit21)
f.writeUInt16LE(0x0002, 129);        // ARM_BOOT_ARCH per giulia fix_fadt.py target
fixChecksum(f);
fs.writeFileSync(fadtPath, f);
console.log('FADT out: flags@0x70=0x' + f.readUInt32LE(0x70).toString(16) +
  ' ARM_BOOT_ARCH=0x' + f.readUInt16LE(129).toString(16) + ' checksum=' + (sumOk(f) ? 'ok' : 'BAD'));

// ---- GTDT: adopt giulia corrected table ----
const gtdtDst = dir + '/GTDT.aml';
const g = Buffer.from(fs.readFileSync(gtdtSrc));
console.log('GTDT adopt: giulia len=' + g.length + ' checksum=' + (sumOk(g) ? 'ok' : 'BAD'));
fs.writeFileSync(gtdtDst, g);
console.log('GTDT written to ' + gtdtDst);
