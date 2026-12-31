#ifndef LUMIWATT_NET_OTA_MANAGER_H
#define LUMIWATT_NET_OTA_MANAGER_H

#include "core/config.h"
#include "core/error_codes.h"
#include "core/hardware.h"
#include "core/ring_logger.h"
#include <stdint.h>

namespace lumiwatt {

struct OtaManifestInfo {
    bool     valid = false;
    bool     updateAvailable = false;
    char     latestVersion[24] = {0};
    char     releasedAt[24] = {0};
    char     targetLang[4] = {0};
    char     targetPath[97] = {0};
    char     targetSha256[65] = {0};
    uint32_t targetSize = 0;
    char     updaterPath[97] = {0};
    char     updaterSha256[65] = {0};
    uint32_t updaterSize = 0;
    char     notes[160] = {0};
};

class OtaManager {
public:
    OtaManager(ConfigStore& configStore, RingLogger& logger);

    ErrorCode checkManifest(const char* targetLang, uint32_t utcEpoch, uint32_t uptimeSec);
    ErrorCode installUpdate(const char* targetLang, uint32_t utcEpoch, uint32_t uptimeSec, bool& outReboot);
    void loop(uint32_t nowMs, uint32_t utcEpoch, uint32_t uptimeSec, bool& outReboot);

    const OtaManifestInfo& manifest() const { return manifest_; }

private:
    ErrorCode streamHttpsToUpdate(const char* url, const char* expectedSha256, uint32_t expectedSize);
    static bool isVersionNewer(const char* candidate, const char* current);

    ConfigStore& configStore_;
    RingLogger& logger_;
    OtaManifestInfo manifest_;
    uint32_t lastAutoCheckMs_;
};

} // namespace lumiwatt

#endif // LUMIWATT_NET_OTA_MANAGER_H
