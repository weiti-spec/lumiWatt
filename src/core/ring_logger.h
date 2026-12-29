#ifndef LUMIWATT_CORE_RING_LOGGER_H
#define LUMIWATT_CORE_RING_LOGGER_H

#include <stddef.h>
#include <stdint.h>

namespace lumiwatt {

enum class LogLevel : uint8_t {
    Error = 0,
    Warn = 1,
    Info = 2,
    Debug = 3
};

enum class LogModule : uint8_t {
    System = 0,
    Wifi,
    Meter,
    History,
    Mqtt,
    Ota,
    Pin,
    Web
};

constexpr size_t LOG_RING_CAPACITY = 48;
constexpr size_t LOG_MSG_MAX_LEN = 48;

struct LogEntry {
    uint32_t  utcEpoch;  // 0 if unsynced
    uint32_t  uptimeSec;
    LogLevel  level;
    LogModule module;
    char      msg[LOG_MSG_MAX_LEN];
};

using LogSinkFn = void (*)(const LogEntry& entry, void* userData);

const char* logLevelName(LogLevel level);
const char* logModuleName(LogModule module);

class RingLogger {
public:
    RingLogger();

    void setMinLevel(LogLevel level) { minLevel_ = level; }
    LogLevel minLevel() const { return minLevel_; }
    void setSink(LogSinkFn fn, void* userData) { sink_ = fn; sinkUser_ = userData; }

    void log(LogLevel level, LogModule module, uint32_t utcEpoch, uint32_t uptimeSec, const char* msg);

    size_t count() const { return count_; }
    // index 0 = oldest retained entry, count() - 1 = newest
    bool getEntry(size_t index, LogEntry& out) const;
    void clear();

private:
    LogEntry entries_[LOG_RING_CAPACITY];
    size_t head_;  // next write index
    size_t count_;
    LogLevel minLevel_;
    LogSinkFn sink_;
    void* sinkUser_;
};

} // namespace lumiwatt

#endif // LUMIWATT_CORE_RING_LOGGER_H
