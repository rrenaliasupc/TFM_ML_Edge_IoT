/**
 * @file hx711_pressure.c
 * @brief HX711 load cell/pressure sensor driver for ESP32-S3
 * 
 * GPIO-based bit-banging driver for HX711 24-bit ADC
 * Adapted from HX711 Arduino library but optimized for ESP-IDF
 */

#include <string.h>
#include <math.h>
#include "esp_log.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "hx711_pressure.h"

static const char *TAG = "HX711";

// ========================================
// Private Variables
// ========================================

static gpio_num_t s_dout_pin;
static gpio_num_t s_sck_pin;
static hx711_gain_t s_gain = HX711_GAIN_128;

static int32_t s_offset = 0;
static float s_scale = 1.0f;

static bool s_initialized = false;

// Impact detection state
static bool s_impact_detection_enabled = false;
static float s_impact_threshold_kg = 1.0f;
static uint32_t s_impact_debounce_ms = 100;
static bool s_impact_detected = false;
static uint32_t s_last_impact_time_ms = 0;

// ========================================
// Private Functions
// ========================================

/**
 * @brief Wait for HX711 to be ready (DOUT goes low)
 * 
 * @param timeout_ms Timeout in milliseconds
 * @return true if ready, false on timeout
 */
static bool hx711_wait_ready(uint32_t timeout_ms)
{
    uint32_t start_time = xTaskGetTickCount() * portTICK_PERIOD_MS;
    
    while (gpio_get_level(s_dout_pin) == 1) {
        uint32_t elapsed = (xTaskGetTickCount() * portTICK_PERIOD_MS) - start_time;
        if (elapsed > timeout_ms) {
            return false;
        }
        // Use microsecond delay for better responsiveness
        esp_rom_delay_us(100);
    }
    
    return true;
}

/**
 * @brief Read raw 24-bit value from HX711
 * 
 * This function implements the HX711 serial protocol:
 * - 24 clock pulses to read data
 * - 1-3 additional pulses to set gain for next reading
 */
static int32_t hx711_read_raw_internal(bool *success)
{
    // Wait for sensor to be ready (HX711 needs 60-80ms per conversion)
    if (!hx711_wait_ready(1000)) {
        ESP_LOGW(TAG, "Sensor not ready (timeout)");
        *success = false;
        return 0;
    }
    
    *success = true;
    
    uint32_t value = 0;
    
    // Disable interrupts for timing-critical section
    portDISABLE_INTERRUPTS();
    
    // Read 24 bits (MSB first)
    for (int i = 0; i < 24; i++) {
        gpio_set_level(s_sck_pin, 1);
        esp_rom_delay_us(1);
        
        value = (value << 1) | gpio_get_level(s_dout_pin);
        
        gpio_set_level(s_sck_pin, 0);
        esp_rom_delay_us(1);
    }
    
    // Set gain for next reading (1-3 additional pulses)
    for (int i = 0; i < s_gain; i++) {
        gpio_set_level(s_sck_pin, 1);
        esp_rom_delay_us(1);
        gpio_set_level(s_sck_pin, 0);
        esp_rom_delay_us(1);
    }
    
    portENABLE_INTERRUPTS();
    
    // Convert 24-bit two's complement to 32-bit signed
    if (value & 0x800000) {
        value |= 0xFF000000;
    }
    
    return (int32_t)value;
}

// ========================================
// Public Functions
// ========================================

esp_err_t hx711_init(const hx711_config_t *config)
{
    if (config == NULL) {
        ESP_LOGE(TAG, "Config is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    ESP_LOGI(TAG, "Initializing HX711 pressure sensor...");
    
    s_dout_pin = config->dout_pin;
    s_sck_pin = config->sck_pin;
    s_gain = config->gain;
    s_offset = config->offset;
    s_scale = config->scale;
    
    // Configure impact detection
    s_impact_detection_enabled = config->enable_impact_detection;
    s_impact_threshold_kg = config->impact_threshold_kg;
    s_impact_debounce_ms = config->impact_debounce_ms;
    
    // Configure GPIO pins
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << s_sck_pin),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io_conf);
    
    io_conf.pin_bit_mask = (1ULL << s_dout_pin);
    io_conf.mode = GPIO_MODE_INPUT;
    gpio_config(&io_conf);
    
    // Set SCK low initially
    gpio_set_level(s_sck_pin, 0);
    
    // Wait for sensor to stabilize
    vTaskDelay(pdMS_TO_TICKS(100));
    
    // Verify sensor is responsive
    if (!hx711_is_ready()) {
        ESP_LOGW(TAG, "HX711 not ready after init");
    }
    
    s_initialized = true;
    ESP_LOGI(TAG, "HX711 initialized (DOUT=%d, SCK=%d, gain=%d)", 
             s_dout_pin, s_sck_pin, s_gain);
    
    return ESP_OK;
}

esp_err_t hx711_deinit(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    // Power down the sensor
    hx711_power_down();
    
    // Reset GPIO pins
    gpio_reset_pin(s_dout_pin);
    gpio_reset_pin(s_sck_pin);
    
    s_initialized = false;
    ESP_LOGI(TAG, "HX711 deinitialized");
    
    return ESP_OK;
}

esp_err_t hx711_read_raw(int32_t *raw_value)
{
    if (!s_initialized || raw_value == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    
    // HX711 needs time between readings (min 200ms for reliable operation with load)
    static uint32_t last_read_time = 0;
    uint32_t current_time = xTaskGetTickCount() * portTICK_PERIOD_MS;
    uint32_t elapsed = current_time - last_read_time;
    
    if (last_read_time > 0 && elapsed < 200) {
        vTaskDelay(pdMS_TO_TICKS(200 - elapsed));
    }
    
    if (!hx711_is_ready()) {
        ESP_LOGW(TAG, "HX711 not ready for read");
        return ESP_ERR_TIMEOUT;
    }
    
    bool success = false;
    *raw_value = hx711_read_raw_internal(&success);
    
    if (!success) {
        ESP_LOGW(TAG, "HX711 read failed - sensor timeout");
        return ESP_ERR_TIMEOUT;
    }
    
    last_read_time = xTaskGetTickCount() * portTICK_PERIOD_MS;
    
    return ESP_OK;
}

esp_err_t hx711_read_kg(float *value_kg)
{
    if (!s_initialized || value_kg == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    
    int32_t raw;
    ESP_ERROR_CHECK(hx711_read_raw(&raw));
    
    // Apply offset and scale
    *value_kg = (float)(raw - s_offset) / s_scale;
    
    return ESP_OK;
}

esp_err_t hx711_read_data(pressure_data_t *pressure_data)
{
    if (!s_initialized || pressure_data == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    
    // Read raw value
    esp_err_t ret = hx711_read_raw(&pressure_data->raw_value);
    if (ret != ESP_OK) {
        return ret;
    }
    
    // Convert to kg
    pressure_data->value_kg = (float)(pressure_data->raw_value - s_offset) / s_scale;
    
    // Validate reading (reject unrealistic values)
    // Typical load cell range: -200 to +200 kg for garage door application
    if (fabsf(pressure_data->value_kg) > 200.0f) {
        ESP_LOGW(TAG, "Invalid reading rejected: %.2f kg (raw=%ld, offset=%ld)",
                 pressure_data->value_kg, pressure_data->raw_value, s_offset);
        return ESP_ERR_INVALID_RESPONSE;
    }
    
    // Impact detection
    if (s_impact_detection_enabled) {
        uint32_t current_time_ms = xTaskGetTickCount() * portTICK_PERIOD_MS;
        
        // Check if force exceeds threshold
        if (pressure_data->value_kg > s_impact_threshold_kg) {
            // Check debounce
            if (!s_impact_detected || 
                (current_time_ms - s_last_impact_time_ms) > s_impact_debounce_ms) {
                
                s_impact_detected = true;
                s_last_impact_time_ms = current_time_ms;
                pressure_data->impact_detected = true;
                pressure_data->impact_timestamp = current_time_ms;
                
                ESP_LOGI(TAG, "Impact detected! Force: %.2f kg", pressure_data->value_kg);
            } else {
                pressure_data->impact_detected = s_impact_detected;
                pressure_data->impact_timestamp = s_last_impact_time_ms;
            }
        } else {
            // Reset impact flag when force drops below threshold
            if (s_impact_detected && 
                (current_time_ms - s_last_impact_time_ms) > s_impact_debounce_ms) {
                s_impact_detected = false;
            }
            pressure_data->impact_detected = false;
            pressure_data->impact_timestamp = 0;
        }
    } else {
        pressure_data->impact_detected = false;
        pressure_data->impact_timestamp = 0;
    }
    
    return ESP_OK;
}

esp_err_t hx711_tare(uint8_t num_samples)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "Taring with %d samples...", num_samples);
    
    int64_t sum = 0;
    
    for (uint8_t i = 0; i < num_samples; i++) {
        int32_t value;
        ESP_ERROR_CHECK(hx711_read_raw(&value));
        sum += value;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    
    s_offset = (int32_t)(sum / num_samples);
    
    ESP_LOGI(TAG, "Tare complete. Offset: %ld", s_offset);
    
    return ESP_OK;
}

esp_err_t hx711_calibrate(float known_weight_kg, uint8_t num_samples)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "Calibrating with known weight: %.3f kg (%d samples)", 
             known_weight_kg, num_samples);
    
    int64_t sum = 0;
    
    for (uint8_t i = 0; i < num_samples; i++) {
        int32_t value;
        ESP_ERROR_CHECK(hx711_read_raw(&value));
        sum += value;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    
    int32_t average = (int32_t)(sum / num_samples);
    
    // Calculate scale factor
    s_scale = (float)(average - s_offset) / known_weight_kg;
    
    ESP_LOGI(TAG, "Calibration complete. Scale factor: %.6f", s_scale);
    
    return ESP_OK;
}

esp_err_t hx711_set_scale(float scale)
{
    if (scale == 0.0f) {
        ESP_LOGE(TAG, "Scale cannot be zero");
        return ESP_ERR_INVALID_ARG;
    }
    
    s_scale = scale;
    ESP_LOGI(TAG, "Scale factor set to: %.6f", s_scale);
    
    return ESP_OK;
}

esp_err_t hx711_get_scale(float *scale)
{
    if (scale == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    *scale = s_scale;
    return ESP_OK;
}
esp_err_t hx711_get_offset(int32_t *offset)
{
    if (!s_initialized || offset == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    
    *offset = s_offset;
    return ESP_OK;
}
bool hx711_is_ready(void)
{
    if (!s_initialized) {
        return false;
    }
    
    return (gpio_get_level(s_dout_pin) == 0);
}

esp_err_t hx711_power_down(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    // Keep SCK high for >60us to power down
    gpio_set_level(s_sck_pin, 1);
    vTaskDelay(pdMS_TO_TICKS(1));
    
    ESP_LOGI(TAG, "HX711 powered down");
    
    return ESP_OK;
}

esp_err_t hx711_power_up(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    // Set SCK low to power up
    gpio_set_level(s_sck_pin, 0);
    vTaskDelay(pdMS_TO_TICKS(1));
    
    ESP_LOGI(TAG, "HX711 powered up");
    
    return ESP_OK;
}
