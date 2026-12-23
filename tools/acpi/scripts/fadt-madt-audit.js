// Byte-level FADT/MADT audit: ours vs giulia's corrected tables
const fs = require('fs');
function u16(b,o){return b[o]|(b[o+1]<<8);}
function u32(b,o){return (b[o]|(b[o+1]<<8)|(b[o+2]<<16)|(b[o+3]<<24))>>>0;}
function u64(b,o){let lo=b[o]|(b[o+1]<<8)|(b[o+2]<<16)|(b[o+3]<<24);let hi=b[o+4]|(b[o+5]<<8)|(b[o+6]<<16)|(b[o+7]<<24);return lo+hi*0x100000000;}
function hex(n){return '0x'+(n>>>0).toString(16).toUpperCase().padStart(8,'0');}

// repo-root-relative paths (run from the repo root); giulia reference tables come from %TEMP%\qwenwork\giulia\
const ours = {
  fadt: fs.readFileSync('uefi/caihongPkg/AcpiTables/FADT.aml'),
  madt: fs.readFileSync('uefi/caihongPkg/AcpiTables/MADT.aml'),
};
const g = {
  fadt: fs.readFileSync(process.env.TEMP + '/qwenwork/giulia/tables_FACP.aml'),
  madt: fs.readFileSync(process.env.TEMP + '/qwenwork/giulia/tables_APIC.aml'),
};

console.log('===== FADT byte compare (offsets 100-135) =====');
for (const [name, t] of [['OURS', ours], ['GIULIA', g]]) {
  const b = t.fadt;
  let line = name + ' len=' + b.length + ' rev=' + b[8] + '\n  ';
  for (let o = 100; o <= 135; o++) line += b[o].toString(16).padStart(2,'0') + ((o % 16 === 15 || o === 135) ? '\n  ' : ' ');
  console.log(line);
  console.log('  @106 IaPcBootArch=' + hex(u16(b,106)) + '  @110 Flags=' + hex(u32(b,110)) + '  @112 dword=' + hex(u32(b,112)) + '  @129 ARM_BOOT_ARCH=' + hex(u16(b,129)));
  // search for 0x00300000 / 0x00030000 / 0x10000000 anywhere in 100..140
  for (let o = 100; o + 4 <= 140; o++) {
    const v = u32(b, o);
    if (v === 0x00300000 || v === 0x00030000 || v === 0x00100000 || v === 0x00200000 || v === 0x00300000) console.log('  notable dword @' + o + ': ' + hex(v));
  }
}

console.log('\n===== MADT GICC GICRBase field audit (offset 0x3C in each GICC) =====');
function auditMadt(b, name) {
  console.log(name + ' len=' + b.length);
  let o = 44, n = 0;
  while (o + 2 <= b.length) {
    const t = b[o], len = b[o+1];
    if (len < 2 || o + len > b.length) break;
    if (t === 0x0B) {
      const uid = u32(b, o+8), flags = u32(b, o+12);
      const gicrBase = u64(b, o + 0x3C);
      const mpidr = u64(b, o + 0x44);
      console.log(`  GICC[${n}] off=${o} len=${len} uid=${uid} flags=${hex(flags)} GICRBase=${hex(gicrBase)} MPIDR=${mpidr.toString(16)}`);
      n++;
    } else if (t === 0x0C) {
      console.log(`  GICD off=${o} base=${hex(u64(b,o+4))} ver=${b[o+20]}`);
    } else if (t === 0x0E) {
      console.log(`  GICR off=${o} discoveryBase=${hex(u64(b,o+4))} discoveryLen=${hex(u32(b,o+12))}`);
    } else if (t === 0x0F) {
      console.log(`  ITS  off=${o} base=${hex(u64(b,o+8))}`);
    }
    o += len;
  }
  console.log('  GICC count=' + n);
}
auditMadt(ours.madt, 'OURS');
auditMadt(g.madt, 'GIULIA');
