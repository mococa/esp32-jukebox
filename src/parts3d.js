// Detailed 3D models of the jukebox components, one builder per `kind` in layout.json.
// Each builder returns a THREE.Group whose local origin is the part's box min corner (x, y, z) and which
// fills [w, d, h]; the viewer places the group at the box position (slope / deck frames handled there).
import * as THREE from 'three';

const texCache = new Map();
function canvasTex(key, size, draw, { repeat = 1, srgb = true } = {}) {
  if (texCache.has(key)) return texCache.get(key);
  const c = document.createElement('canvas'); c.width = size[0]; c.height = size[1];
  draw(c.getContext('2d'), size[0], size[1]);
  const t = new THREE.CanvasTexture(c);
  t.wrapS = t.wrapT = THREE.RepeatWrapping; t.repeat.set(repeat, repeat);
  t.anisotropy = 8;
  if (srgb) t.colorSpace = THREE.SRGBColorSpace;
  texCache.set(key, t);
  return t;
}

const M = {
  plastic: (color, o = {}) => new THREE.MeshStandardMaterial({ color, roughness: 0.6, metalness: 0, ...o }),
  metal: (color = 0xc8c8c8, o = {}) => new THREE.MeshStandardMaterial({ color, roughness: 0.35, metalness: 0.9, ...o }),
  gold: () => new THREE.MeshStandardMaterial({ color: 0xd4af37, roughness: 0.4, metalness: 0.9 }),
  black: () => new THREE.MeshStandardMaterial({ color: 0x1a1a1a, roughness: 0.5 }),
  white: () => new THREE.MeshStandardMaterial({ color: 0xf4f4f0, roughness: 0.55 }),
};

// solder mask + silkscreen + edge pads; `label` printed in silkscreen
function pcbTexture(key, color, silk, w, d, label, traces = true) {
  const px = 12; // px per mm
  return canvasTex(key, [Math.round(w * px), Math.round(d * px)], (g, W, H) => {
    g.fillStyle = color; g.fillRect(0, 0, W, H);
    if (traces) {   // faint copper traces under the mask
      g.strokeStyle = 'rgba(255,255,255,0.10)'; g.lineWidth = 3;
      let seed = key.length * 7;
      const rnd = () => (seed = (seed * 9301 + 49297) % 233280) / 233280;
      for (let i = 0; i < 18; i++) {
        g.beginPath(); let x = rnd() * W, y = rnd() * H; g.moveTo(x, y);
        for (let k = 0; k < 4; k++) { if (rnd() > 0.5) x = rnd() * W; else y = rnd() * H; g.lineTo(x, y); }
        g.stroke();
      }
      for (let i = 0; i < 40; i++) { g.fillStyle = 'rgba(255,255,255,0.12)'; g.beginPath(); g.arc(rnd() * W, rnd() * H, 4, 0, 7); g.fill(); }
    }
    g.strokeStyle = silk; g.lineWidth = 2; g.strokeRect(6, 6, W - 12, H - 12);
    g.fillStyle = silk; g.font = `bold ${Math.round(px * 2.2)}px system-ui, sans-serif`; g.textAlign = 'center';
    g.fillText(label, W / 2, H / 2 + px * 0.8);
  });
}

function box(w, d, h, mat) { const m = new THREE.Mesh(new THREE.BoxGeometry(w, d, h), mat); m.castShadow = m.receiveShadow = true; return m; }
function cyl(r, h, mat, seg = 32) { const m = new THREE.Mesh(new THREE.CylinderGeometry(r, r, h, seg), mat); m.castShadow = m.receiveShadow = true; return m; }
const at = (m, x, y, z) => { m.position.set(x, y, z); return m; };
const alongZ = (m) => { m.rotation.x = Math.PI / 2; return m; };   // cylinder axis Y → Z
const alongX = (m) => { m.rotation.z = Math.PI / 2; return m; };   // cylinder axis Y → X

// pin header: n pins along axis ('x'|'y'), pitch 2.54, starting at (x, y), base at z, pins pointing dir (+1 up / -1 down)
function header(n, axis, x, y, z, dir = 1, dupont = false) {
  const g = new THREE.Group();
  if (dupont) {   // female jumper housings pushed onto the pins: 2.54 pitch, 14 mm long, black
    const hw = axis === 'x' ? n * 2.54 : 2.54, hd = axis === 'y' ? n * 2.54 : 2.54;
    const hs = box(hw, hd, 14, M.plastic(0x111111, { roughness: 0.7 }));
    at(hs, x + hw / 2, y + hd / 2, z + dir * (2.5 + 7)); g.add(hs);
    const colors = [0xd32f2f, 0x212121, 0xfdd835, 0x43a047, 0x1e88e5, 0x8e24aa, 0xfb8c00, 0x00acc1];
    for (let i = 0; i < n; i++) { const wire = cyl(0.6, 6, M.plastic(colors[i % colors.length])); at(wire, x + 1.27 + (axis === 'x' ? i * 2.54 : 0), y + 1.27 + (axis === 'y' ? i * 2.54 : 0), z + dir * (16.5 + 3)); wire.rotation.x = Math.PI / 2; g.add(wire); }
  }
  const body = box(axis === 'x' ? n * 2.54 : 2.54, axis === 'y' ? n * 2.54 : 2.54, 2.5, M.black());
  at(body, x + (axis === 'x' ? n * 1.27 : 1.27), y + (axis === 'y' ? n * 1.27 : 1.27), z + dir * 1.25);
  g.add(body);
  for (let i = 0; i < n; i++) {
    const p = box(0.64, 0.64, 8, M.gold());
    at(p, x + 1.27 + (axis === 'x' ? i * 2.54 : 0), y + 1.27 + (axis === 'y' ? i * 2.54 : 0), z + dir * 4);
    g.add(p);
  }
  return g;
}

function pcb(w, d, color, silk, label, key) {
  const top = new THREE.MeshStandardMaterial({ map: pcbTexture(key + ':t', color, silk, w, d, label), roughness: 0.55 });
  const bottom = new THREE.MeshStandardMaterial({ map: pcbTexture(key + ':b', color, silk, w, d, '', true), roughness: 0.55 });
  const edge = M.plastic(0xd8c58a, { roughness: 0.8 });
  const m = new THREE.Mesh(new THREE.BoxGeometry(w, d, 1.6), [edge, edge, edge, edge, top, bottom]);
  m.castShadow = m.receiveShadow = true;
  return m;
}

const cardArt = (key, title, hue) => canvasTex(key, [856, 540], (g, W, H) => {
  g.fillStyle = '#fbfaf6'; g.fillRect(0, 0, W, H);
  g.fillStyle = `hsl(${hue} 70% 60%)`; g.beginPath(); g.roundRect(40, 40, W - 80, H - 170, 30); g.fill();
  g.fillStyle = `hsl(${hue + 40} 80% 85%)`; g.beginPath(); g.arc(W * 0.3, H * 0.4, 90, 0, 7); g.fill();
  g.fillStyle = `hsl(${hue - 60} 70% 45%)`; g.beginPath(); g.moveTo(W * 0.55, H * 0.6); g.lineTo(W * 0.75, H * 0.2); g.lineTo(W * 0.95, H * 0.6); g.fill();
  g.fillStyle = '#333'; g.font = 'bold 64px system-ui, sans-serif'; g.textAlign = 'center'; g.fillText(title, W / 2, H - 60);
});

const builders = {
  card({ w, d, h }) {
    const g = new THREE.Group();
    const side = M.white();
    const face = new THREE.MeshStandardMaterial({ map: cardArt('card:play', 'Bedtime story', 200), roughness: 0.5 });
    const m = new THREE.Mesh(new THREE.BoxGeometry(w, d, h), [side, side, side, side, face, side]);
    m.castShadow = true; at(m, w / 2, d / 2, h / 2); g.add(m);
    return g;
  },
  deck({ w, d, h }) {
    const g = new THREE.Group();
    const n = Math.floor(d / 1.0);
    for (let i = 0; i < n; i++) {
      const side = M.white();
      // cardArt is drawn landscape (856x540); a card standing portrait in a narrow slot needs the
      // texture turned a quarter, otherwise the art is squashed onto the transposed face
      let map = cardArt(`card:${i % 4}`, ['Dinosaurs', 'Space', 'Lullabies', 'Pirates'][i % 4], (i * 67) % 360);
      if (h > w) { map = map.clone(); map.needsUpdate = true; map.center.set(0.5, 0.5); map.rotation = Math.PI / 2; }
      const front = new THREE.MeshStandardMaterial({ map, roughness: 0.5 });
      // card standing: thickness along y, art on the -y face (faces the front of the box)
      const m = new THREE.Mesh(new THREE.BoxGeometry(w, 0.76, h), [side, side, side, front, side, side]);
      m.castShadow = true; at(m, w / 2, 0.5 + i * 1.0, h / 2); g.add(m);
    }
    return g;
  },
  rc522({ w, d, h }) {
    // z: 0..1.6 board; solder side up (toward the slope), components down. Antenna coil on the component side near the front (y small).
    const g = new THREE.Group();
    const zb = 0;                                         // PCB is the box; header + Dupont housings hang below it
    const board = pcb(w, d, '#1e4fa3', '#e8eef8', 'RC522', 'rc522'); at(board, w / 2, d / 2, zb + 0.8); g.add(board);
    const copper = M.metal(0xb87333, { roughness: 0.45 });
    for (let i = 0; i < 4; i++) {   // antenna loops: rectangles of flat copper strips on the underside
      const inset = 2 + i * 1.2, lw = 0.5;
      const rect = [[inset, inset, w - 2 * inset, lw], [inset, d - 14 - inset, w - 2 * inset, lw], [inset, inset, lw, d - 14 - 2 * inset + lw], [w - inset - lw, inset, lw, d - 14 - 2 * inset + lw]];
      for (const [x, y, rw, rd] of rect) { const s = box(rw, rd, 0.1, copper); at(s, x + rw / 2, y + rd / 2, zb - 0.06); g.add(s); }
    }
    const chip = box(5, 5, 1, M.black()); at(chip, w / 2, d - 8, zb - 0.5); g.add(chip);
    const xtal = alongX(cyl(1.2, 4, M.metal())); at(xtal, w / 2 - 10, d - 8, zb - 1.2); g.add(xtal);
    g.add(header(8, 'x', w / 2 - 8 * 1.27, d - 3.5, zb, -1, true));
    return g;
  },
  breadboard({ w, d, h }) {
    const g = new THREE.Group();
    const top = new THREE.MeshStandardMaterial({ roughness: 0.6, map: canvasTex('bb', [w * 10, d * 10], (g2, W, H) => {
      g2.fillStyle = '#f2f1ea'; g2.fillRect(0, 0, W, H);
      const p = 25.4; // 2.54 mm at 10 px/mm
      g2.fillStyle = '#2a2a2a';
      for (let x = 7; x < W; x += p) for (let r = 0; r < 10; r++) {
        if (r === 5) continue;
        const y = H / 2 - (r < 5 ? (5 - r) * p - p / 2 : (r - 4) * p - p / 2 + p);
        g2.beginPath(); g2.arc(x, y - (r < 5 ? 0 : p), 3.5, 0, 7); g2.fill();
      }
      g2.fillStyle = '#d9d7cc'; g2.fillRect(0, H / 2 - 4, W, 8);     // centre channel
      g2.strokeStyle = '#d33'; g2.lineWidth = 2; g2.beginPath(); g2.moveTo(10, 8); g2.lineTo(W - 10, 8); g2.moveTo(10, H - 24); g2.lineTo(W - 10, H - 24); g2.stroke();
      g2.strokeStyle = '#36c'; g2.beginPath(); g2.moveTo(10, 24); g2.lineTo(W - 10, 24); g2.moveTo(10, H - 8); g2.lineTo(W - 10, H - 8); g2.stroke();
    }) });
    const side = M.white();
    const m = new THREE.Mesh(new THREE.BoxGeometry(w, d, h), [side, side, side, side, top, side]);
    m.castShadow = m.receiveShadow = true; at(m, w / 2, d / 2, h / 2); g.add(m);
    return g;
  },
  esp32({ w, d, h }) {
    // USB-C at x = 0 end. PCB bottom at z = 0 (sits on header standoffs, modelled as headers pointing down).
    const g = new THREE.Group();
    const board = pcb(w, d, '#141414', '#dddddd', 'ESP32 DevKitC', 'esp32'); at(board, w / 2, d / 2, 0.8); g.add(board);
    const can = box(18, 25.4 - 2, 3, M.metal(0xdcdcdc, { roughness: 0.3 })); at(can, w - 10, d / 2, 1.6 + 1.5); g.add(can);
    const lbl = new THREE.Mesh(new THREE.PlaneGeometry(16, 10), new THREE.MeshStandardMaterial({ map: canvasTex('wroom', [320, 200], (g2, W, H) => {
      g2.fillStyle = '#e8e8e8'; g2.fillRect(0, 0, W, H); g2.fillStyle = '#222'; g2.font = 'bold 44px system-ui'; g2.textAlign = 'center';
      g2.fillText('ESP32', W / 2, 80); g2.font = '32px system-ui'; g2.fillText('WROOM-32', W / 2, 130);
    }) })); at(lbl, w - 10, d / 2, 1.6 + 3.01); g.add(lbl);
    const ant = box(6, 18, 0.2, M.plastic(0xc9a35c)); at(ant, w - 3, d / 2, 1.7); g.add(ant);   // meander antenna area
    const usb = box(7.5, 9, 3.2, M.metal(0xd0d0d0)); at(usb, 3.5, d / 2, 1.6 + 1.6); g.add(usb);
    const chip = box(5, 5, 1, M.black()); at(chip, 14, d / 2, 2.1); g.add(chip);
    for (const y of [3.5, d - 3.5]) { const btn = box(3, 3, 2, M.plastic(0x333333)); at(btn, 8, y, 2.6); g.add(btn); }
    const ldo = box(6, 3.5, 1.8, M.black()); at(ldo, 22, 4, 2.5); g.add(ldo);
    g.add(header(19, 'x', 3, 0.2, 0, -1)); g.add(header(19, 'x', 3, d - 2.74, 0, -1));
    return g;
  },
  sdModule({ w, d, h }) {
    // upside down on the plate: card slot + LDO underneath (2.2 mm), PCB at z 2.2..3.8, header + Dupont housings pointing UP
    const g = new THREE.Group();
    const zb = 2.2;
    const board = pcb(w, d, '#b3202a', '#f3f3f3', 'microSD', 'sd'); board.rotation.x = Math.PI; at(board, w / 2, d / 2, zb + 0.8); g.add(board);
    const slot = box(14, 15, 2.2, M.metal(0xcfcfcf)); at(slot, w - 9, d / 2, 1.1); g.add(slot);
    const ldo = box(6, 3.5, 1.8, M.black()); at(ldo, 12, d - 5, 0.9); g.add(ldo);
    const buf = box(5, 3, 1.2, M.black()); at(buf, 12, 5, 0.6); g.add(buf);
    g.add(header(6, 'y', 1, d / 2 - 6 * 1.27, zb + 1.6, +1, true));
    return g;
  },
  m5unit({ w, d, h }) {
    // white plastic Grove unit; 3.5 mm socket at x = 0 end, Grove port at x = w end, microSD slot on the +y side
    const g = new THREE.Group();
    const top = new THREE.MeshStandardMaterial({ roughness: 0.5, map: canvasTex('m5', [480, 240], (g2, W, H) => {
      g2.fillStyle = '#f6f6f6'; g2.fillRect(0, 0, W, H);
      g2.fillStyle = '#222'; g2.font = 'bold 40px system-ui'; g2.textAlign = 'center'; g2.fillText('AudioPlayer', W / 2, 100);
      g2.font = '26px system-ui'; g2.fillStyle = '#555'; g2.fillText('M5STACK · N9301', W / 2, 150);
    }) });
    const side = M.white();
    const body = new THREE.Mesh(new THREE.BoxGeometry(w, d, h), [side, side, side, side, top, side]);
    body.castShadow = body.receiveShadow = true; at(body, w / 2, d / 2, h / 2); g.add(body);
    const jack = alongX(cyl(3, 2.5, M.black())); at(jack, 1.25 - 1.3, d / 2, 4); g.add(jack);   // socket face flush with x = 0
    const grove = box(2.5, 10, 6, M.white()); at(grove, w - 1.2, d / 2, 4); g.add(grove);
    for (let i = 0; i < 4; i++) { const p = box(1.2, 1, 3, M.gold()); at(p, w - 0.8, d / 2 - 3 + i * 2, 4); g.add(p); }
    const sd = box(12, 1, 2.5, M.metal(0x999999)); at(sd, w / 2, d + 0.4, 3); g.add(sd);
    return g;
  },
  speakerModule({ w, d, h }) {
    // standing against the left wall: PCB in the yz plane at the +x side, speaker cone facing -x (the grille)
    const g = new THREE.Group();
    const board = pcb(d, h, '#1b7a3e', '#eef8ee', '3W speaker', 'spk');
    board.rotation.set(Math.PI / 2, 0, Math.PI / 2, 'ZYX');   // geometry x→y, y→z, z→x: board stands in the yz plane
    at(board, w - 0.8, d / 2, h / 2); g.add(board);
    const cone = new THREE.MeshStandardMaterial({ roughness: 0.8, map: canvasTex('cone', [256, 256], (g2, W, H) => {
      const r = W / 2; g2.fillStyle = '#111'; g2.fillRect(0, 0, W, H);
      for (let i = 0; i < 12; i++) { g2.strokeStyle = i % 2 ? '#2a2a2a' : '#0a0a0a'; g2.lineWidth = 6; g2.beginPath(); g2.arc(r, r, r - 8 - i * 9, 0, 7); g2.stroke(); }
      g2.fillStyle = '#3a3a3a'; g2.beginPath(); g2.arc(r, r, 30, 0, 7); g2.fill();
    }) });
    const spk = new THREE.Mesh(new THREE.CylinderGeometry(14, 14, 8, 48), [M.black(), cone, M.black()]);
    alongX(spk); at(spk, w - 1.6 - 4, 16, 19); spk.castShadow = true; g.add(spk);   // +y cap (index 1) faces -x after rotation: cone toward the grille
    const jack = alongX(cyl(3.2, 9, M.black())); at(jack, w - 1.6 - 4.5, 38, 9); g.add(jack);
    const amp = box(1.2, 5, 5, M.black()); at(amp, w - 1.6 - 0.6, 36, 26); g.add(amp);
    return g;
  },
  usbSpeaker({ w, d, h }) {
    // small black stereo box standing against the left wall, drivers facing -x (the grille), USB + P2 leads out the back
    const g = new THREE.Group();
    const grilleTex = new THREE.MeshStandardMaterial({ roughness: 0.7, map: canvasTex('spkgrille', [256, 256], (g2, W, H) => {
      g2.fillStyle = '#222'; g2.fillRect(0, 0, W, H); g2.fillStyle = '#060606';
      for (let y = 10; y < H; y += 14) for (let x = 10 + (y / 14 % 2) * 7; x < W; x += 14) { g2.beginPath(); g2.arc(x, y, 4, 0, 7); g2.fill(); }
    }) });
    const side = M.plastic(0x1c1c1c, { roughness: 0.5 });
    const body = new THREE.Mesh(new THREE.BoxGeometry(w, d, h), [side, grilleTex, side, side, side, side]);   // -x face gets the grille
    body.castShadow = body.receiveShadow = true; at(body, w / 2, d / 2, h / 2); g.add(body);
    for (const y of [d * 0.27, d * 0.73]) { const ring = alongX(cyl(h * 0.36, 0.6, M.plastic(0x444444), 48)); at(ring, 0.3, y, h / 2); g.add(ring); }
    const usb = alongX(cyl(1.6, 10, M.plastic(0x333333))); at(usb, w + 5, d * 0.3, 4); g.add(usb);
    const p2 = alongX(cyl(1.2, 10, M.plastic(0x333333))); at(p2, w + 5, d * 0.7, 4); g.add(p2);
    return g;
  },
  jack({ w, d, h }) {
    // panel-mount 3.5 mm socket along x: threaded barrel through the wall (x 3..5), nut outside, body + solder lugs inside
    const g = new THREE.Group(); const cy = d / 2, cz = h / 2;
    const barrel = alongX(cyl(3, 7, M.metal(0xbfbfbf), 32)); at(barrel, 3.5, cy, cz); g.add(barrel);
    const nut = alongX(cyl(4.5, 2, M.metal(0xa8a8a8), 6)); at(nut, 2, cy, cz); g.add(nut);
    const face = alongX(cyl(3.6, 1, M.black(), 32)); at(face, 0.5, cy, cz); g.add(face);
    const body = box(w - 7, 7, 6, M.black()); at(body, 7 + (w - 7) / 2, cy, cz); g.add(body);
    for (let i = 0; i < 3; i++) { const lug = box(2, 0.5, 3, M.metal(0xd4af37)); at(lug, w - 1.5, cy - 2.5 + i * 2.5, cz - 4); g.add(lug); }
    return g;
  },
  // axis 'z+' (default) points the shaft up; 'x+' lays it on its side pointing out of the right wall.
  // Built along +z about a centred cross-section, then turned, so the shaft always exits the panel.
  pot({ w, d, h, t = 2, axis = 'z+' }) {
    const g = new THREE.Group(); const inner = new THREE.Group(); g.add(inner);
    if (axis === 'x+') { inner.rotation.y = Math.PI / 2; inner.position.set(0, d / 2, h / 2); }
    else inner.position.set(w / 2, d / 2, 0);
    const cx = 0, cy = 0; const gg = inner;
    const can = alongZ(cyl(8, 10, M.metal(0xb0b0b0))); at(can, cx, cy, 5); gg.add(can);
    const bush = alongZ(cyl(3.5, 8, M.metal(0xd8d8d8))); at(bush, cx, cy, 14); gg.add(bush);
    const nut = alongZ(cyl(5.5, 2, M.metal(0xc0c0c0), 6)); at(nut, cx, cy, 17); gg.add(nut);
    const shaft = alongZ(cyl(3, 14, M.metal(0xdddddd))); at(shaft, cx, cy, 23); gg.add(shaft);
    const knurl = new THREE.MeshStandardMaterial({ color: 0xe0e0e0, metalness: 0.95, roughness: 0.25, bumpScale: 0.3, bumpMap: canvasTex('knurl', [256, 64], (g2, W, H) => {
      for (let x = 0; x < W; x++) { const v = 128 + 120 * Math.sin(x * Math.PI / 4); g2.fillStyle = `rgb(${v},${v},${v})`; g2.fillRect(x, 0, 1, H); }
    }, { repeat: 8, srgb: false }) });
    const knob = alongZ(cyl(12, 12, knurl, 64)); at(knob, cx, cy, 18 + 6); gg.add(knob);
    const cap = alongZ(cyl(12.2, 1.5, M.metal(0xeeeeee), 64)); at(cap, cx, cy, 30 - 0.75); gg.add(cap);
    const pointer = box(1.2, 8, 0.4, M.black()); at(pointer, cx, cy + 6, 30 + 0.2); gg.add(pointer);
    for (let i = 0; i < 3; i++) { const leg = box(2.5, 0.6, 5, M.metal()); at(leg, cx - 5 + i * 5, cy - 8.5, 3); gg.add(leg); }
    return g;
  },
  rocker({ w, d, h }) {
    // axis along y: body inside (y 0..22), bezel outside the wall (y ≈ 22..24)
    const g = new THREE.Group(); const cx = w / 2, cz = h / 2;
    const body = cyl(10, 21, M.black()); at(body, cx, 10.5, cz); g.add(body);
    const bezel = cyl(11.5, 2, M.black(), 48); at(bezel, cx, d - 1, cz); g.add(bezel);
    const cap = box(12, 2.5, 16, M.plastic(0xc62828)); cap.rotation.x = 0.25; at(cap, cx, d + 0.4, cz); g.add(cap);
    const mark = box(1.2, 0.6, 5, M.white()); at(mark, cx, d + 1.75, cz + 4); g.add(mark);
    for (let i = 0; i < 2; i++) { const tab = box(6, 6, 0.8, M.metal()); at(tab, cx, 3, cz - 4 + i * 8); g.add(tab); }
    return g;
  },
  // axis 'y-' (default) points the dome out of the front wall; 'x+' turns it to exit the right wall.
  // Built along +y from the dome about a centred cross-section, then turned so the dome leads.
  led({ w, d, h, axis = 'y-' }) {
    const g = new THREE.Group(); const inner = new THREE.Group(); g.add(inner);
    if (axis === 'x+') { inner.rotation.z = Math.PI / 2; inner.position.set(w, d / 2, h / 2); }
    else inner.position.set(w / 2, 0, h / 2);
    const cx = 0, cz = 0, gg = inner;
    const glass = new THREE.MeshPhysicalMaterial({ color: 0xffffff, transmission: 0.7, thickness: 2, roughness: 0.15, emissive: 0x2244ff, emissiveIntensity: 0.6 });
    const body = cyl(2.5, 5, glass, 32); at(body, cx, 3.5, cz); gg.add(body);
    const dome = new THREE.Mesh(new THREE.SphereGeometry(2.5, 32, 16, 0, Math.PI * 2, 0, Math.PI / 2), glass); dome.rotation.x = -Math.PI / 2; at(dome, cx, 1, cz); gg.add(dome);
    const flange = cyl(2.9, 0.8, glass, 32); at(flange, cx, 6, cz); gg.add(flange);
    for (let i = 0; i < 4; i++) { const leg = box(0.5, 6, 0.5, M.metal(0xbbbbbb)); at(leg, cx - 1.9 + i * 1.27, 9.5, cz); gg.add(leg); }
    return g;
  },
};

export function buildPart(p) {
  const [, , , w, d, h] = p.box;
  const b = builders[p.kind];
  if (!b) { const m = box(w, d, h, M.plastic(p.color, { transparent: true, opacity: 0.45 })); at(m, w / 2, d / 2, h / 2); const g = new THREE.Group(); g.add(m); return g; }
  return b({ w, d, h, axis: p.axis });
}
