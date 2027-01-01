#include "core/config.h"

#include "core/crc32.h"
#include "core/hardware.h"
#include <memory>
#include <string.h>

namespace lumiwatt {

// Large scratch record lives in BSS instead of on the 4 KB ESP8266 cont stack.
// Temporary ConfigData buffers are allocated transiently on the heap during
// load()/save() to avoid holding ~2.7 KB of permanent BSS while keeping stack
// usage minimal. ConfigStore is single-threaded (Arduino loop context only).
static ConfigRecord s_scratchRecord;

static void safeCopy(char* dst, size_t dstSize, const char* src) {
    if (!dst || dstSize == 0) {
        return;
    }
    if (!src) {
        dst[0] = '\0';
        return;
    }
    size_t len = strnlen(src, dstSize - 1);
    memcpy(dst, src, len);
    dst[len] = '\0';
}

static bool isNulTerminated(const char* buf, size_t size) {
    return memchr(buf, '\0', size) != nullptr;
}

bool isSupportedLang(const char* lang) {
    if (!lang) {
        return false;
    }
    return strcmp(lang, "de") == 0 ||
           strcmp(lang, "en") == 0 ||
           strcmp(lang, "fr") == 0 ||
           strcmp(lang, "es") == 0 ||
           strcmp(lang, "it") == 0;
}

bool isValidWebPin(const char* pin) {
    if (!pin) {
        return false;
    }
    const size_t len = strnlen(pin, 13);
    if (len < 4 || len > 12) {
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        if (pin[i] < '0' || pin[i] > '9') {
            return false;
        }
    }
    return true;
}

bool constantTimeStrEquals(const char* a, const char* b) {
    if (!a || !b) {
        return false;
    }
    const size_t la = strlen(a);
    const size_t lb = strlen(b);
    const size_t maxLen = la > lb ? la : lb;
    uint8_t diff = static_cast<uint8_t>(la != lb);
    for (size_t i = 0; i < maxLen; ++i) {
        const uint8_t ca = i < la ? static_cast<uint8_t>(a[i]) : 0;
        const uint8_t cb = i < lb ? static_cast<uint8_t>(b[i]) : 0;
        diff |= static_cast<uint8_t>(ca ^ cb);
    }
    return diff == 0;
}

void setDefaultConfig(ConfigData& cfg) {
    memset(&cfg, 0, sizeof(cfg));

    safeCopy(cfg.deviceName, sizeof(cfg.deviceName), "LumiWatt");
    cfg.factoryReset = 0;
    cfg.quickBootCount = 0;

    cfg.wifiSsid[0] = '\0';
    cfg.wifiPass[0] = '\0';
    cfg.wifiStaticIp = 0;
    cfg.subnet[0] = 255;
    cfg.subnet[1] = 255;
    cfg.subnet[2] = 255;
    cfg.subnet[3] = 0;

    safeCopy(cfg.apSsid, sizeof(cfg.apSsid), "LumiWatt-Setup");
    safeCopy(cfg.apPass, sizeof(cfg.apPass), "lumiwatt1234");

    safeCopy(cfg.meterProfileId, sizeof(cfg.meterProfileId), "auto_sml");
    cfg.customProtocol = static_cast<uint8_t>(MeterProtocol::Sml);
    cfg.customBaud = 9600;
    cfg.obisImport[0] = 1; cfg.obisImport[1] = 0; cfg.obisImport[2] = 1;  cfg.obisImport[3] = 8; cfg.obisImport[4] = 0; cfg.obisImport[5] = 255;
    cfg.obisExport[0] = 1; cfg.obisExport[1] = 0; cfg.obisExport[2] = 2;  cfg.obisExport[3] = 8; cfg.obisExport[4] = 0; cfg.obisExport[5] = 255;
    cfg.obisPower[0]  = 1; cfg.obisPower[1]  = 0; cfg.obisPower[2]  = 16; cfg.obisPower[3]  = 7; cfg.obisPower[4]  = 0; cfg.obisPower[5]  = 255;
    cfg.irTxInvert = 1;
    cfg.hideExportInUi = 0;

    cfg.mqttEnabled = 0;
    cfg.mqttHost[0] = '\0';
    cfg.mqttPort = 1883;
    cfg.mqttUser[0] = '\0';
    cfg.mqttPass[0] = '\0';
    safeCopy(cfg.mqttBaseTopic, sizeof(cfg.mqttBaseTopic), "lumiwatt");
    cfg.mqttIntervalSec = 2;
    cfg.mqttRetain = 1;
    cfg.mqttTlsEnabled = 0;
    cfg.mqttTlsInsecure = 0;
    cfg.mqttTlsFingerprint[0] = '\0';
    cfg.mqttCaCert[0] = '\0';

    cfg.haDiscoveryEnabled = 0;
    safeCopy(cfg.haDiscoveryPrefix, sizeof(cfg.haDiscoveryPrefix), "homeassistant");

    cfg.logLevel = 2; // INFO
    cfg.syslogEnabled = 0;
    cfg.syslogHost[0] = '\0';
    cfg.syslogPort = 514;

    cfg.otaMode = LUMIWATT_ENABLE_OTA ? static_cast<uint8_t>(OtaMode::Notify)
                                      : static_cast<uint8_t>(OtaMode::Off);
    safeCopy(cfg.otaTargetLang, sizeof(cfg.otaTargetLang),
             isSupportedLang(LUMIWATT_LANG) ? LUMIWATT_LANG : "en");
    safeCopy(cfg.otaManifestUrl, sizeof(cfg.otaManifestUrl), DEFAULT_OTA_MANIFEST_URL);
    safeCopy(cfg.otaBaseUrl, sizeof(cfg.otaBaseUrl), DEFAULT_OTA_BASE_URL);
    cfg.otaPending = 0;
    cfg.otaPendingPath[0] = '\0';
    cfg.otaPendingSha256[0] = '\0';
    cfg.otaPendingSize = 0;

    cfg.webPinEnabled = 0;
    safeCopy(cfg.webPin, sizeof(cfg.webPin), DEFAULT_WEB_PIN);
}

ErrorCode validateConfig(const ConfigData& cfg) {
    if (!isNulTerminated(cfg.deviceName, sizeof(cfg.deviceName)) ||
        !isNulTerminated(cfg.wifiSsid, sizeof(cfg.wifiSsid)) ||
        !isNulTerminated(cfg.wifiPass, sizeof(cfg.wifiPass)) ||
        !isNulTerminated(cfg.apSsid, sizeof(cfg.apSsid)) ||
        !isNulTerminated(cfg.apPass, sizeof(cfg.apPass)) ||
        !isNulTerminated(cfg.meterProfileId, sizeof(cfg.meterProfileId)) ||
        !isNulTerminated(cfg.mqttHost, sizeof(cfg.mqttHost)) ||
        !isNulTerminated(cfg.mqttUser, sizeof(cfg.mqttUser)) ||
        !isNulTerminated(cfg.mqttPass, sizeof(cfg.mqttPass)) ||
        !isNulTerminated(cfg.mqttBaseTopic, sizeof(cfg.mqttBaseTopic)) ||
        !isNulTerminated(cfg.mqttTlsFingerprint, sizeof(cfg.mqttTlsFingerprint)) ||
        !isNulTerminated(cfg.mqttCaCert, sizeof(cfg.mqttCaCert)) ||
        !isNulTerminated(cfg.haDiscoveryPrefix, sizeof(cfg.haDiscoveryPrefix)) ||
        !isNulTerminated(cfg.syslogHost, sizeof(cfg.syslogHost)) ||
        !isNulTerminated(cfg.otaTargetLang, sizeof(cfg.otaTargetLang)) ||
        !isNulTerminated(cfg.otaManifestUrl, sizeof(cfg.otaManifestUrl)) ||
        !isNulTerminated(cfg.otaBaseUrl, sizeof(cfg.otaBaseUrl)) ||
        !isNulTerminated(cfg.otaPendingPath, sizeof(cfg.otaPendingPath)) ||
        !isNulTerminated(cfg.otaPendingSha256, sizeof(cfg.otaPendingSha256)) ||
        !isNulTerminated(cfg.webPin, sizeof(cfg.webPin))) {
        return ErrorCode::InvalidArgument;
    }

    if (cfg.deviceName[0] == '\0' || cfg.apSsid[0] == '\0') {
        return ErrorCode::InvalidArgument;
    }
    const size_t apPassLen = strlen(cfg.apPass);
    if (apPassLen > 0 && apPassLen < 8) {
        return ErrorCode::InvalidArgument;
    }
    if (cfg.customProtocol > 1) {
        return ErrorCode::InvalidArgument;
    }
    if (cfg.customBaud < 300 || cfg.customBaud > 115200) {
        return ErrorCode::InvalidArgument;
    }
    if (cfg.mqttPort == 0 || cfg.mqttIntervalSec == 0 || cfg.mqttIntervalSec > 3600) {
        return ErrorCode::InvalidArgument;
    }
    if (cfg.syslogPort == 0) {
        return ErrorCode::InvalidArgument;
    }
    if (cfg.logLevel > 3) {
        return ErrorCode::InvalidArgument;
    }
    if (cfg.otaMode > static_cast<uint8_t>(OtaMode::Auto)) {
        return ErrorCode::InvalidArgument;
    }
    if (!isSupportedLang(cfg.otaTargetLang)) {
        return ErrorCode::InvalidArgument;
    }
    if (cfg.otaPending && (!isValidSha256Hex(cfg.otaPendingSha256) || cfg.otaPendingPath[0] == '\0')) {
        return ErrorCode::OtaInvalidManifest;
    }
    if (cfg.webPinEnabled > 1) {
        return ErrorCode::InvalidArgument;
    }
    if (!isValidWebPin(cfg.webPin)) {
        return ErrorCode::WebPinInvalid;
    }
    return ErrorCode::Ok;
}

ConfigStore::ConfigStore(IBlockStorage& storage)
    : storage_(storage),
      hasPersisted_(false),
      migrated_(false),
      revision_(0),
      activeSector_(0) {
    setDefaultConfig(config_);
}

bool ConfigStore::readAndValidateSector(uint32_t addr, ConfigRecordHeader& hdr, ConfigData& outData, bool& outMigrated) {
    outMigrated = false;
    uint8_t* sectorBuf = reinterpret_cast<uint8_t*>(&s_scratchRecord);
    memset(sectorBuf, 0, sizeof(s_scratchRecord));

    if (!storage_.read(addr, reinterpret_cast<uint8_t*>(&hdr), sizeof(hdr))) {
        return false;
    }
    if (hdr.magic != CONFIG_MAGIC) {
        return false;
    }
    if (hdr.schemaVersion == 0 || hdr.schemaVersion > CONFIG_SCHEMA_VERSION) {
        return false;
    }
    const size_t maxPayload = sizeof(ConfigRecord) - sizeof(ConfigRecordHeader) - sizeof(uint32_t);
    if (hdr.payloadSize == 0 || hdr.payloadSize > maxPayload) {
        return false;
    }

    const size_t totalLen = sizeof(ConfigRecordHeader) + hdr.payloadSize + sizeof(uint32_t);
    if (!storage_.read(addr, sectorBuf, totalLen)) {
        return false;
    }

    uint32_t storedCrc = 0;
    memcpy(&storedCrc, sectorBuf + sizeof(ConfigRecordHeader) + hdr.payloadSize, sizeof(storedCrc));
    const uint32_t calcCrc = crc32Calc(sectorBuf, sizeof(ConfigRecordHeader) + hdr.payloadSize);
    if (storedCrc != calcCrc) {
        return false;
    }

    // Initialize defaults first so any newly added fields in newer schemaVersion get clean defaults.
    setDefaultConfig(outData);
    const size_t copyLen = hdr.payloadSize < sizeof(ConfigData) ? hdr.payloadSize : sizeof(ConfigData);
    memcpy(&outData, sectorBuf + sizeof(ConfigRecordHeader), copyLen);

    if (hdr.schemaVersion < CONFIG_SCHEMA_VERSION || hdr.payloadSize < sizeof(ConfigData)) {
        outMigrated = true;
    }

    // Ensure strings remain valid even after migration from smaller payload
    if (validateConfig(outData) != ErrorCode::Ok) {
        // Attempt graceful fixup on target language only if migrated
        if (outMigrated && !isSupportedLang(outData.otaTargetLang)) {
            safeCopy(outData.otaTargetLang, sizeof(outData.otaTargetLang),
                     isSupportedLang(LUMIWATT_LANG) ? LUMIWATT_LANG : "en");
        }
        if (validateConfig(outData) != ErrorCode::Ok) {
            return false;
        }
    }
    return true;
}

bool ConfigStore::load() {
    ConfigRecordHeader h0{}, h1{};
    bool m0 = false, m1 = false;

    // Sector 0 is decoded straight into config_, sector 1 into a transient heap buffer.
    const bool v0 = readAndValidateSector(sectorAddress(0), h0, config_, m0);
    std::unique_ptr<ConfigData> s1(new ConfigData);
    const bool v1 = s1 ? readAndValidateSector(sectorAddress(1), h1, *s1, m1) : false;

    if (!v0 && !v1) {
        setDefaultConfig(config_);
        hasPersisted_ = false;
        migrated_ = false;
        revision_ = 0;
        activeSector_ = 0;
        return false;
    }

    if (v0 && (!v1 || h0.revision >= h1.revision)) {
        revision_ = h0.revision;
        activeSector_ = 0;
        migrated_ = m0;
    } else {
        config_ = *s1;
        revision_ = h1.revision;
        activeSector_ = 1;
        migrated_ = m1;
    }

    hasPersisted_ = true;
    if (migrated_) {
        save();
    }
    return true;
}

bool ConfigStore::save() {
    if (validateConfig(config_) != ErrorCode::Ok) {
        return false;
    }

    const uint8_t targetSector = hasPersisted_ ? static_cast<uint8_t>(1U - activeSector_) : 0U;
    const uint32_t addr = sectorAddress(targetSector);
    const uint32_t nextRev = hasPersisted_ ? (revision_ + 1U) : 1U;

    ConfigRecord& rec = s_scratchRecord;
    memset(&rec, 0, sizeof(rec));
    rec.header.magic = CONFIG_MAGIC;
    rec.header.schemaVersion = CONFIG_SCHEMA_VERSION;
    rec.header.payloadSize = static_cast<uint16_t>(sizeof(ConfigData));
    rec.header.revision = nextRev;
    rec.data = config_;
    rec.crc32 = crc32Calc(
        reinterpret_cast<const uint8_t*>(&rec),
        sizeof(ConfigRecordHeader) + sizeof(ConfigData)
    );

    if (!storage_.eraseSector(addr)) {
        return false;
    }
    if (!storage_.write(addr, reinterpret_cast<const uint8_t*>(&rec), sizeof(rec))) {
        return false;
    }

    // Readback verification
    ConfigRecordHeader checkHdr{};
    bool checkMigrated = false;
    std::unique_ptr<ConfigData> verifyBuf(new ConfigData);
    if (!verifyBuf ||
        !readAndValidateSector(addr, checkHdr, *verifyBuf, checkMigrated) ||
        checkHdr.revision != nextRev) {
        return false;
    }

    activeSector_ = targetSector;
    revision_ = nextRev;
    hasPersisted_ = true;
    migrated_ = false;
    return true;
}

bool ConfigStore::factoryReset() {
    setDefaultConfig(config_);
    config_.factoryReset = 1;
    storage_.eraseSector(FLASH_CONFIG_SECTOR_0);
    storage_.eraseSector(FLASH_CONFIG_SECTOR_1);
    hasPersisted_ = false;
    revision_ = 0;
    activeSector_ = 0;
    return save();
}

bool ConfigStore::applyProvisioningIfNeeded(const ProvisioningBlock& blk) {
    // Rule 1: Existing valid config in flash always wins.
    if (hasPersisted_) {
        return false;
    }
    // Rule 3: Explicit factory reset blocks re-import of embedded .bin Wi-Fi data.
    if (config_.factoryReset != 0) {
        return false;
    }
    // Rule 2: Virgin flash + valid ProvisioningBlock -> import once and persist.
    if (!validateProvisioningBlock(blk)) {
        return false;
    }
    safeCopy(config_.wifiSsid, sizeof(config_.wifiSsid), blk.ssid);
    safeCopy(config_.wifiPass, sizeof(config_.wifiPass), blk.password);
    if (blk.deviceName[0] != '\0') {
        safeCopy(config_.deviceName, sizeof(config_.deviceName), blk.deviceName);
    }
    if (blk.wifiStaticIp == 1) {
        config_.wifiStaticIp = 1;
        memcpy(config_.ip, blk.ip, 4);
        memcpy(config_.gateway, blk.gateway, 4);
        memcpy(config_.subnet, blk.subnet, 4);
        if (blk.dns[0] == 0 && blk.dns[1] == 0 && blk.dns[2] == 0 && blk.dns[3] == 0) {
            memcpy(config_.dns, blk.gateway, 4);
        } else {
            memcpy(config_.dns, blk.dns, 4);
        }
    } else {
        config_.wifiStaticIp = 0;
        memset(config_.ip, 0, 4);
        memset(config_.gateway, 0, 4);
        memset(config_.dns, 0, 4);
        config_.subnet[0] = 255; config_.subnet[1] = 255; config_.subnet[2] = 255; config_.subnet[3] = 0;
    }
    return save();
}

bool ConfigStore::handleQuickBootCounter() {
    if (config_.quickBootCount >= (POWER_CYCLE_RESET_THRESHOLD - 1)) {
        config_.quickBootCount = 0;
        config_.wifiSsid[0] = '\0';
        config_.wifiPass[0] = '\0';
        config_.webPinEnabled = 0;
        config_.factoryReset = 1;
        save();
        return true;
    }
    config_.quickBootCount = static_cast<uint8_t>(config_.quickBootCount + 1U);
    save();
    return false;
}

bool ConfigStore::clearQuickBootCounter() {
    if (config_.quickBootCount == 0) {
        return true;
    }
    config_.quickBootCount = 0;
    return save();
}

} // namespace lumiwatt
