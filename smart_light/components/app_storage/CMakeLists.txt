idf_component_register(
    SRCS "storage.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_common
    PRIV_REQUIRES app_insights app_core nvs_flash
)
