idf_component_register(
    SRCS "rainmaker.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES app_insights app_core app_wifi esp_timer esp_event esp_hw_support lwip espressif__esp_rainmaker espressif__rmaker_common_events espressif__rmaker_app_network espressif__rmaker_time_sync
)
