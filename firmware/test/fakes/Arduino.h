// Host stand-in for the Arduino-ESP32 core: just enough of it for firmware/dac/src/main.cpp to compile and run
// unmodified on a PC. Everything the tests need to steer or observe lives in `namespace fake`.
//
//   fake::now            the clock. millis() reads it, delay() advances it, tests advance it by calling loop().
//   fake::pin[n]         GPIO: what the firmware drove (.out/.mode) and what the world drives in (.forced).
//   fake::adcMv[n]       what an analog pin reads, in millivolts.
//   Serial               console: .out (firmware → world), .in (world → firmware).
//   fake::events         ordered log of side effects whose relative order matters (SPI init, HTTP GET, audio stop…).
#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <initializer_list>
#include <map>
#include <set>
#include <string>
#include <vector>

using byte = uint8_t;

#define HIGH 1
#define LOW 0
#define INPUT 1
#define OUTPUT 3
#define INPUT_PULLUP 5
#define DEC 10
#define HEX 16
#define SERIAL_8N1 0x800001c
#define constrain(x, a, b) ((x) < (a) ? (a) : ((x) > (b) ? (b) : (x)))

enum adc_attenuation_t { ADC_0db, ADC_2_5db, ADC_6db, ADC_11db };

namespace fake {

inline uint32_t now = 0;

struct PinState {
    int mode = -1;      // INPUT / OUTPUT / INPUT_PULLUP once the firmware has called pinMode
    int out = -1;       // last digitalWrite
    int forced = -1;    // level the outside world imposes on an input (e.g. button to GND); -1 = floating/pulled up
};
inline std::array<PinState, 64> pin{};
inline std::array<uint32_t, 64> adcMv{};
inline std::map<int, int> adcAttenuation;
inline std::vector<std::string> events;

inline void press(int p)   { pin[p].forced = LOW; }       // button to GND
inline void release(int p) { pin[p].forced = -1; }

}

inline uint32_t millis() { return fake::now; }
inline void delay(uint32_t ms) { fake::now += ms; }

inline void pinMode(uint8_t p, uint8_t mode) { fake::pin[p].mode = mode; }
inline void digitalWrite(uint8_t p, uint8_t v) { fake::pin[p].out = v ? HIGH : LOW; }
inline int digitalRead(uint8_t p) {
    const auto& s = fake::pin[p];
    if (s.forced >= 0) return s.forced;
    if (s.mode == INPUT_PULLUP) return HIGH;
    if (s.mode == OUTPUT) return s.out > 0 ? HIGH : LOW;
    return LOW;
}

inline void analogReadResolution(int) {}
inline void analogSetPinAttenuation(uint8_t p, adc_attenuation_t a) { fake::adcAttenuation[p] = a; }
inline uint32_t analogReadMilliVolts(uint8_t p) { return fake::adcMv[p]; }

// LEDC PWM (Arduino-ESP32 core 2.x API): channels attach to pins; tests read the duty a pin is driven with.
namespace fake {
inline std::array<int, 16> ledcPin = [] { std::array<int, 16> a; a.fill(-1); return a; }();
inline std::array<uint32_t, 16> ledcDuty{};
inline std::array<uint32_t, 16> ledcHz{};
inline std::array<int, 16> ledcBits = [] { std::array<int, 16> a; a.fill(0); return a; }();
inline int ledcWrites = 0;                       // ledcWrite() calls: a steady LED must not be rewritten every loop
inline int pwmDuty(int pin) {                    // duty a pin is driven with, -1 if no channel is attached to it
    for (size_t ch = 0; ch < ledcPin.size(); ch++) if (ledcPin[ch] == pin) return (int)ledcDuty[ch];
    return -1;
}
}
inline double ledcSetup(uint8_t ch, double freq, uint8_t bits) { fake::ledcHz[ch] = (uint32_t)freq; fake::ledcBits[ch] = bits; return freq; }
inline void ledcAttachPin(uint8_t pin, uint8_t ch) { fake::ledcPin[ch] = pin; fake::pin[pin].mode = OUTPUT; }
inline void ledcWrite(uint8_t ch, uint32_t duty) { fake::ledcDuty[ch] = duty; fake::ledcWrites++; }

// ---------------------------------------------------------------- String
class String {
    std::string s_;

    static std::string num(unsigned long v, int base) {
        char b[40];
        snprintf(b, sizeof b, base == 16 ? "%lx" : "%lu", v);
        return b;
    }

public:
    static constexpr unsigned npos = 0xFFFFFFFF;

    String() = default;
    String(const char* c) : s_(c ? c : "") {}
    String(unsigned char v, unsigned char base = 10) : s_(num(v, base)) {}
    String(int v, unsigned char base = 10) : s_(num((unsigned long)v, base)) {}
    String(unsigned v, unsigned char base = 10) : s_(num(v, base)) {}
    String(unsigned long v, unsigned char base = 10) : s_(num(v, base)) {}

    const char* c_str() const { return s_.c_str(); }
    const std::string& str() const { return s_; }
    unsigned length() const { return (unsigned)s_.size(); }
    bool isEmpty() const { return s_.empty(); }

    String& operator+=(const String& o) { s_ += o.s_; return *this; }
    friend String operator+(const String& a, const String& b) { String r(a); r.s_ += b.s_; return r; }
    friend bool operator==(const String& a, const String& b) { return a.s_ == b.s_; }
    friend bool operator!=(const String& a, const String& b) { return a.s_ != b.s_; }

    void trim() {
        size_t a = 0, b = s_.size();
        while (a < b && isspace((unsigned char)s_[a])) a++;
        while (b > a && isspace((unsigned char)s_[b - 1])) b--;
        s_ = s_.substr(a, b - a);
    }
    void toUpperCase() { for (auto& c : s_) c = (char)toupper((unsigned char)c); }
    long toInt() const { return strtol(s_.c_str(), nullptr, 10); }
    bool startsWith(const String& p) const { return s_.compare(0, p.s_.size(), p.s_) == 0; }
    String substring(unsigned from, unsigned to = npos) const {
        String r;
        if (from >= s_.size()) return r;
        r.s_ = s_.substr(from, to == npos ? std::string::npos : (to > from ? to - from : 0));
        return r;
    }
    void toCharArray(char* buf, unsigned size, unsigned index = 0) const {
        if (!size) return;
        if (index >= s_.size()) { buf[0] = 0; return; }
        const unsigned n = std::min<unsigned>(size - 1, (unsigned)s_.size() - index);
        memcpy(buf, s_.c_str() + index, n);
        buf[n] = 0;
    }
};

// ---------------------------------------------------------------- console
class HardwareSerial {
public:
    std::string out;                  // everything the firmware printed
    std::deque<uint8_t> in;           // bytes waiting to be read by the firmware

    void begin(unsigned long) {}
    int available() { return (int)in.size(); }
    int read() {
        if (in.empty()) return -1;
        const int b = in.front();
        in.pop_front();
        return b;
    }
    size_t printf(const char* fmt, ...) {
        char buf[512];
        va_list ap;
        va_start(ap, fmt);
        const int n = vsnprintf(buf, sizeof buf, fmt, ap);
        va_end(ap);
        const size_t len = n < 0 ? 0 : std::min<size_t>((size_t)n, sizeof buf - 1);
        out.append(buf, len);
        return len;
    }
    size_t println(const char* s) { out += s; out += "\n"; return strlen(s) + 1; }
    size_t println(const String& s) { return println(s.c_str()); }
    size_t println() { out += "\n"; return 1; }
    String readStringUntil(char term) {
        std::string r;
        for (int c = read(); c >= 0 && c != term; c = read()) r += (char)c;
        return String(r.c_str());
    }
};

inline HardwareSerial Serial;
