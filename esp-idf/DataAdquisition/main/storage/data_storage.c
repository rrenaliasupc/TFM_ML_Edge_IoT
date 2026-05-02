/**
 * @file data_storage.c
 * @brief Data storage module implementation
 */

#include <string.h>
#include <stdio.h>
#include <time.h>
#include <sys/stat.h>
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_vfs_fat.h"
#include "driver/spi_common.h"
#include "driver/sdspi_host.h"
#include "sdmmc_cmd.h"
#include "data_storage.h"
#include "spi_coordinator.h"

static const char *TAG = "STORAGE";

// ========================================
// Private Variables
// ========================================

static bool s_initialized = false;
static bool s_session_active = false;
static storage_config_t s_config;
static storage_stats_t s_stats;
static FILE *s_current_file = NULL;
static char *s_write_buffer = NULL;
static sdmmc_card_t *s_sd_card = NULL;

// Mount point for SD card
#define MOUNT_POINT "/sdcard"

// Batch write configuration
#define BATCH_SIZE 100  // Write 100 samples at once for efficiency

// DMA wait time: delay after acquiring SPI mutex to allow LCD DMA to complete
// Reduce this to improve LCD responsiveness, but too low risks SPI crashes
#define SD_DMA_WAIT_MS 100  // milliseconds

// Batch write buffer
static sensor_sample_t s_batch_buffer[BATCH_SIZE];
static uint32_t s_batch_count = 0;

// Session timing - for multi-device synchronization
static time_t s_session_utc_start = 0;      // UTC epoch when session started
static int64_t s_session_timer_ref = 0;     // esp_timer_get_time() when session started
static bool s_session_ntp_synced = false;   // Was NTP synced at session start?

// Sensor data cache - to fill all columns in Edge Impulse format
static imu_data_t s_last_imu = {0};         // Last IMU reading
static pressure_data_t s_last_pressure = {0}; // Last pressure reading

// Inference result cache - updated by storage_write_inference_result()
static float s_last_inference_score = 0.0f;
static bool  s_last_inference_impact = false;

// ========================================
// Private Function Prototypes
// ========================================

static esp_err_t mount_sd_card(void);
static esp_err_t unmount_sd_card(void);
static esp_err_t create_data_directory(void);
static esp_err_t open_new_file(void);
static esp_err_t close_current_file(void);
static void write_csv_header(FILE *f);
static esp_err_t write_sample_csv(const sensor_sample_t *sample);
static esp_err_t write_sample_json(const sensor_sample_t *sample);
static esp_err_t flush_batch_to_file(void);
static void serial_stream_sample(const sensor_sample_t *sample);

// ========================================
// SD Card Management
// ========================================

static esp_err_t mount_sd_card(void)
{
    ESP_LOGI(TAG, "Mounting SD card on shared SPI bus...");
    
    esp_vfs_fat_sdmmc_mount_config_t mount_config = {
        .format_if_mount_failed = false,
        .max_files = 5,
        .allocation_unit_size = 16 * 1024
    };
    
    // Configure SD card to use the shared SPI bus
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.max_freq_khz = s_config.sd_freq_khz;
    host.slot = spi_coordinator_get_host();  // Use shared SPI bus
    
    // Note: SPI bus is already initialized by spi_coordinator_init_bus()
    // We only configure the SD card device on the shared bus
    
    sdspi_device_config_t slot_config = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot_config.gpio_cs = s_config.sd_cs_pin;
    slot_config.host_id = host.slot;
    
    // CRITICAL: Acquire SPI mutex before SD initialization
    // LCD may already be active with DMA transactions
    ESP_LOGI(TAG, "Acquiring SPI bus for SD card initialization...");
    if (!spi_coordinator_acquire_sd(5000)) {  // Long timeout for init
        ESP_LOGE(TAG, "Failed to acquire SPI bus for SD initialization");
        return ESP_ERR_TIMEOUT;
    }
    
    // Wait for any pending LCD DMA transactions
    ESP_LOGI(TAG, "Waiting for LCD DMA to complete...");
    vTaskDelay(pdMS_TO_TICKS(SD_DMA_WAIT_MS));
    
    esp_err_t ret = esp_vfs_fat_sdspi_mount(MOUNT_POINT, &host, &slot_config, &mount_config, &s_sd_card);
    
    // Release SPI bus - LCD can resume
    spi_coordinator_release();
    
    if (ret != ESP_OK) {
        if (ret == ESP_FAIL) {
            ESP_LOGE(TAG, "Failed to mount filesystem. SD card may be unformatted.");
        } else {
            ESP_LOGE(TAG, "Failed to initialize SD card: %s", esp_err_to_name(ret));
        }
        // Note: Do NOT free SPI bus (shared with LCD)
        return ret;
    }
    
    // Print card info
    sdmmc_card_print_info(stdout, s_sd_card);
    
    ESP_LOGI(TAG, "✅ SD card mounted successfully");
    return ESP_OK;
}

static esp_err_t unmount_sd_card(void)
{
    if (s_sd_card == NULL) {
        return ESP_OK;
    }
    
    // Acquire SPI bus for SD unmount
    if (!spi_coordinator_acquire_sd(5000)) {
        ESP_LOGE(TAG, "Failed to acquire SPI for SD unmount");
        return ESP_ERR_TIMEOUT;
    }
    
    vTaskDelay(pdMS_TO_TICKS(SD_DMA_WAIT_MS));  // Wait for LCD DMA
    
    esp_err_t ret = esp_vfs_fat_sdcard_unmount(MOUNT_POINT, s_sd_card);
    
    spi_coordinator_release();
    
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "SD card unmounted");
        s_sd_card = NULL;
        // Note: Do NOT free SPI bus (shared with LCD)
    }
    
    return ret;
}

static esp_err_t create_data_directory(void)
{
    const char *data_dir = MOUNT_POINT "/data";
    
    struct stat st;
    if (stat(data_dir, &st) == -1) {
        ESP_LOGI(TAG, "Creating data directory...");
        if (mkdir(data_dir, 0755) != 0) {
            ESP_LOGE(TAG, "Failed to create data directory");
            return ESP_FAIL;
        }
    }
    
    return ESP_OK;
}

// ========================================
// File Management
// ========================================

static esp_err_t open_new_file(void)
{
    if (s_current_file != NULL) {
        close_current_file();
    }
    
    // Generate filename with timestamp
    time_t now;
    time(&now);
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);
    
    char filepath[128];
    const char *ext = (s_config.format == STORAGE_FORMAT_CSV) ? "csv" : "json";
    
    snprintf(filepath, sizeof(filepath), 
             MOUNT_POINT "/data/%s_%04d%02d%02d_%02d%02d%02d.%s",
             s_config.base_filename,
             timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday,
             timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec,
             ext);
    
    s_current_file = fopen(filepath, "w");
    if (s_current_file == NULL) {
        ESP_LOGE(TAG, "Failed to create file: %s", filepath);
        return ESP_FAIL;
    }
    
    // Set write buffer if buffering enabled
    if (s_config.enable_buffering && s_write_buffer != NULL) {
        setvbuf(s_current_file, s_write_buffer, _IOFBF, s_config.buffer_size);
    }
    
    // Write CSV header if needed
    if (s_config.format == STORAGE_FORMAT_CSV) {
        write_csv_header(s_current_file);
    }
    
    strncpy(s_stats.current_filename, filepath, sizeof(s_stats.current_filename) - 1);
    s_stats.files_created++;
    
    ESP_LOGI(TAG, "📁 Created new data file: %s", filepath);
    
    return ESP_OK;
}

static esp_err_t close_current_file(void)
{
    if (s_current_file == NULL) {
        return ESP_OK;
    }
    
    fflush(s_current_file);
    fclose(s_current_file);
    s_current_file = NULL;
    
    ESP_LOGI(TAG, "File closed");
    
    return ESP_OK;
}

static void write_csv_header(FILE *f)
{
    // Write metadata header for multi-device time synchronization
    fprintf(f, "# Data Acquisition Session\n");
    fprintf(f, "# UTC_START_EPOCH: %lld\n", (long long)s_session_utc_start);
    
    // Write human-readable UTC timestamp (ISO 8601)
    struct tm timeinfo_utc;
    gmtime_r(&s_session_utc_start, &timeinfo_utc);
    fprintf(f, "# UTC_START_ISO: %04d-%02d-%02dT%02d:%02d:%02dZ\n",
            timeinfo_utc.tm_year + 1900, timeinfo_utc.tm_mon + 1, timeinfo_utc.tm_mday,
            timeinfo_utc.tm_hour, timeinfo_utc.tm_min, timeinfo_utc.tm_sec);
    
    // Write local time (Europe/Madrid - CET/CEST)
    struct tm timeinfo_local;
    localtime_r(&s_session_utc_start, &timeinfo_local);
    
    // Calculate timezone offset: difference between local and UTC hours
    // This works because both share the same absolute time
    struct tm timeinfo_utc_copy;
    gmtime_r(&s_session_utc_start, &timeinfo_utc_copy);
    
    int offset_hours = timeinfo_local.tm_hour - timeinfo_utc_copy.tm_hour;
    
    // Handle day wrap-around (e.g., UTC 23:00 vs Local 00:00 = +1)
    if (offset_hours > 12) offset_hours -= 24;
    if (offset_hours < -12) offset_hours += 24;
    
    fprintf(f, "# LOCAL_START_ISO: %04d-%02d-%02dT%02d:%02d:%02d%+03d:00\n",
            timeinfo_local.tm_year + 1900, timeinfo_local.tm_mon + 1, timeinfo_local.tm_mday,
            timeinfo_local.tm_hour, timeinfo_local.tm_min, timeinfo_local.tm_sec,
            offset_hours);
    
    fprintf(f, "# TIMER_REF_US: %lld\n", s_session_timer_ref);
    fprintf(f, "# NTP_STATUS: %s\n", s_session_ntp_synced ? "synced" : "not_synced");
    fprintf(f, "# TIMEZONE: Europe/Madrid (CET/CEST)\n");
    
    if (!s_session_ntp_synced) {
        fprintf(f, "# WARNING: NTP not synced - UTC timestamps are approximate\n");
    }
    
    fprintf(f, "#\n");
    fprintf(f, "# Conversion to absolute time:\n");
    fprintf(f, "#   t_absolute = UTC_START_EPOCH + (timestamp_us - TIMER_REF_US) / 1000000\n");
    fprintf(f, "#\n");
    
    // Column headers
    fprintf(f, "timestamp_ms,sensor_type,");
    fprintf(f, "accel_x,accel_y,accel_z,");
    fprintf(f, "gyro_x,gyro_y,gyro_z,");
    fprintf(f, "pressure_raw,pressure_kg,impact_detected,");
    fprintf(f, "inference_score,inference_impact\n");
}

// ========================================
// Batch Write Functions
// ========================================

/**
 * @brief Flush batched samples to SD card
 * 
 * This writes all accumulated samples in one SD operation to minimize
 * SPI mutex contention. Instead of 100 individual writes (100 × 40ms = 4000ms),
 * we do 1 batch write (1 × 40ms = 40ms), giving LVGL much more time.
 */
static esp_err_t flush_batch_to_file(void)
{
    if (s_batch_count == 0) {
        return ESP_OK;  // Nothing to flush
    }
    
    if (s_current_file == NULL) {
        s_batch_count = 0;  // Discard batch
        return ESP_ERR_INVALID_STATE;
    }
    
    // Acquire exclusive SPI access for batch write
    TickType_t start_time = xTaskGetTickCount();
    
    if (!spi_coordinator_acquire_sd(1500)) {
        TickType_t elapsed = xTaskGetTickCount() - start_time;
        ESP_LOGW(TAG, "Failed to acquire SPI for batch write after %dms", 
                 (int)(elapsed * portTICK_PERIOD_MS));
        s_stats.write_errors += s_batch_count;
        s_batch_count = 0;
        return ESP_ERR_TIMEOUT;
    }
    
    TickType_t acquire_time = xTaskGetTickCount() - start_time;
    if (acquire_time > pdMS_TO_TICKS(10)) {
        ESP_LOGD(TAG, "[BATCH] Acquired mutex in %dms for %lu samples", 
                 (int)(acquire_time * portTICK_PERIOD_MS), s_batch_count);
    }
    
    // Wait for any pending LCD DMA transactions
    // With batch writes: only paid once per 100 samples = 100x improvement
    vTaskDelay(pdMS_TO_TICKS(SD_DMA_WAIT_MS));
    
    // Write all batched samples
    esp_err_t ret = ESP_OK;
    for (uint32_t i = 0; i < s_batch_count; i++) {
        const sensor_sample_t *sample = &s_batch_buffer[i];
        
        if (s_config.format == STORAGE_FORMAT_CSV) {
            ret = write_sample_csv(sample);
        } else {
            ret = write_sample_json(sample);
        }
        
        if (ret != ESP_OK) {
            s_stats.write_errors++;
            break;
        }
        
        // Update statistics
        s_stats.bytes_written += 128;  // Approximate
    }
    
    // CRITICAL: Force flush stdio buffer to SD card before releasing mutex
    // This ensures all pending writes complete within mutex protection
    if (s_current_file != NULL) {
        fflush(s_current_file);
    }
    
    // Release SPI access - LCD can resume
    spi_coordinator_release();
    
    ESP_LOGI(TAG, "[BATCH] Flushed %lu samples to SD", s_batch_count);
    
    // Reset batch counter
    s_batch_count = 0;
    
    return ret;
}

// ========================================
// Data Writing Functions
// ========================================

static esp_err_t write_sample_csv(const sensor_sample_t *sample)
{
    if (s_current_file == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    // Calculate milliseconds timestamp (same format as timestamp_us but in ms)
    int64_t timestamp_ms = sample->timestamp_us / 1000;
    
    // Update cache based on sensor type
    if (sample->type == SENSOR_TYPE_IMU) {
        s_last_imu = sample->data.imu;
        s_stats.imu_samples_written++;
    } else if (sample->type == SENSOR_TYPE_INFERENCE) {
        s_last_inference_score  = sample->data.inference.score;
        s_last_inference_impact = sample->data.inference.impact;
        // Don't write a row for INFERENCE samples - only update cache
        return ESP_OK;
    } else {
        s_last_pressure = sample->data.pressure;
        s_stats.pressure_samples_written++;
        // Don't write to file for PRESSURE samples - only update cache
        // Files are written at IMU frequency (higher rate)
        return ESP_OK;
    }
    
    // Write complete row with all columns filled (Edge Impulse format)
    // Only written for IMU samples, using cached PRESSURE data
    fprintf(s_current_file, "%lld,%s,",
            timestamp_ms,
            (sample->type == SENSOR_TYPE_IMU) ? "IMU" : "PRESSURE");
    
    // Always write IMU columns (current or cached)
    fprintf(s_current_file, "%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,",
            s_last_imu.accel_x,
            s_last_imu.accel_y,
            s_last_imu.accel_z,
            s_last_imu.gyro_x,
            s_last_imu.gyro_y,
            s_last_imu.gyro_z);
    
    // Always write pressure columns (current or cached)
    // Append cached inference result (0.0/0 when not in inference mode)
    fprintf(s_current_file, "%" PRId32 ",%.3f,%d,%.4f,%d\n",
            s_last_pressure.raw_value,
            s_last_pressure.value_kg,
            s_last_pressure.impact_detected ? 1 : 0,
            s_last_inference_score,
            s_last_inference_impact ? 1 : 0);
    
    return ESP_OK;
}

static esp_err_t write_sample_json(const sensor_sample_t *sample)
{
    if (s_current_file == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    
    fprintf(s_current_file, "{\"ts\":%lld,\"type\":\"%s\"",
            sample->timestamp_us,
            (sample->type == SENSOR_TYPE_IMU) ? "imu" : "pressure");
    
    if (sample->type == SENSOR_TYPE_IMU) {
        fprintf(s_current_file, ",\"accel\":[%.6f,%.6f,%.6f],\"gyro\":[%.6f,%.6f,%.6f]",
                sample->data.imu.accel_x,
                sample->data.imu.accel_y,
                sample->data.imu.accel_z,
                sample->data.imu.gyro_x,
                sample->data.imu.gyro_y,
                sample->data.imu.gyro_z);
        s_stats.imu_samples_written++;
    } else {
        fprintf(s_current_file, ",\"raw\":%" PRId32 ",\"kg\":%.3f,\"impact\":%s",
                sample->data.pressure.raw_value,
                sample->data.pressure.value_kg,
                sample->data.pressure.impact_detected ? "true" : "false");
        s_stats.pressure_samples_written++;
    }
    
    fprintf(s_current_file, "}\n");
    
    return ESP_OK;
}

static void serial_stream_sample(const sensor_sample_t *sample)
{
    if (!s_config.enable_serial_stream) {
        return;
    }
    
    if (s_config.serial_verbose) {
        // Detailed output
        if (sample->type == SENSOR_TYPE_IMU) {
            printf("[IMU] t=%lld acc=(%.3f,%.3f,%.3f) gyro=(%.3f,%.3f,%.3f)\n",
                   sample->timestamp_us,
                   sample->data.imu.accel_x,
                   sample->data.imu.accel_y,
                   sample->data.imu.accel_z,
                   sample->data.imu.gyro_x,
                   sample->data.imu.gyro_y,
                   sample->data.imu.gyro_z);
        } else {
            printf("[PRESSURE] t=%lld raw=%" PRId32 " kg=%.3f impact=%d\n",
                   sample->timestamp_us,
                   sample->data.pressure.raw_value,
                   sample->data.pressure.value_kg,
                   sample->data.pressure.impact_detected);
        }
    }
    // Non-verbose mode: silent (statistics only)
}

// ========================================
// Public Functions
// ========================================

esp_err_t storage_init(const storage_config_t *config)
{
    if (config == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    if (s_initialized) {
        ESP_LOGW(TAG, "Already initialized");
        return ESP_OK;
    }
    
    memcpy(&s_config, config, sizeof(storage_config_t));
    memset(&s_stats, 0, sizeof(storage_stats_t));
    
    // Allocate write buffer if buffering enabled
    if (s_config.enable_buffering) {
        s_write_buffer = malloc(s_config.buffer_size);
        if (s_write_buffer == NULL) {
            ESP_LOGE(TAG, "Failed to allocate write buffer");
            return ESP_ERR_NO_MEM;
        }
    }
    
    // Mount SD card
    esp_err_t ret = mount_sd_card();
    if (ret != ESP_OK) {
        if (s_write_buffer != NULL) {
            free(s_write_buffer);
            s_write_buffer = NULL;
        }
        return ret;
    }
    
    // Create data directory
    ret = create_data_directory();
    if (ret != ESP_OK) {
        unmount_sd_card();
        if (s_write_buffer != NULL) {
            free(s_write_buffer);
            s_write_buffer = NULL;
        }
        return ret;
    }
    
    s_initialized = true;
    ESP_LOGI(TAG, "✅ Storage initialized (format: %s, buffering: %s)",
             s_config.format == STORAGE_FORMAT_CSV ? "CSV" : "JSON",
             s_config.enable_buffering ? "enabled" : "disabled");
    
    return ESP_OK;
}

esp_err_t storage_deinit(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    if (s_session_active) {
        storage_stop_session();
    }
    
    unmount_sd_card();
    
    if (s_write_buffer != NULL) {
        free(s_write_buffer);
        s_write_buffer = NULL;
    }
    
    s_initialized = false;
    ESP_LOGI(TAG, "Storage deinitialized");
    
    return ESP_OK;
}

esp_err_t storage_start_session(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    if (s_session_active) {
        ESP_LOGW(TAG, "Session already active");
        return ESP_OK;
    }
    
    // Acquire SPI for SD file operations with longer timeout
    // SD operations need priority over LCD updates
    TickType_t start_time = xTaskGetTickCount();
    ESP_LOGI(TAG, "[MUTEX] Attempting to acquire SPI for session start...");
    
    if (!spi_coordinator_acquire_sd(1500)) {
        TickType_t elapsed = xTaskGetTickCount() - start_time;
        ESP_LOGE(TAG, "Failed to acquire SPI for session start after %dms", 
                 (int)(elapsed * portTICK_PERIOD_MS));
        return ESP_ERR_TIMEOUT;
    }
    
    TickType_t acquire_time = xTaskGetTickCount() - start_time;
    ESP_LOGI(TAG, "[MUTEX] SD acquired in %dms", (int)(acquire_time * portTICK_PERIOD_MS));
    
    // Capture session start timing for multi-device synchronization
    s_session_utc_start = time(NULL);
    s_session_timer_ref = esp_timer_get_time();
    
    // Check if NTP was synced (time > year 2020)
    s_session_ntp_synced = (s_session_utc_start > 1577836800);  // 2020-01-01
    
    // Reset sensor cache for new session
    memset(&s_last_imu, 0, sizeof(s_last_imu));
    memset(&s_last_pressure, 0, sizeof(s_last_pressure));
    s_last_inference_score  = 0.0f;
    s_last_inference_impact = false;
    
    if (s_session_ntp_synced) {
        ESP_LOGI(TAG, "📡 Session timing captured (NTP synced)");
    } else {
        ESP_LOGW(TAG, "⚠️  Session timing captured (NTP NOT synced - timestamps are relative only)");
    }
    
    // Wait for pending LCD DMA transactions
    vTaskDelay(pdMS_TO_TICKS(SD_DMA_WAIT_MS));
    
    esp_err_t ret = open_new_file();
    
    // Flush stdio buffer before releasing mutex
    if (ret == ESP_OK && s_current_file != NULL) {
        fflush(s_current_file);
    }
    
    // Release SPI
    spi_coordinator_release();
    
    if (ret != ESP_OK) {
        return ret;
    }
    
    s_session_active = true;
    s_batch_count = 0;  // Reset batch buffer for new session
    ESP_LOGI(TAG, "🎬 Data capture session started");
    
    return ESP_OK;
}

esp_err_t storage_stop_session(void)
{
    if (!s_session_active) {
        return ESP_OK;
    }
    
    // First flush any remaining samples in batch buffer
    if (s_batch_count > 0) {
        ESP_LOGI(TAG, "[BATCH] Flushing remaining %d samples before session stop", s_batch_count);
        flush_batch_to_file();  // This acquires/releases SPI mutex internally
    }
    
    // Then acquire SPI for final file operations
    if (!spi_coordinator_acquire_sd(1500)) {
        ESP_LOGE(TAG, "Failed to acquire SPI for session stop");
        // Continue anyway to try to close the file
    } else {
        // Wait for pending LCD DMA transactions
        vTaskDelay(pdMS_TO_TICKS(SD_DMA_WAIT_MS));
    }
    
    storage_flush();  // fflush() the file descriptor
    close_current_file();
    
    // Release SPI
    spi_coordinator_release();
    
    s_session_active = false;
    ESP_LOGI(TAG, "⏹️  Data capture session stopped");
    
    return ESP_OK;
}

esp_err_t storage_write_sample(const sensor_sample_t *sample)
{
    if (!s_initialized || !s_session_active) {
        return ESP_ERR_INVALID_STATE;
    }
    
    if (sample == NULL || !sample->valid) {
        return ESP_ERR_INVALID_ARG;
    }
    
    // Add sample to batch buffer (no SPI access needed - just memory copy)
    s_batch_buffer[s_batch_count] = *sample;
    s_batch_count++;
    
    // Optional serial streaming (immediate)
    serial_stream_sample(sample);
    
    // Flush batch when full
    if (s_batch_count >= BATCH_SIZE) {
        return flush_batch_to_file();
    }
    
    return ESP_OK;
}

esp_err_t storage_write_inference_result(float score, bool impact)
{
    // Queue an INFERENCE sample into the batch buffer.
    // write_sample_csv() will update the cache when this entry is processed
    // during flush, so each IMU row gets the score valid at that instant.
    sensor_sample_t sample = {
        .timestamp_us     = esp_timer_get_time(),
        .type             = SENSOR_TYPE_INFERENCE,
        .valid            = true,
        .data.inference   = { .score = score, .impact = impact },
    };
    return storage_write_sample(&sample);
}

esp_err_t storage_flush(void)
{
    if (s_current_file != NULL) {
        fflush(s_current_file);
    }
    return ESP_OK;
}

esp_err_t storage_get_stats(storage_stats_t *stats)
{
    if (stats == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    memcpy(stats, &s_stats, sizeof(storage_stats_t));
    return ESP_OK;
}

bool storage_is_ready(void)
{
    return s_initialized && (s_sd_card != NULL);
}

esp_err_t storage_get_free_space(uint64_t *free_bytes_out)
{
    if (!s_initialized || free_bytes_out == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    
    FATFS *fs;
    DWORD fre_clust;
    
    if (f_getfree("0:", &fre_clust, &fs) != FR_OK) {
        return ESP_FAIL;
    }
    
    uint64_t free_sectors = fre_clust * fs->csize;
    *free_bytes_out = free_sectors * fs->ssize;
    
    return ESP_OK;
}
