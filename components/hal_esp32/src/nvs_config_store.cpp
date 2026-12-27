#include "openpanzer/nvs_config_store.hpp"

#include "nvs_flash.h"
#include "nvs.h"

#include <cstddef>
#include <cstring>

namespace openpanzer {
namespace {

constexpr char kNamespace[] = "openpanzer";
constexpr char kKey[] = "config";
constexpr std::uint32_t kBlobMagic = 0x504F5A43U;
constexpr std::size_t kBlobSize = 28U;

struct ConfigBlob {
    std::uint32_t magic;
    std::uint32_t schemaVersion;
    std::uint32_t accelPermillePerSecond;
    std::uint32_t batteryCalMilli;
    std::uint16_t turretZeroRaw;
    std::uint16_t turretMaxDuty;
    std::int16_t gunMinDeg;
    std::int16_t gunMaxDeg;
    std::uint8_t gunProfilePresent;
    std::uint8_t motorInvertLeft;
    std::uint8_t motorInvertRight;
    std::uint8_t turretInvert;
};

void encode(ConfigBlob& blob, const Config& config) {
    blob.magic = kBlobMagic;
    blob.schemaVersion = config.schemaVersion;
    blob.accelPermillePerSecond = config.accelPermillePerSecond;
    blob.batteryCalMilli =
        static_cast<std::uint32_t>(config.batteryCalFactor * 1000.0F);
    blob.turretZeroRaw = config.turretZeroRaw;
    blob.turretMaxDuty = config.turretMaxDuty;
    blob.gunProfilePresent =
        config.gunProfile.has_value() ? 1U : 0U;
    blob.gunMinDeg =
        config.gunProfile.has_value() ? config.gunProfile->minDeg : 0;
    blob.gunMaxDeg =
        config.gunProfile.has_value() ? config.gunProfile->maxDeg : 0;
    blob.motorInvertLeft = config.motorInvertLeft ? 1U : 0U;
    blob.motorInvertRight = config.motorInvertRight ? 1U : 0U;
    blob.turretInvert = config.turretInvert ? 1U : 0U;
}

bool decode(const ConfigBlob& blob, Config& config) {
    if (blob.magic != kBlobMagic ||
        blob.schemaVersion != kConfigSchemaVersion ||
        blob.gunProfilePresent > 1U ||
        blob.motorInvertLeft > 1U ||
        blob.motorInvertRight > 1U ||
        blob.turretInvert > 1U) {
        return false;
    }
    config.schemaVersion = blob.schemaVersion;
    config.accelPermillePerSecond = blob.accelPermillePerSecond;
    config.batteryCalFactor =
        static_cast<float>(blob.batteryCalMilli) / 1000.0F;
    config.turretZeroRaw = blob.turretZeroRaw;
    config.turretMaxDuty = blob.turretMaxDuty;
    config.gunProfile.reset();
    if (blob.gunProfilePresent != 0U) {
        config.gunProfile = GunProfile{blob.gunMinDeg, blob.gunMaxDeg};
    }
    config.motorInvertLeft = blob.motorInvertLeft != 0U;
    config.motorInvertRight = blob.motorInvertRight != 0U;
    config.turretInvert = blob.turretInvert != 0U;
    return validateConfig(config);
}

} // namespace

NvsConfigStore::NvsConfigStore() = default;

ConfigStoreStatus NvsConfigStore::load(Config& config) {
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kNamespace, NVS_READONLY, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ConfigStoreStatus::NotFound;
    }
    if (err != ESP_OK) {
        return ConfigStoreStatus::ReadError;
    }

    ConfigBlob blob{};
    std::size_t size = kBlobSize;
    err = nvs_get_blob(handle, kKey, &blob, &size);
    nvs_close(handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        return ConfigStoreStatus::NotFound;
    }
    if (err != ESP_OK || size != kBlobSize) {
        return ConfigStoreStatus::Corrupt;
    }
    return decode(blob, config)
               ? ConfigStoreStatus::Ok
               : ConfigStoreStatus::Corrupt;
}

ConfigStoreStatus NvsConfigStore::save(const Config& config) {
    if (!validateConfig(config)) {
        return ConfigStoreStatus::Corrupt;
    }
    nvs_handle_t handle = 0;
    esp_err_t err = nvs_open(kNamespace, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return ConfigStoreStatus::WriteError;
    }

    ConfigBlob blob{};
    encode(blob, config);
    err = nvs_set_blob(handle, kKey, &blob, kBlobSize);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err == ESP_OK
               ? ConfigStoreStatus::Ok
               : ConfigStoreStatus::WriteError;
}

} // namespace openpanzer
