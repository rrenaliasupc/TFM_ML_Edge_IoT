/**
 * @file main.c
 * @brief Garage Door Data Acquisition System - Main Application Entry Point
 * 
 * Dual-mode application:
 * - CALIBRATION_MODE: Sensor testing and calibration
 * - PRODUCTION_MODE: Full data acquisition with FreeRTOS tasks
 * 
 * Mode selection via menuconfig: Application Mode
 */

#include "esp_log.h"
#include "nvs_flash.h"

#ifdef CONFIG_CALIBRATION_MODE
#include "main_calibration.h"
#endif

#ifdef CONFIG_PRODUCTION_MODE
#include "main_production.h"
#endif

// ========================================
// APPLICATION ENTRY POINT
// ========================================

void app_main(void)
{
    // Initialize NVS (common for both modes)
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    
    // Dispatch to appropriate mode
#ifdef CONFIG_CALIBRATION_MODE
    calibration_main();
#elif defined(CONFIG_PRODUCTION_MODE)
    production_main();
#else
    #error "No application mode selected! Run 'idf.py menuconfig' and select Application Mode"
#endif
}
