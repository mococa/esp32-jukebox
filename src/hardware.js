// Single source of truth for the electronics: parts, pins and nets per audio variant.
// Consumed by build.js to emit: the 2D components view data, Wokwi diagram.json files, and firmware pins.h.

// ESP32 GPIO assignments shared by every variant
export const ESP_PINS = {
  RFID_CS: 5, RFID_RST: 22, SPI_SCK: 18, SPI_MISO: 19, SPI_MOSI: 23,   // VSPI, RC522 alone on the bus
  POT: 34,                                                             // ADC1 (works with Wi-Fi on)
  LED_R: 32, LED_G: 33, LED_B: 4,                                      // via 220 Ω, common cathode
  ROCKER: 26,                                                          // to GND, INPUT_PULLUP
};
const M5_PINS = { PLAYER_RX: 27, PLAYER_TX: 14, SETUP_BUTTON: 25 };                     // UART2 ↔ N9301 (9600 8N1); setup button to GND, INPUT_PULLUP
const DAC_PINS = { SD_SCK: 14, SD_MOSI: 13, SD_MISO: 35, SD_CS: 15, DAC_OUT: 25, SETUP_BUTTON: 26 };   // HSPI for the SD module, DAC1 → amp IN; GPIO25 is taken by the DAC, so the setup button moves to the rocker's old pin

// Firmware images: `m5` drives the N9301 player over UART; `dac` decodes MP3 on the ESP32 (needs the SD module)
export const FIRMWARES = {
  m5: { label: 'ESP32 + N9301 player (UART)', pins: { ...ESP_PINS, ...M5_PINS } },
  dac: { label: 'ESP32 decodes MP3 → internal DAC', pins: { ...ESP_PINS, ...DAC_PINS } },
};

// parts: id, kind (3D/2D icon), label, shop ref + price (BricoGeek cart, € ex-VAT), pins with 2D side (l/r/t/b)
const esp32 = {
  id: 'esp', kind: 'esp32', label: 'ESP32 DevKitC (USB-C, 38 pin)', ref: 'PR2122', price: 6.95, wokwi: 'board-esp32-devkit-c-v4',
  pins: [
    { name: '3V3', side: 'l' }, { name: 'GND', side: 'l', wokwi: 'GND.1' }, { name: '5V', side: 'l' }, { name: 'GND2', side: 'r', wokwi: 'GND.2' },
    { name: '34', side: 'l' }, { name: '35', side: 'l' }, { name: '32', side: 'l' }, { name: '33', side: 'l' }, { name: '25', side: 'l' },
    { name: '26', side: 'l' }, { name: '27', side: 'l' }, { name: '14', side: 'l' }, { name: '13', side: 'l' },
    { name: '23', side: 'r' }, { name: '22', side: 'r' }, { name: '19', side: 'r' }, { name: '18', side: 'r' }, { name: '5', side: 'r' },
    { name: '17', side: 'r' }, { name: '16', side: 'r' }, { name: '4', side: 'r' }, { name: '15', side: 'r' },
    { name: 'GND3', side: 'r', wokwi: 'GND.3' },
  ],
};
const rc522 = {
  id: 'rfid', kind: 'rc522', label: 'RC522 RFID reader', ref: 'RFD-0013', price: 1.95, wokwi: 'board-mfrc522',
  pins: [{ name: '3.3V', side: 'b' }, { name: 'RST', side: 'b' }, { name: 'GND', side: 'b' }, { name: 'IRQ', side: 'b' }, { name: 'MISO', side: 'b' }, { name: 'MOSI', side: 'b' }, { name: 'SCK', side: 'b' }, { name: 'SDA', side: 'b' }],
};
const pot = { id: 'pot', kind: 'pot', label: 'Pot 10k lin + chrome knob', ref: 'CPM-0061 + CPM-0062', price: 4.0, wokwi: 'wokwi-potentiometer',
  pins: [{ name: 'VCC', side: 't' }, { name: 'SIG', side: 't' }, { name: 'GND', side: 't' }] };
const led = { id: 'led', kind: 'led', label: 'RGB LED 5 mm (common cathode)', ref: 'LED-0002', price: 0.3, wokwi: 'wokwi-rgb-led',
  pins: [{ name: 'R', side: 't' }, { name: 'COM', side: 't' }, { name: 'G', side: 't' }, { name: 'B', side: 't' }] };
const resistors = ['R', 'G', 'B'].map((c, i) => ({ id: `r${i + 1}`, kind: 'resistor', label: `220 Ω (LED ${c})`, short: '220 Ω', ref: 'not in cart', price: 0.05, wokwi: 'wokwi-resistor', attrs: { value: '220' },
  pins: [{ name: '1', side: 'l' }, { name: '2', side: 'r' }] }));
const rocker = { id: 'sw', kind: 'rocker', label: 'Rocker SPST 20 mm (Wi-Fi setup on dac firmware; unused on m5 firmware)', ref: 'CPM-0055', price: 0.8, wokwi: 'wokwi-slide-switch',
  pins: [{ name: '1', side: 't' }, { name: '2', side: 't', wokwi: '2' }] };
const btn = { id: 'btn', kind: 'button', label: 'Tactile push button (pause/restart/Wi-Fi setup, GPIO 25)', short: 'Setup button', ref: 'not in cart', price: 0, wokwi: 'wokwi-pushbutton',
  pins: [{ name: '1', side: 't', wokwi: '1.l' }, { name: '2', side: 't', wokwi: '2.l' }] };
const m5 = { id: 'player', kind: 'm5unit', label: 'M5Stack Unit AudioPlayer (N9301)', ref: 'PR2131', price: 3.95, wokwi: 'chip-audioplayer',
  pins: [{ name: 'GND', side: 'l' }, { name: '5V', side: 'l' }, { name: 'TX', side: 'l' }, { name: 'RX', side: 'l' }, { name: 'OUT', side: 'r', note: '3.5 mm' }] };
const spk = { id: 'spk', kind: 'speakerModule', label: 'micro:bit 3 W speaker module (amp + P2 jack)', ref: 'PR2028', price: 9.95, wokwi: 'chip-microbit-speaker',
  pins: [{ name: 'IN', side: 'l' }, { name: 'VCC', side: 'l' }, { name: 'GND', side: 'l' }] };
const sd = { id: 'sd', kind: 'sdModule', label: 'microSD SPI module (5 V, LVC125 buffer)', ref: 'PR2025', price: 1.45, wokwi: 'wokwi-microsd-card',
  pins: [{ name: 'VCC', side: 'l' }, { name: 'GND', side: 'l' }, { name: 'SCK', side: 'l' }, { name: 'MOSI', side: 'l' }, { name: 'MISO', side: 'l' }, { name: 'CS', side: 'l' }] };
const usbspk = { id: 'usbspk', kind: 'usbSpeaker', label: 'USB-powered mini speaker, P2 in (second-hand)', short: 'USB mini speaker', ref: 'Wallapop', price: 3.0, wokwi: 'chip-microbit-speaker',
  pins: [{ name: 'IN', side: 'l', note: '3.5 mm' }, { name: '5V', side: 'l', note: 'USB red' }, { name: 'GND', side: 'l', note: 'USB black' }] };
const pjack = { id: 'pjack', kind: 'jack', label: 'P2 panel socket, switched (headphones mute the speaker)', short: 'P2 socket (switched)', ref: 'PJ-392 type', price: 0.5,
  pins: [{ name: 'IN', side: 'l' }, { name: 'NC', side: 'r', note: 'to speaker' }] };
const monoJack = { id: 'monojack', kind: 'jack', label: '3.5 mm mono jack, panel mount (ESP32 DAC → external speaker)', short: 'Mono P2 socket', ref: 'CON297', price: 1.0,
  pins: [{ name: 'TIP', side: 'l' }, { name: 'SLEEVE', side: 'l' }] };
const cube = { id: 'cube', kind: 'cubeSpeaker', label: "Rockbox Cube 59×59×59 mm speaker (AUX + Micro-USB, mounted inside)", short: 'Rockbox Cube', ref: 'second-hand', price: 8.0,
  pins: [{ name: 'AUX', side: 'l' }, { name: 'USB_5V', side: 'l' }, { name: 'USB_GND', side: 'l' }] };
const auxPlug = { id: 'auxplug', kind: 'cable', label: '3.5 mm mono plug + short lead (internal, seats in the cube\'s own AUX-in)', short: 'AUX plug', ref: 'generic', price: 1.0,
  pins: [{ name: 'TIP', side: 'l' }, { name: 'SLEEVE', side: 'l' }] };
const usbFemale = { id: 'usbf', kind: 'usbSocket', label: 'USB-A female breakout (internal 5 V tap for the cube, via its own Micro-USB cable)', short: 'USB-A female', ref: 'generic', price: 1.0,
  pins: [{ name: '5V', side: 'l' }, { name: 'GND', side: 'l' }] };
const common = [
  { id: 'bb', kind: 'breadboard', label: 'Breadboard 400 pt', ref: 'PRO-0218', price: 1.95, pins: [] },
  { id: 'wires', kind: 'wires', label: 'Jumper wires ×140', ref: 'PRO-0148', price: 2.45, pins: [] },
];

// nets: colour + list of part:pin; `kind` groups them for the legend
const power = [
  { name: '3V3', color: '#e53935', kind: 'power', pins: ['esp:3V3', 'rfid:3.3V', 'pot:VCC'] },
  { name: 'GND', color: '#212121', kind: 'power', pins: ['esp:GND3', 'rfid:GND', 'pot:GND', 'led:COM', 'sw:2'] },
];
const spi = [
  { name: 'SCK', color: '#1e88e5', kind: 'spi', pins: ['esp:18', 'rfid:SCK'] },
  { name: 'MOSI', color: '#43a047', kind: 'spi', pins: ['esp:23', 'rfid:MOSI'] },
  { name: 'MISO', color: '#fdd835', kind: 'spi', pins: ['esp:19', 'rfid:MISO'] },
  { name: 'RFID_CS', color: '#8e24aa', kind: 'spi', pins: ['esp:5', 'rfid:SDA'] },
  { name: 'RFID_RST', color: '#757575', kind: 'spi', pins: ['esp:22', 'rfid:RST'] },
];
const ui = [
  { name: 'POT', color: '#00acc1', kind: 'analog', pins: ['esp:34', 'pot:SIG'] },
  { name: 'LED_R', color: '#ef6c00', kind: 'gpio', pins: ['esp:32', 'r1:1'] }, { name: 'LED_R2', color: '#ef6c00', kind: 'gpio', pins: ['r1:2', 'led:R'] },
  { name: 'LED_G', color: '#7cb342', kind: 'gpio', pins: ['esp:33', 'r2:1'] }, { name: 'LED_G2', color: '#7cb342', kind: 'gpio', pins: ['r2:2', 'led:G'] },
  { name: 'LED_B', color: '#3949ab', kind: 'gpio', pins: ['esp:4', 'r3:1'] }, { name: 'LED_B2', color: '#3949ab', kind: 'gpio', pins: ['r3:2', 'led:B'] },
  { name: 'ROCKER', color: '#ff8f00', kind: 'gpio', pins: ['esp:26', 'sw:1'] },
];
// m5player has no rocker: the setup button alone does pause/restart/Wi-Fi-setup (see firmware/m5). Strips
// the ROCKER net and the 'sw:2' GND leg out of a net list without disturbing the other variants that share it.
const withoutRocker = (nets) => nets
  .map((n) => ({ ...n, pins: n.pins.filter((p) => p !== 'sw:1' && p !== 'sw:2') }))
  .filter((n) => n.pins.length >= 2);
const m5nets = [
  { name: '5V', color: '#c62828', kind: 'power', pins: ['esp:5V', 'player:5V'] },
  { name: 'GND_player', color: '#212121', kind: 'power', pins: ['esp:GND2', 'player:GND'] },
  { name: 'UART_RX', color: '#6d4c41', kind: 'uart', pins: ['esp:27', 'player:TX'] },
  { name: 'UART_TX', color: '#a1887f', kind: 'uart', pins: ['esp:14', 'player:RX'] },
  { name: 'SETUP', color: '#00897b', kind: 'gpio', pins: ['esp:25', 'btn:1'] },
  { name: 'GND_btn', color: '#212121', kind: 'power', pins: ['esp:GND3', 'btn:2'] },
];

export const HARDWARE = {
  m5_microbit: {
    firmware: 'm5',
    parts: [esp32, rc522, m5, spk, pot, led, ...resistors, rocker, btn, ...common],
    nets: [...power, ...spi, ...ui, ...m5nets,
      { name: '5V_spk', color: '#c62828', kind: 'power', pins: ['esp:5V', 'spk:VCC'] },
      { name: 'GND_spk', color: '#212121', kind: 'power', pins: ['esp:GND2', 'spk:GND'] },
      { name: 'AUDIO', color: '#d81b60', kind: 'audio', pins: ['player:OUT', 'spk:IN'], note: '3.5 mm male–male cable' },
    ],
  },
  m5_usbspk: {
    firmware: 'm5',
    parts: [esp32, rc522, m5, usbspk, pjack, pot, led, ...resistors, rocker, btn, ...common],
    nets: [...power, ...spi, ...ui, ...m5nets,
      { name: '5V_spk', color: '#c62828', kind: 'power', pins: ['esp:5V', 'usbspk:5V'], note: 'cut the speaker\'s USB plug: red' },
      { name: 'GND_spk', color: '#212121', kind: 'power', pins: ['esp:GND2', 'usbspk:GND'], note: 'USB black' },
      { name: 'AUDIO', color: '#d81b60', kind: 'audio', pins: ['player:OUT', 'pjack:IN'], note: '3.5 mm cable' },
      { name: 'AUDIO_SPK', color: '#ad1457', kind: 'audio', pins: ['pjack:NC', 'usbspk:IN'], note: 'socket\'s normally-closed contacts → speaker plug' },
    ],
  },
  m5player: {
    firmware: 'm5',
    parts: [esp32, rc522, m5, pot, led, ...resistors, btn, ...common],   // no rocker: setup button only
    nets: withoutRocker([...power, ...spi, ...ui, ...m5nets]),
    external: 'powered speaker / headphones on the unit\'s 3.5 mm jack',
  },
  microbit: {
    firmware: 'dac',
    parts: [esp32, rc522, sd, spk, pot, led, ...resistors, rocker, ...common],
    nets: [...power, ...spi, ...ui,
      { name: '5V', color: '#c62828', kind: 'power', pins: ['esp:5V', 'sd:VCC', 'spk:VCC'] },
      { name: 'GND_5v', color: '#212121', kind: 'power', pins: ['esp:GND2', 'sd:GND', 'spk:GND'] },
      { name: 'SD_SCK', color: '#1565c0', kind: 'spi', pins: ['esp:14', 'sd:SCK'] },
      { name: 'SD_MOSI', color: '#2e7d32', kind: 'spi', pins: ['esp:13', 'sd:MOSI'] },
      { name: 'SD_MISO', color: '#f9a825', kind: 'spi', pins: ['esp:35', 'sd:MISO'] },
      { name: 'SD_CS', color: '#6a1b9a', kind: 'spi', pins: ['esp:15', 'sd:CS'] },
      { name: 'DAC', color: '#d81b60', kind: 'audio', pins: ['esp:25', 'spk:IN'] },
    ],
  },
  // ESP32 decodes MP3 itself (own SD module, SDIO-free N9301 is gone) → internal DAC (GPIO25, mono) →
  // mono jack → external AUX-equipped powered speaker (e.g. a Bluetooth speaker in AUX mode). No rocker:
  // the setup button alone does pause/restart/Wi-Fi setup, same as m5player, but on GPIO26 since GPIO25
  // is taken by the DAC. Missing tracks are fetched from S3 by card UID and cached on the SD card.
  dacplayer: {
    firmware: 'dac',
    parts: [esp32, rc522, sd, pot, led, ...resistors, btn, monoJack, ...common],
    nets: withoutRocker([...power, ...spi, ...ui,
      { name: '5V_sd', color: '#c62828', kind: 'power', pins: ['esp:5V', 'sd:VCC'] },
      { name: 'GND_sd', color: '#212121', kind: 'power', pins: ['esp:GND2', 'sd:GND'] },
      { name: 'SD_SCK', color: '#1565c0', kind: 'spi', pins: ['esp:14', 'sd:SCK'] },
      { name: 'SD_MOSI', color: '#2e7d32', kind: 'spi', pins: ['esp:13', 'sd:MOSI'] },
      { name: 'SD_MISO', color: '#f9a825', kind: 'spi', pins: ['esp:35', 'sd:MISO'] },
      { name: 'SD_CS', color: '#6a1b9a', kind: 'spi', pins: ['esp:15', 'sd:CS'] },
      { name: 'DAC', color: '#d81b60', kind: 'audio', pins: ['esp:25', 'monojack:TIP'], note: 'add a 1–10 µF series cap: the internal DAC output is DC-biased' },
      { name: 'GND_jack', color: '#212121', kind: 'power', pins: ['esp:GND3', 'monojack:SLEEVE'] },
      { name: 'SETUP', color: '#00897b', kind: 'gpio', pins: ['esp:26', 'btn:1'] },
      { name: 'GND_btn', color: '#212121', kind: 'power', pins: ['esp:GND3', 'btn:2'] },
    ]),
    external: 'AUX-equipped powered speaker (e.g. a Bluetooth speaker\'s AUX/line-in) on the mono jack',
  },
  // Same ESP32-decodes-MP3 chain as dacplayer, but the speaker (a Rockbox Cube) lives fully inside the
  // case instead of out through a jack: a short internal AUX plug feeds its AUX-in, and a USB-A female
  // breakout taps the jukebox's own 5 V rail to power it via its own Micro-USB cable. No breadboard —
  // it and the cube don't both fit the case depth; this one's soldered/perfboard wiring.
  dac_cube: {
    firmware: 'dac',
    parts: [esp32, rc522, sd, pot, led, ...resistors, btn, cube, auxPlug, usbFemale, common.find(p => p.id === 'wires')],
    nets: withoutRocker([...power, ...spi, ...ui,
      { name: '5V_sd', color: '#c62828', kind: 'power', pins: ['esp:5V', 'sd:VCC'] },
      { name: 'GND_sd', color: '#212121', kind: 'power', pins: ['esp:GND2', 'sd:GND'] },
      { name: 'SD_SCK', color: '#1565c0', kind: 'spi', pins: ['esp:14', 'sd:SCK'] },
      { name: 'SD_MOSI', color: '#2e7d32', kind: 'spi', pins: ['esp:13', 'sd:MOSI'] },
      { name: 'SD_MISO', color: '#f9a825', kind: 'spi', pins: ['esp:35', 'sd:MISO'] },
      { name: 'SD_CS', color: '#6a1b9a', kind: 'spi', pins: ['esp:15', 'sd:CS'] },
      { name: 'DAC', color: '#d81b60', kind: 'audio', pins: ['esp:25', 'auxplug:TIP'], note: 'add a 1–10 µF series cap: the internal DAC output is DC-biased' },
      { name: 'GND_auxplug', color: '#212121', kind: 'power', pins: ['esp:GND3', 'auxplug:SLEEVE'] },
      { name: 'AUX_TO_CUBE', color: '#ad1457', kind: 'audio', pins: ['auxplug:TIP', 'cube:AUX'], note: "the plug itself seats directly in the cube's own AUX-in jack" },
      { name: '5V_cube', color: '#c62828', kind: 'power', pins: ['esp:5V', 'usbf:5V'] },
      { name: 'GND_cube_usb', color: '#212121', kind: 'power', pins: ['esp:GND2', 'usbf:GND'] },
      { name: 'USB_TO_CUBE', color: '#6d4c41', kind: 'power', pins: ['usbf:5V', 'cube:USB_5V'], note: "the cube's own Micro-USB cable, plugged into this breakout instead of a wall charger" },
      { name: 'USB_TO_CUBE_GND', color: '#212121', kind: 'power', pins: ['usbf:GND', 'cube:USB_GND'] },
      { name: 'SETUP', color: '#00897b', kind: 'gpio', pins: ['esp:26', 'btn:1'] },
      { name: 'GND_btn', color: '#212121', kind: 'power', pins: ['esp:GND3', 'btn:2'] },
    ]),
  },
};

// Wokwi diagram.json per variant (parts wired directly, no breadboard; custom chip for the N9301)
export function wokwiDiagram(variant) {
  const hw = HARDWARE[variant];
  const place = {
    esp: { top: 0, left: 0 }, rfid: { top: -260, left: -60 }, player: { top: -120, left: 320 }, spk: { top: 60, left: 360 }, usbspk: { top: 60, left: 360 },
    sd: { top: -120, left: 340 }, pot: { top: 220, left: -200 }, led: { top: 260, left: 40 }, r1: { top: 180, left: 0 }, r2: { top: 180, left: 40 }, r3: { top: 180, left: 80 }, sw: { top: 230, left: 220 },
    btn: { top: 330, left: 120 },
  };
  const parts = hw.parts.filter(p => p.wokwi).map(p => ({ type: p.wokwi, id: p.id, ...place[p.id], attrs: p.attrs ?? {} }));
  const pinName = (ref) => { const [pid, pin] = ref.split(':'); const part = hw.parts.find(p => p.id === pid); const pd = part.pins.find(q => q.name === pin); return `${pid}:${pd?.wokwi ?? pin}`; };
  const connections = [['esp:TX', '$serialMonitor:RX', '', []], ['esp:RX', '$serialMonitor:TX', '', []]];
  const inDiagram = (ref) => hw.parts.find(p => p.id === ref.split(':')[0])?.wokwi;
  for (const n of hw.nets) for (let i = 1; i < n.pins.length; i++) if (inDiagram(n.pins[i - 1]) && inDiagram(n.pins[i])) connections.push([pinName(n.pins[i - 1]), pinName(n.pins[i]), colorName(n.color), []]);
  return { version: 1, author: 'jukebox', editor: 'wokwi', parts, connections, dependencies: {} };
}
const colorName = (hex) => ({ '#e53935': 'red', '#c62828': 'red', '#212121': 'black', '#1e88e5': 'blue', '#1565c0': 'blue', '#43a047': 'green', '#2e7d32': 'green',
  '#fdd835': 'yellow', '#f9a825': 'yellow', '#8e24aa': 'purple', '#6a1b9a': 'purple', '#757575': 'gray', '#00acc1': 'cyan', '#ef6c00': 'orange', '#7cb342': 'limegreen',
  '#00897b': 'teal',
  '#3949ab': 'violet', '#ff8f00': 'orange', '#6d4c41': 'brown', '#a1887f': 'brown', '#d81b60': 'magenta' }[hex] ?? 'gray');
