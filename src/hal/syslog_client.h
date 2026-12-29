#ifndef LUMIWATT_HAL_SYSLOG_CLIENT_H
#define LUMIWATT_HAL_SYSLOG_CLIENT_H

#include "core/config.h"
#include "core/ring_logger.h"
#include <WiFiUdp.h>

namespace lumiwatt {

class SyslogClient {
public:
    SyslogClient();

    void configure(const ConfigData& cfg);
    void send(const LogEntry& entry);

private:
    WiFiUDP udp_;
    bool enabled_;
    char host_[65];
    uint16_t port_;
    char hostname_[33];
};

} // namespace lumiwatt

#endif // LUMIWATT_HAL_SYSLOG_CLIENT_H
