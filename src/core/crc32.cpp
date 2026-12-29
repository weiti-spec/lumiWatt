#include "core/crc32.h"

namespace lumiwatt {

uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len) {
    if (!data || len == 0) {
        return crc;
    }
    uint32_t c = crc;
    for (size_t i = 0; i < len; ++i) {
        c ^= data[i];
        for (uint8_t b = 0; b < 8; ++b) {
            if (c & 1U) {
                c = (c >> 1) ^ 0xEDB88320UL;
            } else {
                c >>= 1;
            }
        }
    }
    return c;
}

uint32_t crc32Calc(const uint8_t* data, size_t len) {
    return crc32Update(0xFFFFFFFFUL, data, len) ^ 0xFFFFFFFFUL;
}

uint16_t crc16X25Calc(const uint8_t* data, size_t len) {
    uint16_t crc = 0xFFFFU;
    if (!data || len == 0) {
        return static_cast<uint16_t>(crc ^ 0xFFFFU);
    }
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (uint8_t b = 0; b < 8; ++b) {
            if (crc & 1U) {
                crc = static_cast<uint16_t>((crc >> 1) ^ 0x8408U);
            } else {
                crc = static_cast<uint16_t>(crc >> 1);
            }
        }
    }
    return static_cast<uint16_t>(crc ^ 0xFFFFU);
}

static bool isHexDigit(char ch) {
    return (ch >= '0' && ch <= '9') ||
           (ch >= 'a' && ch <= 'f') ||
           (ch >= 'A' && ch <= 'F');
}

static char toLowerAscii(char ch) {
    if (ch >= 'A' && ch <= 'Z') {
        return static_cast<char>(ch + ('a' - 'A'));
    }
    return ch;
}

bool isValidSha256Hex(const char* str) {
    if (!str) {
        return false;
    }
    size_t len = 0;
    while (str[len] != '\0') {
        if (len >= 64 || !isHexDigit(str[len])) {
            return false;
        }
        ++len;
    }
    return len == 64;
}

void bytesToHexLower(const uint8_t* bytes, size_t len, char* out, size_t outSize) {
    static const char kHex[] = "0123456789abcdef";
    if (!out || outSize == 0) {
        return;
    }
    size_t pos = 0;
    for (size_t i = 0; i < len && (pos + 2) < outSize; ++i) {
        out[pos++] = kHex[(bytes[i] >> 4) & 0x0FU];
        out[pos++] = kHex[bytes[i] & 0x0FU];
    }
    out[pos] = '\0';
}

bool equalsIgnoreCaseAscii(const char* a, const char* b) {
    if (!a || !b) {
        return false;
    }
    while (*a != '\0' && *b != '\0') {
        if (toLowerAscii(*a) != toLowerAscii(*b)) {
            return false;
        }
        ++a;
        ++b;
    }
    return *a == *b;
}

} // namespace lumiwatt
