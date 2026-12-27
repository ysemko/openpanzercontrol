#pragma once

#include <cstdint>

namespace openpanzer {

inline constexpr std::uint32_t kCommandTimeoutMs = 500U;

enum class CommandSource : std::uint8_t {
    Nrf,
    Http,
};

struct Command {
    CommandSource source = CommandSource::Http;
    std::int16_t throttle = 0;
    std::int16_t steering = 0;
    std::int16_t turret = 0;
    std::int16_t gun = 0;
    std::uint16_t leds = 0U;
    std::uint32_t rxTimeMs = 0U;

    constexpr bool valid() const noexcept {
        return throttle >= -1000 && throttle <= 1000 &&
               steering >= -1000 && steering <= 1000 &&
               turret >= -1000 && turret <= 1000 &&
               gun >= -1000 && gun <= 1000 &&
               (leds & 0xFC00U) == 0U;
    }
};

} // namespace openpanzer
