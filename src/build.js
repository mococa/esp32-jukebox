// `bun src/build.js` → dist/: 3D viewer (case.js), components data, Wokwi projects, firmware sources, tabbed site.
import { VARIANT_LABELS } from './case.js';
import { HARDWARE, FIRMWARES, wokwiDiagram } from './hardware.js';
import { readFileSync, writeFileSync, mkdirSync, readdirSync, statSync } from 'node:fs';
import { join } from 'node:path';

const build = readFileSync('dist/viewer.html', 'utf8').match(/BUILD = '([0-9a-f]+)'/)[1];

// pin constants live inside each main.cpp between @pins-begin/@pins-end, rewritten from hardware.js so code and wiring can't drift
for (const [fw, f] of Object.entries(FIRMWARES)) {
  const file = `firmware/${fw}/src/main.cpp`;
  const src = readFileSync(file, 'utf8');
  const width = Math.max(...Object.keys(f.pins).map(k => k.length));
  const lines = Object.entries(f.pins).map(([k, v]) => `    constexpr uint8_t ${k.padEnd(width)} = ${v};`).join('\n');
  const out = src.replace(/(\/\/ @pins-begin[^\n]*\n)[\s\S]*?([ \t]*\/\/ @pins-end)/, `$1${lines}\n$2`);
  if (out === src && !src.includes('@pins-begin')) throw new Error(`${file}: missing @pins-begin/@pins-end block`);
  writeFileSync(file, out);
}

const walk = (dir, base = dir) => readdirSync(dir).flatMap(n => { const p = join(dir, n); return statSync(p).isDirectory() ? walk(p, base) : [p.slice(base.length + 1)]; });

const site = { build, variants: {} };
for (const [variant, hw] of Object.entries(HARDWARE)) {
  const fw = hw.firmware;
  const files = {};
  for (const rel of walk(`firmware/${fw}`).sort()) files[rel] = readFileSync(`firmware/${fw}/${rel}`, 'utf8');
  const diagram = wokwiDiagram(variant);
  const wokwi = { 'diagram.json': JSON.stringify(diagram, null, 2), 'wokwi.toml': files['wokwi.toml'], 'test/card.test.yaml': files['test/card.test.yaml'] };
  for (const k of Object.keys(files)) if (k.startsWith('chips/')) wokwi[k] = files[k];
  const code = Object.fromEntries(Object.entries(files).filter(([k]) => k.startsWith('src/') || k === 'platformio.ini'));
  const bom = hw.parts.map(p => ({ label: p.label, ref: p.ref, price: p.price }));
  site.variants[variant] = {
    label: VARIANT_LABELS[variant],
    firmware: fw, firmwareLabel: FIRMWARES[fw].label, pins: FIRMWARES[fw].pins,
    parts: hw.parts.map(({ id, kind, label, short, ref, price, pins, note }) => ({ id, kind, label, short, ref, price, pins, note })),
    nets: hw.nets, external: hw.external ?? null, bom, total: +bom.reduce((s, b) => s + b.price, 0).toFixed(2),
    wokwi, code,
  };
  mkdirSync(`dist/wokwi/${variant}`, { recursive: true });
  for (const [k, v] of Object.entries(wokwi)) { mkdirSync(join(`dist/wokwi/${variant}`, k, '..'), { recursive: true }); writeFileSync(`dist/wokwi/${variant}/${k}`, v); }
  mkdirSync(`dist/firmware/${fw}/src`, { recursive: true });
  for (const [k, v] of Object.entries(code)) writeFileSync(`dist/firmware/${fw}/${k}`, v);
}
writeFileSync('dist/site.json', JSON.stringify(site));
writeFileSync('dist/index.html', readFileSync('src/index.html', 'utf8').replaceAll('__BUILD__', build));
console.log(JSON.stringify({ build, variants: Object.keys(site.variants), firmwares: Object.keys(FIRMWARES) }));
