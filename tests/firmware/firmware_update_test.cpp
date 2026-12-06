#include "../../firmware/piano_glint/src/firmware_update_image.h"
#include "../../firmware/piano_glint/src/firmware_update.h"

#include <array>
#include <cassert>
#include <cstring>

int main() {
    using Stage = FirmwareUpdateStage;
    assert(firmwareUpdateLitPixels({Stage::Idle}, 176) == 0);
    assert(firmwareUpdateLitPixels({Stage::Starting, 0, 1024}, 176) == 1);
    assert(firmwareUpdateLitPixels({Stage::Writing, 256, 1024}, 176) == 44);
    assert(firmwareUpdateLitPixels({Stage::Writing, 512, 1024}, 176) == 88);
    assert(firmwareUpdateLitPixels({Stage::Writing, 1023, 1024}, 176) == 175);
    assert(firmwareUpdateLitPixels({Stage::Verifying, 1024, 1024}, 176) == 175);
    assert(firmwareUpdateLitPixels({Stage::Complete, 1024, 1024}, 176) == 176);
    assert(firmwareUpdateLitPixels({Stage::Writing, 1, 1024}, 1) == 1);
    assert(firmwareUpdateLitPixels({Stage::Verifying, 1024, 1024}, 1) == 1);
    assert(firmwareUpdateLitPixels({Stage::Complete, 1024, 1024}, 0) == 0);
    assert(firmwareUpdateLitPixels({Stage::Writing, 1500000, 3000000}, 512) == 256);
    assert(firmwareUpdateFrontLevel({Stage::Writing, 96, 1024}, 16) == 127);
    assert(firmwareUpdateFrontLevel({Stage::Writing, 128, 1024}, 16) == 0);
    assert(firmwareUpdateFrontLevel({Stage::Writing, 1020, 1024}, 16) == 0);
    assert(firmwareUpdateFrontLevel({Stage::Verifying, 512, 1024}, 16) == 0);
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
