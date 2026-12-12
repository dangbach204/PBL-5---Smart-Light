idf_component_register(
    SRCS
        "main.c"
        "state.c"
        "control.c"
        "textutil.c"
        "sprites.c"
        "font.c"
        "display.c"
        "effects.c"
        "audio.c"
        "web.c"
        "net.c"
        "rainmaker.c"
        "insights.c"
        "storage.c"
        "buttons.c"
        "oled.c"
    INCLUDE_DIRS "."
    EMBED_FILES "index.html"
    PRIV_REQUIRES esp_pm esp_driver_i2s esp_driver_gpio esp_driver_i2c esp_wifi esp_netif esp_event esp_http_server esp_timer nvs_flash lwip espressif__esp_insights espressif__esp_diagnostics espressif__rmaker_app_insights
)
