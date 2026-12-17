// HTTPClient talking to a fake S3. `fake::s3.routes[url]` says what that URL answers; unknown URLs are 404.
#pragma once
#include "WiFiClientSecure.h"

#define HTTP_CODE_OK 200

namespace fake {
struct S3Object {
    int code = 200;
    std::string body;
    long advertised = -2;       // Content-Length: -2 = body.size(), -1 = chunked (unknown), else this number
    bool stalls = false;        // connection stays open but stops delivering data after the body
};
struct S3 {
    std::map<std::string, S3Object> routes;
    std::vector<std::string> requests;                       // every GET, in order
    std::function<void()> onGet;                             // runs at the moment a GET is issued
    uint32_t msPerRead = 0;                                  // network time each chunk read takes (a slow link)
};
inline S3 s3;
}

class HTTPClient {
    WiFiClient stream_;
    int size_ = -1;
    std::string url_;
public:
    bool begin(WiFiClient&, const String& url) { url_ = url.str(); return true; }
    void setTimeout(uint16_t) {}
    int GET() {
        fake::events.push_back("http.get " + url_);
        fake::s3.requests.push_back(url_);
        if (fake::s3.onGet) fake::s3.onGet();
        if (!fake::wifi.link) return -1;
        auto it = fake::s3.routes.find(url_);
        if (it == fake::s3.routes.end()) return 404;
        const fake::S3Object& o = it->second;
        stream_ = WiFiClient();
        stream_.data = o.code == 200 ? o.body : "";
        stream_.stalled = o.stalls;
        stream_.readMs = fake::s3.msPerRead;
        stream_.open = true;
        size_ = o.advertised == -2 ? (int)o.body.size() : (int)o.advertised;
        return o.code;
    }
    int getSize() { return size_; }
    WiFiClient* getStreamPtr() { return &stream_; }
    bool connected() { return stream_.open && (stream_.pos < stream_.data.size() || stream_.stalled); }
    void end() { stream_.open = false; }
};
