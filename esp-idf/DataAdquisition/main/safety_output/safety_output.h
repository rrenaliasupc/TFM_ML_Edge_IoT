/**
 * @file safety_output.h
 * @brief Safety Output Control Module
 * 
 * Manages safety relay output based on impact detection
 * Controls GPIO output for safety mechanisms with configurable timing
 */

#ifndef SAFETY_OUTPUT_H
#define SAFETY_OUTPUT_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

// ========================================
// Configuration
// ========================================

/**
 * @brief Safety state enumeration
 */
typedef enum {
    SAFETY_STATE_NORMAL = 0,    ///< Normal operation (no safety condition)
    SAFETY_STATE_SAFETY = 1     ///< Safety condition active
} safety_state_t;

/**
 * @brief Safety output configuration
 */
typedef struct {
    int gpio_pin;                       ///< GPIO pin for relay output
    uint32_t activation_delay_ms;       ///< Time after impact to activate safety (ms)
    bool active_low;                    ///< True if relay activates on LOW signal
} safety_output_config_t;

// ========================================
// Default Configuration
// ========================================

#define SAFETY_OUTPUT_DEFAULT_CONFIG() {    \
    .gpio_pin = 9,                          \
    .activation_delay_ms = 100,             \
    .active_low = true                      \
}

// ========================================
// Function Prototypes
// ========================================

/**
 * @brief Initialize safety output module
 * 
 * @param config Pointer to configuration structure
 * @return esp_err_t ESP_OK on success, error code otherwise
 */
esp_err_t SafetyOutput_Init(const safety_output_config_t *config);

/**
 * @brief Set safety state manually
 * 
 * Allows direct control of safety output state
 * 
 * @param state Desired safety state (NORMAL or SAFETY)
 * @return esp_err_t ESP_OK on success
 */
esp_err_t SafetyOutput_SetSafetyState(safety_state_t state);

/**
 * @brief Process impact detection and generate safety signal
 * 
 * Evaluates impact data and activates safety output based on:
 * - Impact detection flag
 * - Time elapsed since impact
 * - Configured activation delay
 * 
 * @param impact_detected True if impact was detected
 * @param impact_timestamp_ms Timestamp of impact detection (milliseconds)
 * @return esp_err_t ESP_OK on success
 */
esp_err_t SafetyOutput_GenerateSafety(bool impact_detected, uint32_t impact_timestamp_ms);

/**
 * @brief Get current safety state
 * 
 * @return safety_state_t Current safety state
 */
safety_state_t SafetyOutput_GetState(void);

#endif // SAFETY_OUTPUT_H
