idf_component_register(
    SRCS "audio.c"
    INCLUDE_DIRS "include"
    REQUIRES app_core
    PRIV_REQUIRES app_insights esp_driver_i2s
)
