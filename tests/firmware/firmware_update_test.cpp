#include "../../firmware/piano_glint/src/firmware_update_image.h"
#include "../../firmware/piano_glint/src/firmware_update.h"

#include <array>
#include <cassert>
#include <cstring>

int main() {
    using Stage = FirmwareUpdateStage;
    assert(firmwareUpdateLevel({Stage::Idle}, 176) == 0);
    assert(firmwareUpdateLevel({Stage::Starting, 0, 1024}, 176) == 256);
    assert(firmwareUpdateLevel({Stage::Writing, 256, 1024}, 176) == 44u * 256);
    assert(firmwareUpdateLevel({Stage::Writing, 512, 1024}, 176) == 88u * 256);
    assert(firmwareUpdateLevel({Stage::Writing, 1023, 1024}, 176) == 175u * 256);
    assert(firmwareUpdateLevel({Stage::Verifying, 1024, 1024}, 176) == 175u * 256);
    assert(firmwareUpdateLevel({Stage::Complete, 1024, 1024}, 176) == 176u * 256);
    assert(firmwareUpdateLevel({Stage::Writing, 1, 1024}, 1) == 256);
    assert(firmwareUpdateLevel({Stage::Verifying, 1024, 1024}, 1) == 256);
    assert(firmwareUpdateLevel({Stage::Complete, 1024, 1024}, 0) == 0);
    assert(firmwareUpdateLevel({Stage::Writing, 1500000, 3000000}, 512) == 256u * 256);
    assert(firmwareUpdateLevel({Stage::Writing, 96, 1024}, 16) == 1u * 256 + 128);
    assert(firmwareUpdateLevel({Stage::Writing, 128, 1024}, 16) == 2u * 256);
    assert(firmwareUpdateLevel({Stage::Writing, 1020, 1024}, 16) == 15u * 256);
    // The last pixel stays dark until the update completes.
    assert(firmwareUpdateLevel({Stage::Writing, 1024, 1024}, 16) == 15u * 256);
    assert(firmwareUpdateLevel({Stage::Verifying, 512, 1024}, 16) == 15u * 256);
    assert(firmwareUpdateLevel({Stage::Writing, 0, 1024}, 16) == 256);
    // Easing moves toward the target without overshooting or drifting back.
    assert(firmwareUpdateLevelAdvance(256, 256) == 256);
    assert(firmwareUpdateLevelAdvance(256, 1000) == 256 + (744 + 2) / 3);
    assert(firmwareUpdateLevelAdvance(256, 257) == 257);
    assert(firmwareUpdateLevelAdvance(1200, 1000) == 1000);
    uint32_t level = 256;
    for (unsigned frame = 0; frame < 40; ++frame) level = firmwareUpdateLevelAdvance(level, 10000);
    assert(level == 10000);
    // Each frame only moves forward, so the head pixel ramps smoothly.
    level = 256;
    for (unsigned frame = 0; frame < 12; ++frame) {
        const uint32_t next = firmwareUpdateLevelAdvance(level, 10000);
        assert(next > level || next == 10000);
        assert(next <= 10000);
        level = next;
    }
    std::array<uint8_t, firmwareImagePrefixSize> prefix{};
    prefix[0] = 0xe9;
    prefix[1] = 6;
    prefix[12] = 9;
    prefix[23] = 1;
    prefix[29] = 2;  // 512-byte first segment
    prefix[32] = 0x32;
    prefix[33] = 0x54;
    prefix[34] = 0xcd;
    prefix[35] = 0xab;
    const auto valid = [&] { return validFirmwareImagePrefix(prefix.data(), prefix.size(), 1024); };
    assert(!valid());  // A generic Arduino image has no PianoGlint descriptor.
    std::memcpy(prefix.data() + 288, firmwareImageProduct, sizeof(firmwareImageProduct));
    assert(valid());
    assert(!validFirmwareImagePrefix(prefix.data(), prefix.size() - 1, 1024));
    assert(!validFirmwareImagePrefix(prefix.data(), prefix.size(), 512));
    prefix[12] = 0;
    assert(!valid());
    prefix[12] = 9;
    prefix[23] = 0;
    assert(!valid());
    prefix[23] = 1;
    prefix[29] = 0;
    assert(!valid());

}
