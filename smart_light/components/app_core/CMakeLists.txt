idf_component_register(
    SRCS "state.c" "control.c" "textutil.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "."
    REQUIRES freertos esp_timer
    PRIV_REQUIRES app_insights
)
