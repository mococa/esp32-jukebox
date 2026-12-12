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
  // Shape and footprint come from the user's own CAD draft: the exported STL of its base plate is a
  // rounded plate 8 × 15 units, and three parts independently fix the scale at ~10.7 mm/unit (the 5.5-unit
  // CubeBox is the real 59 mm cube; the 8 × 5-unit Protoboard is the real 82 × 55 mm breadboard). So the
  // case is 86 × 161 mm — NARROW and DEEP, not wide and square.
  //
  // That single fact drives the whole layout. At 86 mm the breadboard (82 mm) sets the width, and there is
  // room for exactly ONE column, so everything stacks front-to-back: card/reader on the slope in front,
  // cube directly behind it (which is why CubeBox and "RC522 under Slope" share an X range in every draft).
  // The side walls stay full height and the slope is a channel cut down between them — the notch's end
  // faces are the triangular "cheeks" visible in the renders. Behind the ramp the roof goes flat, because
  // a 59 mm cube needs a flat ceiling, not a tapered one.
  dac_cube: {
    label: 'ESP32 decodes MP3 (SD module) → Rockbox Cube speaker, fully internal, no screws',
    r: 5,   // not the shared 6: at 6 the notch cut grazes this corner's tessellation and manifold leaves a zero-volume flap standing up the wall
    // 88 wide (the 82 mm breadboard + walls), 162 deep, flat roof at 66 (the 59 mm cube + floor + wall).
    // Hf is the slope's LOW edge, where it meets the right wall; it climbs 20° across the width to the roof.
    W: 88, D: 162, Hf: 41.16, Hb: 66,
    notch: { axis: 'x', xBot: 88, run: 60, top: 63, y0: 0, y1: 98 },   // channel down the length; slope falls to the right wall.
    // y0:0 runs the cut clean through the front wall so its top edge just follows the slope — leaving the
    // front wall full height there would stand a 2 mm blade 22 mm proud of the slope at the low end.
    card: { w: 88, h: 55, depth: 1.5, pad: 2.0, s0: 5, notchR: 9, notchX: 46, notchDepth: 3.0, x: 4 },   // w runs along the depth now, h up the slope
    reader: { w: 60, h: 40, pcb: 1.6, gap: 5.0, lip: 1.5, rail: 2.2, s0: 14, x: 18 },                    // centred under the card, 60 mm edge along the depth
    pot: { y: 48, z: 26, d: 7.4, wall: 'right' },              // same face as the LED, shaft pointing out of it, centred on the card (which spans y 4-92)
    deck: { w: 56, g: 16, wall: 2, zb: 32, y0: 103, lean: 0, x: 4, axis: 'x' },   // back-left slot beside the cube, with its own floor at 32 (project: DeckFloor sits at Z~32)
    jack: null,
    // the speaker is mesh on every face, so vent every outside face that bounds it rather than cutting
    // one round patch. Not the left wall — the deck slot sits between it and the speaker.
    grille: { hole: 3, pitch: 4.5, R: 26, wrap: ['right', 'back'] },
    rocker: null,
    btn: { x: 13, y: 14, d: 6, wall: 'top' },                  // through the roof, front-left (project: X 4-6, Y 4-6 — moved inboard off the corner radius)
    sd: true,
    base: { clear: 0.2, inset: 1.0, nub: 0.8, nubLen: 10, nubY: [25, 85, 140], ribY: [[12, 20], [26, 34]] },   // three snaps, not two: at 162 mm deep the stock pair leaves the back 75 mm unheld
    usb: { y: 67.5, z: 18, w: 13, h: 8 },                      // left wall, on the ESP32's own short end (project: 'Wall With Usb for Esp' is the X=0 wall)
    led: { y: 11, z: 11, d: 5.1, wall: 'right' },              // right wall, front, low (project: Y 10-12, Z 10-12)
    breadboard: { x: 3, y: 40, w: 82, d: 55, h: 10 },          // mid-depth, not at the front (project: Y 43-96)
    cube: { x: 24, y: 98, z: 3, w: 59, d: 59, h: 59 },         // behind the channel, on the floor, deck tray to its left
    ghosts: (P, t) => [
      { kind: 'sdModule', name: 'microSD module, upside down, Dupont connectors up (floor, between breadboard and cube)', color: 0xab47bc, box: [10, 12, P.base.inset + t, 24, 20, 10] },
      { kind: 'cubeSpeaker', fit: 'inside', pad: 0, name: "Rockbox Cube 59×59×59 mm (internal, measure yours — port-face layout assumed, not confirmed)", color: 0x66bb6a, box: [P.cube.x, P.cube.y, P.cube.z, P.cube.w, P.cube.d, P.cube.h] },
    ],
  },
};

const BIG = 400;
// shell/base interference budget. With the nubs seating in their windows this is ~1 mm3 of touching
// faces; a real collision, or nubs missing their windows again, runs to tens of mm3.
const CLASH_MAX = 10;

function build(P) {
  const { W, D, Hf, Hb, t } = P;
  // P.notch (e.g. dac_cube): the shell is a flat-roofed box at height Hb everywhere, with the card's
  // ramp carved as a notch out of the front-left corner only (x0..x1, y:0..y1), rather than one
  // continuous slope across the whole footprint — a 59 mm cube needs a flat ceiling, not a tapered one,
  // and only the card itself needs to ride a slope at all. Without P.notch, this degenerates exactly to
  // the original single-wedge shell (rampY1 = D, shellHf = Hf): zero behaviour change for other variants.
  const flatRoof = !!P.notch;
  const sideways = flatRoof && P.notch.axis === 'x';
  const shellHf = flatRoof ? Hb : Hf;
  const shellA = Math.atan2(Hb - shellHf, D);                 // 0 when flat
  // The ramp's own run: along the depth for the default front-to-back slope, across the width when
  // axis:'x' — the card then lies lengthwise down the case and the slope falls away sideways toward
  // the xBot wall, so the channel's end caps (not its sides) are the visible triangular cheeks.
  const rampRun = sideways ? P.notch.run : (flatRoof ? P.notch.y1 : D);
  // notch.top: the height the ramp's high edge reaches. Keep it BELOW the roof — letting the ramp rise to
  // exactly Hb makes the two surfaces meet at a zero-thickness feather edge, which shows up as a stray
  // spike in the mesh and cannot be printed. Below the roof, the channel gets a clean vertical step.
  const rampTop = (sideways && P.notch.top) || Hb;
  const rampA = Math.atan2(rampTop - Hf, rampRun);
  const rampADeg = rampA * 180 / Math.PI;

  // ───────────────────────── helpers ─────────────────────────
  const box = (x0, y0, z0, x1, y1, z1) => Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0]);
  const roundRect = (w, d, r) => CrossSection.square([w - 2 * r, d - 2 * r], true).offset(r, 'Round', 2, 32).translate([w / 2, d / 2]);
  // polygon in (y,z) extruded along x: local (x,y,z) → box (z,x,y)
  const yzPrism = (pts, x0, x1) => Manifold.extrude(new CrossSection([pts]), x1 - x0).rotate([90, 0, 0]).rotate([0, 0, 90]).translate([x0, 0, 0]);
  // polygon in (x,z) extruded along y — the sideways ramp's own cross-section
  const xzPrism = (pts, y0, y1) => Manifold.extrude(new CrossSection([pts]), y1 - y0).rotate([90, 0, 0]).translate([0, y1, 0]);
  const shellZTop = (y) => shellHf + (Hb - shellHf) * y / D;
  // ramp frame, both axes: local x = across the ramp, y = up it from the low edge, z = outward normal.
  // axis:'x' adds a quarter turn so local y climbs toward −X (and local x runs along +Y) instead.
  const rampOnSlope = sideways
    ? (m) => m.rotate([rampADeg, 0, 0]).rotate([0, 0, 90]).translate([P.notch.xBot, P.notch.y0, Hf])
    : (m) => m.rotate([rampADeg, 0, 0]).translate([0, 0, Hf]);
  // cylinder along an axis, from the wall outward through it
  const holeX = (x, y, z, d, len) => Manifold.cylinder(len, d / 2, d / 2, 48).rotate([0, 90, 0]).translate([x, y, z]);
  const holeY = (x, y, z, d, len) => Manifold.cylinder(len, d / 2, d / 2, 48).rotate([-90, 0, 0]).translate([x, y, z]);

  // ───────────────────────── shell ─────────────────────────
  const outerWedge = yzPrism([[0, 0], [D, 0], [D, Hb], [0, shellHf]], 0, W)
    .intersect(Manifold.extrude(roundRect(W, D, P.r), Hb));
  const shellTz = t / Math.cos(shellA);
  let innerWedge = yzPrism([[t, -1], [D - t, -1], [D - t, shellZTop(D - t) - shellTz], [t, shellZTop(t) - shellTz]], -1, W + 1)
    .intersect(Manifold.extrude(roundRect(W - 2 * t, D - 2 * t, P.r - t).translate([t, t]), Hb).translate([0, 0, -1]));
  let shell = outerWedge.subtract(innerWedge);

  // deck slot (leaning back): walls unioned, cavity cut through the slope; null to omit (no spare-card
  // storage — e.g. dac_cube, where an 88 mm-wide deck and the speaker can't both fit the depth)
  if (P.deck) {
    const { w, g, wall, zb, y0, lean, axis, x: dx = (W - w) / 2 } = P.deck;   // x: override to offset sideways, default centred
    // axis:'x' turns the slot a quarter turn: the cards' width runs along the depth and the stack's
    // thickness across the width, so the tray fits a narrow strip beside something (e.g. the speaker).
    const place = (m) => axis === 'x'
      ? m.rotate([-lean, 0, 0]).rotate([0, 0, 90]).translate([dx + g, y0, zb])
      : m.rotate([-lean, 0, 0]).translate([dx, y0, zb]);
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
    shell = shell.add(rampOnSlope(Manifold.union([railAt(xl, -1), railAt(xr, +1)])).intersect(outerWedge));
  }

  // card pocket + thumb notch. The slope is only 2.1 mm thick, so a 2 mm pad is added underneath the pocket
  // area first: pocket floor = 2.6 mm, notch floor = 1.1 mm, nothing breaks through to the reader.
  {
    const { w, h, depth, pad, s0, notchR, notchX, notchDepth, x: cx = (W - w) / 2 } = P.card;   // x: override to offset sideways
    const rampTz = t / Math.cos(rampA);
    // keep the pad clear of the top of the ramp. Any of it that runs past the ramp's own length lands
    // beyond the notch cut, which then cannot trim it — it survives as a hairline fin standing from the
    // ramp's top edge up to the roof, the full length of the channel.
    const rampLen = rampRun / Math.cos(rampA);
    const padTop = Math.min(s0 + h + 4, rampLen - 1.5);
    const padBlock = box(cx - 4, s0 - 1, -(rampTz + pad), cx + w + 4, padTop, 0);
    shell = shell.add(rampOnSlope(padBlock).intersect(outerWedge));
    const pocket = box(cx, s0, -depth, cx + w, s0 + h, 50);
    const notch = Manifold.cylinder(50 + notchDepth, notchR, notchR, 48).translate([notchX, s0, -notchDepth]);   // notchX stays absolute world-X
    shell = shell.subtract(rampOnSlope(pocket.add(notch)));
  }

  // base-plate stops (ribs) and snap windows
  {
    const { inset, nubLen, nubY, ribY = [[12, 20], [60, 68]] } = P.base;
    const zPlate = inset + t;                    // plate top
    const rib = (x0, y0, x1, y1) => box(x0, y0, zPlate + 0.3, x1, y1, zPlate + 2.3);
    shell = shell.add(Manifold.union([
      // right wall — ribY moves these off the breadboard on narrow variants, where it reaches the wall
      ...ribY.map(([a, b]) => rib(W - t - 1.5, a, W - t, b)),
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
    shell = shell.subtract(led.wall === 'right' ? holeX(W - t - 1, led.y, led.z, led.d, t + 2)
      : holeY(led.x, -1, led.z, led.d, t + 2));
    if (rocker) shell = shell.subtract(holeY(rocker.x, D - t - 1, rocker.z, rocker.d, t + 2));
    // btn wall:'top' bores straight down through the flat roof instead of in through the right wall
    if (btn) shell = shell.subtract(btn.wall === 'top'
      ? Manifold.cylinder(Hb + 20, btn.d / 2, btn.d / 2, 48).translate([btn.x, btn.y, -5])
      : holeX(W - t - 1, btn.y, btn.z, btn.d, t + 2));
    // wall:'front': a horizontal bore through the front wall at (pot.x, pot.z), knob facing forward —
    // e.g. dac_cube, where the slope sits over the cube and there's no sense drilling through either.
    // flat: a straight vertical bore through the roof at world (pot.x ?? W/2, pot.s), independent of the
    // slope's own angle — for when the pot needs to clear something underneath it rather than follow it.
    if (pot.wall === 'front') shell = shell.subtract(holeY(pot.x, -1, pot.z, pot.d, t + 2));
    else if (pot.wall === 'right') shell = shell.subtract(holeX(W - t - 1, pot.y, pot.z, pot.d, t + 2));
    else if (pot.flat) shell = shell.subtract(Manifold.cylinder(Hb + 20, pot.d / 2, pot.d / 2, 48).translate([pot.x ?? W / 2, pot.s, -5]));
    else shell = shell.subtract(rampOnSlope(Manifold.cylinder(2 * t + 20, pot.d / 2, pot.d / 2, 48).translate([W / 2, pot.s, -t - 10])));
    // the ESP32's USB-C: left wall by default, back wall where the layout puts the board's edge there
    shell = shell.subtract(usb.wall === 'back'
      ? box(usb.x - usb.w / 2, D - t - 1, usb.z - usb.h / 2, usb.x + usb.w / 2, D + 1, usb.z + usb.h / 2)
      : box(-1, usb.y - usb.w / 2, usb.z - usb.h / 2, t + 1, usb.y + usb.w / 2, usb.z + usb.h / 2));
    if (jack) shell = shell.subtract(holeX(-1, jack.y, jack.z, jack.d, t + 2));
    if (grille) {
      const { y: gy, z: gz, hole, pitch, R, wall = 'left', wrap } = grille;
      const holes = [];
      if (wrap && P.cube) {
        // the same round patch as a single-wall grille, repeated on each wall the speaker sits against
        // and centred on the speaker's silhouette there. Walls only — never the roof.
        const c = P.cube, n = Math.ceil(R / pitch);
        const radial = (cu, cv, mk) => {
          for (let i = -n; i <= n; i++) for (let j = -n; j <= n; j++) {
            const a = cu + (i + (j & 1) * 0.5) * pitch, b = cv + j * pitch * 0.866;
            if (Math.hypot(a - cu, b - cv) <= R) mk(a, b);
          }
        };
        const faces = {
          back:  () => radial(c.x + c.w / 2, c.z + c.h / 2, (a, b) => holes.push(holeY(a, D - t - 1, b, hole, t + 2))),
          right: () => radial(c.y + c.d / 2, c.z + c.h / 2, (a, b) => holes.push(holeX(W - t - 1, a, b, hole, t + 2))),
          left:  () => radial(c.y + c.d / 2, c.z + c.h / 2, (a, b) => holes.push(holeX(-1, a, b, hole, t + 2))),
        };
        for (const f of wrap) faces[f]();
      } else {
        const n = Math.ceil(R / pitch);
        for (let i = -n; i <= n; i++) for (let j = -n; j <= n; j++) {
          const a = gy + (i + (j & 1) * 0.5) * pitch, b = gz + j * pitch * 0.866;
          if (Math.hypot(a - gy, b - gz) <= R) holes.push(wall === 'back' ? holeY(a, D - t - 1, b, hole, t + 2) : holeX(-1, a, b, hole, t + 2));
        }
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
    // the side walls run back to the case's own back wall, so the pocket is part of the shell rather
    // than three plates floating in mid-air — it has no floor of its own (the base plate is the floor),
    // so without that it is a separate, unprintable body.
    const pocket = Manifold.union([
      box(x - wallT, y, z, x, D - t, z + h),             // left wall
      box(x + w, y, z, x + w + wallT, D - t, z + h),     // right wall
      box(x - wallT, y - wallT, z, x + w + wallT, y, z + h),   // front wall (closes the open side)
    ]).intersect(outerWedge);
    shell = shell.add(pocket);
  }

  // carve the ramp notch: opens up everything above the ramp's own slope (up to the flat roof) within
  // its footprint only — this is what turns the flat box's front-left corner into the card's slope, and
  // is what exposes the two triangular "cheek" walls at x0/x1 as the cut's own end faces.
  if (P.notch) {
    const { x0, x1, y0, y1, xBot, run } = P.notch;
    const notchCut = (sideways
      ? xzPrism([[xBot - run, rampTop], [xBot, Hf], [xBot + 100, Hf], [xBot + 100, BIG], [xBot - run, BIG]], y0, y1)
      : yzPrism([[0, Hf], [y1, Hb], [y1, BIG], [0, BIG]], x0, x1)).intersect(outerWedge);
    shell = shell.subtract(notchCut);
    innerWedge = innerWedge.subtract(notchCut);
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
      // 1.0 mm of chamfer = a 45 deg lead-in. At 0.5 it was 63 deg, which jams rather than cams:
      // the wall has to be pushed its whole 0.8 mm of engagement in half a millimetre of travel.
      const prof = [[0, 0], [nub + clear, 1.0], [nub + clear, t - 0.3], [0, t - 0.3]];
      // rotate([90,0,0]) lays the extrusion along −y; the extra 180° turn on the left flips it to +y, so
      // the two sides need opposite offsets to land centred on y — and so on the window cut at the same y.
      const left = Manifold.extrude(new CrossSection([prof]), nubLen).rotate([90, 0, 0]).rotate([0, 0, 180])
        .translate([t + clear, y - nubLen / 2, inset]);
      const right = Manifold.extrude(new CrossSection([prof]), nubLen).rotate([90, 0, 0])
        .translate([W - t - clear, y + nubLen / 2, inset]);
      nubs.push(left, right);
    }
    base = base.add(Manifold.union(nubs));
    // breadboard guide ribs (L at the two back corners, 0.4 mm off the board), 1 mm tall. Capped to a short
    // run past the board's back edge (just enough to locate it) rather than the full plate depth, so they
    // don't reach into whatever sits behind the breadboard (e.g. dac_cube's speaker).
    const bb = P.breadboard, z0 = inset + t, yb = bb.y + bb.d;
    // the ribs stand on the plate, so they must stay within the plate's own outline — past it they run
    // into the walls, and past the speaker's pocket wall they run into that
    const xLo = t + clear, xHi = W - t - clear;
    const cl = (v) => Math.min(Math.max(v, xLo), xHi);
    const yMax = Math.min(D - t - clear - 0.2, yb + 20,
      P.cube ? P.cube.y - 1.2 - 0.4 : Infinity);
    base = base.add(Manifold.union([
      ...(yMax > yb + 1.4 ? [box(cl(bb.x - 1.6), yb + 0.4, z0, cl(bb.x + 10), yMax, z0 + 1),
                             box(cl(bb.x + bb.w - 10), yb + 0.4, z0, cl(bb.x + bb.w + 1.6), yMax, z0 + 1)] : []),
      box(cl(bb.x - 1.6), yb - 10, z0, cl(bb.x - 0.4), Math.max(yMax, yb), z0 + 1),
      box(cl(bb.x + bb.w + 0.4), yb - 10, z0, cl(bb.x + bb.w + 1.6), Math.max(yMax, yb), z0 + 1),
    ]));
  }

  // reference parts for the viewer (ghost boxes), same coordinates as the STLs
  const layout = {
    slopeDeg: +rampADeg.toFixed(1), outer: [W, D, Hf, Hb],
    // full placement of the ramp frame, so the viewer can reproduce rampOnSlope() exactly (rotX then
    // rotZ, matching three.js' default XYZ euler order) rather than assuming a front-to-back slope
    tiltSlopeFrame: sideways
      ? { originX: P.notch.xBot, originY: P.notch.y0, originZ: Hf, rotX: rampADeg, rotZ: 90 }
      : { originX: 0, originY: 0, originZ: Hf, rotX: rampADeg, rotZ: 0 },
    deckFrame: P.deck && (P.deck.axis === 'x'
      ? { x: (P.deck.x ?? (W - P.deck.w) / 2) + P.deck.g, y: P.deck.y0, z: P.deck.zb, rotX: -P.deck.lean, rotZ: 90 }
      : { x: P.deck.x ?? (W - P.deck.w) / 2, y: P.deck.y0, z: P.deck.zb, rotX: -P.deck.lean, rotZ: 0 }),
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
          // a slot wider than ~70 holds the card landscape (85.6 across, 54 standing); a narrower one can
          // only take it portrait — 54 across and the full 85.6 upright, which is what sticks out the top
          box: (() => { const land = P.deck.w > 70, cx = land ? 85.6 : 54, ch = land ? 54 : 85.6;
                        return [(P.deck.w - cx) / 2, 2, 0.5, cx, 12, ch]; })() }] : []),
      ...P.ghosts(P, t),
      P.pot.wall === 'front'
        ? { kind: 'pot', fit: 'through', name: 'volume pot + knob Ø24 (front wall, facing forward)', color: 0xffa726, box: [P.pot.x - 12, -1, P.pot.z - 12, 24, t + 22, 24] }
        : P.pot.wall === 'right'
        // x origin is the inner wall face minus 14: the pot model puts its panel nut at local 14
        ? { kind: 'pot', fit: 'through', axis: 'x+', name: 'volume pot + knob Ø24 (right wall)', color: 0xffa726, box: [W - t - 14, P.pot.y - 12, P.pot.z - 12, 30, 24, 24] }
        : P.pot.flat
        ? { kind: 'pot', fit: 'through', name: 'volume pot + knob Ø24 (vertical, off the slope)', color: 0xffa726, box: [(P.pot.x ?? W / 2) - 12, P.pot.s - 12, shellZTop(P.pot.s) - 14, 24, 24, 30] }
        : { kind: 'pot', fit: 'through', name: 'volume pot + knob Ø24 (slope, centre)', color: 0xffa726, slope: true, box: [W / 2 - 12, P.pot.s - 12, -14, 24, 24, 14 + t + 14] },
      ...(P.rocker ? [{ kind: 'rocker', fit: 'through', name: 'rocker switch KCD1-105, Ø23 bezel (back wall)', color: 0x8d6e63, box: [P.rocker.x - 11.5, D - t - 22, P.rocker.z - 11.5, 23, 22 + t + 2, 23], fitBox: [P.rocker.x - 10, D - t - 22, P.rocker.z - 10, 20, 22 + t + 2, 20] }] : []),
      ...(P.btn ? [P.btn.wall === 'top'
        ? { kind: 'button', fit: 'through', name: 'setup button, tactile (roof — measure!)', color: 0x66bb6a, box: [P.btn.x - 4, P.btn.y - 4, Hb - t - 8, 8, 8, 8 + t + 2] }
        : { kind: 'button', fit: 'through', name: 'setup button, tactile (right wall — measure!)', color: 0x66bb6a, box: [W - t - 8, P.btn.y - 4, P.btn.z - 4, 8, 8, 8] }] : []),
      P.led.wall === 'right'
        ? { kind: 'led', fit: 'through', axis: 'x+', name: 'RGB LED (right wall)', color: 0xf06292, box: [W - t - 8, P.led.y - 2.5, P.led.z - 2.5, 8 + t + 1, 5, 5] }
        : { kind: 'led', fit: 'through', name: 'RGB LED (front wall)', color: 0xf06292, box: [P.led.x - 2.5, -1, P.led.z - 2.5, 5, 2.5 + t + 8, 5] },
    ],
    deck: P.deck,
  };
  // ── fit check: every component must sit in free interior space (shell, base and other parts subtracted),
  // with `pad` mm of clearance. Parts that pass through a wall (knob, rocker bezel, LED dome, USB-C) are
  // checked for their inside portion only; cards live in the shell's recesses and must just not hit plastic.
  const pad = 0.6;
  const floor = box(-1, -1, -2, W + 1, D + 1, P.base.inset + t);
  const free = innerWedge.subtract(shell).subtract(base).subtract(floor);
  const deckPlace = (m) => P.deck.axis === 'x'
    ? m.rotate([-P.deck.lean, 0, 0]).rotate([0, 0, 90]).translate([(P.deck.x ?? (W - P.deck.w) / 2) + P.deck.g, P.deck.y0, P.deck.zb])
    : m.rotate([-P.deck.lean, 0, 0]).translate([P.deck.x ?? (W - P.deck.w) / 2, P.deck.y0, P.deck.zb]);
  const world = (p, grow) => {
    const [x, y, z, w, d, h] = p.fitBox ?? p.box;
    const onPlate = !p.slope && !p.deck && z <= P.base.inset + t + 0.01;   // resting on the base: no clearance needed below
    let b = box(x - grow, y - grow, z - (onPlate ? 0 : grow), x + w + grow, y + d + grow, z + h + grow);
    for (const [ex, ey, ez, ew, ed, eh] of p.extra ?? []) b = b.add(box(ex - pad, ey - pad, ez - pad, ex + ew + pad, ey + ed + pad, ez + eh + pad));   // connectors etc.: full clearance
    return p.slope ? rampOnSlope(b) : p.deck ? deckPlace(b) : b;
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
  // each printed part must be ONE body — a stray floating piece cannot be printed and shows up in the
  // viewer as a thin stick hanging in the air
  for (const [name, m] of Object.entries({ shell, base })) {
    const pieces = m.decompose().length;
    if (pieces !== 1) throw new Error(`${variant}/${name}: ${pieces} disconnected pieces`);
  }
  // the two printed parts must not occupy the same space, or the plate cannot snap in
  const clash = shell.intersect(base).volume();
  if (clash > CLASH_MAX) throw new Error(`${variant}: shell and base overlap by ${clash.toFixed(0)} mm3`);
  report[variant].shellBaseClash_mm3 = +clash.toFixed(2);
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
