#include "core/sml_parser.h"

#include "core/crc32.h"
#include <math.h>
#include <string.h>

namespace lumiwatt {

static const uint8_t kObisPowerFallback[6] = {1, 0, 1, 7, 0, 255};
static const uint8_t kSmlStartSeq[8] = {0x1B, 0x1B, 0x1B, 0x1B, 0x01, 0x01, 0x01, 0x01};

SmlParser::SmlParser()
    : state_(State::WaitStart),
      len_(0),
      escCount_(0),
      endIdx_(0) {
    memset(buf_, 0, sizeof(buf_));
    memset(endBytes_, 0, sizeof(endBytes_));
    obisImport_[0] = 1; obisImport_[1] = 0; obisImport_[2] = 1;  obisImport_[3] = 8; obisImport_[4] = 0; obisImport_[5] = 255;
    obisExport_[0] = 1; obisExport_[1] = 0; obisExport_[2] = 2;  obisExport_[3] = 8; obisExport_[4] = 0; obisExport_[5] = 255;
    obisPower_[0]  = 1; obisPower_[1]  = 0; obisPower_[2]  = 16; obisPower_[3]  = 7; obisPower_[4]  = 0; obisPower_[5]  = 255;
}

void SmlParser::reset() {
    state_ = State::WaitStart;
    len_ = 0;
    escCount_ = 0;
    endIdx_ = 0;
}

void SmlParser::setObisCodes(const uint8_t importObis[6],
                             const uint8_t exportObis[6],
                             const uint8_t powerObis[6]) {
    if (importObis) memcpy(obisImport_, importObis, 6);
    if (exportObis) memcpy(obisExport_, exportObis, 6);
    if (powerObis) memcpy(obisPower_, powerObis, 6);
}

bool SmlParser::feedByte(uint8_t byte, uint32_t nowMs) {
    switch (state_) {
        case State::WaitStart: {
            if (byte == kSmlStartSeq[escCount_]) {
                buf_[escCount_] = byte;
                ++escCount_;
                if (escCount_ == sizeof(kSmlStartSeq)) {
                    len_ = sizeof(kSmlStartSeq);
                    escCount_ = 0;
                    state_ = State::InFrame;
                }
            } else {
                escCount_ = (byte == 0x1B) ? 1 : 0;
                if (escCount_ == 1) {
                    buf_[0] = 0x1B;
                }
            }
            return false;
        }

        case State::InFrame: {
            if (len_ >= SML_MAX_FRAME_SIZE - 4) {
                ++reading_.parseErrors;
                reading_.lastError = ErrorCode::SmlFrameOverflow;
                reset();
                return false;
            }
            buf_[len_++] = byte;

            if (escCount_ < 4) {
                if (byte == 0x1B) {
                    ++escCount_;
                } else {
                    escCount_ = 0;
                }
            } else {
                // We just saw 4x 0x1B before this byte.
                if (byte == 0x1A) {
                    state_ = State::WaitEndInfo;
                    endIdx_ = 0;
                    escCount_ = 0;
                } else if (byte == 0x1B) {
                    // Track potential escaped 8x 0x1B sequence
                    ++escCount_;
                    if (escCount_ >= 8) {
                        escCount_ = 0;
                    }
                } else {
                    escCount_ = 0;
                }
            }

            if (byte == 0x01 && len_ > sizeof(kSmlStartSeq) &&
                memcmp(&buf_[len_ - sizeof(kSmlStartSeq)], kSmlStartSeq, sizeof(kSmlStartSeq)) == 0) {
                const bool escapedPrefix = (len_ >= 12) &&
                    buf_[len_ - 12] == 0x1B && buf_[len_ - 11] == 0x1B &&
                    buf_[len_ - 10] == 0x1B && buf_[len_ - 9] == 0x1B;
                if (!escapedPrefix) {
                    memcpy(buf_, kSmlStartSeq, sizeof(kSmlStartSeq));
                    len_ = sizeof(kSmlStartSeq);
                    escCount_ = 0;
                }
            }
            return false;
        }

        case State::WaitEndInfo: {
            if (len_ >= SML_MAX_FRAME_SIZE) {
                ++reading_.parseErrors;
                reading_.lastError = ErrorCode::SmlFrameOverflow;
                reset();
                return false;
            }
            buf_[len_++] = byte;
            endBytes_[endIdx_++] = byte;
            if (endIdx_ == 3) {
                const bool ok = verifyAndParseFrame(nowMs);
                reset();
                return ok;
            }
            return false;
        }
    }
    return false;
}

int64_t SmlParser::readSignedInt(const uint8_t* data, size_t len) {
    if (!data || len == 0 || len > 8) {
        return 0;
    }
    int64_t val = (data[0] & 0x80) ? -1 : 0;
    for (size_t i = 0; i < len; ++i) {
        val = (val << 8) | data[i];
    }
    return val;
}

uint64_t SmlParser::readUnsignedInt(const uint8_t* data, size_t len) {
    if (!data || len == 0 || len > 8) {
        return 0;
    }
    uint64_t val = 0;
    for (size_t i = 0; i < len; ++i) {
        val = (val << 8) | data[i];
    }
    return val;
}

double SmlParser::applyScaler(double rawVal, int8_t scaler) {
    return rawVal * pow(10.0, static_cast<double>(scaler));
}

bool SmlParser::obisMatches(const uint8_t* a, size_t aLen, const uint8_t target[6]) {
    if (!a || aLen != 6) {
        return false;
    }
    return memcmp(a, target, 6) == 0;
}

bool SmlParser::parseTlvValue(const uint8_t* buf, size_t len, size_t& pos,
                              uint8_t& outType, uint32_t& outDataStart, uint32_t& outDataLen) {
    if (pos >= len) {
        return false;
    }
    uint8_t tl = buf[pos++];
    if (tl == 0x00U) {
        // SML 1.04 EndOfSmlMsg marker (6th element of SML_Message LIST(6)).
        outType = 0;
        outDataStart = static_cast<uint32_t>(pos);
        outDataLen = 0;
        return true;
    }
    outType = static_cast<uint8_t>((tl >> 4) & 0x07U);
    uint32_t length = static_cast<uint32_t>(tl & 0x0FU);
    size_t tlBytes = 1;

    while (tl & 0x80U) {
        if (pos >= len || tlBytes >= 5) {
            return false;
        }
        tl = buf[pos++];
        ++tlBytes;
        length = (length << 4) | static_cast<uint32_t>(tl & 0x0FU);
    }

    if (outType == 7) {
        // List: length is item count, not byte count.
        outDataStart = static_cast<uint32_t>(pos);
        outDataLen = length;
        return true;
    }

    if (length < tlBytes) {
        return false;
    }
    const uint32_t payloadLen = length - static_cast<uint32_t>(tlBytes);
    if (pos + payloadLen > len) {
        return false;
    }
    outDataStart = static_cast<uint32_t>(pos);
    outDataLen = payloadLen;
    pos += payloadLen;
    return true;
}

bool SmlParser::skipListItems(const uint8_t* buf, size_t len, size_t& pos, uint32_t count, uint8_t depth) {
    if (depth > 8) {
        return false;
    }
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t st = 0;
        uint32_t sds = 0;
        uint32_t sdl = 0;
        if (!parseTlvValue(buf, len, pos, st, sds, sdl)) {
            return false;
        }
        if (st == 7 && !skipListItems(buf, len, pos, sdl, static_cast<uint8_t>(depth + 1U))) {
            return false;
        }
    }
    return true;
}

static bool isSmlListEntry(const uint8_t* buf, size_t len, size_t entryStart, uint32_t entryCount) {
    if (entryCount != 7 || entryStart >= len) {
        return false;
    }
    // First element must be an octet string of length 6 (OBIS code) -> TL byte 0x07
    return buf[entryStart] == 0x07;
}

bool SmlParser::parseListEntry(const uint8_t* buf, size_t len, size_t& pos,
                               bool& frameHasImport, double& frameImportKwh, bool& frameImportIntOnly,
                               bool& frameHasExport, double& frameExportKwh,
                               bool& frameHasPower, double& framePowerW,
                               bool& frameHasFallbackPower, double& frameFallbackPowerW) {
    uint8_t type = 0;
    uint32_t dStart = 0;
    uint32_t dLen = 0;

    // 0: objName (OBIS, 6 bytes)
    if (!parseTlvValue(buf, len, pos, type, dStart, dLen)) return false;
    if (type != 0 || dLen != 6) return false;
    const uint8_t* obis = &buf[dStart];

    // 1: status (optional)
    if (!parseTlvValue(buf, len, pos, type, dStart, dLen)) return false;
    if (type == 7) return false;

    // 2: valTime (optional, may be a nested list)
    if (!parseTlvValue(buf, len, pos, type, dStart, dLen)) return false;
    if (type == 7 && !skipListItems(buf, len, pos, dLen, 0)) return false;

    // 3: unit (optional uint)
    if (!parseTlvValue(buf, len, pos, type, dStart, dLen)) return false;
    if (type == 7) return false;
    uint64_t unit = (type == 6) ? readUnsignedInt(&buf[dStart], dLen) : 0;

    // 4: scaler (optional int8; must not be a list, preventing SML_GetList.Res misparse)
    if (!parseTlvValue(buf, len, pos, type, dStart, dLen)) return false;
    if (type == 7) return false;
    int8_t scaler = (type == 5 && dLen > 0) ? static_cast<int8_t>(readSignedInt(&buf[dStart], dLen)) : 0;

    // 5: value
    if (!parseTlvValue(buf, len, pos, type, dStart, dLen)) return false;
    if (type == 7 && !skipListItems(buf, len, pos, dLen, 0)) return false;
    bool hasNum = false;
    double rawVal = 0.0;
    if (type == 5 && dLen > 0 && dLen <= 8) {
        rawVal = static_cast<double>(readSignedInt(&buf[dStart], dLen));
        hasNum = true;
    } else if (type == 6 && dLen > 0 && dLen <= 8) {
        rawVal = static_cast<double>(readUnsignedInt(&buf[dStart], dLen));
        hasNum = true;
    }

    // 6: valueSignature (optional)
    if (!parseTlvValue(buf, len, pos, type, dStart, dLen)) return false;
    if (type == 7 && !skipListItems(buf, len, pos, dLen, 0)) return false;

    if (!hasNum) {
        return true;
    }

    const double scaled = applyScaler(rawVal, scaler);
    if (obisMatches(obis, 6, obisImport_)) {
        // Unit 30 = Wh (standard), convert to kWh.
        frameImportKwh = (unit == 30 || unit == 0) ? (scaled / 1000.0) : scaled;
        frameHasImport = true;
        frameImportIntOnly = (scaler >= 3); // 10^3 Wh = 1 kWh resolution -> PIN/InF likely inactive
    } else if (obisMatches(obis, 6, obisExport_)) {
        frameExportKwh = (unit == 30 || unit == 0) ? (scaled / 1000.0) : scaled;
        frameHasExport = true;
    } else if (obisMatches(obis, 6, obisPower_)) {
        framePowerW = scaled;
        frameHasPower = true;
    } else if (obisMatches(obis, 6, kObisPowerFallback)) {
        frameFallbackPowerW = scaled;
        frameHasFallbackPower = true;
    }
    return true;
}

bool SmlParser::scanList(const uint8_t* buf, size_t len, size_t& pos, uint8_t depth,
                         bool& frameHasImport, double& frameImportKwh, bool& frameImportIntOnly,
                         bool& frameHasExport, double& frameExportKwh,
                         bool& frameHasPower, double& framePowerW,
                         bool& frameHasFallbackPower, double& frameFallbackPowerW) {
    if (depth > 16 || pos >= len) {
        return false;
    }

    uint8_t type = 0;
    uint32_t dStart = 0;
    uint32_t dLen = 0;
    if (!parseTlvValue(buf, len, pos, type, dStart, dLen)) {
        return false;
    }

    if (type != 7) {
        return true;
    }

    if (isSmlListEntry(buf, len, pos, dLen)) {
        const size_t savedPos = pos;
        if (parseListEntry(buf, len, pos,
                           frameHasImport, frameImportKwh, frameImportIntOnly,
                           frameHasExport, frameExportKwh,
                           frameHasPower, framePowerW,
                           frameHasFallbackPower, frameFallbackPowerW)) {
            return true;
        }
        pos = savedPos;
    }

    for (uint32_t i = 0; i < dLen; ++i) {
        if (!scanList(buf, len, pos, static_cast<uint8_t>(depth + 1U),
                      frameHasImport, frameImportKwh, frameImportIntOnly,
                      frameHasExport, frameExportKwh,
                      frameHasPower, framePowerW,
                      frameHasFallbackPower, frameFallbackPowerW)) {
            return false;
        }
    }
    return true;
}

bool SmlParser::verifyAndParseFrame(uint32_t nowMs) {
    if (len_ < 16) {
        ++reading_.parseErrors;
        reading_.lastError = ErrorCode::SmlMalformed;
        return false;
    }

    // CRC-16/X-25 over everything except last 2 CRC bytes (little-endian in SML 1.04)
    const uint16_t calcCrc = crc16X25Calc(buf_, len_ - 2);
    const uint16_t recvCrc = static_cast<uint16_t>(
        static_cast<uint16_t>(buf_[len_ - 2]) |
        (static_cast<uint16_t>(buf_[len_ - 1]) << 8)
    );
    if (calcCrc != recvCrc) {
        ++reading_.crcErrors;
        reading_.lastError = ErrorCode::SmlCrcInvalid;
        return false;
    }

    // Unescape payload between start (8 bytes) and end (8 bytes)
    const uint8_t fillBytes = buf_[len_ - 3];
    const size_t rawPayloadStart = 8;
    const size_t rawPayloadEnd = len_ - 8;
    if (rawPayloadEnd <= rawPayloadStart || fillBytes > 3 || (rawPayloadEnd - rawPayloadStart) < fillBytes) {
        ++reading_.parseErrors;
        reading_.lastError = ErrorCode::SmlMalformed;
        return false;
    }

    uint8_t payload[SML_MAX_FRAME_SIZE];
    size_t pLen = 0;
    size_t i = rawPayloadStart;
    while (i < rawPayloadEnd) {
        if (i + 8 <= rawPayloadEnd &&
            buf_[i] == 0x1B && buf_[i + 1] == 0x1B && buf_[i + 2] == 0x1B && buf_[i + 3] == 0x1B &&
            buf_[i + 4] == 0x1B && buf_[i + 5] == 0x1B && buf_[i + 6] == 0x1B && buf_[i + 7] == 0x1B) {
            memcpy(&payload[pLen], &buf_[i], 4);
            pLen += 4;
            i += 8;
        } else {
            payload[pLen++] = buf_[i++];
        }
    }
    if (pLen < fillBytes) {
        ++reading_.parseErrors;
        reading_.lastError = ErrorCode::SmlMalformed;
        return false;
    }
    pLen -= fillBytes;

    bool frameHasImport = false, frameImportIntOnly = false;
    bool frameHasExport = false, frameHasPower = false, frameHasFallbackPower = false;
    double frameImportKwh = 0.0, frameExportKwh = 0.0, framePowerW = 0.0, frameFallbackPowerW = 0.0;

    size_t pos = 0;
    while (pos < pLen) {
        if (payload[pos] == 0x00) {
            // EndOfSmlMsg marker
            ++pos;
            continue;
        }
        if (!scanList(payload, pLen, pos, 0,
                      frameHasImport, frameImportKwh, frameImportIntOnly,
                      frameHasExport, frameExportKwh,
                      frameHasPower, framePowerW,
                      frameHasFallbackPower, frameFallbackPowerW)) {
            break;
        }
    }

    if (!frameHasImport && !frameHasExport && !frameHasPower && !frameHasFallbackPower) {
        ++reading_.parseErrors;
        reading_.lastError = ErrorCode::SmlMalformed;
        return false;
    }

    if (frameHasImport) {
        reading_.hasImport = true;
        reading_.importKwh = frameImportKwh;
        reading_.importIsIntegerOnly = frameImportIntOnly;
    }
    if (frameHasExport) {
        reading_.hasExport = true;
        reading_.exportKwh = frameExportKwh;
    }
    if (frameHasPower) {
        reading_.hasPower = true;
        reading_.powerW = framePowerW;
    } else if (frameHasFallbackPower) {
        reading_.hasPower = true;
        reading_.powerW = frameFallbackPowerW;
    }

    reading_.pinOrInfLikelyInactive =
        reading_.hasImport && reading_.importIsIntegerOnly && !frameHasPower && !frameHasFallbackPower;
    reading_.lastFrameMs = nowMs;
    ++reading_.validFrames;
    reading_.lastError = ErrorCode::Ok;
    return true;
}

} // namespace lumiwatt
