/**
 * @file display_lvgl.c
 * @brief LVGL Display implementation for ESP32-S3-Touch-LCD-2
 * 
 * Based on official example 02_lvgl_qmi8658
 */

#include <stdio.h>
#include "esp_timer.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_vendor.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_touch_cst816s.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "driver/ledc.h"
#include "driver/i2c.h"
#include "esp_log.h"
#include "display_lvgl.h"
#include "spi_coordinator.h"

// ========================================
// Pin Definitions (ESP32-S3-Touch-LCD-2)
// ========================================

// SPI LCD Pins
#define PIN_NUM_SCLK        39
#define PIN_NUM_MOSI        38
#define PIN_NUM_MISO        40
#define PIN_NUM_LCD_DC      42
#define PIN_NUM_LCD_RST     -1
#define PIN_NUM_LCD_CS      45
#define PIN_NUM_BK_LIGHT    1

// I2C Touch Pins
#define I2C_NUM             I2C_NUM_0
#define PIN_NUM_I2C_SDA     48
#define PIN_NUM_I2C_SCL     47

// SPI Configuration
#define SPI_HOST            SPI2_HOST
#define LCD_CMD_BITS        8
#define LCD_PARAM_BITS      8

// Backlight PWM Configuration
#define LCD_BL_LEDC_TIMER       LEDC_TIMER_0
#define LCD_BL_LEDC_MODE        LEDC_LOW_SPEED_MODE
#define LCD_BL_LEDC_CHANNEL     LEDC_CHANNEL_0
#define LCD_BL_LEDC_DUTY_RES    LEDC_TIMER_10_BIT
#define LCD_BL_LEDC_DUTY        (1024)
#define LCD_BL_LEDC_FREQUENCY   (10000)

// LVGL Configuration
#define LVGL_TICK_PERIOD_MS     2
#define LVGL_TASK_MAX_DELAY_MS  500
#define LVGL_TASK_MIN_DELAY_MS  1

// ========================================
// Private Variables
// ========================================

static const char *TAG = "display_lvgl";

static lv_indev_drv_t s_indev_drv;      // Input device driver (Touch)
static lv_disp_drv_t s_disp_drv;        // Display driver
static SemaphoreHandle_t s_lvgl_mux = NULL;

static esp_lcd_panel_handle_t s_panel_handle = NULL;
static esp_lcd_touch_handle_t s_touch_handle = NULL;

// ========================================
// Private Function Declarations
// ========================================

static esp_err_t init_spi_lcd(void);
static esp_err_t init_i2c_touch(void);
static esp_err_t init_backlight(void);
static void init_lvgl(void);
static void lv_port_disp_init(void);
static void lv_port_indev_init(void);
static void lvgl_tick_timer_init(uint32_t ms);

static bool notify_lvgl_flush_ready(esp_lcd_panel_io_handle_t panel_io, 
                                   esp_lcd_panel_io_event_data_t *edata, 
                                   void *user_ctx);
static void increase_lvgl_tick(void *arg);
static void lvgl_flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_map);
static void lvgl_touch_cb(lv_indev_drv_t *drv, lv_indev_data_t *data);

// ========================================
// Public Functions
// ========================================

esp_err_t display_lvgl_init(void)
{
    ESP_LOGI(TAG, "Initializing display system...");
    
    // Create LVGL mutex
    s_lvgl_mux = xSemaphoreCreateRecursiveMutex();
    if (s_lvgl_mux == NULL) {
        ESP_LOGE(TAG, "Failed to create LVGL mutex");
        return ESP_FAIL;
    }
    
    //(Step 1: Initialize LVGL library
    lv_init();
    
    // Step 2: Initialize SPI LCD
    ESP_ERROR_CHECK(init_spi_lcd());
    
    // Step 3: Initialize I2C Touch
    ESP_ERROR_CHECK(init_i2c_touch());
    
    // Step 4: Initialize LVGL display and input
    lv_port_disp_init();
    lv_port_indev_init();
    
    // Step 5: Start LVGL tick timer
    lvgl_tick_timer_init(LVGL_TICK_PERIOD_MS);
    
    // Step 6: Initialize and configure backlight
    ESP_ERROR_CHECK(init_backlight());
    ESP_ERROR_CHECK(display_set_brightness(80));  // 80% brightness
    
    ESP_LOGI(TAG, "Display system initialized successfully");
    return ESP_OK;
}

esp_err_t display_lvgl_deinit(void)
{
    // Disable sensors and cleanup
    // TODO: Implement proper cleanup
    return ESP_OK;
}

bool display_lvgl_lock(int timeout_ms)
{
    const TickType_t timeout_ticks = (timeout_ms == -1) ? portMAX_DELAY : pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTakeRecursive(s_lvgl_mux, timeout_ticks) == pdTRUE;
}

void display_lvgl_unlock(void)
{
    xSemaphoreGiveRecursive(s_lvgl_mux);
}

i2c_port_t display_get_i2c_port(void)
{
    return I2C_NUM;
}

esp_err_t display_set_enabled(bool enabled)
{
    if (s_panel_handle == NULL) {
        ESP_LOGE(TAG, "Display not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "%s LCD panel", enabled ? "Enabling" : "Disabling");
    return esp_lcd_panel_disp_on_off(s_panel_handle, enabled);
}

// ========================================
// Initialization Functions
//========================================

static esp_err_t init_spi_lcd(void)
{
    // Note: SPI bus is already initialized by spi_coordinator_init_bus()
    // We only attach the LCD device to the shared bus
    
    ESP_LOGI(TAG, "Attaching LCD to shared SPI bus");
    esp_lcd_panel_io_handle_t io_handle = NULL;
    esp_lcd_panel_io_spi_config_t io_config = {
        .dc_gpio_num = PIN_NUM_LCD_DC,
        .cs_gpio_num = PIN_NUM_LCD_CS,
        .pclk_hz = DISPLAY_PIXEL_CLOCK_HZ,
        .lcd_cmd_bits = LCD_CMD_BITS,
        .lcd_param_bits = LCD_PARAM_BITS,
        .spi_mode = 0,
        .trans_queue_depth = 10,
        .on_color_trans_done = notify_lvgl_flush_ready,
    };
    
    // Get the shared SPI host from coordinator
    spi_host_device_t shared_host = (spi_host_device_t)spi_coordinator_get_host();
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)shared_host, &io_config, &io_handle));
    
    esp_lcd_panel_dev_config_t panel_config = {
        .reset_gpio_num = PIN_NUM_LCD_RST,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 16,
    };
    
    ESP_LOGI(TAG, "Install ST7789 panel driver");
    ESP_ERROR_CHECK(esp_lcd_new_panel_st7789(io_handle, &panel_config, &s_panel_handle));
    
    ESP_ERROR_CHECK(esp_lcd_panel_reset(s_panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_init(s_panel_handle));
    ESP_ERROR_CHECK(esp_lcd_panel_mirror(s_panel_handle, false, false));
    ESP_ERROR_CHECK(esp_lcd_panel_swap_xy(s_panel_handle, false));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(s_panel_handle, true));
    ESP_ERROR_CHECK(esp_lcd_panel_invert_color(s_panel_handle, true));
    
    return ESP_OK;
}

static esp_err_t init_i2c_touch(void)
{
    ESP_LOGI(TAG, "Initialize I2C bus");
    const i2c_config_t i2c_conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = PIN_NUM_I2C_SDA,
        .scl_io_num = PIN_NUM_I2C_SCL,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 400000,
    };
    ESP_ERROR_CHECK(i2c_param_config(I2C_NUM, &i2c_conf));
    ESP_ERROR_CHECK(i2c_driver_install(I2C_NUM, i2c_conf.mode, 0, 0, 0));
    
    ESP_LOGI(TAG, "Initialize touch IO (I2C)");
    esp_lcd_panel_io_handle_t tp_io_handle = NULL;
    esp_lcd_panel_io_i2c_config_t tp_io_config = ESP_LCD_TOUCH_IO_I2C_CST816S_CONFIG();
    // Remove scl_speed_hz for legacy I2C driver (already set during i2c_param_config)
    tp_io_config.scl_speed_hz = 0;
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_i2c((esp_lcd_i2c_bus_handle_t)I2C_NUM, &tp_io_config, &tp_io_handle));
    
    esp_lcd_touch_config_t tp_cfg = {
        .x_max = DISPLAY_V_RES,
        .y_max = DISPLAY_H_RES,
        .rst_gpio_num = -1,
        .int_gpio_num = -1,
        .flags = {
            .swap_xy = 0,
            .mirror_x = 0,
            .mirror_y = 0,
        },
    };
    
    ESP_LOGI(TAG, "Initialize touch controller CST816S");
    ESP_ERROR_CHECK(esp_lcd_touch_new_i2c_cst816s(tp_io_handle, &tp_cfg, &s_touch_handle));
    
    return ESP_OK;
}

static esp_err_t init_backlight(void)
{
    gpio_set_direction(PIN_NUM_BK_LIGHT, GPIO_MODE_OUTPUT);
    gpio_set_level(PIN_NUM_BK_LIGHT, 1);
    
    ledc_timer_config_t ledc_timer = {
        .speed_mode = LCD_BL_LEDC_MODE,
        .timer_num = LCD_BL_LEDC_TIMER,
        .duty_resolution = LCD_BL_LEDC_DUTY_RES,
        .freq_hz = LCD_BL_LEDC_FREQUENCY,
        .clk_cfg = LEDC_AUTO_CLK
    };
    ESP_ERROR_CHECK(ledc_timer_config(&ledc_timer));
    
    ledc_channel_config_t ledc_channel = {
        .speed_mode = LCD_BL_LEDC_MODE,
        .channel = LCD_BL_LEDC_CHANNEL,
        .timer_sel = LCD_BL_LEDC_TIMER,
        .intr_type = LEDC_INTR_DISABLE,
        .gpio_num = PIN_NUM_BK_LIGHT,
        .duty = 0,
        .hpoint = 0
    };
    ESP_ERROR_CHECK(ledc_channel_config(&ledc_channel));
    
    return ESP_OK;
}

esp_err_t display_set_brightness(uint8_t level)
{
    if (level > 100) {
        ESP_LOGE(TAG, "Brightness value out of range");
        return ESP_ERR_INVALID_ARG;
    }
    
    uint32_t duty = (level * (LCD_BL_LEDC_DUTY - 1)) / 100;
    ESP_ERROR_CHECK(ledc_set_duty(LCD_BL_LEDC_MODE, LCD_BL_LEDC_CHANNEL, duty));
    ESP_ERROR_CHECK(ledc_update_duty(LCD_BL_LEDC_MODE, LCD_BL_LEDC_CHANNEL));
    
    ESP_LOGI(TAG, "LCD brightness set to %d%%", level);
    return ESP_OK;
}

// ========================================
// LVGL Integration
// ========================================

static bool notify_lvgl_flush_ready(esp_lcd_panel_io_handle_t panel_io, 
                                   esp_lcd_panel_io_event_data_t *edata, 
                                   void *user_ctx)
{
    lv_disp_flush_ready(&s_disp_drv);
    return false;
}

static void increase_lvgl_tick(void *arg)
{
    lv_tick_inc(LVGL_TICK_PERIOD_MS);
}

static void lvgl_flush_cb(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_map)
{
    int offsetx1 = area->x1;
    int offsetx2 = area->x2;
    int offsety1 = area->y1;
    int offsety2 = area->y2;

    // flush_ready is signalled by notify_lvgl_flush_ready (DMA-done ISR).
    // With partial buffers (no full_refresh) the regions are small enough to
    // fit within the SPI trans_queue_depth=10 without overflowing.
    esp_lcd_panel_draw_bitmap(s_panel_handle, offsetx1, offsety1, offsetx2 + 1, offsety2 + 1, color_map);
}

static void lvgl_touch_cb(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    uint16_t touchpad_x[1] = {0};
    uint16_t touchpad_y[1] = {0};
    uint8_t touchpad_cnt = 0;
    
    esp_lcd_touch_read_data(s_touch_handle);
    bool touchpad_pressed = esp_lcd_touch_get_coordinates(s_touch_handle, touchpad_x, touchpad_y, NULL, &touchpad_cnt, 1);
    
    if (touchpad_pressed && touchpad_cnt > 0) {
        data->point.x = touchpad_x[0];
        data->point.y = touchpad_y[0];
        data->state = LV_INDEV_STATE_PRESSED;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

static void lv_port_disp_init(void)
{
    // Two partial buffers (1/10 of screen each) — LVGL flushes dirty regions
    // only, keeping SPI transactions well within trans_queue_depth=10.
    static lv_disp_draw_buf_t draw_buf;
    const size_t buf_lines = DISPLAY_V_RES / 10;
    lv_color_t *buf1 = heap_caps_malloc(DISPLAY_H_RES * buf_lines * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
    assert(buf1);
    lv_color_t *buf2 = heap_caps_malloc(DISPLAY_H_RES * buf_lines * sizeof(lv_color_t), MALLOC_CAP_SPIRAM);
    assert(buf2);
    lv_disp_draw_buf_init(&draw_buf, buf1, buf2, DISPLAY_H_RES * buf_lines);

    lv_disp_drv_init(&s_disp_drv);
    s_disp_drv.hor_res = DISPLAY_H_RES;
    s_disp_drv.ver_res = DISPLAY_V_RES;
    s_disp_drv.flush_cb = lvgl_flush_cb;
    s_disp_drv.draw_buf = &draw_buf;
    // full_refresh deliberately NOT set: partial rendering avoids SPI queue overflow.
    
    lv_disp_drv_register(&s_disp_drv);
}

static void lv_port_indev_init(void)
{
    lv_indev_drv_init(&s_indev_drv);
    s_indev_drv.type = LV_INDEV_TYPE_POINTER;
    s_indev_drv.read_cb = lvgl_touch_cb;
    s_indev_drv.user_data = s_touch_handle;
    
    lv_indev_drv_register(&s_indev_drv);
}

static void lvgl_tick_timer_init(uint32_t ms)
{
    ESP_LOGI(TAG, "Install LVGL tick timer");
    const esp_timer_create_args_t lvgl_tick_timer_args = {
        .callback = &increase_lvgl_tick,
        .name = "lvgl_tick"
    };
    esp_timer_handle_t lvgl_tick_timer = NULL;
    ESP_ERROR_CHECK(esp_timer_create(&lvgl_tick_timer_args, &lvgl_tick_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(lvgl_tick_timer, ms * 1000));
}
