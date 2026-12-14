idf_component_register(
    SRCS "display.c" "effects.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "."
    PRIV_REQUIRES app_insights display_assets app_core audio_driver espressif__led_strip
)
