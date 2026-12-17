// WebServer stand-in. Tests queue requests with fake::request(); they are served by handleClient(), exactly like the
// real one, so a request only gets answered while the portal is open *and* the firmware's loop() is running.
#pragma once
#include "Arduino.h"

enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_POST };

namespace fake {
struct Request { int method; std::string path; std::map<std::string, std::string> args; };
struct Response { int code; std::string type, body; };
struct Http {
    bool running = false;
    std::deque<Request> pending;
    std::vector<Response> responses;
};
inline Http http;

inline void request(int method, const std::string& path, std::map<std::string, std::string> args = {}) {
    http.pending.push_back({method, path, std::move(args)});
}
}

class WebServer {
public:
    using THandlerFunction = std::function<void()>;

private:
    struct Route { std::string path; int method; THandlerFunction fn; };
    std::vector<Route> routes_;
    THandlerFunction notFound_;
    const fake::Request* current_ = nullptr;

public:
    explicit WebServer(int = 80) {}

    void on(const String& path, HTTPMethod m, THandlerFunction fn) { routes_.push_back({path.str(), m, std::move(fn)}); }
    void onNotFound(THandlerFunction fn) { notFound_ = std::move(fn); }
    void begin() { fake::http.running = true; }
    void stop() { fake::http.running = false; }

    void handleClient() {
        if (!fake::http.running) return;
        while (!fake::http.pending.empty()) {
            const fake::Request req = fake::http.pending.front();
            fake::http.pending.pop_front();
            current_ = &req;
            THandlerFunction* fn = nullptr;
            for (auto& r : routes_) if (r.path == req.path && r.method == req.method) { fn = &r.fn; break; }
            if (fn) (*fn)(); else if (notFound_) notFound_();
            current_ = nullptr;
        }
    }

    String arg(const String& name) const {
        if (!current_) return String();
        auto it = current_->args.find(name.str());
        return it == current_->args.end() ? String() : String(it->second.c_str());
    }

    void send(int code, const char* type, const String& body) {
        fake::http.responses.push_back({code, type, body.str()});
    }
};
