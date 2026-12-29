#ifndef LUMIWATT_HAL_FLASH_STORAGE_H
#define LUMIWATT_HAL_FLASH_STORAGE_H

#include "core/storage_interface.h"

namespace lumiwatt {

class EspFlashStorage : public IBlockStorage {
public:
    bool read(uint32_t offset, uint8_t* buf, size_t len) override;
    bool write(uint32_t offset, const uint8_t* buf, size_t len) override;
    bool eraseSector(uint32_t offset) override;

private:
    static bool isRangeAllowed(uint32_t offset, size_t len);
};

} // namespace lumiwatt

#endif // LUMIWATT_HAL_FLASH_STORAGE_H
