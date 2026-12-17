// Host tests for firmware/m5 (ESP32 + RC522 + N9301 player over UART). The real main.cpp is compiled unchanged
// against firmware/test/fakes; the world around it — card, button, pot, LED, Wi-Fi, and the N9301 chip on the
// other end of the UART — is simulated here. Built with -DSIM_BUILD, like the Wokwi image, to cover the console.
#include "harness.h"
#include "../m5/src/main.cpp"

#define FW "m5"
#include "button_gestures.h"

namespace t {

using Bytes = std::vector<uint8_t>;

const Bytes A{0x04, 0xA1, 0xB2, 0xC3};     // card A -> /04A1B2C3.mp3
const Bytes B{0x04, 0x11, 0x22, 0x33};     // card B -> /04112233.mp3

Bytes frame(uint8_t h0, uint8_t h1, const Bytes& data) {
    Bytes f{h0, h1, (uint8_t)data.size()};
    f.insert(f.end(), data.begin(), data.end());
    unsigned sum = 0;
    for (uint8_t b : f) sum += b;
    f.push_back(sum & 0xFF);
    return f;
}
Bytes cmd(uint8_t c, const Bytes& data) { return frame(c, (uint8_t)~c, data); }

// ---------------------------------------------------------------- the N9301 on the other end of the wire
struct Sent { uint32_t at; Bytes raw; bool valid; uint8_t cmd; Bytes data; };

struct Chip {
    std::set<std::string> files;          // MP3s on its own microSD
    uint32_t poweredAt = 0;
    int state = 0;                        // 0 stopped, 1 playing, 2 paused
    int volume = -1, loopMode = -1;
    std::vector<std::string> plays;       // every PLAY_PATH it accepted and found
    std::vector<Sent> sent;               // every frame the ESP32 wrote
    int invalid = 0;                      // bad checksum / bad complement
    int tooEarly = 0;                     // sent inside the 5 s power-on grace: the unit would ignore it
    int tooFast = 0;                      // closer than 500 ms to the previous command: the unit would drop it
    uint32_t lastAt = 0;
    bool any = false;
    size_t seen = 0;

    void reply(const Bytes& f) { for (uint8_t b : f) Serial2.in.push_back(b); }
    void endTrack() { state = 0; }

    void step() {
        for (; seen < Serial2.writes.size(); seen++) {
            const auto& w = Serial2.writes[seen];
            Sent s{w.at, w.bytes, false, 0, {}};
            const Bytes& r = w.bytes;
            if (r.size() >= 4 && r[1] == (uint8_t)~r[0] && r.size() == (size_t)(3 + r[2] + 1)) {
                unsigned sum = 0;
                for (size_t i = 0; i + 1 < r.size(); i++) sum += r[i];
                s.valid = (sum & 0xFF) == r.back();
                s.cmd = r[0];
                s.data.assign(r.begin() + 3, r.end() - 1);
            }
            sent.push_back(s);
            if (!s.valid) { invalid++; continue; }
            if (w.at - poweredAt < 5000) { tooEarly++; continue; }
            if (any && w.at - lastAt < 500) { tooFast++; continue; }
            lastAt = w.at; any = true;
            handle(s);
        }
    }

    void handle(const Sent& s) {
        const uint8_t op = s.data.empty() ? 0xFF : s.data[0];
        if (s.cmd == 0x04) {
            if (op == 0x00) reply(cmd(0x04, {0x00, (uint8_t)state}));                // state query
            else if (op == 0x01) state = 1;                                          // play / resume
            else if (op == 0x02) state = 2;                                          // pause
            else if (op == 0x14) state = 0;                                          // stop
            else if (op == 0x07) {                                                   // play by path
                const std::string path(s.data.begin() + 1, s.data.end());
                if (files.count(path)) {
                    state = 1;
                    plays.push_back(path);
                    reply(cmd(0x04, {0x0E, 0x00, 0x01}));                            // "track 1 started"
                } else {
                    reply(frame(0xAA, 0x55, {0x00, 0x04}));                          // file error
                }
            }
        } else if (s.cmd == 0x06 && op == 0x01) volume = s.data[1];
        else if (s.cmd == 0x0B && op == 0x01) loopMode = s.data[1];
    }

    // frames with a given command byte and (optionally) op
    std::vector<Sent> of(uint8_t c, int op = -1) const {
        std::vector<Sent> r;
        for (auto& s : sent) if (s.valid && s.cmd == c && (op < 0 || (!s.data.empty() && s.data[0] == op))) r.push_back(s);
        return r;
    }
    size_t pauses() const { return of(0x04, 0x02).size(); }
    size_t resumes() const { return of(0x04, 0x01).size(); }
    size_t playPaths() const { return of(0x04, 0x07).size(); }
    size_t volumes() const { return of(0x06, 0x01).size(); }
};
Chip chip;

// ---------------------------------------------------------------- the rest of the world
std::string ledColour() {
    const int r = fake::pin[Pins::LED_R].out, g = fake::pin[Pins::LED_G].out, b = fake::pin[Pins::LED_B].out;
    if (r < 0 || g < 0 || b < 0) return "undriven";
    if (!r && !g && !b) return "off";
    if (r && !g && !b) return "red";
    if (r && g && !b) return "amber";
    if (!r && g && !b) return "green";
    if (!r && !g && b) return "blue";
    if (r && !g && b) return "magenta";
    return "other";
}

void run(uint32_t ms, const std::function<void()>& each = {}) {
    const uint32_t start = fake::now;
    while (fake::now - start < ms) { loop(); chip.step(); if (each) each(); }
}

std::set<std::string> ledSeen(uint32_t ms) {
    std::set<std::string> s;
    run(ms, [&] { s.insert(ledColour()); });
    return s;
}

void boot(bool wifiConfigured = true) {
    if (wifiConfigured) { fake::nvs["wifi"]["ssid"] = "home"; fake::nvs["wifi"]["pass"] = "hunter2"; }
    fake::adcMv[Pins::POT] = 1650;                       // knob at half: volume 15
    setup();
    chip.poweredAt = fake::now;
}

// powered up, Wi-Fi configured, player ready, knob volume delivered: waiting for a card
void idle() {
    chip.files = {"/04A1B2C3.mp3", "/04112233.mp3"};
    boot();
    run(6500);
}
void tap(const Bytes& uid, uint32_t ms = 300) { fake::placeCard(uid); run(ms); }
void lift(uint32_t ms = 700) { fake::removeCard(); run(ms); }
void playing() { idle(); tap(A); }

void click(uint32_t ms = 60) { fake::press(Pins::SETUP_BUTTON); run(ms); fake::release(Pins::SETUP_BUTTON); }

// the player must never be spoken to out of turn
void chipHappy() {
    CHECK_EQ(chip.invalid, 0);
    CHECK_EQ(chip.tooEarly, 0);
    CHECK_EQ(chip.tooFast, 0);
}

std::string log() { return Serial.out; }

const fake::Response& lastResponse() { CHECK(!fake::http.responses.empty()); return fake::http.responses.back(); }

}

// ======================================================================= N9301 protocol (pure logic)

TEST("N9301: frames carry [cmd][~cmd][len][data][low byte of the sum]") {
    uint8_t out[32];
    auto vol = N9301::Frame::command(N9301::Command::VOLUME, {1, 15});
    size_t n = vol.encode(out, sizeof out);
    const t::Bytes wantVol{0x06, 0xF9, 0x02, 0x01, 0x0F, 0x11};
    CHECK_EQ(t::Bytes(out, out + n), wantVol);

    auto pause = N9301::Frame::command(N9301::Command::PLAY_CONTROL, {2});
    n = pause.encode(out, sizeof out);
    const t::Bytes wantPause{0x04, 0xFB, 0x01, 0x02, 0x02};
    CHECK_EQ(t::Bytes(out, out + n), wantPause);

    uint8_t tiny[3];
    CHECK_EQ(vol.encode(tiny, sizeof tiny), 0u);       // does not fit: nothing written
}

TEST("N9301 parser: valid frames, back to back in one burst, both come out") {
    N9301::FrameParser p;
    N9301::Frame f;
    const t::Bytes a = t::cmd(0x04, {0x00, 0x01}), b = t::cmd(0x04, {0x00, 0x02});
    int got = 0;
    uint8_t lastState = 0;
    for (uint8_t byte : a) if (p.feed(byte, 100, f)) { got++; lastState = f.data[1]; }
    for (uint8_t byte : b) if (p.feed(byte, 100, f)) { got++; lastState = f.data[1]; }
    CHECK_EQ(got, 2);
    CHECK_EQ((int)lastState, 2);
}

TEST("N9301 parser: a corrupted frame is dropped and the next good one still parses") {
    N9301::FrameParser p;
    N9301::Frame f;
    t::Bytes bad = t::cmd(0x04, {0x00, 0x01});
    bad.back() ^= 0xFF;
    for (uint8_t byte : bad) CHECK(!p.feed(byte, 100, f));
    bool ok = false;
    for (uint8_t byte : t::cmd(0x04, {0x00, 0x02})) ok = p.feed(byte, 110, f);
    CHECK(ok);
    CHECK_EQ((int)f.data[1], 2);
}

TEST("N9301 parser: a half frame that stalls 500 ms is discarded, not glued to the next frame") {
    N9301::FrameParser p;
    N9301::Frame f;
    const t::Bytes half = t::cmd(0x04, {0x00, 0x01});
    CHECK(!p.feed(half[0], 100, f));
    CHECK(!p.feed(half[1], 101, f));
    bool ok = false;
    for (uint8_t byte : t::cmd(0x04, {0x00, 0x02})) ok = p.feed(byte, 900, f);     // 800 ms later
    CHECK(ok);
    CHECK_EQ((int)f.data[1], 2);
}

TEST("N9301 parser: an absurd length byte resets the parser instead of swallowing the stream") {
    N9301::FrameParser p;
    N9301::Frame f;
    CHECK(!p.feed(0x04, 100, f));
    CHECK(!p.feed(0xFB, 100, f));
    CHECK(!p.feed(0xFF, 100, f));                                                   // len 255: impossible
    bool ok = false;
    for (uint8_t byte : t::cmd(0x04, {0x00, 0x00})) ok = p.feed(byte, 101, f);
    CHECK(ok);
}

TEST("Player: the queue holds 8 commands and refuses the 9th instead of overwriting") {
    Player p(Serial2, Pins::PLAYER_RX, Pins::PLAYER_TX);
    p.begin();                                                                      // queues the loop-mode command
    for (int i = 0; i < 7; i++) CHECK(p.pause());
    CHECK(!p.pause());
}

// ======================================================================= card ids

TEST("CardId: last 4 UID bytes, upper-case hex, zero padded") {
    const uint8_t four[] = {0x04, 0xA1, 0xB2, 0xC3};
    const uint8_t seven[] = {0x04, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66};
    const uint8_t low[] = {0x00, 0x0F, 0x01, 0xAB};
    CHECK_EQ(std::string(CardId::fromUid(four, 4).hex), "04A1B2C3");
    CHECK_EQ(std::string(CardId::fromUid(seven, 7).hex), "33445566");
    CHECK_EQ(std::string(CardId::fromUid(low, 4).hex), "000F01AB");
    CHECK_EQ(CardId::fromUid(four, 4).filePath().str(), "/04A1B2C3.mp3");
}

TEST("CardId: console text is upper-cased and cut to 8 characters") {
    CHECK_EQ(std::string(CardId::fromText("04a1b2c3").hex), "04A1B2C3");
    CHECK_EQ(std::string(CardId::fromText("04a1b2c3ffff").hex), "04A1B2C3");
}

// ======================================================================= status LED

TEST("LED: one colour per state — amber booting, blue idle, green playing, red error") {
    StatusLED l(Pins::LED_R, Pins::LED_G, Pins::LED_B);
    l.begin();
    CHECK_EQ(t::ledColour(), "off");
    const std::pair<LedPattern, const char*> table[] = {
        {LedPattern::OFF, "off"}, {LedPattern::BOOTING, "amber"}, {LedPattern::IDLE, "blue"},
        {LedPattern::PLAYING, "green"}, {LedPattern::ERROR, "red"}};
    for (auto& [pattern, colour] : table) {
        l.set(pattern);
        l.loop();
        CHECK_EQ(t::ledColour(), std::string(colour));
    }
}

TEST("LED: an error flash blinks red for 2.5 s, then the state colour is back") {
    StatusLED l(Pins::LED_R, Pins::LED_G, Pins::LED_B);
    l.begin();
    l.set(LedPattern::IDLE);
    l.flashError();
    std::set<std::string> seen;
    while (fake::now < 2400) { fake::now += 10; l.loop(); seen.insert(t::ledColour()); }
    CHECK(seen == (std::set<std::string>{"red", "off"}));
    fake::now = 2600;
    l.loop();
    CHECK_EQ(t::ledColour(), "blue");
}

TEST("LED: the setup window blinks magenta, and an error flash beats it") {
    StatusLED l(Pins::LED_R, Pins::LED_G, Pins::LED_B);
    l.begin();
    l.set(LedPattern::PLAYING);
    l.setSetup(true);
    std::set<std::string> seen;
    for (int i = 0; i < 100; i++) { fake::now += 10; l.loop(); seen.insert(t::ledColour()); }
    CHECK(seen == (std::set<std::string>{"magenta", "off"}));

    l.flashError(1000);
    seen.clear();
    for (int i = 0; i < 90; i++) { fake::now += 10; l.loop(); seen.insert(t::ledColour()); }
    CHECK(seen == (std::set<std::string>{"red", "off"}));
}

// ======================================================================= boot

TEST("boot: UART is 9600 8N1 on the player pins; RC522 on VSPI with its CS already high") {
    t::boot();
    CHECK_EQ(Serial2.baud, 9600ul);
    CHECK_EQ(Serial2.config, (uint32_t)SERIAL_8N1);
    CHECK_EQ(Serial2.rxPin, (int)Pins::PLAYER_RX);
    CHECK_EQ(Serial2.txPin, (int)Pins::PLAYER_TX);

    CHECK_EQ(fake::spiBegins.size(), 1u);
    const auto& s = fake::spiBegins[0];
    CHECK_EQ(s.bus, (int)VSPI);
    CHECK_EQ(s.sck, (int)Pins::SPI_SCK);
    CHECK_EQ(s.miso, (int)Pins::SPI_MISO);
    CHECK_EQ(s.mosi, (int)Pins::SPI_MOSI);
    CHECK_EQ(s.pinOut[Pins::RFID_CS], (int)HIGH);
}

TEST("boot: amber LED, the player hears nothing for 5 s, then the loop mode, then volume, 500 ms apart") {
    t::boot();
    t::run(4900);
    CHECK_EQ(t::ledColour(), "amber");
    CHECK_EQ(t::chip.sent.size(), 0u);

    t::run(1700);
    CHECK_EQ(t::ledColour(), "blue");
    CHECK_EQ(t::chip.sent.size(), 2u);

    const t::Bytes loopMode{0x0B, 0xF4, 0x02, 0x01, 0x04, 0x06};                    // SET, SINGLE_THEN_STOP
    const t::Bytes volume{0x06, 0xF9, 0x02, 0x01, 0x0F, 0x11};                      // knob at half: 15
    CHECK_EQ(t::chip.sent[0].raw, loopMode);
    CHECK_EQ(t::chip.sent[1].raw, volume);
    CHECK(t::chip.sent[0].at >= 5000);
    CHECK(t::chip.sent[1].at - t::chip.sent[0].at >= 500);
    t::chipHappy();
}

TEST("boot: the health report names the RC522 pins when it does not answer") {
    fake::rfid.version = 0x00;
    t::boot();
    jukebox.health();
    CHECK_HAS(Serial.out, "RC522: NOT RESPONDING (read 0x00)");
    CHECK_HAS(Serial.out, "CS=5 SCK=18 MOSI=23 MISO=19 RST=22");
}

TEST("boot: the health report is happy with a real RC522") {
    t::boot();
    jukebox.health();
    CHECK_HAS(Serial.out, "RC522: OK (version 0x92)");
}

TEST("boot: card during the boot grace period is logged but plays nothing") {
    t::chip.files = {"/04A1B2C3.mp3"};
    t::boot();
    t::run(1000);
    t::tap(t::A, 500);
    CHECK_HAS(Serial.out, "[JUKEBOX] card 04A1B2C3 detected");
    CHECK_EQ(t::chip.playPaths(), 0u);
    t::run(6000);
    CHECK_EQ(t::chip.playPaths(), 0u);
}

TEST("boot: a card resting on a reader that keeps answering is logged once, not on every poll") {
    fake::rfid.halts = false;
    t::chip.files = {"/04A1B2C3.mp3"};
    fake::placeCard(t::A);
    t::boot();
    t::run(4000);
    CHECK_EQ(countOf(Serial.out, "[JUKEBOX] card 04A1B2C3 detected"), 1);
}

XTEST("KNOWN BUG: a card already on the reader at power-up never plays until it is lifted") {
    // The RC522 halts a card after reading it (PICC_HaltA), and a halted card ignores the REQA that
    // PICC_IsNewCardPresent() sends. CardReader reads it during the boot grace period (presentCard() ignores
    // it), and `cards.forget()` at the end of boot only clears the firmware's memory: the card itself stays
    // halted, so it is never seen again. The comment in Jukebox::loop says it "still gets to trigger".
    t::chip.files = {"/04A1B2C3.mp3"};
    fake::placeCard(t::A);
    t::boot();
    t::run(8000);
    CHECK_EQ(t::chip.playPaths(), 1u);
}

TEST("boot: a reader that keeps answering still lets a card present at power-up play") {
    fake::rfid.halts = false;
    t::chip.files = {"/04A1B2C3.mp3"};
    fake::placeCard(t::A);
    t::boot();
    t::run(8000);
    CHECK_EQ(t::chip.playPaths(), 1u);
}

XTEST("KNOWN BUG: the knob's volume is lost when a card is dropped the moment the player becomes ready") {
    // Player::playPath() empties the command queue ("a fresh card jumps the queue"), and so also deletes the
    // not-yet-sent volume command that the knob queued during the boot grace period. VolumeKnob only reports
    // *changes*, so nothing ever resends it: the player stays at its default volume until the knob is nudged.
    t::chip.files = {"/04A1B2C3.mp3"};
    t::boot();
    t::run(5000);                      // the very tick the player becomes ready
    fake::placeCard(t::A);
    t::run(3000);
    CHECK_EQ(t::chip.playPaths(), 1u);
    CHECK_EQ(t::chip.volume, 15);
}

// ======================================================================= cards

TEST("card: dropping a card plays /<UID>.mp3 and the LED turns green") {
    t::idle();
    CHECK_EQ(t::ledColour(), "blue");
    t::tap(t::A);

    const std::vector<std::string> want{"/04A1B2C3.mp3"};
    CHECK(t::chip.plays == want);
    CHECK_HAS(Serial.out, "[JUKEBOX] card 04A1B2C3 -> /04A1B2C3.mp3");
    CHECK_EQ(t::ledColour(), "green");

    const std::string path = "/04A1B2C3.mp3";
    t::Bytes payload{0x07};
    payload.insert(payload.end(), path.begin(), path.end());
    const t::Bytes wire = t::cmd(0x04, payload);
    CHECK_EQ(t::chip.of(0x04, 0x07).back().raw, wire);
    t::chipHappy();
}

TEST("card: a 7-byte UID names the file after its last 4 bytes") {
    t::idle();
    t::chip.files.insert("/33445566.mp3");
    t::tap({0x04, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66});
    const std::vector<std::string> want{"/33445566.mp3"};
    CHECK(t::chip.plays == want);
}

TEST("card: a card left resting on the reader does not restart its track") {
    t::idle();
    t::tap(t::A, 6000);
    CHECK_EQ(t::chip.playPaths(), 1u);
}

TEST("card: even a reader that keeps answering does not retrigger a resting card") {
    fake::rfid.halts = false;
    t::idle();
    t::tap(t::A, 6000);
    CHECK_EQ(t::chip.playPaths(), 1u);
}

TEST("card: a different card replaces the track, jumping any queued commands") {
    t::playing();
    t::lift();
    t::tap(t::B);
    const std::vector<std::string> want{"/04A1B2C3.mp3", "/04112233.mp3"};
    CHECK(t::chip.plays == want);
    CHECK_EQ(t::ledColour(), "green");
    t::chipHappy();
}

TEST("card: the same card dropped again while its track plays does not restart it") {
    t::playing();
    t::lift();
    t::tap(t::A);
    CHECK_EQ(t::chip.playPaths(), 1u);
}

TEST("card: when the track ends the LED goes blue and lifting + re-dropping the card plays it again") {
    t::playing();
    t::chip.endTrack();
    t::run(1300);                                          // the ESP32 asks "still playing?" once a second
    CHECK_HAS(Serial.out, "[PLAYER] finished");
    CHECK_EQ(t::ledColour(), "blue");
    CHECK_EQ(t::chip.playPaths(), 1u);                     // the card is still resting: no replay

    t::lift();
    t::tap(t::A);
    CHECK_EQ(t::chip.playPaths(), 2u);
    CHECK_EQ(t::ledColour(), "green");
}

TEST("card: a track still playing is polled once a second and keeps the LED green") {
    t::playing();
    const size_t before = t::chip.of(0x04, 0x00).size();
    t::run(5000);
    const size_t polls = t::chip.of(0x04, 0x00).size() - before;
    CHECK(polls >= 4 && polls <= 6);
    CHECK_EQ(t::ledColour(), "green");
}

TEST("card: a missing MP3 blinks red for 2.5 s, returns to blue, and a re-tap retries") {
    t::idle();
    t::chip.files.erase("/04112233.mp3");
    t::tap(t::B, 100);
    CHECK_HAS(Serial.out, "[PLAYER] error: file not found / unplayable");
    const auto seen = t::ledSeen(2200);
    CHECK(seen == (std::set<std::string>{"red", "off"}));
    t::run(500);
    CHECK_EQ(t::ledColour(), "blue");

    t::chip.files.insert("/04112233.mp3");                 // the owner copies the file onto the player's SD
    t::lift();
    t::tap(t::B);
    CHECK_EQ(t::chip.plays.size(), 1u);
    CHECK_EQ(t::ledColour(), "green");
}

TEST("card: a stray unsolicited error frame while idle only flashes the LED") {
    t::idle();
    t::chip.reply(t::frame(0xAA, 0x55, {0x00, 0x02}));
    t::run(100);
    CHECK_HAS(Serial.out, "[PLAYER] error: drive not found");
    CHECK(t::ledSeen(500).count("red") == 1);
}

// ======================================================================= setup button, through the whole app

TEST("button: one press pauses, the next resumes, with the right frames") {
    t::playing();
    t::click();
    t::run(1300);                                          // 350 ms to rule out a double press, then up to 500 ms in the queue
    CHECK_HAS(Serial.out, "[JUKEBOX] pause");
    CHECK_EQ(t::chip.state, 2);
    const t::Bytes pause{0x04, 0xFB, 0x01, 0x02, 0x02};
    CHECK_EQ(t::chip.of(0x04, 0x02).back().raw, pause);

    t::click();
    t::run(1300);
    CHECK_HAS(Serial.out, "[JUKEBOX] resume");
    CHECK_EQ(t::chip.state, 1);
    const t::Bytes resume{0x04, 0xFB, 0x01, 0x01, 0x01};
    CHECK_EQ(t::chip.of(0x04, 0x01).back().raw, resume);

    CHECK_EQ(t::ledColour(), "green");                     // pausing is not the end of the track
    t::chipHappy();
}

TEST("button: a paused track is still 'playing' to the poller (only STOPPED ends it)") {
    t::playing();
    t::click();
    t::run(5000);
    CHECK_LACKS(Serial.out, "[PLAYER] finished");
    CHECK_EQ(t::ledColour(), "green");
}

TEST("button: pressing while nothing plays does nothing") {
    t::idle();
    const size_t before = t::chip.sent.size();
    t::click();
    t::run(800);
    CHECK_EQ(t::chip.sent.size(), before);
    CHECK_LACKS(Serial.out, "[JUKEBOX] pause");
}

TEST("button: two quick presses restart the current track from 0") {
    t::playing();
    t::click(); t::run(100); t::click();
    t::run(800);
    CHECK_HAS(Serial.out, "[JUKEBOX] restart 04A1B2C3");
    const std::vector<std::string> want{"/04A1B2C3.mp3", "/04A1B2C3.mp3"};
    CHECK(t::chip.plays == want);
    CHECK_EQ(t::chip.pauses(), 0u);
    CHECK_EQ(t::ledColour(), "green");
}

TEST("button: restart works while paused and plays again") {
    t::playing();
    t::click(); t::run(1300);
    CHECK_EQ(t::chip.state, 2);
    t::click(); t::run(100); t::click(); t::run(1300);
    CHECK_EQ(t::chip.state, 1);
    CHECK_EQ(t::chip.playPaths(), 2u);
}

TEST("button: two quick presses with nothing playing do nothing") {
    t::idle();
    const size_t before = t::chip.sent.size();
    t::click(); t::run(100); t::click();
    t::run(800);
    CHECK_EQ(t::chip.sent.size(), before);
    CHECK_LACKS(Serial.out, "restart");
}

TEST("button: holding 5 s forgets Wi-Fi, opens the setup window, and leaves the music alone") {
    t::playing();
    fake::wifi.link = true;
    t::run(100);
    fake::press(Pins::SETUP_BUTTON);
    t::run(4900);
    CHECK(!fake::wifi.apUp);
    t::run(300);
    fake::release(Pins::SETUP_BUTTON);
    CHECK_HAS(Serial.out, "[WIFI] link dropped, setup window reopened");
    CHECK(fake::wifi.apUp);
    CHECK_EQ(fake::wifi.apName, "Jukebox-Setup");
    CHECK(fake::wifi.disconnects >= 1);
    t::run(800);
    CHECK_EQ(t::chip.pauses(), 0u);                        // letting go is not a press
    CHECK_EQ(t::chip.playPaths(), 1u);
    CHECK(t::chip.state == 1);
}

// ======================================================================= volume knob

TEST("volume: the knob maps 0..3300 mV onto 0..30 and sends only changes") {
    t::idle();
    CHECK_EQ(t::chip.volume, 15);
    const size_t base = t::chip.volumes();

    fake::adcMv[Pins::POT] = 2200;  t::run(1500);
    CHECK_EQ(t::chip.volume, 20);
    fake::adcMv[Pins::POT] = 1100;  t::run(1500);
    CHECK_EQ(t::chip.volume, 10);
    fake::adcMv[Pins::POT] = 0;     t::run(1500);
    CHECK_EQ(t::chip.volume, 0);
    fake::adcMv[Pins::POT] = 3300;  t::run(1500);
    CHECK_EQ(t::chip.volume, 30);

    const size_t sent = t::chip.volumes();
    CHECK(sent > base);
    t::run(5000);                                          // knob untouched: no chatter
    CHECK_EQ(t::chip.volumes(), sent);
    t::chipHappy();
}

TEST("volume: a reading above full scale (ADC calibration tolerance) clamps to 30") {
    t::idle();
    fake::adcMv[Pins::POT] = 3500;
    t::run(1500);
    CHECK_EQ(t::chip.volume, 30);
}

TEST("volume: the pot pin is set up as a calibrated 11 dB ADC input") {
    t::boot();
    CHECK_EQ(fake::pin[Pins::POT].mode, (int)INPUT);
    CHECK_EQ(fake::adcAttenuation[Pins::POT], (int)ADC_11db);
}

// ======================================================================= Wi-Fi setup window

TEST("wifi: a unit with no saved network opens the open 'Jukebox-Setup' hotspot at once, with wildcard DNS") {
    t::boot(false);
    CHECK_HAS(Serial.out, "[WIFI] no saved network");
    CHECK(fake::wifi.apUp);
    CHECK_EQ(fake::wifi.apName, "Jukebox-Setup");
    CHECK_EQ(fake::wifi.apPassword, "<none>");
    CHECK(fake::dns.running);
    CHECK_EQ(fake::dns.domain, "*");
    CHECK_EQ(fake::dns.answer, "192.168.4.1");
    CHECK(fake::http.running);
    CHECK(fake::wifi.begins.empty());
    CHECK(t::ledSeen(600) == (std::set<std::string>{"magenta", "off"}));
}

TEST("wifi: a unit with a saved network joins it, shows no setup window, and retries every 30 s") {
    t::boot();
    CHECK_EQ(fake::wifi.begins.size(), 1u);
    CHECK_EQ(fake::wifi.begins[0].first, "home");
    CHECK_EQ(fake::wifi.begins[0].second, "hunter2");
    CHECK(!fake::wifi.apUp);

    t::run(29000);
    CHECK_EQ(fake::wifi.begins.size(), 1u);
    t::run(2000);
    CHECK_EQ(fake::wifi.begins.size(), 2u);
    t::run(30000);
    CHECK_EQ(fake::wifi.begins.size(), 3u);
}

TEST("wifi: once the saved network is up the retries stop") {
    t::boot();
    t::run(1000);
    fake::wifi.link = true;
    t::run(90000);
    CHECK_EQ(fake::wifi.begins.size(), 1u);
    CHECK_HAS(Serial.out, "[WIFI] online, IP 192.168.1.50");
}

TEST("wifi: the portal answers every path with the form, so phones pop their sign-in prompt") {
    t::boot(false);
    for (const char* path : {"/", "/generate_204", "/hotspot-detect.html", "/connecttest.txt", "/anything/else"}) {
        fake::http.responses.clear();
        fake::request(HTTP_GET, path);
        t::run(20);
        CHECK_EQ(fake::http.responses.size(), 1u);
        CHECK_EQ(t::lastResponse().code, 200);
        CHECK_HAS(t::lastResponse().body, "<form action=\"/save\" method=\"POST\">");
        CHECK_HAS(t::lastResponse().body, "name=\"ssid\"");
    }
}

TEST("wifi: nothing is served while the setup window is closed") {
    t::boot();
    fake::request(HTTP_GET, "/");
    t::run(50);
    CHECK(fake::http.responses.empty());
}

TEST("wifi: saving a network stores it, connects, and closes the window once the link is up") {
    t::boot(false);
    fake::request(HTTP_POST, "/save", {{"ssid", "  Casa Mia "}, {"password", "pa55"}});
    t::run(20);
    CHECK_EQ(t::lastResponse().code, 200);
    CHECK_EQ(fake::nvs["wifi"]["ssid"], "Casa Mia");           // trimmed
    CHECK_EQ(fake::nvs["wifi"]["pass"], "pa55");
    CHECK_EQ(fake::wifi.begins.back().first, "Casa Mia");
    CHECK_EQ(fake::wifi.begins.back().second, "pa55");
    CHECK(fake::wifi.apUp);                                    // still open until the link is actually up

    fake::wifi.link = true;
    t::run(100);
    CHECK(!fake::wifi.apUp);
    CHECK(!fake::dns.running);
    CHECK(!fake::http.running);
    CHECK_HAS(Serial.out, "[WIFI] setup window closed (connected)");
    CHECK(t::ledSeen(600).count("magenta") == 0);
}

TEST("wifi: an empty, over-long or over-long-password submission is refused and stores nothing") {
    t::boot(false);
    const std::vector<std::map<std::string, std::string>> bad = {
        {{"ssid", ""}, {"password", "x"}},
        {{"ssid", "   "}, {"password", "x"}},
        {{"ssid", std::string(33, 'a')}, {"password", "x"}},
        {{"ssid", "ok"}, {"password", std::string(64, 'p')}},
    };
    for (const auto& form : bad) {
        fake::http.responses.clear();
        fake::request(HTTP_POST, "/save", form);
        t::run(20);
        CHECK_EQ(t::lastResponse().code, 400);
    }
    CHECK(fake::nvs["wifi"].empty());
    CHECK(fake::wifi.begins.empty());
}

TEST("wifi: the limits themselves are accepted (32-char name, 63-char password, open network)") {
    t::boot(false);
    fake::request(HTTP_POST, "/save", {{"ssid", std::string(32, 'a')}, {"password", std::string(63, 'p')}});
    t::run(20);
    CHECK_EQ(t::lastResponse().code, 200);
    fake::http.responses.clear();
    fake::request(HTTP_POST, "/save", {{"ssid", "OpenCafe"}, {"password", ""}});
    t::run(20);
    CHECK_EQ(t::lastResponse().code, 200);
    CHECK_EQ(fake::wifi.begins.back().second, "");
}

TEST("wifi: the setup window closes itself after exactly 5 minutes") {
    t::boot(false);
    t::run(299900);
    CHECK(fake::wifi.apUp);
    t::run(200);
    CHECK(!fake::wifi.apUp);
    CHECK_HAS(Serial.out, "[WIFI] setup window closed (timeout)");
    CHECK(t::ledSeen(600).count("magenta") == 0);
}

TEST("wifi: after a hold the link stays down — no reconnect attempts — until new credentials are saved") {
    t::boot();
    t::run(1000);
    fake::wifi.link = true;
    t::run(500);
    const size_t attempts = fake::wifi.begins.size();

    fake::press(Pins::SETUP_BUTTON);
    t::run(5200);
    fake::release(Pins::SETUP_BUTTON);
    CHECK(!fake::wifi.link);
    CHECK(fake::wifi.apUp);

    t::run(100000);                                            // well past the 30 s retry interval
    CHECK_EQ(fake::wifi.begins.size(), attempts);

    fake::request(HTTP_POST, "/save", {{"ssid", "new"}, {"password", "pw2"}});
    t::run(50);
    CHECK_EQ(fake::wifi.begins.size(), attempts + 1);
    CHECK_EQ(fake::wifi.begins.back().first, "new");
    fake::wifi.link = true;
    t::run(100);
    CHECK(!fake::wifi.apUp);
}

TEST("wifi: holding again while the window is open gives it a fresh 5 minutes") {
    t::boot(false);
    t::run(200000);
    fake::press(Pins::SETUP_BUTTON);
    t::run(5200);
    fake::release(Pins::SETUP_BUTTON);
    t::run(200000);                                            // 405 s since boot, 200 s since the second hold
    CHECK(fake::wifi.apUp);
}

// ======================================================================= serial console (simulator build)

TEST("console: 'CARD <hex>' behaves like a card, lower case included") {
    t::idle();
    for (char c : std::string("CARD 04a1b2c3\n")) Serial.in.push_back((uint8_t)c);
    t::run(300);
    const std::vector<std::string> want{"/04A1B2C3.mp3"};
    CHECK(t::chip.plays == want);
}

TEST("console: 'VOL <n>' sets the volume and is clamped to the player's 0..30") {
    t::idle();
    for (char c : std::string("VOL 99\n")) Serial.in.push_back((uint8_t)c);
    t::run(1200);
    CHECK_EQ(t::chip.volume, 30);
    for (char c : std::string("VOL 7\n")) Serial.in.push_back((uint8_t)c);
    t::run(1200);
    CHECK_EQ(t::chip.volume, 7);
}

int main(int argc, char** argv) { return runAll(argc, argv); }
