/**
 * @file maneuver_detector.h
 * @brief Maneuver detection module - Auto-stop capture on inactivity
 * 
 * Detects when garage door movement stops based on IMU and pressure
 * sensor activity thresholds
 */

#ifndef MANEUVER_DETECTOR_H
#define MANEUVER_DETECTOR_H

#include "esp_err.h"
#include "common_types.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// ========================================
// Type Definitions
// ========================================

/**
 * @brief Maneuver detector state
 */
typedef enum {
    DETECTOR_STATE_IDLE,        ///< No movement detected
    DETECTOR_STATE_ACTIVE,      ///< Movement in progress
    DETECTOR_STATE_COMPLETED,   ///< Movement stopped (capture should end)
} detector_state_t;

/**
 * @brief Maneuver detector configuration
 */
typedef struct {
    // Activity detection thresholds
    float accel_threshold_mps2;     ///< Acceleration threshold (m/s^2)
    float gyro_threshold_dps;       ///< Gyroscope threshold (deg/s)
    float pressure_threshold_kg;    ///< Pressure change threshold (kg)
    
    // Timing parameters
    uint32_t start_delay_ms;        ///< Wait time before starting detection (ms)
    uint32_t inactive_timeout_ms;   ///< Inactivity time to trigger completion (ms)
    uint32_t min_maneuver_time_ms;  ///< Minimum maneuver duration (ms)
    
    // Filtering
    uint32_t sample_window_size;    ///< Number of samples for moving average
} maneuver_config_t;

/**
 * @brief Maneuver statistics
 */
typedef struct {
    detector_state_t state;         ///< Current state
    uint32_t maneuver_duration_ms;  ///< Duration of current/last maneuver
    uint32_t inactive_duration_ms;  ///< Time since last activity
    float peak_acceleration;        ///< Peak acceleration detected
    float peak_gyro;                ///< Peak gyroscope reading
    float peak_pressure;            ///< Peak pressure detected
    uint32_t activity_count;        ///< Number of active samples
    int64_t maneuver_start_time;    ///< Timestamp when maneuver started
} maneuver_stats_t;

// ========================================
// Default Configuration
// ========================================

/**
 * @brief Default maneuver detector configuration
 * 
 * Tuned for garage door opening/closing detection:
 * - Accel threshold: 0.5 m/s^2 (about 0.05g)
 * - Gyro threshold: 5 deg/s
 * - Pressure threshold: 10 kg (high due to HX711 sensor noise ~5 kg)
 * - Inactive timeout: 2 seconds
 * - Min maneuver time: 1 second
 */
#define MANEUVER_DETECTOR_DEFAULT_CONFIG() { \
    .accel_threshold_mps2 = 0.5f, \
    .gyro_threshold_dps = 5.0f, \
    .pressure_threshold_kg = 10.0f, \
    .start_delay_ms = 500, \
    .inactive_timeout_ms = 2000, \
    .min_maneuver_time_ms = 1000, \
    .sample_window_size = 5, \
}

// ========================================
// Public Functions
// ========================================

/**
 * @brief Initialize maneuver detector
 * 
 * @param config Detector configuration
 * @return ESP_OK on success
 */
esp_err_t maneuver_detector_init(const maneuver_config_t *config);

/**
 * @brief Deinitialize maneuver detector
 * 
 * @return ESP_OK on success
 */
esp_err_t maneuver_detector_deinit(void);

/**
 * @brief Start maneuver detection
 * 
 * Resets state and begins monitoring for activity
 * 
 * @return ESP_OK on success
 */
esp_err_t maneuver_detector_start(void);

/**
 * @brief Stop maneuver detection
 * 
 * @return ESP_OK on success
 */
esp_err_t maneuver_detector_stop(void);

/**
 * @brief Feed IMU sample to detector
 * 
 * Call this for each IMU sample to update activity state
 * 
 * @param sample IMU sensor sample
 * @return ESP_OK on success
 */
esp_err_t maneuver_detector_feed_imu(const sensor_sample_t *sample);

/**
 * @brief Feed pressure sample to detector
 * 
 * Call this for each pressure sample to update activity state
 * 
 * @param sample Pressure sensor sample
 * @return ESP_OK on success
 */
esp_err_t maneuver_detector_feed_pressure(const sensor_sample_t *sample);

/**
 * @brief Get current maneuver state
 * 
 * @return Current state
 */
detector_state_t maneuver_detector_get_state(void);

/**
 * @brief Check if maneuver is completed
 * 
 * Convenience function to check if capture should stop
 * 
 * @return true if maneuver completed, false otherwise
 */
bool maneuver_detector_is_completed(void);

/**
 * @brief Get detector statistics
 * 
 * @param stats Pointer to statistics structure to fill
 * @return ESP_OK on success
 */
esp_err_t maneuver_detector_get_stats(maneuver_stats_t *stats);

/**
 * @brief Reset detector state
 * 
 * Resets to IDLE state, clears statistics
 * 
 * @return ESP_OK on success
 */
esp_err_t maneuver_detector_reset(void);

#ifdef __cplusplus
}
#endif

#endif // MANEUVER_DETECTOR_H
