#include "net/ota_manager.h"

#include "core/crc32.h"
#if LUMIWATT_ENABLE_OTA
#include <ArduinoJson.h>
#include <ESP8266HTTPClient.h>
#include <ESP8266WiFi.h>
#include <Updater.h>
#include <WiFiClientSecure.h>
#include <bearssl/bearssl_hash.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

#ifndef LUMIWATT_VERSION
#define LUMIWATT_VERSION "0.1.0"
#endif

#ifndef LUMIWATT_LANG
#define LUMIWATT_LANG "en"
#endif

namespace lumiwatt {

static constexpr uint32_t OTA_AUTO_CHECK_INTERVAL_MS = 12UL * 3600UL * 1000UL;

OtaManager::OtaManager(ConfigStore& configStore, RingLogger& logger)
    : configStore_(configStore),
      logger_(logger),
      lastAutoCheckMs_(0) {}

#if LUMIWATT_ENABLE_OTA
bool OtaManager::isVersionNewer(const char* candidate, const char* current) {
    if (!candidate || !current) return false;
    int c1 = 0, c2 = 0, c3 = 0;
    int r1 = 0, r2 = 0, r3 = 0;
    if (sscanf(candidate, "%d.%d.%d", &c1, &c2, &c3) < 2) return false;
    if (sscanf(current, "%d.%d.%d", &r1, &r2, &r3) < 2) return false;
    if (c1 != r1) return c1 > r1;
    if (c2 != r2) return c2 > r2;
    return c3 > r3;
}

ErrorCode OtaManager::checkManifest(const char* targetLang, uint32_t utcEpoch, uint32_t uptimeSec) {
    if (WiFi.status() != WL_CONNECTED) {
        return ErrorCode::WifiUnavailable;
    }
    const ConfigData& cfg = configStore_.data();
    const char* lang = (targetLang && isSupportedLang(targetLang)) ? targetLang : cfg.otaTargetLang;
    if (!isSupportedLang(lang)) {
        lang = "en";
    }

    // Ephemeral TLS client freed immediately after manifest fetch.
    std::unique_ptr<BearSSL::WiFiClientSecure> client(new BearSSL::WiFiClientSecure());
    if (!client) {
        return ErrorCode::OtaHttpFailed;
    }
    client->setBufferSizes(16384, 512);
    client->setInsecure();

    HTTPClient http;
    http.useHTTP10(true);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(10000);
    if (!http.begin(*client, cfg.otaManifestUrl)) {
        logger_.log(LogLevel::Warn, LogModule::Ota, utcEpoch, uptimeSec, "ota.error.http_failed");
        return ErrorCode::OtaHttpFailed;
    }
    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
        http.end();
        logger_.log(LogLevel::Warn, LogModule::Ota, utcEpoch, uptimeSec, "ota.error.http_failed");
        return ErrorCode::OtaHttpFailed;
    }

    const int contentLen = http.getSize();
    if (contentLen > 4096) {
        http.end();
        logger_.log(LogLevel::Warn, LogModule::Ota, utcEpoch, uptimeSec, "ota.error.invalid_manifest");
        return ErrorCode::OtaInvalidManifest;
    }
    String body = http.getString();
    http.end();
    client.reset();

    JsonDocument doc;
    const DeserializationError err = deserializeJson(doc, body);
    if (err) {
        logger_.log(LogLevel::Warn, LogModule::Ota, utcEpoch, uptimeSec, "ota.error.invalid_manifest");
        return ErrorCode::OtaInvalidManifest;
    }

    const char* ver = doc["version"] | "";
    const char* rel = doc["releasedAt"] | "";
    JsonObject langObj = doc["languages"][lang];
    JsonObject updObj = doc["updater"];
    const char* tPath = langObj["path"] | "";
    const char* tSha = langObj["sha256"] | "";
    const uint32_t tSize = langObj["size"] | 0U;
    const char* uPath = updObj["path"] | "";
    const char* uSha = updObj["sha256"] | "";
    const uint32_t uSize = updObj["size"] | 0U;

    if (ver[0] == '\0' || tPath[0] == '\0' || tSize == 0 || !isValidSha256Hex(tSha)) {
        return ErrorCode::OtaInvalidManifest;
    }

    manifest_ = OtaManifestInfo{};
    manifest_.valid = true;
    strlcpy(manifest_.latestVersion, ver, sizeof(manifest_.latestVersion));
    strlcpy(manifest_.releasedAt, rel, sizeof(manifest_.releasedAt));
    strlcpy(manifest_.targetLang, lang, sizeof(manifest_.targetLang));
    strlcpy(manifest_.targetPath, tPath, sizeof(manifest_.targetPath));
    strlcpy(manifest_.targetSha256, tSha, sizeof(manifest_.targetSha256));
    manifest_.targetSize = tSize;
    strlcpy(manifest_.updaterPath, uPath, sizeof(manifest_.updaterPath));
    strlcpy(manifest_.updaterSha256, uSha, sizeof(manifest_.updaterSha256));
    manifest_.updaterSize = uSize;
    strlcpy(manifest_.notes, doc["releaseNotes"][lang] | "", sizeof(manifest_.notes));

    const bool langSwitch = strcmp(lang, LUMIWATT_LANG) != 0;
    manifest_.updateAvailable = isVersionNewer(ver, LUMIWATT_VERSION) || langSwitch;
    logger_.log(LogLevel::Info, LogModule::Ota, utcEpoch, uptimeSec,
                manifest_.updateAvailable ? "ota.update_available" : "ota.up_to_date");
    return ErrorCode::Ok;
}

ErrorCode OtaManager::streamHttpsToUpdate(const char* url, const char* expectedSha256, uint32_t expectedSize) {
    if (!url || !isValidSha256Hex(expectedSha256) || expectedSize == 0) {
        return ErrorCode::OtaInvalidManifest;
    }

    std::unique_ptr<BearSSL::WiFiClientSecure> client(new BearSSL::WiFiClientSecure());
    if (!client) {
        return ErrorCode::OtaHttpFailed;
    }
    client->setBufferSizes(16384, 512);
    client->setInsecure();

    HTTPClient http;
    http.useHTTP10(true);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(20000);
    if (!http.begin(*client, url)) {
        return ErrorCode::OtaHttpFailed;
    }
    const int code = http.GET();
    if (code != HTTP_CODE_OK) {
        http.end();
        return ErrorCode::OtaHttpFailed;
    }

    if (Update.isRunning()) {
        Update.end(false);
    }
    if (!Update.begin(expectedSize, U_FLASH)) {
        http.end();
        return ErrorCode::OtaTooLarge;
    }

    br_sha256_context ctx;
    br_sha256_init(&ctx);

    WiFiClient* stream = http.getStreamPtr();
    uint8_t buf[512];
    uint32_t written = 0;
    uint32_t lastDataMs = millis();
    while (written < expectedSize && (http.connected() || stream->available() > 0)) {
        const size_t avail = stream->available();
        if (avail == 0) {
            if ((millis() - lastDataMs) > 20000UL) {
                break;
            }
            delay(1);
            continue;
        }
        const uint32_t remaining = expectedSize - written;
        size_t toRead = avail > sizeof(buf) ? sizeof(buf) : avail;
        if (toRead > remaining) {
            toRead = static_cast<size_t>(remaining);
        }
        const int n = stream->readBytes(buf, toRead);
        if (n <= 0) {
            break;
        }
        lastDataMs = millis();
        br_sha256_update(&ctx, buf, static_cast<size_t>(n));
        if (Update.write(buf, static_cast<size_t>(n)) != static_cast<size_t>(n)) {
            Update.end(false);
            http.end();
            return ErrorCode::StorageIoFailed;
        }
        written += static_cast<uint32_t>(n);
    }
    http.end();

    if (written != expectedSize) {
        Update.end(false);
        return ErrorCode::OtaHttpFailed;
    }

    uint8_t digest[32];
    br_sha256_out(&ctx, digest);
    char hexDigest[65];
    bytesToHexLower(digest, sizeof(digest), hexDigest, sizeof(hexDigest));
    if (!equalsIgnoreCaseAscii(hexDigest, expectedSha256)) {
        Update.end(false);
        return ErrorCode::OtaSha256Mismatch;
    }

    if (!Update.end(true)) {
        return ErrorCode::StorageIoFailed;
    }
    return ErrorCode::Ok;
}

ErrorCode OtaManager::installUpdate(const char* targetLang, uint32_t utcEpoch, uint32_t uptimeSec, bool& outReboot) {
    outReboot = false;
    if (!manifest_.valid || (targetLang && strcmp(manifest_.targetLang, targetLang) != 0)) {
        const ErrorCode err = checkManifest(targetLang, utcEpoch, uptimeSec);
        if (err != ErrorCode::Ok) {
            return err;
        }
    }

    const uint32_t freeSpace = ESP.getFreeSketchSpace();
    ConfigData& cfg = configStore_.data();
    char fullUrl[256];

    if (manifest_.targetSize <= freeSpace) {
        // Direct 1-stage OTA fits alongside running firmware
        snprintf(fullUrl, sizeof(fullUrl), "%s%s", cfg.otaBaseUrl, manifest_.targetPath);
        const ErrorCode err = streamHttpsToUpdate(fullUrl, manifest_.targetSha256, manifest_.targetSize);
        if (err != ErrorCode::Ok) {
            logger_.log(LogLevel::Error, LogModule::Ota, utcEpoch, uptimeSec, errorKey(err));
            return err;
        }
        outReboot = true;
        return ErrorCode::Ok;
    }

    // 2-stage OTA: persist handoff target in 0x0F7000 and flash small updater binary.
    if (manifest_.updaterPath[0] == '\0' || !isValidSha256Hex(manifest_.updaterSha256) ||
        manifest_.updaterSize == 0 || manifest_.updaterSize > freeSpace) {
        logger_.log(LogLevel::Error, LogModule::Ota, utcEpoch, uptimeSec, "ota.error.too_large");
        return ErrorCode::OtaTooLarge;
    }

    cfg.otaPending = 1;
    strlcpy(cfg.otaPendingPath, manifest_.targetPath, sizeof(cfg.otaPendingPath));
    strlcpy(cfg.otaPendingSha256, manifest_.targetSha256, sizeof(cfg.otaPendingSha256));
    cfg.otaPendingSize = manifest_.targetSize;
    if (!configStore_.save()) {
        return ErrorCode::StorageIoFailed;
    }

    snprintf(fullUrl, sizeof(fullUrl), "%s%s", cfg.otaBaseUrl, manifest_.updaterPath);
    const ErrorCode err = streamHttpsToUpdate(fullUrl, manifest_.updaterSha256, manifest_.updaterSize);
    if (err != ErrorCode::Ok) {
        cfg.otaPending = 0;
        configStore_.save();
        logger_.log(LogLevel::Error, LogModule::Ota, utcEpoch, uptimeSec, errorKey(err));
        return err;
    }
    outReboot = true;
    return ErrorCode::Ok;
}

void OtaManager::loop(uint32_t nowMs, uint32_t utcEpoch, uint32_t uptimeSec, bool& outReboot) {
    outReboot = false;
    const ConfigData& cfg = configStore_.data();
    if (cfg.otaMode == static_cast<uint8_t>(OtaMode::Off) || WiFi.status() != WL_CONNECTED) {
        return;
    }
    if (lastAutoCheckMs_ != 0 && (nowMs - lastAutoCheckMs_) < OTA_AUTO_CHECK_INTERVAL_MS) {
        return;
    }
    // Wait at least 30s after boot before first automatic check
    if (lastAutoCheckMs_ == 0 && uptimeSec < 30) {
        return;
    }
    lastAutoCheckMs_ = nowMs;

    if (checkManifest(cfg.otaTargetLang, utcEpoch, uptimeSec) == ErrorCode::Ok &&
        manifest_.updateAvailable &&
        cfg.otaMode == static_cast<uint8_t>(OtaMode::Auto)) {
        installUpdate(cfg.otaTargetLang, utcEpoch, uptimeSec, outReboot);
    }
}
#else
bool OtaManager::isVersionNewer(const char*, const char*) {
    return false;
}

ErrorCode OtaManager::checkManifest(const char*, uint32_t, uint32_t) {
    return ErrorCode::OtaUnsupported;
}

ErrorCode OtaManager::streamHttpsToUpdate(const char*, const char*, uint32_t) {
    return ErrorCode::OtaUnsupported;
}

ErrorCode OtaManager::installUpdate(const char*, uint32_t, uint32_t, bool& outReboot) {
    outReboot = false;
    return ErrorCode::OtaUnsupported;
}

void OtaManager::loop(uint32_t, uint32_t, uint32_t, bool& outReboot) {
    outReboot = false;
}
#endif

} // namespace lumiwatt
