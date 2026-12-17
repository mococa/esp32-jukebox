// SetupButton is copy-pasted into both firmwares; this suite runs against whichever main.cpp was included first,
// so the two copies cannot drift apart unnoticed. Include after main.cpp and the harness; define FW first.
//
// Gestures: 1 press = PRESS, 2 quick presses = DOUBLE_PRESS, hold 5 s = HOLD.
#pragma once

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

TEST(FW " button: one press is a PRESS, reported only once the double-press window has passed") {
    btn::Rig r;
    r.down(60); r.up(340);
    CHECK_EQ(r.got.size(), 0u);                       // 350 ms after the release it is still undecided
    r.run(200);
    CHECK_EQ(r.got.size(), 1u);
    CHECK_EQ(r.count(btn::G::PRESS), 1);
    CHECK(r.when(btn::G::PRESS) >= 60 + 350);
}

TEST(FW " button: two quick presses are one DOUBLE_PRESS and no PRESS") {
    btn::Rig r;
    r.down(60); r.up(100); r.down(60); r.up(700);
    CHECK_EQ(r.got.size(), 1u);
    CHECK_EQ(r.count(btn::G::DOUBLE_PRESS), 1);
}

TEST(FW " button: a second press 500 ms later is a second PRESS, not a double") {
    btn::Rig r;
    r.down(60); r.up(500); r.down(60); r.up(700);
    CHECK_EQ(r.count(btn::G::PRESS), 2);
    CHECK_EQ(r.count(btn::G::DOUBLE_PRESS), 0);
}

TEST(FW " button: a 10 ms glitch is ignored") {
    btn::Rig r;
    r.down(10); r.up(1000);
    CHECK_EQ(r.got.size(), 0u);
}

TEST(FW " button: contact bounce on press and release still counts as one press") {
    btn::Rig r;
    for (int i = 0; i < 5; i++) { r.down(3); r.up(3); }      // chatter while the contacts settle
    r.down(80);
    for (int i = 0; i < 5; i++) { r.up(3); r.down(3); }      // ... and while they let go
    r.up(800);
    CHECK_EQ(r.got.size(), 1u);
    CHECK_EQ(r.count(btn::G::PRESS), 1);
}

TEST(FW " button: holding 5 s is one HOLD, and letting go afterwards adds nothing") {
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

TEST(FW " button: a hold that follows a tap cancels the pending double-press") {
    btn::Rig r;
    r.down(60); r.up(100);
    r.down(5200); r.up(1000);
    CHECK_EQ(r.got.size(), 1u);
    CHECK_EQ(r.count(btn::G::HOLD), 1);
}

TEST(FW " button: gestures survive the millis() wrap-around") {
    fake::now = 0xFFFFFF00u;
    btn::Rig r;
    r.run(100);
    r.down(60); r.up(100); r.down(60); r.up(700);
    CHECK_EQ(r.count(btn::G::DOUBLE_PRESS), 1);
    CHECK_EQ(r.got.size(), 1u);
}
