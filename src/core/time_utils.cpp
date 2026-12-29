#include "core/time_utils.h"

#include <stdio.h>

namespace lumiwatt {

// Howard Hinnant's civil_from_days (pure UTC, no locale or timezone dependencies)
static void civilFromDays(int32_t z, int32_t& year, uint32_t& month, uint32_t& day) {
    z += 719468;
    const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
    const uint32_t doe = static_cast<uint32_t>(z - era * 146097);                  // [0, 146096]
    const uint32_t yoe = (doe - doe / 1460U + doe / 36524U - doe / 146096U) / 365U; // [0, 399]
    const int32_t y = static_cast<int32_t>(yoe) + era * 400;
    const uint32_t doy = doe - (365U * yoe + yoe / 4U - yoe / 100U);               // [0, 365]
    const uint32_t mp = (5U * doy + 2U) / 153U;                                    // [0, 11]
    const uint32_t d = doy - (153U * mp + 2U) / 5U + 1U;                           // [1, 31]
    const uint32_t m = mp < 10U ? mp + 3U : mp - 9U;                               // [1, 12]
    year = y + (m <= 2U ? 1 : 0);
    month = m;
    day = d;
}

bool formatUtcIso8601(uint32_t epoch, char* out, size_t outSize) {
    if (!out || outSize < 21 || !isValidUtcEpoch(epoch)) {
        if (out && outSize > 0) {
            out[0] = '\0';
        }
        return false;
    }

    const int32_t days = static_cast<int32_t>(epoch / 86400UL);
    const uint32_t secOfDay = epoch % 86400UL;
    const uint32_t hour = secOfDay / 3600UL;
    const uint32_t minute = (secOfDay % 3600UL) / 60UL;
    const uint32_t second = secOfDay % 60UL;

    int32_t year = 1970;
    uint32_t month = 1;
    uint32_t day = 1;
    civilFromDays(days, year, month, day);

    const int written = snprintf(
        out,
        outSize,
        "%04ld-%02u-%02uT%02u:%02u:%02uZ",
        static_cast<long>(year),
        static_cast<unsigned>(month),
        static_cast<unsigned>(day),
        static_cast<unsigned>(hour),
        static_cast<unsigned>(minute),
        static_cast<unsigned>(second)
    );
    return written == 20;
}

} // namespace lumiwatt
