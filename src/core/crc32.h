#ifndef LUMIWATT_CORE_CRC32_H
#define LUMIWATT_CORE_CRC32_H

#include <stddef.h>
#include <stdint.h>

namespace lumiwatt {

// Standard IEEE 802.3 CRC-32 (poly 0xEDB88320 reflected, init 0xFFFFFFFF, xorout 0xFFFFFFFF)
uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t len);
uint32_t crc32Calc(const uint8_t* data, size_t len);

// SML 1.04 CRC-16/X-25 (poly 0x8408 reflected, init 0xFFFF, xorout 0xFFFF)
uint16_t crc16X25Calc(const uint8_t* data, size_t len);

// Hex helpers
bool isValidSha256Hex(const char* str);
void bytesToHexLower(const uint8_t* bytes, size_t len, char* out, size_t outSize);
bool equalsIgnoreCaseAscii(const char* a, const char* b);

} // namespace lumiwatt

#endif // LUMIWATT_CORE_CRC32_H
