#ifndef LUMIWATT_CORE_SML_PARSER_H
#define LUMIWATT_CORE_SML_PARSER_H

#include "core/meter_reading.h"
#include <stddef.h>
#include <stdint.h>

namespace lumiwatt {

constexpr size_t SML_MAX_FRAME_SIZE = 1024;

class SmlParser {
public:
    SmlParser();

    void reset();
    void setObisCodes(const uint8_t importObis[6],
                      const uint8_t exportObis[6],
                      const uint8_t powerObis[6]);

    // Feed one byte from UART. Returns true when a complete, CRC-verified frame was decoded.
    bool feedByte(uint8_t byte, uint32_t nowMs = 0);

    const MeterReading& reading() const { return reading_; }
    MeterReading& reading() { return reading_; }

private:
    enum class State : uint8_t {
        WaitStart,
        InFrame,
        WaitEndInfo
    };

    bool verifyAndParseFrame(uint32_t nowMs);
    bool parseTlvValue(const uint8_t* buf, size_t len, size_t& pos,
                       uint8_t& outType, uint32_t& outDataStart, uint32_t& outDataLen);
    bool skipListItems(const uint8_t* buf, size_t len, size_t& pos, uint32_t count, uint8_t depth);
    bool parseListEntry(const uint8_t* buf, size_t len, size_t& pos,
                        bool& frameHasImport, double& frameImportKwh, bool& frameImportIntOnly,
                        bool& frameHasExport, double& frameExportKwh,
                        bool& frameHasPower, double& framePowerW, bool& frameHasFallbackPower, double& frameFallbackPowerW);
    bool scanList(const uint8_t* buf, size_t len, size_t& pos, uint8_t depth,
                  bool& frameHasImport, double& frameImportKwh, bool& frameImportIntOnly,
                  bool& frameHasExport, double& frameExportKwh,
                  bool& frameHasPower, double& framePowerW, bool& frameHasFallbackPower, double& frameFallbackPowerW);

    static int64_t readSignedInt(const uint8_t* data, size_t len);
    static uint64_t readUnsignedInt(const uint8_t* data, size_t len);
    static double applyScaler(double rawVal, int8_t scaler);
    static bool obisMatches(const uint8_t* a, size_t aLen, const uint8_t target[6]);

    State state_;
    uint8_t buf_[SML_MAX_FRAME_SIZE];
    size_t len_;
    uint8_t escCount_;
    uint8_t endBytes_[3]; // fill, crcLo, crcHi
    uint8_t endIdx_;

    uint8_t obisImport_[6];
    uint8_t obisExport_[6];
    uint8_t obisPower_[6];
    MeterReading reading_;
};

} // namespace lumiwatt

#endif // LUMIWATT_CORE_SML_PARSER_H
