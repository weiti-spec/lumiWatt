#ifndef LUMIWATT_CORE_CONFIG_H
#define LUMIWATT_CORE_CONFIG_H

#include "core/error_codes.h"
#include "core/provisioning.h"
#include "core/storage_interface.h"
#include <stddef.h>
#include <stdint.h>

namespace lumiwatt {

constexpr uint32_t CONFIG_MAGIC = 0x4C574346UL; // "LWCF"
constexpr uint16_t CONFIG_SCHEMA_VERSION = 2;
constexpr uint8_t  POWER_CYCLE_RESET_THRESHOLD = 5;
constexpr const char DEFAULT_WEB_PIN[] = "123456";

#ifndef LUMIWATT_LANG
#define LUMIWATT_LANG "en"
#endif

constexpr const char DEFAULT_OTA_MANIFEST_URL[] =
    "https://raw.githubusercontent.com/weiti-spec/lumiWatt/main/.release/latest.json";
constexpr const char DEFAULT_OTA_BASE_URL[] =
    "https://raw.githubusercontent.com/weiti-spec/lumiWatt/main/.release/";

enum class OtaMode : uint8_t {
    Off = 0,
    Notify = 1,
    Auto = 2
};

enum class MeterProtocol : uint8_t {
    Sml = 0,
    D0 = 1
};

struct __attribute__((packed)) ConfigData {
    // Identity & boot state
    char     deviceName[33];
    uint8_t  factoryReset;
    uint8_t  quickBootCount;

    // Home Wi-Fi
    char     wifiSsid[33];
    char     wifiPass[65];
    uint8_t  wifiStaticIp;
    uint8_t  ip[4];
    uint8_t  gateway[4];
    uint8_t  subnet[4];
    uint8_t  dns[4];

    // Backup Config AP
    char     apSsid[33];
    char     apPass[65];

    // Meter configuration
    char     meterProfileId[20];
    uint8_t  customProtocol; // 0 = SML, 1 = D0
    uint32_t customBaud;
    uint8_t  obisImport[6];
    uint8_t  obisExport[6];
    uint8_t  obisPower[6];
    uint8_t  irTxInvert;
    uint8_t  hideExportInUi;

    // MQTT
    uint8_t  mqttEnabled;
    char     mqttHost[65];
    uint16_t mqttPort;
    char     mqttUser[33];
    char     mqttPass[65];
    char     mqttBaseTopic[49];
    uint16_t mqttIntervalSec;
    uint8_t  mqttRetain;
    uint8_t  mqttTlsEnabled;
    uint8_t  mqttTlsInsecure;
    char     mqttTlsFingerprint[65];
    char     mqttCaCert[1536];

    // Home Assistant Discovery
    uint8_t  haDiscoveryEnabled;
    char     haDiscoveryPrefix[33];

    // Logging / UDP Syslog
    uint8_t  logLevel;
    uint8_t  syslogEnabled;
    char     syslogHost[65];
    uint16_t syslogPort;

    // OTA & 2-stage handoff
    uint8_t  otaMode; // 0 = Off, 1 = Notify, 2 = Auto
    char     otaTargetLang[4];
    char     otaManifestUrl[129];
    char     otaBaseUrl[129];
    uint8_t  otaPending;
    char     otaPendingPath[97];
    char     otaPendingSha256[65];
    uint32_t otaPendingSize;

    // Web UI PIN lock (schema v2)
    uint8_t  webPinEnabled;
    char     webPin[13];
};

struct __attribute__((packed)) ConfigRecordHeader {
    uint32_t magic;
    uint16_t schemaVersion;
    uint16_t payloadSize;
    uint32_t revision;
};

struct __attribute__((packed)) ConfigRecord {
    ConfigRecordHeader header;
    ConfigData data;
    uint32_t crc32;
};

static_assert(sizeof(ConfigRecord) <= LW_FLASH_SECTOR_SIZE, "ConfigRecord must fit in 4 KB sector");

void setDefaultConfig(ConfigData& cfg);
bool isSupportedLang(const char* lang);
bool isValidWebPin(const char* pin);
bool constantTimeStrEquals(const char* a, const char* b);
ErrorCode validateConfig(const ConfigData& cfg);

class ConfigStore {
public:
    explicit ConfigStore(IBlockStorage& storage);

    bool load();
    bool save();
    bool factoryReset();

    // Returns true if provisioning block was imported and saved.
    bool applyProvisioningIfNeeded(const ProvisioningBlock& blk);

    // Returns true if power-cycle reset threshold reached (clears Home Wi-Fi & saves).
    bool handleQuickBootCounter();
    bool clearQuickBootCounter();

    ConfigData& data() { return config_; }
    const ConfigData& data() const { return config_; }
    bool hasPersistedConfig() const { return hasPersisted_; }
    bool wasMigrated() const { return migrated_; }
    uint32_t revision() const { return revision_; }
    uint8_t activeSector() const { return activeSector_; }

private:
    bool readAndValidateSector(uint32_t addr, ConfigRecordHeader& hdr, ConfigData& outData, bool& outMigrated);
    uint32_t sectorAddress(uint8_t idx) const {
        return idx == 0 ? FLASH_CONFIG_SECTOR_0 : FLASH_CONFIG_SECTOR_1;
    }

    IBlockStorage& storage_;
    ConfigData config_;
    bool hasPersisted_;
    bool migrated_;
    uint32_t revision_;
    uint8_t activeSector_;
};

} // namespace lumiwatt

#endif // LUMIWATT_CORE_CONFIG_H
