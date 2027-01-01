// Host tests for the online-update manifest parser and canonical signing
// payload (pure C++ + cJSON, no Arduino/ESP-IDF dependency).
#include "../../firmware/piano_glint/src/online_manifest.h"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>

constexpr size_t capacity = 3 * 1024 * 1024;
constexpr size_t prefixSize = 64;

static const char *validManifest() {
    return "{\"schema\":1,\"version\":\"2027.01.01.004\","
           "\"app\":{\"file\":\"piano_glint-20270101.004.bin\",\"size\":2181488,"
           "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"}}";
}

static void acceptsCurrentManifest() {
    OnlineManifest info;
    assert(pgl_manifest::parse(validManifest(), info, capacity, prefixSize) == nullptr);
    assert(std::strcmp(info.version, "2027.01.01.004") == 0);
    assert(std::strcmp(info.file, "piano_glint-20270101.004.bin") == 0);
    assert(info.size == 2181488);
    assert(!info.signature[0]);
}

static void acceptsOptionalSignature() {
    char text[600];
    const std::string sig = std::string(86, 'A') + "==";
    std::snprintf(text, sizeof(text),
                  "{\"schema\":1,\"version\":\"2027.01.01.004\",\"signature\":\"%s\","
                  "\"app\":{\"file\":\"piano_glint-20270101.004.bin\",\"size\":2181488,"
                  "\"sha256\":\"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\"}}",
                  sig.c_str());
    OnlineManifest info;
    assert(pgl_manifest::parse(text, info, capacity, prefixSize) == nullptr);
    assert(std::strlen(info.signature) == 88);
}

static void rejectsMalformedManifests() {
    OnlineManifest info;
    assert(pgl_manifest::parse("not json", info, capacity, prefixSize));
    assert(pgl_manifest::parse("{}", info, capacity, prefixSize));
    assert(pgl_manifest::parse("{\"schema\":2}", info, capacity, prefixSize));
    assert(pgl_manifest::parse("{\"schema\":1,\"version\":\"bad/version\"}", info, capacity, prefixSize));
    assert(pgl_manifest::parse("{\"schema\":1,\"version\":\"\"}", info, capacity, prefixSize));

    auto replace = [](const char *from, const char *to) {
        std::string text = validManifest();
        const size_t at = text.find(from);
        assert(at != std::string::npos);
        text.replace(at, std::strlen(from), to);
        return text;
    };
    assert(pgl_manifest::parse(replace("004.bin", "/x.bin").c_str(), info, capacity, prefixSize));
    assert(pgl_manifest::parse(replace("piano_glint-20270101.004.bin", "../evil.bin").c_str(),
                               info, capacity, prefixSize));
    assert(pgl_manifest::parse(replace("2181488", "63").c_str(), info, capacity, prefixSize));
    assert(pgl_manifest::parse(replace("2181488", "999999999").c_str(), info, capacity, prefixSize));
    assert(pgl_manifest::parse(replace("0123456789abcdef", "zzzzzzzzzzzzzzzz").c_str(),
                               info, capacity, prefixSize));
    assert(pgl_manifest::parse(replace("{\"schema\":1,", "{\"schema\":1,\"signature\":\"short\",").c_str(),
                               info, capacity, prefixSize));
}

static void canonicalSigningPayload() {
    OnlineManifest info;
    assert(pgl_manifest::parse(validManifest(), info, capacity, prefixSize) == nullptr);
    char payload[256]{};
    const size_t length = pgl_manifest::signingPayload(info, payload, sizeof(payload));
    const char *expected = "2027.01.01.004\npiano_glint-20270101.004.bin\n2181488\n"
                           "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    assert(length == std::strlen(expected));
    assert(std::strcmp(payload, expected) == 0);
}

int main() {
    acceptsCurrentManifest();
    acceptsOptionalSignature();
    rejectsMalformedManifests();
    canonicalSigningPayload();
    std::puts("online_manifest_test: OK");
    return 0;
}
