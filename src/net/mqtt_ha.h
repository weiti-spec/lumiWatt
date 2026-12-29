#ifndef LUMIWATT_NET_MQTT_HA_H
#define LUMIWATT_NET_MQTT_HA_H

#include "core/config.h"
#include "core/meter_reading.h"
#include "core/ring_logger.h"
#include <PubSubClient.h>
#include <WiFiClient.h>
#include <WiFiClientSecure.h>

namespace lumiwatt {

class MqttHaClient {
public:
    explicit MqttHaClient(RingLogger& logger);
    ~MqttHaClient();

    void reconfigure(const ConfigData& cfg);
    void loop(const ConfigData& cfg, const MeterReading& reading,
              uint32_t nowMs, uint32_t utcEpoch, uint32_t uptimeSec, int32_t rssi);

    bool isConnected();
    bool isTlsActive() const { return tlsClient_ != nullptr; }

private:
    void releaseTls();
    bool ensureClient(const ConfigData& cfg);
    void buildNodeId(const ConfigData& cfg, char* out, size_t outSize) const;
    void publishHaDiscovery(const ConfigData& cfg);
    void publishState(const ConfigData& cfg, const MeterReading& reading,
                      uint32_t utcEpoch, uint32_t uptimeSec, int32_t rssi);

    RingLogger& logger_;
    WiFiClient plainClient_;
    BearSSL::WiFiClientSecure* tlsClient_;
    BearSSL::X509List* caCert_;
    PubSubClient mqtt_;
    bool discoveryPublished_;
    uint32_t lastReconnectMs_;
    uint32_t lastPublishMs_;
};

} // namespace lumiwatt

#endif // LUMIWATT_NET_MQTT_HA_H
