/**
 * @file sensor_tasks.h
 * @brief FreeRTOS tasks for synchronized multi-sensor data acquisition
 * 
 * Provides concurrent sensor reading with configurable sample rates:
 * - IMU: 100 Hz (accelerometer + gyroscope)
 * - Pressure: 5 Hz (load cell) - HX711 needs 200ms between readings
 * 
 * Data flows through FreeRTOS queues for downstream processing.
 */

#ifndef SENSOR_TASKS_H
#define SENSOR_TASKS_H

#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "common_types.h"

// ========================================
// Configuration
// ========================================

/**
 * @brief Sensor task configuration
 */
typedef struct {
    // IMU task configuration
    float imu_sample_rate_hz;           ///< IMU sampling rate (default: 100 Hz)
    uint32_t imu_queue_size;            ///< IMU queue depth (default: 200)
    uint32_t imu_task_priority;         ///< IMU task priority (default: 5)
    int imu_task_core;                  ///< CPU core for IMU task (0 or 1)
    
    // Pressure task configuration
    float pressure_sample_rate_hz;      ///< Pressure sampling rate (default: 10 Hz)
    uint32_t pressure_queue_size;       ///< Pressure queue depth (default: 20)
    uint32_t pressure_task_priority;    ///< Pressure task priority (default: 4)
    int pressure_task_core;             ///< CPU core for pressure task (0 or 1)
} sensor_task_config_t;

/**
 * @brief Default configuration
 */
#define SENSOR_TASK_DEFAULT_CONFIG() {      \
    .imu_sample_rate_hz = 100.0f,           \
    .imu_queue_size = 200,                  \
    .imu_task_priority = 5,                 \
    .imu_task_core = 1,                     \
    .pressure_sample_rate_hz = 5.0f,        \
    .pressure_queue_size = 20,              \
    .pressure_task_priority = 4,            \
    .pressure_task_core = 1,                \
}

// ========================================
// Function Prototypes
// ========================================

/**
 * @brief Initialize sensor tasks (create queues)
 * 
 * @param config Pointer to configuration structure
 * @return esp_err_t ESP_OK on success
 */
esp_err_t sensor_tasks_init(const sensor_task_config_t *config);

/**
 * @brief Start sensor acquisition tasks
 * 
 * @param config Pointer to configuration structure
 * @return esp_err_t ESP_OK on success
 */
esp_err_t sensor_tasks_start(const sensor_task_config_t *config);

/**
 * @brief Stop sensor acquisition tasks
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t sensor_tasks_stop(void);

/**
 * @brief Deinitialize sensor tasks (delete queues)
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t sensor_tasks_deinit(void);

/**
 * @brief Get IMU sample from queue
 * 
 * @param sample Pointer to store sample data
 * @param timeout_ms Timeout in milliseconds (0 = no wait, portMAX_DELAY = wait forever)
 * @return esp_err_t ESP_OK on success, ESP_ERR_TIMEOUT if no data available
 */
esp_err_t sensor_tasks_get_imu_sample(sensor_sample_t *sample, TickType_t timeout_ms);

/**
 * @brief Get pressure sample from queue
 * 
 * @param sample Pointer to store sample data
 * @param timeout_ms Timeout in milliseconds
 * @return esp_err_t ESP_OK on success, ESP_ERR_TIMEOUT if no data available
 */
esp_err_t sensor_tasks_get_pressure_sample(sensor_sample_t *sample, TickType_t timeout_ms);

/**
 * @brief Get number of samples waiting in IMU queue
 * 
 * @return uint32_t Number of samples in queue
 */
uint32_t sensor_tasks_get_imu_queue_count(void);

/**
 * @brief Get number of samples waiting in pressure queue
 * 
 * @return uint32_t Number of samples in queue
 */
uint32_t sensor_tasks_get_pressure_queue_count(void);

#endif // SENSOR_TASKS_H
