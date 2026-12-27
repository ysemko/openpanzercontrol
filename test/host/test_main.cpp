#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN

#include <doctest/doctest.h>

#include <cJSON.h>

#include <openpanzer/nrf24.hpp>
#include <openpanzer/command.hpp>
#include <openpanzer/config.hpp>
#include <openpanzer/control.hpp>

#include <array>
#include <map>
#include <memory>
#include <span>

TEST_CASE("cJSON is available to host tests")
{
    const std::unique_ptr<cJSON, decltype(&cJSON_Delete)> parsed(
        cJSON_Parse("{\"ready\":true}"), &cJSON_Delete);

    REQUIRE(parsed != nullptr);
    CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(parsed.get(), "ready")));
}

namespace {

std::array<std::uint8_t, 18> frameA() {
    return {0x52, 0x01, 0x01, 0x00, 0x01, 0x00,
            0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0x00, 0x00, 0xA9, 0x53};
}

std::array<std::uint8_t, 18> frameB() {
    return {0x52, 0x01, 0x01, 0x00, 0x02, 0x00,
            0xF4, 0x01, 0x38, 0xFF, 0x00, 0x00,
            0xFA, 0x00, 0x05, 0x00, 0xF1, 0xDE};
}

std::array<std::uint8_t, 18> frameC() {
    return {0x52, 0x01, 0x01, 0x00, 0xFF, 0xFF,
            0x18, 0xFC, 0xE8, 0x03, 0x18, 0xFC,
            0xE8, 0x03, 0xFF, 0x03, 0xBE, 0xD5};
}

void writeCrc(openpanzer::FrameView frame) {
    const std::uint16_t crc = openpanzer::crc16CcittFalse(frame.first(16));
    frame[16] = static_cast<std::uint8_t>(crc);
    frame[17] = static_cast<std::uint8_t>(crc >> 8);
}

std::array<std::uint8_t, 18> makeInvalidFrame(
    const std::size_t index, const std::uint8_t value) {
    auto frame = frameA();
    frame[index] = value;
    writeCrc(frame);
    return frame;
}

class FakeSpiDevice final : public openpanzer::ISpiDevice {
public:
    bool writeRegister(std::uint8_t reg, std::uint8_t value) override {
        registers[reg] = value;
        if (reg == 0x07U) {
            statusRegister &= static_cast<std::uint8_t>(~(value & 0x70U));
        }
        return true;
    }

    bool writeAddress(std::uint8_t reg,
                      std::span<const std::uint8_t> address) override {
        if (address.size() != 5U) {
            return false;
        }
        for (std::size_t i = 0; i < address.size(); ++i) {
            addressBytes[i] = address[i];
        }
        return true;
    }

    bool readRegister(std::uint8_t reg, std::uint8_t& value) override {
        if (badReadback && (reg == 0x05U || reg == 0x11U || reg == 0x00U)) {
            value = 0;
            return false;
        }
        if (reg == 0x07U) {
            value = statusRegister;
            return true;
        }
        const auto it = registers.find(static_cast<std::uint8_t>(reg));
        if (it == registers.end()) {
            value = 0;
            return true;
        }
        value = it->second;
        return true;
    }

    bool readAddress(std::uint8_t reg,
                     std::span<std::uint8_t> address) override {
        if (badReadback && reg == 0x0AU) {
            return false;
        }
        if (address.size() != 5U) {
            return false;
        }
        for (std::size_t i = 0; i < address.size(); ++i) {
            address[i] = addressBytes[i];
        }
        return true;
    }

    bool readPayload(std::span<std::uint8_t> payload) override {
        if (payload.size() != payloadBytes.size()) {
            return false;
        }
        if (payloadReadError) {
            return false;
        }
        for (std::size_t i = 0; i < payload.size(); ++i) {
            payload[i] = payloadBytes[i];
        }
        return true;
    }

    bool flushRx() override {
        return !payloadReadError;
    }

    bool setChipEnable(bool enabled) override {
        chipEnable = enabled;
        return !payloadReadError;
    }

    bool badReadback = false;
    bool payloadReadError = false;
    bool chipEnable = false;
    std::uint8_t statusRegister = 0U;
    std::array<std::uint8_t, 18> payloadBytes{};
    std::array<std::uint8_t, 5> addressBytes{};
    std::map<std::uint8_t, std::uint8_t> registers;
};

class FakeOutputs final : public openpanzer::IControlOutputs {
public:
    void setLeftTrack(std::int16_t value) override { left = value; ++leftWrites; }
    void setRightTrack(std::int16_t value) override { right = value; ++rightWrites; }
    void setTurret(std::int16_t value) override { turret = value; ++turretWrites; }
    void setServoPulse(std::uint16_t pulseUs) override { servo = pulseUs; ++servoWrites; }
    void setLedMask(std::uint16_t mask) override { leds = mask; ++ledWrites; }

    std::int16_t left = 0;
    std::int16_t right = 0;
    std::int16_t turret = 0;
    std::uint16_t servo = 1500U;
    std::uint16_t leds = 0U;
    unsigned leftWrites = 0U;
    unsigned rightWrites = 0U;
    unsigned turretWrites = 0U;
    unsigned servoWrites = 0U;
    unsigned ledWrites = 0U;
};

class FakeConfigStore final : public openpanzer::IConfigStore {
public:
    openpanzer::ConfigStoreStatus load(openpanzer::Config& value) override {
        if (status == openpanzer::ConfigStoreStatus::Ok) {
            value = stored;
        }
        return status;
    }
    openpanzer::ConfigStoreStatus save(const openpanzer::Config& value) override {
        if (saveStatus != openpanzer::ConfigStoreStatus::Ok) {
            return saveStatus;
        }
        stored = value;
        status = openpanzer::ConfigStoreStatus::Ok;
        return openpanzer::ConfigStoreStatus::Ok;
    }

    openpanzer::Config stored = openpanzer::defaultConfig();
    openpanzer::ConfigStoreStatus status = openpanzer::ConfigStoreStatus::Ok;
    openpanzer::ConfigStoreStatus saveStatus = openpanzer::ConfigStoreStatus::Ok;
};

} // namespace

TEST_CASE("UT-CRC-01: CRC-16/CCITT-FALSE check vector") {
    const std::array<std::uint8_t, 9> data{
        '1', '2', '3', '4', '5', '6', '7', '8', '9'};
    CHECK(openpanzer::crc16CcittFalse(data) == 0x29B1U);
}

TEST_CASE("UT-NRF-01: frame A is valid") {
    openpanzer::NrfFrameDecoder decoder;
    auto frame = frameA();
    const auto decoded = decoder.decode(frame, 0U);
    REQUIRE(decoded.has_value());
    CHECK(decoded->sequence == 1U);
    CHECK(decoded->throttle == 0);
    CHECK(decoded->steering == 0);
    CHECK(decoded->turret == 0);
    CHECK(decoded->gun == 0);
    CHECK(decoded->leds == 0U);
}

TEST_CASE("UT-NRF-02: frame B values") {
    openpanzer::NrfFrameDecoder decoder;
    auto frame = frameB();
    const auto decoded = decoder.decode(frame, 0U);
    REQUIRE(decoded.has_value());
    CHECK(decoded->sequence == 2U);
    CHECK(decoded->throttle == 500);
    CHECK(decoded->steering == -200);
    CHECK(decoded->turret == 0);
    CHECK(decoded->gun == 250);
    CHECK(decoded->leds == 5U);
}

TEST_CASE("UT-NRF-03: frame C boundary values") {
    openpanzer::NrfFrameDecoder decoder;
    auto frame = frameC();
    const auto decoded = decoder.decode(frame, 0U);
    REQUIRE(decoded.has_value());
    CHECK(decoded->sequence == 65535U);
    CHECK(decoded->throttle == -1000);
    CHECK(decoded->steering == 1000);
    CHECK(decoded->turret == -1000);
    CHECK(decoded->gun == 1000);
    CHECK(decoded->leds == 1023U);
}

TEST_CASE("UT-NRF-04: every frame B data/CRC bit flip is rejected") {
    for (std::size_t byte = 0; byte < 18U; ++byte) {
        for (std::uint8_t bit = 0U; bit < 8U; ++bit) {
            auto frame = frameB();
            frame[byte] ^= static_cast<std::uint8_t>(1U << bit);
            openpanzer::NrfFrameDecoder decoder;
            CHECK_FALSE(decoder.decode(frame, 0U).has_value());
        }
    }
}

TEST_CASE("UT-NRF-05: invalid frame lengths are rejected without reads") {
    openpanzer::NrfFrameDecoder decoder;
    const std::array<std::uint8_t, 32> frame{};
    CHECK_FALSE(decoder.decode(std::span<const std::uint8_t>(frame.data(), 0U), 0U).has_value());
    CHECK_FALSE(decoder.decode(std::span<const std::uint8_t>(frame.data(), 17U), 0U).has_value());
    CHECK_FALSE(decoder.decode(std::span<const std::uint8_t>(frame.data(), 19U), 0U).has_value());
    CHECK_FALSE(decoder.decode(std::span<const std::uint8_t>(frame.data(), 32U), 0U).has_value());
}

TEST_CASE("UT-NRF-06: magic, version, type and reserved fields are strict") {
    openpanzer::NrfFrameDecoder decoder;

    CHECK_FALSE(decoder.decode(makeInvalidFrame(0, 0x51), 0U).has_value());
    CHECK_FALSE(decoder.decode(makeInvalidFrame(1, 0x02), 0U).has_value());
    CHECK_FALSE(decoder.decode(makeInvalidFrame(2, 0x02), 0U).has_value());
    CHECK_FALSE(decoder.decode(makeInvalidFrame(3, 0x01), 0U).has_value());
}

TEST_CASE("UT-NRF-07: value ranges are strict") {
    openpanzer::NrfFrameDecoder decoder;
    auto throttle = frameA();
    throttle[6] = 0xE9;
    throttle[7] = 0x03;
    writeCrc(throttle);
    CHECK_FALSE(decoder.decode(throttle, 0U).has_value());

    auto gun = frameA();
    gun[12] = 0x17;
    gun[13] = 0xFC;
    writeCrc(gun);
    CHECK_FALSE(decoder.decode(gun, 0U).has_value());

    auto leds = frameA();
    leds[14] = 0x00;
    leds[15] = 0x04;
    writeCrc(leds);
    CHECK_FALSE(decoder.decode(leds, 0U).has_value());
}

TEST_CASE("UT-NRF-08: duplicate sequence is rejected without timestamp change") {
    openpanzer::NrfFrameDecoder decoder;
    auto frame = frameA();
    REQUIRE(decoder.decode(frame, 100U).has_value());
    CHECK_FALSE(decoder.decode(frame, 200U).has_value());
    CHECK(decoder.lastReceiveTimeMs() == 100U);
}

TEST_CASE("UT-NRF-09: older sequence is rejected") {
    openpanzer::NrfFrameDecoder decoder;
    auto seq10 = frameA();
    seq10[4] = 10U;
    seq10[5] = 0U;
    writeCrc(seq10);
    REQUIRE(decoder.decode(seq10, 0U).has_value());

    auto seq9 = seq10;
    seq9[4] = 9U;
    writeCrc(seq9);
    CHECK_FALSE(decoder.decode(seq9, 100U).has_value());
}

TEST_CASE("UT-NRF-10: sequence overflow is accepted") {
    openpanzer::NrfFrameDecoder decoder;
    auto seq65535 = frameC();
    REQUIRE(decoder.decode(seq65535, 0U).has_value());

    auto seq0 = seq65535;
    seq0[4] = 0U;
    seq0[5] = 0U;
    writeCrc(seq0);
    CHECK(decoder.decode(seq0, 100U).has_value());
}

TEST_CASE("UT-NRF-11: sequence resets after 500 ms expiration") {
    openpanzer::NrfFrameDecoder decoder;
    auto seq100 = frameA();
    seq100[4] = 100U;
    writeCrc(seq100);
    REQUIRE(decoder.decode(seq100, 100U).has_value());

    auto seq1 = frameA();
    writeCrc(seq1);
    CHECK(decoder.decode(seq1, 600U).has_value());
}

TEST_CASE("sequence and timeout remain valid across u32 time overflow") {
    openpanzer::NrfFrameDecoder decoder;
    auto seq100 = frameA();
    seq100[4] = 100U;
    writeCrc(seq100);
    REQUIRE(decoder.decode(seq100, 0xFFFFFF00U).has_value());

    auto seq101 = seq100;
    seq101[4] = 101U;
    writeCrc(seq101);
    CHECK(decoder.decode(seq101, 0xFFFFFFFBU).has_value());

    auto seq102 = seq101;
    seq102[4] = 102U;
    writeCrc(seq102);
    CHECK(decoder.decode(seq102, 0x000003FBU).has_value());
}

TEST_CASE("invalid frames do not change sequence or receive timestamp") {
    openpanzer::NrfFrameDecoder decoder;
    auto seq10 = frameA();
    seq10[4] = 10U;
    writeCrc(seq10);
    REQUIRE(decoder.decode(seq10, 100U).has_value());

    auto invalid = seq10;
    invalid[4] = 11U;
    invalid[16] ^= 0x01U;
    CHECK_FALSE(decoder.decode(invalid, 200U).has_value());
    CHECK(decoder.lastReceiveTimeMs() == 100U);

    auto seq11 = seq10;
    seq11[4] = 11U;
    writeCrc(seq11);
    CHECK(decoder.decode(seq11, 200U).has_value());
}

TEST_CASE("UT-NRF-12: NRF24 init and readback use fake SPI") {
    FakeSpiDevice fake;
    openpanzer::Nrf24Config config;
    config.enabled = true;
    config.channel = 76U;
    config.address = {'P', 'Z', 'R', '0', '1'};
    config.payloadBytes = 18U;

    openpanzer::Nrf24Driver driver(fake);
    CHECK(driver.initialize(config));

    fake.badReadback = true;
    CHECK_FALSE(driver.initialize(config));
}

TEST_CASE("UT-NRF-12: valid payload becomes one NRF command") {
    FakeSpiDevice fake;
    openpanzer::Nrf24Config config{
        true,
        76U,
        {'P', 'Z', 'R', '0', '1'},
        18U,
    };
    openpanzer::Nrf24Driver driver(fake);
    REQUIRE(driver.initialize(config));
    fake.statusRegister = 0x40U;
    fake.payloadBytes = frameB();

    std::optional<openpanzer::Command> command;
    CHECK(driver.poll(100U, command) == openpanzer::Nrf24PollStatus::Received);
    REQUIRE(command.has_value());
    CHECK(command->source == openpanzer::CommandSource::Nrf);
    CHECK(command->throttle == 500);
    CHECK(command->steering == -200);
    CHECK(command->turret == 0);
    CHECK(command->gun == 250);
    CHECK(command->leds == 5U);
    CHECK(command->rxTimeMs == 100U);
}

TEST_CASE("UT-NRF-12: invalid or SPI-failed payload does not become a command") {
    FakeSpiDevice fake;
    openpanzer::Nrf24Config config{
        true,
        76U,
        {'P', 'Z', 'R', '0', '1'},
        18U,
    };
    openpanzer::Nrf24Driver driver(fake);
    REQUIRE(driver.initialize(config));

    fake.statusRegister = 0x40U;
    fake.payloadBytes = frameB();
    fake.payloadBytes[16] ^= 0x01U;
    std::optional<openpanzer::Command> command;
    CHECK(driver.poll(100U, command) == openpanzer::Nrf24PollStatus::InvalidFrame);
    CHECK_FALSE(command.has_value());

    fake.statusRegister = 0x40U;
    fake.payloadReadError = true;
    CHECK(driver.poll(200U, command) == openpanzer::Nrf24PollStatus::SpiError);
    CHECK_FALSE(command.has_value());
}

TEST_CASE("UT-CMD-01: start without commands is IDLE and safe") {
    FakeOutputs outputs;
    openpanzer::ControlKernel control(outputs);
    control.step(10U);
    control.step(10000U);
    CHECK(control.state() == openpanzer::ControlState::Idle);
    CHECK(outputs.left == 0);
    CHECK(outputs.right == 0);
    CHECK(outputs.turret == 0);
    CHECK(outputs.leds == 0U);
}

TEST_CASE("UT-CMD-02: first HTTP command starts ACTIVE with ramp") {
    FakeOutputs outputs;
    openpanzer::ControlKernel control(outputs);
    REQUIRE(control.accept(openpanzer::Command{
        openpanzer::CommandSource::Http, 500, 0, 0, 0, 0U, 100U}));
    control.step(100U);
    CHECK(control.state() == openpanzer::ControlState::Active);
    CHECK(outputs.left == 20);
    CHECK(outputs.right == 20);
}

TEST_CASE("UT-CMD-03: fixed timeout expires exactly at 500 ms") {
    FakeOutputs outputs;
    openpanzer::ControlKernel control(outputs);
    control.accept(openpanzer::Command{
        openpanzer::CommandSource::Http, 500, 0, 0, 0, 0U, 1000U});
    control.step(1499U);
    CHECK(control.state() == openpanzer::ControlState::Active);
    control.step(1500U);
    CHECK(control.state() == openpanzer::ControlState::Idle);
    CHECK(outputs.left == 0);
    CHECK(outputs.right == 0);
    CHECK(outputs.turret == 0);
}

TEST_CASE("UT-CMD-04: new command after loss starts ramp from zero") {
    FakeOutputs outputs;
    openpanzer::ControlKernel control(outputs);
    control.accept(openpanzer::Command{
        openpanzer::CommandSource::Http, 1000, 0, 0, 0, 0U, 0U});
    control.step(100U);
    control.step(600U);
    CHECK(outputs.left == 0);
    control.accept(openpanzer::Command{
        openpanzer::CommandSource::Http, 500, 0, 0, 0, 0U, 601U});
    control.step(601U);
    CHECK(control.state() == openpanzer::ControlState::Active);
    CHECK(outputs.left == 20);
}

TEST_CASE("UT-CMD-05: loss holds servo and LED mask") {
    FakeOutputs outputs;
    openpanzer::ControlKernel control(outputs);
    openpanzer::Config config = openpanzer::defaultConfig();
    config.gunProfile = openpanzer::GunProfile{-5, 20};
    control.setConfig(config);
    control.accept(openpanzer::Command{
        openpanzer::CommandSource::Http, 0, 0, 0, 500, 5U, 1000U});
    control.step(1000U);
    CHECK(outputs.servo == 1750U);
    CHECK(outputs.leds == 5U);
    control.step(1501U);
    CHECK(control.state() == openpanzer::ControlState::Idle);
    CHECK(outputs.servo == 1750U);
    CHECK(outputs.leds == 5U);
}

TEST_CASE("UT-CMD-06: NRF immediately overrides HTTP") {
    FakeOutputs outputs;
    openpanzer::ControlKernel control(outputs);
    control.accept(openpanzer::Command{
        openpanzer::CommandSource::Http, 100, 0, 0, 0, 1U, 100U});
    control.accept(openpanzer::Command{
        openpanzer::CommandSource::Nrf, 500, 0, 0, 0, 2U, 101U});
    control.step(101U);
    CHECK(outputs.leds == 2U);
}

TEST_CASE("UT-CMD-07: NRF remains selected against fresh HTTP") {
    FakeOutputs outputs;
    openpanzer::ControlKernel control(outputs);
    for (std::uint32_t now = 100U; now < 2100U; now += 10U) {
        control.accept(openpanzer::Command{
            openpanzer::CommandSource::Http, -1000, 0, 0, 0, 1U, now});
        control.accept(openpanzer::Command{
            openpanzer::CommandSource::Nrf, 500, 0, 0, 0, 2U, now});
        control.step(now);
        CHECK(outputs.leds == 2U);
    }
}

TEST_CASE("UT-CMD-08: HTTP resumes immediately when NRF expires") {
    FakeOutputs outputs;
    openpanzer::ControlKernel control(outputs);
    control.accept(openpanzer::Command{
        openpanzer::CommandSource::Http, 300, 0, 0, 0, 3U, 599U});
    control.accept(openpanzer::Command{
        openpanzer::CommandSource::Nrf, 700, 0, 0, 0, 4U, 100U});
    control.step(100U);
    control.step(600U);
    CHECK(outputs.leds == 3U);
}

TEST_CASE("UT-CMD-09: timeout remains valid across u32 overflow") {
    FakeOutputs outputs;
    openpanzer::ControlKernel control(outputs);
    control.accept(openpanzer::Command{
        openpanzer::CommandSource::Http, 500, 0, 0, 0, 0U, 0xFFFFFF00U});
    control.step(0xFFFFFF00U);
    control.step(0xFFFFFFFFU);
    CHECK(control.state() == openpanzer::ControlState::Active);
    control.step(0x000003FFU);
    CHECK(control.state() == openpanzer::ControlState::Idle);
}

TEST_CASE("UT-CMD-10: timeout is fixed and cannot be configured") {
    CHECK(openpanzer::kCommandTimeoutMs == 500U);
    FakeOutputs outputs;
    openpanzer::ControlKernel control(outputs);
    openpanzer::Config config = openpanzer::defaultConfig();
    config.accelPermillePerSecond = 10000U;
    control.setConfig(config);
    CHECK(openpanzer::kCommandTimeoutMs == 500U);
}

TEST_CASE("UT-CMD-11: WLAN loss is outside NRF control") {
    FakeOutputs outputs;
    openpanzer::ControlKernel control(outputs);
    control.accept(openpanzer::Command{
        openpanzer::CommandSource::Nrf, 500, 0, 0, 0, 7U, 100U});
    control.step(100U);
    CHECK(control.state() == openpanzer::ControlState::Active);
    CHECK(outputs.leds == 7U);
}

TEST_CASE("UT-CFG-01: empty store loads defaults") {
    FakeConfigStore store;
    store.status = openpanzer::ConfigStoreStatus::NotFound;
    openpanzer::ConfigManager manager;
    CHECK(manager.load(store));
    CHECK_FALSE(manager.errorFlag());
    CHECK(manager.config().schemaVersion == 1U);
    CHECK_FALSE(manager.config().gunProfile.has_value());
}

TEST_CASE("UT-CFG-02: corrupted store loads defaults with error flag") {
    FakeConfigStore store;
    store.status = openpanzer::ConfigStoreStatus::Corrupt;
    openpanzer::ConfigManager manager;
    CHECK_FALSE(manager.load(store));
    CHECK(manager.errorFlag());
    CHECK(manager.config() == openpanzer::defaultConfig());
}

TEST_CASE("UT-CFG-03: timeout remains fixed") {
    openpanzer::Config config = openpanzer::defaultConfig();
    CHECK(openpanzer::validateConfig(config));
    CHECK(openpanzer::kCommandTimeoutMs == 500U);
}

TEST_CASE("UT-CFG-04: mixed valid and invalid update is rejected atomically") {
    FakeConfigStore store;
    openpanzer::ConfigManager manager;
    REQUIRE(manager.load(store));
    openpanzer::Config update = manager.config();
    update.accelPermillePerSecond = 100;
    update.turretMaxDuty = 1024U;
    CHECK_FALSE(manager.update(store, update));
    CHECK(store.stored == openpanzer::defaultConfig());
    CHECK(manager.config() == openpanzer::defaultConfig());
}

TEST_CASE("UT-CFG-05: invalid gun profile is rejected atomically") {
    FakeConfigStore store;
    openpanzer::ConfigManager manager;
    REQUIRE(manager.load(store));
    openpanzer::Config update = manager.config();
    update.gunProfile = openpanzer::GunProfile{5, 20};
    CHECK_FALSE(manager.update(store, update));
    CHECK(manager.config() == openpanzer::defaultConfig());
}

TEST_CASE("UT-CFG-06: valid gun profile is stored atomically") {
    FakeConfigStore store;
    openpanzer::ConfigManager manager;
    REQUIRE(manager.load(store));
    openpanzer::Config update = manager.config();
    update.gunProfile = openpanzer::GunProfile{-5, 20};
    REQUIRE(manager.update(store, update));
    CHECK(store.stored.gunProfile == openpanzer::GunProfile{-5, 20});
    CHECK(manager.config().gunProfile == openpanzer::GunProfile{-5, 20});
}
