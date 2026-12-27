if(COMMAND idf_component_register)
    idf_component_register(
        SRCS "src/nrf24.cpp" "src/config.cpp" "src/control.cpp"
        INCLUDE_DIRS "include"
    )
else()
    add_library(openpanzer_core STATIC
        src/nrf24.cpp
        src/config.cpp
        src/control.cpp
    )

    target_include_directories(openpanzer_core
        PUBLIC
            "${CMAKE_CURRENT_SOURCE_DIR}/include"
    )
endif()
