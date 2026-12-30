idf_component_register(
    SRCS "main.c" "test_card.c"
    INCLUDE_DIRS "."
    PRIV_REQUIRES bw154 esp_driver_gpio esp_timer esp_vfs_console
)
