/**
 * @file main_production.c
 * @brief Production Mode Implementation
 * 
 * Full data acquisition system with:
 * - FreeRTOS sensor tasks
 * - SD card storage
 * - Maneuver detection
 * - Real-time statistics
 * - LVGL display UI
 */

#include <stdio.h>
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_system.h"

#include "imu_qmi8658.h"
#include "hx711_pressure.h"
#include "time_sync.h"
#include "sensor_tasks.h"
#include "data_storage.h"
#include "maneuver_detector.h"
#include "main_common.h"
#include "display_lvgl.h"
#include "display_ui.h"
#include "inference_engine.h"
#include "spi_coordinator.h"
#include "safety_output.h"

static const char *TAG = "MAIN_P";

// ========================================
// Statistics Tracking
// ========================================

#define STATS_WINDOW_SIZE 500  // 5 seconds at 100Hz for IMU
#define PRESSURE_STATS_WINDOW_SIZE 25  // 5 seconds at 5Hz for pressure

typedef struct {
    float values[STATS_WINDOW_SIZE];
    uint32_t count;
    uint32_t index;
} stats_buffer_t;

typedef struct {
    float values[PRESSURE_STATS_WINDOW_SIZE];
    uint32_t count;
    uint32_t index;
} pressure_stats_buffer_t;

typedef struct {
    float min;
    float max;
    float mean;
    float median;
    float stddev;
} stats_result_t;

static stats_buffer_t accel_x_buf = {0};
static stats_buffer_t accel_y_buf = {0};
static stats_buffer_t accel_z_buf = {0};
static stats_buffer_t gyro_x_buf = {0};
static stats_buffer_t gyro_y_buf = {0};
static stats_buffer_t gyro_z_buf = {0};
static pressure_stats_buffer_t pressure_buf = {0};  // Smaller buffer for 5Hz sampling

// UI state
static ui_data_t ui_data = {0};
static bool ui_initialized = false;

// System control flags
static bool recording_active = false;
static bool sensors_initialized = false;
static sensor_task_config_t task_config = {0};
static runtime_mode_t runtime_mode = RUNTIME_MODE_DATA_ACQUISITION;
static bool inference_storage_enabled = true;  // Always save raw samples + inference results to SD
static bool storage_session_active = false;

// Async action flags (set by UI callbacks, processed outside LVGL context)
static volatile bool pending_start_recording = false;
static volatile bool pending_stop_recording = false;
static volatile bool pending_toggle_mode = false;

// Sample counters (accessible from callbacks)
static uint32_t imu_count = 0;
static uint32_t pressure_count = 0;

// LVGL task handle
#define LVGL_TASK_STACK_SIZE (1024 * 20)
#define LVGL_TASK_MAX_DELAY_MS 500
#define LVGL_TASK_MIN_DELAY_MS 20  // 50 FPS max - More than enough for simple UI

static void stats_add_sample(stats_buffer_t *buf, float value)
{
    buf->values[buf->index] = value;
    buf->index = (buf->index + 1) % STATS_WINDOW_SIZE;
    if (buf->count < STATS_WINDOW_SIZE) {
        buf->count++;
    }
}

static void pressure_stats_add_sample(pressure_stats_buffer_t *buf, float value)
{
    buf->values[buf->index] = value;
    buf->index = (buf->index + 1) % PRESSURE_STATS_WINDOW_SIZE;
    if (buf->count < PRESSURE_STATS_WINDOW_SIZE) {
        buf->count++;
    }
}

static int compare_floats(const void *a, const void *b)
{
    float diff = (*(float*)a - *(float*)b);
    return (diff > 0) - (diff < 0);
}

static void stats_calculate(const stats_buffer_t *buf, stats_result_t *result)
{
    if (buf->count == 0) {
        result->min = result->max = result->mean = result->median = result->stddev = 0.0f;
        return;
    }
    
    // Calculate min, max, mean
    result->min = buf->values[0];
    result->max = buf->values[0];
    float sum = 0.0f;
    
    for (uint32_t i = 0; i < buf->count; i++) {
        float val = buf->values[i];
        if (val < result->min) result->min = val;
        if (val > result->max) result->max = val;
        sum += val;
    }
    
    result->mean = sum / buf->count;
    
    // Calculate standard deviation
    float variance_sum = 0.0f;
    for (uint32_t i = 0; i < buf->count; i++) {
        float diff = buf->values[i] - result->mean;
        variance_sum += diff * diff;
    }
    result->stddev = sqrtf(variance_sum / buf->count);
    
    // Calculate median (requires sorting a copy)
    float sorted[STATS_WINDOW_SIZE];
    memcpy(sorted, buf->values, buf->count * sizeof(float));
    qsort(sorted, buf->count, sizeof(float), compare_floats);
    
    if (buf->count % 2 == 0) {
        result->median = (sorted[buf->count/2 - 1] + sorted[buf->count/2]) / 2.0f;
    } else {
        result->median = sorted[buf->count/2];
    }
}

static void pressure_stats_calculate(const pressure_stats_buffer_t *buf, stats_result_t *result)
{
    if (buf->count == 0) {
        result->min = result->max = result->mean = result->median = result->stddev = 0.0f;
        return;
    }
    
    // Calculate min, max, mean
    result->min = buf->values[0];
    result->max = buf->values[0];
    float sum = 0.0f;
    
    for (uint32_t i = 0; i < buf->count; i++) {
        float val = buf->values[i];
        if (val < result->min) result->min = val;
        if (val > result->max) result->max = val;
        sum += val;
    }
    
    result->mean = sum / buf->count;
    
    // Calculate standard deviation
    float variance_sum = 0.0f;
    for (uint32_t i = 0; i < buf->count; i++) {
        float diff = buf->values[i] - result->mean;
        variance_sum += diff * diff;
    }
    result->stddev = sqrtf(variance_sum / buf->count);
    
    // Calculate median (requires sorting a copy)
    float sorted[PRESSURE_STATS_WINDOW_SIZE];
    memcpy(sorted, buf->values, buf->count * sizeof(float));
    qsort(sorted, buf->count, sizeof(float), compare_floats);
    
    if (buf->count % 2 == 0) {
        result->median = (sorted[buf->count/2 - 1] + sorted[buf->count/2]) / 2.0f;
    } else {
        result->median = sorted[buf->count/2];
    }
}

static const char *runtime_mode_to_string(runtime_mode_t mode)
{
    switch (mode) {
        case RUNTIME_MODE_MODEL_INFERENCE:
            return "MODEL_INFERENCE";
        case RUNTIME_MODE_DATA_ACQUISITION:
        default:
            return "DATA_ACQUISITION";
    }
}

static bool should_store_raw_samples(void)
{
    if (runtime_mode == RUNTIME_MODE_DATA_ACQUISITION) {
        return true;
    }

    return inference_storage_enabled;
}

// ========================================
// Statistics Printing
// ========================================

/**
 * @brief Print comprehensive sensor statistics
 * 
 * @param imu_count Total IMU samples collected
 * @param pressure_count Total pressure samples collected
 * @param imu_queue Current IMU queue count
 * @param pressure_queue Current pressure queue count
 */
static void print_sensor_statistics(uint32_t imu_count, uint32_t pressure_count,
                                    uint32_t imu_queue, uint32_t pressure_queue)
{
    ESP_LOGI(TAG, "📈 Status: IMU samples=%lu (queue=%lu), Pressure samples=%lu (queue=%lu)",
             imu_count, imu_queue, pressure_count, pressure_queue);
    
    // Calculate and print sensor statistics
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "📊 ========== SENSOR STATISTICS (last 5s) ==========");
    
    stats_result_t stats;
    
    // Calculate mean values for all sensors
    stats_calculate(&accel_x_buf, &stats);
    float accelxmean = stats.mean;
    
    stats_calculate(&accel_y_buf, &stats);
    float accelymean = stats.mean;
    
    stats_calculate(&accel_z_buf, &stats);
    float accelzmean = stats.mean;
    
    stats_calculate(&gyro_x_buf, &stats);
    float gyroxmean = stats.mean;
    
    stats_calculate(&gyro_y_buf, &stats);
    float gyroymean = stats.mean;
    
    stats_calculate(&gyro_z_buf, &stats);
    float gyrozmean = stats.mean;
    
    pressure_stats_calculate(&pressure_buf, &stats);
    float presuremean = stats.mean;
    
    // Print consolidated mean values
    ESP_LOGI(TAG, " Mean values: Accel(X,Y,Z)=(%.2f, %.2f, %.2f) m/s², Gyro(X,Y,Z)=(%.2f, %.2f, %.2f) °/s, Pressure=%.3f kg",
             accelxmean, accelymean, accelzmean,
             gyroxmean, gyroymean, gyrozmean,
             presuremean);

    // Calculate total acceleration magnitude
    stats_result_t ax, ay, az;
    stats_calculate(&accel_x_buf, &ax);
    stats_calculate(&accel_y_buf, &ay);
    stats_calculate(&accel_z_buf, &az);
    float accel_mag = sqrtf(ax.mean*ax.mean + ay.mean*ay.mean + az.mean*az.mean);
    float accel_deviation = fabsf(accel_mag - 9.8f);
    ESP_LOGI(TAG, "📏 Accel magnitude: %.3f m/s² (deviation from gravity: %.3f m/s²)",
             accel_mag, accel_deviation);
    
    ESP_LOGI(TAG, "");
    
    // Print maneuver detector state
    maneuver_stats_t m_stats;
    maneuver_detector_get_stats(&m_stats);
    const char* state_str = (m_stats.state == DETECTOR_STATE_IDLE) ? "IDLE" :
                           (m_stats.state == DETECTOR_STATE_ACTIVE) ? "ACTIVE" : "COMPLETED";
    ESP_LOGI(TAG, "🎯 Detector: %s (duration=%lu ms, inactive=%lu ms, activity=%lu samples)",
             state_str, m_stats.maneuver_duration_ms, m_stats.inactive_duration_ms,
             m_stats.activity_count);
    ESP_LOGI(TAG, "🔧 Thresholds: Accel deviation > 0.50 m/s², Gyro > 5.00 °/s, Pressure > 0.50 kg");
    
    // Print storage stats if available
    if (storage_is_ready()) {
        storage_stats_t st;
        storage_get_stats(&st);
        ESP_LOGI(TAG, "💾 Storage: IMU=%lu, Pressure=%lu, Errors=%lu, Files=%lu",
                 st.imu_samples_written, st.pressure_samples_written,
                 st.write_errors, st.files_created);
    }
    
    ESP_LOGI(TAG, "");
}

// ========================================
// Async Action Handler Task
// ========================================

/**
 * @brief Task to process async UI actions outside LVGL/SPI mutex context
 * 
 * This task processes button press flags to avoid deadlock:
 * - LVGL has SPI mutex when button callback executes
 * - storage_start_session() needs SPI mutex
 * - Cannot acquire same mutex twice → deadlock for 1.5 seconds
 * 
 * Solution: Callbacks set flags, this task processes them when LVGL releases mutex
 */
static void async_action_handler_task(void *param)
{
    while (1) {
        if (pending_toggle_mode && !recording_active) {
            pending_toggle_mode = false;
            runtime_mode = (runtime_mode == RUNTIME_MODE_DATA_ACQUISITION)
                               ? RUNTIME_MODE_MODEL_INFERENCE
                               : RUNTIME_MODE_DATA_ACQUISITION;

            if (runtime_mode == RUNTIME_MODE_MODEL_INFERENCE) {
                inference_engine_reset();
            }

            ui_data.runtime_mode = runtime_mode;
            ui_data.inference_storage_enabled = inference_storage_enabled;

            ESP_LOGI(TAG, "🔀 Runtime mode changed to %s", runtime_mode_to_string(runtime_mode));

            if (display_lvgl_lock(100)) {
                ui_update(&ui_data);
                display_lvgl_unlock();
            }
        }

        // Check for pending start recording request
        if (pending_start_recording) {
            pending_start_recording = false;
            ESP_LOGI(TAG, "🚀 Processing start recording (async)...");
            
            // Reset sample counters
            imu_count = 0;
            pressure_count = 0;
            
            // Reset statistical buffers
            accel_x_buf.count = 0;
            accel_y_buf.count = 0;
            accel_z_buf.count = 0;
            gyro_x_buf.count = 0;
            gyro_y_buf.count = 0;
            gyro_z_buf.count = 0;
            pressure_buf.count = 0;
            
            // Start storage session if available
            if (storage_is_ready() &&
                (runtime_mode == RUNTIME_MODE_DATA_ACQUISITION || inference_storage_enabled)) {
                esp_err_t ret = storage_start_session();
                if (ret == ESP_OK) {
                    ESP_LOGI(TAG, "📁 Storage session started");
                    storage_session_active = true;
                } else {
                    ESP_LOGE(TAG, "❌ Failed to start storage session: %s", esp_err_to_name(ret));
                }
            }

            if (runtime_mode == RUNTIME_MODE_DATA_ACQUISITION) {
                // Start maneuver detector
                maneuver_detector_start();
            }
            
            // Start sensor tasks
            esp_err_t ret = sensor_tasks_start(&task_config);
            if (ret == ESP_OK) {
                recording_active = true;
                
                // Update UI - recording in progress
                if (display_lvgl_lock(100)) {
                    ui_data.state = UI_STATE_RECORDING;
                    ui_update(&ui_data);
                    display_lvgl_unlock();
                }
                
                ESP_LOGI(TAG, "✅ Recording started");
            } else {
                ESP_LOGE(TAG, "❌ Failed to start sensor tasks: %s", esp_err_to_name(ret));
            }
        }
        
        // Check for pending stop recording request
        if (pending_stop_recording) {
            pending_stop_recording = false;
            ESP_LOGI(TAG, "🛑 Processing stop recording (async)...");
            
            // Stop sensor tasks
            sensor_tasks_stop();
            
            // Stop storage session
            if (storage_is_ready() && storage_session_active) {
                storage_stop_session();
                storage_session_active = false;
                
                storage_stats_t final_stats;
                storage_get_stats(&final_stats);
                ESP_LOGI(TAG, "📊 Final stats - IMU: %lu samples, Pressure: %lu samples",
                         final_stats.imu_samples_written, final_stats.pressure_samples_written);
            }
            
            recording_active = false;
            
            // Update UI - recording finished
            if (display_lvgl_lock(100)) {
                ui_data.state = UI_STATE_FINISHED;
                ui_update(&ui_data);
                display_lvgl_unlock();
            }
            
            ESP_LOGI(TAG, "✅ Recording stopped");
        }
        
        // Sleep 100ms between checks
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

// ========================================
// LVGL Task
// ========================================

static void lvgl_task(void *param)
{
    while (1) {
        uint32_t task_delay_ms = LVGL_TASK_MAX_DELAY_MS;
        
        // Try to acquire SPI coordination mutex before processing LVGL
        // This prevents LCD SPI transactions during SD card operations
        // Use timeout 0 (non-blocking) to allow checking SD priority flag
        TickType_t acquire_start = xTaskGetTickCount();
        if (spi_coordinator_acquire_lcd(0)) {
            TickType_t acquire_time = xTaskGetTickCount() - acquire_start;
            TickType_t lvgl_start = xTaskGetTickCount();
            
            // Lock the mutex due to the LVGL APIs are not thread-safe
            if (display_lvgl_lock(-1)) {
                task_delay_ms = lv_timer_handler();
                // UI update is done from main loop, not here
                display_lvgl_unlock();
            }
            
            TickType_t lvgl_duration = xTaskGetTickCount() - lvgl_start;
            ESP_LOGD(TAG, "[MUTEX] LCD acquired in %dms, held for %dms", 
                     (int)(acquire_time * portTICK_PERIOD_MS),
                     (int)(lvgl_duration * portTICK_PERIOD_MS));
            
            // Release SPI access - SD operations can now proceed
            spi_coordinator_release();
            
            if (task_delay_ms > LVGL_TASK_MAX_DELAY_MS) {
                task_delay_ms = LVGL_TASK_MAX_DELAY_MS;
            } else if (task_delay_ms < LVGL_TASK_MIN_DELAY_MS) {
                task_delay_ms = LVGL_TASK_MIN_DELAY_MS;
            }
            
            vTaskDelay(pdMS_TO_TICKS(task_delay_ms));
        } else {
            // Failed to acquire - either SD is using it or SD wants access
            // Wait 20ms to give SD priority and reduce CPU usage
            vTaskDelay(pdMS_TO_TICKS(20));
        }
    }
}

// ========================================
// UI Button Callbacks
// ========================================

static void ui_callback_start_recording(void)
{
    ESP_LOGI(TAG, "🟢 START button pressed");
    
    if (!recording_active && sensors_initialized) {
        // Set flag for async processing outside LVGL/mutex context
        // This avoids deadlock: LVGL has mutex, can't call storage_start_session() which needs mutex
        pending_start_recording = true;
        ESP_LOGI(TAG, "🚀 Start recording request queued (async)");
    }
}

static void ui_callback_stop_recording(void)
{
    ESP_LOGI(TAG, "🔴 STOP button pressed");
    
    if (recording_active) {
        // Set flag for async processing outside LVGL/mutex context
        pending_stop_recording = true;
        ESP_LOGI(TAG, "⏹️  Stop recording request queued (async)");
    }
}

static void ui_callback_new_recording(void)
{
    ESP_LOGI(TAG, "🔄 NEW button pressed - resetting for new recording");
    
    if (!recording_active) {
        // Reset sample counters via UI
        ui_data.sample_count = 0;
        ui_data.maneuver_active = false;
        
        // Update UI to WAITING state
        if (display_lvgl_lock(100)) {
            ui_data.state = UI_STATE_WAITING;
            ui_update(&ui_data);
            display_lvgl_unlock();
        }
        
        ESP_LOGI(TAG, "✅ Ready for new recording");
    }
}

static void ui_callback_toggle_mode(void)
{
    ESP_LOGI(TAG, "🔀 MODE button pressed");

    if (!recording_active) {
        pending_toggle_mode = true;
        ESP_LOGI(TAG, "🔁 Runtime mode toggle request queued (async)");
    }
}

static void ui_callback_config(void)
{
    ESP_LOGI(TAG, "⚙️  CONFIG button pressed");
    // TODO: Open configuration screen
    ESP_LOGI(TAG, "Configuration screen - Coming soon!");
}

static void ui_callback_view_data(void)
{
    ESP_LOGI(TAG, "📊 VIEW button pressed");
    // TODO: Open data viewer screen
    ESP_LOGI(TAG, "Data viewer screen - Coming soon!");
}

void production_main(void)
{
    esp_err_t ret;
    
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "PRODUCTION MODE - Data Acquisition");
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "ESP-IDF Version: %s", esp_get_idf_version());
    ESP_LOGI(TAG, "");

    // ========================================
    // [1/6] Initialize Shared SPI Bus & Mutex
    // ========================================
    
    ESP_LOGI(TAG, "[1/6] Initializing shared SPI bus...");
    ret = spi_coordinator_init_bus();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "❌ SPI bus initialization failed: %s", esp_err_to_name(ret));
        ESP_LOGE(TAG, "System halted. Critical hardware error.");
        while(1) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    ESP_LOGI(TAG, "  ✅ SPI bus initialized (shared between LCD and SD card)");
    
    // Initialize SPI coordination mutex IMMEDIATELY (before starting LVGL task)
    ret = spi_coordinator_init_mutex();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "❌ SPI coordination mutex initialization failed: %s", esp_err_to_name(ret));
        ESP_LOGE(TAG, "System halted. Critical error.");
        while(1) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    ESP_LOGI(TAG, "  ✅ SPI coordination mutex ready");
    
    vTaskDelay(pdMS_TO_TICKS(200));
    
    // ========================================
    // [2/6] Initialize Sensors
    // ========================================
    
    ESP_LOGI(TAG, "[2/6] Initializing sensors and display...");
    
    // [2.1] Initialize Display (uses shared SPI bus + I2C)
    ESP_LOGI(TAG, "  [2.1] Initializing display system...");
    ret = display_lvgl_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "❌ Display initialization failed: %s", esp_err_to_name(ret));
        ESP_LOGE(TAG, "System halted. Check display connections.");
        while(1) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    ESP_LOGI(TAG, "  ✅ Display initialized (LCD + Touch + LVGL)");
    
    // Initialize UI
    if (display_lvgl_lock(-1)) {
        ui_init(lv_scr_act());
        ui_initialized = true;
        ui_data.state = UI_STATE_INITIALIZING;
        ui_update(&ui_data);
        display_lvgl_unlock();
    }
    
    // Register UI button callbacks
    ui_callbacks_t ui_callbacks = {
        .on_start_recording = ui_callback_start_recording,
        .on_stop_recording = ui_callback_stop_recording,
        .on_new_recording = ui_callback_new_recording,
        .on_toggle_mode = ui_callback_toggle_mode,
        .on_config = ui_callback_config,
        .on_view_data = ui_callback_view_data,
    };
    ui_set_callbacks(&ui_callbacks);
    ESP_LOGI(TAG, "  ✅ UI button callbacks registered");
    
    // Start async action handler task (processes UI button actions outside LVGL context)
    xTaskCreatePinnedToCore(async_action_handler_task, "async_actions", 4096, NULL, 4, NULL, 0);
    ESP_LOGI(TAG, "  ✅ Async action handler task started");
    
    // Start LVGL task
    xTaskCreatePinnedToCore(lvgl_task, "lvgl", LVGL_TASK_STACK_SIZE, NULL, 5, NULL, 1);
    ESP_LOGI(TAG, "  ✅ LVGL UI task started");
    
    vTaskDelay(pdMS_TO_TICKS(500));
    
    // [2.2] Initialize IMU (shares I2C bus with display)
    ESP_LOGI(TAG, "  [2.2] Initializing IMU on shared I2C bus...");
    ret = qmi8658_init_from_existing_bus(
        display_get_i2c_port(),
        IMU_I2C_ADDR,
        QMI8658_ACCEL_RANGE_8G,
        QMI8658_GYRO_RANGE_1024DPS,
        QMI8658_ODR_125HZ,
        QMI8658_ODR_125HZ
    );
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "❌ IMU initialization failed: %s", esp_err_to_name(ret));
        ESP_LOGE(TAG, "System halted. Check sensor connections.");
        while(1) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    ESP_LOGI(TAG, "  ✅ IMU initialized (sharing I2C with display)");
    
    vTaskDelay(pdMS_TO_TICKS(500));
    
    // [2.3] Initialize HX711
    ESP_LOGI(TAG, "  [2.3] Initializing HX711 load cell...");
    hx711_config_t hx711_config = {
        .dout_pin = HX711_DOUT_PIN,
        .sck_pin = HX711_SCK_PIN,
        .gain = HX711_GAIN_128,
        .offset = 0,              // Will be set by tare
        .scale = 21610.46f,       // From Arduino calibration (was in grams, *1000 for kg)
        .enable_impact_detection = true,  // Disabled due to sensor noise
        .impact_threshold_kg = 2.0f,
        .impact_debounce_ms = 100,
    };
    
    ret = hx711_init(&hx711_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "❌ HX711 initialization failed: %s", esp_err_to_name(ret));
        ESP_LOGE(TAG, "System halted. Check sensor connections.");
        while(1) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    ESP_LOGI(TAG, "  ✅ HX711 initialized");
    
    // Perform automatic tare (zero calibration)
    ESP_LOGI(TAG, "  ⚖️  Performing automatic tare (please ensure no load on sensor)...");
    vTaskDelay(pdMS_TO_TICKS(1000));  // Wait for sensor to stabilize
    
    ret = hx711_tare(10);  // Average 10 samples
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "❌ HX711 tare failed: %s", esp_err_to_name(ret));
        ESP_LOGE(TAG, "System halted.");
        while(1) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    ESP_LOGI(TAG, "  ✅ HX711 tared (zero offset set)");
    
    vTaskDelay(pdMS_TO_TICKS(500));
    
    // [2.4] Initialize Safety Output Module
    ESP_LOGI(TAG, "  [2.4] Initializing safety output...");
    safety_output_config_t safety_config = SAFETY_OUTPUT_DEFAULT_CONFIG();
    
    ret = SafetyOutput_Init(&safety_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "❌ Safety output initialization failed: %s", esp_err_to_name(ret));
        ESP_LOGE(TAG, "System halted.");
        while(1) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    ESP_LOGI(TAG, "  ✅ Safety output initialized (GPIO %d, delay %lu ms)",
             safety_config.gpio_pin, safety_config.activation_delay_ms);
    
    vTaskDelay(pdMS_TO_TICKS(500));
    
    // ========================================
    // [3/6] Prepare Sensor Tasks (but don't start yet)
    // ========================================
    
    ESP_LOGI(TAG, "[3/6] Preparing sensor tasks...");
    
    task_config = (sensor_task_config_t)SENSOR_TASK_DEFAULT_CONFIG();
    
    ret = sensor_tasks_init(&task_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "❌ Failed to initialize sensor tasks: %s", esp_err_to_name(ret));
        while(1) vTaskDelay(pdMS_TO_TICKS(1000));
    }

    ret = inference_engine_init();
    if (ret != ESP_OK) {
        ESP_LOGW(TAG, "⚠️  Inference engine init failed: %s", esp_err_to_name(ret));
    }
    
    sensors_initialized = true;
    
    ESP_LOGI(TAG, "  ✅ Sensor tasks prepared (IMU: %.0f Hz, Pressure: %.0f Hz)",
             task_config.imu_sample_rate_hz, task_config.pressure_sample_rate_hz);
    
    vTaskDelay(pdMS_TO_TICKS(500));
    
    // ========================================
    // [4/6] Mount SD Card (shares SPI bus with LCD)
    // ========================================
    
    ESP_LOGI(TAG, "[4/6] Mounting SD card on shared SPI bus...");
    
    storage_config_t storage_config = STORAGE_DEFAULT_CONFIG();
    
    ret = storage_init(&storage_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "⚠️  SD card initialization failed: %s", esp_err_to_name(ret));
        ESP_LOGE(TAG, "⚠️  Continuing without storage (sensors will still work)");
    } else {
        ESP_LOGI(TAG, "  ✅ SD card mounted (sharing SPI with LCD)");
        
        // Get free space
        uint64_t free_bytes;
        if (storage_get_free_space(&free_bytes) == ESP_OK) {
            ESP_LOGI(TAG, "  💾 Free space: %.2f MB", free_bytes / (1024.0 * 1024.0));
        }
    }
    
    vTaskDelay(pdMS_TO_TICKS(500));
    
    // ========================================
    // [5/6] Synchronize Time (Optional)
    // ========================================
    
    ESP_LOGI(TAG, "[5/6] Synchronizing time via NTP...");
    
    // Try to sync time via WiFi/NTP
    if (time_sync_init_wifi() == ESP_OK) {
        if (time_sync_ntp(10) == ESP_OK) {
            char time_str[64];
            time_sync_get_current_time(time_str, sizeof(time_str));
            ESP_LOGI(TAG, "  ✅ Time synchronized: %s", time_str);
        } else {
            ESP_LOGW(TAG, "  ⚠️  NTP sync timeout - using relative timestamps");
        }
        
        // Disconnect WiFi to save power
        time_sync_disconnect_wifi();
    } else {
        ESP_LOGW(TAG, "  ⚠️  WiFi connection failed - using relative timestamps");
    }
    
    vTaskDelay(pdMS_TO_TICKS(500));
    
    // ========================================
    // [6/6] Setup Maneuver Detection
    // ========================================
    
    ESP_LOGI(TAG, "[6/6] Setting up maneuver detection...");
    
    maneuver_config_t maneuver_config = MANEUVER_DETECTOR_DEFAULT_CONFIG();
    
    ret = maneuver_detector_init(&maneuver_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "⚠️  Maneuver detector initialization failed: %s", esp_err_to_name(ret));
        ESP_LOGE(TAG, "⚠️  Continuing without auto-stop detection");
    } else {
        ESP_LOGI(TAG, "  ✅ Maneuver detector ready");
    }
    
    vTaskDelay(pdMS_TO_TICKS(500));
    
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "✅ System ready!");
    ESP_LOGI(TAG, "💡 Press START button to begin recording");
    ESP_LOGI(TAG, "💡 Runtime mode: %s", runtime_mode_to_string(runtime_mode));
    ESP_LOGI(TAG, "");
    
    // Update UI - System ready, waiting for user input
    if (display_lvgl_lock(100)) {
        ui_data.runtime_mode = runtime_mode;
        ui_data.inference_storage_enabled = inference_storage_enabled;
        ui_data.state = UI_STATE_WAITING;
        ui_update(&ui_data);
        display_lvgl_unlock();
    }
    
    // Note: Sensor tasks will be started when user presses START button
    // Storage and maneuver detection will also start at that time
    
    // ========================================
    // Main Production Loop - Consumer Task
    // ========================================
    
    sensor_sample_t imu_sample;
    sensor_sample_t pressure_sample;
    
    TickType_t last_status_time = xTaskGetTickCount();
    TickType_t last_flush_time = xTaskGetTickCount();
    TickType_t last_ui_update_time = xTaskGetTickCount();
    
    imu_data_t latest_imu = {0};
    float latest_pressure = 0.0f;
    bool maneuver_detected = false;
    inference_result_t inference_result = {0};
    
    while (1) {
        // Try to get IMU samples (non-blocking)
        while (sensor_tasks_get_imu_sample(&imu_sample, 0) == ESP_OK) {
            imu_count++;
            
            // Store latest IMU data for UI
            latest_imu = imu_sample.data.imu;

#ifdef __NODEF__
            // Debug first few samples
            if (imu_count % 100 == 1) {
                ESP_LOGI(TAG, "IMU #%lu: Accel(%.2f,%.2f,%.2f) Gyro(%.2f,%.2f,%.2f)",
                         imu_count,
                         latest_imu.accel_x, latest_imu.accel_y, latest_imu.accel_z,
                         latest_imu.gyro_x, latest_imu.gyro_y, latest_imu.gyro_z);
            }
#endif //__NODEF__
            
            if (runtime_mode == RUNTIME_MODE_DATA_ACQUISITION) {
                // Add to statistics buffers
                stats_add_sample(&accel_x_buf, imu_sample.data.imu.accel_x);
                stats_add_sample(&accel_y_buf, imu_sample.data.imu.accel_y);
                stats_add_sample(&accel_z_buf, imu_sample.data.imu.accel_z);
                stats_add_sample(&gyro_x_buf, imu_sample.data.imu.gyro_x);
                stats_add_sample(&gyro_y_buf, imu_sample.data.imu.gyro_y);
                stats_add_sample(&gyro_z_buf, imu_sample.data.imu.gyro_z);

                // Write to storage
                if (storage_is_ready()) {
                    storage_write_sample(&imu_sample);
                }

                // Feed to maneuver detector
                maneuver_detector_feed_imu(&imu_sample);
            } else {
                (void)inference_engine_feed_sample(&imu_sample);

                if (should_store_raw_samples() && storage_is_ready()) {
                    storage_write_sample(&imu_sample);
                }
            }
        }
        
        // Try to get pressure samples (non-blocking)
        while (sensor_tasks_get_pressure_sample(&pressure_sample, 0) == ESP_OK) {
            pressure_count++;
            
            // Store latest pressure for UI
            latest_pressure = pressure_sample.data.pressure.value_kg;
            
            // Debug pressure samples
            if (pressure_count % 10 == 1) {
                ESP_LOGI(TAG, "Pressure #%lu: %.2f kg", pressure_count, latest_pressure);
            }
            
            // Log every pressure reading with raw and calibrated values
            //ESP_LOGI(TAG, "📊 Pressure #%lu: raw=%ld, kg=%.3f",
            //         pressure_count,
            //         pressure_sample.data.pressure.raw_value,
            //         pressure_sample.data.pressure.value_kg);
            
            if (runtime_mode == RUNTIME_MODE_DATA_ACQUISITION) {
                // Add to statistics buffer
                pressure_stats_add_sample(&pressure_buf, pressure_sample.data.pressure.value_kg);

                // Write to storage
                if (storage_is_ready()) {
                    storage_write_sample(&pressure_sample);
                }

                // Feed to maneuver detector
                maneuver_detector_feed_pressure(&pressure_sample);

                // Log impacts immediately
                if (pressure_sample.data.pressure.impact_detected) {
                    ESP_LOGW(TAG, "⚠️  IMPACT detected! Force: %.2f kg at %lld us",
                             pressure_sample.data.pressure.value_kg,
                             pressure_sample.timestamp_us);
                }

                // Update safety output based on impact detection
                SafetyOutput_GenerateSafety(
                    pressure_sample.data.pressure.impact_detected,
                    pressure_sample.data.pressure.impact_timestamp
                );
            } else {
                (void)inference_engine_feed_sample(&pressure_sample);

                if (should_store_raw_samples() && storage_is_ready()) {
                    storage_write_sample(&pressure_sample);
                }
            }
        }
        
        // Check maneuver status (only if recording)
        if (recording_active && runtime_mode == RUNTIME_MODE_DATA_ACQUISITION) {
            maneuver_detected = (maneuver_detector_get_state() == DETECTOR_STATE_ACTIVE);
        } else {
            maneuver_detected = false;
        }
        
        // Update UI periodically (every 100ms)
        TickType_t now = xTaskGetTickCount();
        if ((now - last_ui_update_time) >= pdMS_TO_TICKS(100)) {
            if (runtime_mode == RUNTIME_MODE_MODEL_INFERENCE && inference_engine_window_ready()) {
                esp_err_t inference_ret = inference_engine_invoke(&inference_result);
                if (inference_ret == ESP_OK) {
                    // Update inference cache in storage (written on next IMU batch flush)
                    if (storage_is_ready()) {
                        storage_write_inference_result(
                            inference_result.confidence_impact,
                            inference_result.label == INFERENCE_PREDICTION_IMPACT
                        );
                    }
                } else {
                    ESP_LOGW(TAG, "⚠️  Inference failed: %s", esp_err_to_name(inference_ret));
                }
            }

            ui_data.accel_x = latest_imu.accel_x;
            ui_data.accel_y = latest_imu.accel_y;
            ui_data.accel_z = latest_imu.accel_z;
            ui_data.gyro_x = latest_imu.gyro_x;
            ui_data.gyro_y = latest_imu.gyro_y;
            ui_data.gyro_z = latest_imu.gyro_z;
            ui_data.pressure_kg = latest_pressure;
            ui_data.sample_count = imu_count;
            ui_data.maneuver_active = maneuver_detected;
            ui_data.runtime_mode = runtime_mode;
            ui_data.inference_storage_enabled = inference_storage_enabled;
            ui_data.inference_valid = inference_result.valid;
            if (inference_result.valid) {
                if (inference_result.label == INFERENCE_PREDICTION_IMPACT) {
                    snprintf(ui_data.inference_label, sizeof(ui_data.inference_label), "IMPACT");
                } else if (inference_result.label == INFERENCE_PREDICTION_NO_IMPACT) {
                    snprintf(ui_data.inference_label, sizeof(ui_data.inference_label), "NO IMPACT");
                } else {
                    snprintf(ui_data.inference_label, sizeof(ui_data.inference_label), "UNKNOWN");
                }
            } else {
                snprintf(ui_data.inference_label, sizeof(ui_data.inference_label), "--");
            }
            ui_data.inference_confidence_no_impact = inference_result.confidence_no_impact;
            ui_data.inference_confidence_impact = inference_result.confidence_impact;

            // state is updated by callbacks

#ifdef __NODEF__
            // Debug: print ui_data values (only when recording)
            if (recording_active && imu_count % 10 == 0) {
                ESP_LOGI(TAG, "UI Update: Accel(%.2f,%.2f,%.2f) Gyro(%.2f,%.2f,%.2f) P=%.2f S=%lu",
                         ui_data.accel_x, ui_data.accel_y, ui_data.accel_z,
                         ui_data.gyro_x, ui_data.gyro_y, ui_data.gyro_z,
                         ui_data.pressure_kg, (unsigned long)ui_data.sample_count);
            }
#endif //__NODEF__

            // Update UI display (call within LVGL lock)
            if (display_lvgl_lock(10)) {
                ui_update(&ui_data);
                display_lvgl_unlock();
                ui_data.runtime_mode = runtime_mode;
                ui_data.inference_storage_enabled = inference_storage_enabled;
            }
            
            last_ui_update_time = now;
        }
        
        // Flush storage every 2 seconds for data safety (only when recording)
        if (recording_active && (now - last_flush_time) >= pdMS_TO_TICKS(2000)) {
            if (storage_is_ready()) {
                storage_flush();
            }
            last_flush_time = now;
        }
        
#ifdef __NODEF__
        // Print status every 5 seconds (only when recording)
        if (recording_active && (now - last_status_time) >= pdMS_TO_TICKS(5000)) {
            uint32_t imu_queue = sensor_tasks_get_imu_queue_count();
            uint32_t pressure_queue = sensor_tasks_get_pressure_queue_count();
            
            print_sensor_statistics(imu_count, pressure_count, imu_queue, pressure_queue);
            
            last_status_time = now;
        }
#endif //__NODEF__        
        
        // Small delay to prevent busy-waiting
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
