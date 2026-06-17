# Root demo / build-verify harness. Consumes the esp_obd_ii component the same
# way an external project would (single REQUIRES, no internal wiring).
idf_component_register(
    SRCS "app_main.cpp" "obd_service.cpp"
    INCLUDE_DIRS "."
    REQUIRES esp_obd_ii esp_timer nvs_flash
    PRIV_REQUIRES freertos log
)
target_compile_options(${COMPONENT_LIB} PRIVATE -Wextra -Wpedantic)
