#pragma once

#include "openpanzer/config.hpp"

namespace openpanzer {

class NvsConfigStore final : public IConfigStore {
public:
    NvsConfigStore();
    ~NvsConfigStore() override = default;

    ConfigStoreStatus load(Config& config) override;
    ConfigStoreStatus save(const Config& config) override;
};

} // namespace openpanzer
