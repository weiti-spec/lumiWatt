#include "net/mqtt_ha.h"

#include "core/time_utils.h"
#include <ArduinoJson.h>
#include <ESP8266WiFi.h>
#include <memory>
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
      birthPending_(false),
      lastError_(ErrorCode::Ok),
      lastRc_(0),
      lastReconnectMs_(0),
      lastPublishMs_(0),
      lastLwtTopic_{0},
      birthTopic_{0} {
    mqtt_.setBufferSize(1024);
    mqtt_.setSocketTimeout(3);
    mqtt_.setCallback([this](char* topic, uint8_t* payload, unsigned int length) {
        this->onMessage(topic, payload, length);
    });
}

MqttHaClient::~MqttHaClient() {
    releaseTls();
}

void MqttHaClient::disconnectGracefully() {
    if (mqtt_.connected()) {
        if (lastLwtTopic_[0] != '\0') {
            mqtt_.publish(lastLwtTopic_, "offline", true);
            mqtt_.loop();
        }
        mqtt_.disconnect();
    }
}

void MqttHaClient::onMessage(const char* topic, const uint8_t* payload, unsigned int length) {
    if (birthTopic_[0] != '\0' && topic && strcmp(topic, birthTopic_) == 0 &&
        payload && length == 6 && memcmp(payload, "online", 6) == 0) {
        birthPending_ = true;
    }
}

void MqttHaClient::releaseTls() {
    disconnectGracefully();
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
    birthPending_ = false;
    lastError_ = ErrorCode::Ok;
    lastRc_ = 0;
    lastReconnectMs_ = 0;
    lastPublishMs_ = 0;
    birthTopic_[0] = '\0';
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
    if (!cfg.haDiscoveryEnabled || discoveryPublished_ || !mqtt_.connected()) {
        return;
    }
    char nodeId[24];
    buildNodeId(cfg, nodeId, sizeof(nodeId));

    uint32_t expireAfter = static_cast<uint32_t>(cfg.mqttIntervalSec) * 3UL;
    if (expireAfter < 60UL) expireAfter = 60UL;
    if (expireAfter > 10800UL) expireAfter = 10800UL;

    char configUrl[32] = "";
    if (WiFi.status() == WL_CONNECTED) {
        const IPAddress ip = WiFi.localIP();
        snprintf(configUrl, sizeof(configUrl), "http://%u.%u.%u.%u/", ip[0], ip[1], ip[2], ip[3]);
    }

    std::unique_ptr<char[]> payload(new char[896]);
    if (!payload) {
        return;
    }

    struct SensorDef {
        const char* id;
        const char* name;
        const char* valTpl;
        const char* devClass;
        const char* stateClass;
        const char* unit;
        uint8_t precision;
        bool diagnostic;
    };
    const SensorDef sensors[] = {
        {"power",  "Power",      "{{ value_json.powerW if value_json.powerW is number else none }}",       "power",           "measurement",      "W",   0, false},
        {"import", "Import",     "{{ value_json.importKwh if value_json.importKwh is number else none }}", "energy",          "total_increasing", "kWh", 3, false},
        {"export", "Export",     "{{ value_json.exportKwh if value_json.exportKwh is number else none }}", "energy",          "total_increasing", "kWh", 3, false},
        {"rssi",   "Wi-Fi RSSI", "{{ value_json.rssi if value_json.rssi is number else none }}",           "signal_strength", "measurement",      "dBm", 0, true}
    };

    char stateTopic[96];
    char availTopic[96];
    snprintf(stateTopic, sizeof(stateTopic), "%s/state", cfg.mqttBaseTopic);
    snprintf(availTopic, sizeof(availTopic), "%s/status", cfg.mqttBaseTopic);

    bool allOk = true;
    for (size_t i = 0; i < 4; ++i) {
        char topic[128];
        snprintf(topic, sizeof(topic), "%s/sensor/%s/%s/config",
                 cfg.haDiscoveryPrefix, nodeId, sensors[i].id);

        if (i == 2 && cfg.hideExportInUi != 0) {
            if (!mqtt_.publish(topic, "", true)) {
                allOk = false;
            }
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
        doc["suggested_display_precision"] = sensors[i].precision;
        doc["expire_after"] = expireAfter;
        if (sensors[i].diagnostic) {
            doc["entity_category"] = "diagnostic";
        }

        JsonObject dev = doc["device"].to<JsonObject>();
        JsonArray ids = dev["identifiers"].to<JsonArray>();
        ids.add(nodeId);
        dev["name"] = cfg.deviceName;
        dev["manufacturer"] = "LumiWatt";
        dev["model"] = LUMIWATT_HW_MODEL " IR Reader";
        dev["sw_version"] = LUMIWATT_VERSION;
        if (configUrl[0] != '\0') {
            dev["configuration_url"] = configUrl;
        }

        const size_t n = serializeJson(doc, payload.get(), 896);
        if (n == 0 || n >= 896 ||
            !mqtt_.publish(topic, reinterpret_cast<const uint8_t*>(payload.get()), n, true)) {
            allOk = false;
        }
    }
    discoveryPublished_ = allOk;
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
    }
    if (reading.hasImport) {
        doc["importKwh"] = reading.importKwh;
    }
    if (reading.hasExport) {
        doc["exportKwh"] = reading.exportKwh;
    }

    char topic[96];
    snprintf(topic, sizeof(topic), "%s/state", cfg.mqttBaseTopic);
    char payload[256];
    const size_t n = serializeJson(doc, payload, sizeof(payload));
    if (n > 0 && n < sizeof(payload)) {
        const bool retain = (cfg.mqttRetain != 0) && (reading.validFrames > 0);
        mqtt_.publish(topic, reinterpret_cast<const uint8_t*>(payload), n, retain);
    }
}

bool MqttHaClient::isConnected() {
    return mqtt_.connected();
}

bool MqttHaClient::attemptConnect(const ConfigData& cfg, uint32_t utcEpoch, uint32_t uptimeSec) {
    if (!ensureClient(cfg)) {
        lastRc_ = -2;
        lastError_ = (cfg.mqttTlsEnabled && !LUMIWATT_ENABLE_TLS)
            ? ErrorCode::TlsUnsupported
            : ErrorCode::MqttConnectFailed;
        logger_.log(LogLevel::Error, LogModule::Mqtt, utcEpoch, uptimeSec, errorKey(lastError_));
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
        lastRc_ = 0;
        lastError_ = ErrorCode::Ok;
        snprintf(lastLwtTopic_, sizeof(lastLwtTopic_), "%s", lwtTopic);
        mqtt_.publish(lwtTopic, "online", true);
        if (cfg.haDiscoveryEnabled && cfg.haDiscoveryPrefix[0] != '\0') {
            snprintf(birthTopic_, sizeof(birthTopic_), "%s/status", cfg.haDiscoveryPrefix);
            mqtt_.subscribe(birthTopic_);
        } else {
            birthTopic_[0] = '\0';
        }
        discoveryPublished_ = false;
        publishHaDiscovery(cfg);
        logger_.log(LogLevel::Info, LogModule::Mqtt, utcEpoch, uptimeSec, "mqtt.connected");
        return true;
    }
    lastRc_ = mqtt_.state();
    lastError_ = mapMqttRcToError(lastRc_);
    logger_.log(LogLevel::Warn, LogModule::Mqtt, utcEpoch, uptimeSec, errorKey(lastError_));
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
        disconnectGracefully();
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
    if (birthPending_) {
        birthPending_ = false;
        discoveryPublished_ = false;
        if (lastLwtTopic_[0] != '\0') {
            mqtt_.publish(lastLwtTopic_, "online", true);
        }
        publishHaDiscovery(cfg);
        publishState(cfg, reading, utcEpoch, uptimeSec, rssi);
        lastPublishMs_ = nowMs;
        return;
    }

    const uint32_t intervalMs = static_cast<uint32_t>(cfg.mqttIntervalSec) * 1000UL;
    if (lastPublishMs_ == 0 || (nowMs - lastPublishMs_) >= intervalMs) {
        lastPublishMs_ = nowMs;
        publishHaDiscovery(cfg);
        publishState(cfg, reading, utcEpoch, uptimeSec, rssi);
    }
}

} // namespace lumiwatt
