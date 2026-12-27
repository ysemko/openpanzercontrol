#pragma once

#include <cstdint>
#include <optional>

namespace openpanzer {

inline constexpr std::uint32_t kConfigSchemaVersion = 1U;

struct GunProfile {
    std::int16_t minDeg = 0;
    std::int16_t maxDeg = 0;

    friend constexpr bool operator==(const GunProfile&, const GunProfile&) = default;
};

struct Config {
    std::uint32_t schemaVersion = kConfigSchemaVersion;
    std::uint32_t accelPermillePerSecond = 2000U;
    float batteryCalFactor = 1.0F;
    std::uint16_t turretZeroRaw = 0U;
    std::uint16_t turretMaxDuty = 1023U;
    std::optional<GunProfile> gunProfile;
    bool motorInvertLeft = false;
    bool motorInvertRight = false;
    bool turretInvert = false;

    friend bool operator==(const Config& lhs, const Config& rhs) noexcept {
        return lhs.schemaVersion == rhs.schemaVersion &&
               lhs.accelPermillePerSecond == rhs.accelPermillePerSecond &&
               lhs.batteryCalFactor == rhs.batteryCalFactor &&
               lhs.turretZeroRaw == rhs.turretZeroRaw &&
               lhs.turretMaxDuty == rhs.turretMaxDuty &&
               lhs.gunProfile == rhs.gunProfile &&
               lhs.motorInvertLeft == rhs.motorInvertLeft &&
               lhs.motorInvertRight == rhs.motorInvertRight &&
               lhs.turretInvert == rhs.turretInvert;
    }
};

Config defaultConfig() noexcept;
bool validateConfig(const Config& config) noexcept;

enum class ConfigStoreStatus : std::uint8_t {
    Ok,
    NotFound,
    Corrupt,
    ReadError,
    WriteError,
};

class IConfigStore {
public:
    virtual ~IConfigStore() = default;
    virtual ConfigStoreStatus load(Config& config) = 0;
    virtual ConfigStoreStatus save(const Config& config) = 0;
};

class ConfigManager {
public:
    ConfigManager() noexcept;

    const Config& config() const noexcept { return config_; }
    bool errorFlag() const noexcept { return errorFlag_; }

    bool load(IConfigStore& store);
    bool update(IConfigStore& store, const Config& update);

private:
    Config config_;
    bool errorFlag_ = false;
};

} // namespace openpanzer
