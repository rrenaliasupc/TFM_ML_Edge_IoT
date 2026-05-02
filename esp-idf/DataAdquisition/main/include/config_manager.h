/**
 * @file config_manager.h
 * @brief Configuration management system
 * 
 * Loads configuration from NVS, Kconfig defaults, and runtime changes
 * Provides unified access to all system configuration parameters
 */

#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H

#include "esp_err.h"
#include "common_types.h"
#include "wifi_manager.h"
#include "data_storage.h"
#include "maneuver_detector.h"

// ========================================
// Master Configuration Structure
// ========================================

/**
 * @brief Complete system configuration
 */
typedef struct {
    acquisition_config_t acquisition;
    storage_config_t storage;
    wifi_config_t wifi;
    maneuver_detector_config_t maneuver_detector;
} system_config_t;

// ========================================
// Function Prototypes
// ========================================

/**
 * @brief Initialize configuration manager
 * 
 * Loads configuration from NVS or uses Kconfig defaults
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t config_manager_init(void);

/**
 * @brief Get current system configuration
 * 
 * @param config Pointer to store configuration
 * @return esp_err_t ESP_OK on success
 */
esp_err_t config_manager_get_config(system_config_t *config);

/**
 * @brief Update system configuration
 * 
 * @param config New configuration to apply
 * @return esp_err_t ESP_OK on success
 */
esp_err_t config_manager_set_config(const system_config_t *config);

/**
 * @brief Save configuration to NVS (persistent)
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t config_manager_save_to_nvs(void);

/**
 * @brief Load configuration from NVS
 * 
 * @return esp_err_t ESP_OK on success, ESP_ERR_NOT_FOUND if not saved
 */
esp_err_t config_manager_load_from_nvs(void);

/**
 * @brief Reset to factory defaults (from Kconfig)
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t config_manager_reset_to_defaults(void);

/**
 * @brief Print current configuration
 * 
 * Outputs configuration to console for debugging
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t config_manager_print_config(void);

/**
 * @brief Update single acquisition parameter
 * 
 * @param param_name Parameter name (e.g., "imu_freq_hz")
 * @param value New value
 * @return esp_err_t ESP_OK on success
 */
esp_err_t config_manager_set_param(const char *param_name, int32_t value);

/**
 * @brief Get single acquisition parameter
 * 
 * @param param_name Parameter name
 * @param value Pointer to store value
 * @return esp_err_t ESP_OK on success
 */
esp_err_t config_manager_get_param(const char *param_name, int32_t *value);

#endif // CONFIG_MANAGER_H
