#pragma once
#include "AudioFileSourceSD.h"

class AudioOutputI2S : public AudioOutput {
public:
    enum : int { EXTERNAL_I2S = 0, INTERNAL_DAC = 1, INTERNAL_PDM = 2 };

    AudioOutputI2S(int = 0, int mode = EXTERNAL_I2S, int = 8, int = 0) { fake::audio.outputMode = mode; }
    bool SetGain(float g) override { fake::audio.gain = g; fake::audio.gainSets++; return true; }
    bool SetChannels(int c) override { fake::audio.channels = c; return true; }
};
