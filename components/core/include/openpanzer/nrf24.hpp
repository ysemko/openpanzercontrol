#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "openpanzer/command.hpp"

namespace openpanzer {

using FrameView = std::span<std::uint8_t>;
using ConstFrameView = std::span<const std::uint8_t>;

std::uint16_t crc16CcittFalse(ConstFrameView data);

struct DecodedNrfCommand {
    std::uint16_t sequence = 0U;
    std::int16_t throttle = 0;
    std::int16_t steering = 0;
    std::int16_t turret = 0;
    std::int16_t gun = 0;
    std::uint16_t leds = 0U;
};

class NrfFrameDecoder {
public:
    std::optional<DecodedNrfCommand> decode(ConstFrameView frame,
                                             std::uint32_t nowMs);

    std::uint32_t lastReceiveTimeMs() const noexcept {
        return lastReceiveMs_;
    }

private:
    bool hasLastSequence_ = false;
    std::uint16_t lastSequence_ = 0U;
    std::uint32_t lastReceiveMs_ = 0U;
};

struct Nrf24Config {
    bool enabled = false;
    std::uint8_t channel = 0U;
    std::array<std::uint8_t, 5U> address{};
    std::uint8_t payloadBytes = 18U;
};

bool validateNrf24Config(const Nrf24Config& config) noexcept;

class ISpiDevice {
public:
    virtual ~ISpiDevice() = default;
    virtual bool writeRegister(std::uint8_t reg, std::uint8_t value) = 0;
    virtual bool writeAddress(std::uint8_t reg,
                              std::span<const std::uint8_t> address) = 0;
    virtual bool readRegister(std::uint8_t reg, std::uint8_t& value) = 0;
    virtual bool readAddress(std::uint8_t reg,
                             std::span<std::uint8_t> address) = 0;
    virtual bool readPayload(std::span<std::uint8_t> payload) = 0;
    virtual bool flushRx() = 0;
    virtual bool setChipEnable(bool enabled) = 0;
};

enum class Nrf24PollStatus : std::uint8_t {
    NoData,
    Received,
    InvalidFrame,
    SpiError,
};

class Nrf24Driver {
public:
    explicit Nrf24Driver(ISpiDevice& spi) noexcept : spi_(spi) {}

    bool initialize(const Nrf24Config& config);
    Nrf24PollStatus poll(std::uint32_t nowMs,
                         std::optional<Command>& command) noexcept;
    bool enabled() const noexcept { return enabled_; }

private:
    ISpiDevice& spi_;
    NrfFrameDecoder decoder_;
    bool enabled_ = false;
};

} // namespace openpanzer
