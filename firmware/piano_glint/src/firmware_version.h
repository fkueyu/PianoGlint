// Firmware version text derived from the build date and build number.
#pragma once

#if defined(PIANOGLINT_BUILD_DATE) && defined(PIANOGLINT_BUILD_NUMBER)
#define PIANOGLINT_STRINGIFY_VALUE(value) #value
#define PIANOGLINT_STRINGIFY(value) PIANOGLINT_STRINGIFY_VALUE(value)
inline constexpr char pianoGlintVersion[] =
    PIANOGLINT_STRINGIFY(PIANOGLINT_BUILD_DATE) "." PIANOGLINT_STRINGIFY(PIANOGLINT_BUILD_NUMBER);
#undef PIANOGLINT_STRINGIFY
#undef PIANOGLINT_STRINGIFY_VALUE
#else
#include <array>

constexpr std::array<char, 13> localFirmwareVersion(const char (&date)[12]) {
    constexpr char months[][4] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                   "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    int month = 1;
    for (const auto &name : months) {
        if (name[0] == date[0] && name[1] == date[1] && name[2] == date[2]) break;
        ++month;
    }
    return {date[7], date[8], date[9], date[10],
            static_cast<char>('0' + month / 10), static_cast<char>('0' + month % 10),
            date[4] == ' ' ? '0' : date[4], date[5], '.', '0', '0', '0', '\0'};
}

inline constexpr auto localFirmwareVersionText = localFirmwareVersion(__DATE__);
inline constexpr const char *pianoGlintVersion = localFirmwareVersionText.data();
#endif
