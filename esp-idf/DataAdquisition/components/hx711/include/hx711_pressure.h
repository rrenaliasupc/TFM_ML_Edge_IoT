/**
 * @file hx711_pressure.h
 * @brief HX711 load cell/pressure sensor driver for ESP32-S3
 * 
 * Driver for HX711 24-bit ADC for load cells and pressure sensors
 * Includes impact detection and calibration support
 */

#ifndef HX711_PRESSURE_H
#define HX711_PRESSURE_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

// ========================================
// Data Types
// ========================================

/**
 * @brief Pressure sensor data structure
 * Contains raw and processed pressure/force measurements
 */
typedef struct {
    int32_t raw_value;          ///< Raw ADC value from HX711
    float value_kg;             ///< Converted force in kilograms
    bool impact_detected;       ///< Impact detection flag
    uint32_t impact_timestamp;  ///< Timestamp of detected impact (ms)
} pressure_data_t;

// ========================================
// Configuration
// ========================================

/**
 * @brief HX711 gain/channel options
 */
typedef enum {
    HX711_GAIN_128 = 1,     ///< Channel A, gain 128
    HX711_GAIN_64 = 3,      ///< Channel A, gain 64
    HX711_GAIN_32 = 2,      ///< Channel B, gain 32
} hx711_gain_t;

/**
 * @brief HX711 configuration structure
 */
typedef struct {
    int dout_pin;           ///< Data output GPIO pin
    int sck_pin;            ///< Serial clock GPIO pin
    hx711_gain_t gain;      ///< Gain setting
    
    // Calibration parameters
    int32_t offset;         ///< Zero offset (tare value)
    float scale;            ///< Scale factor (raw to kg conversion)
    
    // Impact detection
    bool enable_impact_detection;   ///< Enable automatic impact detection
    float impact_threshold_kg;      ///< Threshold for impact detection (kg)
    uint32_t impact_debounce_ms;    ///< Debounce time for impact detection (ms)
} hx711_config_t;

// ========================================
// Function Prototypes
// ========================================

/**
 * @brief Initialize HX711 sensor
 * 
 * @param config Pointer to configuration structure
 * @return esp_err_t ESP_OK on success, error code otherwise
 */
esp_err_t hx711_init(const hx711_config_t *config);

/**
 * @brief Deinitialize HX711 sensor
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t hx711_deinit(void);

/**
 * @brief Read raw 24-bit value from HX711
 * 
 * @param raw_value Pointer to store raw value
 * @return esp_err_t ESP_OK on success, ESP_ERR_TIMEOUT if sensor not ready
 */
esp_err_t hx711_read_raw(int32_t *raw_value);

/**
 * @brief Read pressure/force in kilograms
 * 
 * @param value_kg Pointer to store calibrated value in kg
 * @return esp_err_t ESP_OK on success
 */
esp_err_t hx711_read_kg(float *value_kg);

/**
 * @brief Read complete pressure data structure
 * 
 * @param pressure_data Pointer to pressure data structure
 * @return esp_err_t ESP_OK on success
 */
esp_err_t hx711_read_data(pressure_data_t *pressure_data);

/**
 * @brief Tare the sensor (set current reading as zero)
 * 
 * @param num_samples Number of samples to average for tare
 * @return esp_err_t ESP_OK on success
 */
esp_err_t hx711_tare(uint8_t num_samples);

/**
 * @brief Calibrate the sensor with known weight
 * 
 * @param known_weight_kg Known calibration weight in kg
 * @param num_samples Number of samples to average
 * @return esp_err_t ESP_OK on success
 */
esp_err_t hx711_calibrate(float known_weight_kg, uint8_t num_samples);

/**
 * @brief Set scale factor manually
 * 
 * @param scale Scale factor (raw units per kg)
 * @return esp_err_t ESP_OK on success
 */
esp_err_t hx711_set_scale(float scale);

/**
 * @brief Get current scale factor
 * 
 * @param scale Pointer to store scale factor
 * @return esp_err_t ESP_OK on success
 */
esp_err_t hx711_get_scale(float *scale);

/**
 * @brief Get current offset (tare value)
 * 
 * @param offset Pointer to store offset value
 * @return esp_err_t ESP_OK on success
 */
esp_err_t hx711_get_offset(int32_t *offset);

/**
 * @brief Check if sensor is ready for reading
 * 
 * @return true if ready, false otherwise
 */
bool hx711_is_ready(void);

/**
 * @brief Power down the sensor
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t hx711_power_down(void);

/**
 * @brief Power up the sensor
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t hx711_power_up(void);

#endif // HX711_PRESSURE_H
