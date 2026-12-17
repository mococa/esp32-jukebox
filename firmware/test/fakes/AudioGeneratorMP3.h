#pragma once
#include "AudioFileSourceSD.h"

class AudioGeneratorMP3 {
    bool running_ = false;
    long left_ = 0;
public:
    virtual ~AudioGeneratorMP3() = default;

    bool begin(AudioFileSource* src, AudioOutput*) {
        if (!src || !src->isOpen()) return false;
        if (fake::sd.files[src->path].rfind("BAD", 0) == 0) return false;        // not an MP3
        running_ = true;
        left_ = fake::audio.trackLoops;
        fake::audio.plays.push_back(src->path);
        fake::events.push_back("audio.begin " + src->path);
        return true;
    }
    bool loop() {
        if (!running_) return false;
        if (left_-- <= 0) { running_ = false; return false; }
        fake::audio.decodeLoops++;
        return true;
    }
    bool stop() {
        if (running_) fake::events.push_back("audio.stop");
        running_ = false;
        return true;
    }
    bool isRunning() { return running_; }
};
