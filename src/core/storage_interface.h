#ifndef LUMIWATT_CORE_STORAGE_INTERFACE_H
#define LUMIWATT_CORE_STORAGE_INTERFACE_H

#include "core/hardware.h"
#include <stddef.h>
#include <stdint.h>

namespace lumiwatt {

constexpr uint32_t LW_FLASH_SECTOR_SIZE = 4096UL;
#if LUMIWATT_FLASH_512K
constexpr uint32_t FLASH_CONFIG_SECTOR_0 = 0x077000UL;
constexpr uint32_t FLASH_CONFIG_SECTOR_1 = 0x078000UL;
constexpr uint32_t FLASH_HISTORY_SECTOR_0 = 0x079000UL;
constexpr uint32_t FLASH_HISTORY_SECTOR_1 = 0x07A000UL;
constexpr uint32_t FLASH_USER_DATA_START = 0x077000UL;
constexpr uint32_t FLASH_USER_DATA_END = 0x07B000UL; // exclusive
#else
constexpr uint32_t FLASH_CONFIG_SECTOR_0 = 0x0F7000UL;
constexpr uint32_t FLASH_CONFIG_SECTOR_1 = 0x0F8000UL;
constexpr uint32_t FLASH_HISTORY_SECTOR_0 = 0x0F9000UL;
constexpr uint32_t FLASH_HISTORY_SECTOR_1 = 0x0FA000UL;
constexpr uint32_t FLASH_USER_DATA_START = 0x0F7000UL;
constexpr uint32_t FLASH_USER_DATA_END = 0x0FB000UL; // exclusive
#endif

class IBlockStorage {
public:
    virtual ~IBlockStorage() = default;
    virtual uint32_t sectorSize() const { return LW_FLASH_SECTOR_SIZE; }
    virtual bool read(uint32_t offset, uint8_t* buf, size_t len) = 0;
    virtual bool write(uint32_t offset, const uint8_t* buf, size_t len) = 0;
    virtual bool eraseSector(uint32_t offset) = 0;
};

} // namespace lumiwatt

#endif // LUMIWATT_CORE_STORAGE_INTERFACE_H
