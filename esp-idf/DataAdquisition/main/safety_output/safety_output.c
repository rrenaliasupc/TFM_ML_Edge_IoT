/**
 * @file safety_output.c
 * @brief Safety Output Control Module Implementation
 */

#include "safety_output.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "SAFETY_OUT";

// ========================================
// Module State
// ========================================

static struct {
    bool initialized;
    safety_output_config_t config;
    safety_state_t current_state;
} safety_module = {
    .initialized = false,
    .current_state = SAFETY_STATE_NORMAL
};

// ========================================
// Internal Functions
// ========================================

/**
 * @brief Apply physical GPIO state based on safety state
 */
static void apply_gpio_state(safety_state_t state)
{
    int gpio_level;
    
    if (safety_module.config.active_low) {
        // Active LOW: SAFETY=0, NORMAL=1
        gpio_level = (state == SAFETY_STATE_SAFETY) ? 0 : 1;
    } else {
        // Active HIGH: SAFETY=1, NORMAL=0
        gpio_level = (state == SAFETY_STATE_SAFETY) ? 1 : 0;
    }
    
    gpio_set_level(safety_module.config.gpio_pin, gpio_level);
    
    ESP_LOGD(TAG, "GPIO %d set to %d (state=%s)", 
             safety_module.config.gpio_pin, gpio_level,
             state == SAFETY_STATE_SAFETY ? "SAFETY" : "NORMAL");
}

// ========================================
// Public Functions
// ========================================

esp_err_t SafetyOutput_Init(const safety_output_config_t *config)
{
    if (config == NULL) {
        ESP_LOGE(TAG, "Config is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    // Store configuration
    safety_module.config = *config;
    
    // Configure GPIO as output
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << config->gpio_pin),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    
    esp_err_t ret = gpio_config(&io_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure GPIO %d: %s", 
                 config->gpio_pin, esp_err_to_name(ret));
        return ret;
    }
    
    // Set initial state to NORMAL
    safety_module.current_state = SAFETY_STATE_NORMAL;
    apply_gpio_state(SAFETY_STATE_NORMAL);
    
    safety_module.initialized = true;
    
    ESP_LOGI(TAG, "Initialized - GPIO:%d, Delay:%lu ms, Active:%s",
             config->gpio_pin,
             config->activation_delay_ms,
             config->active_low ? "LOW" : "HIGH");
    
    return ESP_OK;
}

esp_err_t SafetyOutput_SetSafetyState(safety_state_t state)
{
    if (!safety_module.initialized) {
        ESP_LOGE(TAG, "Module not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (state != SAFETY_STATE_NORMAL && state != SAFETY_STATE_SAFETY) {
        ESP_LOGE(TAG, "Invalid state: %d", state);
        return ESP_ERR_INVALID_ARG;
    }
    
    if (safety_module.current_state != state) {
        ESP_LOGI(TAG, "State change: %s -> %s",
                 safety_module.current_state == SAFETY_STATE_SAFETY ? "SAFETY" : "NORMAL",
                 state == SAFETY_STATE_SAFETY ? "SAFETY" : "NORMAL");
        
        safety_module.current_state = state;
        apply_gpio_state(state);
    }
    
    return ESP_OK;
}

esp_err_t SafetyOutput_GenerateSafety(bool impact_detected, uint32_t impact_timestamp_ms)
{
    if (!safety_module.initialized) {
        ESP_LOGE(TAG, "Module not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    safety_state_t new_state;
    
    if (impact_detected) {
        // Get current time in milliseconds
        uint32_t current_time_ms = (uint32_t)(esp_timer_get_time() / 1000);
        
        // Calculate time elapsed since impact
        uint32_t time_since_impact_ms;
        if (current_time_ms >= impact_timestamp_ms) {
            time_since_impact_ms = current_time_ms - impact_timestamp_ms;
        } else {
            // Handle timer overflow (unlikely but possible)
            time_since_impact_ms = 0;
        }
        
        // Activate SAFETY if enough time has elapsed since impact
        if (time_since_impact_ms >= safety_module.config.activation_delay_ms) {
            new_state = SAFETY_STATE_SAFETY;
            
            ESP_LOGD(TAG, "Impact detected %lu ms ago - SAFETY ACTIVE", time_since_impact_ms);
        } else {
            // Not enough time has passed yet
            new_state = SAFETY_STATE_NORMAL;
            
            ESP_LOGD(TAG, "Impact detected %lu ms ago - waiting (%lu ms required)", 
                     time_since_impact_ms, safety_module.config.activation_delay_ms);
        }
    } else {
        // No impact detected - return to NORMAL
        new_state = SAFETY_STATE_NORMAL;
    }
    
    // Apply state change if different
    if (safety_module.current_state != new_state) {
        return SafetyOutput_SetSafetyState(new_state);
    }
    
    return ESP_OK;
}

safety_state_t SafetyOutput_GetState(void)
{
    return safety_module.current_state;
}
