idf_component_register(
    SRCS "display_lvgl.c" "display_ui.c"
    INCLUDE_DIRS "include"
    REQUIRES
        driver
        esp_lcd
        esp_timer
        freertos
        lvgl
        esp_lcd_touch_cst816s
        spi_coordinator
)
