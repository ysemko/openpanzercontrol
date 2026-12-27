#pragma once

#include <cstdint>
#include "openpanzer/command.hpp"
#include "openpanzer/config.hpp"

namespace openpanzer {

enum class ControlState : std::uint8_t {
    Idle,
    Active,
};

class IControlOutputs {
public:
    virtual ~IControlOutputs() = default;
    virtual void setLeftTrack(std::int16_t value) = 0;
    virtual void setRightTrack(std::int16_t value) = 0;
    virtual void setTurret(std::int16_t value) = 0;
    virtual void setServoPulse(std::uint16_t pulseUs) = 0;
    virtual void setLedMask(std::uint16_t mask) = 0;
};

class ControlKernel {
public:
    explicit ControlKernel(IControlOutputs& outputs) noexcept;

    void setConfig(const Config& config) noexcept;
    bool accept(const Command& command) noexcept;
    void step(std::uint32_t nowMs);

    ControlState state() const noexcept { return state_; }
    std::uint16_t servoPulseUs() const noexcept { return servoPulseUs_; }

private:
    IControlOutputs& outputs_;
    Config config_;
    ControlState state_ = ControlState::Idle;
    bool hasNrf_ = false;
    bool hasHttp_ = false;
    std::uint32_t nrfTimeMs_ = 0U;
    std::uint32_t httpTimeMs_ = 0U;
    Command nrf_;
    Command http_;
    std::int16_t rampLeft_ = 0;
    std::int16_t rampRight_ = 0;
    std::uint16_t servoPulseUs_ = 1500U;
    bool initialized_ = false;
};

} // namespace openpanzer
