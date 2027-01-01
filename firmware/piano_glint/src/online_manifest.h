// Pure parser for the official online-update manifest.
//
// Schema v1 is served over HTTP: sha256 protects against corrupt downloads,
// NOT against a forged manifest. The optional `signature` field and
// manifestSigningPayload() define the migration path to signed manifests;
// until the firmware embeds a public key and verifies that signature, the
// device must only check for updates on a trusted network. See SECURITY.md.
#pragma once

#include <cJSON.h>

#include <cstddef>
#include <cstdio>
#include <cstring>

struct OnlineManifest {
    char version[32]{};
    char file[96]{};
    char sha256[65]{};
    char signature[128]{};
    size_t size = 0;
};

namespace pgl_manifest {

inline bool hex64(const char *text) {
    if (!text || std::strlen(text) != 64) return false;
    for (size_t i = 0; i < 64; ++i) {
        const char c = text[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

inline bool validVersion(const char *text) {
    if (!text || !*text) return false;
    for (size_t i = 0; text[i]; ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c < 0x21 || c > 0x7e || c == '/' || c == '\\') return false;
    }
    return true;
}

inline bool validFile(const char *text) {
    if (!text) return false;
    const size_t length = std::strlen(text);
    if (length < 5 || length >= 96) return false;
    if (std::strstr(text, "..") || std::strchr(text, '/') || std::strchr(text, '\\')) return false;
    if (std::strcmp(text + length - 4, ".bin") != 0) return false;
    for (size_t i = 0; i < length; ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        const bool allowed = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                             (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.';
        if (!allowed) return false;
    }
    return true;
}

inline bool validBase64Signature(const char *text) {
    if (!text) return false;
    const size_t length = std::strlen(text);
    // 64-byte Ed25519 signature encoded as 88 base64 characters with '=='.
    if (length != 88 || text[86] != '=' || text[87] != '=') return false;
    for (size_t i = 0; i < 86; ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        const bool allowed = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                             (c >= '0' && c <= '9') || c == '+' || c == '/';
        if (!allowed) return false;
    }
    return true;
}

inline const char *parse(const char *text, OnlineManifest &info, size_t capacity, size_t prefixSize) {
    cJSON *root = cJSON_Parse(text);
    if (!root) return "官网固件信息格式错误";
    const cJSON *schema = cJSON_GetObjectItemCaseSensitive(root, "schema");
    const cJSON *version = cJSON_GetObjectItemCaseSensitive(root, "version");
    const cJSON *app = cJSON_GetObjectItemCaseSensitive(root, "app");
    const cJSON *file = cJSON_GetObjectItemCaseSensitive(app, "file");
    const cJSON *size = cJSON_GetObjectItemCaseSensitive(app, "size");
    const cJSON *sha256 = cJSON_GetObjectItemCaseSensitive(app, "sha256");
    const cJSON *signature = cJSON_GetObjectItemCaseSensitive(root, "signature");
    const char *error = nullptr;
    const bool hasSignature = signature != nullptr && !cJSON_IsNull(signature);
    if (!cJSON_IsNumber(schema) || schema->valueint != 1 ||
        !cJSON_IsString(version) || !validVersion(version->valuestring) ||
        std::strlen(version->valuestring) >= sizeof(info.version) ||
        !cJSON_IsObject(app) || !cJSON_IsString(file) || !validFile(file->valuestring) ||
        !cJSON_IsNumber(size) || size->valuedouble < static_cast<double>(prefixSize) ||
        size->valuedouble > static_cast<double>(capacity) ||
        !cJSON_IsString(sha256) || !hex64(sha256->valuestring) ||
        (hasSignature && !cJSON_IsString(signature))) {
        error = "官网固件信息不完整或版本不受支持";
    } else if (hasSignature && !validBase64Signature(signature->valuestring)) {
        error = "官网固件签名格式错误";
    } else {
        std::snprintf(info.version, sizeof(info.version), "%s", version->valuestring);
        std::snprintf(info.file, sizeof(info.file), "%s", file->valuestring);
        std::snprintf(info.sha256, sizeof(info.sha256), "%s", sha256->valuestring);
        info.size = static_cast<size_t>(size->valuedouble);
        if (hasSignature) {
            std::snprintf(info.signature, sizeof(info.signature), "%s", signature->valuestring);
        }
    }
    cJSON_Delete(root);
    return error;
}

// Canonical bytes a future Ed25519 signature covers: one field per line.
inline size_t signingPayload(const OnlineManifest &info, char *out, size_t capacity) {
    return static_cast<size_t>(std::snprintf(out, capacity, "%s\n%s\n%zu\n%s",
                                             info.version, info.file, info.size, info.sha256));
}

}  // namespace pgl_manifest
