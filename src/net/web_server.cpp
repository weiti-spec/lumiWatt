#include "net/web_server.h"

#include "core/hardware.h"
#include "core/time_utils.h"
#include "web/generated/web_assets.h"
#include <ArduinoJson.h>
#include <ESP8266WiFi.h>
#if LUMIWATT_ENABLE_OTA
#include <Updater.h>
#endif
#include <memory>
#include <stdio.h>
#include <string.h>
#include <time.h>

#ifndef LUMIWATT_VERSION
#define LUMIWATT_VERSION "0.1.0"
#endif

#ifndef LUMIWATT_LANG
#define LUMIWATT_LANG "en"
#endif

namespace lumiwatt {

static bool parseIp4(const char* str, uint8_t out[4]) {
    if (!str || str[0] == '\0') return false;
    unsigned a = 0, b = 0, c = 0, d = 0;
    if (sscanf(str, "%u.%u.%u.%u", &a, &b, &c, &d) != 4) return false;
    if (a > 255 || b > 255 || c > 255 || d > 255) return false;
    out[0] = static_cast<uint8_t>(a);
    out[1] = static_cast<uint8_t>(b);
    out[2] = static_cast<uint8_t>(c);
    out[3] = static_cast<uint8_t>(d);
    return true;
}

static bool parseObis(const char* str, uint8_t out[6]) {
    if (!str || str[0] == '\0') return false;
    unsigned a = 0, b = 0, c = 0, d = 0, e = 0, f = 0;
    if (sscanf(str, "%u.%u.%u.%u.%u.%u", &a, &b, &c, &d, &e, &f) != 6) return false;
    if (a > 255 || b > 255 || c > 255 || d > 255 || e > 255 || f > 255) return false;
    out[0] = static_cast<uint8_t>(a);
    out[1] = static_cast<uint8_t>(b);
    out[2] = static_cast<uint8_t>(c);
    out[3] = static_cast<uint8_t>(d);
    out[4] = static_cast<uint8_t>(e);
    out[5] = static_cast<uint8_t>(f);
    return true;
}

WebServerApp::WebServerApp(ConfigStore& config, RingLogger& logger,
                           IrPort& ir, WifiManager& wifi, MqttHaClient& mqtt, OtaManager& ota)
    : server_(80),
      config_(config),
      logger_(logger),
      ir_(ir),
      wifi_(wifi),
      mqtt_(mqtt),
      ota_(ota),
      onConfigChanged_(nullptr),
      pendingReboot_(false),
      uploadOk_(false),
      fallbackEpoch_(0),
      fallbackSetUptimeSec_(0),
      authTokenNext_(0),
      authFailCount_(0),
      authLockUntilMs_(0) {
    memset(authTokens_, 0, sizeof(authTokens_));
}

void WebServerApp::begin() {
    server_.collectHeaders("If-None-Match", "X-LumiWatt-Token");
    registerRoutes();
    server_.begin();
}

void WebServerApp::loop() {
    server_.handleClient();
}

uint32_t WebServerApp::currentUtcEpoch() const {
    const time_t now = time(nullptr);
    if (now >= static_cast<time_t>(MIN_VALID_UTC_EPOCH)) {
        return static_cast<uint32_t>(now);
    }
    if (fallbackEpoch_ >= MIN_VALID_UTC_EPOCH) {
        return fallbackEpoch_ + (millis() / 1000UL - fallbackSetUptimeSec_);
    }
    return 0;
}

void WebServerApp::sendJsonError(int httpCode, ErrorCode code) {
    char buf[96];
    snprintf(buf, sizeof(buf), "{\"ok\":false,\"errorKey\":\"%s\"}", errorKey(code));
    server_.send(httpCode, "application/json", buf);
}

bool WebServerApp::isAuthorized() const {
    if (config_.data().webPinEnabled == 0) {
        return true;
    }
    if (!server_.hasHeader("X-LumiWatt-Token")) {
        return false;
    }
    String tok = server_.header("X-LumiWatt-Token");
    if (tok.length() != 32) {
        return false;
    }
    for (size_t i = 0; i < AUTH_MAX_TOKENS; ++i) {
        if (authTokens_[i][0] != '\0' && constantTimeStrEquals(tok.c_str(), authTokens_[i])) {
            return true;
        }
    }
    return false;
}

bool WebServerApp::requireAuth() {
    if (isAuthorized()) {
        return true;
    }
    sendJsonError(401, ErrorCode::AuthUnauthorized);
    return false;
}

void WebServerApp::issueAuthToken(char outToken[33]) {
    uint32_t r0 = ESP.random();
    uint32_t r1 = ESP.random();
    uint32_t r2 = ESP.random();
    uint32_t r3 = ESP.random();
    snprintf(outToken, 33, "%08lx%08lx%08lx%08lx",
             static_cast<unsigned long>(r0),
             static_cast<unsigned long>(r1),
             static_cast<unsigned long>(r2),
             static_cast<unsigned long>(r3));
    strlcpy(authTokens_[authTokenNext_], outToken, sizeof(authTokens_[0]));
    authTokenNext_ = static_cast<uint8_t>((authTokenNext_ + 1U) % AUTH_MAX_TOKENS);
}

void WebServerApp::revokeToken(const char* token) {
    if (!token || strlen(token) != 32) {
        return;
    }
    for (size_t i = 0; i < AUTH_MAX_TOKENS; ++i) {
        if (authTokens_[i][0] != '\0' && constantTimeStrEquals(token, authTokens_[i])) {
            memset(authTokens_[i], 0, sizeof(authTokens_[i]));
        }
    }
}

void WebServerApp::clearAuthTokens() {
    memset(authTokens_, 0, sizeof(authTokens_));
    authTokenNext_ = 0;
}

void WebServerApp::handleAuthStatus() {
    JsonDocument doc;
    doc["pinEnabled"] = (config_.data().webPinEnabled != 0);
    doc["authenticated"] = isAuthorized();
    doc["deviceName"] = config_.data().deviceName;
    String out;
    serializeJson(doc, out);
    server_.send(200, "application/json", out);
}

void WebServerApp::handleAuthLogin() {
    const ConfigData& cfg = config_.data();
    if (cfg.webPinEnabled == 0) {
        server_.send(200, "application/json", "{\"ok\":true,\"pinEnabled\":false}");
        return;
    }
    const uint32_t nowMs = millis();
    if (authLockUntilMs_ != 0 && static_cast<int32_t>(nowMs - authLockUntilMs_) < 0) {
        sendJsonError(429, ErrorCode::AuthLocked);
        return;
    }
    if (!server_.hasArg("plain")) {
        sendJsonError(400, ErrorCode::AuthInvalidPin);
        return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, server_.arg("plain"))) {
        sendJsonError(400, ErrorCode::AuthInvalidPin);
        return;
    }
    const char* pin = doc["pin"] | "";
    if (!constantTimeStrEquals(pin, cfg.webPin)) {
        ++authFailCount_;
        if (authFailCount_ >= AUTH_MAX_FAILS) {
            authLockUntilMs_ = nowMs + AUTH_LOCKOUT_MS;
            authFailCount_ = 0;
            logger_.log(LogLevel::Warn, LogModule::Web, currentUtcEpoch(), nowMs / 1000UL, "auth.locked");
            sendJsonError(429, ErrorCode::AuthLocked);
            return;
        }
        sendJsonError(401, ErrorCode::AuthInvalidPin);
        return;
    }
    authFailCount_ = 0;
    authLockUntilMs_ = 0;
    char tok[33];
    issueAuthToken(tok);
    logger_.log(LogLevel::Info, LogModule::Web, currentUtcEpoch(), nowMs / 1000UL, "auth.login_ok");
    char buf[80];
    snprintf(buf, sizeof(buf), "{\"ok\":true,\"token\":\"%s\"}", tok);
    server_.send(200, "application/json", buf);
}

void WebServerApp::handleAuthLogout() {
    if (server_.hasHeader("X-LumiWatt-Token")) {
        revokeToken(server_.header("X-LumiWatt-Token").c_str());
    }
    server_.send(200, "application/json", "{\"ok\":true}");
}

void WebServerApp::registerRoutes() {
    server_.on("/", HTTP_GET, [this]() { handleRoot(); });
    server_.on("/api/auth/status", HTTP_GET, [this]() { handleAuthStatus(); });
    server_.on("/api/auth/login", HTTP_POST, [this]() { handleAuthLogin(); });
    server_.on("/api/auth/logout", HTTP_POST, [this]() { handleAuthLogout(); });
    server_.on("/api/status", HTTP_GET, [this]() { handleStatus(); });
    server_.on("/api/logs", HTTP_GET, [this]() { handleLogs(); });
    server_.on("/api/debug/ir-raw", HTTP_GET, [this]() { handleIrRaw(); });
    server_.on("/api/wifi/scan", HTTP_GET, [this]() { handleWifiScan(); });
    server_.on("/api/config", HTTP_GET, [this]() { handleGetConfig(); });
    server_.on("/api/config", HTTP_POST, [this]() { handlePostConfig(); });
    server_.on("/api/ha/connect", HTTP_POST, [this]() { handleHaConnect(); });
    server_.on("/api/pin/send", HTTP_POST, [this]() { handlePinSend(); });
    server_.on("/api/system/time", HTTP_POST, [this]() { handleSystemTime(); });
    server_.on("/api/system/reset", HTTP_POST, [this]() { handleSystemReset(); });
    server_.on(
        "/api/system/ota", HTTP_POST,
        [this]() { handleOtaJson(); },
        [this]() { handleOtaUpload(); }
    );
    // Captive portal probe endpoints
    server_.on("/generate_204", HTTP_GET, [this]() { handleRoot(); });
    server_.on("/hotspot-detect.html", HTTP_GET, [this]() { handleRoot(); });
    server_.onNotFound([this]() { handleNotFound(); });
}

void WebServerApp::handleRoot() {
    if (server_.hasHeader("If-None-Match") && server_.header("If-None-Match") == WEB_ASSET_ETAG) {
        server_.send(304);
        return;
    }
    server_.sendHeader("Content-Encoding", "gzip");
    server_.sendHeader("ETag", WEB_ASSET_ETAG);
    server_.sendHeader("Cache-Control", "public, max-age=86400");
    server_.send_P(200, "text/html; charset=utf-8",
                   reinterpret_cast<const char*>(WEB_INDEX_GZ), WEB_INDEX_GZ_LEN);
}

void WebServerApp::handleStatus() {
    if (!requireAuth()) return;
    const ConfigData& cfg = config_.data();
    const MeterReading& r = ir_.reading();
    const uint32_t nowMs = millis();
    const uint32_t uptimeSec = nowMs / 1000UL;
    const uint32_t epoch = currentUtcEpoch();

    JsonDocument doc;
    doc["deviceName"] = cfg.deviceName;
    char nodeId[24];
    mqtt_.getNodeId(nodeId, sizeof(nodeId));
    doc["nodeId"] = nodeId;
    doc["webPinEnabled"] = (cfg.webPinEnabled != 0);
    doc["lang"] = LUMIWATT_LANG;
    doc["version"] = LUMIWATT_VERSION;
    doc["hardware"] = LUMIWATT_HW_MODEL;
    doc["flashKb"] = LUMIWATT_FLASH_SIZE_KB;
    JsonObject cap = doc["capabilities"].to<JsonObject>();
    cap["tls"] = (LUMIWATT_ENABLE_TLS != 0);
    cap["ota"] = (LUMIWATT_ENABLE_OTA != 0);
    cap["maxUploadBytes"] = LUMIWATT_ENABLE_OTA ? (ESP.getFreeSketchSpace() & 0xFFFFF000) : 0;
    char ts[24];
    if (formatUtcIso8601(epoch, ts, sizeof(ts))) {
        doc["timestamp"] = ts;
    } else {
        doc["timestamp"] = nullptr;
    }
    doc["uptimeSec"] = uptimeSec;
    doc["freeHeap"] = ESP.getFreeHeap();
    doc["hideExportInUi"] = (cfg.hideExportInUi != 0);

    JsonObject m = doc["meter"].to<JsonObject>();
    m["profile"] = cfg.meterProfileId;
    m["protocol"] = ir_.isD0Active() ? "d0" : "sml";
    m["validFrames"] = r.validFrames;
    m["crcErrors"] = r.crcErrors;
    m["parseErrors"] = r.parseErrors;
    m["ageSec"] = (r.validFrames > 0) ? static_cast<int32_t>((nowMs - r.lastFrameMs) / 1000UL) : -1;
    m["hasPower"] = r.hasPower;
    m["powerW"] = r.powerW;
    m["hasImport"] = r.hasImport;
    m["importKwh"] = r.importKwh;
    m["hasExport"] = r.hasExport;
    m["exportKwh"] = r.exportKwh;
    m["pinOrInfLikelyInactive"] = r.pinOrInfLikelyInactive;

    JsonObject p = doc["pin"].to<JsonObject>();
    p["state"] = ir_.pinStateName();
    p["result"] = ir_.pinResultName();

    JsonObject w = doc["wifi"].to<JsonObject>();
    char ipBuf[20], apIpBuf[20];
    wifi_.ipString(ipBuf, sizeof(ipBuf));
    wifi_.apIpString(apIpBuf, sizeof(apIpBuf));
    w["connected"] = wifi_.isConnected();
    w["ssid"] = cfg.wifiSsid;
    w["rssi"] = wifi_.rssi();
    w["ip"] = ipBuf;
    w["apActive"] = wifi_.isApActive();
    w["apIp"] = apIpBuf;

    JsonObject mq = doc["mqtt"].to<JsonObject>();
    mq["enabled"] = (cfg.mqttEnabled != 0);
    mq["connected"] = mqtt_.isConnected();
    mq["tls"] = mqtt_.isTlsActive();
    mq["intervalSec"] = cfg.mqttIntervalSec;
    mq["discoveryPublished"] = mqtt_.isDiscoveryPublished();
    mq["lastRc"] = mqtt_.lastRc();
    if (cfg.mqttEnabled && !mqtt_.isConnected() && mqtt_.lastError() != ErrorCode::Ok) {
        mq["lastErrorKey"] = errorKey(mqtt_.lastError());
    } else {
        mq["lastErrorKey"] = nullptr;
    }

    String out;
    serializeJson(doc, out);
    server_.send(200, "application/json", out);
}

void WebServerApp::handleLogs() {
    if (!requireAuth()) return;
    JsonDocument doc;
    doc["resetReason"] = ESP.getResetReason();
    JsonArray arr = doc["entries"].to<JsonArray>();
    const size_t n = logger_.count();
    for (size_t i = 0; i < n; ++i) {
        LogEntry e{};
        if (!logger_.getEntry(i, e)) continue;
        JsonObject o = arr.add<JsonObject>();
        char ts[24];
        if (formatUtcIso8601(e.utcEpoch, ts, sizeof(ts))) {
            o["timestamp"] = ts;
        } else {
            o["timestamp"] = nullptr;
        }
        o["uptimeSec"] = e.uptimeSec;
        o["level"] = logLevelName(e.level);
        o["levelNum"] = static_cast<uint8_t>(e.level);
        o["module"] = logModuleName(e.module);
        o["msg"] = e.msg;
    }
    String out;
    serializeJson(doc, out);
    server_.send(200, "application/json", out);
}

void WebServerApp::handleIrRaw() {
    if (!requireAuth()) return;
    if (server_.hasArg("start") && server_.arg("start") == "1") {
        ir_.startRawCapture(millis(), 5000);
        server_.send(200, "application/json", "{\"capturing\":true,\"bytes\":0}");
        return;
    }
    JsonDocument doc;
    doc["capturing"] = ir_.isRawCapturing();
    const size_t len = ir_.rawLength();
    doc["bytes"] = len;
    const uint8_t* raw = ir_.rawBuffer();

    String hex;
    hex.reserve(len * 3);
    String ascii;
    ascii.reserve(len);
    for (size_t i = 0; i < len; ++i) {
        char tmp[4];
        snprintf(tmp, sizeof(tmp), "%02X ", raw[i]);
        hex += tmp;
        ascii += (raw[i] >= 32 && raw[i] < 127) ? static_cast<char>(raw[i]) : '.';
    }
    doc["hex"] = hex;
    doc["ascii"] = ascii;
    String out;
    serializeJson(doc, out);
    server_.send(200, "application/json", out);
}

void WebServerApp::handleWifiScan() {
    if (!requireAuth()) return;
    const int n = WiFi.scanNetworks(false, false);
    JsonDocument doc;
    JsonArray arr = doc["networks"].to<JsonArray>();
    for (int i = 0; i < n && i < 15; ++i) {
        JsonObject o = arr.add<JsonObject>();
        o["ssid"] = WiFi.SSID(i);
        o["rssi"] = WiFi.RSSI(i);
    }
    WiFi.scanDelete();
    String out;
    serializeJson(doc, out);
    server_.send(200, "application/json", out);
}

void WebServerApp::handleGetConfig() {
    if (!requireAuth()) return;
    const ConfigData& c = config_.data();
    JsonDocument doc;
    doc["deviceName"] = c.deviceName;
    doc["webPinEnabled"] = (c.webPinEnabled != 0);
    doc["webPinIsDefault"] = (strcmp(c.webPin, DEFAULT_WEB_PIN) == 0);
    doc["wifiSsid"] = c.wifiSsid;
    // Never return plaintext secrets over GET /api/config (ADR-0001 Section 3).
    doc["wifiPassSet"] = (c.wifiPass[0] != '\0');
    doc["wifiStaticIp"] = (c.wifiStaticIp != 0);
    char ipBuf[20];
    snprintf(ipBuf, sizeof(ipBuf), "%u.%u.%u.%u", c.ip[0], c.ip[1], c.ip[2], c.ip[3]); doc["ip"] = ipBuf;
    snprintf(ipBuf, sizeof(ipBuf), "%u.%u.%u.%u", c.gateway[0], c.gateway[1], c.gateway[2], c.gateway[3]); doc["gateway"] = ipBuf;
    snprintf(ipBuf, sizeof(ipBuf), "%u.%u.%u.%u", c.subnet[0], c.subnet[1], c.subnet[2], c.subnet[3]); doc["subnet"] = ipBuf;
    snprintf(ipBuf, sizeof(ipBuf), "%u.%u.%u.%u", c.dns[0], c.dns[1], c.dns[2], c.dns[3]); doc["dns"] = ipBuf;
    doc["apSsid"] = c.apSsid;
    doc["apPassSet"] = (c.apPass[0] != '\0');
    doc["meterProfileId"] = c.meterProfileId;
    doc["hideExportInUi"] = (c.hideExportInUi != 0);
    doc["customProtocol"] = c.customProtocol;
    doc["customBaud"] = c.customBaud;
    char obis[28];
    snprintf(obis, sizeof(obis), "%u.%u.%u.%u.%u.%u", c.obisImport[0], c.obisImport[1], c.obisImport[2], c.obisImport[3], c.obisImport[4], c.obisImport[5]); doc["obisImport"] = obis;
    snprintf(obis, sizeof(obis), "%u.%u.%u.%u.%u.%u", c.obisExport[0], c.obisExport[1], c.obisExport[2], c.obisExport[3], c.obisExport[4], c.obisExport[5]); doc["obisExport"] = obis;
    snprintf(obis, sizeof(obis), "%u.%u.%u.%u.%u.%u", c.obisPower[0], c.obisPower[1], c.obisPower[2], c.obisPower[3], c.obisPower[4], c.obisPower[5]); doc["obisPower"] = obis;
    doc["irTxInvert"] = (c.irTxInvert != 0);
    doc["mqttEnabled"] = (c.mqttEnabled != 0);
    doc["mqttHost"] = c.mqttHost;
    doc["mqttPort"] = c.mqttPort;
    doc["mqttUser"] = c.mqttUser;
    doc["mqttPassSet"] = (c.mqttPass[0] != '\0');
    doc["mqttBaseTopic"] = c.mqttBaseTopic;
    doc["mqttIntervalSec"] = c.mqttIntervalSec;
    doc["mqttRetain"] = (c.mqttRetain != 0);
    doc["haDiscoveryEnabled"] = (c.haDiscoveryEnabled != 0);
    doc["haDiscoveryPrefix"] = c.haDiscoveryPrefix;
    doc["mqttTlsEnabled"] = (c.mqttTlsEnabled != 0);
    doc["mqttTlsInsecure"] = (c.mqttTlsInsecure != 0);
    doc["mqttTlsFingerprint"] = c.mqttTlsFingerprint;
    doc["mqttCaCert"] = c.mqttCaCert;
    doc["logLevel"] = c.logLevel;
    doc["syslogEnabled"] = (c.syslogEnabled != 0);
    doc["syslogHost"] = c.syslogHost;
    doc["syslogPort"] = c.syslogPort;
    doc["otaMode"] = c.otaMode;
    doc["otaTargetLang"] = c.otaTargetLang;
    String out;
    serializeJson(doc, out);
    server_.send(200, "application/json", out);
}

void WebServerApp::handlePostConfig() {
    if (!requireAuth()) return;
    if (!server_.hasArg("plain")) {
        sendJsonError(400, ErrorCode::InvalidArgument);
        return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, server_.arg("plain"))) {
        sendJsonError(400, ErrorCode::InvalidArgument);
        return;
    }

    // Transient heap allocation avoids 4 KB ESP8266 cont stack overflow and permanent BSS use.
    std::unique_ptr<ConfigData> nextPtr(new ConfigData(config_.data()));
    if (!nextPtr) {
        sendJsonError(500, ErrorCode::StorageIoFailed);
        return;
    }
    ConfigData& next = *nextPtr;
    if (doc["deviceName"].is<const char*>()) strlcpy(next.deviceName, doc["deviceName"], sizeof(next.deviceName));
    if (doc["wifiSsid"].is<const char*>()) {
        strlcpy(next.wifiSsid, doc["wifiSsid"], sizeof(next.wifiSsid));
        next.factoryReset = 0; // User manually configured Wi-Fi
    }
    if (doc["wifiPass"].is<const char*>() && strlen(doc["wifiPass"]) > 0) {
        strlcpy(next.wifiPass, doc["wifiPass"], sizeof(next.wifiPass));
    }
    if (doc["wifiStaticIp"].is<bool>()) next.wifiStaticIp = doc["wifiStaticIp"] ? 1 : 0;
    if (doc["ip"].is<const char*>()) parseIp4(doc["ip"], next.ip);
    if (doc["gateway"].is<const char*>()) parseIp4(doc["gateway"], next.gateway);
    if (doc["subnet"].is<const char*>()) parseIp4(doc["subnet"], next.subnet);
    if (doc["dns"].is<const char*>()) parseIp4(doc["dns"], next.dns);
    if (doc["apSsid"].is<const char*>()) strlcpy(next.apSsid, doc["apSsid"], sizeof(next.apSsid));
    if (doc["apPass"].is<const char*>() && strlen(doc["apPass"]) > 0) {
        strlcpy(next.apPass, doc["apPass"], sizeof(next.apPass));
    }
    if (doc["meterProfileId"].is<const char*>()) strlcpy(next.meterProfileId, doc["meterProfileId"], sizeof(next.meterProfileId));
    if (doc["hideExportInUi"].is<bool>()) next.hideExportInUi = doc["hideExportInUi"] ? 1 : 0;
    if (doc["customProtocol"].is<int>()) next.customProtocol = static_cast<uint8_t>(doc["customProtocol"].as<int>());
    if (doc["customBaud"].is<uint32_t>()) next.customBaud = doc["customBaud"].as<uint32_t>();
    if (doc["obisImport"].is<const char*>()) parseObis(doc["obisImport"], next.obisImport);
    if (doc["obisExport"].is<const char*>()) parseObis(doc["obisExport"], next.obisExport);
    if (doc["obisPower"].is<const char*>()) parseObis(doc["obisPower"], next.obisPower);
    if (doc["irTxInvert"].is<bool>()) next.irTxInvert = doc["irTxInvert"] ? 1 : 0;
    if (doc["mqttEnabled"].is<bool>()) next.mqttEnabled = doc["mqttEnabled"] ? 1 : 0;
    if (doc["mqttHost"].is<const char*>()) strlcpy(next.mqttHost, doc["mqttHost"], sizeof(next.mqttHost));
    if (doc["mqttPort"].is<int>()) next.mqttPort = static_cast<uint16_t>(doc["mqttPort"].as<int>());
    if (doc["mqttUser"].is<const char*>()) strlcpy(next.mqttUser, doc["mqttUser"], sizeof(next.mqttUser));
    if (doc["mqttPass"].is<const char*>() && strlen(doc["mqttPass"]) > 0) {
        strlcpy(next.mqttPass, doc["mqttPass"], sizeof(next.mqttPass));
    }
    if (doc["mqttBaseTopic"].is<const char*>()) strlcpy(next.mqttBaseTopic, doc["mqttBaseTopic"], sizeof(next.mqttBaseTopic));
    if (doc["mqttIntervalSec"].is<int>()) next.mqttIntervalSec = static_cast<uint16_t>(doc["mqttIntervalSec"].as<int>());
    if (doc["mqttRetain"].is<bool>()) next.mqttRetain = doc["mqttRetain"] ? 1 : 0;
    if (doc["haDiscoveryEnabled"].is<bool>()) next.haDiscoveryEnabled = doc["haDiscoveryEnabled"] ? 1 : 0;
    if (doc["haDiscoveryPrefix"].is<const char*>()) strlcpy(next.haDiscoveryPrefix, doc["haDiscoveryPrefix"], sizeof(next.haDiscoveryPrefix));
    if (doc["mqttTlsEnabled"].is<bool>()) next.mqttTlsEnabled = doc["mqttTlsEnabled"] ? 1 : 0;
    if (doc["mqttTlsInsecure"].is<bool>()) next.mqttTlsInsecure = doc["mqttTlsInsecure"] ? 1 : 0;
    if (doc["mqttTlsFingerprint"].is<const char*>()) strlcpy(next.mqttTlsFingerprint, doc["mqttTlsFingerprint"], sizeof(next.mqttTlsFingerprint));
    if (doc["mqttCaCert"].is<const char*>()) strlcpy(next.mqttCaCert, doc["mqttCaCert"], sizeof(next.mqttCaCert));
    if (doc["logLevel"].is<int>()) next.logLevel = static_cast<uint8_t>(doc["logLevel"].as<int>());
    if (doc["syslogEnabled"].is<bool>()) next.syslogEnabled = doc["syslogEnabled"] ? 1 : 0;
    if (doc["syslogHost"].is<const char*>()) strlcpy(next.syslogHost, doc["syslogHost"], sizeof(next.syslogHost));
    if (doc["syslogPort"].is<int>()) next.syslogPort = static_cast<uint16_t>(doc["syslogPort"].as<int>());
    if (doc["otaMode"].is<int>()) next.otaMode = static_cast<uint8_t>(doc["otaMode"].as<int>());
    if (doc["otaTargetLang"].is<const char*>()) strlcpy(next.otaTargetLang, doc["otaTargetLang"], sizeof(next.otaTargetLang));
    if (doc["webPinEnabled"].is<bool>()) next.webPinEnabled = doc["webPinEnabled"] ? 1 : 0;
    if (doc["webPin"].is<const char*>() && strlen(doc["webPin"]) > 0) {
        strlcpy(next.webPin, doc["webPin"], sizeof(next.webPin));
    }

    const ErrorCode valErr = validateConfig(next);
    if (valErr != ErrorCode::Ok) {
        sendJsonError(400, valErr);
        return;
    }
#if !LUMIWATT_ENABLE_TLS
    if (next.mqttTlsEnabled != 0) {
        sendJsonError(400, ErrorCode::TlsUnsupported);
        return;
    }
#endif

    const bool pinChanged = (next.webPinEnabled != config_.data().webPinEnabled) ||
                            (strcmp(next.webPin, config_.data().webPin) != 0);

    config_.data() = next;
    if (!config_.save()) {
        sendJsonError(500, ErrorCode::StorageIoFailed);
        return;
    }
    if (onConfigChanged_) {
        onConfigChanged_(config_.data());
    }
    logger_.log(LogLevel::Info, LogModule::Web, currentUtcEpoch(), millis() / 1000UL, "config.saved");
    if (next.webPinEnabled == 0) {
        clearAuthTokens();
        authFailCount_ = 0;
        authLockUntilMs_ = 0;
        server_.send(200, "application/json", "{\"ok\":true}");
    } else if (pinChanged) {
        clearAuthTokens();
        authFailCount_ = 0;
        authLockUntilMs_ = 0;
        char tok[33];
        issueAuthToken(tok);
        char buf[80];
        snprintf(buf, sizeof(buf), "{\"ok\":true,\"token\":\"%s\"}", tok);
        server_.send(200, "application/json", buf);
    } else {
        server_.send(200, "application/json", "{\"ok\":true}");
    }
}

void WebServerApp::handleHaConnect() {
    if (!requireAuth()) return;

    std::unique_ptr<ConfigData> nextPtr(new ConfigData(config_.data()));
    if (!nextPtr) {
        sendJsonError(500, ErrorCode::StorageIoFailed);
        return;
    }
    ConfigData& next = *nextPtr;

    if (server_.hasArg("plain") && server_.arg("plain").length() > 0) {
        JsonDocument doc;
        if (!deserializeJson(doc, server_.arg("plain"))) {
            if (doc["mqttHost"].is<const char*>() && strlen(doc["mqttHost"]) > 0) {
                strlcpy(next.mqttHost, doc["mqttHost"], sizeof(next.mqttHost));
            }
            if (doc["mqttPort"].is<int>() && doc["mqttPort"].as<int>() > 0) {
                next.mqttPort = static_cast<uint16_t>(doc["mqttPort"].as<int>());
            }
            if (doc["mqttUser"].is<const char*>()) {
                strlcpy(next.mqttUser, doc["mqttUser"], sizeof(next.mqttUser));
            }
            if (doc["mqttPass"].is<const char*>() && strlen(doc["mqttPass"]) > 0) {
                strlcpy(next.mqttPass, doc["mqttPass"], sizeof(next.mqttPass));
            }
            if (doc["mqttBaseTopic"].is<const char*>() && strlen(doc["mqttBaseTopic"]) > 0) {
                strlcpy(next.mqttBaseTopic, doc["mqttBaseTopic"], sizeof(next.mqttBaseTopic));
            }
            if (doc["mqttIntervalSec"].is<int>() && doc["mqttIntervalSec"].as<int>() > 0) {
                next.mqttIntervalSec = static_cast<uint16_t>(doc["mqttIntervalSec"].as<int>());
            }
            if (doc["mqttRetain"].is<bool>()) {
                next.mqttRetain = doc["mqttRetain"].as<bool>() ? 1 : 0;
            }
            if (doc["hideExportInUi"].is<bool>()) {
                next.hideExportInUi = doc["hideExportInUi"].as<bool>() ? 1 : 0;
            }
            if (doc["haDiscoveryPrefix"].is<const char*>() && strlen(doc["haDiscoveryPrefix"]) > 0) {
                strlcpy(next.haDiscoveryPrefix, doc["haDiscoveryPrefix"], sizeof(next.haDiscoveryPrefix));
            }
            if (doc["mqttTlsEnabled"].is<bool>()) {
                next.mqttTlsEnabled = doc["mqttTlsEnabled"].as<bool>() ? 1 : 0;
            }
            if (doc["mqttTlsInsecure"].is<bool>()) {
                next.mqttTlsInsecure = doc["mqttTlsInsecure"].as<bool>() ? 1 : 0;
            }
            if (doc["mqttTlsFingerprint"].is<const char*>()) {
                strlcpy(next.mqttTlsFingerprint, doc["mqttTlsFingerprint"], sizeof(next.mqttTlsFingerprint));
            }
            if (doc["mqttCaCert"].is<const char*>()) {
                strlcpy(next.mqttCaCert, doc["mqttCaCert"], sizeof(next.mqttCaCert));
            }
            next.haDiscoveryEnabled = doc["haDiscoveryEnabled"].is<bool>()
                ? (doc["haDiscoveryEnabled"].as<bool>() ? 1 : 0)
                : 1;
        } else {
            next.haDiscoveryEnabled = 1;
        }
    } else {
        next.haDiscoveryEnabled = 1;
    }

    next.mqttEnabled = 1;
    if (next.mqttHost[0] == '\0') {
        strlcpy(next.mqttHost, "homeassistant.local", sizeof(next.mqttHost));
    }
    if (next.mqttPort == 0) {
        next.mqttPort = 1883;
    }
    if (next.mqttBaseTopic[0] == '\0') {
        strlcpy(next.mqttBaseTopic, "lumiwatt", sizeof(next.mqttBaseTopic));
    }
    if (next.haDiscoveryPrefix[0] == '\0') {
        strlcpy(next.haDiscoveryPrefix, "homeassistant", sizeof(next.haDiscoveryPrefix));
    }

    const ErrorCode valErr = validateConfig(next);
    if (valErr != ErrorCode::Ok) {
        sendJsonError(400, valErr);
        return;
    }
#if !LUMIWATT_ENABLE_TLS
    if (next.mqttTlsEnabled != 0) {
        sendJsonError(400, ErrorCode::TlsUnsupported);
        return;
    }
#endif

    config_.data() = next;
    if (!config_.save()) {
        sendJsonError(500, ErrorCode::StorageIoFailed);
        return;
    }

    char nodeId[24];
    mqtt_.getNodeId(nodeId, sizeof(nodeId));
    const uint32_t nowMs = millis();
    const uint32_t uptimeSec = nowMs / 1000UL;
    const uint32_t epoch = currentUtcEpoch();

    bool connected = false;
    bool discovery = false;
    const char* errKey = nullptr;
    if (!wifi_.isConnected()) {
        errKey = errorKey(ErrorCode::WifiUnavailable);
    } else {
        connected = mqtt_.connectNow(config_.data(), ir_.reading(), nowMs, epoch, uptimeSec, wifi_.rssi());
        discovery = mqtt_.isDiscoveryPublished();
        if (!connected) {
            errKey = errorKey(mqtt_.lastError() != ErrorCode::Ok
                ? mqtt_.lastError()
                : ErrorCode::MqttConnectFailed);
        }
    }

    logger_.log(LogLevel::Info, LogModule::Mqtt, epoch, uptimeSec, "ha.one_click_connect");

    JsonDocument res;
    res["ok"] = true;
    res["connected"] = connected;
    res["discoveryPublished"] = discovery;
    res["haDiscoveryEnabled"] = (next.haDiscoveryEnabled != 0);
    res["mqttRc"] = mqtt_.lastRc();
    res["mqttHost"] = next.mqttHost;
    res["mqttPort"] = next.mqttPort;
    res["mqttBaseTopic"] = next.mqttBaseTopic;
    res["haDiscoveryPrefix"] = next.haDiscoveryPrefix;
    res["nodeId"] = nodeId;
    if (errKey) {
        res["errorKey"] = errKey;
    }
    String out;
    serializeJson(res, out);
    server_.send(200, "application/json", out);
}

void WebServerApp::handlePinSend() {
    if (!requireAuth()) return;
    if (!server_.hasArg("plain")) {
        sendJsonError(400, ErrorCode::PinInvalid);
        return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, server_.arg("plain"))) {
        sendJsonError(400, ErrorCode::PinInvalid);
        return;
    }
    const char* pin = doc["pin"] | "";
    if (strlen(pin) != 4) {
        sendJsonError(400, ErrorCode::PinInvalid);
        return;
    }
    const bool enableInf = doc["enableInf"] | true;
    const bool disablePin = doc["disablePin"] | false;
    const int rawSteps = doc["infSteps"] | 0;
    if (rawSteps < 0 || rawSteps > 20) {
        sendJsonError(400, ErrorCode::InvalidArgument);
        return;
    }
    const ErrorCode err = ir_.startPinSend(pin, enableInf, disablePin, static_cast<uint8_t>(rawSteps), millis());
    if (err != ErrorCode::Ok) {
        sendJsonError(err == ErrorCode::PinBusy ? 409 : 400, err);
        return;
    }
    logger_.log(LogLevel::Info, LogModule::Pin, currentUtcEpoch(), millis() / 1000UL, "pin.send_started");
    server_.send(200, "application/json", "{\"ok\":true}");
}

void WebServerApp::handleSystemTime() {
    if (!requireAuth()) return;
    if (!server_.hasArg("plain")) {
        sendJsonError(400, ErrorCode::InvalidArgument);
        return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, server_.arg("plain"))) {
        sendJsonError(400, ErrorCode::InvalidArgument);
        return;
    }
    const uint32_t epoch = doc["epoch"] | 0U;
    if (!isValidUtcEpoch(epoch)) {
        sendJsonError(400, ErrorCode::InvalidArgument);
        return;
    }
    // Only use browser time fallback when NTP hasn't synced yet.
    if (time(nullptr) < static_cast<time_t>(MIN_VALID_UTC_EPOCH)) {
        fallbackEpoch_ = epoch;
        fallbackSetUptimeSec_ = millis() / 1000UL;
    }
    server_.send(200, "application/json", "{\"ok\":true}");
}

void WebServerApp::handleOtaJson() {
    if (!requireAuth()) return;
#if !LUMIWATT_ENABLE_OTA
    sendJsonError(501, ErrorCode::OtaUnsupported);
    return;
#else
    if (server_.uri() == "/api/system/ota" && server_.method() == HTTP_POST && !server_.hasArg("plain")) {
        // Multipart upload completed
        if (uploadOk_) {
            pendingReboot_ = true;
            server_.send(200, "application/json", "{\"ok\":true,\"rebooting\":true}");
        } else {
            sendJsonError(400, ErrorCode::OtaTooLarge);
        }
        return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, server_.arg("plain"))) {
        sendJsonError(400, ErrorCode::InvalidArgument);
        return;
    }
    const char* action = doc["action"] | "";
    const char* targetLang = doc["targetLang"] | config_.data().otaTargetLang;
    const uint32_t epoch = currentUtcEpoch();
    const uint32_t uptime = millis() / 1000UL;

    if (strcmp(action, "check") == 0) {
        if (config_.data().mqttTlsEnabled != 0) {
            mqtt_.reconfigure(config_.data());
        }
        const ErrorCode err = ota_.checkManifest(targetLang, epoch, uptime);
        if (err != ErrorCode::Ok) {
            sendJsonError(502, err);
            return;
        }
        const OtaManifestInfo& m = ota_.manifest();
        JsonDocument res;
        res["ok"] = true;
        res["currentVersion"] = LUMIWATT_VERSION;
        res["latestVersion"] = m.latestVersion;
        res["releasedAt"] = m.releasedAt;
        res["updateAvailable"] = m.updateAvailable;
        res["targetLang"] = m.targetLang;
        res["notes"] = m.notes;
        String out;
        serializeJson(res, out);
        server_.send(200, "application/json", out);
        return;
    }
    if (strcmp(action, "install") == 0) {
        if (config_.data().mqttTlsEnabled != 0) {
            mqtt_.reconfigure(config_.data());
        }
        bool reboot = false;
        const ErrorCode err = ota_.installUpdate(targetLang, epoch, uptime, reboot);
        if (err != ErrorCode::Ok) {
            sendJsonError(500, err);
            return;
        }
        if (reboot) {
            pendingReboot_ = true;
        }
        server_.send(200, "application/json", "{\"ok\":true,\"rebooting\":true}");
        return;
    }
    sendJsonError(400, ErrorCode::InvalidArgument);
#endif
}

void WebServerApp::handleOtaUpload() {
#if !LUMIWATT_ENABLE_OTA
    uploadOk_ = false;
#else
    HTTPUpload& upload = server_.upload();
    if (upload.status == UPLOAD_FILE_START) {
        uploadOk_ = false;
        if (!isAuthorized()) {
            return;
        }
        if (Update.isRunning()) {
            Update.end(false);
        }
        const size_t maxSize = ESP.getFreeSketchSpace() & 0xFFFFF000;
        uploadOk_ = (maxSize > 0) && Update.begin(maxSize, U_FLASH);
    } else if (upload.status == UPLOAD_FILE_WRITE && uploadOk_) {
        if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
            Update.end(false);
            uploadOk_ = false;
        }
    } else if (upload.status == UPLOAD_FILE_END && uploadOk_) {
        uploadOk_ = Update.end(true);
    } else if (upload.status == UPLOAD_FILE_ABORTED) {
        if (Update.isRunning()) {
            Update.end(false);
        }
        uploadOk_ = false;
    }
#endif
}

void WebServerApp::handleSystemReset() {
    if (!requireAuth()) return;
    if (!server_.hasArg("plain")) {
        sendJsonError(400, ErrorCode::InvalidArgument);
        return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, server_.arg("plain"))) {
        sendJsonError(400, ErrorCode::InvalidArgument);
        return;
    }
    const char* action = doc["action"] | "";
    if (strcmp(action, "reboot") == 0) {
        pendingReboot_ = true;
        server_.send(200, "application/json", "{\"ok\":true}");
        return;
    }
    if (strcmp(action, "factory_reset") == 0) {
        if (!(doc["confirm"] | false)) {
            sendJsonError(400, ErrorCode::FactoryResetConfirmRequired);
            return;
        }
        config_.factoryReset();
        pendingReboot_ = true;
        server_.send(200, "application/json", "{\"ok\":true}");
        return;
    }
    sendJsonError(400, ErrorCode::InvalidArgument);
}

void WebServerApp::handleNotFound() {
    if (wifi_.isApActive()) {
        server_.sendHeader("Location", "http://192.168.4.1/", true);
        server_.send(302, "text/plain", "");
        return;
    }
    server_.send(404, "application/json", "{\"ok\":false,\"errorKey\":\"error.not_found\"}");
}

} // namespace lumiwatt
