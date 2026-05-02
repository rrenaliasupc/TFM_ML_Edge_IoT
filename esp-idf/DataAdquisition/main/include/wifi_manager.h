/**
 * @file wifi_manager.h
 * @brief WiFi connection and Edge Impulse upload manager
 * 
 * Handles WiFi connectivity and HTTP uploads to Edge Impulse
 * ingestion API with automatic retry and error handling
 */

#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <stdint.h>
#include "esp_err.h"
#include "common_types.h"

// ========================================
// Configuration
// ========================================

/**
 * @brief WiFi configuration
 */
typedef struct {
    char ssid[32];
    char password[64];
    uint8_t max_retry;
    
    // Edge Impulse settings
    bool enable_ei_upload;
    char ei_api_key[128];
    char ei_project_id[32];
    char ei_device_name[64];
    char ei_ingestion_url[256];
    
} wifi_config_t;

/**
 * @brief WiFi connection state
 */
typedef enum {
    WIFI_STATE_DISCONNECTED = 0,
    WIFI_STATE_CONNECTING,
    WIFI_STATE_CONNECTED,
    WIFI_STATE_ERROR,
} wifi_state_t;

// ========================================
// Function Prototypes
// ========================================

/**
 * @brief Initialize WiFi system
 * 
 * @param config WiFi configuration
 * @return esp_err_t ESP_OK on success
 */
esp_err_t wifi_manager_init(const wifi_config_t *config);

/**
 * @brief Deinitialize WiFi system
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t wifi_manager_deinit(void);

/**
 * @brief Connect to WiFi network
 * 
 * Blocking call that waits for connection or timeout
 * 
 * @param timeout_ms Timeout in milliseconds
 * @return esp_err_t ESP_OK on success
 */
esp_err_t wifi_manager_connect(uint32_t timeout_ms);

/**
 * @brief Disconnect from WiFi
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t wifi_manager_disconnect(void);

/**
 * @brief Get current WiFi state
 * 
 * @return wifi_state_t Current state
 */
wifi_state_t wifi_manager_get_state(void);

/**
 * @brief Check if connected to WiFi
 * 
 * @return true if connected, false otherwise
 */
bool wifi_manager_is_connected(void);

/**
 * @brief Upload session data to Edge Impulse
 * 
 * Uploads a completed session file to Edge Impulse ingestion API
 * 
 * @param session_metadata Session metadata
 * @param data_buffer Pointer to data buffer (CSV or JSON)
 * @param data_length Length of data in bytes
 * @return esp_err_t ESP_OK on success
 */
esp_err_t wifi_manager_upload_to_ei(
    const session_metadata_t *session_metadata,
    const uint8_t *data_buffer,
    size_t data_length
);

/**
 * @brief Upload session file from SD card to Edge Impulse
 * 
 * Reads session file and uploads it
 * 
 * @param session_filename Full path to session file
 * @param label Label for the data in Edge Impulse
 * @return esp_err_t ESP_OK on success
 */
esp_err_t wifi_manager_upload_file_to_ei(
    const char *session_filename,
    const char *label
);

/**
 * @brief Start streaming data to Edge Impulse (live mode)
 * 
 * Begins real-time streaming session
 * 
 * @param label Label for streaming data
 * @return esp_err_t ESP_OK on success
 */
esp_err_t wifi_manager_start_ei_stream(const char *label);

/**
 * @brief Send sample during streaming
 * 
 * @param sample Sensor sample to send
 * @return esp_err_t ESP_OK on success
 */
esp_err_t wifi_manager_stream_sample(const sensor_sample_t *sample);

/**
 * @brief Stop streaming session
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t wifi_manager_stop_ei_stream(void);

/**
 * @brief Get WiFi RSSI (signal strength)
 * 
 * @param rssi Pointer to store RSSI value (dBm)
 * @return esp_err_t ESP_OK on success
 */
esp_err_t wifi_manager_get_rssi(int8_t *rssi);

#endif // WIFI_MANAGER_H
