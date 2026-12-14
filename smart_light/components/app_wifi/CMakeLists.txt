idf_component_register(
    SRCS "net.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES app_insights app_core oled_driver esp_timer esp_wifi esp_event esp_netif lwip espressif__network_provisioning espressif__rmaker_app_network
)
