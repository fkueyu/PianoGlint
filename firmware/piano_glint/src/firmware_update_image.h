// OTA image layout: product tag and version offsets checked before flashing.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

inline constexpr char firmwareImageProduct[] = "PianoGlint:S3:v1";
inline constexpr size_t firmwareImageDescriptorOffset = 32;
inline constexpr size_t firmwareImageProductOffset = firmwareImageDescriptorOffset + 256;
inline constexpr size_t firmwareImagePrefixSize = firmwareImageProductOffset + sizeof(firmwareImageProduct);

inline bool validFirmwareImagePrefix(const uint8_t *prefix, size_t size, size_t fileLength) {
    constexpr uint8_t appMagic[] = {0x32, 0x54, 0xcd, 0xab};
    if (size < firmwareImagePrefixSize || fileLength < firmwareImagePrefixSize + 32 || fileLength % 16)
        return false;
    // ESP32-S3 image header with the appended SHA-256 integrity digest.
    if (prefix[0] != 0xe9 || !prefix[1] || prefix[1] > 16 ||
        prefix[12] != 9 || prefix[13] || prefix[23] != 1)
        return false;
    uint32_t firstSegmentLength = 0;
    for (unsigned i = 0; i < 4; ++i)
        firstSegmentLength |= static_cast<uint32_t>(prefix[28 + i]) << (i * 8);
    return firstSegmentLength >= firmwareImagePrefixSize - firmwareImageDescriptorOffset &&
           firstSegmentLength <= fileLength - firmwareImageDescriptorOffset - 32 &&
           std::memcmp(prefix + firmwareImageDescriptorOffset, appMagic, sizeof(appMagic)) == 0 &&
           std::memcmp(prefix + firmwareImageProductOffset, firmwareImageProduct, sizeof(firmwareImageProduct)) == 0;
}

