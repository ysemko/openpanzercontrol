if(COMMAND idf_component_register)
    idf_component_register(
        SRCS "src/nvs_config_store.cpp" "src/esp32_spi_nrf24.cpp"
        INCLUDE_DIRS "include"
        REQUIRES core nvs_flash esp_driver_gpio esp_driver_spi
    )
endif()
