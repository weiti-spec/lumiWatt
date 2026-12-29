#include "core/ring_logger.h"

#include <string.h>

namespace lumiwatt {

const char* logLevelName(LogLevel level) {
    switch (level) {
        case LogLevel::Error: return "ERROR";
        case LogLevel::Warn:  return "WARN";
        case LogLevel::Info:  return "INFO";
        case LogLevel::Debug: return "DEBUG";
    }
    return "INFO";
}

const char* logModuleName(LogModule module) {
    switch (module) {
        case LogModule::System:  return "SYS";
        case LogModule::Wifi:    return "WIFI";
        case LogModule::Meter:   return "METER";
        case LogModule::History: return "HIST";
        case LogModule::Mqtt:    return "MQTT";
        case LogModule::Ota:     return "OTA";
        case LogModule::Pin:     return "PIN";
        case LogModule::Web:     return "WEB";
    }
    return "SYS";
}

RingLogger::RingLogger()
    : head_(0),
      count_(0),
      minLevel_(LogLevel::Info),
      sink_(nullptr),
      sinkUser_(nullptr) {
    memset(entries_, 0, sizeof(entries_));
}

void RingLogger::log(LogLevel level, LogModule module, uint32_t utcEpoch, uint32_t uptimeSec, const char* msg) {
    if (static_cast<uint8_t>(level) > static_cast<uint8_t>(minLevel_)) {
        return;
    }

    LogEntry& e = entries_[head_];
    e.utcEpoch = utcEpoch;
    e.uptimeSec = uptimeSec;
    e.level = level;
    e.module = module;
    if (msg) {
        const size_t n = strnlen(msg, LOG_MSG_MAX_LEN - 1);
        memcpy(e.msg, msg, n);
        e.msg[n] = '\0';
    } else {
        e.msg[0] = '\0';
    }

    head_ = (head_ + 1U) % LOG_RING_CAPACITY;
    if (count_ < LOG_RING_CAPACITY) {
        ++count_;
    }

    if (sink_) {
        sink_(e, sinkUser_);
    }
}

bool RingLogger::getEntry(size_t index, LogEntry& out) const {
    if (index >= count_) {
        return false;
    }
    const size_t start = (count_ < LOG_RING_CAPACITY) ? 0U : head_;
    const size_t pos = (start + index) % LOG_RING_CAPACITY;
    out = entries_[pos];
    return true;
}

void RingLogger::clear() {
    head_ = 0;
    count_ = 0;
    memset(entries_, 0, sizeof(entries_));
}

} // namespace lumiwatt
