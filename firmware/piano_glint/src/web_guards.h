// Pure HTTP guard primitives shared by the firmware web server and its host
// tests. No Arduino / ESP-IDF headers here: the request adapters live in
// web_server.cpp / web_internal.h and delegate to these functions, so the
// security boundary can be regression-tested on the host computer.
#pragma once

#include <cstddef>
#include <cstdio>
#include <cstring>
#include <strings.h>

namespace pgl_guards {

// Accept a hostname with or without the default HTTP port. Both sides must be
// NUL-terminated C strings; the length is passed explicitly for the prefix.
inline bool sameHostOrDefaultPort(const char *host, const char *name, size_t length) {
  if (!host || !name) return false;
  const size_t hostLength = std::strlen(host);
  if (hostLength != length && hostLength != length + 3) return false;
  if (std::memcmp(host, name, length) != 0) return false;
  return hostLength == length || std::memcmp(host + length, ":80", 3) == 0;
}

// Reject DNS rebinding: only the published mDNS name or the socket's actual
// local IPv4 address (both optionally with :80) may be used as Host.
inline bool localHostName(const char *host, const char *mdnsHost, const char *localAddress) {
  if (sameHostOrDefaultPort(host, mdnsHost, mdnsHost ? std::strlen(mdnsHost) : 0)) return true;
  return localAddress && sameHostOrDefaultPort(host, localAddress, std::strlen(localAddress));
}

// Constant-time token comparison over exactly `length` bytes.
inline bool tokenMatches(const char *supplied, const char *expected, size_t length) {
  if (!supplied || !expected) return false;
  unsigned difference = 0;
  for (size_t i = 0; i < length; ++i) {
    difference |= static_cast<unsigned char>(supplied[i]) ^ static_cast<unsigned char>(expected[i]);
  }
  return difference == 0;
}

// Browser Origin must be http://<Host>, with an explicit :80 on Host allowed
// to match an Origin that omits the default port.
inline bool originMatchesHost(const char *origin, const char *host) {
  if (!origin || !host) return false;
  char expected[64];
  const int written = std::snprintf(expected, sizeof(expected), "http://%s", host);
  if (written < 0 || static_cast<size_t>(written) >= sizeof(expected)) return false;
  if (std::strcmp(origin, expected) == 0) return true;
  if (char *port = std::strrchr(expected + std::strlen("http://"), ':')) {
    *port = '\0';
    return std::strcmp(origin, expected) == 0;
  }
  return false;
}

inline int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// Percent-decode X-PGL-Name and reject control characters, path separators and
// overlong names. One byte of NUL terminator plus one spare byte is reserved,
// matching the firmware's fixed 97-byte upload buffer.
template <size_t N>
inline bool decodeUploadName(const char *encoded, char (&name)[N]) {
  if (!encoded || !*encoded) return false;
  size_t pos = 0;
  for (size_t i = 0; encoded[i]; ++i) {
    unsigned char c = static_cast<unsigned char>(encoded[i]);
    if (c == '%') {
      if (!encoded[i + 1] || !encoded[i + 2]) return false;
      const int high = hexDigit(encoded[i + 1]);
      const int low = hexDigit(encoded[i + 2]);
      if (high < 0 || low < 0) return false;
      c = static_cast<unsigned char>((high << 4) | low);
      i += 2;
    }
    if (c < 32 || c == 127 || c == '/' || c == '\\' || pos + 1 >= N) return false;
    name[pos++] = static_cast<char>(c);
  }
  name[pos] = '\0';
  return pos > 0;
}

inline bool jsonContentType(const char *type) {
  if (!type) return false;
  char buffer[64];
  std::snprintf(buffer, sizeof(buffer), "%s", type);
  if (char *parameters = std::strchr(buffer, ';')) *parameters = '\0';
  size_t length = std::strlen(buffer);
  while (length && (buffer[length - 1] == ' ' || buffer[length - 1] == '\t')) buffer[--length] = '\0';
  return strcasecmp(buffer, "application/json") == 0;
}

}  // namespace pgl_guards
