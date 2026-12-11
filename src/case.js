// DIY Yoto-style jukebox case. Parametric, deterministic: `bun src/case.js` → out/<variant>/{shell,base}.stl (mm) + layout.json,
// plus dist/ (static viewer site). Two printed parts, no screws: `shell` (walls + sloped top) and `base` (snap-in bottom plate).
// Print: shell on its BACK wall (no supports), base flat. PETG or PLA, 0.2 mm layers, 3 walls.
import Module from 'manifold-3d';
import { mkdirSync, writeFileSync, readFileSync } from 'node:fs';
import { createHash } from 'node:crypto';

const wasm = await Module();
wasm.setup();
const { Manifold, CrossSection } = wasm;

// ───────────────────────── parameters (mm) ─────────────────────────
const BASE = {
  W: 110, D: 110, Hf: 35, Hb: 70,  // outer width, depth (front→back), front/back height
  t: 2.0, r: 6,                    // wall thickness, footprint corner radius
  // playing-card pocket on the slope (ISO ID-1 card 85.6 × 54 × 0.76)
  card: { w: 87, h: 55.5, depth: 1.5, pad: 2.0, s0: 30, notchR: 9, notchX: 110 / 2 + 28, notchDepth: 3.0 },
  // RC522 reader (60 × 40 × 1.6) on rails under the slope pad, antenna toward the front
  reader: { w: 60, h: 40, pcb: 1.6, gap: 5.0, lip: 1.5, rail: 2.2, s0: 32 },   // gap from the slope's outer face: slope 2.1 + pad 2.0 + 0.9 air
  // card deck: slot at the back, leaning back
  deck: { w: 88, g: 16, wall: 2, zb: 33, y0: 80, lean: 12 },
  // base plate snap: side nubs into wall windows, ribs above as stops
  base: { clear: 0.2, inset: 1.0, nub: 0.8, nubLen: 10, nubY: [25, 85] },
  led: { x: 18, z: 24, d: 5.1 },                 // front wall, 5 mm RGB LED press fit
  rocker: { x: 110 - 13.2, z: 16, d: 20.4 },       // back wall, KCD1-105 20 mm round rocker (setup switch); null to omit
  btn: { y: 50, z: 20, d: 6 },                   // right wall, tactile setup button press fit (measure your switch!); null to omit
  pot: { s: 15.5, d: 7.4 },                      // on the slope, centred, below the card pocket; M7 bushing, 6 mm shaft, knob Ø24 (COM-10001)
  usb: { y: 80.5, z: 18, w: 13, h: 8 },          // left wall, ESP32 USB-C (power + flashing)
  breadboard: { x: 4, y: 51.3, w: 82, d: 55, h: 10 },  // reference only + guide ribs
};

// audio variants: what sits on the left wall and whether the SD module exists
const VARIANTS = {
  // M5 Audio Player Unit (decoder + microSD + 3.5 mm out) feeding the micro:bit speaker module (amp + speaker + switched
  // headphone jack). No SD module on the ESP32, no SPI sharing, no MP3 decoding. Unit lies on the base, right-front.
  m5_microbit: {
    label: 'M5 player (decoder + SD) + micro:bit module (amp + speaker + P2 jack)',
    jack: { y: 44, z: 12, d: 7 },                          // speaker module's 3.5 mm socket through the wall — measure!
    grille: { y: 22, z: 22, hole: 3, pitch: 4.5, R: 13 },
    ghosts: (P, t) => [
      { kind: 'm5unit', name: 'M5 Audio Player Unit 48×24×8 (base, right-front)', color: 0xab47bc, box: [58, 24, P.base.inset + t, 48, 24, 8] },
      { kind: 'speakerModule', fit: 'through', name: 'speaker module + P2 jack (left wall, measure!)', color: 0x66bb6a, box: [t, 6, P.base.inset + t, 12, 44, 30] },
    ],
  },
  // M5 player + second-hand USB-powered mini speaker with a P2 input, plus a switched P2 panel socket for headphones.
  // Speaker placeholder 28 × 44 × 30 standing behind the grille — measure the real one.
  m5_usbspk: {
    label: 'M5 player (decoder + SD) + USB mini speaker (P2 in) + switched P2 socket',
    jack: { y: 9, z: 14, d: 6.5 },                         // panel socket (PJ-392 type, M6 thread) through the left wall, front
    grille: { y: 32, z: 22, hole: 3, pitch: 4.5, R: 15 },
    ghosts: (P, t) => [
      { kind: 'm5unit', name: 'M5 Audio Player Unit 48×24×8 (base, right-front)', color: 0xab47bc, box: [58, 24, P.base.inset + t, 48, 24, 8] },
      { kind: 'usbSpeaker', fit: 'through', name: 'USB mini speaker, P2 in (left wall, measure!)', color: 0x66bb6a, box: [t, 14, P.base.inset + t, 28, 36, 30] },
      { kind: 'jack', fit: 'through', name: 'P2 panel socket, switched (left wall)', color: 0xf48fb1, box: [-3, 9 - 4, 14 - 4, 3 + t + 14, 8, 8] },
    ],
  },
  // micro:bit 3 W speaker module (PR2028) alone: ESP32 DAC → module IN; ESP32 decodes MP3 from its own SD module
  microbit: {
    label: 'ESP32 decodes MP3 (SD module) + micro:bit module (amp + speaker + P2 jack)',
    jack: { y: 44, z: 12, d: 7 },                          // module's 3.5 mm socket through the wall — measure!
    grille: { y: 22, z: 22, hole: 3, pitch: 4.5, R: 13 },
    btn: null,                                             // dac firmware has no setup button: the rocker triggers Wi-Fi setup instead
    sd: true,
    ghosts: (P, t) => [
      { kind: 'sdModule', name: 'microSD module, upside down, Dupont connectors up (base, right-front)', color: 0xab47bc, box: [64, 24, P.base.inset + t, 42, 24, 24] },
      { kind: 'speakerModule', fit: 'through', name: 'speaker module + P2 jack (left wall, measure!)', color: 0x66bb6a, box: [t, 6, P.base.inset + t, 12, 44, 30] },
    ],
  },
  // M5Stack Audio Player Unit U197 (N9301, 48 × 24 × 8): own microSD, UART control, 3.5 mm out → external (Bluetooth) speaker.
  // No SD module, no SPI sharing, no MP3 decoding on the ESP32. Unit lies on the base with its jack end at the left wall.
  m5player: {
    label: 'M5 player (decoder + SD) → P2 → external powered speaker',
    jack: { y: 36, z: 7, d: 7 },                           // unit's own 3.5 mm jack, centred on its 24×8 end face (M5 U197 drawing)
    grille: null,
    rocker: null,                                          // no off switch: the setup button alone does pause/restart/Wi-Fi setup
    sd: false,
    ghosts: (P, t) => [
      { kind: 'm5unit', fit: 'through', name: 'M5 Audio Player Unit 48×24×8 (base, jack → left wall)', color: 0x66bb6a, box: [t, 24, P.base.inset + t, 48, 24, 8] },
    ],
  },
  // ESP32 decodes MP3 itself (own SD module, no N9301) → internal DAC (GPIO25, mono) → mono jack →
  // external AUX-equipped powered speaker. No rocker: the setup button alone does pause/restart/Wi-Fi
  // setup, on GPIO26 since GPIO25 is taken by the DAC.
  dacplayer: {
    label: 'ESP32 decodes MP3 (SD module) → mono jack → external AUX speaker',
    jack: { y: 9, z: 14, d: 6.5 },                          // mono panel jack through the left wall, front — measure your part!
    grille: null,
    rocker: null,
    btn: { y: 75, z: 20, d: 6 },                            // moved back from the BASE default: clears the SD module ghost
    sd: true,
    ghosts: (P, t) => [
      { kind: 'sdModule', name: 'microSD module, upside down, Dupont connectors up (base, right-front)', color: 0xab47bc, box: [64, 24, P.base.inset + t, 42, 24, 24] },
      { kind: 'jack', fit: 'through', name: 'mono jack, panel mount (left wall, measure!)', color: 0xf48fb1, box: [-3, 9 - 4, 14 - 4, 3 + t + 14, 8, 8] },
    ],
  },
  // ESP32 decodes MP3 itself (own SD module, no N9301) → internal DAC (GPIO25, mono) → a Rockbox Cube
  // (59×59×59 mm) mounted fully inside, fed by a short internal AUX lead and an internal USB-5V tap off
  // the jukebox's own rail — no external jack, no external USB, nothing pokes through the wall at all.
  // Third attempt — the first two were wrong (guessed the cube's speaker face, then guessed a flattened
  // slope nobody wanted). Per the actual photos: the cube and the breadboard sit side by side on the
  // floor (a "T" footprint, not stacked), and the slope/reader/card ride on top of THAT base, same depth
  // (110 mm) as every other variant — only the width grows a little, to fit the cube and the real 82 mm
  // breadboard side by side, and the back wall grows to carry a slope that's if anything steeper than the
  // original 17.7°. The card deck sits above the cube, in the headroom the taller back wall now has.
  // The pot moves off the slope entirely — mounted straight up through the roof instead of normal to the
  // sloped surface, since it needs to clear the cube below it rather than follow the slope's angle.
  // Fourth attempt, now from an exact diagram: four quadrants. Left-front: the slope, card and reader
  // (unchanged Hf — they never needed the taller front, that was my own mistake). Right-front: the
  // breadboard, the knob (vertical, off the slope), the SD module. Left-back: the cube. Right-back: the
  // deck, at the same (low) height as the cube beside it, not stacked above it. Only the back wall grows,
  // for the cube; the width grows to fit the cube and deck side by side back there.
  dac_cube: {
    label: 'ESP32 decodes MP3 (SD module) → Rockbox Cube speaker, fully internal, no screws',
    // D grows a little over the stock 110 mm (and Hb with it, keeping the same ~30° slope) — the left
    // column stacks the card/reader's own footprint *in front of* the cube, front-to-back, and 110 mm
    // isn't enough depth to hold an 85.6 mm card's footprint on the slope AND a 59 mm cube behind it
    // without the two colliding; this is the minimum bump the fit check converges on.
    W: 125, D: 128, Hb: 108,
    card: { w: 56, h: 88, depth: 1.5, pad: 2.0, s0: 8, notchR: 9, notchX: 50, notchDepth: 3.0, x: 3 },   // portrait, left-front
    reader: { w: 60, h: 40, pcb: 1.6, gap: 5.0, lip: 1.5, rail: 2.2, s0: 10, x: 2 },                     // under the card, left-front (PCB is 60 mm, not the card's 56); x:2 clears the left wall
    pot: { s: 20, x: 100, d: 7.4, flat: true },                // right-front; vertical, not through the slope
    deck: { w: 56, x: 68, g: 16, wall: 2, zb: 3, y0: 100, lean: 12 },   // right-back, same floor level as the cube beside it (x:68 clears the cube's right edge)
    jack: null,
    grille: { y: 32.5, z: 32.5, hole: 3, pitch: 4.5, R: 26, wall: 'back' },   // behind the cube's mesh-wrapped face
    rocker: null,
    btn: { y: 40, z: 20, d: 6 },                               // right wall, front — clear of the deck/cube further back
    sd: true,
    breadboard: { x: 4, y: 5, w: 82, d: 55, h: 10 },           // the real 82mm breadboard, front (floor level, under the slope's recess)
    cube: { x: 7, y: 63, z: 3, w: 59, d: 59, h: 59 },          // left-back, behind the card/reader/breadboard's own footprint; 1mm short of the perforated back wall
    ghosts: (P, t) => [
      { kind: 'sdModule', name: 'microSD module, upside down, Dupont connectors up (base, right-front)', color: 0xab47bc, box: [95, 40, P.base.inset + t, 24, 20, 10] },
      { kind: 'cubeSpeaker', fit: 'inside', pad: 0, name: "Rockbox Cube 59×59×59 mm (internal, measure yours — port-face layout assumed, not confirmed)", color: 0x66bb6a, box: [P.cube.x, P.cube.y, P.cube.z, P.cube.w, P.cube.d, P.cube.h] },
    ],
  },
};

const BIG = 400;

function build(P) {
  const a = Math.atan2(P.Hb - P.Hf, P.D);          // slope angle
  const aDeg = a * 180 / Math.PI;
  const { W, D, Hf, Hb, t } = P;

  // ───────────────────────── helpers ─────────────────────────
  const box = (x0, y0, z0, x1, y1, z1) => Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0]);
  const roundRect = (w, d, r) => CrossSection.square([w - 2 * r, d - 2 * r], true).offset(r, 'Round', 2, 32).translate([w / 2, d / 2]);
  // polygon in (y,z) extruded along x: local (x,y,z) → box (z,x,y)
  const yzPrism = (pts, x0, x1) => Manifold.extrude(new CrossSection([pts]), x1 - x0).rotate([90, 0, 0]).rotate([0, 0, 90]).translate([x0, 0, 0]);
  // local slope frame: x along width, y = distance up the slope from the front edge, z = outward normal
  const onSlope = (m) => m.rotate([aDeg, 0, 0]).translate([0, 0, Hf]);
  const zTop = (y) => Hf + (Hb - Hf) * y / D;
  // cylinder along an axis, from the wall outward through it
  const holeX = (x, y, z, d, len) => Manifold.cylinder(len, d / 2, d / 2, 48).rotate([0, 90, 0]).translate([x, y, z]);
  const holeY = (x, y, z, d, len) => Manifold.cylinder(len, d / 2, d / 2, 48).rotate([-90, 0, 0]).translate([x, y, z]);

  // ───────────────────────── shell ─────────────────────────
  const outerWedge = yzPrism([[0, 0], [D, 0], [D, Hb], [0, Hf]], 0, W)
    .intersect(Manifold.extrude(roundRect(W, D, P.r), Hb));
  const tz = t / Math.cos(a);
  const innerWedge = yzPrism([[t, -1], [D - t, -1], [D - t, zTop(D - t) - tz], [t, zTop(t) - tz]], -1, W + 1)
    .intersect(Manifold.extrude(roundRect(W - 2 * t, D - 2 * t, P.r - t).translate([t, t]), Hb).translate([0, 0, -1]));
  let shell = outerWedge.subtract(innerWedge);

  // deck slot (leaning back): walls unioned, cavity cut through the slope; null to omit (no spare-card
  // storage — e.g. dac_cube, where an 88 mm-wide deck and the speaker can't both fit the depth)
  if (P.deck) {
    const { w, g, wall, zb, y0, lean, x: dx = (W - w) / 2 } = P.deck;   // x: override to offset sideways, default centred
    const place = (m) => m.rotate([-lean, 0, 0]).translate([dx, y0, zb]);
    const outer = place(box(-wall, -wall, -wall, w + wall, g + wall, BIG)).intersect(outerWedge);
    const cavity = place(box(0, 0, 0, w, g, BIG));
    shell = shell.add(outer).subtract(cavity);
  }

  // reader rails under the slope: two C-rails + front end stops; PCB slides in from the back
  {
    const { w, h, pcb, gap, lip, rail, s0, x: rx = (W - w) / 2 } = P.reader;   // x: override to offset sideways, default centred
    const zBot = -gap - pcb, zLip = zBot - lip;
    const len = h + 6;
    const railAt = (xe, dir) => { // dir = -1 left rail, +1 right rail
      const body = box(0, 0, zLip, rail, len, 0).translate([dir < 0 ? xe - 0.3 - rail : xe + 0.3, s0 - 2, 0]);
      const lipBar = box(0, 0, zLip, lip + 0.3, len, zBot - 0.2).translate([dir < 0 ? xe - 0.3 : xe - lip, s0 - 2, 0]);
      const stop = box(0, 0, zLip, 4, 2, 0).translate([dir < 0 ? xe - 0.3 : xe - 3.7, s0 - 2, 0]);
      return Manifold.union([body, lipBar, stop]);
    };
    const xl = rx, xr = rx + w;
    shell = shell.add(onSlope(Manifold.union([railAt(xl, -1), railAt(xr, +1)])).intersect(outerWedge));
  }

  // card pocket + thumb notch. The slope is only 2.1 mm thick, so a 2 mm pad is added underneath the pocket
  // area first: pocket floor = 2.6 mm, notch floor = 1.1 mm, nothing breaks through to the reader.
  {
    const { w, h, depth, pad, s0, notchR, notchX, notchDepth, x: cx = (W - w) / 2 } = P.card;   // x: override to offset sideways
    const padBlock = box(cx - 4, s0 - 1, -(tz + pad), cx + w + 4, s0 + h + 4, 0);
    shell = shell.add(onSlope(padBlock).intersect(outerWedge));
    const pocket = box(cx, s0, -depth, cx + w, s0 + h, 50);
    const notch = Manifold.cylinder(50 + notchDepth, notchR, notchR, 48).translate([notchX, s0, -notchDepth]);   // notchX stays absolute world-X
    shell = shell.subtract(onSlope(pocket.add(notch)));
  }

  // base-plate stops (ribs) and snap windows
  {
    const { inset, nubLen, nubY } = P.base;
    const zPlate = inset + t;                    // plate top
    const rib = (x0, y0, x1, y1) => box(x0, y0, zPlate + 0.3, x1, y1, zPlate + 2.3);
    shell = shell.add(Manifold.union([
      rib(W - t - 1.5, 12, W - t, 20), rib(W - t - 1.5, 60, W - t, 68),       // right wall
      rib(24, t, 32, t + 1.5), rib(W - 32, t, W - 24, t + 1.5),               // front wall
      rib(40, D - t - 1.2, 48, D - t), rib(62, D - t - 1.2, 70, D - t),         // back wall (between the breadboard guide ribs)
    ]).intersect(outerWedge));
    for (const y of nubY) {
      shell = shell.subtract(box(-1, y - nubLen / 2 - 0.3, inset + 0.2, t + 1, y + nubLen / 2 + 0.3, zPlate + 0.2));
      shell = shell.subtract(box(W - t - 1, y - nubLen / 2 - 0.3, inset + 0.2, W + 1, y + nubLen / 2 + 0.3, zPlate + 0.2));
    }
  }

  // panel holes
  {
    const { led, rocker, btn, pot, usb, jack, grille } = P;
    shell = shell.subtract(holeY(led.x, -1, led.z, led.d, t + 2));
    if (rocker) shell = shell.subtract(holeY(rocker.x, D - t - 1, rocker.z, rocker.d, t + 2));
    if (btn) shell = shell.subtract(holeX(W - t - 1, btn.y, btn.z, btn.d, t + 2));
    // flat: a straight vertical bore through the roof at world (pot.x ?? W/2, pot.s), independent of the
    // slope's own angle — for when the pot needs to clear something underneath it rather than follow it.
    if (pot.flat) shell = shell.subtract(Manifold.cylinder(Hb + 20, pot.d / 2, pot.d / 2, 48).translate([pot.x ?? W / 2, pot.s, -5]));
    else shell = shell.subtract(onSlope(Manifold.cylinder(2 * t + 20, pot.d / 2, pot.d / 2, 48).translate([W / 2, pot.s, -t - 10])));
    shell = shell.subtract(box(-1, usb.y - usb.w / 2, usb.z - usb.h / 2, t + 1, usb.y + usb.w / 2, usb.z + usb.h / 2));
    if (jack) shell = shell.subtract(holeX(-1, jack.y, jack.z, jack.d, t + 2));
    if (grille) {
      const { y: gy, z: gz, hole, pitch, R, wall = 'left' } = grille;
      const holes = [];
      const n = Math.ceil(R / pitch);
      for (let i = -n; i <= n; i++) for (let j = -n; j <= n; j++) {
        const a = gy + (i + (j & 1) * 0.5) * pitch, b = gz + j * pitch * 0.866;
        if (Math.hypot(a - gy, b - gz) <= R) holes.push(wall === 'back' ? holeY(a, D - t - 1, b, hole, t + 2) : holeX(-1, a, b, hole, t + 2));
      }
      shell = shell.subtract(Manifold.union(holes));
    }
  }

  // internal speaker pocket (e.g. a Rockbox Cube): snug printed walls on 3 sides sized to the part
  // itself, no screws — the 4th side is the back wall (already perforated by the grille above), and
  // it rests on the base plate like the breadboard does elsewhere; a dab of foam tape under it (same
  // trick) handles the vertical hold, the walls alone stop any sideways sliding.
  if (P.cube) {
    const { x, y, z, w, d, h } = P.cube;
    const wallT = 1.2;
    const pocket = Manifold.union([
      box(x - wallT, y, z, x, y + d, z + h),             // left wall
      box(x + w, y, z, x + w + wallT, y + d, z + h),     // right wall
      box(x - wallT, y - wallT, z, x + w + wallT, y, z + h),   // front wall (closes the open side)
    ]).intersect(outerWedge);
    shell = shell.add(pocket);
  }

  // ───────────────────────── base plate ─────────────────────────
  let base;
  {
    const { clear, inset, nub, nubLen, nubY } = P.base;
    const w = W - 2 * t - 2 * clear, d = D - 2 * t - 2 * clear;
    base = Manifold.extrude(roundRect(w, d, P.r - t - clear), t).translate([t + clear, t + clear, inset]);
    const nubs = [];
    for (const y of nubY) {
      // ramped nubs: full height at the wall, chamfered so the plate pushes in and the wall springs back
      const prof = [[0, 0], [nub + clear, 0.5], [nub + clear, t - 0.3], [0, t - 0.3]];
      const left = Manifold.extrude(new CrossSection([prof]), nubLen).rotate([90, 0, 0]).rotate([0, 0, 180])
        .translate([t + clear, y + nubLen / 2, inset]);
      const right = Manifold.extrude(new CrossSection([prof]), nubLen).rotate([90, 0, 0])
        .translate([W - t - clear, y - nubLen / 2, inset]);
      nubs.push(left, right);
    }
    base = base.add(Manifold.union(nubs));
    // breadboard guide ribs (L at the two back corners, 0.4 mm off the board), 1 mm tall. Capped to a short
    // run past the board's back edge (just enough to locate it) rather than the full plate depth, so they
    // don't reach into whatever sits behind the breadboard (e.g. dac_cube's speaker).
    const bb = P.breadboard, z0 = inset + t, yb = bb.y + bb.d;
    const yMax = Math.min(D - t - clear - 0.2, yb + 20, (P.cube?.y ?? Infinity) - 1);
    base = base.add(Manifold.union([
      box(bb.x - 1.6, yb + 0.4, z0, bb.x + 10, yMax, z0 + 1), box(bb.x - 1.6, yb - 10, z0, bb.x - 0.4, yMax, z0 + 1),
      box(bb.x + bb.w - 10, yb + 0.4, z0, bb.x + bb.w + 1.6, yMax, z0 + 1), box(bb.x + bb.w + 0.4, yb - 10, z0, bb.x + bb.w + 1.6, yMax, z0 + 1),
    ]));
  }

  // reference parts for the viewer (ghost boxes), same coordinates as the STLs
  const layout = {
    slopeDeg: +aDeg.toFixed(1), outer: [W, D, Hf, Hb], tiltSlopeFrame: { originZ: Hf, rotX: aDeg },
    parts: [
      // card's physical size never changes (ISO ID-1, 85.6 x 54); orientation does — landscape (long side
      // across the width) by default, portrait when a variant's pocket is narrower than it is deep.
      { kind: 'card', fit: 'outside', name: 'playing card (in pocket)', color: 0xffffff, slope: true,
        box: (() => { const [cx, cy] = P.card.w > P.card.h ? [85.6, 54] : [54, 85.6]; const px = P.card.x ?? (W - P.card.w) / 2 + (P.card.w - cx) / 2; return [px, P.card.s0 + 0.7, -P.card.depth, cx, cy, 0.76]; })() },
      { kind: 'rc522', pad: 0, name: 'RC522 reader + Dupont connectors (rails under pocket)', color: 0x4fc3f7, slope: true,
        box: (() => { const rx = P.reader.x ?? (W - P.reader.w) / 2 + (P.reader.w - 60) / 2; return [rx, P.reader.s0, -P.reader.gap - 1.6, 60, 40, 1.6]; })(),
        extra: (() => { const rx = P.reader.x ?? (W - P.reader.w) / 2 + (P.reader.w - 60) / 2; return [[rx + 30 - 10.2, P.reader.s0 + 40 - 5.1, -P.reader.gap - 1.6 - 27, 20.4, 3.2, 27]]; })() },   // 8-pin header + female Dupont housings + wire exit below the PCB
      { kind: 'breadboard', pad: 0.3, name: 'breadboard (stuck to base)', color: 0xffee58, box: [P.breadboard.x, P.breadboard.y, P.base.inset + t, P.breadboard.w, P.breadboard.d, P.breadboard.h] },
      { kind: 'esp32', fit: 'through', name: 'ESP32 (USB-C → left wall)', color: 0xef5350, box: [P.breadboard.x - 1, P.breadboard.y + P.breadboard.d / 2 - 12.7, P.base.inset + t + 12.5, 55, 25.4, 4] },
      // same landscape/portrait awareness as the main card ghost above
      ...(P.deck ? [{ kind: 'deck', fit: 'outside', name: 'card deck (slot)', color: 0xffffff, deck: true,
          box: (() => { const cx = P.deck.w > 70 ? 85.6 : 54; return [(P.deck.w - cx) / 2, 2, 0.5, cx, 12, 54]; })() }] : []),
      ...P.ghosts(P, t),
      P.pot.flat
        ? { kind: 'pot', fit: 'through', name: 'volume pot + knob Ø24 (vertical, off the slope)', color: 0xffa726, box: [(P.pot.x ?? W / 2) - 12, P.pot.s - 12, zTop(P.pot.s) - 14, 24, 24, 30] }
        : { kind: 'pot', fit: 'through', name: 'volume pot + knob Ø24 (slope, centre)', color: 0xffa726, slope: true, box: [W / 2 - 12, P.pot.s - 12, -14, 24, 24, 14 + t + 14] },
      ...(P.rocker ? [{ kind: 'rocker', fit: 'through', name: 'rocker switch KCD1-105, Ø23 bezel (back wall)', color: 0x8d6e63, box: [P.rocker.x - 11.5, D - t - 22, P.rocker.z - 11.5, 23, 22 + t + 2, 23], fitBox: [P.rocker.x - 10, D - t - 22, P.rocker.z - 10, 20, 22 + t + 2, 20] }] : []),
      ...(P.btn ? [{ kind: 'button', fit: 'through', name: 'setup button, tactile (right wall — measure!)', color: 0x66bb6a, box: [W - t - 8, P.btn.y - 4, P.btn.z - 4, 8, 8, 8] }] : []),
      { kind: 'led', fit: 'through', name: 'RGB LED (front wall)', color: 0xf06292, box: [P.led.x - 2.5, -1, P.led.z - 2.5, 5, 2.5 + t + 8, 5] },
    ],
    deck: P.deck,
  };
  // ── fit check: every component must sit in free interior space (shell, base and other parts subtracted),
  // with `pad` mm of clearance. Parts that pass through a wall (knob, rocker bezel, LED dome, USB-C) are
  // checked for their inside portion only; cards live in the shell's recesses and must just not hit plastic.
  const pad = 0.6;
  const floor = box(-1, -1, -2, W + 1, D + 1, P.base.inset + t);
  const free = innerWedge.subtract(shell).subtract(base).subtract(floor);
  const deckPlace = (m) => m.rotate([-P.deck.lean, 0, 0]).translate([P.deck.x ?? (W - P.deck.w) / 2, P.deck.y0, P.deck.zb]);
  const world = (p, grow) => {
    const [x, y, z, w, d, h] = p.fitBox ?? p.box;
    const onPlate = !p.slope && !p.deck && z <= P.base.inset + t + 0.01;   // resting on the base: no clearance needed below
    let b = box(x - grow, y - grow, z - (onPlate ? 0 : grow), x + w + grow, y + d + grow, z + h + grow);
    for (const [ex, ey, ez, ew, ed, eh] of p.extra ?? []) b = b.add(box(ex - pad, ey - pad, ez - pad, ex + ew + pad, ey + ed + pad, ez + eh + pad));   // connectors etc.: full clearance
    return p.slope ? onSlope(b) : p.deck ? deckPlace(b) : b;
  };
  const fit = layout.parts.map(p => {
    const mode = p.fit ?? 'inside';
    const m = world(p, mode === 'outside' ? 0 : (p.pad ?? pad));
    const badSolid = mode === 'outside' ? m.intersect(shell)
      : mode === 'through' ? m.intersect(innerWedge).subtract(free)
      : m.subtract(free);
    const bad = badSolid.volume();
    const bb = bad > 0.5 ? badSolid.boundingBox() : null;
    return { part: p.name.replace(/ \(.*/, ''), mode, intrusion_mm3: +bad.toFixed(1), ...(bb ? { where: [bb.min, bb.max].map(v => v.map(n => +n.toFixed(1))) } : {}) };
  });
  const overlaps = [];
  for (let i = 0; i < layout.parts.length; i++) for (let j = i + 1; j < layout.parts.length; j++) {
    const v = world(layout.parts[i], pad / 2).intersect(world(layout.parts[j], pad / 2)).volume();
    if (v > 0.5) overlaps.push({ a: fit[i].part, b: fit[j].part, mm3: +v.toFixed(1) });
  }
  layout.fit = { pad, parts: fit, overlaps };
  return { shell, base, layout };
}

// ───────────────────────── export ─────────────────────────
function stl(m, name) {
  const mesh = m.getMesh();
  const nTri = mesh.numTri, v = mesh.vertProperties, idx = mesh.triVerts, np = mesh.numProp;
  const buf = new ArrayBuffer(84 + nTri * 50), dv = new DataView(buf);
  new Uint8Array(buf, 0, 80).set(new TextEncoder().encode(`jukebox ${name} mm`).subarray(0, 80));
  dv.setUint32(80, nTri, true);
  let o = 84;
  for (let i = 0; i < nTri; i++) {
    const p = [0, 1, 2].map(k => { const b = idx[3 * i + k] * np; return [v[b], v[b + 1], v[b + 2]]; });
    const ux = p[1][0] - p[0][0], uy = p[1][1] - p[0][1], uz = p[1][2] - p[0][2];
    const wx = p[2][0] - p[0][0], wy = p[2][1] - p[0][1], wz = p[2][2] - p[0][2];
    let nx = uy * wz - uz * wy, ny = uz * wx - ux * wz, nz = ux * wy - uy * wx;
    const l = Math.hypot(nx, ny, nz) || 1; nx /= l; ny /= l; nz /= l;
    for (const f of [nx, ny, nz, ...p[0], ...p[1], ...p[2]]) { dv.setFloat32(o, f, true); o += 4; }
    dv.setUint16(o, 0, true); o += 2;
  }
  return new Uint8Array(buf);
}

const report = {};
const hash = createHash('sha256');
const files = ['shell.stl', 'base.stl', 'layout.json'];
for (const [variant, V] of Object.entries(VARIANTS)) {
  const { shell, base, layout } = build({ ...BASE, ...V });
  const dir = `out/${variant}`;
  mkdirSync(dir, { recursive: true });
  report[variant] = {};
  for (const [name, m] of Object.entries({ shell, base })) {
    if (m.status() !== 'NoError') throw new Error(`${variant}/${name}: ${m.status()}`);
    writeFileSync(`${dir}/${name}.stl`, stl(m, name));
    report[variant][name] = { genus: m.genus(), grams_pla: +(m.volume() / 1000 * 1.24).toFixed(0), tris: m.getMesh().numTri };
  }
  writeFileSync(`${dir}/layout.json`, JSON.stringify(layout, null, 1));
  for (const f of files) hash.update(readFileSync(`${dir}/${f}`));
}

// static site for deploy: viewer + outputs, asset URLs versioned by content hash
{
  const build = hash.digest('hex').slice(0, 10);
  const variants = Object.fromEntries(Object.entries(VARIANTS).map(([k, v]) => [k, v.label]));
  for (const variant of Object.keys(VARIANTS)) {
    mkdirSync(`dist/out/${variant}`, { recursive: true });
    for (const f of files) writeFileSync(`dist/out/${variant}/${f}`, readFileSync(`out/${variant}/${f}`));
  }
  writeFileSync('dist/viewer.html', readFileSync('src/viewer.html', 'utf8')
    .replaceAll('__BUILD__', build).replace('__VARIANTS__', JSON.stringify(variants)));
  writeFileSync('dist/parts3d.js', readFileSync('src/parts3d.js'));
  report.build = build;
}
console.log(JSON.stringify(report, null, 1));

export const VARIANT_LABELS = Object.fromEntries(Object.entries(VARIANTS).map(([k, v]) => [k, v.label]));
