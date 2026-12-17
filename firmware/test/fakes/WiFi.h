// Wi-Fi stand-in. WiFi.begin() only records; the link comes up when a test sets `fake::wifi.link = true`.
#pragma once
#include "Arduino.h"

enum wifi_mode_t { WIFI_OFF, WIFI_STA, WIFI_AP, WIFI_AP_STA };
enum wl_status_t { WL_IDLE_STATUS = 0, WL_NO_SSID_AVAIL = 1, WL_CONNECTED = 3, WL_CONNECT_FAILED = 4, WL_DISCONNECTED = 6 };

class IPAddress {
    uint8_t o_[4];
public:
    IPAddress(uint8_t a = 0, uint8_t b = 0, uint8_t c = 0, uint8_t d = 0) : o_{a, b, c, d} {}
    String toString() const {
        char b[20];
        snprintf(b, sizeof b, "%u.%u.%u.%u", o_[0], o_[1], o_[2], o_[3]);
        return String(b);
    }
};

namespace fake {
struct Wifi {
    wifi_mode_t mode = WIFI_OFF;
    bool link = false;                                           // is the station associated and online?
    bool apUp = false;
    std::string apName;
    std::string apPassword = "<none>";
    std::vector<std::pair<std::string, std::string>> begins;     // WiFi.begin(ssid, pass) calls
    int disconnects = 0;
    int erased = 0;                 // disconnect(..., eraseap = true): the driver's own saved copy wiped
    uint32_t linkAt = 0;            // when non-zero: the link comes up by itself once the clock reaches this
    std::function<void()> onStatus; // runs on every WiFi.status() call
};
inline Wifi wifi;
inline std::function<void()> onNetRead;      // runs on every read from a network stream
}

class WiFiClient {
public:
    std::string data;
    size_t pos = 0;
    bool open = false;
    uint32_t readMs = 0;            // network time each readBytes() costs
    bool stalled = false;

    virtual ~WiFiClient() = default;
    int available() { return (int)(data.size() - pos); }
    size_t readBytes(uint8_t* buf, size_t n) {
        fake::now += readMs;
        if (fake::onNetRead) fake::onNetRead();
        n = std::min(n, data.size() - pos);
        memcpy(buf, data.data() + pos, n);
        pos += n;
        return n;
    }
    virtual void stop() { open = false; }
};

class WiFiClass {
public:
    bool mode(wifi_mode_t m) { fake::wifi.mode = m; return true; }
    bool softAP(const char* name, const char* password = nullptr) {
        fake::wifi.apUp = true;
        fake::wifi.apName = name;
        if (password) fake::wifi.apPassword = password;
        return true;
    }
    IPAddress softAPIP() { return IPAddress(192, 168, 4, 1); }
    bool softAPdisconnect(bool = false) { fake::wifi.apUp = false; return true; }
    wl_status_t begin(const char* ssid, const char* pass = nullptr) {
        fake::wifi.begins.push_back({ssid, pass ? pass : ""});
        fake::events.push_back(std::string("wifi.begin ") + ssid);
        return WL_DISCONNECTED;
    }
    bool disconnect(bool = false, bool eraseap = false) { fake::wifi.disconnects++; if (eraseap) fake::wifi.erased++; fake::wifi.link = false; return true; }
    wl_status_t status() {
        if (fake::wifi.onStatus) {
            fake::wifi.onStatus();                   // lets a test watch what the firmware does while it waits on the link
        }
        if (fake::wifi.linkAt && fake::now >= fake::wifi.linkAt) {
            fake::wifi.link = true;                  // the router "comes back" at this moment
        }
        return fake::wifi.link ? WL_CONNECTED : WL_DISCONNECTED;
    }
    IPAddress localIP() { return IPAddress(192, 168, 1, 50); }
};

inline WiFiClass WiFi;
