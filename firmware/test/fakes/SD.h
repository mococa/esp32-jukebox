// In-memory FAT-ish SD card. Mirrors the parts of the ESP32 FS API that bite:
//   - FILE_WRITE truncates, and fails if the parent directory does not exist
//   - rename() fails when the destination exists (FATFS does not overwrite)
//   - println() ends lines with "\r\n"
#pragma once
#include "SPI.h"

#define FILE_READ "r"
#define FILE_WRITE "w"
#define FILE_APPEND "a"

enum sdcard_type_t { CARD_NONE, CARD_MMC, CARD_SD, CARD_SDHC, CARD_UNKNOWN };

namespace fake {
struct Sd {
    bool present = true;                    // a card is in the slot and answers
    bool mounted = false;
    bool readOnly = false;                  // write-protected: every open-for-write fails
    bool failRename = false;                // rename() refuses (e.g. filesystem error)
    std::function<void(const std::string&)> onRemove;   // runs for every remove(): lets a test watch a wipe as it happens
    size_t freeBytes = (size_t)-1;          // card fills up: writes beyond this return 0
    std::map<std::string, std::string> files;
    std::set<std::string> dirs{"/"};
    int beginCs = -1;
    int beginBus = -1;
    uint32_t beginHz = 0;
};
inline Sd sd;

inline std::string parentOf(const std::string& path) {
    const size_t i = path.find_last_of('/');
    return i == 0 || i == std::string::npos ? "/" : path.substr(0, i);
}
}

class File {
    std::string path_, mode_;
    bool ok_ = false;
    bool dir_ = false;
    size_t rpos_ = 0;
    std::vector<std::string> entries_;      // directory listing, taken when it is opened
    size_t nextEntry_ = 0;
public:
    File() = default;
    File(const std::string& path, const std::string& mode) : path_(path), mode_(mode) {
        auto& sd = fake::sd;
        if (mode == FILE_READ) {
            if (sd.dirs.count(path)) {
                dir_ = ok_ = true;
                for (const auto& f : sd.files) if (fake::parentOf(f.first) == path) entries_.push_back(f.first);
                for (const auto& d : sd.dirs) if (d != path && fake::parentOf(d) == path) entries_.push_back(d);
            } else {
                ok_ = sd.files.count(path) > 0;
            }
        } else if (!sd.readOnly && sd.dirs.count(fake::parentOf(path))) {
            if (mode == FILE_WRITE) sd.files[path].clear();
            else sd.files[path];
            ok_ = true;
        }
    }
    explicit operator bool() const { return ok_; }

    bool isDirectory() const { return dir_; }
    String name() const {                    // the bare name, like Arduino-ESP32 core 2.x
        const size_t i = path_.find_last_of('/');
        return String((i == std::string::npos ? path_ : path_.substr(i + 1)).c_str());
    }
    File openNextFile() {
        if (!dir_ || nextEntry_ >= entries_.size()) return File();
        return File(entries_[nextEntry_++], FILE_READ);
    }

    size_t write(const uint8_t* buf, size_t n) {
        if (!ok_ || mode_ == FILE_READ) return 0;
        if (n > fake::sd.freeBytes) return 0;
        fake::sd.freeBytes -= n;
        fake::sd.files[path_].append((const char*)buf, n);
        return n;
    }
    size_t println(const String& s) {
        const std::string line = s.str() + "\r\n";
        return write((const uint8_t*)line.data(), line.size());
    }
    String readStringUntil(char term) {
        if (!ok_) return String();
        const std::string& d = fake::sd.files[path_];
        std::string r;
        while (rpos_ < d.size() && d[rpos_] != term) r += d[rpos_++];
        if (rpos_ < d.size()) rpos_++;
        return String(r.c_str());
    }
    void close() { ok_ = false; }
};

class SDFS {
public:
    bool begin(uint8_t cs, SPIClass& spi, uint32_t hz = 4000000) {
        fake::sd.beginCs = cs;
        fake::sd.beginBus = spi.bus;
        fake::sd.beginHz = hz;
        fake::sd.mounted = fake::sd.present;
        fake::events.push_back("sd.begin");
        return fake::sd.mounted;
    }
    sdcard_type_t cardType() { return fake::sd.mounted ? CARD_SDHC : CARD_NONE; }
    bool mkdir(const char* path) {
        if (fake::sd.readOnly || !fake::sd.dirs.count(fake::parentOf(path))) return false;
        fake::sd.dirs.insert(path);
        return true;
    }
    bool exists(const char* path) { return fake::sd.files.count(path) || fake::sd.dirs.count(path); }
    File open(const char* path, const char* mode = FILE_READ) { return File(path, mode); }
    bool remove(const char* path) { if (fake::sd.onRemove) fake::sd.onRemove(path); return fake::sd.files.erase(path) > 0; }
    bool rename(const char* from, const char* to) {
        auto& f = fake::sd.files;
        if (fake::sd.failRename) return false;
        if (!f.count(from) || f.count(to)) return false;
        f[to] = f[from];
        f.erase(from);
        return true;
    }
};

inline SDFS SD;
