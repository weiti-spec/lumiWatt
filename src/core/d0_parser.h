#ifndef LUMIWATT_CORE_D0_PARSER_H
#define LUMIWATT_CORE_D0_PARSER_H

#include "core/meter_reading.h"
#include <stddef.h>
#include <stdint.h>

namespace lumiwatt {

constexpr size_t D0_MAX_LINE_SIZE = 128;

class D0Parser {
public:
    D0Parser();

    void reset();
    void setObisCodes(const uint8_t importObis[6],
                      const uint8_t exportObis[6],
                      const uint8_t powerObis[6]);

    // Feed one ASCII byte from UART. Returns true when an OBIS value line was parsed.
    bool feedByte(uint8_t byte, uint32_t nowMs = 0);

    const MeterReading& reading() const { return reading_; }
    MeterReading& reading() { return reading_; }

private:
    bool parseLine(const char* line, uint32_t nowMs);

    char line_[D0_MAX_LINE_SIZE];
    size_t len_;
    uint8_t obisImport_[6];
    uint8_t obisExport_[6];
    uint8_t obisPower_[6];
    MeterReading reading_;
};

} // namespace lumiwatt

#endif // LUMIWATT_CORE_D0_PARSER_H
