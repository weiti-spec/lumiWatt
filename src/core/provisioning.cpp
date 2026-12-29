#include "core/provisioning.h"

#include "core/crc32.h"
#include <string.h>

namespace lumiwatt {

static bool isNulTerminated(const char* buf, size_t maxLen) {
    return memchr(buf, '\0', maxLen) != nullptr;
}

uint32_t computeProvisioningCrc(const ProvisioningBlock& blk) {
    return crc32Calc(
        reinterpret_cast<const uint8_t*>(&blk),
        offsetof(ProvisioningBlock, crc32)
    );
}

static bool matchesMagic(const char* magic) {
    // Compare against "LUMIWATT_WIFI_V1" without emitting a duplicate literal in .rodata
    // so tools/patch_wifi.py and wifi-patcher.html always find exactly one marker.
    const uint8_t expected[16] = {
        'L' ^ 0x5A, 'U' ^ 0x5A, 'M' ^ 0x5A, 'I' ^ 0x5A,
        'W' ^ 0x5A, 'A' ^ 0x5A, 'T' ^ 0x5A, 'T' ^ 0x5A,
        '_' ^ 0x5A, 'W' ^ 0x5A, 'I' ^ 0x5A, 'F' ^ 0x5A,
        'I' ^ 0x5A, '_' ^ 0x5A, 'V' ^ 0x5A, '1' ^ 0x5A
    };
    for (size_t i = 0; i < 16; ++i) {
        if (static_cast<uint8_t>(magic[i]) != static_cast<uint8_t>(expected[i] ^ 0x5A)) {
            return false;
        }
    }
    return true;
}

bool validateProvisioningBlock(const ProvisioningBlock& blk) {
    if (!matchesMagic(blk.magic)) {
        return false;
    }
    if (!isNulTerminated(blk.ssid, sizeof(blk.ssid)) ||
        !isNulTerminated(blk.password, sizeof(blk.password)) ||
        !isNulTerminated(blk.deviceName, sizeof(blk.deviceName))) {
        return false;
    }
    if (blk.ssid[0] == '\0') {
        return false;
    }
    const uint32_t expected = computeProvisioningCrc(blk);
    return blk.crc32 == expected;
}

} // namespace lumiwatt
