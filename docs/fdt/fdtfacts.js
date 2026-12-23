// 批1 ACPI 原料深挖 v2（防御式）
const fs = require('fs');
// input: workspace local-only live fdt (未脱敏/live-fdt-20261220/live.fdt); pass path as argv[2]
const IN = process.argv[2] || 'C:/<workspace>/未脱敏/live-fdt-20261220/live.fdt';
const b = fs.readFileSync(IN);
const offStruct = b.readUInt32BE(8), offStr = b.readUInt32BE(12);
// ABL quirk: 头部 size_dt_struct/size_dt_strings 互换——用 off_strings 定界
const sizeStruct = offStr - offStruct, sizeStr = b.length - offStr;
function s(n) { let i = offStr + n, o = ''; while (i < offStr + sizeStr && b[i] !== 0) { o += String.fromCharCode(b[i]); i++; } return o; }
const nodes = []; const stack = []; let q = offStruct; const stop = offStruct + sizeStruct; let cur = null;
while (q < stop) {
  const tok = b.readUInt32BE(q); q += 4;
  if (tok === 1) { let nm = ''; while (b[q] !== 0) { nm += String.fromCharCode(b[q]); q++; } q++; if (q % 4) q += 4 - (q % 4); stack.push(nm); cur = { path: '/' + stack.filter(x => x !== '').join('/'), props: {} }; nodes.push(cur); }
  else if (tok === 2) { stack.pop(); cur = nodes.length ? nodes[nodes.length - 1] : null; }
  else if (tok === 3) { const len = b.readUInt32BE(q), no = b.readUInt32BE(q + 4); q += 8; const nm = s(no), val = b.slice(q, q + len); q += len; if (q % 4) q += 4 - (q % 4); if (cur) cur.props[nm] = val; }
  else if (tok === 4) { } else if (tok === 9) break;
}
function u32(v, i) { return (v && v.length >= (i + 1) * 4) ? v.readUInt32BE(i * 4) : undefined; }
function str(v) { return v ? v.toString().replace(/\0+$/, '').replace(/\0/g, '; ') : ''; }
function cells(v) { // 按 u32 单元列出
  if (!v) return '-'; const a = []; for (let i = 0; i + 4 <= v.length; i += 4) a.push('0x' + v.readUInt32BE(i).toString(16)); return a.join(' ');
}
const out = []; const P = (...a) => out.push(a.join(' '));
for (const n of nodes) {
  const c = str(n.props.compatible);
  try {
    if (/interrupt-controller@17100000$/.test(n.path) && n.path.split('/').length === 3)
      P('GICD:', n.path, '| reg:', cells(n.props.reg), '| ext-data:', cells(n.props['interrupt-extended-data']), '| #int-cells:', u32(n.props['#interrupt-cells']));
    if (/msi-controller@/.test(n.path))
      P('ITS:', n.path, '| reg:', cells(n.props.reg), '| msi-controller:', !!n.props['msi-controller']);
    if (/^\/cpus\/cpu@/.test(n.path))
      P('CPU:', n.path, '| reg:', cells(n.props.reg), '| enable:', str(n.props['enable-method']));
    if (/\/psci$/.test(n.path))
      P('PSCI:', n.path, '| compat:', c, '| method:', str(n.props.method), '| suspend:', cells(n.props['cpu_suspend']), '| off:', cells(n.props['cpu_off']), '| on:', cells(n.props['cpu_on']), '| affinf:', cells(n.props['affinity-info']), '| sys_off:', cells(n.props['system_off']), '| sys_reset:', cells(n.props['system_reset']));
    if (n.path === '/chosen')
      P('CHOSEN: stdout-path:', str(n.props['stdout-path']), '| bootargs head:', str(n.props['bootargs']).slice(0, 160));
    if (/geni-debug-uart/.test(c))
      P('UART(dbg):', n.path, '| reg:', cells(n.props.reg), '| clock-freq:', cells(n.props['clock-frequency']));
    if (/qcom,.*pcie/.test(c) && !/pdc|interconnect/.test(c) && n.props.reg)
      P('PCIE:', n.path, '|', c.split(';')[0], '| reg:', cells(n.props.reg), '| bus-range:', cells(n.props['bus-range']), '| domain:', cells(n.props['linux,pci-domain']));
    if (/smmu/.test(c) && n.props.reg)
      P('SMMU:', n.path, '|', c.split(';')[0], '| reg:', cells(n.props.reg).split(' ').slice(0, 4).join(' '));
    if (/^\/memory@/.test(n.path))
      P('MEM:', n.path, '| reg:', cells(n.props.reg));
    if (/ufshc/.test(c) && n.props.reg)
      P('UFS:', n.path, '|', c.split(';')[0], '| reg:', cells(n.props.reg).split(' ').slice(0, 4).join(' '));
    if (/kgsl|adreno/.test(c) && n.props.reg)
      P('GPU:', n.path, '|', c.split(';')[0], '| reg0:', cells(n.props.reg).split(' ').slice(0, 4).join(' '));
  } catch (e) { P('ERR', n.path, e.message); }
}
const OUT = process.argv[3] || 'C:/<workspace>/未脱敏/live-fdt-20261220/facts.txt';
fs.writeFileSync(OUT, out.join('\n'));
console.log(out.join('\n'));

