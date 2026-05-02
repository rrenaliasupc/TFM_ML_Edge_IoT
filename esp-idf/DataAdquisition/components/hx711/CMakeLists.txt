idf_component_register(
    SRCS "hx711_pressure.c"
    INCLUDE_DIRS "include"
    REQUIRES driver esp_timer
)
