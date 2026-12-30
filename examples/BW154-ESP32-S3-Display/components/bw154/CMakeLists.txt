idf_component_register(
    SRCS "jd79660.c" "epd_bus.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES esp_driver_gpio esp_driver_spi esp_timer esp_rom
)
