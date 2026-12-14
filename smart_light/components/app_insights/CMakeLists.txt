idf_component_register(
    SRCS "insights.c" "app_insights.c" "packet_trace.c" "state_variables.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "."
    REQUIRES esp_common
    PRIV_REQUIRES esp_app_format esp_wifi esp_netif esp_timer esp_system esp_hw_support esp_event
                  espressif__cbor espressif__esp_insights espressif__esp_diagnostics
                  espressif__esp_rainmaker espressif__rmaker_common_events
)
