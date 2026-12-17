#pragma once
#include "Arduino.h"

#define FSPI 1
#define HSPI 2
#define VSPI 3

namespace fake {
struct SpiBegin {
    int bus, sck, miso, mosi, ss;
    std::array<int, 64> pinOut;     // every pin's driven level at the moment the bus came up
};
inline std::vector<SpiBegin> spiBegins;
}

class SPIClass {
public:
    int bus;
    explicit SPIClass(uint8_t b = VSPI) : bus(b) {}
    void begin(int8_t sck = -1, int8_t miso = -1, int8_t mosi = -1, int8_t ss = -1) {
        fake::SpiBegin b{bus, sck, miso, mosi, ss, {}};
        for (size_t i = 0; i < b.pinOut.size(); i++) b.pinOut[i] = fake::pin[i].out;
        fake::spiBegins.push_back(b);
        fake::events.push_back("spi.begin " + std::to_string(bus));
    }
};

inline SPIClass SPI{VSPI};
