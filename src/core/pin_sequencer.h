#ifndef LUMIWATT_CORE_PIN_SEQUENCER_H
#define LUMIWATT_CORE_PIN_SEQUENCER_H

#include "core/error_codes.h"
#include "core/meter_profiles.h"
#include <stdint.h>

namespace lumiwatt {

struct PinStepOutput {
    bool ledChanged = false;
    bool ledOn = false;
    bool finished = false;
};

class PinSequencer {
public:
    PinSequencer();

    ErrorCode start(const char pin[4],
                    const PinTiming& timing,
                    bool enableInf,
                    bool disablePin,
                    uint8_t infMenuSteps,
                    uint32_t nowMs);
    void reset();
    bool isActive() const { return state_ != State::Idle; }
    PinStepOutput step(uint32_t nowMs);

private:
    enum class State : uint8_t {
        Idle = 0,
        WakeOn,
        WakeOff,
        DigitOn,
        DigitOff,
        InterDigit,
        InfMenuOn,
        InfMenuOff,
        InfConfirmOn,
        InfConfirmOff,
        PinMenuOn,
        PinMenuOff,
        PinConfirmOn,
        Done
    };

    void wipePin();

    State     state_;
    PinTiming timing_;
    uint8_t   digits_[4];
    bool      enableInf_;
    bool      disablePin_;
    uint8_t   wakeLeft_;
    uint8_t   digitIdx_;
    uint8_t   pulsesLeft_;
    uint8_t   infMenuLeft_;
    uint8_t   pinMenuLeft_;
    uint32_t  nextMs_;
};

} // namespace lumiwatt

#endif // LUMIWATT_CORE_PIN_SEQUENCER_H
