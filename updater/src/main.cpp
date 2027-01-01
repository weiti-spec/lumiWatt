/* LumiWatt Standalone Language-Neutral 2-Stage OTA Updater (ESP-01S, 1 MB Flash)
 * Reads persisted Home Wi-Fi & pending target from Config-Storage (0x0F7000),
 * downloads the requested language binary via HTTPS, verifies SHA-256, flashes it,
 * clears otaPending, and reboots. Falls back to a minimal recovery AP upload form
 * if Wi-Fi fails or no pending target exists.
 */

#include <Arduino.h>
#include <ESP8266HTTPClient.h>
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include <Updater.h>
#include <WiFiClientSecure.h>
#include <bearssl/bearssl_hash.h>
#include <stdio.h>
#include <string.h>

#include "core/config.h"
#include "core/crc32.h"
#include "hal/flash_storage.h"

static lumiwatt::EspFlashStorage g_flash;
static lumiwatt::ConfigStore     g_config(g_flash);
static ESP8266WebServer          g_server(80);
static bool                      g_recoveryMode = false;
static bool                      g_uploadOk = false;

static const char kRecoveryHtml[] PROGMEM =
    "<!doctype html><html><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>LumiWatt Updater Recovery</title></head><body>"
    "<h1>LumiWatt Recovery</h1>"
    "<form method='POST' action='/update' enctype='multipart/form-data'>"
    "<input type='file' name='firmware' accept='.bin' required>"
    "<button type='submit'>Flash .bin</button></form></body></html>";

static void startRecoveryAp() {
    g_recoveryMode = true;
    WiFi.mode(WiFi.status() == WL_CONNECTED ? WIFI_AP_STA : WIFI_AP);
    WiFi.softAP("LumiWatt-Recovery", "lumiwatt1234");
    g_server.on("/", HTTP_GET, []() {
        g_server.send_P(200, "text/html", kRecoveryHtml);
    });
    g_server.on(
        "/update", HTTP_POST,
        []() {
            if (g_uploadOk) {
                g_server.send(200, "text/plain", "OK, rebooting...");
                delay(300);
                ESP.restart();
            } else {
                g_server.send(500, "text/plain", "Update failed");
            }
        },
        []() {
            HTTPUpload& u = g_server.upload();
            if (u.status == UPLOAD_FILE_START) {
                if (Update.isRunning()) {
                    Update.end(false);
                }
                g_uploadOk = Update.begin(ESP.getFreeSketchSpace() & 0xFFFFF000, U_FLASH);
            } else if (u.status == UPLOAD_FILE_WRITE && g_uploadOk) {
                if (Update.write(u.buf, u.currentSize) != u.currentSize) {
                    Update.end(false);
                    g_uploadOk = false;
                }
            } else if (u.status == UPLOAD_FILE_END && g_uploadOk) {
                g_uploadOk = Update.end(true);
            } else if (u.status == UPLOAD_FILE_ABORTED) {
                if (Update.isRunning()) {
                    Update.end(false);
                }
                g_uploadOk = false;
            }
        }
    );
    g_server.begin();
}

static bool performPendingOta() {
    lumiwatt::ConfigData& cfg = g_config.data();
    if (!cfg.otaPending || cfg.otaPendingPath[0] == '\0' ||
        cfg.otaPendingSize == 0 || !lumiwatt::isValidSha256Hex(cfg.otaPendingSha256)) {
        return false;
    }

    char url[256];
    snprintf(url, sizeof(url), "%s%s", cfg.otaBaseUrl, cfg.otaPendingPath);

    std::unique_ptr<BearSSL::WiFiClientSecure> client(new BearSSL::WiFiClientSecure());
    if (!client) return false;
    client->setBufferSizes(16384, 512);
    client->setInsecure();

    HTTPClient http;
    http.useHTTP10(true);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(25000);
    if (!http.begin(*client, url)) return false;
    if (http.GET() != HTTP_CODE_OK) {
        http.end();
        return false;
    }

    if (Update.isRunning()) {
        Update.end(false);
    }
    if (!Update.begin(cfg.otaPendingSize, U_FLASH)) {
        http.end();
        return false;
    }

    br_sha256_context ctx;
    br_sha256_init(&ctx);

    WiFiClient* stream = http.getStreamPtr();
    uint8_t buf[512];
    uint32_t written = 0;
    uint32_t lastDataMs = millis();
    while (written < cfg.otaPendingSize && (http.connected() || stream->available() > 0)) {
        const size_t avail = stream->available();
        if (avail == 0) {
            if ((millis() - lastDataMs) > 20000UL) {
                break;
            }
            delay(1);
            continue;
        }
        const uint32_t remaining = cfg.otaPendingSize - written;
        size_t toRead = avail > sizeof(buf) ? sizeof(buf) : avail;
        if (toRead > remaining) {
            toRead = static_cast<size_t>(remaining);
        }
        const int n = stream->readBytes(buf, toRead);
        if (n <= 0) break;
        lastDataMs = millis();
        br_sha256_update(&ctx, buf, static_cast<size_t>(n));
        if (Update.write(buf, static_cast<size_t>(n)) != static_cast<size_t>(n)) {
            Update.end(false);
            http.end();
            return false;
        }
        written += static_cast<uint32_t>(n);
    }
    http.end();

    if (written != cfg.otaPendingSize) {
        Update.end(false);
        return false;
    }

    uint8_t digest[32];
    br_sha256_out(&ctx, digest);
    char hexDigest[65];
    lumiwatt::bytesToHexLower(digest, sizeof(digest), hexDigest, sizeof(hexDigest));
    if (!lumiwatt::equalsIgnoreCaseAscii(hexDigest, cfg.otaPendingSha256)) {
        Update.end(false);
        return false;
    }

    if (!Update.end(true)) return false;

    cfg.otaPending = 0;
    cfg.otaPendingPath[0] = '\0';
    cfg.otaPendingSha256[0] = '\0';
    cfg.otaPendingSize = 0;
    g_config.save();
    return true;
}

void setup() {
    Serial.setDebugOutput(false);
    g_config.load();
    const lumiwatt::ConfigData& cfg = g_config.data();

    if (cfg.wifiSsid[0] == '\0') {
        startRecoveryAp();
        return;
    }

    WiFi.persistent(false);
    WiFi.mode(WIFI_STA);
    if (cfg.wifiStaticIp) {
        IPAddress ip(cfg.ip[0], cfg.ip[1], cfg.ip[2], cfg.ip[3]);
        IPAddress gw(cfg.gateway[0], cfg.gateway[1], cfg.gateway[2], cfg.gateway[3]);
        IPAddress sn(cfg.subnet[0], cfg.subnet[1], cfg.subnet[2], cfg.subnet[3]);
        const bool dnsZero = (cfg.dns[0] == 0 && cfg.dns[1] == 0 && cfg.dns[2] == 0 && cfg.dns[3] == 0);
        IPAddress dn = dnsZero ? gw : IPAddress(cfg.dns[0], cfg.dns[1], cfg.dns[2], cfg.dns[3]);
        WiFi.config(ip, gw, sn, dn);
    }
    WiFi.begin(cfg.wifiSsid, cfg.wifiPass);
    const uint32_t startMs = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - startMs) < 60000UL) {
        delay(200);
        yield();
    }

    if (WiFi.status() == WL_CONNECTED && performPendingOta()) {
        delay(300);
        ESP.restart();
    }
    startRecoveryAp();
}

void loop() {
    if (g_recoveryMode) {
        g_server.handleClient();
    }
    yield();
}
