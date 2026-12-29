#include "core/history.h"

#include "core/crc32.h"
#include "core/time_utils.h"
#include <math.h>
#include <string.h>

namespace lumiwatt {

static uint16_t clampWh(double wh) {
    if (wh < 0.0) {
        return 0;
    }
    if (wh > 65534.0) {
        return 65534;
    }
    return static_cast<uint16_t>(lround(wh));
}

static int16_t clampPowerW(double w) {
    if (w < -32767.0) {
        return -32767;
    }
    if (w > 32767.0) {
        return 32767;
    }
    return static_cast<int16_t>(lround(w));
}

HistoryStore::HistoryStore(IBlockStorage& storage)
    : storage_(storage),
      sequence_(0),
      lastBucketEpoch_(0),
      activeSector_(0),
      nextSlotInSector_(0),
      hasPersisted_(false),
      dirty_(false),
      lastPersistUptimeSec_(0),
      hasActiveBucket_(false),
      activeBucketKey_(0),
      activeHasImportBase_(false),
      activeImportStartKwh_(0.0),
      activeImportLastKwh_(0.0),
      activeHasExportBase_(false),
      activeExportStartKwh_(0.0),
      activeExportLastKwh_(0.0),
      activePowerSumW_(0.0),
      activePowerSamples_(0) {
    for (size_t i = 0; i < HISTORY_SLOTS; ++i) {
        slots_[i].importWh = HISTORY_GAP;
        slots_[i].exportWh = HISTORY_GAP;
        slots_[i].avgPowerW = HISTORY_POWER_GAP;
    }
}

bool HistoryStore::readValidRecord(uint32_t addr, HistoryRecord& out) const {
    if (!storage_.read(addr, reinterpret_cast<uint8_t*>(&out), sizeof(out))) {
        return false;
    }
    if (out.header.magic != HISTORY_MAGIC || out.header.version != HISTORY_VERSION) {
        return false;
    }
    const uint32_t calcCrc = crc32Calc(
        reinterpret_cast<const uint8_t*>(&out),
        offsetof(HistoryRecord, crc32)
    );
    return calcCrc == out.crc32;
}

bool HistoryStore::load() {
    HistoryRecord best{};
    bool found = false;
    uint8_t bestSector = 0;
    uint8_t bestSlot = 0;

    for (uint8_t s = 0; s < 2; ++s) {
        const uint32_t base = sectorAddress(s);
        for (uint8_t i = 0; i < HISTORY_RECORDS_PER_SECTOR; ++i) {
            HistoryRecord rec{};
            if (readValidRecord(base + static_cast<uint32_t>(i) * HISTORY_RECORD_SIZE, rec)) {
                if (!found || rec.header.sequence >= best.header.sequence) {
                    best = rec;
                    found = true;
                    bestSector = s;
                    bestSlot = i;
                }
            }
        }
    }

    if (!found) {
        for (size_t i = 0; i < HISTORY_SLOTS; ++i) {
            slots_[i].importWh = HISTORY_GAP;
            slots_[i].exportWh = HISTORY_GAP;
            slots_[i].avgPowerW = HISTORY_POWER_GAP;
        }
        sequence_ = 0;
        lastBucketEpoch_ = 0;
        activeSector_ = 0;
        nextSlotInSector_ = 0;
        hasPersisted_ = false;
        dirty_ = false;
        return false;
    }

    memcpy(slots_, best.slots, sizeof(slots_));
    sequence_ = best.header.sequence;
    lastBucketEpoch_ = best.header.lastBucketEpoch;
    activeSector_ = bestSector;
    nextSlotInSector_ = static_cast<uint8_t>(bestSlot + 1U);
    hasPersisted_ = true;
    dirty_ = false;
    return true;
}

bool HistoryStore::save() {
    uint8_t targetSector = activeSector_;
    uint8_t targetSlot = nextSlotInSector_;

    if (!hasPersisted_) {
        targetSector = 0;
        targetSlot = 0;
        if (!storage_.eraseSector(sectorAddress(targetSector))) {
            return false;
        }
    } else if (targetSlot >= HISTORY_RECORDS_PER_SECTOR) {
        // Active sector full: erase the OTHER sector first (power-fail safe!)
        targetSector = static_cast<uint8_t>(1U - activeSector_);
        targetSlot = 0;
        if (!storage_.eraseSector(sectorAddress(targetSector))) {
            return false;
        }
    }

    HistoryRecord rec;
    memset(&rec, 0, sizeof(rec));
    rec.header.magic = HISTORY_MAGIC;
    rec.header.version = HISTORY_VERSION;
    rec.header.sequence = sequence_ + 1U;
    rec.header.lastBucketEpoch = lastBucketEpoch_;
    memcpy(rec.slots, slots_, sizeof(slots_));
    rec.crc32 = crc32Calc(
        reinterpret_cast<const uint8_t*>(&rec),
        offsetof(HistoryRecord, crc32)
    );

    const uint32_t addr = sectorAddress(targetSector) + static_cast<uint32_t>(targetSlot) * HISTORY_RECORD_SIZE;
    if (!storage_.write(addr, reinterpret_cast<const uint8_t*>(&rec), sizeof(rec))) {
        return false;
    }

    HistoryRecord verify{};
    if (!readValidRecord(addr, verify) || verify.header.sequence != rec.header.sequence) {
        return false;
    }

    sequence_ = rec.header.sequence;
    activeSector_ = targetSector;
    nextSlotInSector_ = static_cast<uint8_t>(targetSlot + 1U);
    hasPersisted_ = true;
    dirty_ = false;
    return true;
}

bool HistoryStore::clear() {
    storage_.eraseSector(FLASH_HISTORY_SECTOR_0);
    storage_.eraseSector(FLASH_HISTORY_SECTOR_1);
    for (size_t i = 0; i < HISTORY_SLOTS; ++i) {
        slots_[i].importWh = HISTORY_GAP;
        slots_[i].exportWh = HISTORY_GAP;
        slots_[i].avgPowerW = HISTORY_POWER_GAP;
    }
    sequence_ = 0;
    lastBucketEpoch_ = 0;
    activeSector_ = 0;
    nextSlotInSector_ = 0;
    hasPersisted_ = false;
    dirty_ = false;
    hasActiveBucket_ = false;
    activeHasImportBase_ = false;
    activeHasExportBase_ = false;
    activePowerSumW_ = 0.0;
    activePowerSamples_ = 0;
    return true;
}

void HistoryStore::advanceBuckets(uint32_t deltaBuckets) {
    if (deltaBuckets == 0) {
        return;
    }
    if (deltaBuckets >= HISTORY_SLOTS) {
        for (size_t i = 0; i < HISTORY_SLOTS; ++i) {
            slots_[i].importWh = HISTORY_GAP;
            slots_[i].exportWh = HISTORY_GAP;
            slots_[i].avgPowerW = HISTORY_POWER_GAP;
        }
        return;
    }
    const size_t keep = HISTORY_SLOTS - deltaBuckets;
    memmove(&slots_[0], &slots_[deltaBuckets], keep * sizeof(HistorySlot));
    for (size_t i = keep; i < HISTORY_SLOTS; ++i) {
        slots_[i].importWh = HISTORY_GAP;
        slots_[i].exportWh = HISTORY_GAP;
        slots_[i].avgPowerW = HISTORY_POWER_GAP;
    }
}

void HistoryStore::flushActiveBucketToSlot() {
    HistorySlot& cur = slots_[HISTORY_SLOTS - 1];
    if (activeHasImportBase_) {
        cur.importWh = clampWh((activeImportLastKwh_ - activeImportStartKwh_) * 1000.0);
    }
    if (activeHasExportBase_) {
        cur.exportWh = clampWh((activeExportLastKwh_ - activeExportStartKwh_) * 1000.0);
    }
    if (activePowerSamples_ > 0) {
        cur.avgPowerW = clampPowerW(activePowerSumW_ / static_cast<double>(activePowerSamples_));
    }
}

void HistoryStore::recordReading(uint32_t utcEpoch, uint32_t uptimeSec,
                                 bool hasImport, double importKwh,
                                 bool hasExport, double exportKwh,
                                 bool hasPower, double powerW) {
    const bool utcValid = isValidUtcEpoch(utcEpoch);
    const uint32_t bucketKey = utcValid
        ? utcBucketIndex(utcEpoch)
        : (uptimeSec / HISTORY_BUCKET_SECONDS);

    if (!hasActiveBucket_) {
        hasActiveBucket_ = true;
        activeBucketKey_ = bucketKey;
        if (utcValid) {
            const uint32_t newStart = utcBucketStart(utcEpoch);
            if (lastBucketEpoch_ > 0 && newStart > lastBucketEpoch_) {
                const uint32_t delta = (newStart - lastBucketEpoch_) / HISTORY_BUCKET_SECONDS;
                advanceBuckets(delta);
            }
            lastBucketEpoch_ = newStart;
        }
        activeHasImportBase_ = hasImport;
        activeImportStartKwh_ = importKwh;
        activeImportLastKwh_ = importKwh;
        activeHasExportBase_ = hasExport;
        activeExportStartKwh_ = exportKwh;
        activeExportLastKwh_ = exportKwh;
        activePowerSumW_ = hasPower ? powerW : 0.0;
        activePowerSamples_ = hasPower ? 1U : 0U;
        flushActiveBucketToSlot();
        dirty_ = true;
        if (lastPersistUptimeSec_ == 0) {
            lastPersistUptimeSec_ = uptimeSec;
        }
        return;
    }

    if (bucketKey > activeBucketKey_) {
        flushActiveBucketToSlot();
        const uint32_t delta = bucketKey - activeBucketKey_;
        advanceBuckets(delta);
        activeBucketKey_ = bucketKey;
        if (utcValid) {
            lastBucketEpoch_ = utcBucketStart(utcEpoch);
        }
        // Carry over previous meter total as start baseline for accurate interval energy delta.
        activeHasImportBase_ = activeHasImportBase_ || hasImport;
        activeImportStartKwh_ = hasImport ? (activeImportLastKwh_ > 0.0 && delta == 1 ? activeImportLastKwh_ : importKwh) : activeImportLastKwh_;
        activeImportLastKwh_ = hasImport ? importKwh : activeImportLastKwh_;

        activeHasExportBase_ = activeHasExportBase_ || hasExport;
        activeExportStartKwh_ = hasExport ? (activeExportLastKwh_ > 0.0 && delta == 1 ? activeExportLastKwh_ : exportKwh) : activeExportLastKwh_;
        activeExportLastKwh_ = hasExport ? exportKwh : activeExportLastKwh_;

        activePowerSumW_ = hasPower ? powerW : 0.0;
        activePowerSamples_ = hasPower ? 1U : 0U;
        flushActiveBucketToSlot();
        dirty_ = true;
        return;
    }

    // Same bucket: accumulate
    if (hasImport) {
        if (!activeHasImportBase_) {
            activeHasImportBase_ = true;
            activeImportStartKwh_ = importKwh;
        }
        activeImportLastKwh_ = importKwh;
    }
    if (hasExport) {
        if (!activeHasExportBase_) {
            activeHasExportBase_ = true;
            activeExportStartKwh_ = exportKwh;
        }
        activeExportLastKwh_ = exportKwh;
    }
    if (hasPower) {
        activePowerSumW_ += powerW;
        ++activePowerSamples_;
    }
    flushActiveBucketToSlot();
    dirty_ = true;
}

bool HistoryStore::shouldHourlyPersist(uint32_t uptimeSec) const {
    if (!dirty_) {
        return false;
    }
    return (uptimeSec - lastPersistUptimeSec_) >= 3600UL;
}

} // namespace lumiwatt
