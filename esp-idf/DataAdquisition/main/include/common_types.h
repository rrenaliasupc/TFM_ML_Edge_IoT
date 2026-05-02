/**
 * @file common_types.h
 * @brief Common type definitions for garage door data acquisition system
 * 
 * Defines shared data structures used across multiple modules for
 * sensor data representation, configuration, and inter-task communication.
 */

#ifndef COMMON_TYPES_H
#define COMMON_TYPES_H

#include <stdint.h>
#include <stdbool.h>
#include "imu_qmi8658.h"     // For imu_data_t
#include "hx711_pressure.h"  // For pressure_data_t

// ========================================
// Sensor Data Types
// ========================================

// imu_data_t is defined in imu_qmi8658.h
// pressure_data_t is defined in hx711_pressure.h

/**
 * @brief Limit switch states
 * Training-only sensors for automatic labeling
 */
typedef struct {
    bool switch_d;      ///< Near-floor limit switch
    bool switch_e;      ///< Floor-contact limit switch
} limit_switches_t;

/**
 * @brief Sensor type enumeration
 */
typedef enum {
    SENSOR_TYPE_IMU = 0,
    SENSOR_TYPE_PRESSURE,
    SENSOR_TYPE_LIMIT_SWITCHES,
    SENSOR_TYPE_INFERENCE,   ///< On-device model inference result (storage cache update)
} sensor_type_t;

/**
 * @brief Inference result payload stored in sensor_sample_t
 * Kept separate from inference_result_t (inference_engine.h) to avoid circular includes.
 */
typedef struct {
    float score;    ///< Sigmoid output [0.0, 1.0]
    bool  impact;   ///< True if classified as IMPACT (score >= threshold)
} sensor_inference_t;

/**
 * @brief Unified sensor sample structure
 * Used for inter-task communication via queues
 */
typedef struct {
    int64_t timestamp_us;       ///< Precise timestamp in microseconds
    sensor_type_t type;         ///< Type of sensor data
    bool valid;                 ///< Data validity flag
    
    union {
        imu_data_t         imu;
        pressure_data_t    pressure;
        limit_switches_t   switches;
        sensor_inference_t inference;
    } data;
} sensor_sample_t;

// ========================================
// Configuration Types
// ========================================

/**
 * @brief Data output format options
 */
typedef enum {
    FORMAT_CSV = 0,
    FORMAT_JSON,
} data_format_t;

/**
 * @brief Data acquisition configuration
 */
typedef struct {
    // Sampling rates
    uint16_t imu_freq_hz;           ///< IMU sampling frequency (Hz)
    uint16_t pressure_freq_hz;      ///< Pressure sampling frequency (Hz)
    
    // Capture parameters
    uint32_t capture_duration_ms;   ///< Target capture duration (ms)
    bool auto_stop_enabled;         ///< Enable automatic stop detection
    uint32_t auto_stop_threshold_ms;///< Inactivity threshold for auto-stop (ms)
    
    // Output configuration
    data_format_t format;           ///< Output data format
    bool save_to_sd;                ///< Enable SD card storage
    bool stream_serial;             ///< Enable serial streaming
    bool upload_wifi;               ///< Enable WiFi upload to Edge Impulse
    
    // Labeling (training only)
    bool use_limit_switches;        ///< Read limit switches for auto-labeling
    char current_label[32];         ///< Current maneuver label
    
} acquisition_config_t;

// ========================================
// State Machine Types
// ========================================

/**
 * @brief System operational states
 */
typedef enum {
    STATE_IDLE = 0,
    STATE_READY,
    STATE_CAPTURING,
    STATE_PROCESSING,
    STATE_UPLOADING,
    STATE_ERROR,
} system_state_t;

/**
 * @brief Door maneuver states (for classification)
 */
typedef enum {
    MANEUVER_UNKNOWN = 0,
    MANEUVER_IDLE,
    MANEUVER_START_OPENING,
    MANEUVER_OPENING,
    MANEUVER_START_CLOSING,
    MANEUVER_CLOSING,
    MANEUVER_STOPPED_MIDDLE,
    MANEUVER_FULLY_OPEN,
    MANEUVER_FULLY_CLOSED,
    MANEUVER_IMPACT_DETECTED,
} maneuver_state_t;

// ========================================
// Data Session Types
// ========================================

/**
 * @brief Capture session metadata
 */
typedef struct {
    char session_id[16];            ///< Unique session identifier
    char timestamp_str[32];         ///< ISO 8601 timestamp string
    uint32_t num_samples;           ///< Total number of samples
    uint32_t duration_ms;           ///< Actual capture duration
    maneuver_state_t detected_state;///< Detected maneuver type
    char label[32];                 ///< User-provided or auto-detected label
} session_metadata_t;

#endif // COMMON_TYPES_H
