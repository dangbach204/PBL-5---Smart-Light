idf_component_register(
    SRCS "buttons.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES app_insights app_core oled_driver display_assets esp_driver_gpio
)
