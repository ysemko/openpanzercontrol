#include "openpanzer/control.hpp"

#include <algorithm>
#include <cstdlib>

namespace openpanzer {
namespace {

std::int16_t rampToward(std::int16_t current, std::int16_t target,
                        std::int16_t step) noexcept {
    if (current < target) {
        const std::int32_t result =
            static_cast<std::int32_t>(current) + step;
        return result > target ? target : static_cast<std::int16_t>(result);
    }
    if (current > target) {
        const std::int32_t result =
            static_cast<std::int32_t>(current) - step;
        return result < target ? target : static_cast<std::int16_t>(result);
    }
    return target;
}

std::uint16_t gunPulse(const Config& config, std::int16_t gun) noexcept {
    if (gun == 0) {
        return 1500U;
    }
    if (!config.gunProfile.has_value()) {
        return 1500U;
    }
    if (gun < 0) {
        const std::int32_t pulse =
            1500 + (static_cast<std::int32_t>(gun) * 500) / 1000;
        return static_cast<std::uint16_t>(pulse);
    }
    const std::int32_t pulse =
        1500 + (static_cast<std::int32_t>(gun) * 500) / 1000;
    return static_cast<std::uint16_t>(pulse);
}

void mixTracks(const Command& command,
               std::int16_t& left, std::int16_t& right) noexcept {
    std::int32_t leftValue =
        static_cast<std::int32_t>(command.throttle) +
        static_cast<std::int32_t>(command.steering);
    std::int32_t rightValue =
        static_cast<std::int32_t>(command.throttle) -
        static_cast<std::int32_t>(command.steering);
    const std::int32_t maximum =
        std::max(std::abs(leftValue), std::abs(rightValue));
    if (maximum > 1000) {
        leftValue = leftValue * 1000 / maximum;
        rightValue = rightValue * 1000 / maximum;
    }
    left = static_cast<std::int16_t>(leftValue);
    right = static_cast<std::int16_t>(rightValue);
}

} // namespace

ControlKernel::ControlKernel(IControlOutputs& outputs) noexcept
    : outputs_(outputs),
      config_(defaultConfig()) {}

void ControlKernel::setConfig(const Config& config) noexcept {
    if (validateConfig(config)) {
        config_ = config;
    }
}

bool ControlKernel::accept(const Command& command) noexcept {
    if (!command.valid()) {
        return false;
    }
    if (command.source == CommandSource::Nrf) {
        nrf_ = command;
        nrfTimeMs_ = command.rxTimeMs;
        hasNrf_ = true;
    } else {
        http_ = command;
        httpTimeMs_ = command.rxTimeMs;
        hasHttp_ = true;
    }
    return true;
}

void ControlKernel::step(std::uint32_t nowMs) {
    const bool nrfFresh =
        hasNrf_ && static_cast<std::uint32_t>(nowMs - nrfTimeMs_) <
                       kCommandTimeoutMs;
    const bool httpFresh =
        hasHttp_ && static_cast<std::uint32_t>(nowMs - httpTimeMs_) <
                        kCommandTimeoutMs;

    if (!nrfFresh && !httpFresh) {
        rampLeft_ = 0;
        rampRight_ = 0;
        state_ = ControlState::Idle;
        outputs_.setLeftTrack(0);
        outputs_.setRightTrack(0);
        outputs_.setTurret(0);
        if (!initialized_) {
            outputs_.setLedMask(0U);
            outputs_.setServoPulse(1500U);
            initialized_ = true;
        }
        // Servo and LEDs are deliberately not rewritten in IDLE.
        return;
    }

    const Command& command = nrfFresh ? nrf_ : http_;
    state_ = ControlState::Active;
    if (!initialized_) {
        outputs_.setServoPulse(1500U);
        initialized_ = true;
    }

    std::int16_t targetLeft = 0;
    std::int16_t targetRight = 0;
    mixTracks(command, targetLeft, targetRight);
    if (config_.motorInvertLeft) {
        targetLeft = static_cast<std::int16_t>(-targetLeft);
    }
    if (config_.motorInvertRight) {
        targetRight = static_cast<std::int16_t>(-targetRight);
    }

    const std::uint32_t accel = config_.accelPermillePerSecond;
    const std::int16_t stepSize =
        static_cast<std::int16_t>(accel / 100U);
    rampLeft_ = rampToward(rampLeft_, targetLeft, stepSize);
    rampRight_ = rampToward(rampRight_, targetRight, stepSize);
    outputs_.setLeftTrack(rampLeft_);
    outputs_.setRightTrack(rampRight_);

    std::int16_t turret = command.turret;
    if (config_.turretInvert) {
        turret = static_cast<std::int16_t>(-turret);
    }
    outputs_.setTurret(turret);

    if (command.gun == 0 || config_.gunProfile.has_value()) {
        servoPulseUs_ = gunPulse(config_, command.gun);
        outputs_.setServoPulse(servoPulseUs_);
    }

    outputs_.setLedMask(command.leds);
}

} // namespace openpanzer
