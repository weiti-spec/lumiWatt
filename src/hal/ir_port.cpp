#include "hal/ir_port.h"

#include <Arduino.h>
#include <string.h>

namespace lumiwatt {

static SerialConfig resolveSerialConfig(uint8_t dataBits, char parity, uint8_t stopBits) {
    if (dataBits == 7 && parity == 'E' && stopBits == 1) {
        return SERIAL_7E1;
    }
    if (dataBits == 8 && parity == 'E' && stopBits == 1) {
        return SERIAL_8E1;
    }
    return SERIAL_8N1;
}

IrPort::IrPort(RingLogger& logger)
    : logger_(logger),
      profile_(findMeterProfile("auto_sml")),
      useD0_(false),
      txInvert_(true),
      baudrate_(9600),
      dataBits_(8),
      parity_('N'),
      stopBits_(1),
      lastD0PullMs_(0),
      rawCapturing_(false),
      rawEndMs_(0),
      rawLen_(0),
      pinState_(PinState::Idle),
      pinEnableInf_(false),
      pinWakeLeft_(0),
      pinDigitIdx_(0),
      pinPulsesLeft_(0),
      pinNextMs_(0) {
    memset(rawBuf_, 0, sizeof(rawBuf_));
    memset(pinDigits_, 0, sizeof(pinDigits_));
}

void IrPort::begin(const ConfigData& cfg) {
    profile_ = findMeterProfile(cfg.meterProfileId);
    txInvert_ = (cfg.irTxInvert != 0);

    if (strcmp(cfg.meterProfileId, "custom") == 0) {
        useD0_ = (cfg.customProtocol == static_cast<uint8_t>(MeterProtocol::D0));
        baudrate_ = cfg.customBaud;
        dataBits_ = useD0_ ? 7 : 8;
        parity_ = useD0_ ? 'E' : 'N';
        stopBits_ = 1;
        sml_.setObisCodes(cfg.obisImport, cfg.obisExport, cfg.obisPower);
        d0_.setObisCodes(cfg.obisImport, cfg.obisExport, cfg.obisPower);
    } else {
        useD0_ = (profile_->protocol == MeterProtocol::D0);
        baudrate_ = profile_->baudrate;
        dataBits_ = profile_->dataBits;
        parity_ = profile_->parity;
        stopBits_ = profile_->stopBits;
        sml_.setObisCodes(profile_->obisImport, profile_->obisExport, profile_->obisPower);
        d0_.setObisCodes(profile_->obisImport, profile_->obisExport, profile_->obisPower);
    }

    sml_.reset();
    d0_.reset();
    openUart();
    lastD0PullMs_ = 0;
}

void IrPort::openUart() {
    Serial.setDebugOutput(false);
    Serial.end();
    Serial.begin(baudrate_, resolveSerialConfig(dataBits_, parity_, stopBits_));
    Serial.setDebugOutput(false);
}

void IrPort::setTxLed(bool on) {
    const uint8_t level = txInvert_ ? (on ? LOW : HIGH) : (on ? HIGH : LOW);
    digitalWrite(1, level); // GPIO1 = UART0 TX = IR LED
}

void IrPort::startRawCapture(uint32_t nowMs, uint32_t durationMs) {
    rawLen_ = 0;
    rawEndMs_ = nowMs + durationMs;
    rawCapturing_ = true;
}

ErrorCode IrPort::startPinSend(const char pin[4], bool enableInf, uint32_t nowMs) {
    if (pinState_ != PinState::Idle) {
        return ErrorCode::PinBusy;
    }
    if (!pin) {
        return ErrorCode::PinInvalid;
    }
    for (int i = 0; i < 4; ++i) {
        if (pin[i] < '0' || pin[i] > '9') {
            memset(pinDigits_, 0, sizeof(pinDigits_));
            return ErrorCode::PinInvalid;
        }
        pinDigits_[i] = static_cast<uint8_t>(pin[i] - '0');
    }
    pinEnableInf_ = enableInf;
    pinWakeLeft_ = profile_->pinTiming.wakePulses > 0 ? profile_->pinTiming.wakePulses : 1;
    pinDigitIdx_ = 0;
    pinPulsesLeft_ = 0;

    Serial.end();
    pinMode(1, OUTPUT);
    setTxLed(false);

    pinState_ = PinState::WakeOn;
    pinNextMs_ = nowMs + 50;
    return ErrorCode::Ok;
}

void IrPort::stepPinBlinker(uint32_t nowMs, uint32_t utcEpoch, uint32_t uptimeSec) {
    if (pinState_ == PinState::Idle || static_cast<int32_t>(nowMs - pinNextMs_) < 0) {
        return;
    }
    const PinTiming& pt = profile_->pinTiming;

    switch (pinState_) {
        case PinState::WakeOn:
            setTxLed(true);
            pinNextMs_ = nowMs + pt.wakeMs;
            pinState_ = PinState::WakeOff;
            break;

        case PinState::WakeOff:
            setTxLed(false);
            if (pinWakeLeft_ > 1) {
                --pinWakeLeft_;
                pinNextMs_ = nowMs + pt.interPulseMs;
                pinState_ = PinState::WakeOn;
            } else {
                pinDigitIdx_ = 0;
                pinPulsesLeft_ = pinDigits_[0];
                pinNextMs_ = nowMs + pt.interDigitMs;
                pinState_ = (pinPulsesLeft_ > 0) ? PinState::DigitOn : PinState::InterDigit;
            }
            break;

        case PinState::DigitOn:
            setTxLed(true);
            pinNextMs_ = nowMs + pt.shortPulseMs;
            pinState_ = PinState::DigitOff;
            break;

        case PinState::DigitOff:
            setTxLed(false);
            if (pinPulsesLeft_ > 1) {
                --pinPulsesLeft_;
                pinNextMs_ = nowMs + pt.interPulseMs;
                pinState_ = PinState::DigitOn;
            } else {
                pinNextMs_ = nowMs + pt.interDigitMs;
                pinState_ = PinState::InterDigit;
            }
            break;

        case PinState::InterDigit:
            ++pinDigitIdx_;
            if (pinDigitIdx_ < 4) {
                pinPulsesLeft_ = pinDigits_[pinDigitIdx_];
                if (pinPulsesLeft_ > 0) {
                    setTxLed(true);
                    pinNextMs_ = nowMs + pt.shortPulseMs;
                    pinState_ = PinState::DigitOff;
                } else {
                    pinNextMs_ = nowMs + pt.interDigitMs;
                }
            } else if (pinEnableInf_) {
                pinState_ = PinState::InfOn;
                pinNextMs_ = nowMs + pt.interDigitMs;
            } else {
                pinState_ = PinState::Done;
                pinNextMs_ = nowMs + 100;
            }
            break;

        case PinState::InfOn:
            setTxLed(true);
            pinNextMs_ = nowMs + pt.infConfirmMs;
            pinState_ = PinState::Done;
            break;

        case PinState::Done:
            setTxLed(false);
            // Wipe PIN from RAM immediately (ADR-0001 Least Privilege)
            memset(pinDigits_, 0, sizeof(pinDigits_));
            openUart();
            pinState_ = PinState::Idle;
            logger_.log(LogLevel::Info, LogModule::Pin, utcEpoch, uptimeSec, "pin.send_done");
            break;

        case PinState::Idle:
            break;
    }
}

void IrPort::loop(uint32_t nowMs, uint32_t utcEpoch, uint32_t uptimeSec) {
    if (pinState_ != PinState::Idle) {
        stepPinBlinker(nowMs, utcEpoch, uptimeSec);
        return;
    }

    if (rawCapturing_ && static_cast<int32_t>(nowMs - rawEndMs_) >= 0) {
        rawCapturing_ = false;
    }

    if (useD0_ && profile_->pullSequence && (lastD0PullMs_ == 0 || (nowMs - lastD0PullMs_) >= 10000UL)) {
        lastD0PullMs_ = nowMs;
        Serial.write(profile_->pullSequence);
    }

    uint16_t budget = 128;
    while (Serial.available() > 0 && budget-- > 0) {
        const uint8_t b = static_cast<uint8_t>(Serial.read());
        if (rawCapturing_ && rawLen_ < IR_RAW_CAPTURE_MAX) {
            rawBuf_[rawLen_++] = b;
        }
        if (useD0_) {
            d0_.feedByte(b, nowMs);
        } else {
            sml_.feedByte(b, nowMs);
        }
    }
}

const MeterReading& IrPort::reading() const {
    return useD0_ ? d0_.reading() : sml_.reading();
}

} // namespace lumiwatt
