#ifndef LUMIWATT_CORE_HISTORY_H
#define LUMIWATT_CORE_HISTORY_H

#include "core/storage_interface.h"
#include <stddef.h>
#include <stdint.h>

namespace lumiwatt {

constexpr uint32_t HISTORY_MAGIC = 0x4C574853UL; // "LWHS"
constexpr uint16_t HISTORY_VERSION = 1;
constexpr size_t   HISTORY_SLOTS = 96;           // 24h x 4 (15-min intervals)
constexpr uint16_t HISTORY_GAP = 0xFFFFU;
constexpr int16_t  HISTORY_POWER_GAP = -32768;
constexpr size_t   HISTORY_RECORD_SIZE = 640;    // 6 snapshots fit in 4096-byte sector
constexpr size_t   HISTORY_RECORDS_PER_SECTOR = LW_FLASH_SECTOR_SIZE / HISTORY_RECORD_SIZE; // 6

struct __attribute__((packed)) HistorySlot {
    uint16_t importWh;
    uint16_t exportWh;
    int16_t  avgPowerW;
};
static_assert(sizeof(HistorySlot) == 6, "HistorySlot must be 6 bytes");

struct __attribute__((packed)) HistoryRecordHeader {
    uint32_t magic;
    uint16_t version;
    uint16_t reserved;
    uint32_t sequence;
    uint32_t lastBucketEpoch; // UTC start of newest slot (0 if relative/unsynced)
};

struct __attribute__((packed)) HistoryRecord {
    HistoryRecordHeader header;
    HistorySlot slots[HISTORY_SLOTS];
    uint8_t padding[HISTORY_RECORD_SIZE - sizeof(HistoryRecordHeader) - sizeof(HistorySlot) * HISTORY_SLOTS - sizeof(uint32_t)];
    uint32_t crc32;
};

static_assert(sizeof(HistoryRecord) == HISTORY_RECORD_SIZE, "HistoryRecord must be 640 bytes");
static_assert(HISTORY_RECORDS_PER_SECTOR == 6, "Expected 6 history snapshots per 4KB sector");

class HistoryStore {
public:
    explicit HistoryStore(IBlockStorage& storage);

    bool load();
    bool save();
    bool clear();

    // Feed a new meter reading (UTC epoch, or 0 if clock unsynced).
    // If unsynced, pass uptimeSec for relative 15-min bucketing.
    void recordReading(uint32_t utcEpoch, uint32_t uptimeSec,
                       bool hasImport, double importKwh,
                       bool hasExport, double exportKwh,
                       bool hasPower, double powerW);

    bool shouldHourlyPersist(uint32_t uptimeSec) const;
    bool isDirty() const { return dirty_; }

    const HistorySlot* slots() const { return slots_; } // [0] oldest, [95] newest
    uint32_t lastBucketEpoch() const { return lastBucketEpoch_; }
    uint32_t sequence() const { return sequence_; }

private:
    void advanceBuckets(uint32_t deltaBuckets);
    void flushActiveBucketToSlot();
    uint32_t sectorAddress(uint8_t sectorIdx) const {
        return sectorIdx == 0 ? FLASH_HISTORY_SECTOR_0 : FLASH_HISTORY_SECTOR_1;
    }
    bool readValidRecord(uint32_t addr, HistoryRecord& out) const;

    IBlockStorage& storage_;
    HistorySlot slots_[HISTORY_SLOTS];
    uint32_t sequence_;
    uint32_t lastBucketEpoch_;
    uint8_t activeSector_;
    uint8_t nextSlotInSector_;
    bool hasPersisted_;
    bool dirty_;
    uint32_t lastPersistUptimeSec_;

    // Active 15-min accumulator
    bool hasActiveBucket_;
    uint32_t activeBucketKey_;
    bool activeHasImportBase_;
    double activeImportStartKwh_;
    double activeImportLastKwh_;
    bool activeHasExportBase_;
    double activeExportStartKwh_;
    double activeExportLastKwh_;
    double activePowerSumW_;
    uint32_t activePowerSamples_;
};

} // namespace lumiwatt

#endif // LUMIWATT_CORE_HISTORY_H
