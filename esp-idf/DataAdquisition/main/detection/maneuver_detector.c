/**
 * @file maneuver_detector.c
 * @brief Maneuver detection module implementation
 */

#include <string.h>
#include <math.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "maneuver_detector.h"

static const char *TAG = "MANEUVER";

// ========================================
// Private Variables
// ========================================

static bool s_initialized = false;
static bool s_running = false;
static maneuver_config_t s_config;
static maneuver_stats_t s_stats;

static int64_t s_last_activity_time = 0;
static int64_t s_start_time = 0;

// ========================================
// Private Function Prototypes
// ========================================

static bool is_imu_active(const imu_data_t *imu);
static bool is_pressure_active(const pressure_data_t *pressure);
static void update_state(int64_t now);
static float vector_magnitude(float x, float y, float z);

// ========================================
// Helper Functions
// ========================================

static float vector_magnitude(float x, float y, float z)
{
    return sqrtf(x*x + y*y + z*z);
}

static bool is_imu_active(const imu_data_t *imu)
{
    // Calculate acceleration magnitude
    float accel_mag = vector_magnitude(imu->accel_x, imu->accel_y, imu->accel_z);
    
    // Calculate deviation from gravity (sensor at rest shows ~9.8 m/s^2)
    float accel_deviation = fabsf(accel_mag - 9.8f);
    
    // Calculate gyroscope magnitude
    float gyro_mag = vector_magnitude(imu->gyro_x, imu->gyro_y, imu->gyro_z);
    
    // Check thresholds
    bool accel_active = (accel_deviation > s_config.accel_threshold_mps2);
    bool gyro_active = (gyro_mag > s_config.gyro_threshold_dps);
    
    // Debug logs (only first few times to avoid spam)
    static uint32_t debug_count = 0;
    if (debug_count < 5 && (accel_active || gyro_active)) {
        ESP_LOGI(TAG, "🔍 Activity: accel_dev=%.3f m/s² (thresh=%.2f), gyro=%.2f °/s (thresh=%.2f)",
                 accel_deviation, s_config.accel_threshold_mps2,
                 gyro_mag, s_config.gyro_threshold_dps);
        debug_count++;
    }
    
    return (accel_active || gyro_active);
}

static bool is_pressure_active(const pressure_data_t *pressure)
{
    // Check for significant pressure change or impact
    if (pressure->impact_detected) {
        ESP_LOGI(TAG, "🔍 Pressure impact detected!");
        return true;
    }
    
    // Check if pressure magnitude is significant
    float pressure_abs = fabsf(pressure->value_kg);
    bool active = (pressure_abs > s_config.pressure_threshold_kg);
    
    // Debug logs (only first few times)
    static uint32_t debug_count = 0;
    if (debug_count < 5 && active) {
        ESP_LOGI(TAG, "🔍 Pressure activity: %.2f kg (thresh=%.2f)",
                 pressure_abs, s_config.pressure_threshold_kg);
        debug_count++;
    }
    
    return active;
}

static void update_state(int64_t now)
{
    int64_t time_since_start = (now - s_start_time) / 1000; // Convert to ms
    int64_t time_since_activity = (now - s_last_activity_time) / 1000; // Convert to ms
    
    s_stats.maneuver_duration_ms = (uint32_t)time_since_start;
    s_stats.inactive_duration_ms = (uint32_t)time_since_activity;
    
    // Log state periodically when IDLE
    static uint32_t last_idle_log = 0;
    if (s_stats.state == DETECTOR_STATE_IDLE && time_since_start > 0) {
        if ((time_since_start - last_idle_log) > 5000) { // Every 5 seconds
            ESP_LOGI(TAG, "🕒 IDLE: waiting for activity (elapsed=%lu ms, delay=%lu ms)",
                     s_stats.maneuver_duration_ms, s_config.start_delay_ms);
            last_idle_log = (uint32_t)time_since_start;
        }
    }
    
    switch (s_stats.state) {
        case DETECTOR_STATE_IDLE:
            // Stay idle until start delay passes
            if (time_since_start >= s_config.start_delay_ms) {
                // Check if there's been recent activity
                //if (time_since_activity < s_config.inactive_timeout_ms) {
                if (time_since_activity < s_config.start_delay_ms) {
                    s_stats.state = DETECTOR_STATE_ACTIVE;
                    ESP_LOGI(TAG, "🚀 Maneuver ACTIVE - movement detected (activity_count=%lu)",
                             s_stats.activity_count);
                }
            }
            break;
            
        case DETECTOR_STATE_ACTIVE:
            // Log activity periodically
            static uint32_t last_active_log = 0;
            if ((time_since_start - last_active_log) > 5000) { // Every 5 seconds
                ESP_LOGI(TAG, "⏱️ ACTIVE: duration=%lu ms, inactive=%lu ms, activity_samples=%lu",
                         s_stats.maneuver_duration_ms, s_stats.inactive_duration_ms,
                         s_stats.activity_count);
                last_active_log = (uint32_t)time_since_start;
            }
            
            // Check for inactivity timeout
            if (time_since_activity >= s_config.inactive_timeout_ms) {
                // Ensure minimum maneuver duration
                if (time_since_start >= s_config.min_maneuver_time_ms) {
                    s_stats.state = DETECTOR_STATE_COMPLETED;
                    ESP_LOGI(TAG, "✅ Maneuver COMPLETED - inactive for %lu ms (duration: %lu ms)",
                             s_stats.inactive_duration_ms, s_stats.maneuver_duration_ms);
                    ESP_LOGI(TAG, "📊 Peak values - Accel: %.2f m/s², Gyro: %.2f °/s, Pressure: %.2f kg",
                             s_stats.peak_acceleration, s_stats.peak_gyro, s_stats.peak_pressure);
                } else {
                    ESP_LOGW(TAG, "⚠️ Inactive but maneuver too short (%lu ms < %lu ms min)",
                             (uint32_t)time_since_start, s_config.min_maneuver_time_ms);
                }
            }
            break;
            
        case DETECTOR_STATE_COMPLETED:
            // Stay in completed state until reset
            break;
    }
}

// ========================================
// Public Functions
// ========================================

esp_err_t maneuver_detector_init(const maneuver_config_t *config)
{
    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (s_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }
    
    memcpy(&s_config, config, sizeof(maneuver_config_t));
    memset(&s_stats, 0, sizeof(maneuver_stats_t));
    
    s_stats.state = DETECTOR_STATE_IDLE;
    
    s_initialized = true;
    ESP_LOGI(TAG, "✅ Maneuver detector initialized");
    ESP_LOGI(TAG, "   Thresholds - Accel: %.2f m/s², Gyro: %.2f °/s, Pressure: %.2f kg",
             s_config.accel_threshold_mps2, s_config.gyro_threshold_dps, s_config.pressure_threshold_kg);
    ESP_LOGI(TAG, "   Timing - Start delay: %lu ms, Inactive timeout: %lu ms, Min duration: %lu ms",
             s_config.start_delay_ms, s_config.inactive_timeout_ms, s_config.min_maneuver_time_ms);
    
    return ESP_OK;
}

esp_err_t maneuver_detector_deinit(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    if (s_running) {
        maneuver_detector_stop();
    }
    
    s_initialized = false;
    ESP_LOGI(TAG, "Maneuver detector deinitialized");
    
    return ESP_OK;
}

esp_err_t maneuver_detector_start(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    if (s_running) {
        ESP_LOGW(TAG, "Already running");
        return ESP_OK;
    }
    
    // Reset state
    memset(&s_stats, 0, sizeof(maneuver_stats_t));
    s_stats.state = DETECTOR_STATE_IDLE;
    
    s_start_time = esp_timer_get_time();
    s_last_activity_time = s_start_time;
    
    s_running = true;
    ESP_LOGI(TAG, "🎬 Maneuver detection started");
    
    return ESP_OK;
}

esp_err_t maneuver_detector_stop(void)
{
    if (!s_running) {
        return ESP_OK;
    }
    
    s_running = false;
    ESP_LOGI(TAG, "⏹️  Maneuver detection stopped");
    
    return ESP_OK;
}

esp_err_t maneuver_detector_feed_imu(const sensor_sample_t *sample)
{
    if (!s_initialized || !s_running) {
        return ESP_ERR_INVALID_STATE;
    }
    
    if (sample == NULL || sample->type != SENSOR_TYPE_IMU || !sample->valid) {
        return ESP_ERR_INVALID_ARG;
    }
    
    // Check if IMU shows activity
    if (is_imu_active(&sample->data.imu)) {
        s_last_activity_time = sample->timestamp_us;
        s_stats.activity_count++;
        
        // Update peak values
        float accel_mag = vector_magnitude(sample->data.imu.accel_x,
                                          sample->data.imu.accel_y,
                                          sample->data.imu.accel_z);
        if (accel_mag > s_stats.peak_acceleration) {
            s_stats.peak_acceleration = accel_mag;
        }
        
        float gyro_mag = vector_magnitude(sample->data.imu.gyro_x,
                                         sample->data.imu.gyro_y,
                                         sample->data.imu.gyro_z);
        if (gyro_mag > s_stats.peak_gyro) {
            s_stats.peak_gyro = gyro_mag;
        }
    }
    
    // Update state machine
    update_state(sample->timestamp_us);
    
    return ESP_OK;
}

esp_err_t maneuver_detector_feed_pressure(const sensor_sample_t *sample)
{
    if (!s_initialized || !s_running) {
        return ESP_ERR_INVALID_STATE;
    }
    
    if (sample == NULL || sample->type != SENSOR_TYPE_PRESSURE || !sample->valid) {
        return ESP_ERR_INVALID_ARG;
    }
    
    // Check if pressure shows activity
    if (is_pressure_active(&sample->data.pressure)) {
        s_last_activity_time = sample->timestamp_us;
        s_stats.activity_count++;
        
        // Update peak pressure
        float pressure_abs = fabsf(sample->data.pressure.value_kg);
        if (pressure_abs > s_stats.peak_pressure) {
            s_stats.peak_pressure = pressure_abs;
        }
    }
    
    // Update state machine
    update_state(sample->timestamp_us);
    
    return ESP_OK;
}

detector_state_t maneuver_detector_get_state(void)
{
    return s_stats.state;
}

bool maneuver_detector_is_completed(void)
{
    return (s_stats.state == DETECTOR_STATE_COMPLETED);
}

esp_err_t maneuver_detector_get_stats(maneuver_stats_t *stats)
{
    if (stats == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    memcpy(stats, &s_stats, sizeof(maneuver_stats_t));
    return ESP_OK;
}

esp_err_t maneuver_detector_reset(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    memset(&s_stats, 0, sizeof(maneuver_stats_t));
    s_stats.state = DETECTOR_STATE_IDLE;
    
    s_start_time = esp_timer_get_time();
    s_last_activity_time = s_start_time;
    
    ESP_LOGI(TAG, "🔄 Detector reset");
    
    return ESP_OK;
}
