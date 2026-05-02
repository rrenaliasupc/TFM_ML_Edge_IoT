/**
 * @file data_storage.h
 * @brief Data storage module for SD card and serial streaming
 * 
 * Handles data persistence to SD card (CSV/JSON formats) and
 * optional serial streaming for real-time monitoring
 */

#ifndef DATA_STORAGE_H
#define DATA_STORAGE_H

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
 * @brief Storage format options
 */
typedef enum {
    STORAGE_FORMAT_CSV,     ///< Comma-separated values
    STORAGE_FORMAT_JSON,    ///< JSON lines format (one object per line)
} storage_format_t;

/**
 * @brief Storage configuration
 */
typedef struct {
    // SD card configuration
    int sd_miso_pin;           ///< SD card MISO pin
    int sd_mosi_pin;           ///< SD card MOSI pin
    int sd_clk_pin;            ///< SD card CLK pin
    int sd_cs_pin;             ///< SD card CS pin
    uint32_t sd_freq_khz;      ///< SD card SPI frequency in kHz
    
    // File configuration
    storage_format_t format;   ///< Output file format
    char base_filename[64];    ///< Base filename (timestamp will be appended)
    uint32_t max_file_size_mb; ///< Maximum file size before creating new file (MB)
    bool enable_buffering;     ///< Enable write buffering for performance
    uint32_t buffer_size;      ///< Buffer size in bytes (if buffering enabled)
    
    // Serial streaming
    bool enable_serial_stream; ///< Enable real-time serial output
    bool serial_verbose;       ///< Print full sample details vs summary
} storage_config_t;

/**
 * @brief Storage statistics
 */
typedef struct {
    uint32_t imu_samples_written;       ///< Total IMU samples written
    uint32_t pressure_samples_written;  ///< Total pressure samples written
    uint32_t write_errors;              ///< Number of write errors
    uint32_t files_created;             ///< Number of data files created
    uint64_t bytes_written;             ///< Total bytes written to SD card
    char current_filename[80];          ///< Current active data file
} storage_stats_t;

// ========================================
// Default Configuration
// ========================================

/**
 * @brief Default storage configuration macro
 * 
 * SD card pins for ESP32-S3-Touch-LCD-2:
 * - MISO: GPIO 40
 * - MOSI: GPIO 38
 * - CLK:  GPIO 39
 * - CS:   GPIO 41
 */
#define STORAGE_DEFAULT_CONFIG() { \
    .sd_miso_pin = 40, \
    .sd_mosi_pin = 38, \
    .sd_clk_pin = 39, \
    .sd_cs_pin = 41, \
    .sd_freq_khz = 10000, \
    .format = STORAGE_FORMAT_CSV, \
    .base_filename = "garage_door", \
    .max_file_size_mb = 100, \
    .enable_buffering = true, \
    .buffer_size = 8192, \
    .enable_serial_stream = false, \
    .serial_verbose = false, \
}

// ========================================
// Public Functions
// ========================================

/**
 * @brief Initialize storage subsystem
 * 
 * Mounts SD card, creates data directory, and prepares for writing
 * 
 * @param config Storage configuration
 * @return ESP_OK on success
 */
esp_err_t storage_init(const storage_config_t *config);

/**
 * @brief Deinitialize storage subsystem
 * 
 * Flushes buffers, closes files, and unmounts SD card
 * 
 * @return ESP_OK on success
 */
esp_err_t storage_deinit(void);

/**
 * @brief Start new data capture session
 * 
 * Creates new data file with timestamp in name
 * 
 * @return ESP_OK on success
 */
esp_err_t storage_start_session(void);

/**
 * @brief Stop current data capture session
 * 
 * Flushes buffers and closes current data file
 * 
 * @return ESP_OK on success
 */
esp_err_t storage_stop_session(void);

/**
 * @brief Write sensor sample to storage
 * 
 * Writes sample to SD card (and optionally streams to serial)
 * Automatically handles buffering and file rotation
 * 
 * @param sample Sensor sample to write
 * @return ESP_OK on success
 */
esp_err_t storage_write_sample(const sensor_sample_t *sample);

/**
 * @brief Force flush write buffers to SD card
 * 
 * Call periodically or before critical operations to ensure data safety
 * 
 * @return ESP_OK on success
 */
esp_err_t storage_flush(void);

/**
 * @brief Get storage statistics
 * 
 * @param stats Pointer to statistics structure to fill
 * @return ESP_OK on success
 */
esp_err_t storage_get_stats(storage_stats_t *stats);

/**
 * @brief Check if SD card is mounted and ready
 * 
 * @return true if mounted, false otherwise
 */
bool storage_is_ready(void);

/**
 * @brief Get free space on SD card
 * 
 * @param free_bytes_out Pointer to store free space in bytes
 * @return ESP_OK on success
 */
esp_err_t storage_get_free_space(uint64_t *free_bytes_out);

/**
 * @brief Update the cached inference result
 *
 * Does NOT write to SD card directly. The cached values are appended to every
 * IMU row written by storage_write_sample(), same strategy as pressure cache.
 *
 * @param score    Sigmoid score from the model [0.0, 1.0]
 * @param impact   True if model classified the window as IMPACT
 * @return ESP_OK always
 */
esp_err_t storage_write_inference_result(float score, bool impact);

#ifdef __cplusplus
}
#endif

#endif // DATA_STORAGE_H
