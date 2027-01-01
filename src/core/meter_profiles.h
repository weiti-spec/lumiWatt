#ifndef LUMIWATT_CORE_METER_PROFILES_H
#define LUMIWATT_CORE_METER_PROFILES_H

#include "core/config.h"
#include <stddef.h>
#include <stdint.h>

namespace lumiwatt {

struct PinTiming {
    uint16_t wakeMs;
    uint16_t wakePauseMs;
    uint16_t shortPulseMs;
    uint16_t longPulseMs;
    uint16_t interPulseMs;
    uint16_t interDigitMs;
    uint16_t infConfirmMs;
    uint8_t  wakePulses;
    uint8_t  infMenuSteps1Dir;
    uint8_t  infMenuSteps2Dir;
    uint8_t  pinToggleSteps;
};

struct MeterProfile {
    const char*   id;
    const char*   nameKey;
    MeterProtocol protocol;
    uint32_t      baudrate;
    uint8_t       dataBits;   // 7 or 8
    char          parity;     // 'N' or 'E'
    uint8_t       stopBits;   // 1 or 2
    const char*   pullSequence; // nullptr for push meters
    uint8_t       obisImport[6];
    uint8_t       obisExport[6];
    uint8_t       obisPower[6];
    PinTiming     pinTiming;
    const char*   pinHintKey;
};

const MeterProfile* meterProfiles();
size_t meterProfileCount();
const MeterProfile* findMeterProfile(const char* id);

} // namespace lumiwatt

#endif // LUMIWATT_CORE_METER_PROFILES_H
