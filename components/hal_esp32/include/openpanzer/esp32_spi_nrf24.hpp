#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "openpanzer/nrf24.hpp"

namespace openpanzer {

class Esp32SpiDevice final : public ISpiDevice {
public:
    Esp32SpiDevice();
    ~Esp32SpiDevice() override;

    bool initialize();

    bool writeRegister(std::uint8_t reg, std::uint8_t value) override;
    bool writeAddress(std::uint8_t reg,
                      std::span<const std::uint8_t> address) override;
    bool readRegister(std::uint8_t reg, std::uint8_t& value) override;
    bool readAddress(std::uint8_t reg,
                     std::span<std::uint8_t> address) override;
    bool readPayload(std::span<std::uint8_t> payload) override;
    bool flushRx() override;
    bool setChipEnable(bool enabled) override;

private:
    bool transfer(std::span<const std::uint8_t> tx,
                  std::span<std::uint8_t> rx);
    void* busHandle_ = nullptr;
    void* deviceHandle_ = nullptr;
};

Nrf24Config kconfigNrf24Config() noexcept;

} // namespace openpanzer
