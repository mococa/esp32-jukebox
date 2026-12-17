#pragma once
#include "WiFi.h"

namespace fake {
struct Dns {
    bool running = false;
    int port = 0;
    std::string domain;
    std::string answer;       // the address every lookup resolves to
};
inline Dns dns;
}

class DNSServer {
public:
    bool start(uint16_t port, const String& domain, const IPAddress& ip) {
        fake::dns = {true, port, domain.str(), ip.toString().str()};
        return true;
    }
    void stop() { fake::dns.running = false; }
    void processNextRequest() {}
};
