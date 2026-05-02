/**
 * @file sensor_tasks.c
 * @brief FreeRTOS tasks for synchronized multi-sensor data acquisition
 * 
 * Implements concurrent sensor reading tasks:
 * - IMU task: 100 Hz sampling (QMI8658C accelerometer + gyroscope)
 * - Pressure task: 10 Hz sampling (HX711 load cell)
 * 
 * Data is synchronized via queues and timestamps for downstream processing.
 */

#include "sensor_tasks.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "imu_qmi8658.h"
#include "hx711_pressure.h"

static const char *TAG = "SENSOR_TASKS";

// ========================================
// Private Variables
// ========================================

static QueueHandle_t s_imu_queue = NULL;
static QueueHandle_t s_pressure_queue = NULL;
static TaskHandle_t s_imu_task_handle = NULL;
static TaskHandle_t s_pressure_task_handle = NULL;

static volatile bool s_tasks_running = false;

// ========================================
// Private Task Functions
// ========================================

/**
 * @brief IMU sampling task (100 Hz)
 * 
 * Reads accelerometer and gyroscope data at 100 Hz and pushes to queue
 */
static void imu_task(void *pvParameters)
{
    sensor_task_config_t *config = (sensor_task_config_t *)pvParameters;
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xPeriod = pdMS_TO_TICKS(1000 / config->imu_sample_rate_hz);
    
    ESP_LOGI(TAG, "IMU task started (%.1f Hz)", config->imu_sample_rate_hz);
    
    while (s_tasks_running) {
        sensor_sample_t sample;
        sample.timestamp_us = esp_timer_get_time();
        sample.type = SENSOR_TYPE_IMU;
        sample.valid = false;
        
        // Read IMU data
        esp_err_t ret = qmi8658_read_data(&sample.data.imu);
        
        if (ret == ESP_OK) {
            sample.valid = true;
            // Send to queue (non-blocking)
            if (xQueueSend(s_imu_queue, &sample, 0) != pdTRUE) {
                ESP_LOGW(TAG, "IMU queue full, sample dropped");
            }
        } else {
            ESP_LOGW(TAG, "IMU read failed: %s", esp_err_to_name(ret));
        }
        
        // Wait for next period
        vTaskDelayUntil(&xLastWakeTime, xPeriod);
    }
    
    ESP_LOGI(TAG, "IMU task stopped");
    vTaskDelete(NULL);
}

/**
 * @brief Pressure sampling task (10 Hz)
 * 
 * Reads HX711 load cell data at 10 Hz and pushes to queue
 */
static void pressure_task(void *pvParameters)
{
    sensor_task_config_t *config = (sensor_task_config_t *)pvParameters;
    TickType_t xLastWakeTime = xTaskGetTickCount();
    const TickType_t xPeriod = pdMS_TO_TICKS(1000 / config->pressure_sample_rate_hz);
    
    ESP_LOGI(TAG, "Pressure task started (%.1f Hz)", config->pressure_sample_rate_hz);
    
    while (s_tasks_running) {
        sensor_sample_t sample;
        sample.timestamp_us = esp_timer_get_time();
        sample.type = SENSOR_TYPE_PRESSURE;
        sample.valid = false;
        
        // Read pressure data
        esp_err_t ret = hx711_read_data(&sample.data.pressure);
        
        if (ret == ESP_OK) {
            sample.valid = true;
            // Send to queue (non-blocking)
            if (xQueueSend(s_pressure_queue, &sample, 0) != pdTRUE) {
                ESP_LOGW(TAG, "Pressure queue full, sample dropped");
            }
        } else {
            ESP_LOGW(TAG, "Pressure read failed: %s", esp_err_to_name(ret));
        }
        
        // Wait for next period
        vTaskDelayUntil(&xLastWakeTime, xPeriod);
    }
    
    ESP_LOGI(TAG, "Pressure task stopped");
    vTaskDelete(NULL);
}

// ========================================
// Public API Implementation
// ========================================

esp_err_t sensor_tasks_init(const sensor_task_config_t *config)
{
    if (config == NULL) {
        ESP_LOGE(TAG, "Config is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    if (s_tasks_running) {
        ESP_LOGW(TAG, "Tasks already running");
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "Initializing sensor tasks...");
    
    // Create queues
    s_imu_queue = xQueueCreate(config->imu_queue_size, sizeof(sensor_sample_t));
    if (s_imu_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create IMU queue");
        return ESP_ERR_NO_MEM;
    }
    
    s_pressure_queue = xQueueCreate(config->pressure_queue_size, sizeof(sensor_sample_t));
    if (s_pressure_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create pressure queue");
        vQueueDelete(s_imu_queue);
        return ESP_ERR_NO_MEM;
    }
    
    ESP_LOGI(TAG, "Queues created (IMU: %d, Pressure: %d)", 
             config->imu_queue_size, config->pressure_queue_size);
    
    return ESP_OK;
}

esp_err_t sensor_tasks_start(const sensor_task_config_t *config)
{
    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (s_tasks_running) {
        ESP_LOGW(TAG, "Tasks already running");
        return ESP_ERR_INVALID_STATE;
    }
    
    if (s_imu_queue == NULL || s_pressure_queue == NULL) {
        ESP_LOGE(TAG, "Queues not initialized. Call sensor_tasks_init() first");
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "Starting sensor tasks...");
    
    s_tasks_running = true;
    
    // Create IMU task (higher priority for 100 Hz)
    BaseType_t ret = xTaskCreatePinnedToCore(
        imu_task,
        "imu_task",
        4096,
        (void *)config,
        config->imu_task_priority,
        &s_imu_task_handle,
        config->imu_task_core
    );
    
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create IMU task");
        s_tasks_running = false;
        return ESP_ERR_NO_MEM;
    }
    
    // Create pressure task
    ret = xTaskCreatePinnedToCore(
        pressure_task,
        "pressure_task",
        4096,
        (void *)config,
        config->pressure_task_priority,
        &s_pressure_task_handle,
        config->pressure_task_core
    );
    
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create pressure task");
        s_tasks_running = false;
        vTaskDelete(s_imu_task_handle);
        return ESP_ERR_NO_MEM;
    }
    
    ESP_LOGI(TAG, "✅ Sensor tasks started successfully");
    
    return ESP_OK;
}

esp_err_t sensor_tasks_stop(void)
{
    if (!s_tasks_running) {
        ESP_LOGW(TAG, "Tasks not running");
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "Stopping sensor tasks...");
    
    s_tasks_running = false;
    
    // Wait for tasks to terminate (they will delete themselves)
    vTaskDelay(pdMS_TO_TICKS(100));
    
    ESP_LOGI(TAG, "✅ Sensor tasks stopped");
    
    return ESP_OK;
}

esp_err_t sensor_tasks_deinit(void)
{
    if (s_tasks_running) {
        sensor_tasks_stop();
    }
    
    ESP_LOGI(TAG, "Deinitializing sensor tasks...");
    
    // Delete queues
    if (s_imu_queue != NULL) {
        vQueueDelete(s_imu_queue);
        s_imu_queue = NULL;
    }
    
    if (s_pressure_queue != NULL) {
        vQueueDelete(s_pressure_queue);
        s_pressure_queue = NULL;
    }
    
    ESP_LOGI(TAG, "✅ Sensor tasks deinitialized");
    
    return ESP_OK;
}

esp_err_t sensor_tasks_get_imu_sample(sensor_sample_t *sample, TickType_t timeout_ms)
{
    if (sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (s_imu_queue == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    
    if (xQueueReceive(s_imu_queue, sample, pdMS_TO_TICKS(timeout_ms)) == pdTRUE) {
        return ESP_OK;
    }
    
    return ESP_ERR_TIMEOUT;
}

esp_err_t sensor_tasks_get_pressure_sample(sensor_sample_t *sample, TickType_t timeout_ms)
{
    if (sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (s_pressure_queue == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    
    if (xQueueReceive(s_pressure_queue, sample, pdMS_TO_TICKS(timeout_ms)) == pdTRUE) {
        return ESP_OK;
    }
    
    return ESP_ERR_TIMEOUT;
}

uint32_t sensor_tasks_get_imu_queue_count(void)
{
    if (s_imu_queue == NULL) {
        return 0;
    }
    
    return (uint32_t)uxQueueMessagesWaiting(s_imu_queue);
}

uint32_t sensor_tasks_get_pressure_queue_count(void)
{
    if (s_pressure_queue == NULL) {
        return 0;
    }
    
    return (uint32_t)uxQueueMessagesWaiting(s_pressure_queue);
}
