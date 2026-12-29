#include "core/d0_parser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace lumiwatt {

D0Parser::D0Parser() : len_(0) {
    memset(line_, 0, sizeof(line_));
    obisImport_[0] = 1; obisImport_[1] = 0; obisImport_[2] = 1;  obisImport_[3] = 8; obisImport_[4] = 0; obisImport_[5] = 255;
    obisExport_[0] = 1; obisExport_[1] = 0; obisExport_[2] = 2;  obisExport_[3] = 8; obisExport_[4] = 0; obisExport_[5] = 255;
    obisPower_[0]  = 1; obisPower_[1]  = 0; obisPower_[2]  = 16; obisPower_[3]  = 7; obisPower_[4]  = 0; obisPower_[5]  = 255;
}

void D0Parser::reset() {
    len_ = 0;
    line_[0] = '\0';
}

void D0Parser::setObisCodes(const uint8_t importObis[6],
                            const uint8_t exportObis[6],
                            const uint8_t powerObis[6]) {
    if (importObis) memcpy(obisImport_, importObis, 6);
    if (exportObis) memcpy(obisExport_, exportObis, 6);
    if (powerObis) memcpy(obisPower_, powerObis, 6);
}

bool D0Parser::feedByte(uint8_t byte, uint32_t nowMs) {
    const char ch = static_cast<char>(byte & 0x7FU); // strip parity bit if 7E1
    if (ch == '\r' || ch == '\n') {
        if (len_ == 0) {
            return false;
        }
        line_[len_] = '\0';
        const bool ok = parseLine(line_, nowMs);
        len_ = 0;
        return ok;
    }
    if (len_ < D0_MAX_LINE_SIZE - 1) {
        line_[len_++] = ch;
    } else {
        len_ = 0;
        ++reading_.parseErrors;
        reading_.lastError = ErrorCode::D0Malformed;
    }
    return false;
}

bool D0Parser::parseLine(const char* line, uint32_t nowMs) {
    if (!line || line[0] == '\0' || line[0] == '/' || line[0] == '!') {
        return false;
    }
    const char* openParen = strchr(line, '(');
    if (!openParen) {
        return false;
    }
    const char* closeParen = strchr(openParen + 1, ')');
    if (!closeParen || closeParen <= openParen + 1) {
        return false;
    }

    char codeBuf[24];
    const size_t codeLen = static_cast<size_t>(openParen - line);
    if (codeLen == 0 || codeLen >= sizeof(codeBuf)) {
        return false;
    }
    memcpy(codeBuf, line, codeLen);
    codeBuf[codeLen] = '\0';

    char valBuf[32];
    const size_t valLen = static_cast<size_t>(closeParen - (openParen + 1));
    if (valLen == 0 || valLen >= sizeof(valBuf)) {
        return false;
    }
    memcpy(valBuf, openParen + 1, valLen);
    valBuf[valLen] = '\0';

    const char* star = strchr(valBuf, '*');
    const char* unit = star ? (star + 1) : "";
    char* endPtr = nullptr;
    const double val = strtod(valBuf, &endPtr);
    if (endPtr == valBuf) {
        return false;
    }

    char obisImportStr[24], obisExportStr[24], obisPowerStr[24];
    snprintf(obisImportStr, sizeof(obisImportStr), "%u.%u.%u", obisImport_[2], obisImport_[3], obisImport_[4]);
    snprintf(obisExportStr, sizeof(obisExportStr), "%u.%u.%u", obisExport_[2], obisExport_[3], obisExport_[4]);
    snprintf(obisPowerStr, sizeof(obisPowerStr), "%u.%u.%u", obisPower_[2], obisPower_[3], obisPower_[4]);

    const char* matchCode = strchr(codeBuf, ':');
    matchCode = matchCode ? (matchCode + 1) : codeBuf;

    bool matched = false;
    if (strncmp(matchCode, obisImportStr, strlen(obisImportStr)) == 0) {
        reading_.hasImport = true;
        reading_.importKwh = (strcmp(unit, "Wh") == 0) ? (val / 1000.0) : val;
        reading_.importIsIntegerOnly = (strchr(valBuf, '.') == nullptr);
        matched = true;
    } else if (strncmp(matchCode, obisExportStr, strlen(obisExportStr)) == 0) {
        reading_.hasExport = true;
        reading_.exportKwh = (strcmp(unit, "Wh") == 0) ? (val / 1000.0) : val;
        matched = true;
    } else if (strncmp(matchCode, obisPowerStr, strlen(obisPowerStr)) == 0 ||
               strncmp(matchCode, "1.7.0", 5) == 0) {
        reading_.hasPower = true;
        reading_.powerW = (strcmp(unit, "kW") == 0) ? (val * 1000.0) : val;
        matched = true;
    }

    if (matched) {
        reading_.lastFrameMs = nowMs;
        ++reading_.validFrames;
        reading_.lastError = ErrorCode::Ok;
    }
    return matched;
}

} // namespace lumiwatt
