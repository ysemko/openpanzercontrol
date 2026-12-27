#include "openpanzer/nrf24.hpp"

namespace openpanzer {
namespace {

constexpr std::size_t kFrameSize = 18U;
constexpr std::uint32_t kSequenceTimeoutMs = 500U;

std::uint16_t readU16(ConstFrameView frame, std::size_t offset) {
    return static_cast<std::uint16_t>(
        static_cast<std::uint16_t>(frame[offset]) |
        (static_cast<std::uint16_t>(frame[offset + 1U]) << 8U));
}

std::int16_t readI16(ConstFrameView frame, std::size_t offset) {
    const std::uint16_t value = readU16(frame, offset);
    if (value <= 0x7FFFU) {
        return static_cast<std::int16_t>(value);
    }
    return static_cast<std::int16_t>(
        -static_cast<std::int32_t>(0x10000U - value));
}

bool inInt16Range(std::int16_t value) {
    return value >= -1000 && value <= 1000;
}

} // namespace

std::uint16_t crc16CcittFalse(ConstFrameView data) {
    std::uint16_t crc = 0xFFFFU;
    for (const std::uint8_t byte : data) {
        crc ^= static_cast<std::uint16_t>(byte) << 8U;
        for (std::uint8_t bit = 0U; bit < 8U; ++bit) {
            if ((crc & 0x8000U) != 0U) {
                crc = static_cast<std::uint16_t>((crc << 1U) ^ 0x1021U);
            } else {
                crc = static_cast<std::uint16_t>(crc << 1U);
            }
        }
    }
    return crc;
}

std::optional<DecodedNrfCommand> NrfFrameDecoder::decode(
    ConstFrameView frame, std::uint32_t nowMs) {
    if (frame.size() != kFrameSize) {
        return std::nullopt;
    }
    if (frame[0] != 0x52U || frame[1] != 0x01U ||
        frame[2] != 0x01U || frame[3] != 0x00U) {
        return std::nullopt;
    }

    const std::uint16_t expectedCrc = crc16CcittFalse(frame.first(16));
    if (readU16(frame, 16U) != expectedCrc) {
        return std::nullopt;
    }

    const std::int16_t throttle = readI16(frame, 6U);
    const std::int16_t steering = readI16(frame, 8U);
    const std::int16_t turret = readI16(frame, 10U);
    const std::int16_t gun = readI16(frame, 12U);
    const std::uint16_t leds = readU16(frame, 14U);
    if (!inInt16Range(throttle) || !inInt16Range(steering) ||
        !inInt16Range(turret) || !inInt16Range(gun) || (leds & 0xFC00U) != 0U) {
        return std::nullopt;
    }

    const std::uint16_t sequence = readU16(frame, 4U);
    const std::uint32_t elapsed =
        nowMs - (hasLastSequence_ ? lastReceiveMs_ : nowMs);
    bool sequenceValid = false;
    if (!hasLastSequence_) {
        sequenceValid = true;
    } else if (elapsed >= kSequenceTimeoutMs) {
        sequenceValid = true;
    } else {
        const std::uint16_t difference =
            static_cast<std::uint16_t>(sequence - lastSequence_);
        sequenceValid = difference >= 1U && difference <= 32767U;
    }
    if (!sequenceValid) {
        return std::nullopt;
    }

    hasLastSequence_ = true;
    lastSequence_ = sequence;
    lastReceiveMs_ = nowMs;

    return DecodedNrfCommand{
        sequence,
        throttle,
        steering,
        turret,
        gun,
        leds,
    };
}

bool Nrf24Driver::initialize(const Nrf24Config& config) {
    enabled_ = false;
    if (!validateNrf24Config(config)) {
        return false;
    }

    if (!spi_.writeRegister(0x05U, config.channel) ||
        !spi_.writeRegister(0x01U, 0x01U) ||
        !spi_.writeRegister(0x02U, 0x01U) ||
        !spi_.writeRegister(0x06U, 0x06U) ||
        !spi_.writeAddress(0x10U, config.address) ||
        !spi_.writeAddress(0x0AU, config.address) ||
        !spi_.writeRegister(0x11U, config.payloadBytes) ||
        !spi_.writeRegister(0x07U, 0x70U) ||
        !spi_.writeRegister(0x00U, 0x0FU) ||
        !spi_.setChipEnable(true)) {
        return false;
    }

    std::uint8_t channel = 0U;
    std::uint8_t payload = 0U;
    std::uint8_t configByte = 0U;
    std::uint8_t enAa = 0U;
    std::uint8_t enRxAddr = 0U;
    std::uint8_t rfSetup = 0U;
    std::array<std::uint8_t, 5U> txAddress{};
    std::array<std::uint8_t, 5U> rxAddress{};
    if (!spi_.readRegister(0x05U, channel) ||
        !spi_.readRegister(0x11U, payload) ||
        !spi_.readRegister(0x00U, configByte) ||
        !spi_.readRegister(0x01U, enAa) ||
        !spi_.readRegister(0x02U, enRxAddr) ||
        !spi_.readRegister(0x06U, rfSetup) ||
        !spi_.readAddress(0x10U, txAddress) ||
        !spi_.readAddress(0x0AU, rxAddress)) {
        (void)spi_.setChipEnable(false);
        return false;
    }

    if (channel != config.channel || payload != config.payloadBytes ||
        enAa != 0x01U || enRxAddr != 0x01U || rfSetup != 0x06U ||
        (configByte & 0x0FU) != 0x0FU ||
        txAddress != config.address || rxAddress != config.address) {
        (void)spi_.setChipEnable(false);
        return false;
    }
    enabled_ = true;
    return true;
}

bool validateNrf24Config(const Nrf24Config& config) noexcept {
    if (!config.enabled || config.payloadBytes != 18U || config.channel > 125U) {
        return false;
    }
    bool nonZero = false;
    for (const std::uint8_t byte : config.address) {
        nonZero = nonZero || byte != 0U;
    }
    return nonZero;
}

Nrf24PollStatus Nrf24Driver::poll(std::uint32_t nowMs,
                                  std::optional<Command>& command) noexcept {
    command.reset();
    if (!enabled_) {
        return Nrf24PollStatus::SpiError;
    }

    std::uint8_t status = 0U;
    if (!spi_.readRegister(0x07U, status)) {
        return Nrf24PollStatus::SpiError;
    }
    if ((status & 0x40U) == 0U) {
        return Nrf24PollStatus::NoData;
    }

    std::array<std::uint8_t, kFrameSize> frame{};
    if (!spi_.readPayload(frame)) {
        (void)spi_.flushRx();
        (void)spi_.writeRegister(0x07U, 0x40U);
        return Nrf24PollStatus::SpiError;
    }
    if (!spi_.writeRegister(0x07U, 0x40U)) {
        return Nrf24PollStatus::SpiError;
    }

    const auto decoded = decoder_.decode(frame, nowMs);
    if (!decoded.has_value()) {
        return Nrf24PollStatus::InvalidFrame;
    }

    command = Command{
        CommandSource::Nrf,
        decoded->throttle,
        decoded->steering,
        decoded->turret,
        decoded->gun,
        decoded->leds,
        nowMs,
    };
    return Nrf24PollStatus::Received;
}

} // namespace openpanzer
