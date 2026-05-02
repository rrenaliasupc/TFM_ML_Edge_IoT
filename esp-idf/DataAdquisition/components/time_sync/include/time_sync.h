/**
 * @file time_sync.h
 * @brief NTP time synchronization module
 * 
 * Provides WiFi connection and NTP time synchronization
 */

#ifndef TIME_SYNC_H
#define TIME_SYNC_H

#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize WiFi connection for time sync
 * 
 * Connects to WiFi using credentials from menuconfig
 * 
 * @return ESP_OK on success, ESP_FAIL or ESP_ERR_TIMEOUT on failure
 */
esp_err_t time_sync_init_wifi(void);

/**
 * @brief Synchronize system time via NTP
 * 
 * Uses SNTP to get current time from NTP servers
 * Must be called after time_sync_init_wifi()
 * 
 * @param timeout_sec Timeout in seconds to wait for sync
 * @return ESP_OK on success, ESP_ERR_TIMEOUT if sync fails
 */
esp_err_t time_sync_ntp(uint32_t timeout_sec);

/**
 * @brief Disconnect WiFi to save power
 * 
 * Call after time sync is complete if WiFi not needed
 * 
 * @return ESP_OK on success
 */
esp_err_t time_sync_disconnect_wifi(void);

/**
 * @brief Check if system time is set
 * 
 * @return true if time appears to be synchronized (year > 2020)
 */
bool time_sync_is_set(void);

/**
 * @brief Get current time as formatted string
 * 
 * @param buffer Output buffer for time string
 * @param buffer_size Size of output buffer
 */
void time_sync_get_current_time(char *buffer, size_t buffer_size);

#ifdef __cplusplus
}
#endif

#endif // TIME_SYNC_H
