#ifndef LUMIWATT_NET_MQTT_HA_H
#define LUMIWATT_NET_MQTT_HA_H

#include "core/config.h"
#include "core/hardware.h"
#include "core/meter_reading.h"
#include "core/ring_logger.h"
#include <PubSubClient.h>
#include <WiFiClient.h>
#if LUMIWATT_ENABLE_TLS
#include <WiFiClientSecure.h>
#endif

namespace lumiwatt {

class MqttHaClient {
public:
    explicit MqttHaClient(RingLogger& logger);
    ~MqttHaClient();

    void reconfigure(const ConfigData& cfg);
    void loop(const ConfigData& cfg, const MeterReading& reading,
              uint32_t nowMs, uint32_t utcEpoch, uint32_t uptimeSec, int32_t rssi);
    bool connectNow(const ConfigData& cfg, const MeterReading& reading,
                    uint32_t nowMs, uint32_t utcEpoch, uint32_t uptimeSec, int32_t rssi);

    void getNodeId(char* out, size_t outSize) const;
    bool isDiscoveryPublished() const { return discoveryPublished_; }
    bool isConnected();
    ErrorCode lastError() const { return lastError_; }
    int lastRc() const { return lastRc_; }
#if LUMIWATT_ENABLE_TLS
    bool isTlsActive() const { return tlsClient_ != nullptr; }
#else
    bool isTlsActive() const { return false; }
#endif

private:
    void disconnectGracefully();
    void releaseTls();
    void onMessage(const char* topic, const uint8_t* payload, unsigned int length);
    bool ensureClient(const ConfigData& cfg);
    bool attemptConnect(const ConfigData& cfg, uint32_t utcEpoch, uint32_t uptimeSec);
    void buildNodeId(const ConfigData& cfg, char* out, size_t outSize) const;
    void publishHaDiscovery(const ConfigData& cfg);
    void publishState(const ConfigData& cfg, const MeterReading& reading,
                      uint32_t utcEpoch, uint32_t uptimeSec, int32_t rssi);

    RingLogger& logger_;
    WiFiClient plainClient_;
#if LUMIWATT_ENABLE_TLS
    BearSSL::WiFiClientSecure* tlsClient_;
    BearSSL::X509List* caCert_;
#endif
    PubSubClient mqtt_;
    bool discoveryPublished_;
    bool birthPending_;
    ErrorCode lastError_;
    int lastRc_;
    uint32_t lastReconnectMs_;
    uint32_t lastPublishMs_;
    char lastLwtTopic_[96];
    char birthTopic_[96];
};

} // namespace lumiwatt

#endif // LUMIWATT_NET_MQTT_HA_H
