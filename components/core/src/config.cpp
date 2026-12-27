#include "openpanzer/config.hpp"

namespace openpanzer {

Config defaultConfig() noexcept {
    Config config;
    config.schemaVersion = kConfigSchemaVersion;
    config.accelPermillePerSecond = 2000U;
    config.batteryCalFactor = 1.0F;
    config.turretZeroRaw = 0U;
    config.turretMaxDuty = 1023U;
    config.gunProfile.reset();
    config.motorInvertLeft = false;
    config.motorInvertRight = false;
    config.turretInvert = false;
    return config;
}

bool validateConfig(const Config& config) noexcept {
    if (config.schemaVersion != kConfigSchemaVersion) {
        return false;
    }
    if (config.accelPermillePerSecond < 100U ||
        config.accelPermillePerSecond > 10000U) {
        return false;
    }
    if (config.batteryCalFactor < 0.9F ||
        config.batteryCalFactor > 1.1F) {
        return false;
    }
    if (config.turretZeroRaw > 4095U ||
        config.turretMaxDuty > 1023U) {
        return false;
    }
    if (config.gunProfile.has_value()) {
        const GunProfile profile = *config.gunProfile;
        if (profile.minDeg > 0 || profile.maxDeg < 0 ||
            profile.minDeg >= profile.maxDeg) {
            return false;
        }
    }
    return true;
}

ConfigManager::ConfigManager() noexcept
    : config_(defaultConfig()) {}

bool ConfigManager::load(IConfigStore& store) {
    Config loaded = defaultConfig();
    const ConfigStoreStatus status = store.load(loaded);

    if (status == ConfigStoreStatus::Ok) {
        if (validateConfig(loaded)) {
            config_ = loaded;
            errorFlag_ = false;
            return true;
        }
        config_ = defaultConfig();
        errorFlag_ = true;
        return false;
    }

    config_ = defaultConfig();
    if (status == ConfigStoreStatus::NotFound) {
        errorFlag_ = false;
        return true;
    }
    errorFlag_ = true;
    return false;
}

bool ConfigManager::update(IConfigStore& store, const Config& update) {
    if (!validateConfig(update)) {
        errorFlag_ = true;
        return false;
    }
    if (store.save(update) != ConfigStoreStatus::Ok) {
        errorFlag_ = true;
        return false;
    }
    config_ = update;
    errorFlag_ = false;
    return true;
}

} // namespace openpanzer
