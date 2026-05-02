/**
 * @file main_calibration.c
 * @brief Calibration Mode Implementation
 * 
 * Sensor testing and calibration procedures for:
 * - QMI8658C IMU (accelerometer + gyroscope)
 * - HX711 Load Cell
 */

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nvs_flash.h"

#include "imu_qmi8658.h"
#include "hx711_pressure.h"
#include "main_common.h"

static const char *TAG = "MAIN_C";

void calibration_main(void)
{
    esp_err_t ret;
    
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "CALIBRATION MODE - Sensor Test & Setup");
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "ESP-IDF Version: %s", esp_get_idf_version());
    ESP_LOGI(TAG, "");
    
    // Initialize NVS
    ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    
    // ========================================
    // Test 1: QMI8658C IMU Initialization
    // ========================================
    
    ESP_LOGI(TAG, "Test 1: Initializing QMI8658C IMU...");
    
    qmi8658_config_t imu_config = {
        .i2c_port = I2C_NUM_0,
        .sda_pin = IMU_SDA_PIN,
        .scl_pin = IMU_SCL_PIN,
        .i2c_freq_hz = IMU_I2C_FREQ,
        .i2c_address = IMU_I2C_ADDR,
        .accel_range = QMI8658_ACCEL_RANGE_8G,
        .gyro_range = QMI8658_GYRO_RANGE_1024DPS,
        .accel_odr = QMI8658_ODR_125HZ,
        .gyro_odr = QMI8658_ODR_125HZ,
    };
    
    ret = qmi8658_init(&imu_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "❌ IMU initialization FAILED: %s", esp_err_to_name(ret));
        ESP_LOGE(TAG, "Check I2C connections:");
        ESP_LOGE(TAG, "  - SDA: GPIO %d", IMU_SDA_PIN);
        ESP_LOGE(TAG, "  - SCL: GPIO %d", IMU_SCL_PIN);
        ESP_LOGE(TAG, "  - I2C Address: 0x%02X", IMU_I2C_ADDR);
    } else {
        ESP_LOGI(TAG, "✅ IMU initialized successfully");
    }
    
    vTaskDelay(pdMS_TO_TICKS(500));
    
    // ========================================
    // Test 2: IMU Self-Test
    // ========================================
    
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Test 2: Running IMU self-test...");
        ret = qmi8658_self_test();
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "✅ IMU self-test PASSED");
        } else {
            ESP_LOGW(TAG, "⚠️  IMU self-test FAILED");
        }
    }
    
    vTaskDelay(pdMS_TO_TICKS(500));
    
    // ========================================
    // Test 3: IMU Temperature Reading
    // ========================================
    
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Test 3: Reading IMU temperature...");
        float temp;
        ret = qmi8658_read_temperature(&temp);
        if (ret == ESP_OK) {
            ESP_LOGI(TAG, "✅ Temperature: %.2f °C", temp);
        } else {
            ESP_LOGE(TAG, "❌ Failed to read temperature");
        }
    }
    
    vTaskDelay(pdMS_TO_TICKS(500));
    
    // ========================================
    // Test 4: HX711 Initialization
    // ========================================
    
    ESP_LOGI(TAG, "Test 4: Initializing HX711 pressure sensor...");
    
    hx711_config_t hx711_config = {
        .dout_pin = HX711_DOUT_PIN,
        .sck_pin = HX711_SCK_PIN,
        .gain = HX711_GAIN_128,
        .offset = 0,
        .scale = 21610.46f,  // From Arduino calibration (was in grams, *1000 for kg)
        .enable_impact_detection = true,
        .impact_threshold_kg = 1.0f,
        .impact_debounce_ms = 100,
    };
    
    ret = hx711_init(&hx711_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "❌ HX711 initialization FAILED: %s", esp_err_to_name(ret));
        ESP_LOGE(TAG, "Check connections:");
        ESP_LOGE(TAG, "  - DOUT: GPIO %d", HX711_DOUT_PIN);
        ESP_LOGE(TAG, "  - SCK:  GPIO %d", HX711_SCK_PIN);
    } else {
        ESP_LOGI(TAG, "✅ HX711 initialized successfully");
    }
    
    vTaskDelay(pdMS_TO_TICKS(500));
    
    // ========================================
    // Test 5: HX711 Calibration
    // ========================================
    
    if (ret == ESP_OK) {
        ESP_LOGI(TAG, "Test 5: HX711 Calibration...");
        
        // Wait for sensor to stabilize
        ESP_LOGI(TAG, "Waiting 2 seconds for sensor to stabilize...");
        vTaskDelay(pdMS_TO_TICKS(2000));
        
        if (!hx711_is_ready()) {
            ESP_LOGE(TAG, "❌ HX711 not ready - check wiring");
        } else {
            ESP_LOGI(TAG, "");
            ESP_LOGI(TAG, "📏 CALIBRATION SEQUENCE");
            ESP_LOGI(TAG, "=======================");
            ESP_LOGI(TAG, "");
            ESP_LOGI(TAG, "Step 1: TARE (Zero calibration)");
            ESP_LOGI(TAG, "   Remove ALL weight from sensor");
            ESP_LOGI(TAG, "   Starting in 5 seconds...");
            vTaskDelay(pdMS_TO_TICKS(5000));
            
            ESP_LOGI(TAG, "   Performing tare with 10 samples...");
            ret = hx711_tare(10);
            if (ret == ESP_OK) {
                ESP_LOGI(TAG, "   ✅ Tare complete!");
            } else {
                ESP_LOGE(TAG, "   ❌ Tare failed: %s", esp_err_to_name(ret));
            }
            
            vTaskDelay(pdMS_TO_TICKS(2000));
            
            ESP_LOGI(TAG, "");
            ESP_LOGI(TAG, "Step 2: CALIBRATION (optional - comment out if using Arduino scale)");
            ESP_LOGI(TAG, "   Place a known weight on the sensor");
            ESP_LOGI(TAG, "   Default: Using Arduino scale factor (21.61046)");
            ESP_LOGI(TAG, "   To calibrate with known weight, uncomment code below");
            ESP_LOGI(TAG, "");
            
            // Uncomment and modify these lines to calibrate with a known weight:
            /*
            ESP_LOGI(TAG, "   Place 10.000 kg weight and wait...");
            vTaskDelay(pdMS_TO_TICKS(5000));
            ESP_LOGI(TAG, "   Calibrating with 10 samples...");
            ret = hx711_calibrate(10.000f, 10);  // Change weight value as needed
            if (ret == ESP_OK) {
                ESP_LOGI(TAG, "   ✅ Calibration complete!");
            } else {
                ESP_LOGE(TAG, "   ❌ Calibration failed: %s", esp_err_to_name(ret));
            }
            */
            
            ESP_LOGI(TAG, "");
            ESP_LOGI(TAG, "📊 Reading zero state (should be ~0 kg)...");
            vTaskDelay(pdMS_TO_TICKS(1000));
            
            for (int i = 0; i < 5; i++) {
                pressure_data_t test_data;
                if (hx711_read_data(&test_data) == ESP_OK) {
                    ESP_LOGI(TAG, "   Sample %d: %.3f kg (raw: %ld)", 
                             i + 1, test_data.value_kg, test_data.raw_value);
                }
                vTaskDelay(pdMS_TO_TICKS(200));
            }
            
            ESP_LOGI(TAG, "");
            ESP_LOGI(TAG, "✅ Calibration sequence complete!");
            ESP_LOGI(TAG, "");
            
            // Print calibration values for copying to configuration
            float current_scale;
            int32_t current_offset;
            hx711_get_scale(&current_scale);
            hx711_get_offset(&current_offset);
            
            ESP_LOGI(TAG, "╔════════════════════════════════════════════════════════════╗");
            ESP_LOGI(TAG, "║         📋 CALIBRATION VALUES FOR THIS LOAD CELL           ║");
            ESP_LOGI(TAG, "╠════════════════════════════════════════════════════════════╣");
            ESP_LOGI(TAG, "║                                                            ║");
            ESP_LOGI(TAG, "║  OFFSET:       %10ld                               ║", current_offset);
            ESP_LOGI(TAG, "║  SCALE FACTOR: %14.6f                          ║", current_scale);
            ESP_LOGI(TAG, "║                                                            ║");
            ESP_LOGI(TAG, "╠════════════════════════════════════════════════════════════╣");
            ESP_LOGI(TAG, "║  Copy these values to:                                     ║");
            ESP_LOGI(TAG, "║                                                            ║");
            ESP_LOGI(TAG, "║  1️⃣  main/Kconfig.projbuild (line ~145):                   ║");
            ESP_LOGI(TAG, "║     config HX711_SCALE_FACTOR                              ║");
            ESP_LOGI(TAG, "║         string \"HX711 Scale Factor\"                        ║");
            ESP_LOGI(TAG, "║         default \"%.6f\"  ← UPDATE THIS                 ║", current_scale);
            ESP_LOGI(TAG, "║                                                            ║");
            ESP_LOGI(TAG, "║  2️⃣  main/main.c (line ~122):                              ║");
            ESP_LOGI(TAG, "║     hx711_config_t hx711_config = {                        ║");
            ESP_LOGI(TAG, "║         .offset = %ld,  ← UPDATE THIS                 ║", current_offset);
            ESP_LOGI(TAG, "║         .scale = %.6ff,  ← UPDATE THIS                ║", current_scale);
            ESP_LOGI(TAG, "║                                                            ║");
            ESP_LOGI(TAG, "╚════════════════════════════════════════════════════════════╝");
            ESP_LOGI(TAG, "");
            ESP_LOGI(TAG, "ℹ️  Impact threshold: %.2f kg", 1.0f);
        }
    }
    
    vTaskDelay(pdMS_TO_TICKS(1000));
    
    // ========================================
    // Test 6: Continuous Data Reading
    // ========================================
    
    ESP_LOGI(TAG, "");
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "Starting continuous sensor reading...");
    ESP_LOGI(TAG, "Press Ctrl+] to stop");
    ESP_LOGI(TAG, "========================================");
    ESP_LOGI(TAG, "");
    
    // Print CSV header
    printf("timestamp_ms,accel_x,accel_y,accel_z,gyro_x,gyro_y,gyro_z,pressure_raw,pressure_kg,impact\n");
    
    uint32_t sample_count = 0;
    
    while (1) {
        uint32_t timestamp_ms = xTaskGetTickCount() * portTICK_PERIOD_MS;
        
        // Read IMU data
        imu_data_t imu_data;
        esp_err_t imu_ret = qmi8658_read_data(&imu_data);
        
        // Read pressure data
        pressure_data_t pressure_data;
        esp_err_t hx711_ret = hx711_read_data(&pressure_data);
        
        // Print CSV format (only if both sensors read successfully)
        if (imu_ret == ESP_OK && hx711_ret == ESP_OK) {
            printf("%lu,%.4f,%.4f,%.4f,%.4f,%.4f,%.4f,%ld,%.3f,%d\n",
                   timestamp_ms,
                   imu_data.accel_x,
                   imu_data.accel_y,
                   imu_data.accel_z,
                   imu_data.gyro_x,
                   imu_data.gyro_y,
                   imu_data.gyro_z,
                   pressure_data.raw_value,
                   pressure_data.value_kg,
                   pressure_data.impact_detected ? 1 : 0
            );
        } else {
            // Log errors but don't crash
            if (imu_ret != ESP_OK) {
                ESP_LOGW(TAG, "IMU read failed: %s", esp_err_to_name(imu_ret));
            }
            if (hx711_ret != ESP_OK) {
                ESP_LOGW(TAG, "HX711 read failed: %s", esp_err_to_name(hx711_ret));
            }
        }
        
        sample_count++;
        
        // Every 100 samples (~10 seconds @ 10Hz), print status
        if (sample_count % 100 == 0) {
            ESP_LOGI(TAG, "Samples collected: %lu", sample_count);
            
            if (imu_ret == ESP_OK) {
                ESP_LOGI(TAG, "  IMU: Accel=(%.2f, %.2f, %.2f) m/s², Gyro=(%.2f, %.2f, %.2f) deg/s",
                         imu_data.accel_x, imu_data.accel_y, imu_data.accel_z,
                         imu_data.gyro_x, imu_data.gyro_y, imu_data.gyro_z);
            } else {
                ESP_LOGE(TAG, "  IMU: Read error");
            }
            
            if (hx711_ret == ESP_OK) {
                ESP_LOGI(TAG, "  HX711: %.3f kg (raw: %ld) %s",
                         pressure_data.value_kg,
                         pressure_data.raw_value,
                         pressure_data.impact_detected ? "⚠️ IMPACT!" : "");
            } else {
                ESP_LOGE(TAG, "  HX711: Read error");
            }
        }
        
        // Sample at ~10 Hz (100ms period) to match HX711 max rate
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
