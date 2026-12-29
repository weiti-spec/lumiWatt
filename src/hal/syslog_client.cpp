#include "hal/syslog_client.h"

#include <ESP8266WiFi.h>
#include <stdio.h>
#include <string.h>

namespace lumiwatt {

SyslogClient::SyslogClient()
    : enabled_(false),
      port_(514) {
    host_[0] = '\0';
    strcpy(hostname_, "lumiwatt");
}

void SyslogClient::configure(const ConfigData& cfg) {
    enabled_ = (cfg.syslogEnabled != 0) && (cfg.syslogHost[0] != '\0') && (cfg.syslogPort > 0);
    strlcpy(host_, cfg.syslogHost, sizeof(host_));
    port_ = cfg.syslogPort;
    strlcpy(hostname_, cfg.deviceName[0] ? cfg.deviceName : "lumiwatt", sizeof(hostname_));
}

void SyslogClient::send(const LogEntry& entry) {
    if (!enabled_ || WiFi.status() != WL_CONNECTED) {
        return;
    }
    uint8_t sev = 6; // informational
    switch (entry.level) {
        case LogLevel::Error: sev = 3; break;
        case LogLevel::Warn:  sev = 4; break;
        case LogLevel::Info:  sev = 6; break;
        case LogLevel::Debug: sev = 7; break;
    }
    const uint8_t pri = static_cast<uint8_t>(16U * 8U + sev); // local0
    char pkt[160];
    const int n = snprintf(pkt, sizeof(pkt), "<%u>%s lumiwatt[%s]: %s",
                           static_cast<unsigned>(pri),
                           hostname_,
                           logModuleName(entry.module),
                           entry.msg);
    if (n > 0 && udp_.beginPacket(host_, port_) == 1) {
        udp_.write(reinterpret_cast<const uint8_t*>(pkt), static_cast<size_t>(n));
        udp_.endPacket();
    }
}

} // namespace lumiwatt
