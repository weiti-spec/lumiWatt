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
      pinResult_(PinResult::None),
      pinVerifying_(false),
      pinExpectExtended_(false),
      pinVerifyStartMs_(0),
      pinVerifyStartFrames_(0) {
    memset(rawBuf_, 0, sizeof(rawBuf_));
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

ErrorCode IrPort::startPinSend(const char pin[4], bool enableInf, bool disablePin,
                                uint8_t infStepsOverride, uint32_t nowMs) {
    uint8_t steps = infStepsOverride;
    if (enableInf && steps == 0) {
        steps = reading().hasExport ? profile_->pinTiming.infMenuSteps2Dir
                                    : profile_->pinTiming.infMenuSteps1Dir;
    }

    const ErrorCode err = pinSeq_.start(pin, profile_->pinTiming, enableInf, disablePin, steps, nowMs);
    if (err != ErrorCode::Ok) {
        return err;
    }

    pinResult_ = PinResult::None;
    pinVerifying_ = false;
    pinExpectExtended_ = enableInf;

    Serial.end();
    pinMode(1, OUTPUT);
    setTxLed(false);
    return ErrorCode::Ok;
}

const char* IrPort::pinStateName() const {
    if (pinSeq_.isActive()) {
        return "sending";
    }
    if (pinVerifying_) {
        return "verifying";
    }
    return "idle";
}

const char* IrPort::pinResultName() const {
    switch (pinResult_) {
        case PinResult::Ok:     return "ok";
        case PinResult::Failed: return "failed";
        case PinResult::None:   return "none";
    }
    return "none";
}

void IrPort::loop(uint32_t nowMs, uint32_t utcEpoch, uint32_t uptimeSec) {
    if (pinSeq_.isActive()) {
        const PinStepOutput out = pinSeq_.step(nowMs);
        if (out.ledChanged) {
            setTxLed(out.ledOn);
        }
        if (out.finished) {
            setTxLed(false);
            openUart();
            logger_.log(LogLevel::Info, LogModule::Pin, utcEpoch, uptimeSec, "pin.send_done");
            if (pinExpectExtended_ && !useD0_) {
                pinVerifying_ = true;
                pinVerifyStartMs_ = nowMs;
                pinVerifyStartFrames_ = reading().validFrames;
            } else {
                pinResult_ = PinResult::Ok;
            }
        }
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

    if (pinVerifying_) {
        const MeterReading& r = reading();
        if (r.validFrames > pinVerifyStartFrames_ &&
            (r.hasPower || (r.hasImport && !r.importIsIntegerOnly))) {
            pinVerifying_ = false;
            pinResult_ = PinResult::Ok;
            logger_.log(LogLevel::Info, LogModule::Pin, utcEpoch, uptimeSec, "pin.verify_ok");
        } else if ((nowMs - pinVerifyStartMs_) >= 10000UL) {
            pinVerifying_ = false;
            pinResult_ = PinResult::Failed;
            logger_.log(LogLevel::Warn, LogModule::Pin, utcEpoch, uptimeSec, "pin.verify_failed");
        }
    }
}

const MeterReading& IrPort::reading() const {
    return useD0_ ? d0_.reading() : sml_.reading();
}

} // namespace lumiwatt
