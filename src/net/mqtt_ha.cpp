#include "net/mqtt_ha.h"

#include "core/time_utils.h"
#include <ArduinoJson.h>
#include <ESP8266WiFi.h>
#include <stdio.h>
#include <string.h>

#ifndef LUMIWATT_VERSION
#define LUMIWATT_VERSION "0.1.0"
#endif

namespace lumiwatt {

MqttHaClient::MqttHaClient(RingLogger& logger)
    : logger_(logger),
#if LUMIWATT_ENABLE_TLS
      tlsClient_(nullptr),
      caCert_(nullptr),
#endif
      mqtt_(plainClient_),
      discoveryPublished_(false),
      lastReconnectMs_(0),
      lastPublishMs_(0) {
    mqtt_.setBufferSize(768);
    mqtt_.setSocketTimeout(3);
}

MqttHaClient::~MqttHaClient() {
    releaseTls();
}

void MqttHaClient::releaseTls() {
    if (mqtt_.connected()) {
        mqtt_.disconnect();
    }
#if LUMIWATT_ENABLE_TLS
    if (tlsClient_) {
        delete tlsClient_;
        tlsClient_ = nullptr;
    }
    if (caCert_) {
        delete caCert_;
        caCert_ = nullptr;
    }
#endif
    mqtt_.setClient(plainClient_);
}

void MqttHaClient::reconfigure(const ConfigData& cfg) {
    releaseTls();
    discoveryPublished_ = false;
    lastReconnectMs_ = 0;
    lastPublishMs_ = 0;
    if (cfg.mqttEnabled && cfg.mqttHost[0] != '\0') {
        mqtt_.setServer(cfg.mqttHost, cfg.mqttPort);
    }
}

bool MqttHaClient::ensureClient(const ConfigData& cfg) {
    if (!cfg.mqttTlsEnabled) {
#if LUMIWATT_ENABLE_TLS
        if (tlsClient_) {
            releaseTls();
        }
#endif
        mqtt_.setClient(plainClient_);
        return true;
    }

#if LUMIWATT_ENABLE_TLS
    if (!tlsClient_) {
        tlsClient_ = new BearSSL::WiFiClientSecure();
        if (!tlsClient_) {
            return false;
        }
        // Reduced MFLN buffers to preserve ESP-01S heap.
        tlsClient_->setBufferSizes(1024, 512);
        if (cfg.mqttTlsInsecure) {
            tlsClient_->setInsecure();
        } else if (cfg.mqttTlsFingerprint[0] != '\0') {
            tlsClient_->setFingerprint(cfg.mqttTlsFingerprint);
        } else if (cfg.mqttCaCert[0] != '\0') {
            caCert_ = new BearSSL::X509List(cfg.mqttCaCert);
            if (caCert_) {
                tlsClient_->setTrustAnchors(caCert_);
            }
        }
        mqtt_.setClient(*tlsClient_);
    }
    return true;
#else
    return false;
#endif
}

void MqttHaClient::getNodeId(char* out, size_t outSize) const {
    ConfigData dummy{};
    buildNodeId(dummy, out, outSize);
}

void MqttHaClient::buildNodeId(const ConfigData& cfg, char* out, size_t outSize) const {
    uint8_t mac[6] = {0};
    WiFi.macAddress(mac);
    snprintf(out, outSize, "lumiwatt_%02x%02x%02x", mac[3], mac[4], mac[5]);
    (void)cfg;
}

void MqttHaClient::publishHaDiscovery(const ConfigData& cfg) {
    if (!cfg.haDiscoveryEnabled || discoveryPublished_) {
        return;
    }
    char nodeId[24];
    buildNodeId(cfg, nodeId, sizeof(nodeId));

    struct SensorDef {
        const char* id;
        const char* name;
        const char* valTpl;
        const char* devClass;
        const char* stateClass;
        const char* unit;
    };
    const SensorDef sensors[] = {
        {"power",  "Power",  "{{ value_json.powerW }}",    "power",  "measurement",      "W"},
        {"import", "Import", "{{ value_json.importKwh }}", "energy", "total_increasing", "kWh"},
        {"export", "Export", "{{ value_json.exportKwh }}", "energy", "total_increasing", "kWh"}
    };

    char stateTopic[96];
    char availTopic[96];
    snprintf(stateTopic, sizeof(stateTopic), "%s/state", cfg.mqttBaseTopic);
    snprintf(availTopic, sizeof(availTopic), "%s/status", cfg.mqttBaseTopic);

    for (size_t i = 0; i < 3; ++i) {
        if (i == 2 && cfg.hideExportInUi) {
            continue;
        }
        JsonDocument doc;
        doc["name"] = sensors[i].name;
        char uniq[48];
        snprintf(uniq, sizeof(uniq), "%s_%s", nodeId, sensors[i].id);
        doc["unique_id"] = uniq;
        doc["state_topic"] = stateTopic;
        doc["availability_topic"] = availTopic;
        doc["value_template"] = sensors[i].valTpl;
        doc["device_class"] = sensors[i].devClass;
        doc["state_class"] = sensors[i].stateClass;
        doc["unit_of_measurement"] = sensors[i].unit;

        JsonObject dev = doc["device"].to<JsonObject>();
        JsonArray ids = dev["identifiers"].to<JsonArray>();
        ids.add(nodeId);
        dev["name"] = cfg.deviceName;
        dev["manufacturer"] = "LumiWatt";
        dev["model"] = LUMIWATT_HW_MODEL " IR Reader";
        dev["sw_version"] = LUMIWATT_VERSION;

        char topic[128];
        snprintf(topic, sizeof(topic), "%s/sensor/%s/%s/config",
                 cfg.haDiscoveryPrefix, nodeId, sensors[i].id);
        char payload[640];
        const size_t n = serializeJson(doc, payload, sizeof(payload));
        if (n > 0) {
            mqtt_.publish(topic, reinterpret_cast<const uint8_t*>(payload), n, true);
        }
    }
    discoveryPublished_ = true;
}

void MqttHaClient::publishState(const ConfigData& cfg, const MeterReading& reading,
                                uint32_t utcEpoch, uint32_t uptimeSec, int32_t rssi) {
    JsonDocument doc;
    char tsBuf[24];
    if (formatUtcIso8601(utcEpoch, tsBuf, sizeof(tsBuf))) {
        doc["timestamp"] = tsBuf;
    } else {
        doc["timestamp"] = nullptr;
    }
    doc["uptimeSec"] = uptimeSec;
    doc["rssi"] = rssi;
    if (reading.hasPower) {
        doc["powerW"] = reading.powerW;
    } else {
        doc["powerW"] = nullptr;
    }
    if (reading.hasImport) {
        doc["importKwh"] = reading.importKwh;
    } else {
        doc["importKwh"] = nullptr;
    }
    if (reading.hasExport) {
        doc["exportKwh"] = reading.exportKwh;
    } else {
        doc["exportKwh"] = nullptr;
    }

    char topic[96];
    snprintf(topic, sizeof(topic), "%s/state", cfg.mqttBaseTopic);
    char payload[256];
    const size_t n = serializeJson(doc, payload, sizeof(payload));
    if (n > 0) {
        mqtt_.publish(topic, reinterpret_cast<const uint8_t*>(payload), n, cfg.mqttRetain != 0);
    }
}

bool MqttHaClient::isConnected() {
    return mqtt_.connected();
}

bool MqttHaClient::attemptConnect(const ConfigData& cfg, uint32_t utcEpoch, uint32_t uptimeSec) {
    if (!ensureClient(cfg)) {
        const char* err = (cfg.mqttTlsEnabled && !LUMIWATT_ENABLE_TLS)
            ? errorKey(ErrorCode::TlsUnsupported)
            : errorKey(ErrorCode::MqttConnectFailed);
        logger_.log(LogLevel::Error, LogModule::Mqtt, utcEpoch, uptimeSec, err);
        return false;
    }
    mqtt_.setServer(cfg.mqttHost, cfg.mqttPort);
    yield();

    char nodeId[24];
    buildNodeId(cfg, nodeId, sizeof(nodeId));
    char lwtTopic[96];
    snprintf(lwtTopic, sizeof(lwtTopic), "%s/status", cfg.mqttBaseTopic);

    const bool hasUser = cfg.mqttUser[0] != '\0';
    const bool ok = hasUser
        ? mqtt_.connect(nodeId, cfg.mqttUser, cfg.mqttPass, lwtTopic, 0, true, "offline")
        : mqtt_.connect(nodeId, lwtTopic, 0, true, "offline");
    if (ok) {
        mqtt_.publish(lwtTopic, "online", true);
        discoveryPublished_ = false;
        publishHaDiscovery(cfg);
        logger_.log(LogLevel::Info, LogModule::Mqtt, utcEpoch, uptimeSec, "mqtt.connected");
        return true;
    }
    logger_.log(LogLevel::Warn, LogModule::Mqtt, utcEpoch, uptimeSec, "mqtt.error.connect_failed");
    return false;
}

bool MqttHaClient::connectNow(const ConfigData& cfg, const MeterReading& reading,
                              uint32_t nowMs, uint32_t utcEpoch, uint32_t uptimeSec, int32_t rssi) {
    reconfigure(cfg);
    if (!cfg.mqttEnabled || cfg.mqttHost[0] == '\0' || WiFi.status() != WL_CONNECTED) {
        return false;
    }
    lastReconnectMs_ = nowMs;
    if (!attemptConnect(cfg, utcEpoch, uptimeSec)) {
        return false;
    }
    publishState(cfg, reading, utcEpoch, uptimeSec, rssi);
    lastPublishMs_ = nowMs;
    mqtt_.loop();
    return true;
}

void MqttHaClient::loop(const ConfigData& cfg, const MeterReading& reading,
                        uint32_t nowMs, uint32_t utcEpoch, uint32_t uptimeSec, int32_t rssi) {
    if (!cfg.mqttEnabled || cfg.mqttHost[0] == '\0' || WiFi.status() != WL_CONNECTED) {
        if (mqtt_.connected()) {
            mqtt_.disconnect();
        }
        return;
    }

    if (!mqtt_.connected()) {
        if (lastReconnectMs_ != 0 && (nowMs - lastReconnectMs_) < 15000UL) {
            return;
        }
        lastReconnectMs_ = nowMs;
        attemptConnect(cfg, utcEpoch, uptimeSec);
        return;
    }

    mqtt_.loop();
    const uint32_t intervalMs = static_cast<uint32_t>(cfg.mqttIntervalSec) * 1000UL;
    if (lastPublishMs_ == 0 || (nowMs - lastPublishMs_) >= intervalMs) {
        lastPublishMs_ = nowMs;
        publishHaDiscovery(cfg);
        publishState(cfg, reading, utcEpoch, uptimeSec, rssi);
    }
}

} // namespace lumiwatt
