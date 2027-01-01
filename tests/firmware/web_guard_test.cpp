// Host-side regression tests for the HTTP mutation guards extracted from
// web_server.cpp / web_internal.h into web_guards.h.
#include "../../firmware/piano_glint/src/web_guards.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

using namespace pgl_guards;

static void hostRejectsRebinding() {
    const char *mdns = "pianoglint.local";
    const char *address = "192.168.1.42";
    assert(localHostName(mdns, mdns, address));
    assert(localHostName("pianoglint.local:80", mdns, address));
    assert(localHostName(address, mdns, address));
    assert(localHostName("192.168.1.42:80", mdns, address));
    assert(!localHostName("evil.example", mdns, address));
    assert(!localHostName("evil.example:80", mdns, address));
    assert(!localHostName("pianoglint.local.evil.example", mdns, address));
    assert(!localHostName("192.168.1.42.evil.example", mdns, address));
    assert(!localHostName("pianoglint.local:81", mdns, address));
    assert(!localHostName("pianoglint.local:8080", mdns, address));
    assert(!localHostName(nullptr, mdns, address));
    assert(!localHostName(mdns, nullptr, address));
    // The published mDNS name is authoritative even when no local IP is known.
    assert(localHostName(mdns, mdns, nullptr));
    assert(!localHostName("192.168.1.42", mdns, nullptr));
    assert(!localHostName("", mdns, address));
}

static void tokenComparisonIsExactLengthConstantTime() {
    const char expected[33] = "0123456789abcdef0123456789abcdef";
    assert(tokenMatches(expected, expected, sizeof(expected)));
    char oneOff[33];
    std::memcpy(oneOff, expected, sizeof(oneOff));
    oneOff[0] = '9';
    assert(!tokenMatches(oneOff, expected, sizeof(oneOff)));
    oneOff[0] = expected[0];
    oneOff[31] = 'X';
    assert(!tokenMatches(oneOff, expected, sizeof(oneOff)));
    // A shorter prefix with a NUL in the remaining bytes must not pass.
    assert(!tokenMatches("0123456789abcdef", expected, sizeof(expected)));
    assert(!tokenMatches(nullptr, expected, sizeof(expected)));
    assert(!tokenMatches(expected, nullptr, sizeof(expected)));
}

static void originMatchesOnlyLocalHttp() {
    assert(originMatchesHost("http://192.168.1.42", "192.168.1.42"));
    assert(originMatchesHost("http://192.168.1.42", "192.168.1.42:80"));
    assert(!originMatchesHost("http://192.168.1.42:80", "192.168.1.42"));
    assert(originMatchesHost("http://pianoglint.local", "pianoglint.local"));
    assert(originMatchesHost("http://pianoglint.local:80", "pianoglint.local:80"));
    assert(originMatchesHost("http://pianoglint.local", "pianoglint.local:80"));
    assert(!originMatchesHost("http://pianoglint.local:80", "pianoglint.local:8080"));
    assert(!originMatchesHost("https://pianoglint.local", "pianoglint.local"));
    assert(!originMatchesHost("http://evil.example", "pianoglint.local"));
    assert(!originMatchesHost("http://pianoglint.local.evil.example", "pianoglint.local"));
    assert(!originMatchesHost("null", "pianoglint.local"));
    assert(!originMatchesHost(nullptr, "pianoglint.local"));
    assert(!originMatchesHost("http://pianoglint.local", nullptr));
}

static void uploadNameDecoding() {
    char name[97]{};
    assert(decodeUploadName("song.mid", name) && std::strcmp(name, "song.mid") == 0);
    assert(decodeUploadName("%E6%BC%94%E5%A5%8F.mid", name) && std::strcmp(name, "演奏.mid") == 0);
    assert(decodeUploadName("A%20B+C.mid", name) && std::strcmp(name, "A B+C.mid") == 0);
    assert(decodeUploadName("a%2Fb.mid", name) == false);       // encoded slash
    assert(decodeUploadName("..%5Csecret", name) == false);     // encoded backslash
    assert(decodeUploadName("bad/name", name) == false);
    assert(decodeUploadName("bad\\name", name) == false);
    assert(decodeUploadName("bad%", name) == false);
    assert(decodeUploadName("bad%2", name) == false);
    assert(decodeUploadName("bad%ZZ", name) == false);
    assert(decodeUploadName("ctrl%01", name) == false);
    assert(decodeUploadName("del%7F", name) == false);
    assert(decodeUploadName("", name) == false);
    assert(decodeUploadName(nullptr, name) == false);

    std::string full(96, 'a');
    assert(decodeUploadName(full.c_str(), name) && std::strlen(name) == 96);
    std::string tooLong(97, 'a');
    assert(!decodeUploadName(tooLong.c_str(), name));
}

static void contentTypeParsing() {
    assert(jsonContentType("application/json"));
    assert(jsonContentType("application/json; charset=utf-8"));
    assert(jsonContentType("Application/JSON ; charset=utf-8"));
    assert(!jsonContentType("text/plain"));
    assert(!jsonContentType("application/json-patch+json"));
    assert(!jsonContentType(""));
    assert(!jsonContentType(nullptr));
}

int main() {
    hostRejectsRebinding();
    tokenComparisonIsExactLengthConstantTime();
    originMatchesOnlyLocalHttp();
    uploadNameDecoding();
    contentTypeParsing();
    std::puts("web_guard_test: OK");
    return 0;
}
