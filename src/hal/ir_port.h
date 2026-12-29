#ifndef LUMIWATT_HAL_IR_PORT_H
#define LUMIWATT_HAL_IR_PORT_H

#include "core/config.h"
#include "core/d0_parser.h"
#include "core/meter_profiles.h"
#include "core/ring_logger.h"
#include "core/sml_parser.h"
#include <stddef.h>
#include <stdint.h>

namespace lumiwatt {

constexpr size_t IR_RAW_CAPTURE_MAX = 512;

class IrPort {
public:
    explicit IrPort(RingLogger& logger);

    void begin(const ConfigData& cfg);
    void loop(uint32_t nowMs, uint32_t utcEpoch, uint32_t uptimeSec);

    const MeterReading& reading() const;
    const MeterProfile* activeProfile() const { return profile_; }
    bool isD0Active() const { return useD0_; }

    // 5-second raw capture
    void startRawCapture(uint32_t nowMs, uint32_t durationMs = 5000);
    bool isRawCapturing() const { return rawCapturing_; }
    const uint8_t* rawBuffer() const { return rawBuf_; }
    size_t rawLength() const { return rawLen_; }

    // Non-blocking IR PIN blinker (4 ASCII digits, cleared from RAM immediately on finish)
    ErrorCode startPinSend(const char pin[4], bool enableInf, uint32_t nowMs);
    bool isPinBusy() const { return pinState_ != PinState::Idle; }

private:
    enum class PinState : uint8_t {
        Idle = 0,
        WakeOn,
        WakeOff,
        DigitOn,
        DigitOff,
        InterDigit,
        InfOn,
        Done
    };

    void openUart();
    void setTxLed(bool on);
    void stepPinBlinker(uint32_t nowMs, uint32_t utcEpoch, uint32_t uptimeSec);

    RingLogger& logger_;
    const MeterProfile* profile_;
    bool useD0_;
    bool txInvert_;
    uint32_t baudrate_;
    uint8_t dataBits_;
    char parity_;
    uint8_t stopBits_;
    uint32_t lastD0PullMs_;

    SmlParser sml_;
    D0Parser d0_;

    // Raw capture buffer
    bool rawCapturing_;
    uint32_t rawEndMs_;
    uint8_t rawBuf_[IR_RAW_CAPTURE_MAX];
    size_t rawLen_;

    // Non-blocking PIN state machine
    PinState pinState_;
    uint8_t pinDigits_[4];
    bool pinEnableInf_;
    uint8_t pinWakeLeft_;
    uint8_t pinDigitIdx_;
    uint8_t pinPulsesLeft_;
    uint32_t pinNextMs_;
};

} // namespace lumiwatt

#endif // LUMIWATT_HAL_IR_PORT_H
