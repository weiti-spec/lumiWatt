#ifndef LUMIWATT_HAL_WIFI_MANAGER_H
#define LUMIWATT_HAL_WIFI_MANAGER_H

#include "core/config.h"
#include "core/ring_logger.h"
#include <DNSServer.h>
#include <stdint.h>

namespace lumiwatt {

constexpr uint32_t WIFI_CONNECT_TIMEOUT_MS = 60000UL;
constexpr uint32_t WIFI_RETRY_INTERVAL_MS = 120000UL;

class WifiManager {
public:
    explicit WifiManager(RingLogger& logger);

    void begin(const ConfigData& cfg, uint32_t nowMs);
    void loop(const ConfigData& cfg, uint32_t nowMs, uint32_t utcEpoch, uint32_t uptimeSec);

    bool isConnected() const;
    bool isApActive() const { return apActive_; }
    int32_t rssi() const;
    void ipString(char* out, size_t outSize) const;
    void apIpString(char* out, size_t outSize) const;

private:
    void startSta(const ConfigData& cfg, uint32_t nowMs);
    void startAp(const ConfigData& cfg, uint32_t utcEpoch, uint32_t uptimeSec);
    void stopAp();
    void startMdns(const ConfigData& cfg);

    RingLogger& logger_;
    DNSServer dns_;
    bool apActive_;
    bool mdnsStarted_;
    bool ntpStarted_;
    bool tryingSta_;
    uint32_t staStartMs_;
    uint32_t lastRetryMs_;
};

} // namespace lumiwatt

#endif // LUMIWATT_HAL_WIFI_MANAGER_H
