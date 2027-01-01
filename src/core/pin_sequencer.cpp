#include "core/pin_sequencer.h"

#include <string.h>

namespace lumiwatt {

PinSequencer::PinSequencer()
    : state_(State::Idle),
      timing_{},
      digits_{0, 0, 0, 0},
      enableInf_(false),
      disablePin_(false),
      wakeLeft_(0),
      digitIdx_(0),
      pulsesLeft_(0),
      infMenuLeft_(0),
      pinMenuLeft_(0),
      nextMs_(0) {}

void PinSequencer::wipePin() {
    volatile uint8_t* p = digits_;
    for (size_t i = 0; i < sizeof(digits_); ++i) {
        p[i] = 0;
    }
}

void PinSequencer::reset() {
    wipePin();
    state_ = State::Idle;
    enableInf_ = false;
    disablePin_ = false;
    wakeLeft_ = 0;
    digitIdx_ = 0;
    pulsesLeft_ = 0;
    infMenuLeft_ = 0;
    pinMenuLeft_ = 0;
    nextMs_ = 0;
}

ErrorCode PinSequencer::start(const char pin[4],
                              const PinTiming& timing,
                              bool enableInf,
                              bool disablePin,
                              uint8_t infMenuSteps,
                              uint32_t nowMs) {
    if (state_ != State::Idle) {
        return ErrorCode::PinBusy;
    }
    if (!pin) {
        wipePin();
        return ErrorCode::PinInvalid;
    }
    for (size_t i = 0; i < 4; ++i) {
        if (pin[i] < '0' || pin[i] > '9') {
            wipePin();
            return ErrorCode::PinInvalid;
        }
        digits_[i] = static_cast<uint8_t>(pin[i] - '0');
    }

    timing_ = timing;
    enableInf_ = enableInf;
    disablePin_ = disablePin;
    wakeLeft_ = timing_.wakePulses > 0 ? timing_.wakePulses : 1U;
    digitIdx_ = 0;
    pulsesLeft_ = 0;
    infMenuLeft_ = infMenuSteps;
    pinMenuLeft_ = timing_.pinToggleSteps;
    state_ = State::WakeOn;
    nextMs_ = nowMs + 50UL;
    return ErrorCode::Ok;
}

PinStepOutput PinSequencer::step(uint32_t nowMs) {
    PinStepOutput out;
    if (state_ == State::Idle || static_cast<int32_t>(nowMs - nextMs_) < 0) {
        return out;
    }

    switch (state_) {
        case State::WakeOn:
            out.ledChanged = true;
            out.ledOn = true;
            nextMs_ = nowMs + timing_.wakeMs;
            state_ = State::WakeOff;
            break;

        case State::WakeOff:
            out.ledChanged = true;
            out.ledOn = false;
            if (wakeLeft_ > 1U) {
                --wakeLeft_;
                nextMs_ = nowMs + timing_.wakePauseMs;
                state_ = State::WakeOn;
            } else {
                digitIdx_ = 0;
                pulsesLeft_ = digits_[0];
                if (pulsesLeft_ > 0U) {
                    // Stay strictly below the 3s digit-accept timeout before incrementing digit 0.
                    nextMs_ = nowMs + timing_.interPulseMs;
                    state_ = State::DigitOn;
                } else {
                    // Wait > 3s so the meter accepts a leading 0.
                    nextMs_ = nowMs + timing_.interDigitMs;
                    state_ = State::InterDigit;
                }
            }
            break;

        case State::DigitOn:
            out.ledChanged = true;
            out.ledOn = true;
            nextMs_ = nowMs + timing_.shortPulseMs;
            state_ = State::DigitOff;
            break;

        case State::DigitOff:
            out.ledChanged = true;
            out.ledOn = false;
            if (pulsesLeft_ > 1U) {
                --pulsesLeft_;
                nextMs_ = nowMs + timing_.interPulseMs;
                state_ = State::DigitOn;
            } else {
                nextMs_ = nowMs + timing_.interDigitMs;
                state_ = State::InterDigit;
            }
            break;

        case State::InterDigit:
            ++digitIdx_;
            if (digitIdx_ < 4U) {
                pulsesLeft_ = digits_[digitIdx_];
                if (pulsesLeft_ > 0U) {
                    out.ledChanged = true;
                    out.ledOn = true;
                    nextMs_ = nowMs + timing_.shortPulseMs;
                    state_ = State::DigitOff;
                } else {
                    nextMs_ = nowMs + timing_.interDigitMs;
                }
            } else {
                // Wipe PIN from RAM immediately after the 4th digit is confirmed.
                wipePin();
                if (enableInf_) {
                    out.ledChanged = true;
                    out.ledOn = true;
                    if (infMenuLeft_ > 0U) {
                        nextMs_ = nowMs + timing_.shortPulseMs;
                        state_ = State::InfMenuOff;
                    } else {
                        nextMs_ = nowMs + timing_.infConfirmMs;
                        state_ = State::InfConfirmOff;
                    }
                } else {
                    nextMs_ = nowMs + 100UL;
                    state_ = State::Done;
                }
            }
            break;

        case State::InfMenuOn:
            out.ledChanged = true;
            out.ledOn = true;
            nextMs_ = nowMs + timing_.shortPulseMs;
            state_ = State::InfMenuOff;
            break;

        case State::InfMenuOff:
            out.ledChanged = true;
            out.ledOn = false;
            if (infMenuLeft_ > 1U) {
                --infMenuLeft_;
                nextMs_ = nowMs + timing_.interPulseMs;
                state_ = State::InfMenuOn;
            } else {
                infMenuLeft_ = 0;
                nextMs_ = nowMs + timing_.interPulseMs;
                state_ = State::InfConfirmOn;
            }
            break;

        case State::InfConfirmOn:
            out.ledChanged = true;
            out.ledOn = true;
            nextMs_ = nowMs + timing_.infConfirmMs;
            state_ = State::InfConfirmOff;
            break;

        case State::InfConfirmOff:
            out.ledChanged = true;
            out.ledOn = false;
            if (disablePin_) {
                nextMs_ = nowMs + timing_.interPulseMs + 600UL;
                state_ = (pinMenuLeft_ > 0U) ? State::PinMenuOn : State::PinConfirmOn;
            } else {
                nextMs_ = nowMs + 100UL;
                state_ = State::Done;
            }
            break;

        case State::PinMenuOn:
            out.ledChanged = true;
            out.ledOn = true;
            nextMs_ = nowMs + timing_.shortPulseMs;
            state_ = State::PinMenuOff;
            break;

        case State::PinMenuOff:
            out.ledChanged = true;
            out.ledOn = false;
            if (pinMenuLeft_ > 1U) {
                --pinMenuLeft_;
                nextMs_ = nowMs + timing_.interPulseMs;
                state_ = State::PinMenuOn;
            } else {
                pinMenuLeft_ = 0;
                nextMs_ = nowMs + timing_.interPulseMs;
                state_ = State::PinConfirmOn;
            }
            break;

        case State::PinConfirmOn:
            out.ledChanged = true;
            out.ledOn = true;
            nextMs_ = nowMs + timing_.infConfirmMs;
            state_ = State::Done;
            break;

        case State::Done:
            out.ledChanged = true;
            out.ledOn = false;
            out.finished = true;
            wipePin();
            state_ = State::Idle;
            break;

        case State::Idle:
            break;
    }

    return out;
}

} // namespace lumiwatt
