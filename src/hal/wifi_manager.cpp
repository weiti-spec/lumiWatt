#include "hal/wifi_manager.h"

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

namespace lumiwatt {

static void sanitizeHostname(const char* src, char* dst, size_t dstSize) {
    size_t j = 0;
    for (size_t i = 0; src && src[i] != '\0' && j + 1 < dstSize; ++i) {
        const char c = src[i];
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-') {
            dst[j++] = c;
        } else if (c >= 'A' && c <= 'Z') {
            dst[j++] = static_cast<char>(c + ('a' - 'A'));
        } else if (c == ' ' || c == '_') {
            dst[j++] = '-';
        }
    }
    if (j == 0 && dstSize > 8) {
        strcpy(dst, "lumiwatt");
    } else {
        dst[j] = '\0';
    }
}

WifiManager::WifiManager(RingLogger& logger)
    : logger_(logger),
      apActive_(false),
      mdnsStarted_(false),
      ntpStarted_(false),
      tryingSta_(false),
      staStartMs_(0),
      lastRetryMs_(0) {}

void WifiManager::begin(const ConfigData& cfg, uint32_t nowMs) {
    WiFi.persistent(false);
    WiFi.setAutoReconnect(true);

    if (cfg.wifiSsid[0] == '\0') {
        startAp(cfg, 0, 0);
        return;
    }
    startSta(cfg, nowMs);
}

void WifiManager::startSta(const ConfigData& cfg, uint32_t nowMs) {
    char host[33];
    sanitizeHostname(cfg.deviceName, host, sizeof(host));
    WiFi.hostname(host);

    if (apActive_) {
        WiFi.mode(WIFI_AP_STA);
    } else {
        WiFi.mode(WIFI_STA);
    }

    if (cfg.wifiStaticIp) {
        IPAddress ip(cfg.ip[0], cfg.ip[1], cfg.ip[2], cfg.ip[3]);
        IPAddress gw(cfg.gateway[0], cfg.gateway[1], cfg.gateway[2], cfg.gateway[3]);
        IPAddress sn(cfg.subnet[0], cfg.subnet[1], cfg.subnet[2], cfg.subnet[3]);
        const bool dnsZero = (cfg.dns[0] == 0 && cfg.dns[1] == 0 && cfg.dns[2] == 0 && cfg.dns[3] == 0);
        IPAddress dn = dnsZero ? gw : IPAddress(cfg.dns[0], cfg.dns[1], cfg.dns[2], cfg.dns[3]);
        WiFi.config(ip, gw, sn, dn);
    } else {
        WiFi.config(IPAddress(0, 0, 0, 0), IPAddress(0, 0, 0, 0), IPAddress(0, 0, 0, 0));
    }

    WiFi.begin(cfg.wifiSsid, cfg.wifiPass);
    tryingSta_ = true;
    staStartMs_ = nowMs;
    lastRetryMs_ = nowMs;
}

void WifiManager::startAp(const ConfigData& cfg, uint32_t utcEpoch, uint32_t uptimeSec) {
    if (apActive_) {
        return;
    }
    WiFi.mode(cfg.wifiSsid[0] != '\0' ? WIFI_AP_STA : WIFI_AP);
    IPAddress apIp(192, 168, 4, 1);
    IPAddress netmask(255, 255, 255, 0);
    WiFi.softAPConfig(apIp, apIp, netmask);
    if (strlen(cfg.apPass) >= 8) {
        WiFi.softAP(cfg.apSsid, cfg.apPass);
    } else {
        WiFi.softAP(cfg.apSsid);
    }
    dns_.start(53, "*", apIp);
    apActive_ = true;
    logger_.log(LogLevel::Warn, LogModule::Wifi, utcEpoch, uptimeSec, "wifi.ap_started");
}

void WifiManager::stopAp() {
    if (!apActive_) {
        return;
    }
    dns_.stop();
    WiFi.softAPdisconnect(true);
    WiFi.mode(WIFI_STA);
    apActive_ = false;
}

void WifiManager::startMdns(const ConfigData& cfg) {
    if (mdnsStarted_) {
        return;
    }
    char host[33];
    sanitizeHostname(cfg.deviceName, host, sizeof(host));
    if (MDNS.begin(host)) {
        MDNS.addService("http", "tcp", 80);
        mdnsStarted_ = true;
    }
}

void WifiManager::loop(const ConfigData& cfg, uint32_t nowMs, uint32_t utcEpoch, uint32_t uptimeSec) {
    if (apActive_) {
        dns_.processNextRequest();
    }

    if (WiFi.status() == WL_CONNECTED) {
        tryingSta_ = false;
        if (apActive_) {
            stopAp();
            logger_.log(LogLevel::Info, LogModule::Wifi, utcEpoch, uptimeSec, "wifi.sta_connected");
        }
        startMdns(cfg);
        if (mdnsStarted_) {
            MDNS.update();
        }
        if (!ntpStarted_) {
            // Strict UTC NTP (offset 0, DST 0) per ADR-0001 Section 2.
            configTime(0, 0, "pool.ntp.org", "time.nist.gov");
            ntpStarted_ = true;
        }
        return;
    }

    if (tryingSta_ && (nowMs - staStartMs_) >= WIFI_CONNECT_TIMEOUT_MS) {
        tryingSta_ = false;
        logger_.log(LogLevel::Warn, LogModule::Wifi, utcEpoch, uptimeSec, "wifi.error.connect_timeout");
        startAp(cfg, utcEpoch, uptimeSec);
        return;
    }

    if (!tryingSta_ && apActive_ && cfg.wifiSsid[0] != '\0' && (nowMs - lastRetryMs_) >= WIFI_RETRY_INTERVAL_MS) {
        startSta(cfg, nowMs);
    }
}

bool WifiManager::isConnected() const {
    return WiFi.status() == WL_CONNECTED;
}

int32_t WifiManager::rssi() const {
    return isConnected() ? WiFi.RSSI() : 0;
}

void WifiManager::ipString(char* out, size_t outSize) const {
    if (!out || outSize == 0) return;
    if (!isConnected()) {
        out[0] = '\0';
        return;
    }
    const IPAddress ip = WiFi.localIP();
    snprintf(out, outSize, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
}

void WifiManager::apIpString(char* out, size_t outSize) const {
    if (!out || outSize == 0) return;
    if (!apActive_) {
        out[0] = '\0';
        return;
    }
    const IPAddress ip = WiFi.softAPIP();
    snprintf(out, outSize, "%u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
}

} // namespace lumiwatt
