// Focused DTB walker: dumps the nodes caihong stage-2/3 need, with decoded
// reg / interrupts / iommus. Usage: node dtb-parse.js <file.dtb> [keyword...]
const fs = require('fs');
const b = fs.readFileSync(process.argv[2]);
const keywords = process.argv.slice(3);

const be32 = (o) => b.readUInt32BE(o);
let off = 0;
if (be32(0) !== 0xd00dfeed) { console.log('not a DTB'); process.exit(1); }
const offStruct = be32(8), offStrings = be32(12);

let depth = 0, path = '';
let addrCells = 2, sizeCells = 2; // root defaults for qcom
const stack = [];

function prop(name, data, nodeOff) {
  const s = data.toString('latin1');
  const printable = /^[\x20-\x7e]+$/.test(s) && s.length > 0;
  let out = `${'  '.repeat(depth)}${name}`;
  if (name === 'compatible' || name === 'status' || name === 'model' || name === 'qcom,hw-version' || /label$/.test(name)) {
    out += printable ? ` = "${s.replace(/\0+$/, '').split('\0').filter(Boolean).join('", "')}"` : '';
  } else if (name === 'reg' || name === 'interrupts' || name === 'interrupts-extended' || name === 'iommus' || name === 'mboxes' || name === 'clocks' || name === '#address-cells' || name === '#size-cells' || name === 'interrupt-parent' || name === 'phandle' || name === 'linux,pci-ids' || name === 'assigned-clocks' || name === 'resets' || name === 'power-domains' || name === 'phys' || name === 'pinctrl-0') {
    const u32 = [];
    for (let i = 0; i + 4 <= data.length; i += 4) u32.push(data.readUInt32BE(i));
    out += ' = <' + u32.map(x => '0x' + x.toString(16)).join(' ') + '>';
    if (name === 'reg') {
      const a = addrCells, sc = sizeCells, stride = a + sc;
      const parts = [];
      for (let i = 0; i + stride * 4 <= data.length; i += stride * 4) {
        let base = 0, len = 0;
        for (let j = 0; j < a; j++) base = base * 0x100000000 + data.readUInt32BE(i + j * 4);
        for (let j = 0; j < sc; j++) len = len * 0x100000000 + data.readUInt32BE(i + (a + j) * 4);
        parts.push('0x' + base.toString(16) + '/0x' + len.toString(16));
      }
      out += `  ; decoded ${parts.join(' , ')}`;
    }
    if (name === 'interrupts') {
      // qcom: <GIC_SPI n flags> or <0 n flags>
      const cells = data.length / 4;
      const vals = [];
      for (let i = 0; i + 4 <= data.length; i += 4) vals.push(data.readUInt32BE(i));
      const notes = [];
      for (let i = 0; i + 2 < vals.length + 1 && i + 2 < cells + 1; i += 3) {
        if (i + 2 >= cells) break;
        const type = vals[i], hw = vals[i + 1], fl = vals[i + 2];
        const typeName = type === 0 ? 'PPI' : (type === 1 ? 'SPI' : 'type' + type);
        // SPIs map to GSI = hw + 32; PPIs are INTID 16-31 (no +32 translation).
        notes.push(type === 1 ? `${typeName}${hw}(GSI${hw + 32})` : `${typeName}${hw}`);
      }
      out += `  ; ${notes.join(' ')}`;
    }
    if (name === 'iommus') {
      const vals = [];
      for (let i = 0; i + 4 <= data.length; i += 4) vals.push(data.readUInt32BE(i));
      const sids = [];
      for (let i = 1; i < vals.length; i += 2) sids.push('0x' + vals[i].toString(16));
      out += `  ; SIDs ${sids.join(',')}`;
    }
  }
  console.log(out);
}

function walk(o) {
  while (o < offStruct + 0x10000000) {
    const t = be32(o);
    if (t === 0x00000001) { // begin node
      let e = o + 4, name = '';
      while (e < b.length && b[e] !== 0) { name += String.fromCharCode(b[e]); e++; }
      if (e >= b.length) { console.log('BAD node name (unterminated) at ' + o); break; }
      e++;
      e = (e + 3) & ~3;
      const myAddr = addrCells, mySize = sizeCells;
      stack.push([myAddr, mySize]);
      depth++; path += '/' + name;
      if (keywords.length === 0 || keywords.some(k => path.toLowerCase().includes(k.toLowerCase()))) {
        console.log(`\n[node] ${path}`);
      }
      o = e;
      continue;
    }
    if (t === 0x00000002) { // end node
      depth--;
      path = path.slice(0, path.lastIndexOf('/'));
      if (stack.length) { const p = stack.pop(); addrCells = p[0]; sizeCells = p[1]; }
      o += 4;
      continue;
    }
    if (t === 0x00000003) { // prop
      const len = be32(o + 4), nameoff = be32(o + 8);
      let ne = offStrings + nameoff, pname = '';
      while (b[ne] !== 0) { pname += String.fromCharCode(b[ne]); ne++; }
      const data = b.slice(o + 12, o + 12 + len);
      if (keywords.length === 0 || path.toLowerCase().includes('/') ) {
        if (pname === '#address-cells') addrCells = data.readUInt32BE(0);
        if (pname === '#size-cells') sizeCells = data.readUInt32BE(0);
      }
      if (keywords.length === 0 || keywords.some(k => path.toLowerCase().includes(k.toLowerCase())) || (pname === 'compatible' && keywords.some(k => data.toString('latin1').includes(k)))) {
        prop(pname, data, o);
      }
      o = (o + 12 + len + 3) & ~3;
      continue;
    }
    if (t === 0x00000009) { o += 4; continue; } // NOP
    if (t === 0x00000004) break; // END
    console.log('BAD TOKEN 0x' + t.toString(16) + ' at ' + o); break;
  }
}
walk(offStruct);
