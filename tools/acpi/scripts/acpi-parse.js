// ACPI table auditor for caihong staged AMLs (MADT/FADT/MCFG/GTDT/DSDT)
const fs = require('fs');
const dir = process.argv[2];

function u16(b, o) { return b[o] | (b[o + 1] << 8); }
function u32(b, o) { return (b[o] | (b[o+1] << 8) | (b[o+2] << 16) | (b[o+3] << 24)) >>> 0; }
function u64(b, o) { return b[o] | (b[o+1] << 8) | (b[o+2] << 16) | (b[o+3] << 24) + 0x100000000 * (b[o+4] | (b[o+5] << 8) | (b[o+6] << 16) | (b[o+7] << 24)); }
function hex64(b, o) { return '0x' + Array.from(b.slice(o, o + 8)).reverse().map(x => x.toString(16).padStart(2, '0')).join(''); }

function hdr(b, name) {
  console.log(`\n===== ${name} (len ${b.length}) =====`);
  console.log('sig', b.toString('ascii', 0, 4), 'len', u32(b, 4), 'rev', b[8], 'oemid', b.toString('ascii', 10, 6), 'oemtid', b.toString('ascii', 16, 8));
}

// ---- MADT ----
function madt(b) {
  hdr(b, 'MADT (APIC)');
  console.log('GICD addr field(36-39):', hex64(b, 36).slice(0, 10), 'flags(40-43): 0x' + u32(b, 40).toString(16));
  let o = 44, n = 0;
  const gicc = [];
  while (o + 2 <= b.length) {
    const t = b[o], len = b[o + 1];
    if (len < 2 || o + len > b.length) { console.log(`  [struct ${n}] type=0x${t.toString(16)} len=${len} BROKEN/END at ${o}`); break; }
    let extra = '';
    if (t === 0x0B) { // GICC
      const uid = u32(b, o + 8), flags = u32(b, o + 12);
      const mpidr = (len >= 80) ? hex64(b, o + 40) : 'n/a';
      extra = `GICC cpuif=${hex64(b, o + 16).slice(0, 10)} uid=${uid} flags=0x${flags.toString(16)} mpidr=${mpidr}`;
      gicc.push({ uid, flags });
    } else if (t === 0x0C) extra = `GICD base=${hex64(b, o + 4).slice(0, 10)} version=${b[o + 20]}`;
    else if (t === 0x0E) extra = `GICR discovery=${hex64(b, o + 4).slice(0, 10)} len=${u32(b, o + 12)}`;
    else if (t === 0x0F) extra = `ITS base=${hex64(b, o + 8).slice(0, 10)}`;
    else if (t === 0x01) extra = `IOSAPIC id=${b[o+4]} addr=${hex64(b, o + 8).slice(0, 10)}`;
    else if (t === 0x02) extra = `IOAPIC id=${b[o+4]} addr=${hex64(b, o + 8).slice(0, 10)}`;
    console.log(`  [${String(n).padStart(2)}] off=${o} type=0x${t.toString(16)} len=${len} ${extra}`);
    o += len; n++;
  }
  console.log(`GICC count=${gicc.length}`);
  const badUid = gicc.filter(g => g.uid === 1).length;
  const disabled = gicc.filter(g => (g.flags & 1) === 0).length;
  console.log(`GICC UID-all-1? ${gicc.every(g => g.uid === 1)}  UID list: ${gicc.map(g => g.uid).join(',')}`);
  console.log(`GICC flags: ${gicc.map(g => '0x' + g.flags.toString(16)).join(',')}  (bit0=enabled; ${disabled} disabled)`);
}

// ---- FADT ----
function fadt(b) {
  hdr(b, 'FADT (FACP)');
  console.log('PreferredProfile(45):', b[45], 'SciInt(46-47):', u16(b, 46));
  console.log('IaPcBootArch(106-107): 0x' + u16(b, 106).toString(16));
  console.log('Flags(110-113): 0x' + u32(b, 110).toString(16));
  console.log('  bit16 HW_REDUCED_ACPI:', (u32(b, 110) & 0x10000) ? 'SET' : 'CLEAR');
  console.log('  bit1  (legacy PM1a EVT enable):', (u32(b, 110) & 0x2) ? 'set' : 'clear');
  // ARM_BOOT_ARCH: find by scanning known position 129 (FADT v6.4)
  console.log('ARM_BOOTArch candidate @129-130: 0x' + u16(b, 129).toString(16));
  console.log('XFirmwareCtrl(136-139): 0x' + u32(b, 136).toString(16), 'XDsdt(140-143): 0x' + u32(b, 140).toString(16));
}

// ---- MCFG ----
function mcfg(b) {
  hdr(b, 'MCFG');
  let o = 44 + 8; // header + reserved(8)? actually 44? MCFG: header(36)+reserved(8)=44? spec: 44? use 44+? -> entries of 16
  // MCFG fixed: header 36 + reserved 8 = 44? no: header(36) + reserved(8)?? spec says reserved 8 -> 44? hmm use 44? entries 16B
  o = 44 + 16; // will re-derive below
  // safer: entries start at 44+8=52? print remaining bytes count
  console.log('bytes after 44:', b.length - 44, '-> entries of 16:', (b.length - 44) / 16);
  for (let e = 0; e + 16 <= b.length - 44; e++) {
    const base = o + e * 16;
    console.log(`  alloc${e}: base=${hex64(b, base)} seg=${u16(b, base + 8)} bus=${b[base + 10]}-${b[base + 11]}`);
  }
}

// ---- GTDT ----
function gtdt(b) {
  hdr(b, 'GTDT');
  console.log('CNTControlBase(24-31):', hex64(b, 24).slice(0, 10), 'reserved', u32(b, 32));
  let o = 36 + 20; // header 36 + fixed 20? GTDT fixed: header(36)+cnt_ctrl(8)+reserved(4)+cnt_pl base? -> walk type/len
  o = 36 + 8 + 4 + 8 + 4 + 4; // CNTControlBase8 + Reserved4 + CNTReadBase8 + Reserved4? -> approx; walk below defensively
  // defensive walk from 56
  o = 56;
  while (o + 2 <= b.length) {
    const t = b[o], len = b[o + 1];
    if (len < 2 || o + len > b.length) break;
    console.log(`  gtdt-struct type=0x${t.toString(16)} len=${len} @${o}`);
    o += len;
  }
}

// ---- DSDT scan ----
function dsdt(b) {
  hdr(b, 'DSDT');
  const s = b.toString('latin1');
  const names = ['_HID', '_UID', '_STA', '_CRS', 'Device', 'Scope', 'Name', 'Method', 'Processor', 'QCOM', 'PNP0', 'ACPI0'];
  for (const n of names) {
    let idx = 0, hits = [];
    while ((idx = s.indexOf(n, idx)) !== -1 && hits.length < 40) { hits.push(idx); idx += 1; }
    if (hits.length) console.log(`  '${n}' x${hits.length} at ${hits.slice(0, 12).join(',')}`);
  }
}

for (const f of ['MADT.aml', 'FADT.aml', 'MCFG.aml', 'GTDT.aml', 'DSDT.aml']) {
  try {
    const b = fs.readFileSync(dir + '/' + f);
    if (f === 'MADT.aml') madt(b);
    else if (f === 'FADT.aml') fadt(b);
    else if (f === 'MCFG.aml') mcfg(b);
    else if (f === 'GTDT.aml') gtdt(b);
    else dsdt(b);
  } catch (e) { console.log(f, 'ERR', e.message); }
}
