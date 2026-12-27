# Project Toolchain

- Target: ESP32-WROOM-32.
- OpenOCD board profile: `.vscode/openocd/board/esp32-nodemcu-32s.cfg` (NodeMCU-32S).
- The NodeMCU-32S USB connector is UART-only; JTAG debugging requires an external adapter.
- Framework: ESP-IDF 6.1.1.
- Language standard: C++26.
- Build environment: GitHub Actions container `espressif/idf:v6.1.1`.
- Development environment: `.devcontainer/devcontainer.json` uses the pinned `espressif/idf:v6.1.1` container.
- No mandatory local ESP-IDF installation.
- Firmware artifact: produced by CI for each commit.
- First server peer: Raspberry Pi 5 or Linux laptop.

Host tests use CMake without ESP-IDF headers. Their doctest and cJSON source
revisions are pinned in `test/host/dependencies.lock.cmake`; AddressSanitizer
and UBSan are enabled by default.

Run host tests with:

```bash
cmake -S test/host -B build/host -DCMAKE_BUILD_TYPE=Debug
cmake --build build/host
ctest --test-dir build/host --output-on-failure
```

CI builds the firmware and Unity target-test app in the pinned ESP-IDF
container. The target-test app is only compiled by CI; running target tests
requires an ESP32 board.
