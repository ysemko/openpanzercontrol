# Engineering Standard

- Use ESP-IDF 6.1.1 and C++26.
- Separate ESP-IDF dependencies from application logic.
- Use ESP-IDF error codes and native logging.
- Never allow exceptions to escape FreeRTOS task entry points.
- Check relevant ESP-IDF return values and propagate failures.
- Prefer RAII and static or deterministic allocation.
- Use the WROOM-32 target for v1; do not add a turret ESP32 silently.
- Keep NRF24 and HTTP handlers below the command-arbitration layer.
