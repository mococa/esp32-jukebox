// Host tests for firmware/dac (ESP32 decodes MP3 from its own microSD, fetches missing tracks from S3). The real
// main.cpp is compiled unchanged against firmware/test/fakes; card, button, pot, LED, SD card, Wi-Fi, S3 and the
// MP3 decoder are simulated here.
#include "harness.h"
#include "../dac/src/main.cpp"

// ======================================================================= SetupButton gestures (unit level)
// 1 press = PRESS, 2 quick presses = DOUBLE_PRESS, release after 5-7 s = FORGET_WIFI, after 7-10 s = nothing, after 10 s+ = WIPE.

namespace btn {

using G = SetupButton::Gesture;

struct Rig {
    SetupButton b{Pins::SETUP_BUTTON};
    std::vector<std::pair<uint32_t, G>> got;      // (ms since the rig started, gesture)
    uint32_t t0;

    explicit Rig(bool heldAtBoot = false) {
        if (heldAtBoot) fake::press(Pins::SETUP_BUTTON); else fake::release(Pins::SETUP_BUTTON);
        b.begin();
        t0 = fake::now;
    }
    HoldStage stage() const { return b.stage(); }

    void run(uint32_t ms) {
        for (uint32_t i = 0; i < ms; i++) {
            fake::now++;
            const G g = b.poll();
            if (g != G::NONE) got.push_back({fake::now - t0, g});
        }
    }
    void down(uint32_t ms) { fake::press(Pins::SETUP_BUTTON); run(ms); }
    void up(uint32_t ms) { fake::release(Pins::SETUP_BUTTON); run(ms); }
    int count(G g) const { int n = 0; for (auto& e : got) n += e.second == g; return n; }
    uint32_t when(G g) const { for (auto& e : got) if (e.second == g) return e.first; return 0; }
};

}

TEST("button: one press is a PRESS, reported only once the double-press window has passed") {
    btn::Rig r;
    r.down(60); r.up(340);
    CHECK_EQ(r.got.size(), 0u);                       // 350 ms after the release it is still undecided
    r.run(200);
    CHECK_EQ(r.got.size(), 1u);
    CHECK_EQ(r.count(btn::G::PRESS), 1);
    CHECK(r.when(btn::G::PRESS) >= 60 + 350);
}

TEST("button: two quick presses are one DOUBLE_PRESS and no PRESS") {
    btn::Rig r;
    r.down(60); r.up(100); r.down(60); r.up(700);
    CHECK_EQ(r.got.size(), 1u);
    CHECK_EQ(r.count(btn::G::DOUBLE_PRESS), 1);
}

TEST("button: a second press 500 ms later is a second PRESS, not a double") {
    btn::Rig r;
    r.down(60); r.up(500); r.down(60); r.up(700);
    CHECK_EQ(r.count(btn::G::PRESS), 2);
    CHECK_EQ(r.count(btn::G::DOUBLE_PRESS), 0);
}

TEST("button: a 10 ms glitch is ignored") {
    btn::Rig r;
    r.down(10); r.up(1000);
    CHECK_EQ(r.got.size(), 0u);
}

TEST("button: contact bounce on press and release still counts as one press") {
    btn::Rig r;
    for (int i = 0; i < 5; i++) { r.down(3); r.up(3); }      // chatter while the contacts settle
    r.down(80);
    for (int i = 0; i < 5; i++) { r.up(3); r.down(3); }      // ... and while they let go
    r.up(800);
    CHECK_EQ(r.got.size(), 1u);
    CHECK_EQ(r.count(btn::G::PRESS), 1);
}

namespace btn {

const char* name(G g) {
    switch (g) {
        case G::NONE: return "NONE";
        case G::PRESS: return "PRESS";
        case G::DOUBLE_PRESS: return "DOUBLE_PRESS";
        case G::FORGET_WIFI: return "FORGET_WIFI";
        case G::WIPE: return "WIPE";
    }
    return "?";
}

// Hold the button for exactly `ms`, let go, wait out the double-press window: every gesture reported, comma separated.
std::string holdAndRelease(uint32_t ms, uint32_t tapFirst = 0) {
    Rig r;
    if (tapFirst) { r.down(tapFirst); r.up(100); }
    r.down(ms);
    r.up(1000);
    std::string s;
    for (auto& e : r.got) s += (s.empty() ? "" : ",") + std::string(name(e.second));
    return s;
}

}

TEST("button hold: releasing at exactly 5 s opens Wi-Fi setup, at 7 s cancels, at 10 s wipes — to the millisecond") {
    CHECK_EQ(btn::holdAndRelease(4999), "PRESS");                     // just short of 5 s: only a press
    CHECK_EQ(btn::holdAndRelease(5000), "FORGET_WIFI");
    CHECK_EQ(btn::holdAndRelease(6999), "FORGET_WIFI");
    CHECK_EQ(btn::holdAndRelease(7000), "");                          // warning zone: cancelled
    CHECK_EQ(btn::holdAndRelease(9999), "");
    CHECK_EQ(btn::holdAndRelease(10000), "WIPE");
    CHECK_EQ(btn::holdAndRelease(60000), "WIPE");
}

TEST("button hold: the stage follows the hold time and nothing is reported while the button is down") {
    btn::Rig r;
    CHECK(r.stage() == HoldStage::None);
    r.down(4900);
    CHECK(r.stage() == HoldStage::None);
    r.run(200);
    CHECK(r.stage() == HoldStage::SetupWifi);
    r.run(1800);                                                      // 6.9 s
    CHECK(r.stage() == HoldStage::SetupWifi);
    r.run(200);                                                       // 7.1 s
    CHECK(r.stage() == HoldStage::Cancel);
    r.run(2800);                                                      // 9.9 s
    CHECK(r.stage() == HoldStage::Cancel);
    r.run(200);                                                       // 10.1 s
    CHECK(r.stage() == HoldStage::Wipe);
    r.run(20000);
    CHECK(r.stage() == HoldStage::Wipe);                              // stays armed
    CHECK_EQ(r.got.size(), 0u);                                       // all of it with nothing reported
    r.up(1000);
    CHECK(r.stage() == HoldStage::None);
    CHECK_EQ(r.got.size(), 1u);
    CHECK(r.got[0].second == btn::G::WIPE);
}

TEST("button hold: a hold that follows a tap is just the hold — no press, no double-press") {
    CHECK_EQ(btn::holdAndRelease(5200, 60), "FORGET_WIFI");
    CHECK_EQ(btn::holdAndRelease(8000, 60), "");                      // cancelled, and the tap before it is not reported later
    CHECK_EQ(btn::holdAndRelease(10500, 60), "WIPE");
}

TEST("button hold: a button already down at power-up counts only once it has been let go") {
    btn::Rig r(true);
    r.run(15000);
    CHECK(r.stage() == HoldStage::None);                              // 15 s down, never armed
    r.up(1000);
    CHECK_EQ(r.got.size(), 0u);                                       // letting go reports nothing
    r.down(60); r.up(700);
    CHECK_EQ(r.got.size(), 1u);
    CHECK(r.got[0].second == btn::G::PRESS);                          // after that it works as usual
}

TEST("button hold: the stages work across the millis() wrap-around") {
    fake::now = 0xFFFFD000u;                                          // 12 s before the wrap
    CHECK_EQ(btn::holdAndRelease(5500), "FORGET_WIFI");
    fake::now = 0xFFFFD000u;
    CHECK_EQ(btn::holdAndRelease(10500), "WIPE");
}

TEST("button: gestures survive the millis() wrap-around") {
    fake::now = 0xFFFFFF00u;
    btn::Rig r;
    r.run(100);
    r.down(60); r.up(100); r.down(60); r.up(700);
    CHECK_EQ(r.count(btn::G::DOUBLE_PRESS), 1);
    CHECK_EQ(r.got.size(), 1u);
}

namespace t {

using Bytes = std::vector<uint8_t>;

const Bytes A{0x04, 0xA1, 0xB2, 0xC3};     // card A -> 04A1B2C3
const Bytes B{0x04, 0x11, 0x22, 0x33};     // card B -> 04112233

// The LED as the eye sees it: which channels are lit (colour name) and the PWM duty of the lit ones (0..255).
std::string ledColour() {
    const int r = fake::pwmDuty(Pins::LED_R), g = fake::pwmDuty(Pins::LED_G), b = fake::pwmDuty(Pins::LED_B);
    if (r < 0 || g < 0 || b < 0) return "undriven";
    if (!r && !g && !b) return "off";
    if (r && !g && !b) return "red";
    if (r && g && !b) return "amber";
    if (!r && g && !b) return "green";
    if (!r && !g && b) return "blue";
    if (r && !g && b) return "magenta";
    return "other";
}
int ledDutyNow() { return std::max({fake::pwmDuty(Pins::LED_R), fake::pwmDuty(Pins::LED_G), fake::pwmDuty(Pins::LED_B)}); }

void run(uint32_t ms, const std::function<void()>& each = {}) {
    const uint32_t start = fake::now;
    while (fake::now - start < ms) { loop(); if (each) each(); }
}

std::set<std::string> ledSeen(uint32_t ms) {
    std::set<std::string> s;
    run(ms, [&] { s.insert(ledColour()); });
    return s;
}

std::string url(const std::string& uid) { return std::string(Config::S3_BASE_URL) + "/" + uid + ".mp3"; }
std::string track(const std::string& uid) { return "/music/" + uid + ".mp3"; }

void onSd(const std::string& uid, const std::string& body = "MP3-A") { fake::sd.files[track(uid)] = body; }
void onS3(const std::string& uid, const std::string& body = "MP3-FROM-S3") { fake::s3.routes[url(uid)].body = body; }

uint32_t knobMv = 1650;                                                             // where the volume knob sits at power-up (half)

void boot(bool wifiSaved = true) {
    fake::sd.dirs.insert("/music");
    fake::sd.dirs.insert("/config");
    if (wifiSaved) fake::sd.files["/config/wifi.txt"] = "home\r\nsecret\r\n";      // println() ends lines with CRLF
    fake::adcMv[Pins::POT] = knobMv;
    setup();
}

void connect() { fake::wifi.link = true; run(100); }                                // the link comes up: the green "connected" flash is showing
void online() { connect(); run(Config::LED_CONNECTED_MS); }                         // ...and has finished: steady blue
void ready() { boot(); online(); }                                                   // booted and on Wi-Fi
void tap(const Bytes& uid, uint32_t ms = 100) { fake::placeCard(uid); run(ms); }
void lift(uint32_t ms = 700) { fake::removeCard(); run(ms); }

void click(uint32_t ms = 60) { fake::press(Pins::SETUP_BUTTON); run(ms); fake::release(Pins::SETUP_BUTTON); }

// a unit that is booted, online, and playing card A from its SD card
void playingA() { onSd("04A1B2C3"); ready(); tap(A); }

size_t eventIndex(const std::string& prefix) {
    for (size_t i = 0; i < fake::events.size(); i++) if (fake::events[i].rfind(prefix, 0) == 0) return i;
    return (size_t)-1;
}

const fake::Response& lastResponse() { CHECK(!fake::http.responses.empty()); return fake::http.responses.back(); }

}

// ======================================================================= boot

TEST("boot: RC522 on VSPI, SD on its own HSPI bus with its own pins, both chip selects high before either starts") {
    t::boot();
    CHECK_EQ(fake::spiBegins.size(), 2u);

    const auto& rc = fake::spiBegins[0];
    CHECK_EQ(rc.bus, (int)VSPI);
    CHECK_EQ(rc.sck, (int)Pins::SPI_SCK);
    CHECK_EQ(rc.miso, (int)Pins::SPI_MISO);
    CHECK_EQ(rc.mosi, (int)Pins::SPI_MOSI);

    const auto& sd = fake::spiBegins[1];
    CHECK_EQ(sd.bus, (int)HSPI);
    CHECK_EQ(sd.sck, (int)Pins::SD_SCK);
    CHECK_EQ(sd.miso, (int)Pins::SD_MISO);
    CHECK_EQ(sd.mosi, (int)Pins::SD_MOSI);

    for (const auto& b : fake::spiBegins) {
        CHECK_EQ(b.pinOut[Pins::RFID_CS], (int)HIGH);
        CHECK_EQ(b.pinOut[Pins::SD_CS], (int)HIGH);
    }
    CHECK_EQ(fake::sd.beginCs, (int)Pins::SD_CS);
    CHECK_EQ(fake::sd.beginBus, (int)HSPI);
}

TEST("boot: creates /music and /config on a blank card, mono DAC output on GPIO25 at half gain") {
    t::boot(false);
    CHECK(fake::sd.dirs.count("/music") == 1);
    CHECK(fake::sd.dirs.count("/config") == 1);
    CHECK_HAS(Serial.out, "[SD] Mounted.");
    CHECK_HAS(Serial.out, "[SYSTEM] Initialisation complete.");
    CHECK_EQ(fake::audio.outputMode, (int)AudioOutputI2S::INTERNAL_DAC);
    CHECK_EQ(fake::audio.channels, 1);
    CHECK(fabsf(fake::audio.gain - 0.5f) < 1e-6f);
}

TEST("boot: no SD card -> fatal, blinking red, and the unit does nothing else") {
    fake::sd.present = false;
    t::boot();
    CHECK_HAS(Serial.out, "[SD] Mount failed!");
    CHECK_HAS(Serial.out, "[FATAL] SD card unavailable.");
    CHECK_LACKS(Serial.out, "Initialisation complete");

    fake::placeCard(t::A);
    const auto seen = t::ledSeen(1000);
    CHECK(seen == (std::set<std::string>{"red", "off"}));
    CHECK(fake::audio.plays.empty());
    CHECK(fake::wifi.begins.empty());
    CHECK(!fake::wifi.apUp);
    CHECK(fake::s3.requests.empty());
}

TEST("boot: the health report says the SD card is mounted and the RC522 answers") {
    t::boot();
    CHECK_HAS(Serial.out, "[HEALTH] RC522: OK (version 0x92)");
    CHECK_HAS(Serial.out, "[HEALTH] SD card: mounted");
}

TEST("boot: the health report names the RC522 pins when it does not answer") {
    fake::rfid.version = 0xFF;
    t::boot();
    CHECK_HAS(Serial.out, "RC522: NOT RESPONDING (read 0xFF)");
    CHECK_HAS(Serial.out, "CS=5 SCK=18 MOSI=23 MISO=19 RST=22");
}

// ======================================================================= Wi-Fi and its LED

TEST("wifi: saved credentials (CRLF file) are joined; amber until the link is up, then blue") {
    t::boot();
    CHECK_EQ(fake::wifi.begins.size(), 1u);
    CHECK_EQ(fake::wifi.begins[0].first, "home");
    CHECK_EQ(fake::wifi.begins[0].second, "secret");
    CHECK(!fake::wifi.apUp);
    t::run(200);
    CHECK_EQ(t::ledColour(), "amber");
    t::online();
    CHECK_EQ(t::ledColour(), "blue");
}

TEST("wifi: losing the link turns the LED amber again, getting it back turns it blue") {
    t::ready();
    fake::wifi.link = false;
    t::run(100);
    CHECK_EQ(t::ledColour(), "amber");
    t::online();
    CHECK_EQ(t::ledColour(), "blue");
}

TEST("wifi: the firmware sends no reconnect attempts of its own — only the one at power-up") {
    t::boot();
    t::run(5 * 60 * 1000);
    CHECK_EQ(fake::wifi.begins.size(), 1u);                          // the driver reconnects by itself; we only watch the status
}

TEST("wifi: no saved network opens the setup hotspot at once and blinks magenta") {
    t::boot(false);
    CHECK_HAS(Serial.out, "[WIFI] no saved network");
    CHECK(fake::wifi.apUp);
    CHECK_EQ(fake::wifi.apName, "Jukebox-Setup");
    CHECK_EQ(fake::wifi.apPassword, "<none>");
    CHECK(fake::dns.running);
    CHECK_EQ(fake::dns.domain, "*");
    CHECK_EQ(fake::dns.answer, "192.168.4.1");
    CHECK(fake::wifi.begins.empty());
    t::run(5);
    CHECK(t::ledSeen(600) == (std::set<std::string>{"magenta", "off"}));
}

TEST("wifi: the portal answers every path with the form") {
    t::boot(false);
    for (const char* path : {"/", "/generate_204", "/hotspot-detect.html", "/ncsi.txt"}) {
        fake::http.responses.clear();
        fake::request(HTTP_GET, path);
        t::run(20);
        CHECK_EQ(fake::http.responses.size(), 1u);
        CHECK_EQ(t::lastResponse().code, 200);
        CHECK_HAS(t::lastResponse().body, "<form action=\"/save\" method=\"POST\">");
    }
}

TEST("wifi: saving a network writes ssid and password to /config/wifi.txt, connects, closes the window when online") {
    t::boot(false);
    fake::request(HTTP_POST, "/save", {{"ssid", " Casa Mia "}, {"password", "pa55"}});
    t::run(20);
    CHECK_EQ(t::lastResponse().code, 200);
    CHECK_EQ(fake::sd.files["/config/wifi.txt"], "Casa Mia\r\npa55\r\n");
    CHECK_EQ(fake::wifi.begins.back().first, "Casa Mia");
    CHECK_EQ(fake::wifi.begins.back().second, "pa55");
    CHECK(fake::wifi.apUp);

    fake::wifi.link = true;
    t::run(100);
    CHECK(!fake::wifi.apUp);
    CHECK(!fake::dns.running);
    CHECK_HAS(Serial.out, "[WIFI] setup window closed (connected)");
    CHECK_EQ(t::ledColour(), "green");                               // joined: a moment of green...
    t::run(Config::LED_CONNECTED_MS);
    CHECK_EQ(t::ledColour(), "blue");                                // ...then steady blue
}

TEST("wifi: what /save wrote is what the next boot reads back") {
    t::boot(false);
    fake::request(HTTP_POST, "/save", {{"ssid", "Casa"}, {"password", "pa55"}});
    t::run(20);
    String ssid, pass;                                          // what the next boot would read back
    Storage reread;
    CHECK(reread.loadWiFiCredentials(ssid, pass));
    CHECK_EQ(ssid.str(), "Casa");
    CHECK_EQ(pass.str(), "pa55");
}

TEST("wifi: a write-protected SD card answers 500 and does not connect to something it cannot remember") {
    t::boot(false);
    fake::sd.readOnly = true;
    fake::request(HTTP_POST, "/save", {{"ssid", "Casa"}, {"password", "pa55"}});
    t::run(20);
    CHECK_EQ(t::lastResponse().code, 500);
    CHECK(fake::wifi.begins.empty());
}

TEST("wifi: empty, over-long or over-long-password submissions are refused") {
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
    CHECK(fake::sd.files.count("/config/wifi.txt") == 0);
    CHECK(fake::wifi.begins.empty());
}

TEST("wifi: the setup window closes itself after exactly 5 minutes") {
    t::boot(false);
    t::run(299900);
    CHECK(fake::wifi.apUp);
    t::run(200);
    CHECK(!fake::wifi.apUp);
    CHECK_HAS(Serial.out, "[WIFI] setup window closed (timeout)");
}

TEST("wifi: after a hold the link stays down, with no reconnects, until new credentials are saved") {
    t::ready();
    const size_t attempts = fake::wifi.begins.size();
    fake::press(Pins::SETUP_BUTTON);
    t::run(5200);
    fake::release(Pins::SETUP_BUTTON);
    t::run(100);                                                     // the release is acted on once it is debounced
    CHECK_HAS(Serial.out, "[WIFI] link dropped, setup window reopened");
    CHECK(!fake::wifi.link);
    CHECK(fake::wifi.apUp);
    CHECK(t::ledSeen(600) == (std::set<std::string>{"magenta", "off"}));

    t::run(100000);
    CHECK_EQ(fake::wifi.begins.size(), attempts);

    fake::request(HTTP_POST, "/save", {{"ssid", "new"}, {"password", "pw2"}});
    t::run(50);
    CHECK_EQ(fake::wifi.begins.size(), attempts + 1);
}

// ======================================================================= cards and playback from the SD card

TEST("card: a track already on the SD card plays from /music without touching the network") {
    t::onSd("04A1B2C3");
    t::ready();
    t::tap(t::A);
    const std::vector<std::string> want{"/music/04A1B2C3.mp3"};
    CHECK(fake::audio.plays == want);
    CHECK_HAS(Serial.out, "[JUKEBOX] card 04A1B2C3 detected");
    CHECK_HAS(Serial.out, "[AUDIO] Playing /music/04A1B2C3.mp3");
    CHECK(fake::s3.requests.empty());
    CHECK_EQ(t::ledColour(), "blue");
}

TEST("card: UIDs are upper-case hex, zero padded, full length") {
    t::onSd("000F01AB");
    t::onSd("04112233445566");
    t::ready();
    t::tap({0x00, 0x0F, 0x01, 0xAB});
    t::lift();
    t::tap({0x04, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66});
    const std::vector<std::string> want{"/music/000F01AB.mp3", "/music/04112233445566.mp3"};
    CHECK(fake::audio.plays == want);
}

TEST("card: a card left resting on the reader does not restart its track") {
    t::playingA();
    t::run(6000);
    CHECK_EQ(fake::audio.plays.size(), 1u);
}

TEST("card: even a reader that keeps answering does not retrigger a resting card") {
    fake::rfid.halts = false;
    t::playingA();
    t::run(6000);
    CHECK_EQ(fake::audio.plays.size(), 1u);
}

TEST("card: a different card replaces the current track") {
    t::onSd("04112233");
    t::playingA();
    t::lift();
    t::tap(t::B);
    const std::vector<std::string> want{"/music/04A1B2C3.mp3", "/music/04112233.mp3"};
    CHECK(fake::audio.plays == want);
}

TEST("card: when a track ends on its own it says so, and re-dropping the card plays it again") {
    fake::audio.trackLoops = 500;
    t::playingA();
    t::run(1000);
    CHECK_HAS(Serial.out, "[AUDIO] Finished.");
    CHECK_EQ(fake::audio.plays.size(), 1u);                    // the card is still resting: no replay

    t::lift();
    t::tap(t::A);
    CHECK_EQ(fake::audio.plays.size(), 2u);
}

TEST("card: a corrupt MP3 blinks red, and a re-tap after replacing the file plays it") {
    t::onSd("04A1B2C3", "BAD-NOT-AN-MP3");
    t::ready();
    t::tap(t::A);
    CHECK(fake::audio.plays.empty());
    CHECK(t::ledSeen(600) == (std::set<std::string>{"red", "off"}));

    t::onSd("04A1B2C3", "GOOD");
    t::lift();
    t::tap(t::A);
    CHECK_EQ(fake::audio.plays.size(), 1u);
    CHECK_EQ(t::ledColour(), "blue");
}

// ======================================================================= S3: the SD card is a cache

TEST("s3: an unknown card is downloaded from <bucket>/<UID>.mp3, cached on the SD card, then played") {
    t::onS3("04A1B2C3", "THE-STORY");
    t::ready();
    t::tap(t::A);

    CHECK_EQ(fake::s3.requests.size(), 1u);
    CHECK_EQ(fake::s3.requests[0], t::url("04A1B2C3"));
    CHECK_EQ(fake::sd.files["/music/04A1B2C3.mp3"], "THE-STORY");
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3.part") == 0);
    CHECK_HAS(Serial.out, "[DOWNLOAD] Saved 9 bytes.");
    const std::vector<std::string> want{"/music/04A1B2C3.mp3"};
    CHECK(fake::audio.plays == want);
    CHECK_EQ(t::ledColour(), "blue");
}

TEST("s3: the second time the card is dropped the cached file plays, even with S3 gone") {
    fake::audio.trackLoops = 400;                                    // the first play ends, so the card is allowed to play again
    t::onS3("04A1B2C3");
    t::ready();
    t::tap(t::A);
    t::run(600);
    fake::s3.routes.clear();
    t::lift();
    t::tap(t::A);
    CHECK_EQ(fake::s3.requests.size(), 1u);
    CHECK_EQ(fake::audio.plays.size(), 2u);
}

TEST("s3: while downloading, the LED is on its blue 'downloading' blink, not an error colour") {
    t::onS3("04A1B2C3");
    t::ready();
    std::string seen;
    fake::s3.onGet = [&] { seen = t::ledColour(); };
    t::tap(t::A);
    CHECK(seen == "blue" || seen == "off");
}

TEST("s3: the running track is stopped before the TLS download starts (heap)") {
    t::onSd("04A1B2C3");
    t::onS3("04112233");
    t::ready();
    t::tap(t::A);
    t::lift();
    t::tap(t::B);
    const size_t stop = t::eventIndex("audio.stop"), get = t::eventIndex("http.get");
    CHECK(stop != (size_t)-1 && get != (size_t)-1);
    CHECK(stop < get);
    CHECK_EQ(fake::audio.plays.size(), 2u);
}

TEST("s3: without Wi-Fi an unknown card is an error — and dropping it again once online fixes it") {
    t::onS3("04A1B2C3");
    t::boot();                                                  // link never comes up
    t::run(200);
    t::tap(t::A);
    CHECK_HAS(Serial.out, "[JUKEBOX] No Wi-Fi, cannot download.");
    CHECK_HAS(Serial.out, "[JUKEBOX] Track unavailable.");
    CHECK(fake::s3.requests.empty());
    CHECK(fake::audio.plays.empty());
    CHECK(t::ledSeen(600) == (std::set<std::string>{"red", "off"}));

    t::online();
    t::lift();
    t::tap(t::A);
    CHECK_EQ(fake::s3.requests.size(), 1u);
    CHECK_EQ(fake::audio.plays.size(), 1u);
    CHECK_EQ(t::ledColour(), "blue");                           // the error indication is cleared by the success
}

TEST("s3: a 404 leaves nothing behind and shows an error") {
    t::ready();
    t::tap(t::A);
    CHECK_HAS(Serial.out, "[DOWNLOAD] HTTP 404");
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3") == 0);
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3.part") == 0);
    CHECK(fake::audio.plays.empty());
    CHECK(t::ledSeen(600) == (std::set<std::string>{"red", "off"}));
}

TEST("s3: a body shorter than Content-Length is discarded, never played") {
    t::onS3("04A1B2C3", std::string(400, 'x'));
    fake::s3.routes[t::url("04A1B2C3")].advertised = 1000;
    t::ready();
    t::tap(t::A);
    CHECK_HAS(Serial.out, "[DOWNLOAD] Incomplete.");
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3") == 0);
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3.part") == 0);
    CHECK(fake::audio.plays.empty());
}

TEST("s3: a full SD card discards the partial file") {
    t::onS3("04A1B2C3", std::string(5000, 'x'));
    t::ready();
    fake::sd.freeBytes = 2000;
    t::tap(t::A);
    CHECK_HAS(Serial.out, "[DOWNLOAD] Incomplete.");
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3") == 0);
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3.part") == 0);
    CHECK(fake::audio.plays.empty());
}

TEST("s3: a connection that goes silent is abandoned after 20 s and cleaned up") {
    t::onS3("04A1B2C3", "PARTIAL");
    fake::s3.routes[t::url("04A1B2C3")].stalls = true;
    t::ready();
    const uint32_t before = fake::now;
    fake::placeCard(t::A);
    t::run(1);
    const uint32_t took = fake::now - before;
    CHECK(took >= 20000 && took < 21000);
    CHECK_HAS(Serial.out, "[DOWNLOAD] Incomplete.");
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3") == 0);
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3.part") == 0);
}

TEST("s3: if the final rename fails nothing is kept and nothing plays") {
    t::onS3("04A1B2C3");
    t::ready();
    fake::sd.failRename = true;
    t::tap(t::A);
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3") == 0);
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3.part") == 0);
    CHECK(fake::audio.plays.empty());
    CHECK(t::ledSeen(600) == (std::set<std::string>{"red", "off"}));
}

TEST("s3: a .part left behind by an interrupted download is overwritten, not appended to") {
    t::onS3("04A1B2C3", "FRESH");
    fake::sd.dirs.insert("/music");
    fake::sd.files["/music/04A1B2C3.mp3.part"] = "STALE-GARBAGE";
    t::ready();
    t::tap(t::A);
    CHECK_EQ(fake::sd.files["/music/04A1B2C3.mp3"], "FRESH");
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3.part") == 0);
}

TEST("s3: an empty 200 response is not a track") {
    t::onS3("04A1B2C3", "");
    t::ready();
    t::tap(t::A);
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3") == 0);
    CHECK(fake::audio.plays.empty());
}

TEST("s3: a chunked response with no Content-Length is accepted") {
    t::onS3("04A1B2C3", "CHUNKED-BODY");
    fake::s3.routes[t::url("04A1B2C3")].advertised = -1;
    t::ready();
    t::tap(t::A);
    CHECK_EQ(fake::sd.files["/music/04A1B2C3.mp3"], "CHUNKED-BODY");
    CHECK_EQ(fake::audio.plays.size(), 1u);
}

TEST("s3: a failed download does not stop a re-tap from trying again") {
    t::ready();
    t::tap(t::A);
    CHECK_EQ(fake::s3.requests.size(), 1u);
    t::onS3("04A1B2C3");                                        // the file gets uploaded
    t::lift();
    t::tap(t::A);
    CHECK_EQ(fake::s3.requests.size(), 2u);
    CHECK_EQ(fake::audio.plays.size(), 1u);
}

// ======================================================================= setup button (through the whole app)

TEST("button: one press pauses the decoder, the next resumes it") {
    t::playingA();
    t::run(300);
    t::click();
    t::run(600);
    CHECK_HAS(Serial.out, "[AUDIO] pause");
    const long frozen = fake::audio.decodeLoops;
    t::run(500);
    CHECK_EQ(fake::audio.decodeLoops, frozen);                  // nothing decoded while paused

    t::click();
    t::run(600);
    CHECK_HAS(Serial.out, "[AUDIO] resume");
    CHECK(fake::audio.decodeLoops > frozen);
    CHECK_EQ(fake::audio.plays.size(), 1u);                     // resumed, not restarted
}

TEST("button: pressing while nothing plays does nothing") {
    t::ready();
    t::click();
    t::run(800);
    CHECK_LACKS(Serial.out, "[AUDIO] pause");
}

TEST("button: two quick presses restart the current track from 0") {
    t::playingA();
    t::run(300);
    t::click(); t::run(100); t::click();
    t::run(800);
    CHECK_HAS(Serial.out, "[JUKEBOX] restart 04A1B2C3");
    const std::vector<std::string> want{"/music/04A1B2C3.mp3", "/music/04A1B2C3.mp3"};
    CHECK(fake::audio.plays == want);
    CHECK_LACKS(Serial.out, "[AUDIO] pause");
}

TEST("button: two quick presses before any card was played do nothing") {
    t::ready();
    t::click(); t::run(100); t::click();
    t::run(800);
    CHECK(fake::audio.plays.empty());
    CHECK_LACKS(Serial.out, "restart");
}

// ======================================================================= setup button, offline and online
// The button logic must not care whether Wi-Fi is up: same flows, both ways.

static void pauseThenResume(bool online) {
    online ? t::ready() : t::boot();
    t::onSd("04A1B2C3");
    t::tap(t::A);
    t::run(300);
    t::click();
    t::run(600);
    CHECK_HAS(Serial.out, "[AUDIO] pause");
    const long frozen = fake::audio.decodeLoops;
    t::run(500);
    CHECK_EQ(fake::audio.decodeLoops, frozen);
    t::click();
    t::run(600);
    CHECK_HAS(Serial.out, "[AUDIO] resume");
    CHECK(fake::audio.decodeLoops > frozen);
    CHECK_EQ(fake::audio.plays.size(), 1u);
}
TEST("button online: one press pauses, the next press resumes") { pauseThenResume(true); }
TEST("button offline: one press pauses, the next press resumes") { pauseThenResume(false); }

static void doublePressRestartsFromZero(bool online) {
    fake::audio.trackLoops = 3000;                                   // a 3 s track
    online ? t::ready() : t::boot();
    t::onSd("04A1B2C3");
    t::tap(t::A);
    t::run(1500);                                                    // half way
    t::click(); t::run(100); t::click();
    t::run(500);                                                     // restarted ~0.6 s ago
    CHECK_HAS(Serial.out, "[JUKEBOX] restart 04A1B2C3");
    CHECK_EQ(fake::audio.plays.size(), 2u);
    t::run(2000);                                                    // without a restart it would have ended by now
    CHECK_LACKS(Serial.out, "[AUDIO] Finished.");
    t::run(1500);
    CHECK_HAS(Serial.out, "[AUDIO] Finished.");                      // and a full 3 s after the restart it does
}
TEST("button online: two quick presses play the track again from the very start") { doublePressRestartsFromZero(true); }
TEST("button offline: two quick presses play the track again from the very start") { doublePressRestartsFromZero(false); }

TEST("button: restarting a paused track plays it from 0 (and the next press pauses again)") {
    t::playingA();
    t::run(300);
    t::click(); t::run(600);                                         // paused
    const long frozen = fake::audio.decodeLoops;
    t::click(); t::run(100); t::click(); t::run(600);                // double press
    CHECK_EQ(fake::audio.plays.size(), 2u);
    CHECK(fake::audio.decodeLoops > frozen);                         // playing again, not left paused
    t::click(); t::run(600);
    CHECK_HAS(Serial.out, "[AUDIO] pause");                          // so the next single press is a PAUSE
    CHECK_LACKS(Serial.out, "[AUDIO] resume");
}

TEST("button: dropping another card while paused plays it, un-paused") {
    t::onSd("04112233");
    t::playingA();
    t::run(300);
    t::click(); t::run(600);
    t::lift();
    t::tap(t::B);
    CHECK_EQ(fake::audio.plays.size(), 2u);
    const long before = fake::audio.decodeLoops;
    t::run(300);
    CHECK(fake::audio.decodeLoops > before);
    t::click(); t::run(600);
    CHECK_HAS(Serial.out, "[AUDIO] pause");
    CHECK_LACKS(Serial.out, "[AUDIO] resume");
}

// ======================================================================= hold 5 s: forget Wi-Fi

TEST("hold: not yet at 4.9 s, and nothing is forgotten") {
    t::ready();
    fake::press(Pins::SETUP_BUTTON);
    t::run(4900);
    CHECK(!fake::wifi.apUp);
    CHECK(fake::sd.files.count("/config/wifi.txt") == 1);
    CHECK_LACKS(Serial.out, "link dropped");
}

TEST("hold: forgets the network for good, opens the portal, blinks magenta, and the music keeps playing") {
    t::playingA();
    t::run(300);
    fake::press(Pins::SETUP_BUTTON);
    t::run(5200);
    fake::release(Pins::SETUP_BUTTON);
    t::run(100);

    CHECK_HAS(Serial.out, "[WIFI] link dropped, setup window reopened");
    CHECK(fake::sd.files.count("/config/wifi.txt") == 0);            // gone from the SD card
    CHECK(fake::wifi.erased >= 1);                                   // and from the Wi-Fi driver's own storage
    String ssid, pass;
    Storage afterReboot;
    CHECK(!afterReboot.loadWiFiCredentials(ssid, pass));             // a power cycle finds no network: opens the portal at once
    CHECK(fake::wifi.apUp);
    CHECK_EQ(fake::wifi.apName, "Jukebox-Setup");
    CHECK(fake::dns.running);
    CHECK(!fake::wifi.link);

    CHECK(t::ledSeen(600) == (std::set<std::string>{"magenta", "off"}));

    const long before = fake::audio.decodeLoops;                     // not paused, not stopped
    t::run(300);
    CHECK(fake::audio.decodeLoops > before);
    CHECK_EQ(fake::audio.plays.size(), 1u);
    CHECK_LACKS(Serial.out, "[AUDIO] pause");
}

TEST("hold: works with no Wi-Fi connection too") {
    t::boot();
    fake::press(Pins::SETUP_BUTTON);
    t::run(5200);
    fake::release(Pins::SETUP_BUTTON);
    t::run(100);                                                     // the release is acted on once it is debounced
    CHECK(fake::wifi.apUp);
    CHECK(fake::sd.files.count("/config/wifi.txt") == 0);
    CHECK(t::ledSeen(600) == (std::set<std::string>{"magenta", "off"}));
}

// ---- staged hold: 5-7 s Wi-Fi setup, 7-10 s cancel, 10 s+ wipe — acting on release, the LED showing the stage while held

static void holdFor(uint32_t ms) {
    fake::press(Pins::SETUP_BUTTON);
    t::run(ms);
    fake::release(Pins::SETUP_BUTTON);
}

static size_t filesIn(const std::string& dir) {
    size_t n = 0;
    for (const auto& f : fake::sd.files) if (fake::parentOf(f.first) == dir) n++;
    return n;
}

TEST("hold: while held the LED shows normal, then steady magenta, then red breathing, then red quick blink — and nothing fires") {
    t::playingA();
    t::run(300);
    fake::press(Pins::SETUP_BUTTON);
    t::run(4900);
    CHECK_EQ(t::ledColour(), "blue");                                // under 5 s: nothing special

    t::run(200);                                                     // 5.1 s: the colour changes at once, still held
    CHECK(t::ledSeen(1400) == (std::set<std::string>{"magenta"}));   // steady magenta, 5.1 s to 6.5 s

    t::run(1000);                                                    // 7.5 s: warning zone
    std::set<std::string> colours;
    std::set<int> duties;
    t::run(1900, [&] { colours.insert(t::ledColour()); duties.insert(t::ledDutyNow()); });
    CHECK(colours == (std::set<std::string>{"red", "off"}));
    CHECK(duties.size() > 100);                                      // breathing: a smooth fade, not a blink

    t::run(700);                                                     // 10.1 s: wipe armed
    std::vector<uint32_t> on;
    bool lit = t::ledDutyNow() > 0;
    std::set<std::string> alarm;
    t::run(1500, [&] {
        const bool now = t::ledDutyNow() > 0;
        if (now && !lit) on.push_back(fake::now);
        lit = now;
        alarm.insert(t::ledColour());
    });
    CHECK(alarm == (std::set<std::string>{"red", "off"}));
    std::set<uint32_t> gaps;
    for (size_t i = 1; i < on.size(); i++) gaps.insert(on[i] - on[i - 1]);
    CHECK(gaps == (std::set<uint32_t>{300}));                        // quick blink

    CHECK_LACKS(Serial.out, "link dropped");                         // all of that, and still nothing has happened
    CHECK_LACKS(Serial.out, "[WIPE]");
    CHECK(fake::sd.files.count("/config/wifi.txt") == 1);
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3") == 1);
    CHECK_EQ(fake::audio.plays.size(), 1u);
}

TEST("hold: released between 5 and 7 s opens the Wi-Fi setup window and leaves every story alone") {
    t::playingA();
    t::run(300);
    holdFor(6000);
    t::run(100);
    CHECK_HAS(Serial.out, "[WIFI] link dropped, setup window reopened");
    CHECK(fake::wifi.apUp);
    CHECK(fake::sd.files.count("/config/wifi.txt") == 0);
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3") == 1);
    CHECK_LACKS(Serial.out, "[WIPE]");
    const long before = fake::audio.decodeLoops;
    t::run(300);
    CHECK(fake::audio.decodeLoops > before);                         // still playing
}

TEST("hold: released between 7 and 10 s cancels — nothing forgotten, nothing wiped, the LED goes back to blue") {
    t::playingA();
    t::run(300);
    holdFor(8500);
    t::run(100);
    CHECK(!fake::wifi.apUp);
    CHECK(fake::sd.files.count("/config/wifi.txt") == 1);
    CHECK(fake::sd.files.count("/music/04A1B2C3.mp3") == 1);
    CHECK_LACKS(Serial.out, "link dropped");
    CHECK_LACKS(Serial.out, "[WIPE]");
    CHECK_LACKS(Serial.out, "[AUDIO] pause");                        // and it is not read as a press either
    t::run(700);
    CHECK(t::ledSeen(1500) == (std::set<std::string>{"blue"}));
    const long before = fake::audio.decodeLoops;
    t::run(300);
    CHECK(fake::audio.decodeLoops > before);
}

TEST("hold: released after 10 s wipes every story and the saved Wi-Fi, stops the music, and opens the setup window") {
    t::onSd("04112233");
    t::onSd("0A0B0C0D");
    fake::sd.files["/music/DEAD0000.mp3.part"] = "half a download";   // leftovers go too
    fake::sd.files["/keep.txt"] = "not ours";                        // outside /music and /config: untouched
    fake::sd.dirs.insert("/music/sub");                              // a stray sub-folder is left alone
    fake::sd.files["/music/sub/x.mp3"] = "nested";
    t::playingA();
    t::run(300);
    CHECK_EQ(filesIn("/music"), 4u);

    std::set<std::string> colours;
    std::set<int> duties;
    int removals = 0;
    std::vector<std::string> removedPaths;
    fake::sd.onRemove = [&](const std::string& p) { removals++; removedPaths.push_back(p); colours.insert(t::ledColour()); duties.insert(t::ledDutyNow()); };

    holdFor(10500);
    t::run(100);

    CHECK_HAS(Serial.out, "[WIPE] deleting stories and settings from the SD card");
    CHECK_HAS(Serial.out, "[WIPE] done, 5 files removed");           // 4 in /music + wifi.txt
    CHECK_EQ(filesIn("/music"), 0u);
    CHECK_EQ(filesIn("/config"), 0u);
    CHECK(fake::sd.dirs.count("/music") == 1);                       // the folders stay
    CHECK(fake::sd.dirs.count("/config") == 1);
    CHECK(fake::sd.files.count("/keep.txt") == 1);
    CHECK(colours == (std::set<std::string>{"red"}));                // solid red the whole time it deletes...
    CHECK(duties == (std::set<int>{255}));
    CHECK(removals >= 5);                                            // every file was deleted one by one (forgetting Wi-Fi tries once more, harmlessly)
    CHECK(std::find(removedPaths.begin(), removedPaths.end(), "/music/sub") == removedPaths.end());   // a sub-folder is not "removed" as if it were a file
    CHECK(fake::sd.dirs.count("/music/sub") == 1);
    CHECK(fake::sd.files.count("/music/sub/x.mp3") == 1);            // only the files directly in /music and /config are wiped

    CHECK(t::eventIndex("audio.stop") != (size_t)-1);                // the music stopped first
    const long frozen = fake::audio.decodeLoops;
    t::run(300);
    CHECK_EQ(fake::audio.decodeLoops, frozen);

    CHECK(fake::wifi.apUp);                                          // ...and then the setup window opens
    CHECK(fake::wifi.erased >= 1);
    CHECK(!fake::wifi.link);
    CHECK(t::ledSeen(600) == (std::set<std::string>{"magenta", "off"}));

    t::lift();                                                       // card A's story is gone, and there is no network to fetch it
    t::tap(t::A);
    CHECK_EQ(fake::audio.plays.size(), 1u);
    CHECK_HAS(Serial.out, "[JUKEBOX] No Wi-Fi, cannot download.");
}

TEST("hold: the wipe works with no Wi-Fi connection and an empty music folder") {
    t::boot();
    t::run(300);
    holdFor(10500);
    t::run(100);
    CHECK_HAS(Serial.out, "[WIPE] done, 1 files removed");           // just the saved Wi-Fi
    CHECK(fake::wifi.apUp);
}

TEST("hold: a button already down at power-up (a latched rocker) is ignored until it is let go") {
    fake::press(Pins::SETUP_BUTTON);
    t::ready();
    t::run(12000);                                                   // well into 'wipe' territory
    CHECK(t::ledSeen(1000) == (std::set<std::string>{"blue"}));      // the LED never changes
    fake::release(Pins::SETUP_BUTTON);
    t::run(1000);
    CHECK(!fake::wifi.apUp);
    CHECK(fake::sd.files.count("/config/wifi.txt") == 1);
    CHECK_LACKS(Serial.out, "[WIPE]");
    CHECK_LACKS(Serial.out, "link dropped");
    holdFor(5500);                                                   // but the next hold counts normally
    t::run(100);
    CHECK(fake::wifi.apUp);
}

TEST("hold: after forgetting, a newly saved network is joined and remembered") {
    t::ready();
    fake::press(Pins::SETUP_BUTTON);
    t::run(5200);
    fake::release(Pins::SETUP_BUTTON);
    fake::request(HTTP_POST, "/save", {{"ssid", "NewNet"}, {"password", "pw"}});
    t::run(50);
    CHECK_EQ(fake::wifi.begins.back().first, "NewNet");
    CHECK_EQ(fake::sd.files["/config/wifi.txt"], "NewNet\r\npw\r\n");
    fake::wifi.link = true;
    t::run(100);
    CHECK(!fake::wifi.apUp);
    CHECK_EQ(t::ledColour(), "green");                               // joined: a moment of green...
    t::run(Config::LED_CONNECTED_MS);
    CHECK_EQ(t::ledColour(), "blue");                                // ...then steady blue
}

// ======================================================================= Wi-Fi up vs down: playback and LED

TEST("offline: a track already on the SD card plays with Wi-Fi never connected; LED amber, never red") {
    t::onSd("04A1B2C3");
    t::boot();                                                       // the link never comes up
    t::run(300);
    t::tap(t::A);
    const std::vector<std::string> want{"/music/04A1B2C3.mp3"};
    CHECK(fake::audio.plays == want);
    CHECK(fake::s3.requests.empty());
    CHECK_LACKS(Serial.out, "No Wi-Fi");
    CHECK(t::ledSeen(1500) == (std::set<std::string>{"amber"}));
}

TEST("offline: with no network configured at all (setup window open) cached tracks still play") {
    t::onSd("04A1B2C3");
    t::boot(false);
    t::run(300);
    t::tap(t::A);
    CHECK_EQ(fake::audio.plays.size(), 1u);
    CHECK(t::ledSeen(600) == (std::set<std::string>{"magenta", "off"}));
}

TEST("online: a cached track plays and the LED is a steady blue") {
    t::onSd("04A1B2C3");
    t::ready();
    t::tap(t::A);
    CHECK_EQ(fake::audio.plays.size(), 1u);
    CHECK(t::ledSeen(1500) == (std::set<std::string>{"blue"}));
}

TEST("wifi drops mid-track: the music carries on, LED goes amber, and blue again when it returns") {
    t::playingA();
    t::run(300);
    CHECK_EQ(t::ledColour(), "blue");
    fake::wifi.link = false;
    long before = fake::audio.decodeLoops;
    t::run(500);
    CHECK_EQ(t::ledColour(), "amber");
    CHECK(fake::audio.decodeLoops > before);
    CHECK_EQ(fake::audio.plays.size(), 1u);
    t::online();
    CHECK_EQ(t::ledColour(), "blue");
}

TEST("wifi down for minutes mid-track: the music is never interrupted, and we send no reconnect attempts of our own") {
    t::playingA();
    fake::wifi.link = false;
    const size_t attempts = fake::wifi.begins.size();
    const long before = fake::audio.decodeLoops;
    t::run(65000);
    CHECK_EQ(fake::wifi.begins.size(), attempts);                    // reconnecting is the driver's job
    CHECK(fake::audio.decodeLoops > before + 60000);
    CHECK_EQ(fake::audio.plays.size(), 1u);
}

// ---- the link is the driver's business; a card that needs it waits a moment

TEST("wifi: an unknown card offline starts one fresh attempt, waits 10 s keeping the LED amber, then gives up with the red blink") {
    t::boot();
    t::run(300);
    const size_t attempts = fake::wifi.begins.size();
    std::set<std::string> waiting;
    fake::wifi.onStatus = [&] { waiting.insert(t::ledColour()); };
    const uint32_t before = fake::now;
    fake::placeCard(t::A);
    t::run(1);                                                       // the card is handled inside this one loop pass
    fake::wifi.onStatus = nullptr;

    const uint32_t waited = fake::now - before;
    CHECK(waited >= 10000 && waited < 10100);
    CHECK_EQ(fake::wifi.begins.size(), attempts + 1);                // one fresh attempt, not a stream of them
    CHECK(waiting == (std::set<std::string>{"amber"}));
    CHECK_HAS(Serial.out, "[JUKEBOX] No Wi-Fi, cannot download.");
    CHECK(fake::s3.requests.empty());
    CHECK(t::ledSeen(600) == (std::set<std::string>{"red", "off"}));
}

TEST("wifi: if the link comes back during that wait the story downloads, plays, and the LED flashes green") {
    t::onS3("04A1B2C3");
    t::boot();
    t::run(300);
    fake::wifi.linkAt = fake::now + 4000;                            // the router returns 4 s from now
    const uint32_t before = fake::now;
    fake::placeCard(t::A);
    t::run(1);

    const uint32_t waited = fake::now - before;
    CHECK(waited >= 4000 && waited < 4200);                          // it did not sit out the whole 10 s
    CHECK_EQ(fake::s3.requests.size(), 1u);
    CHECK_EQ(fake::audio.plays.size(), 1u);
    CHECK(Serial.out.find("[WIFI] online") < Serial.out.find("[DOWNLOAD] Saved"));    // the link-up is noticed when it happens, not after the download
    t::run(20);                                                      // the next loop pass: the download is over, the green flash shows
    CHECK_EQ(t::ledColour(), "green");
    t::run(Config::LED_CONNECTED_MS);
    CHECK_EQ(t::ledColour(), "blue");
}

TEST("wifi: with no saved network a new card fails at once — there is nothing to wait for") {
    t::boot(false);
    t::run(300);
    const uint32_t before = fake::now;
    fake::placeCard(t::A);
    t::run(1);
    CHECK(fake::now - before < 100);
    CHECK(fake::wifi.begins.empty());
    CHECK_HAS(Serial.out, "[JUKEBOX] No Wi-Fi, cannot download.");
}

TEST("wifi: right after forgetting the network a new card fails at once") {
    t::ready();
    holdFor(6000);
    t::run(100);
    const size_t attempts = fake::wifi.begins.size();
    const uint32_t before = fake::now;
    fake::placeCard(t::A);
    t::run(1);
    CHECK(fake::now - before < 100);
    CHECK_EQ(fake::wifi.begins.size(), attempts);
}

TEST("wifi: when connected a new card downloads at once, with no fresh attempt") {
    t::onS3("04A1B2C3");
    t::ready();
    const size_t attempts = fake::wifi.begins.size();
    const uint32_t before = fake::now;
    fake::placeCard(t::A);
    t::run(1);
    CHECK(fake::now - before < 100);
    CHECK_EQ(fake::wifi.begins.size(), attempts);
    CHECK_EQ(fake::audio.plays.size(), 1u);
}

TEST("wifi: a track already on the SD card never waits for the network, even offline") {
    t::onSd("04A1B2C3");
    t::boot();
    t::run(300);
    const uint32_t before = fake::now;
    fake::placeCard(t::A);
    t::run(1);
    CHECK(fake::now - before < 100);
    CHECK_EQ(fake::wifi.begins.size(), 1u);                          // only the one from power-up
    CHECK_EQ(fake::audio.plays.size(), 1u);
}

TEST("wifi: while a new card waits for the link, the track that is playing keeps playing") {
    t::onSd("04A1B2C3");
    t::boot();
    t::run(300);
    t::tap(t::A);
    t::lift();
    const long before = fake::audio.decodeLoops;
    t::tap(t::B, 1);
    CHECK(fake::audio.decodeLoops - before >= 9900);                 // the decoder was fed through all 10 s of the wait
    CHECK(t::eventIndex("audio.stop") == (size_t)-1);
    CHECK_EQ(fake::audio.plays.size(), 1u);
}

// ---- the same card again

TEST("same card: dropping the card whose track is playing does nothing — no restart, no new track") {
    fake::audio.trackLoops = 3000;                                   // a 3 s track
    t::playingA();
    t::run(900);
    t::lift();
    t::tap(t::A);
    CHECK_EQ(fake::audio.plays.size(), 1u);
    CHECK_HAS(Serial.out, "[JUKEBOX] card 04A1B2C3 is already playing");
    CHECK_LACKS(Serial.out, "[AUDIO] Finished.");
    t::run(1400);                                                    // ~3.1 s after it started: still on its original schedule
    CHECK_HAS(Serial.out, "[AUDIO] Finished.");                      // a restart would have run until ~4.9 s
}

TEST("same card: dropped again while its track is paused, it stays paused") {
    t::playingA();
    t::run(300);
    t::click();
    t::run(1300);
    CHECK_HAS(Serial.out, "[AUDIO] pause");
    t::lift();
    t::tap(t::A);
    CHECK_EQ(fake::audio.plays.size(), 1u);
    const long frozen = fake::audio.decodeLoops;
    t::run(500);
    CHECK_EQ(fake::audio.decodeLoops, frozen);
}

TEST("same card: a different card plays from the start, and the first card plays from the start again after it") {
    t::onSd("04112233");
    t::playingA();
    t::lift();
    t::tap(t::B);
    t::lift();
    t::tap(t::A);
    const std::vector<std::string> want{"/music/04A1B2C3.mp3", "/music/04112233.mp3", "/music/04A1B2C3.mp3"};
    CHECK(fake::audio.plays == want);
}

TEST("same card: once its track has ended, dropping it plays it again") {
    fake::audio.trackLoops = 400;
    t::playingA();
    t::run(600);
    CHECK_HAS(Serial.out, "[AUDIO] Finished.");
    t::lift();
    t::tap(t::A);
    CHECK_EQ(fake::audio.plays.size(), 2u);
    CHECK_LACKS(Serial.out, "already playing");
}

TEST("same card: a new card whose download fails silences the track — the first card then plays again") {
    t::playingA();
    t::lift();
    t::tap(t::B);                                                    // unknown, S3 has nothing: 404, and the music was stopped for it
    CHECK_HAS(Serial.out, "[DOWNLOAD] HTTP 404");
    CHECK(t::eventIndex("audio.stop") != (size_t)-1);
    t::lift();
    t::tap(t::A);
    CHECK_EQ(fake::audio.plays.size(), 2u);                          // A is not "already playing": it was cut off
    CHECK_LACKS(Serial.out, "already playing");
}

TEST("same card: a failed download is tried again when the card is lifted and dropped again") {
    t::ready();
    t::tap(t::A);
    CHECK_EQ(fake::s3.requests.size(), 1u);
    t::lift();
    t::tap(t::A);
    CHECK_EQ(fake::s3.requests.size(), 2u);
}

TEST("offline: an unknown card is reported by the red blink, plays nothing and touches no network") {
    t::boot();
    t::run(300);
    t::tap(t::A);
    CHECK_HAS(Serial.out, "[JUKEBOX] No Wi-Fi, cannot download.");
    CHECK(fake::s3.requests.empty());
    CHECK(fake::audio.plays.empty());
    CHECK(t::ledSeen(1000) == (std::set<std::string>{"red", "off"}));            // not the amber of 'Wi-Fi down'
}

TEST("offline: an unknown card while a track plays does not cut the track off") {
    t::onSd("04A1B2C3");
    t::boot();
    t::run(300);
    t::tap(t::A);
    t::lift();
    t::tap(t::B);                                                    // B is not on the card and there is no network
    CHECK_EQ(fake::audio.plays.size(), 1u);
    CHECK(t::eventIndex("audio.stop") == (size_t)-1);
    const long before = fake::audio.decodeLoops;
    t::run(300);
    CHECK(fake::audio.decodeLoops > before);
    CHECK(t::ledSeen(600) == (std::set<std::string>{"red", "off"}));
}

TEST("download: the LED breathes blue — a smooth fade, not a hard blink — for the whole transfer, then steady blue") {
    t::onS3("04A1B2C3", std::string(60 * 1024, 'x'));
    fake::s3.msPerRead = 70;                                         // a slow link: ~4 s for sixty 1 KB chunks (70 ms: not a divisor of the breath, so many levels get sampled)
    t::ready();
    std::set<std::string> colours;
    std::set<int> duties;
    fake::onNetRead = [&] { colours.insert(t::ledColour()); duties.insert(t::ledDutyNow()); };
    t::tap(t::A, 50);
    CHECK(colours == (std::set<std::string>{"blue", "off"}));
    CHECK(duties.size() >= 15);                                      // many brightness levels: it fades
    CHECK(*duties.rbegin() >= 200 && *duties.begin() <= 60);          // from nearly full down to nearly dark
    CHECK_EQ(fake::audio.plays.size(), 1u);
    fake::onNetRead = nullptr;
    CHECK(t::ledSeen(600) == (std::set<std::string>{"blue"}));
    CHECK_EQ(t::ledDutyNow(), 255);                                  // and back to steady, full-brightness Wi-Fi blue
}

TEST("download: a failed download ends the blink and shows the red error blink") {
    t::onS3("04A1B2C3", std::string(2048, 'x'));
    fake::s3.routes[t::url("04A1B2C3")].advertised = 9999;           // cut short
    t::ready();
    t::tap(t::A);
    CHECK(t::ledSeen(600) == (std::set<std::string>{"red", "off"}));
}

// ======================================================================= status LED: colour + rhythm
// Steady / SlowBlink (breathing, 2 s) / Blink (0.5 s) / QuickBlink (0.3 s); red errors last 3 s, fatal never ends.

TEST("LED brightness: Steady is always full") {
    for (uint32_t e : {0u, 1u, 999u, 123456u}) CHECK(ledBrightness(LedRhythm::Steady, e) == 1.0f);
}

TEST("LED brightness: Blink is lit for the first 250 ms of every 500 ms cycle and dark for the next 250") {
    for (uint32_t base = 0; base < 2000; base += 500) {
        CHECK(ledBrightness(LedRhythm::Blink, base) == 1.0f);
        CHECK(ledBrightness(LedRhythm::Blink, base + 249) == 1.0f);
        CHECK(ledBrightness(LedRhythm::Blink, base + 250) == 0.0f);
        CHECK(ledBrightness(LedRhythm::Blink, base + 499) == 0.0f);
    }
}

TEST("LED brightness: QuickBlink is lit for 150 ms of every 300 ms cycle and dark for the other 150") {
    for (uint32_t base = 0; base < 1200; base += 300) {
        CHECK(ledBrightness(LedRhythm::QuickBlink, base) == 1.0f);
        CHECK(ledBrightness(LedRhythm::QuickBlink, base + 149) == 1.0f);
        CHECK(ledBrightness(LedRhythm::QuickBlink, base + 150) == 0.0f);
        CHECK(ledBrightness(LedRhythm::QuickBlink, base + 299) == 0.0f);
    }
}

TEST("LED brightness: SlowBlink is a linear breath — full, down to dark at 1 s, back to full at 2 s") {
    auto near = [](float a, float b) { return fabsf(a - b) < 1e-5f; };
    CHECK(near(ledBrightness(LedRhythm::SlowBlink, 0), 1.0f));
    CHECK(near(ledBrightness(LedRhythm::SlowBlink, 250), 0.75f));
    CHECK(near(ledBrightness(LedRhythm::SlowBlink, 500), 0.5f));
    CHECK(near(ledBrightness(LedRhythm::SlowBlink, 1000), 0.0f));
    CHECK(near(ledBrightness(LedRhythm::SlowBlink, 1500), 0.5f));
    CHECK(near(ledBrightness(LedRhythm::SlowBlink, 2000), 1.0f));
    CHECK(near(ledBrightness(LedRhythm::SlowBlink, 2250), 0.75f));            // and it repeats
    for (uint32_t e = 0; e < 1000; e += 100) {                                // equal time steps, equal brightness steps
        CHECK(near(ledBrightness(LedRhythm::SlowBlink, e) - ledBrightness(LedRhythm::SlowBlink, e + 100), 0.1f));
        CHECK(near(ledBrightness(LedRhythm::SlowBlink, 1000 + e + 100) - ledBrightness(LedRhythm::SlowBlink, 1000 + e), 0.1f));
    }
}

TEST("LED duty: gamma-corrected so equal brightness steps look equal, full range, never out of bounds") {
    CHECK_EQ((int)ledDuty(0.0f), 0);
    CHECK_EQ((int)ledDuty(1.0f), 255);
    CHECK_EQ((int)ledDuty(-3.0f), 0);
    CHECK_EQ((int)ledDuty(7.0f), 255);
    CHECK(ledDuty(0.5f) >= 55 && ledDuty(0.5f) <= 56);                          // 255 * 0.5^2.2
    CHECK(ledDuty(0.75f) >= 135 && ledDuty(0.75f) <= 136);
    int last = 0;
    for (float b = 0.0f; b <= 1.0f; b += 0.001f) { const int d = ledDuty(b); CHECK(d >= last); last = d; }
}

namespace lp {

// edges of a StatusLed over `ms`: when it went dark -> lit and lit -> dark
struct Edges { std::vector<uint32_t> on, off; };
Edges edges(StatusLed& l, uint32_t ms) {
    Edges e;
    bool lit = t::ledDutyNow() > 0;
    for (uint32_t i = 0; i < ms; i++) {
        fake::now++;
        l.loop();
        const bool nowLit = t::ledDutyNow() > 0;
        if (nowLit && !lit) e.on.push_back(fake::now);
        if (!nowLit && lit) e.off.push_back(fake::now);
        lit = nowLit;
    }
    return e;
}

std::string show(StatusLed& l, uint32_t atMs) { fake::now = atMs; l.loop(); return t::ledColour(); }

}

TEST("LED: three 8-bit PWM channels on the R, G and B pins, fast enough not to flicker, dark at start") {
    StatusLed l;
    l.begin();
    CHECK_EQ(fake::ledcPin[0], (int)Pins::LED_R);
    CHECK_EQ(fake::ledcPin[1], (int)Pins::LED_G);
    CHECK_EQ(fake::ledcPin[2], (int)Pins::LED_B);
    for (int ch = 0; ch < 3; ch++) { CHECK_EQ(fake::ledcBits[ch], 8); CHECK(fake::ledcHz[ch] >= 1000); }
    CHECK_EQ(t::ledColour(), "off");
}

TEST("LED: Wi-Fi down is steady amber, Wi-Fi up is steady blue, full brightness, and not rewritten every loop") {
    StatusLed l;
    l.begin();
    CHECK_EQ(lp::show(l, 10), "amber");
    CHECK_EQ(t::ledDutyNow(), 255);
    l.setWifi(true);
    CHECK_EQ(lp::show(l, 11), "blue");
    CHECK_EQ(t::ledDutyNow(), 255);
    const int writes = fake::ledcWrites;
    for (uint32_t ms = 12; ms < 3000; ms++) CHECK_EQ(lp::show(l, ms), "blue");
    CHECK_EQ(fake::ledcWrites, writes);
}

TEST("LED: the setup window is magenta on a 500 ms Blink, lit first") {
    StatusLed l;
    l.begin();
    l.setWifi(true);
    fake::now = 1234;
    l.setSetup(true);
    l.loop();
    CHECK_EQ(t::ledColour(), "magenta");                                       // lit from the very first frame
    const auto e = lp::edges(l, 3000);
    CHECK_EQ(e.off[0] - 1234, 250u);
    CHECK_EQ(e.on[0] - e.off[0], 250u);
    for (size_t i = 1; i < e.on.size(); i++) CHECK_EQ(e.on[i] - e.on[i - 1], 500u);
    CHECK(e.on.size() >= 5);
}

TEST("LED: an error is red on a 300 ms QuickBlink, lit first") {
    StatusLed l;
    l.begin();
    l.setWifi(true);
    fake::now = 777;
    l.flashError();
    l.loop();
    CHECK_EQ(t::ledColour(), "red");
    const auto e = lp::edges(l, 2900);
    CHECK_EQ(e.off[0] - 777, 150u);
    for (size_t i = 1; i < e.on.size(); i++) CHECK_EQ(e.on[i] - e.on[i - 1], 300u);
    CHECK(e.on.size() >= 8);
}

TEST("LED: downloading is blue and breathes — a smooth fade to dark and back every 2 s, never a hard blink") {
    StatusLed l;
    l.begin();
    l.setWifi(true);
    fake::now = 500;
    l.setDownloading(true);
    l.loop();
    std::vector<int> duty;
    std::set<std::string> colours;
    for (uint32_t i = 0; i <= 4000; i++) {
        fake::now = 500 + i;
        l.loop();
        duty.push_back(t::ledDutyNow());
        colours.insert(t::ledColour());
    }
    CHECK(colours == (std::set<std::string>{"blue", "off"}));
    CHECK_EQ(duty[0], 255);                                                    // starts at full...
    CHECK_EQ(duty[1000], 0);                                                   // ...fades to dark at 1 s...
    CHECK_EQ(duty[2000], 255);                                                 // ...is back at full at 2 s...
    CHECK_EQ(duty[3000], 0);                                                   // ...and repeats
    CHECK_EQ(duty[4000], 255);
    CHECK(duty[500] >= 55 && duty[500] <= 56);                                 // halfway down = half brightness, gamma-corrected
    for (int i = 1; i <= 1000; i++) CHECK(duty[i] <= duty[i - 1]);             // falling, never a jump back up
    for (int i = 1001; i <= 2000; i++) CHECK(duty[i] >= duty[i - 1]);          // rising
    std::set<int> distinct(duty.begin(), duty.end());
    CHECK(distinct.size() > 150);                                              // a real fade, not a few steps
    int biggestStep = 0;
    for (size_t i = 1; i < duty.size(); i++) biggestStep = std::max(biggestStep, std::abs(duty[i] - duty[i - 1]));
    CHECK(biggestStep <= 2);                                                   // no visible jumps between 1 ms frames
}

TEST("LED: the most urgent signal wins — error, then download, then setup window, then Wi-Fi state") {
    StatusLed l;
    l.begin();
    l.setWifi(true);
    l.setSetup(true);
    l.setDownloading(true);
    l.flashError();
    CHECK_EQ(lp::show(l, 0), "red");
    l.clearError();
    CHECK_EQ(lp::show(l, 1), "blue");
    CHECK(lp::show(l, 1000) == "off");                                         // the breath is in its dark trough: download, not steady Wi-Fi blue
    l.setDownloading(false);
    CHECK_EQ(lp::show(l, 1001), "magenta");
    l.setSetup(false);
    CHECK_EQ(lp::show(l, 1002), "blue");
    l.setWifi(false);
    CHECK_EQ(lp::show(l, 1003), "amber");
}

TEST("LED: an error lasts exactly 3 s, then the LED shows the underlying state again") {
    StatusLed l;
    l.begin();
    l.setWifi(true);
    fake::now = 1000;
    l.flashError();
    for (uint32_t ms = 1000; ms < 4000; ms++) {
        const std::string c = lp::show(l, ms);
        CHECK(c == "red" || c == "off");
    }
    CHECK_EQ(lp::show(l, 4000), "blue");
}

TEST("LED: an error shown across the millis() wrap-around still ends after 3 s") {
    StatusLed l;
    l.begin();
    l.setWifi(true);
    fake::now = 0xFFFFFC00u;                                                   // 1 s before the wrap
    l.flashError();
    for (uint32_t i = 0; i < 2999; i++) { const std::string c = lp::show(l, fake::now + 1); CHECK(c == "red" || c == "off"); }
    CHECK_EQ(lp::show(l, fake::now + 1), "blue");
}

TEST("LED: a second error restarts the 3 s, and clearError ends it at once") {
    StatusLed l;
    l.begin();
    l.setWifi(true);
    fake::now = 0;
    l.flashError();
    for (uint32_t ms = 0; ms < 2000; ms++) lp::show(l, ms);
    fake::now = 2000;
    l.flashError();                                                            // at 2 s: now runs until 5 s
    for (uint32_t ms = 2000; ms < 5000; ms++) { const std::string c = lp::show(l, ms); CHECK(c == "red" || c == "off"); }
    CHECK_EQ(lp::show(l, 5000), "blue");

    l.flashError();
    lp::show(l, 5001);
    l.clearError();
    CHECK_EQ(lp::show(l, 5002), "blue");
}

TEST("LED: a fatal error never ends, and nothing clears it") {
    StatusLed l;
    l.begin();
    l.setWifi(true);
    l.setFatal();
    l.clearError();
    for (uint32_t s = 0; s < 600; s++) {                                       // ten minutes, one sample a second
        const std::string c = lp::show(l, s * 1000);
        CHECK(c == "red" || c == "off");                                       // blinking red either way; never another colour
    }
}

TEST("LED: when an error expires during the setup window, magenta comes back") {
    StatusLed l;
    l.begin();
    l.setSetup(true);
    fake::now = 0;
    l.flashError();
    CHECK_EQ(lp::show(l, 0), "red");
    CHECK_EQ(lp::show(l, 3000), "magenta");
}

// ---- the same, through the whole app

static void errorThenRecovers(const std::string& recoveredTo) {
    const auto during = t::ledSeen(2700);
    CHECK(during == (std::set<std::string>{"red", "off"}));
    t::run(500);
    CHECK_EQ(t::ledColour(), recoveredTo);
    CHECK(t::ledSeen(1500) == (std::set<std::string>{recoveredTo}));
}

TEST("error LED: an unknown card with no Wi-Fi blinks red for 3 s, then the LED is back to amber") {
    t::boot();
    t::run(300);
    fake::placeCard(t::A);
    t::run(10);
    errorThenRecovers("amber");
}

TEST("error LED: a 404 from S3 blinks red for 3 s, then the LED is back to blue") {
    t::ready();
    fake::placeCard(t::A);
    t::run(10);
    errorThenRecovers("blue");
}

TEST("error LED: a corrupt MP3 blinks red for 3 s, then the LED is back to blue") {
    t::onSd("04A1B2C3", "BAD-NOT-AN-MP3");
    t::ready();
    fake::placeCard(t::A);
    t::run(10);
    errorThenRecovers("blue");
}

TEST("error LED: a download that fails halfway blinks red for 3 s, then the LED is back to blue") {
    t::onS3("04A1B2C3", std::string(2048, 'x'));
    fake::s3.routes[t::url("04A1B2C3")].advertised = 9999;
    t::ready();
    fake::placeCard(t::A);
    t::run(10);
    errorThenRecovers("blue");
}

TEST("error LED: a card that plays cancels a running error at once") {
    t::onSd("04112233");
    t::ready();
    t::tap(t::A, 50);                                                          // unknown, S3 empty: error
    CHECK(t::ledSeen(300).count("red") == 1);
    t::lift(200);
    t::tap(t::B, 20);                                                          // a card that plays, ~1 s into the error
    CHECK_EQ(fake::audio.plays.size(), 1u);
    CHECK(t::ledSeen(600) == (std::set<std::string>{"blue"}));
}

TEST("error LED: no SD card is fatal — still blinking red two minutes later") {
    fake::sd.present = false;
    t::boot();
    for (int i = 0; i < 120; i++) {
        const auto seen = t::ledSeen(1000);
        CHECK(seen.count("red") == 1);
        CHECK_EQ(seen.count("blue") + seen.count("amber") + seen.count("magenta"), 0u);
    }
}

TEST("error LED: an error during the Wi-Fi setup window shows red, then magenta resumes") {
    t::boot(false);
    t::run(300);
    fake::placeCard(t::A);                                                     // unknown card, no network
    t::run(10);
    CHECK(t::ledSeen(2700) == (std::set<std::string>{"red", "off"}));
    t::run(500);
    CHECK(t::ledSeen(600) == (std::set<std::string>{"magenta", "off"}));
}

TEST("LED rhythms in the app: setup blinks every 500 ms, an error every 300 ms") {
    auto period = [](uint32_t ms) {
        std::vector<uint32_t> on;
        bool lit = t::ledDutyNow() > 0;
        t::run(ms, [&] { const bool now = t::ledDutyNow() > 0; if (now && !lit) on.push_back(fake::now); lit = now; });
        std::set<uint32_t> gaps;
        for (size_t i = 1; i < on.size(); i++) gaps.insert(on[i] - on[i - 1]);
        return gaps;
    };
    t::boot(false);
    t::run(5);
    CHECK(period(3000) == (std::set<uint32_t>{500}));

    fake::placeCard(t::A);
    t::run(10);
    CHECK(period(2000) == (std::set<uint32_t>{300}));
}

// ---- green "you're online" flash when Wi-Fi comes up

TEST("LED: when Wi-Fi comes up the LED is steady green for 1.5 s, then steady blue") {
    StatusLed l;
    l.begin();
    CHECK_EQ(lp::show(l, 0), "amber");
    l.setWifi(true);
    fake::now = 100;
    l.flashConnected();
    for (uint32_t ms = 100; ms < 1600; ms++) { CHECK_EQ(lp::show(l, ms), "green"); CHECK_EQ(t::ledDutyNow(), 255); }
    CHECK_EQ(lp::show(l, 1600), "blue");
    CHECK_EQ(t::ledDutyNow(), 255);
}

TEST("LED: losing the link during the green flash drops straight to amber") {
    StatusLed l;
    l.begin();
    l.setWifi(true);
    fake::now = 0;
    l.flashConnected();
    CHECK_EQ(lp::show(l, 0), "green");
    l.setWifi(false);
    CHECK_EQ(lp::show(l, 1), "amber");
    l.setWifi(true);
    CHECK_EQ(lp::show(l, 2), "blue");                                // the old flash is not resurrected
}

TEST("LED: priority — error beats download beats the green flash beats the setup blink beats Wi-Fi state") {
    StatusLed l;
    l.begin();
    l.setWifi(true);
    l.setSetup(true);
    fake::now = 0;
    l.flashConnected();
    CHECK_EQ(lp::show(l, 0), "green");
    l.setDownloading(true);
    l.flashError();
    CHECK_EQ(lp::show(l, 1), "red");
    l.clearError();
    CHECK_EQ(lp::show(l, 2), "blue");                                // downloading (breathing) wins over green
    l.setDownloading(false);
    CHECK_EQ(lp::show(l, 3), "green");
    CHECK_EQ(lp::show(l, 1500), "magenta");                          // flash over: the setup blink shows
}

TEST("connecting: LED amber while waiting, green for 1.5 s once online, then steady blue") {
    t::boot();
    t::run(300);
    CHECK_EQ(t::ledColour(), "amber");
    t::connect();
    CHECK_EQ(t::ledColour(), "green");
    CHECK(t::ledSeen(1300) == (std::set<std::string>{"green"}));
    t::run(200);
    CHECK(t::ledSeen(2000) == (std::set<std::string>{"blue"}));
}

TEST("connecting: every time the link comes back the green flash shows again") {
    t::ready();
    fake::wifi.link = false;
    t::run(200);
    CHECK_EQ(t::ledColour(), "amber");
    t::connect();
    CHECK_EQ(t::ledColour(), "green");
    t::run(Config::LED_CONNECTED_MS);
    CHECK_EQ(t::ledColour(), "blue");
}

TEST("connecting: playing music does not stop the green flash, and the flash does not stop the music") {
    t::onSd("04A1B2C3");
    t::boot();
    t::run(300);
    t::tap(t::A);
    t::connect();
    CHECK_EQ(t::ledColour(), "green");
    const long before = fake::audio.decodeLoops;
    t::run(500);
    CHECK(fake::audio.decodeLoops > before);
    CHECK_EQ(t::ledColour(), "green");
}

// ======================================================================= volume knob: 0 = mute, 1 = max, linear between

namespace v {

// settle the knob at `mv` and return the gain the decoder ended up with
float at(uint32_t mv) {
    fake::adcMv[Pins::POT] = mv;
    t::run(120);
    return fake::audio.gain;
}

}

TEST("volume: knob fully down is exactly mute") {
    t::ready();
    CHECK(v::at(0) == 0.0f);
}

TEST("volume: knob fully up is exactly full volume (1.0)") {
    t::ready();
    CHECK(v::at(3300) == 1.0f);
}

TEST("volume: ADC noise at the bottom still reads as mute, and saturation at the top still reads as full") {
    t::ready();
    for (uint32_t mv : {0u, 20u, 80u, 150u}) CHECK(v::at(mv) == 0.0f);
    for (uint32_t mv : {3150u, 3200u, 3300u, 3600u}) CHECK(v::at(mv) == 1.0f);
}

TEST("volume: the middle of the knob is half volume") {
    t::ready();
    CHECK(fabsf(v::at(1650) - 0.5f) < 1e-4f);
}

TEST("volume: linear between mute and full, rising and falling, within the 0.01 hysteresis") {
    t::ready();
    float last = -1;
    for (uint32_t mv = 150; mv <= 3150; mv += 50) {                  // turning up
        const float g = v::at(mv), ideal = (mv - 150) / 3000.0f;
        CHECK(fabsf(g - ideal) < 0.0101f);
        CHECK(g >= last);
        last = g;
    }
    for (uint32_t mv = 3150; mv >= 150; mv -= 50) {                  // and back down
        const float g = v::at(mv), ideal = (mv - 150) / 3000.0f;
        CHECK(fabsf(g - ideal) < 0.0101f);
        CHECK(g <= last);
        last = g;
    }
}

TEST("volume: the very last bit of travel always lands on the end stops") {
    t::ready();
    v::at(3130);                                                     // 0.9933: less than the 0.01 hysteresis below full
    CHECK(v::at(3150) == 1.0f);
    v::at(170);                                                      // 0.0067: less than the hysteresis above mute
    CHECK(v::at(150) == 0.0f);
}

TEST("volume: a steady knob does not hammer the decoder with gain updates") {
    t::ready();
    v::at(1650);
    const int sets = fake::audio.gainSets;
    for (int i = 0; i < 100; i++) { fake::adcMv[Pins::POT] = 1650 + (i % 2 ? 9 : -9); t::run(50); }
    CHECK_EQ(fake::audio.gainSets, sets);
}

TEST("volume online: the knob position at power-up is applied before any card is dropped") {
    t::knobMv = 3300;
    t::ready();
    t::run(120);
    CHECK(fake::audio.gain == 1.0f);
}

TEST("volume offline: the knob position at power-up is applied before any card is dropped") {
    t::knobMv = 0;
    t::boot();
    t::run(120);
    CHECK(fake::audio.gain == 0.0f);                                 // knob down at power-up: silent, not the driver's default 0.5
}

TEST("volume: a knob turned to mute stays muted when the next track starts") {
    t::onSd("04A1B2C3");
    t::ready();
    CHECK(v::at(0) == 0.0f);
    t::tap(t::A);
    CHECK_EQ(fake::audio.plays.size(), 1u);
    CHECK(fake::audio.gain == 0.0f);
}

TEST("volume: works with no Wi-Fi connection") {
    t::boot();
    CHECK(v::at(3300) == 1.0f);
    CHECK(v::at(0) == 0.0f);
    CHECK(fabsf(v::at(1650) - 0.5f) < 1e-4f);
}

TEST("volume: changing it mid-track takes effect at once without restarting the track") {
    t::playingA();
    v::at(3300);
    CHECK(fake::audio.gain == 1.0f);
    CHECK_EQ(fake::audio.plays.size(), 1u);
    CHECK(fabsf(v::at(825) - 0.225f) < 1e-4f);
    CHECK_EQ(fake::audio.plays.size(), 1u);
}

int main(int argc, char** argv) { return runAll(argc, argv); }
