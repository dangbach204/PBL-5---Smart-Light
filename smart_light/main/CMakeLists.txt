idf_component_register(
    SRCS "app_main.c" "app_driver.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES app_insights app_core app_storage app_wifi app_rainmaker app_web
                  button light_driver audio_driver oled_driver esp_pm esp_hw_support
)
