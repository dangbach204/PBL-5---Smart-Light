idf_component_register(
    SRCS "oled.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES app_insights app_core display_assets esp_driver_i2c esp_app_format
)
