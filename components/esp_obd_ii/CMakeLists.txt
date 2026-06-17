# esp_obd_ii - self-contained OBD-II component.
# Public API in include/; implementation (decode, ISO-TP, ELM327 parsing, the
# two link state machines, and the ESP-IDF transport/CAN ports) in src/.
# The port sources are the ONLY place driver/twai.h and BT host headers appear.
idf_component_register(
    SRCS
        "src/obd.cpp"
        "src/obd_pids.cpp"
        "src/obd_dtc.cpp"
        "src/isotp.cpp"
        "src/elm327_parse.cpp"
        "src/elm327_link.cpp"
        "src/can_link.cpp"
        "src/hal_result.c"
        "src/port_can_twai.cpp"
        "src/port_obd_transport_ble.cpp"
        "src/port_obd_transport_spp.cpp"
        "src/port_obd_transport_factory.cpp"
    INCLUDE_DIRS "include"
    REQUIRES driver bt esp_timer
    PRIV_REQUIRES freertos log nvs_flash
)

# Bridge the Kconfig link/transport choice -> the OBD_* selection macros used in
# the #if guards of the link/port sources. (Tunables like UUIDs/pins are mapped
# in include/obd_config.h directly from CONFIG_*.)
if(CONFIG_OBD_LINK_ELM327)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE OBD_LINK_ELM327)
    if(CONFIG_OBD_TPT_SPP)
        target_compile_definitions(${COMPONENT_LIB} PRIVATE OBD_TPT_SPP)
    else()
        target_compile_definitions(${COMPONENT_LIB} PRIVATE OBD_TPT_BLE)
    endif()
elseif(CONFIG_OBD_LINK_CAN)
    target_compile_definitions(${COMPONENT_LIB} PRIVATE OBD_LINK_CAN)
endif()

# Strict warnings for this component's own translation units only.
target_compile_options(${COMPONENT_LIB} PRIVATE -Wextra -Wpedantic)
