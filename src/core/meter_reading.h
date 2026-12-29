#ifndef LUMIWATT_CORE_METER_READING_H
#define LUMIWATT_CORE_METER_READING_H

#include "core/error_codes.h"
#include <stdint.h>

namespace lumiwatt {

struct MeterReading {
    bool      hasImport = false;
    double    importKwh = 0.0;
    bool      importIsIntegerOnly = false;

    bool      hasExport = false;
    double    exportKwh = 0.0;

    bool      hasPower = false;
    double    powerW = 0.0;

    bool      pinOrInfLikelyInactive = false;
    uint32_t  lastFrameMs = 0;
    uint32_t  validFrames = 0;
    uint32_t  crcErrors = 0;
    uint32_t  parseErrors = 0;
    ErrorCode lastError = ErrorCode::Ok;
};

} // namespace lumiwatt

#endif // LUMIWATT_CORE_METER_READING_H
