#pragma once
#include "Arduino.h"

namespace fake {
inline std::map<std::string, std::map<std::string, std::string>> nvs;     // namespace -> key -> value, survives "reboots"
}

class Preferences {
    std::string ns_;
    bool readOnly_ = false;
public:
    bool begin(const char* name, bool readOnly = false) { ns_ = name; readOnly_ = readOnly; return true; }
    void end() {}
    size_t putString(const char* key, const String& v) {
        if (readOnly_) return 0;
        fake::nvs[ns_][key] = v.str();
        return v.length();
    }
    String getString(const char* key, const String& def = String()) {
        auto n = fake::nvs.find(ns_);
        if (n == fake::nvs.end()) return def;
        auto k = n->second.find(key);
        return k == n->second.end() ? def : String(k->second.c_str());
    }
};
