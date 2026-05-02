/**
 * @file display_lvgl.h
 * @brief LVGL Display interface for ESP32-S3-Touch-LCD-2
 * 
 * Provides LCD display, touch input, and LVGL UI initialization
 * Based on official ESP32-S3-Touch-LCD-2 example
 */

#ifndef DISPLAY_LVGL_H
#define DISPLAY_LVGL_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

// ========================================
// Display Configuration
// ========================================

#define DISPLAY_H_RES           240
#define DISPLAY_V_RES           320
#define DISPLAY_PIXEL_CLOCK_HZ  (80 * 1000 * 1000)

// ========================================
// Public Functions
// ========================================

/**
 * @brief Initialize display system (LCD + Touch + LVGL)
 * 
 * Initializes SPI LCD (ST7789), I2C touch (CST816S), and LVGL library
 * Must be called before using any display functions
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t display_lvgl_init(void);

/**
 * @brief Deinitialize display system
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t display_lvgl_deinit(void);

/**
 * @brief Lock LVGL mutex
 * 
 * Must be called before any LVGL API calls
 * 
 * @param timeout_ms Timeout in milliseconds (-1 for infinite)
 * @return bool true if locked successfully
 */
bool display_lvgl_lock(int timeout_ms);

/**
 * @brief Unlock LVGL mutex
 */
void display_lvgl_unlock(void);

/**
 * @brief Set display brightness
 * 
 * @param level Brightness level (0-100%)
 * @return esp_err_t ESP_OK on success
 */
esp_err_t display_set_brightness(uint8_t level);

/**
 * @brief Get I2C port used by display (for sharing with IMU)
 * 
 * @return i2c_port_t I2C port number
 */
i2c_port_t display_get_i2c_port(void);

#ifdef __cplusplus
}
#endif

#endif // DISPLAY_LVGL_H
