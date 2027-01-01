#include <unity.h>
#include <stddef.h>
#include <string.h>
#include <vector>

#include "core/config.h"
#include "core/crc32.h"
#include "core/d0_parser.h"
#include "core/hardware.h"
#include "core/meter_profiles.h"
#include "core/pin_sequencer.h"
#include "core/provisioning.h"
#include "core/ring_logger.h"
#include "core/sml_parser.h"
#include "core/time_utils.h"

using namespace lumiwatt;

class MockFlash : public IBlockStorage {
public:
    MockFlash() {
        mem_.assign(FLASH_USER_DATA_END - FLASH_USER_DATA_START, 0xFF);
    }
    bool read(uint32_t offset, uint8_t* buf, size_t len) override {
        if (!inRange(offset, len)) return false;
        memcpy(buf, &mem_[offset - FLASH_USER_DATA_START], len);
        return true;
    }
    bool write(uint32_t offset, const uint8_t* buf, size_t len) override {
        if (!inRange(offset, len)) return false;
        const size_t base = offset - FLASH_USER_DATA_START;
        for (size_t i = 0; i < len; ++i) {
            // Simulate NOR flash 1->0 bit programming
            mem_[base + i] &= buf[i];
        }
        return true;
    }
    bool eraseSector(uint32_t offset) override {
        if (!inRange(offset, LW_FLASH_SECTOR_SIZE)) return false;
        memset(&mem_[offset - FLASH_USER_DATA_START], 0xFF, LW_FLASH_SECTOR_SIZE);
        return true;
    }
    void corruptByte(uint32_t offset) {
        if (inRange(offset, 1)) mem_[offset - FLASH_USER_DATA_START] ^= 0x55;
    }
private:
    bool inRange(uint32_t offset, size_t len) const {
        return offset >= FLASH_USER_DATA_START &&
               offset < FLASH_USER_DATA_END &&
               len <= (FLASH_USER_DATA_END - offset);
    }
    std::vector<uint8_t> mem_;
};

// Build a synthetic SML 1.04 frame with real CRC-16/X-25 containing given list entries.
static std::vector<uint8_t> makeSmlEntry(const uint8_t obis[6], uint8_t unit, int8_t scaler, int32_t value) {
    std::vector<uint8_t> e;
    e.push_back(0x77); // list of 7
    e.push_back(0x07); // octet string len 6
    e.insert(e.end(), obis, obis + 6);
    e.push_back(0x01); // status empty
    e.push_back(0x01); // valTime empty
    e.push_back(0x62); e.push_back(unit); // uint8 unit
    e.push_back(0x52); e.push_back(static_cast<uint8_t>(scaler)); // int8 scaler
    // int32 value (big-endian)
    e.push_back(0x55);
    e.push_back(static_cast<uint8_t>((value >> 24) & 0xFF));
    e.push_back(static_cast<uint8_t>((value >> 16) & 0xFF));
    e.push_back(static_cast<uint8_t>((value >> 8) & 0xFF));
    e.push_back(static_cast<uint8_t>(value & 0xFF));
    e.push_back(0x01); // valueSignature empty
    return e;
}

static std::vector<uint8_t> wrapSmlFrame(const std::vector<uint8_t>& body) {
    std::vector<uint8_t> f = {0x1B,0x1B,0x1B,0x1B, 0x01,0x01,0x01,0x01};
    // Outer SML list wrapping entries
    f.push_back(0x71);
    f.insert(f.end(), body.begin(), body.end());
    uint8_t fill = static_cast<uint8_t>((4 - (body.size() + 1) % 4) % 4);
    for (uint8_t i = 0; i < fill; ++i) f.push_back(0x00);
    f.push_back(0x1B); f.push_back(0x1B); f.push_back(0x1B); f.push_back(0x1B);
    f.push_back(0x1A);
    f.push_back(fill);
    uint16_t crc = crc16X25Calc(f.data(), f.size());
    f.push_back(static_cast<uint8_t>(crc & 0xFF));
    f.push_back(static_cast<uint8_t>((crc >> 8) & 0xFF));
    return f;
}

void test_crc_vectors() {
    const uint8_t* s = reinterpret_cast<const uint8_t*>("123456789");
    TEST_ASSERT_EQUAL_HEX32(0xCBF43926UL, crc32Calc(s, 9));
    TEST_ASSERT_EQUAL_HEX16(0x906EU, crc16X25Calc(s, 9));
}

void test_sha256_hex_validation() {
    TEST_ASSERT_TRUE(isValidSha256Hex("0123456789abcdef0123456789abcdef0123456789abcdef0123456789ABCDEF"));
    TEST_ASSERT_FALSE(isValidSha256Hex("1234"));
    TEST_ASSERT_FALSE(isValidSha256Hex("0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdeg"));
}

void test_provisioning_block() {
    ProvisioningBlock blk{};
    memcpy(blk.magic, PROVISIONING_MAGIC, 16);
    strcpy(blk.ssid, "MeinWLAN");
    strcpy(blk.password, "Geheim1234");
    strcpy(blk.deviceName, "Hauszaehler");
    blk.wifiStaticIp = 0;
    blk.subnet[0] = 255; blk.subnet[1] = 255; blk.subnet[2] = 255; blk.subnet[3] = 0;
    blk.crc32 = computeProvisioningCrc(blk);
    TEST_ASSERT_TRUE(validateProvisioningBlock(blk));

    // Static IP valid
    blk.wifiStaticIp = 1;
    blk.ip[0] = 192; blk.ip[1] = 168; blk.ip[2] = 178; blk.ip[3] = 50;
    blk.gateway[0] = 192; blk.gateway[1] = 168; blk.gateway[2] = 178; blk.gateway[3] = 1;
    blk.crc32 = computeProvisioningCrc(blk);
    TEST_ASSERT_TRUE(validateProvisioningBlock(blk));

    // Static IP with 0.0.0.0 rejected
    blk.ip[0] = 0; blk.ip[1] = 0; blk.ip[2] = 0; blk.ip[3] = 0;
    blk.crc32 = computeProvisioningCrc(blk);
    TEST_ASSERT_FALSE(validateProvisioningBlock(blk));

    // Corrupted CRC rejected
    blk.ip[0] = 192; blk.ip[1] = 168; blk.ip[2] = 178; blk.ip[3] = 50;
    blk.crc32 = computeProvisioningCrc(blk);
    blk.password[0] ^= 1;
    TEST_ASSERT_FALSE(validateProvisioningBlock(blk));
}

void test_utc_iso8601() {
    char buf[24];
    TEST_ASSERT_FALSE(formatUtcIso8601(0, buf, sizeof(buf)));
    TEST_ASSERT_TRUE(formatUtcIso8601(1709251199UL, buf, sizeof(buf))); // 2024-02-29T23:59:59Z (leap year)
    TEST_ASSERT_EQUAL_STRING("2024-02-29T23:59:59Z", buf);
    TEST_ASSERT_TRUE(formatUtcIso8601(1798574392UL, buf, sizeof(buf))); // 2026-12-29T19:59:52Z
    TEST_ASSERT_EQUAL_STRING("2026-12-29T19:59:52Z", buf);
}

void test_sml_parser_iskra_and_crc() {
    const uint8_t oImp[6] = {1,0,1,8,0,255};
    const uint8_t oExp[6] = {1,0,2,8,0,255};
    const uint8_t oPwr[6] = {1,0,16,7,0,255};

    auto e1 = makeSmlEntry(oImp, 30, -1, 1234567); // 123.4567 kWh
    auto e2 = makeSmlEntry(oExp, 30, -1, 45678);   // 4.5678 kWh
    auto e3 = makeSmlEntry(oPwr, 27, 0, -450);     // -450 W export
    std::vector<uint8_t> body;
    body.push_back(0x73); // list of 3 entries
    body.insert(body.end(), e1.begin(), e1.end());
    body.insert(body.end(), e2.begin(), e2.end());
    body.insert(body.end(), e3.begin(), e3.end());
    auto frame = wrapSmlFrame(body);

    SmlParser parser;
    bool got = false;
    for (uint8_t b : frame) got |= parser.feedByte(b, 1000);
    TEST_ASSERT_TRUE(got);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 123.4567f, static_cast<float>(parser.reading().importKwh));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 4.5678f, static_cast<float>(parser.reading().exportKwh));
    TEST_ASSERT_FLOAT_WITHIN(0.1f, -450.0f, static_cast<float>(parser.reading().powerW));
    TEST_ASSERT_FALSE(parser.reading().pinOrInfLikelyInactive);

    // Corrupt CRC and verify rejection preserves valid reading
    frame[frame.size() - 1] ^= 0xFF;
    got = false;
    for (uint8_t b : frame) got |= parser.feedByte(b, 2000);
    TEST_ASSERT_FALSE(got);
    TEST_ASSERT_EQUAL_UINT32(1, parser.reading().crcErrors);
    TEST_ASSERT_EQUAL_UINT32(1, parser.reading().validFrames);
}

void test_sml_pin_inf_inactive_hint() {
    const uint8_t oImp[6] = {1,0,1,8,0,255};
    auto e1 = makeSmlEntry(oImp, 30, 3, 1234); // scaler 3 -> whole kWh only, no power
    auto frame = wrapSmlFrame(e1);
    SmlParser parser;
    bool got = false;
    for (uint8_t b : frame) got |= parser.feedByte(b, 1000);
    TEST_ASSERT_TRUE(got);
    TEST_ASSERT_TRUE(parser.reading().pinOrInfLikelyInactive);
}

static const uint8_t kIskraMt631Capture[512] = {
    0x1B,0x1B,0x1B,0x1B,0x01,0x01,0x01,0x01,0x76,0x05,0x12,0x86,0xDD,0x89,0x62,0x00,
    0x62,0x00,0x72,0x63,0x01,0x01,0x76,0x01,0x01,0x05,0x06,0x2C,0xF4,0x83,0x0B,0x0A,
    0x01,0x49,0x53,0x4B,0x00,0x05,0x19,0x0F,0xE7,0x72,0x62,0x01,0x65,0x06,0x2C,0xF7,
    0xE0,0x62,0x01,0x63,0x5B,0xC2,0x00,0x76,0x05,0x12,0x86,0xDD,0x8A,0x62,0x00,0x62,
    0x00,0x72,0x63,0x07,0x01,0x77,0x01,0x0B,0x0A,0x01,0x49,0x53,0x4B,0x00,0x05,0x19,
    0x0F,0xE7,0x07,0x01,0x00,0x62,0x0A,0xFF,0xFF,0x72,0x62,0x01,0x65,0x06,0x2C,0xF7,
    0xE0,0x74,0x77,0x07,0x01,0x00,0x60,0x32,0x01,0x01,0x01,0x01,0x01,0x01,0x04,0x49,
    0x53,0x4B,0x01,0x77,0x07,0x01,0x00,0x60,0x01,0x00,0xFF,0x01,0x01,0x01,0x01,0x0B,
    0x0A,0x01,0x49,0x53,0x4B,0x00,0x05,0x19,0x0F,0xE7,0x01,0x77,0x07,0x01,0x00,0x01,
    0x08,0x00,0xFF,0x65,0x00,0x1C,0x01,0x04,0x01,0x62,0x1E,0x52,0x03,0x63,0x2D,0xF2,
    0x01,0x77,0x07,0x01,0x00,0x02,0x08,0x00,0xFF,0x01,0x01,0x62,0x1E,0x52,0x03,0x63,
    0x93,0x0F,0x01,0x01,0x01,0x63,0xF2,0x4B,0x00,0x76,0x05,0x12,0x86,0xDD,0x8B,0x62,
    0x00,0x62,0x00,0x72,0x63,0x02,0x01,0x71,0x01,0x63,0xE1,0x5E,0x00,0x00,0x00,0x00,
    0x1B,0x1B,0x1B,0x1B,0x1A,0x03,0xE9,0xC6,
    0x1B,0x1B,0x1B,0x1B,0x01,0x01,0x01,0x01,0x76,0x05,0x12,0x86,0xDD,0x8C,0x62,0x00,
    0x62,0x00,0x72,0x63,0x01,0x01,0x76,0x01,0x01,0x05,0x06,0x2C,0xF4,0x84,0x0B,0x0A,
    0x01,0x49,0x53,0x4B,0x00,0x05,0x19,0x0F,0xE7,0x72,0x62,0x01,0x65,0x06,0x2C,0xF7,
    0xE1,0x62,0x01,0x63,0xED,0xCF,0x00,0x76,0x05,0x12,0x86,0xDD,0x8D,0x62,0x00,0x62,
    0x00,0x72,0x63,0x07,0x01,0x77,0x01,0x0B,0x0A,0x01,0x49,0x53,0x4B,0x00,0x05,0x19,
    0x0F,0xE7,0x07,0x01,0x00,0x62,0x0A,0xFF,0xFF,0x72,0x62,0x01,0x65,0x06,0x2C,0xF7,
    0xE1,0x74,0x77,0x07,0x01,0x00,0x60,0x32,0x01,0x01,0x01,0x01,0x01,0x01,0x04,0x49,
    0x53,0x4B,0x01,0x77,0x07,0x01,0x00,0x60,0x01,0x00,0xFF,0x01,0x01,0x01,0x01,0x0B,
    0x0A,0x01,0x49,0x53,0x4B,0x00,0x05,0x19,0x0F,0xE7,0x01,0x77,0x07,0x01,0x00,0x01,
    0x08,0x00,0xFF,0x65,0x00,0x1C,0x01,0x04,0x01,0x62,0x1E,0x52,0x03,0x63,0x2D,0xF2,
    0x01,0x77,0x07,0x01,0x00,0x02,0x08,0x00,0xFF,0x01,0x01,0x62,0x1E,0x52,0x03,0x63,
    0x93,0x0F,0x01,0x01,0x01,0x63,0xEF,0xB1,0x00,0x76,0x05,0x12,0x86,0xDD,0x8E,0x62,
    0x00,0x62,0x00,0x72,0x63,0x02,0x01,0x71,0x01,0x63,0x25,0x55,0x00,0x00,0x00,0x00,
    0x1B,0x1B,0x1B,0x1B,0x1A,0x03,0xDF,0x21,
    0x1B,0x1B,0x1B,0x1B,0x01,0x01,0x01,0x01,0x76,0x05,0x12,0x86,0xDD,0x8F,0x62,0x00,
    0x62,0x00,0x72,0x63,0x01,0x01,0x76,0x01,0x01,0x05,0x06,0x2C,0xF4,0x85,0x0B,0x0A,
    0x01,0x49,0x53,0x4B,0x00,0x05,0x19,0x0F,0xE7,0x72,0x62,0x01,0x65,0x06,0x2C,0xF7,
    0xE2,0x62,0x01,0x63,0x9D,0x7E,0x00,0x76,0x05,0x12,0x86,0xDD,0x90,0x62,0x00,0x62,
    0x00,0x72,0x63,0x07,0x01,0x77,0x01,0x0B,0x0A,0x01,0x49,0x53,0x4B,0x00,0x05,0x19
};

void test_sml_parser_real_iskra_mt631_capture() {
    SmlParser parser;
    uint32_t decodedCount = 0;
    for (size_t i = 0; i < sizeof(kIskraMt631Capture); ++i) {
        if (parser.feedByte(kIskraMt631Capture[i], 1000)) {
            ++decodedCount;
        }
    }
    TEST_ASSERT_EQUAL_UINT32(2, decodedCount);
    TEST_ASSERT_EQUAL_UINT32(2, parser.reading().validFrames);
    TEST_ASSERT_EQUAL_UINT32(0, parser.reading().crcErrors);
    TEST_ASSERT_EQUAL_UINT32(0, parser.reading().parseErrors);
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::Ok), static_cast<int>(parser.reading().lastError));
    TEST_ASSERT_TRUE(parser.reading().hasImport);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 11762.0f, static_cast<float>(parser.reading().importKwh));
    TEST_ASSERT_TRUE(parser.reading().importIsIntegerOnly);
    TEST_ASSERT_TRUE(parser.reading().hasExport);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 37647.0f, static_cast<float>(parser.reading().exportKwh));
    TEST_ASSERT_FALSE(parser.reading().hasPower);
    TEST_ASSERT_TRUE(parser.reading().pinOrInfLikelyInactive);
}

void test_sml_parser_resync_and_nested_valtime() {
    // 1. Truncated frame prefix immediately followed by real Iskra MT631 frame (216 bytes)
    const uint8_t prefix[] = {0x1B,0x1B,0x1B,0x1B,0x01,0x01,0x01,0x01,0x76,0x05,0x12,0x86};
    SmlParser resyncParser;
    bool got = false;
    for (uint8_t b : prefix) got |= resyncParser.feedByte(b, 500);
    TEST_ASSERT_FALSE(got);
    for (size_t i = 0; i < 216; ++i) got |= resyncParser.feedByte(kIskraMt631Capture[i], 1000);
    TEST_ASSERT_TRUE(got);
    TEST_ASSERT_EQUAL_UINT32(1, resyncParser.reading().validFrames);
    TEST_ASSERT_EQUAL_UINT32(0, resyncParser.reading().crcErrors);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 11762.0f, static_cast<float>(resyncParser.reading().importKwh));

    // 2. Entry with 2-level nested valTime (localTimestamp) followed by power entry
    const uint8_t oImp[6] = {1,0,1,8,0,255};
    const uint8_t oPwr[6] = {1,0,16,7,0,255};
    std::vector<uint8_t> e1 = {
        0x77, // list of 7
        0x07, oImp[0], oImp[1], oImp[2], oImp[3], oImp[4], oImp[5],
        0x01, // status empty
        0x72, 0x62, 0x03, 0x73, 0x65, 0x01, 0x02, 0x03, 0x04, 0x53, 0x00, 0x3C, 0x53, 0x00, 0x00, // nested localTimestamp
        0x62, 30, // unit Wh
        0x52, 0xFF, // scaler -1
        0x55, 0x00, 0x01, 0xE2, 0x40, // 123456 -> 12.3456 kWh
        0x01 // valueSignature empty
    };
    auto e2 = makeSmlEntry(oPwr, 27, 0, 320);
    std::vector<uint8_t> body;
    body.push_back(0x72); // list of 2 entries
    body.insert(body.end(), e1.begin(), e1.end());
    body.insert(body.end(), e2.begin(), e2.end());
    auto frame = wrapSmlFrame(body);

    SmlParser nestedParser;
    got = false;
    for (uint8_t b : frame) got |= nestedParser.feedByte(b, 1000);
    TEST_ASSERT_TRUE(got);
    TEST_ASSERT_TRUE(nestedParser.reading().hasImport);
    TEST_ASSERT_TRUE(nestedParser.reading().hasPower);
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 320.0f, static_cast<float>(nestedParser.reading().powerW));
}

void test_d0_parser() {
    D0Parser d0;
    const char* msg = "1-0:1.8.0*255(1234.567*kWh)\r\n1-0:2.8.0*255(12.340*kWh)\r\n1-0:16.7.0*255(0.450*kW)\r\n";
    for (const char* p = msg; *p; ++p) d0.feedByte(static_cast<uint8_t>(*p), 500);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1234.567f, static_cast<float>(d0.reading().importKwh));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 12.340f, static_cast<float>(d0.reading().exportKwh));
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 450.0f, static_cast<float>(d0.reading().powerW));
}

void test_config_pingpong_and_powerloss() {
    MockFlash flash;
    ConfigStore store(flash);
    TEST_ASSERT_FALSE(store.load());

    strcpy(store.data().deviceName, "First");
    TEST_ASSERT_TRUE(store.save());
    TEST_ASSERT_EQUAL_UINT8(0, store.activeSector());

    strcpy(store.data().deviceName, "Second");
    TEST_ASSERT_TRUE(store.save());
    TEST_ASSERT_EQUAL_UINT8(1, store.activeSector());

    // Simulate power loss corrupting sector 1
    flash.corruptByte(FLASH_CONFIG_SECTOR_1 + 20);
    ConfigStore reload(flash);
    TEST_ASSERT_TRUE(reload.load());
    TEST_ASSERT_EQUAL_STRING("First", reload.data().deviceName);
}

void test_config_provisioning_priority_and_factory_reset() {
    ProvisioningBlock blk{};
    memcpy(blk.magic, PROVISIONING_MAGIC, 16);
    strcpy(blk.ssid, "EmbeddedSSID");
    strcpy(blk.password, "EmbeddedPass");
    strcpy(blk.deviceName, "EmbeddedName");
    blk.wifiStaticIp = 1;
    blk.ip[0] = 192; blk.ip[1] = 168; blk.ip[2] = 1; blk.ip[3] = 55;
    blk.gateway[0] = 192; blk.gateway[1] = 168; blk.gateway[2] = 1; blk.gateway[3] = 1;
    blk.subnet[0] = 255; blk.subnet[1] = 255; blk.subnet[2] = 255; blk.subnet[3] = 0;
    // Leave dns = 0.0.0.0 to verify automatic fallback to gateway
    blk.crc32 = computeProvisioningCrc(blk);

    MockFlash flash;
    ConfigStore store(flash);
    store.load();
    // 1. Virgin flash imports embedded block once (including static IP + DNS fallback)
    TEST_ASSERT_TRUE(store.applyProvisioningIfNeeded(blk));
    TEST_ASSERT_EQUAL_STRING("EmbeddedSSID", store.data().wifiSsid);
    TEST_ASSERT_EQUAL_UINT8(1, store.data().wifiStaticIp);
    TEST_ASSERT_EQUAL_UINT8(55, store.data().ip[3]);
    TEST_ASSERT_EQUAL_UINT8(1, store.data().gateway[3]);
    TEST_ASSERT_EQUAL_UINT8(1, store.data().dns[3]);

    // 2. Existing config wins over embedded block
    strcpy(store.data().wifiSsid, "UserChanged");
    store.save();
    ConfigStore reload(flash);
    reload.load();
    TEST_ASSERT_FALSE(reload.applyProvisioningIfNeeded(blk));
    TEST_ASSERT_EQUAL_STRING("UserChanged", reload.data().wifiSsid);

    // 3. Factory reset blocks re-import
    TEST_ASSERT_TRUE(reload.factoryReset());
    TEST_ASSERT_FALSE(reload.applyProvisioningIfNeeded(blk));
    TEST_ASSERT_EQUAL_STRING("", reload.data().wifiSsid);
}

void test_power_cycle_reset() {
    MockFlash flash;
    ConfigStore store(flash);
    store.load();
    strcpy(store.data().wifiSsid, "Home");
    store.data().webPinEnabled = 1;
    store.save();

    for (int i = 0; i < 4; ++i) {
        TEST_ASSERT_FALSE(store.handleQuickBootCounter());
    }
    TEST_ASSERT_TRUE(store.handleQuickBootCounter());
    TEST_ASSERT_EQUAL_STRING("", store.data().wifiSsid);
    TEST_ASSERT_EQUAL_UINT8(0, store.data().webPinEnabled);
    TEST_ASSERT_EQUAL_UINT8(0, store.data().quickBootCount);
}

void test_web_pin_validation_and_constant_time() {
    ConfigData cfg;
    setDefaultConfig(cfg);
    TEST_ASSERT_EQUAL_UINT8(0, cfg.webPinEnabled);
    TEST_ASSERT_EQUAL_STRING("123456", cfg.webPin);

    const char* validPins[] = {"1234", "123456", "000000000000"};
    for (const char* p : validPins) {
        TEST_ASSERT_TRUE(isValidWebPin(p));
        strcpy(cfg.webPin, p);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::Ok), static_cast<int>(validateConfig(cfg)));
    }

    const char* invalidPins[] = {"", "123", "12a456"};
    for (const char* p : invalidPins) {
        TEST_ASSERT_FALSE(isValidWebPin(p));
        strcpy(cfg.webPin, p);
        TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::WebPinInvalid), static_cast<int>(validateConfig(cfg)));
    }
    TEST_ASSERT_FALSE(isValidWebPin("1234567890123"));
    // Non-NUL-terminated webPin buffer must be rejected as InvalidArgument
    memset(cfg.webPin, '1', sizeof(cfg.webPin));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::InvalidArgument), static_cast<int>(validateConfig(cfg)));

    TEST_ASSERT_TRUE(constantTimeStrEquals("123456", "123456"));
    TEST_ASSERT_FALSE(constantTimeStrEquals("123456", "123457"));
    TEST_ASSERT_FALSE(constantTimeStrEquals("1234", "123456"));
    TEST_ASSERT_TRUE(constantTimeStrEquals("", ""));
    TEST_ASSERT_FALSE(constantTimeStrEquals(nullptr, "123456"));
    TEST_ASSERT_FALSE(constantTimeStrEquals("123456", nullptr));
}

void test_config_v1_to_v2_migration() {
    MockFlash flash;
    const size_t v1PayloadSize = offsetof(ConfigData, webPinEnabled);
    ConfigData v1Data;
    setDefaultConfig(v1Data);
    strcpy(v1Data.deviceName, "OldV1Meter");
    strcpy(v1Data.wifiSsid, "LegacyWiFi");
    v1Data.mqttIntervalSec = 5;

    std::vector<uint8_t> raw(sizeof(ConfigRecordHeader) + v1PayloadSize + sizeof(uint32_t), 0);
    ConfigRecordHeader hdr{};
    hdr.magic = CONFIG_MAGIC;
    hdr.schemaVersion = 1;
    hdr.payloadSize = static_cast<uint16_t>(v1PayloadSize);
    hdr.revision = 7;
    memcpy(raw.data(), &hdr, sizeof(hdr));
    memcpy(raw.data() + sizeof(hdr), &v1Data, v1PayloadSize);
    const uint32_t crc = crc32Calc(raw.data(), sizeof(hdr) + v1PayloadSize);
    memcpy(raw.data() + sizeof(hdr) + v1PayloadSize, &crc, sizeof(crc));

    TEST_ASSERT_TRUE(flash.eraseSector(FLASH_CONFIG_SECTOR_0));
    TEST_ASSERT_TRUE(flash.write(FLASH_CONFIG_SECTOR_0, raw.data(), raw.size()));

    ConfigStore migrated(flash);
    TEST_ASSERT_TRUE(migrated.load());
    TEST_ASSERT_EQUAL_STRING("OldV1Meter", migrated.data().deviceName);
    TEST_ASSERT_EQUAL_STRING("LegacyWiFi", migrated.data().wifiSsid);
    TEST_ASSERT_EQUAL_UINT16(5U, migrated.data().mqttIntervalSec);
    TEST_ASSERT_EQUAL_UINT8(0, migrated.data().webPinEnabled);
    TEST_ASSERT_EQUAL_STRING("123456", migrated.data().webPin);

    // Reload migrated v2 record cleanly
    ConfigStore reload(flash);
    TEST_ASSERT_TRUE(reload.load());
    TEST_ASSERT_FALSE(reload.wasMigrated());
    TEST_ASSERT_EQUAL_STRING("OldV1Meter", reload.data().deviceName);
    TEST_ASSERT_EQUAL_STRING("123456", reload.data().webPin);
}

void test_mqtt_interval_validation() {
    ConfigData cfg;
    setDefaultConfig(cfg);
    const uint16_t validIntervals[] = {1, 2, 5, 10, 15, 30, 60, 300, 3600};
    for (uint16_t sec : validIntervals) {
        cfg.mqttIntervalSec = sec;
        TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::Ok), static_cast<int>(validateConfig(cfg)));
    }
    cfg.mqttIntervalSec = 0;
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::InvalidArgument), static_cast<int>(validateConfig(cfg)));
    cfg.mqttIntervalSec = 3601;
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::InvalidArgument), static_cast<int>(validateConfig(cfg)));
}

void test_pin_sequencer_iskra_mt631() {
    struct Pulse {
        uint32_t onMs;
        uint32_t durMs;
        uint32_t offAfterMs;
    };

    auto runSeq = [](const char* pin, bool enableInf, bool disablePin, uint8_t infSteps) -> std::vector<Pulse> {
        const MeterProfile* prof = findMeterProfile("iskra_mt631");
        PinSequencer seq;
        TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::Ok),
                              static_cast<int>(seq.start(pin, prof->pinTiming, enableInf, disablePin, infSteps, 0)));
        std::vector<Pulse> pulses;
        bool ledOn = false;
        uint32_t curOn = 0;
        uint32_t curOff = 0;
        for (uint32_t t = 0; t <= 120000UL && seq.isActive(); t += 10UL) {
            const PinStepOutput out = seq.step(t);
            if (out.ledChanged) {
                if (out.ledOn && !ledOn) {
                    if (!pulses.empty()) {
                        pulses.back().offAfterMs = t - curOff;
                    }
                    curOn = t;
                    ledOn = true;
                } else if (!out.ledOn && ledOn) {
                    pulses.push_back({curOn, t - curOn, 0});
                    curOff = t;
                    ledOn = false;
                }
            }
        }
        TEST_ASSERT_FALSE(seq.isActive());
        return pulses;
    };

    // 1. PIN "1023", 2-dir (12 steps to InF), disablePin=true
    const auto p1 = runSeq("1023", true, true, 12);
    TEST_ASSERT_EQUAL_UINT32(23, static_cast<uint32_t>(p1.size()));
    TEST_ASSERT_EQUAL_UINT32(2200, p1[0].offAfterMs); // wake1 -> wake2
    TEST_ASSERT_EQUAL_UINT32(900, p1[1].offAfterMs);  // wake2 -> digit0 (1) < 3000ms
    TEST_ASSERT_EQUAL_UINT32(7200, p1[2].offAfterMs); // digit0 (1) confirm + skip digit1 (0) -> digit2
    TEST_ASSERT_EQUAL_UINT32(5800, p1[20].durMs);     // InF confirm pulse
    TEST_ASSERT_EQUAL_UINT32(5800, p1[22].durMs);     // PIn confirm pulse

    // 2. PIN "0456" (leading zero), 1-dir (8 steps to InF), disablePin=false
    const auto p2 = runSeq("0456", true, false, 8);
    TEST_ASSERT_EQUAL_UINT32(26, static_cast<uint32_t>(p2.size()));
    TEST_ASSERT_EQUAL_UINT32(3600, p2[1].offAfterMs); // wake2 -> digit1 (confirm leading 0)
    TEST_ASSERT_EQUAL_UINT32(5800, p2[25].durMs);     // InF confirm pulse

    // 3. Validation & busy rejection
    const MeterProfile* prof = findMeterProfile("iskra_mt631");
    PinSequencer guard;
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::PinInvalid),
                          static_cast<int>(guard.start("12A4", prof->pinTiming, true, false, 8, 0)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::Ok),
                          static_cast<int>(guard.start("1234", prof->pinTiming, true, false, 8, 0)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::PinBusy),
                          static_cast<int>(guard.start("5678", prof->pinTiming, true, false, 8, 10)));
}

void test_mqtt_rc_error_mapping() {
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::Ok), static_cast<int>(mapMqttRcToError(0)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::MqttBadCredentials), static_cast<int>(mapMqttRcToError(4)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::MqttUnauthorized), static_cast<int>(mapMqttRcToError(5)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::MqttBrokerUnreachable), static_cast<int>(mapMqttRcToError(-2)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::MqttBrokerUnreachable), static_cast<int>(mapMqttRcToError(-4)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::MqttBrokerUnreachable), static_cast<int>(mapMqttRcToError(3)));
    TEST_ASSERT_EQUAL_INT(static_cast<int>(ErrorCode::MqttConnectFailed), static_cast<int>(mapMqttRcToError(-3)));
    TEST_ASSERT_EQUAL_STRING("mqtt.error.bad_credentials", errorKey(ErrorCode::MqttBadCredentials));
    TEST_ASSERT_EQUAL_STRING("mqtt.error.unauthorized", errorKey(ErrorCode::MqttUnauthorized));
    TEST_ASSERT_EQUAL_STRING("mqtt.error.broker_unreachable", errorKey(ErrorCode::MqttBrokerUnreachable));
}

void test_ring_logger() {
    RingLogger log;
    log.setMinLevel(LogLevel::Info);
    log.log(LogLevel::Debug, LogModule::System, 0, 1, "hidden");
    log.log(LogLevel::Info, LogModule::System, 0, 2, "visible");
    TEST_ASSERT_EQUAL_UINT32(1, log.count());
    LogEntry e{};
    TEST_ASSERT_TRUE(log.getEntry(0, e));
    TEST_ASSERT_EQUAL_STRING("visible", e.msg);
}

void test_flash_layout_and_hardware_defaults() {
    ConfigData cfg;
    setDefaultConfig(cfg);
#if LUMIWATT_FLASH_512K
    TEST_ASSERT_EQUAL_HEX32(0x077000UL, FLASH_CONFIG_SECTOR_0);
    TEST_ASSERT_EQUAL_HEX32(0x078000UL, FLASH_CONFIG_SECTOR_1);
    TEST_ASSERT_EQUAL_HEX32(0x077000UL, FLASH_USER_DATA_START);
    TEST_ASSERT_EQUAL_HEX32(0x079000UL, FLASH_USER_DATA_END);
    TEST_ASSERT_EQUAL_INT(0, LUMIWATT_ENABLE_TLS);
    TEST_ASSERT_EQUAL_INT(0, LUMIWATT_ENABLE_OTA);
    TEST_ASSERT_EQUAL_UINT16(512U, LUMIWATT_FLASH_SIZE_KB);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(OtaMode::Off), cfg.otaMode);
#else
    TEST_ASSERT_EQUAL_HEX32(0x0F7000UL, FLASH_CONFIG_SECTOR_0);
    TEST_ASSERT_EQUAL_HEX32(0x0F8000UL, FLASH_CONFIG_SECTOR_1);
    TEST_ASSERT_EQUAL_HEX32(0x0F7000UL, FLASH_USER_DATA_START);
    TEST_ASSERT_EQUAL_HEX32(0x0F9000UL, FLASH_USER_DATA_END);
    TEST_ASSERT_EQUAL_INT(1, LUMIWATT_ENABLE_TLS);
    TEST_ASSERT_EQUAL_INT(1, LUMIWATT_ENABLE_OTA);
    TEST_ASSERT_EQUAL_UINT16(1024U, LUMIWATT_FLASH_SIZE_KB);
    TEST_ASSERT_EQUAL_UINT8(static_cast<uint8_t>(OtaMode::Notify), cfg.otaMode);
#endif
    TEST_ASSERT_EQUAL_UINT16(2U, cfg.mqttIntervalSec);
    TEST_ASSERT_EQUAL_UINT8(0, cfg.webPinEnabled);
    TEST_ASSERT_EQUAL_STRING("123456", cfg.webPin);
    TEST_ASSERT_EQUAL_STRING("mqtt.error.tls_unsupported", errorKey(ErrorCode::TlsUnsupported));
    TEST_ASSERT_EQUAL_STRING("ota.error.unsupported", errorKey(ErrorCode::OtaUnsupported));
}

int main() {
    UNITY_BEGIN();
    RUN_TEST(test_flash_layout_and_hardware_defaults);
    RUN_TEST(test_crc_vectors);
    RUN_TEST(test_sha256_hex_validation);
    RUN_TEST(test_provisioning_block);
    RUN_TEST(test_utc_iso8601);
    RUN_TEST(test_sml_parser_iskra_and_crc);
    RUN_TEST(test_sml_pin_inf_inactive_hint);
    RUN_TEST(test_sml_parser_real_iskra_mt631_capture);
    RUN_TEST(test_sml_parser_resync_and_nested_valtime);
    RUN_TEST(test_pin_sequencer_iskra_mt631);
    RUN_TEST(test_d0_parser);
    RUN_TEST(test_config_pingpong_and_powerloss);
    RUN_TEST(test_config_provisioning_priority_and_factory_reset);
    RUN_TEST(test_power_cycle_reset);
    RUN_TEST(test_web_pin_validation_and_constant_time);
    RUN_TEST(test_config_v1_to_v2_migration);
    RUN_TEST(test_mqtt_interval_validation);
    RUN_TEST(test_mqtt_rc_error_mapping);
    RUN_TEST(test_ring_logger);
    return UNITY_END();
}
