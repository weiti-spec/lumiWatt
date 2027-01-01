#ifndef LUMIWATT_CORE_ERROR_CODES_H
#define LUMIWATT_CORE_ERROR_CODES_H

#include <stdint.h>

namespace lumiwatt {

enum class ErrorCode : uint8_t {
    Ok = 0,
    InvalidArgument,
    CrcMismatch,
    StorageIoFailed,
    StorageOutOfBounds,
    SchemaUnsupported,
    SmlCrcInvalid,
    SmlMalformed,
    SmlFrameOverflow,
    D0Malformed,
    WifiTimeout,
    WifiUnavailable,
    OtaInvalidManifest,
    OtaSha256Mismatch,
    OtaTooLarge,
    OtaHttpFailed,
    OtaUnsupported,
    PinInvalid,
    PinBusy,
    MqttConnectFailed,
    MqttBadCredentials,
    MqttUnauthorized,
    MqttBrokerUnreachable,
    TlsUnsupported,
    FactoryResetConfirmRequired,
    AuthUnauthorized,
    AuthInvalidPin,
    AuthLocked,
    WebPinInvalid
};

constexpr const char* errorKey(ErrorCode code) {
    switch (code) {
        case ErrorCode::Ok:                          return "common.ok";
        case ErrorCode::InvalidArgument:             return "error.invalid_argument";
        case ErrorCode::CrcMismatch:                 return "error.crc_mismatch";
        case ErrorCode::StorageIoFailed:             return "storage.error.io_failed";
        case ErrorCode::StorageOutOfBounds:          return "storage.error.out_of_bounds";
        case ErrorCode::SchemaUnsupported:           return "storage.error.schema_unsupported";
        case ErrorCode::SmlCrcInvalid:               return "meter.error.sml_crc_invalid";
        case ErrorCode::SmlMalformed:                return "meter.error.sml_malformed";
        case ErrorCode::SmlFrameOverflow:            return "meter.error.sml_overflow";
        case ErrorCode::D0Malformed:                 return "meter.error.d0_malformed";
        case ErrorCode::WifiTimeout:                 return "wifi.error.connect_timeout";
        case ErrorCode::WifiUnavailable:             return "wifi.error.unavailable";
        case ErrorCode::OtaInvalidManifest:          return "ota.error.invalid_manifest";
        case ErrorCode::OtaSha256Mismatch:           return "ota.error.sha256_mismatch";
        case ErrorCode::OtaTooLarge:                 return "ota.error.too_large";
        case ErrorCode::OtaHttpFailed:               return "ota.error.http_failed";
        case ErrorCode::OtaUnsupported:              return "ota.error.unsupported";
        case ErrorCode::PinInvalid:                  return "pin.error.invalid";
        case ErrorCode::PinBusy:                     return "pin.error.busy";
        case ErrorCode::MqttConnectFailed:           return "mqtt.error.connect_failed";
        case ErrorCode::MqttBadCredentials:          return "mqtt.error.bad_credentials";
        case ErrorCode::MqttUnauthorized:            return "mqtt.error.unauthorized";
        case ErrorCode::MqttBrokerUnreachable:       return "mqtt.error.broker_unreachable";
        case ErrorCode::TlsUnsupported:              return "mqtt.error.tls_unsupported";
        case ErrorCode::FactoryResetConfirmRequired: return "reset.error.confirm_required";
        case ErrorCode::AuthUnauthorized:            return "auth.error.unauthorized";
        case ErrorCode::AuthInvalidPin:              return "auth.error.invalid_pin";
        case ErrorCode::AuthLocked:                  return "auth.error.locked";
        case ErrorCode::WebPinInvalid:               return "auth.error.web_pin_invalid";
    }
    return "error.unknown";
}

constexpr ErrorCode mapMqttRcToError(int rc) {
    switch (rc) {
        case 0:  return ErrorCode::Ok;
        case 4:  return ErrorCode::MqttBadCredentials;
        case 5:  return ErrorCode::MqttUnauthorized;
        case -4:
        case -2:
        case 3:  return ErrorCode::MqttBrokerUnreachable;
        default: return ErrorCode::MqttConnectFailed;
    }
}

} // namespace lumiwatt

#endif // LUMIWATT_CORE_ERROR_CODES_H
