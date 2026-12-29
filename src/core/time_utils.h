#ifndef LUMIWATT_CORE_TIME_UTILS_H
#define LUMIWATT_CORE_TIME_UTILS_H

#include <stddef.h>
#include <stdint.h>

namespace lumiwatt {

// 2023-11-14T22:13:20Z — anything lower is treated as unsynced clock (emit null + uptimeSec per ADR-0001).
constexpr uint32_t MIN_VALID_UTC_EPOCH = 1700000000UL;
constexpr uint32_t HISTORY_BUCKET_SECONDS = 900UL; // 15 minutes

inline bool isValidUtcEpoch(uint32_t epoch) {
    return epoch >= MIN_VALID_UTC_EPOCH;
}

inline uint32_t utcBucketStart(uint32_t epoch) {
    return (epoch / HISTORY_BUCKET_SECONDS) * HISTORY_BUCKET_SECONDS;
}

inline uint32_t utcBucketIndex(uint32_t epoch) {
    return epoch / HISTORY_BUCKET_SECONDS;
}

// Formats UTC epoch as ISO-8601 "YYYY-MM-DDTHH:MM:SSZ".
// Returns false if epoch < MIN_VALID_UTC_EPOCH or outSize < 21.
bool formatUtcIso8601(uint32_t epoch, char* out, size_t outSize);

} // namespace lumiwatt

#endif // LUMIWATT_CORE_TIME_UTILS_H
