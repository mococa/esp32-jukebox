// Host tests for firmware/dac (ESP32 decodes MP3 from its own microSD, fetches missing tracks from S3). The real
// main.cpp is compiled unchanged against firmware/test/fakes; card, button, pot, LED, SD card, Wi-Fi, S3 and the
// MP3 decoder are simulated here.
#include "harness.h"
#include "../dac/src/main.cpp"

// ======================================================================= SetupButton gestures (unit level)
// 1 press = PRESS, 2 quick presses = DOUBLE_PRESS, hold 5 s = HOLD.

namespace btn {

using G = SetupButton::Gesture;

struct Rig {
    SetupButton b{Pins::SETUP_BUTTON};
    std::vector<std::pair<uint32_t, G>> got;      // (ms since the rig started, gesture)
    uint32_t t0;

    Rig() { fake::release(Pins::SETUP_BUTTON); b.begin(); t0 = fake::now; }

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

TEST("button: holding 5 s is one HOLD, and letting go afterwards adds nothing") {
    btn::Rig r;
    r.down(4900);
    CHECK_EQ(r.got.size(), 0u);
    r.run(200);
    CHECK_EQ(r.count(btn::G::HOLD), 1);
    CHECK(r.when(btn::G::HOLD) >= 5000);
    r.up(1000);
    CHECK_EQ(r.got.size(), 1u);
    r.down(6000);                                       // still held: HOLD must not repeat
    CHECK_EQ(r.count(btn::G::HOLD), 2);                 // a fresh hold is a fresh HOLD
}

TEST("button: a hold that follows a tap cancels the pending double-press") {
    btn::Rig r;
    r.down(60); r.up(100);
    r.down(5200); r.up(1000);
    CHECK_EQ(r.got.size(), 1u);
    CHECK_EQ(r.count(btn::G::HOLD), 1);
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

void boot(bool wifiSaved = true) {
    fake::sd.dirs.insert("/music");
    fake::sd.dirs.insert("/config");
    if (wifiSaved) fake::sd.files["/config/wifi.txt"] = "home\r\nsecret\r\n";      // println() ends lines with CRLF
    fake::adcMv[Pins::POT] = 1650;
    setup();
}

void online() { fake::wifi.link = true; run(100); }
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

TEST("wifi: a dropped link is retried every 30 s") {
    t::boot();
    t::run(29000);
    CHECK_EQ(fake::wifi.begins.size(), 1u);
    t::run(2000);
    CHECK_EQ(fake::wifi.begins.size(), 2u);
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
    CHECK_EQ(t::ledColour(), "blue");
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
    t::onS3("04A1B2C3");
    t::ready();
    t::tap(t::A);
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

// ======================================================================= volume knob

TEST("volume: the pot maps 0..3300 mV onto 0..0.85 gain and ignores jitter below 0.01") {
    t::ready();
    t::run(200);
    CHECK(fabsf(fake::audio.gain - 0.425f) < 0.002f);           // knob at half

    fake::adcMv[Pins::POT] = 3300;  t::run(200);
    CHECK(fabsf(fake::audio.gain - 0.85f) < 1e-4f);
    fake::adcMv[Pins::POT] = 0;     t::run(200);
    CHECK(fabsf(fake::audio.gain - 0.0f) < 1e-4f);
    fake::adcMv[Pins::POT] = 3300;  t::run(200);
    fake::adcMv[Pins::POT] = 3290;  t::run(200);                // 0.0026 away: not worth a driver call
    CHECK(fabsf(fake::audio.gain - 0.85f) < 1e-4f);
}

TEST("volume: a reading above full scale clamps to the 0.85 ceiling") {
    t::ready();
    fake::adcMv[Pins::POT] = 3600;
    t::run(200);
    CHECK(fabsf(fake::audio.gain - Config::MAX_VOLUME) < 1e-4f);
}

int main(int argc, char** argv) { return runAll(argc, argv); }
