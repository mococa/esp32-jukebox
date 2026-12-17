// ESP8266Audio stand-ins (source, decoder, DAC output). The "decoder" plays a file for `fake::audio.trackLoops`
// calls to loop(); content starting with "BAD" is a corrupt MP3 that the decoder refuses.
#pragma once
#include "SD.h"

namespace fake {
struct Audio {
    std::vector<std::string> plays;      // path of every track the decoder started, in order
    long trackLoops = 1000000;           // how many loop() calls a track lasts
    long decodeLoops = 0;                // total loop() calls that actually decoded something
    float gain = -1;
    int gainSets = 0;                    // SetGain() calls: a steady knob must not hammer the driver
    int channels = -1;
    int outputMode = -1;
};
inline Audio audio;
}

class AudioFileSource {
public:
    std::string path;
    virtual ~AudioFileSource() = default;
    virtual bool isOpen() { return open_; }
protected:
    bool open_ = false;
};

class AudioFileSourceSD : public AudioFileSource {
public:
    explicit AudioFileSourceSD(const char* p) { path = p; open_ = fake::sd.files.count(p) > 0; }
};

class AudioOutput {
public:
    virtual ~AudioOutput() = default;
    virtual bool SetGain(float) { return true; }
    virtual bool SetChannels(int) { return true; }
};
