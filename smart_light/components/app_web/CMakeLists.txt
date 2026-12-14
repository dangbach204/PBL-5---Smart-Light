idf_component_register(
    SRCS "web.c"
    INCLUDE_DIRS "include"
    PRIV_REQUIRES app_core app_storage app_rainmaker esp_http_server
    EMBED_FILES "index.html"
)
