/**
 * @file spi_coordinator.h
 * @brief SPI Bus Coordinator - Manages shared SPI access between LCD and SD card
 * 
 * This module provides SPI bus initialization and coordination for ESP32-S3-Touch-LCD-2.
 * Both the LCD (via esp_lcd) and SD card (via sdspi_host) share SPI2_HOST.
 * 
 * CRITICAL: A coordination semaphore protects against DMA async (LCD) vs polling (SD) conflicts.
 * The 200ms wait after acquiring the semaphore allows pending LCD DMA transactions to complete.
 */

#pragma once

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize the shared SPI bus
 * 
 * This MUST be called FIRST before any LCD or SD initialization.
 * Initializes SPI2_HOST with pins configured for ESP32-S3-Touch-LCD-2.
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t spi_coordinator_init_bus(void);

/**
 * @brief Initialize the SPI coordination semaphore
 * 
 * This MUST be called AFTER LCD and SD initialization, before starting tasks.
 * Creates the mutex used to coordinate SPI access between LCD and SD operations.
 * 
 * @return ESP_OK on success, error code otherwise
 */
esp_err_t spi_coordinator_init_mutex(void);

/**
 * @brief Acquire exclusive SPI bus access for LCD operations
 * 
 * Use this before LVGL timer processing or LCD animations.
 * Recommended timeout: 50ms for LCD operations.
 * 
 * @param timeout_ms Timeout in milliseconds to wait for the semaphore
 * @return true if acquired, false if timeout
 */
bool spi_coordinator_acquire_lcd(uint32_t timeout_ms);

/**
 * @brief Acquire exclusive SPI bus access for SD card operations
 * 
 * CRITICAL: After acquiring, you MUST wait 200ms before SD operations
 * to allow any pending LCD DMA transactions to complete.
 * Recommended timeout: 500ms for SD operations.
 * 
 * @param timeout_ms Timeout in milliseconds to wait for the semaphore
 * @return true if acquired, false if timeout
 */
bool spi_coordinator_acquire_sd(uint32_t timeout_ms);

/**
 * @brief Release SPI bus access
 * 
 * Call this after completing LCD or SD operations.
 */
void spi_coordinator_release(void);

/**
 * @brief Get the SPI host number
 * 
 * @return SPI2_HOST
 */
int spi_coordinator_get_host(void);

#ifdef __cplusplus
}
#endif
