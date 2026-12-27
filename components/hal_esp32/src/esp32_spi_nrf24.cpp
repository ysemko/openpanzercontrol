#include "openpanzer/esp32_spi_nrf24.hpp"

#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "sdkconfig.h"

#include <span>

namespace openpanzer {
namespace {

constexpr gpio_num_t kNrfCsnPin = GPIO_NUM_5;
constexpr gpio_num_t kNrfCePin = GPIO_NUM_17;
constexpr gpio_num_t kNrfSckPin = GPIO_NUM_18;
constexpr gpio_num_t kNrfMisoPin = GPIO_NUM_19;
constexpr gpio_num_t kNrfMosiPin = GPIO_NUM_23;

bool configureOutput(gpio_num_t pin) {
    gpio_config_t config{};
    config.pin_bit_mask = 1ULL << pin;
    config.mode = GPIO_MODE_OUTPUT;
    config.pull_up_en = GPIO_PULLUP_DISABLE;
    config.pull_down_en = GPIO_PULLDOWN_DISABLE;
    config.intr_type = GPIO_INTR_DISABLE;
    return gpio_config(&config) == ESP_OK;
}

} // namespace

Esp32SpiDevice::Esp32SpiDevice() = default;

Esp32SpiDevice::~Esp32SpiDevice() {
    if (deviceHandle_ != nullptr) {
        spi_bus_remove_device(static_cast<spi_device_handle_t>(deviceHandle_));
    }
    if (busHandle_ != nullptr) {
        spi_bus_free(SPI2_HOST);
    }
}

bool Esp32SpiDevice::initialize() {
    if (!configureOutput(kNrfCsnPin) || !configureOutput(kNrfCePin)) {
        return false;
    }
    gpio_set_level(kNrfCsnPin, 1);
    gpio_set_level(kNrfCePin, 0);

    spi_bus_config_t busConfig{};
    busConfig.mosi_io_num = kNrfMosiPin;
    busConfig.miso_io_num = kNrfMisoPin;
    busConfig.sclk_io_num = kNrfSckPin;
    busConfig.quadhd_io_num = -1;
    busConfig.max_transfer_sz = 32;
    if (spi_bus_initialize(SPI2_HOST, &busConfig, SPI_DMA_CH_AUTO) != ESP_OK) {
        return false;
    }
    busHandle_ = reinterpret_cast<void*>(1);

    spi_device_interface_config_t deviceConfig{};
    deviceConfig.mode = 0;
    deviceConfig.clock_speed_hz = 8 * 1000 * 1000;
    deviceConfig.spics_io_num = -1;
    deviceConfig.queue_size = 1;
    spi_device_handle_t handle = nullptr;
    if (spi_bus_add_device(SPI2_HOST, &deviceConfig, &handle) != ESP_OK) {
        spi_bus_free(SPI2_HOST);
        busHandle_ = nullptr;
        return false;
    }
    deviceHandle_ = handle;
    return true;
}

bool Esp32SpiDevice::transfer(std::span<const std::uint8_t> tx,
                              std::span<std::uint8_t> rx) {
    if (tx.empty() || tx.size() != rx.size() ||
        deviceHandle_ == nullptr) {
        return false;
    }
    spi_transaction_t transaction{};
    transaction.length = tx.size() * 8U;
    transaction.tx_buffer = tx.data();
    transaction.rx_buffer = rx.data();
    gpio_set_level(kNrfCsnPin, 0);
    const esp_err_t result =
        spi_device_transmit(static_cast<spi_device_handle_t>(deviceHandle_),
                            &transaction);
    gpio_set_level(kNrfCsnPin, 1);
    return result == ESP_OK;
}

bool Esp32SpiDevice::writeRegister(std::uint8_t reg, std::uint8_t value) {
    const std::array<std::uint8_t, 2U> tx{
        static_cast<std::uint8_t>(0x20U | (reg & 0x1FU)),
        value,
    };
    std::array<std::uint8_t, 2U> rx{};
    return transfer(tx, rx);
}

bool Esp32SpiDevice::writeAddress(std::uint8_t reg,
                                  std::span<const std::uint8_t> address) {
    if (address.size() > 5U) {
        return false;
    }
    std::array<std::uint8_t, 6U> tx{};
    std::array<std::uint8_t, 6U> rx{};
    tx[0] = static_cast<std::uint8_t>(0x20U | (reg & 0x1FU));
    for (std::size_t i = 0; i < address.size(); ++i) {
        tx[i + 1U] = address[i];
    }
    const std::size_t transferSize = address.size() + 1U;
    return transfer(std::span<const std::uint8_t>(tx).first(transferSize),
                    std::span<std::uint8_t>(rx).first(transferSize));
}

bool Esp32SpiDevice::readRegister(std::uint8_t reg, std::uint8_t& value) {
    const std::array<std::uint8_t, 2U> tx{
        static_cast<std::uint8_t>(reg & 0x1FU),
        0U,
    };
    std::array<std::uint8_t, 2U> rx{};
    if (!transfer(tx, rx)) {
        return false;
    }
    value = rx[1];
    return true;
}

bool Esp32SpiDevice::readAddress(std::uint8_t reg,
                                 std::span<std::uint8_t> address) {
    if (address.empty() || address.size() > 5U) {
        return false;
    }
    std::array<std::uint8_t, 6U> tx{};
    std::array<std::uint8_t, 6U> rx{};
    tx[0] = static_cast<std::uint8_t>(reg & 0x1FU);
    const std::size_t transferSize = address.size() + 1U;
    const std::span<const std::uint8_t> txSpan(tx);
    std::span<std::uint8_t> rxSpan(rx);
    if (!transfer(txSpan.first(transferSize), rxSpan.first(transferSize))) {
        return false;
    }
    for (std::size_t i = 0; i < address.size(); ++i) {
        address[i] = rx[i + 1U];
    }
    return true;
}

bool Esp32SpiDevice::readPayload(std::span<std::uint8_t> payload) {
    if (payload.empty() || payload.size() > 31U) {
        return false;
    }
    std::array<std::uint8_t, 32U> tx{};
    std::array<std::uint8_t, 32U> rx{};
    tx[0] = 0x61U;
    const std::size_t transferSize = payload.size() + 1U;
    if (!transfer(std::span<const std::uint8_t>(tx).first(transferSize),
                  std::span<std::uint8_t>(rx).first(transferSize))) {
        return false;
    }
    for (std::size_t i = 0; i < payload.size(); ++i) {
        payload[i] = rx[i + 1U];
    }
    return true;
}

bool Esp32SpiDevice::flushRx() {
    const std::array<std::uint8_t, 1U> tx{0xE2U};
    std::array<std::uint8_t, 1U> rx{};
    return transfer(tx, rx);
}

bool Esp32SpiDevice::setChipEnable(bool enabled) {
    return gpio_set_level(kNrfCePin, enabled ? 1 : 0) == ESP_OK;
}

Nrf24Config kconfigNrf24Config() noexcept {
    Nrf24Config config;
#if defined(CONFIG_OPENPANZER_NRF_ENABLED)
    config.enabled = CONFIG_OPENPANZER_NRF_ENABLED;
    config.channel = static_cast<std::uint8_t>(CONFIG_OPENPANZER_NRF_CHANNEL);
    const char* address = CONFIG_OPENPANZER_NRF_ADDRESS;
    for (std::size_t i = 0; i < 5U; ++i) {
        config.address[i] = address[i] == '\0'
            ? 0U
            : static_cast<std::uint8_t>(address[i]);
    }
#endif
    return config;
}

} // namespace openpanzer
