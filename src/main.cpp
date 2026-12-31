#include <Arduino.h>
#include <pgmspace.h>
#include <time.h>

#include "core/config.h"
#include "core/history.h"
#include "core/provisioning.h"
#include "core/ring_logger.h"
#include "core/time_utils.h"
#include "hal/flash_storage.h"
#include "hal/ir_port.h"
#include "hal/syslog_client.h"
#include "hal/wifi_manager.h"
#include "net/mqtt_ha.h"
#include "net/ota_manager.h"
#include "net/web_server.h"

// Embedded fixed Wi-Fi provisioning block patched by tools/patch_wifi.py / tools/wifi-patcher.html.
// Marked __attribute__((used)) and read via memcpy_P so the linker/LTO keeps it intact.
static const lumiwatt::ProvisioningBlock g_provisioningBlock PROGMEM __attribute__((used)) = {
    {'L','U','M','I','W','A','T','T','_','W','I','F','I','_','V','2'},
    {0},
    {0},
    {0},
    0,
    {0, 0, 0, 0},
    {0, 0, 0, 0},
    {255, 255, 255, 0},
    {0, 0, 0, 0},
    0x00000000UL
};

static lumiwatt::EspFlashStorage g_flash;
static lumiwatt::ConfigStore     g_config(g_flash);
static lumiwatt::HistoryStore    g_history(g_flash);
static lumiwatt::RingLogger      g_logger;
static lumiwatt::SyslogClient    g_syslog;
static lumiwatt::IrPort          g_ir(g_logger);
static lumiwatt::WifiManager     g_wifi(g_logger);
static lumiwatt::MqttHaClient    g_mqtt(g_logger);
static lumiwatt::OtaManager      g_ota(g_config, g_logger);
static lumiwatt::WebServerApp    g_web(g_config, g_history, g_logger, g_ir, g_wifi, g_mqtt, g_ota);

static bool g_quickBootCleared = false;
static uint32_t g_lastHistorySampleMs = 0;

static uint32_t currentUtcEpoch() {
    const time_t now = time(nullptr);
    if (now >= static_cast<time_t>(lumiwatt::MIN_VALID_UTC_EPOCH)) {
        return static_cast<uint32_t>(now);
    }
    return g_web.getFallbackEpoch();
}

static void syslogSink(const lumiwatt::LogEntry& entry, void*) {
    g_syslog.send(entry);
}

static void onConfigChanged(const lumiwatt::ConfigData& cfg) {
    g_logger.setMinLevel(static_cast<lumiwatt::LogLevel>(cfg.logLevel));
    g_syslog.configure(cfg);
    g_ir.begin(cfg);
    g_mqtt.reconfigure(cfg);
    g_wifi.begin(cfg, millis());
}

void setup() {
    // UART0 is strictly dedicated to IR RX/TX (no Serial debug output!)
    Serial.setDebugOutput(false);

    g_logger.setSink(syslogSink, nullptr);
    g_config.load();

    // Check embedded .bin Wi-Fi provisioning block (only applied on virgin flash without factoryReset)
    lumiwatt::ProvisioningBlock provBlk;
    memcpy_P(&provBlk, &g_provisioningBlock, sizeof(provBlk));
    if (g_config.applyProvisioningIfNeeded(provBlk)) {
        g_logger.log(lumiwatt::LogLevel::Info, lumiwatt::LogModule::Wifi, 0, 0, "wifi.provisioned_from_bin");
    }

    // Power-cycle emergency reset (5x quick power cycles clears Wi-Fi & opens Backup AP)
    if (g_config.handleQuickBootCounter()) {
        g_logger.log(lumiwatt::LogLevel::Warn, lumiwatt::LogModule::System, 0, 0, "system.power_cycle_reset");
    }

    const lumiwatt::ConfigData& cfg = g_config.data();
    g_logger.setMinLevel(static_cast<lumiwatt::LogLevel>(cfg.logLevel));
    g_syslog.configure(cfg);
    g_logger.log(lumiwatt::LogLevel::Info, lumiwatt::LogModule::System, 0, 0, "system.boot");

    g_history.load();
    g_ir.begin(cfg);
    g_wifi.begin(cfg, millis());
    g_mqtt.reconfigure(cfg);
    g_web.setConfigChangedCallback(onConfigChanged);
    g_web.begin();
}

void loop() {
    const uint32_t nowMs = millis();
    const uint32_t uptimeSec = nowMs / 1000UL;
    const uint32_t utcEpoch = currentUtcEpoch();
    const lumiwatt::ConfigData& cfg = g_config.data();

    if (!g_quickBootCleared && uptimeSec >= 15UL) {
        g_quickBootCleared = true;
        g_config.clearQuickBootCounter();
    }

    g_wifi.loop(cfg, nowMs, utcEpoch, uptimeSec);
    g_ir.loop(nowMs, utcEpoch, uptimeSec);
    g_web.loop();
    g_mqtt.loop(cfg, g_ir.reading(), nowMs, utcEpoch, uptimeSec, g_wifi.rssi());

    // Record meter reading into 15-min ring buffer every 5 seconds
    const lumiwatt::MeterReading& r = g_ir.reading();
    if (r.validFrames > 0 && (nowMs - g_lastHistorySampleMs) >= 5000UL) {
        g_lastHistorySampleMs = nowMs;
        g_history.recordReading(
            utcEpoch, uptimeSec,
            r.hasImport, r.importKwh,
            r.hasExport, r.exportKwh,
            r.hasPower, r.powerW
        );
    }

    // Flash-friendly hourly persistence
    if (g_history.shouldHourlyPersist(uptimeSec)) {
        g_history.save();
        g_logger.log(lumiwatt::LogLevel::Debug, lumiwatt::LogModule::History, utcEpoch, uptimeSec, "history.saved");
    }

    bool otaReboot = false;
    g_ota.loop(nowMs, utcEpoch, uptimeSec, otaReboot);

    if (otaReboot || g_web.pendingReboot()) {
        delay(250);
        ESP.restart();
    }

    yield();
}
