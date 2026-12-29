#include "hal/flash_storage.h"

#include <Arduino.h>
#include <string.h>

namespace lumiwatt {

bool EspFlashStorage::isRangeAllowed(uint32_t offset, size_t len) {
    if (len == 0) {
        return false;
    }
    if (offset < FLASH_USER_DATA_START || offset >= FLASH_USER_DATA_END) {
        return false;
    }
    return len <= (FLASH_USER_DATA_END - offset);
}

bool EspFlashStorage::read(uint32_t offset, uint8_t* buf, size_t len) {
    if (!buf || !isRangeAllowed(offset, len)) {
        return false;
    }
    const uint32_t alignedStart = offset & ~3UL;
    const uint32_t lead = offset - alignedStart;
    const size_t total = (lead + len + 3U) & ~3U;

    uint32_t stackBuf[64];
    size_t remaining = total;
    size_t srcOff = alignedStart;
    size_t outPos = 0;
    size_t skip = lead;

    while (remaining > 0) {
        const size_t chunk = remaining > sizeof(stackBuf) ? sizeof(stackBuf) : remaining;
        if (!ESP.flashRead(srcOff, stackBuf, chunk)) {
            return false;
        }
        const uint8_t* bytes = reinterpret_cast<const uint8_t*>(stackBuf);
        const size_t avail = chunk - skip;
        const size_t need = len - outPos;
        const size_t copy = avail < need ? avail : need;
        memcpy(buf + outPos, bytes + skip, copy);
        outPos += copy;
        srcOff += chunk;
        remaining -= chunk;
        skip = 0;
    }
    return true;
}

bool EspFlashStorage::write(uint32_t offset, const uint8_t* buf, size_t len) {
    if (!buf || !isRangeAllowed(offset, len)) {
        return false;
    }
    if ((offset & 3UL) != 0) {
        return false;
    }

    uint32_t stackBuf[64];
    size_t pos = 0;
    while (pos < len) {
        const size_t rem = len - pos;
        const size_t copy = rem > sizeof(stackBuf) ? sizeof(stackBuf) : rem;
        const size_t aligned = (copy + 3U) & ~3U;
        if (aligned > copy) {
            memset(stackBuf, 0xFF, aligned);
        }
        memcpy(stackBuf, buf + pos, copy);
        if (!ESP.flashWrite(offset + pos, stackBuf, aligned)) {
            return false;
        }
        pos += copy;
    }
    return true;
}

bool EspFlashStorage::eraseSector(uint32_t offset) {
    if ((offset & (LW_FLASH_SECTOR_SIZE - 1UL)) != 0) {
        return false;
    }
    if (!isRangeAllowed(offset, LW_FLASH_SECTOR_SIZE)) {
        return false;
    }
    return ESP.flashEraseSector(offset / LW_FLASH_SECTOR_SIZE);
}

} // namespace lumiwatt
