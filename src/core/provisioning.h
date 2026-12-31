#ifndef LUMIWATT_CORE_PROVISIONING_H
#define LUMIWATT_CORE_PROVISIONING_H

#include <stddef.h>
#include <stdint.h>

namespace lumiwatt {

constexpr const char PROVISIONING_MAGIC[16] = {
    'L', 'U', 'M', 'I', 'W', 'A', 'T', 'T',
    '_', 'W', 'I', 'F', 'I', '_', 'V', '2'
};

struct __attribute__((packed)) ProvisioningBlock {
    char     magic[16];      // "LUMIWATT_WIFI_V2"
    char     ssid[33];       // max. 32 chars + '\0'
    char     password[65];   // max. 64 chars + '\0'
    char     deviceName[33]; // optional, max. 32 chars + '\0'
    uint8_t  wifiStaticIp;   // 0 = DHCP, 1 = Static IP
    uint8_t  ip[4];          // IPv4 address
    uint8_t  gateway[4];     // IPv4 gateway
    uint8_t  subnet[4];      // IPv4 subnet mask
    uint8_t  dns[4];         // IPv4 DNS (0.0.0.0 = fallback to gateway)
    uint32_t crc32;          // IEEE 802.3 CRC32 over all preceding fields
};

static_assert(sizeof(ProvisioningBlock) == 168, "ProvisioningBlock must be 168 bytes");

bool validateProvisioningBlock(const ProvisioningBlock& blk);
uint32_t computeProvisioningCrc(const ProvisioningBlock& blk);

} // namespace lumiwatt

#endif // LUMIWATT_CORE_PROVISIONING_H
