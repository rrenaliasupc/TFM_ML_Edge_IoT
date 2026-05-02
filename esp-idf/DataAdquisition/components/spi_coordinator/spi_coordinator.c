/**
 * @file spi_coordinator.c
 * @brief SPI Bus Coordinator implementation
 */

#include "spi_coordinator.h"
#include "driver/spi_master.h"
#include "esp_log.h"

// ========================================
// Pin Definitions (ESP32-S3-Touch-LCD-2)
// ========================================

#define PIN_NUM_SCLK        39
#define PIN_NUM_MOSI        38
#define PIN_NUM_MISO        40

// Chip Select Pins (assigned to different devices)
#define PIN_NUM_LCD_CS      45  // LCD on CS 45
#define PIN_NUM_SD_CS       41  // SD Card on CS 41

// SPI Configuration
#define SHARED_SPI_HOST     SPI2_HOST

// ========================================
// Private Variables
// ========================================

static const char *TAG = "spi_coordinator";
static SemaphoreHandle_t s_spi_coord_mutex = NULL;
static volatile bool s_sd_wants_access = false;  // SD priority flag

// ========================================
// Public Functions
// ========================================

esp_err_t spi_coordinator_init_bus(void)
{
    ESP_LOGI(TAG, "Initializing shared SPI bus on SPI2");
    ESP_LOGI(TAG, "  SCLK: GPIO%d", PIN_NUM_SCLK);
    ESP_LOGI(TAG, "  MOSI: GPIO%d", PIN_NUM_MOSI);
    ESP_LOGI(TAG, "  MISO: GPIO%d", PIN_NUM_MISO);
    ESP_LOGI(TAG, "  LCD CS: GPIO%d", PIN_NUM_LCD_CS);
    ESP_LOGI(TAG, "  SD CS: GPIO%d", PIN_NUM_SD_CS);
    
    spi_bus_config_t buscfg = {
        .sclk_io_num = PIN_NUM_SCLK,
        .mosi_io_num = PIN_NUM_MOSI,
        .miso_io_num = PIN_NUM_MISO,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4000,
    };
    
    // Initialize SPI bus - this will be shared by LCD and SD card
    esp_err_t ret = spi_bus_initialize(SHARED_SPI_HOST, &buscfg, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize SPI bus: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ESP_LOGI(TAG, "SPI bus initialized successfully (shared between LCD and SD)");
    return ESP_OK;
}

esp_err_t spi_coordinator_init_mutex(void)
{
    if (s_spi_coord_mutex != NULL) {
        ESP_LOGW(TAG, "SPI coordination mutex already created");
        return ESP_OK;
    }
    
    s_spi_coord_mutex = xSemaphoreCreateMutex();
    if (s_spi_coord_mutex == NULL) {
        ESP_LOGE(TAG, "Failed to create SPI coordination mutex");
        return ESP_ERR_NO_MEM;
    }
    
    ESP_LOGI(TAG, "SPI coordination mutex created successfully");
    ESP_LOGI(TAG, "All SPI tasks must use this mutex to prevent conflicts");
    return ESP_OK;
}

bool spi_coordinator_acquire_lcd(uint32_t timeout_ms)
{
    // CRITICAL: Check if SD wants access before trying to acquire
    // This ensures SD operations get priority and avoid starvation
    if (s_sd_wants_access) {
        ESP_LOGD(TAG, "[PRIORITY] LCD yielding to SD request");
        return false;  // Let SD have priority
    }
    
    if (s_spi_coord_mutex == NULL) {
        ESP_LOGE(TAG, "SPI coordination mutex not initialized!");
        return false;
    }
    
    TickType_t timeout_ticks = pdMS_TO_TICKS(timeout_ms);
    return xSemaphoreTake(s_spi_coord_mutex, timeout_ticks) == pdTRUE;
}

bool spi_coordinator_acquire_sd(uint32_t timeout_ms)
{
    // Signal that SD wants access - LVGL will stop trying to acquire
    s_sd_wants_access = true;
    ESP_LOGD(TAG, "[PRIORITY] SD requesting access (flag set)");
    
    if (s_spi_coord_mutex == NULL) {
        ESP_LOGE(TAG, "SPI coordination mutex not initialized!");
        s_sd_wants_access = false;
        return false;
    }
    
    TickType_t timeout_ticks = pdMS_TO_TICKS(timeout_ms);
    bool acquired = xSemaphoreTake(s_spi_coord_mutex, timeout_ticks) == pdTRUE;
    
    if (!acquired) {
        // Failed to acquire - clear our flag
        s_sd_wants_access = false;
        ESP_LOGE(TAG, "[PRIORITY] SD failed to acquire mutex, clearing flag");
    } else {
        // Successfully acquired - keep flag set until release
        ESP_LOGD(TAG, "[PRIORITY] SD acquired mutex successfully (flag still set)");
    }
    
    return acquired;
}

void spi_coordinator_release(void)
{
    if (s_spi_coord_mutex == NULL) {
        ESP_LOGE(TAG, "SPI coordination mutex not initialized!");
        return;
    }
    
    // CRITICAL: Clear SD priority flag BEFORE releasing mutex
    // This prevents race condition where LVGL acquires before flag is cleared
    if (s_sd_wants_access) {
        s_sd_wants_access = false;
        ESP_LOGD(TAG, "[PRIORITY] SD flag cleared before releasing mutex - LVGL can resume");
    }
    
    xSemaphoreGive(s_spi_coord_mutex);
}

int spi_coordinator_get_host(void)
{
    return SHARED_SPI_HOST;
}
