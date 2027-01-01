#ifndef LUMIWATT_NET_WEB_SERVER_H
#define LUMIWATT_NET_WEB_SERVER_H

#include "core/config.h"
#include "core/ring_logger.h"
#include "hal/ir_port.h"
#include "hal/wifi_manager.h"
#include "net/mqtt_ha.h"
#include "net/ota_manager.h"
#include <ESP8266WebServer.h>

namespace lumiwatt {

using ConfigChangedCallback = void (*)(const ConfigData& cfg);

class WebServerApp {
public:
    WebServerApp(ConfigStore& config, RingLogger& logger,
                 IrPort& ir, WifiManager& wifi, MqttHaClient& mqtt, OtaManager& ota);

    void begin();
    void loop();
    void setConfigChangedCallback(ConfigChangedCallback cb) { onConfigChanged_ = cb; }

    bool pendingReboot() const { return pendingReboot_; }
    uint32_t getFallbackEpoch() const { return fallbackEpoch_; }

private:
    void registerRoutes();
    void sendJsonError(int httpCode, ErrorCode code);
    uint32_t currentUtcEpoch() const;

    bool isAuthorized() const;
    bool requireAuth();
    void issueAuthToken(char outToken[33]);
    void revokeToken(const char* token);
    void clearAuthTokens();

    void handleRoot();
    void handleAuthStatus();
    void handleAuthLogin();
    void handleAuthLogout();
    void handleStatus();
    void handleLogs();
    void handleIrRaw();
    void handleWifiScan();
    void handleGetConfig();
    void handlePostConfig();
    void handleHaConnect();
    void handlePinSend();
    void handleSystemTime();
    void handleOtaJson();
    void handleOtaUpload();
    void handleSystemReset();
    void handleNotFound();

    static constexpr size_t AUTH_MAX_TOKENS = 4;
    static constexpr uint8_t AUTH_MAX_FAILS = 5;
    static constexpr uint32_t AUTH_LOCKOUT_MS = 30000UL;

    ESP8266WebServer server_;
    ConfigStore& config_;
    RingLogger& logger_;
    IrPort& ir_;
    WifiManager& wifi_;
    MqttHaClient& mqtt_;
    OtaManager& ota_;
    ConfigChangedCallback onConfigChanged_;
    bool pendingReboot_;
    bool uploadOk_;
    uint32_t fallbackEpoch_;
    uint32_t fallbackSetUptimeSec_;
    char authTokens_[AUTH_MAX_TOKENS][33];
    uint8_t authTokenNext_;
    uint8_t authFailCount_;
    uint32_t authLockUntilMs_;
};

} // namespace lumiwatt

#endif // LUMIWATT_NET_WEB_SERVER_H
