/**
 * @file imu_qmi8658.c
 * @brief QMI8658C IMU driver implementation for ESP32-S3
 * 
 * I2C-based driver for QMI8658C 6-axis IMU
 * Uses legacy I2C driver for compatibility with LCD touch driver
 */

#include <string.h>
#include <math.h>
#include "esp_log.h"
#include "driver/i2c.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "imu_qmi8658.h"

static const char *TAG = "QMI8658";

// ========================================
// Private Variables
// ========================================

static i2c_port_t s_i2c_port = I2C_NUM_0;
static uint8_t s_i2c_address = QMI8658_I2C_ADDR_DEFAULT;
static bool s_initialized = false;
static bool s_i2c_owned = false;  // Track if we own the I2C bus

// Scale factors for conversion
static float s_accel_scale = 1.0f;
static float s_gyro_scale = 1.0f;

// Calibration data
static float s_accel_bias[3] = {0};
static float s_gyro_bias[3] = {0};

// ========================================
// QMI8658C Register Map
// ========================================

#define QMI8658_REG_WHO_AM_I        0x00
#define QMI8658_REG_REVISION_ID     0x01
#define QMI8658_REG_CTRL1           0x02
#define QMI8658_REG_CTRL2           0x03
#define QMI8658_REG_CTRL3           0x04
#define QMI8658_REG_CTRL4           0x05
#define QMI8658_REG_CTRL5           0x06
#define QMI8658_REG_CTRL6           0x07
#define QMI8658_REG_CTRL7           0x08
#define QMI8658_REG_CTRL8           0x09
#define QMI8658_REG_CTRL9           0x0A

#define QMI8658_REG_STATUSINT       0x2D
#define QMI8658_REG_STATUS0         0x2E
#define QMI8658_REG_STATUS1         0x2F

#define QMI8658_REG_TEMP_L          0x33
#define QMI8658_REG_TEMP_H          0x34

#define QMI8658_REG_AX_L            0x35
#define QMI8658_REG_AX_H            0x36
#define QMI8658_REG_AY_L            0x37
#define QMI8658_REG_AY_H            0x38
#define QMI8658_REG_AZ_L            0x39
#define QMI8658_REG_AZ_H            0x3A

#define QMI8658_REG_GX_L            0x3B
#define QMI8658_REG_GX_H            0x3C
#define QMI8658_REG_GY_L            0x3D
#define QMI8658_REG_GY_H            0x3E
#define QMI8658_REG_GZ_L            0x3F
#define QMI8658_REG_GZ_H            0x40

#define QMI8658_REG_RESET           0x60

// Expected WHO_AM_I value
#define QMI8658_CHIP_ID             0x05

// Control register bits
#define QMI8658_CTRL7_DISABLE_ALL   0x00
#define QMI8658_CTRL7_ACC_ENABLE    0x01
#define QMI8658_CTRL7_GYR_ENABLE    0x02
#define QMI8658_CTRL7_MAG_ENABLE    0x04

// ========================================
// Private Function Prototypes
// ========================================

static esp_err_t qmi8658_write_reg(uint8_t reg, uint8_t value);
static esp_err_t qmi8658_read_reg(uint8_t reg, uint8_t *value);
static esp_err_t qmi8658_read_bytes(uint8_t reg, uint8_t *data, size_t len);
static void qmi8658_calculate_scale_factors(qmi8658_accel_range_t accel_range, 
                                            qmi8658_gyro_range_t gyro_range);
static esp_err_t qmi8658_init_sensor(const qmi8658_config_t *config);

// ========================================
// I2C Communication Functions
// ========================================

/**
 * @brief Write single byte to register
 */
static esp_err_t qmi8658_write_reg(uint8_t reg, uint8_t value)
{
    uint8_t write_buf[2] = {reg, value};
    
    esp_err_t ret = i2c_master_write_to_device(s_i2c_port, s_i2c_address, 
                                               write_buf, sizeof(write_buf), 
                                               pdMS_TO_TICKS(100));
    
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to write register 0x%02X: %s", reg, esp_err_to_name(ret));
    }
    
    return ret;
}

/**
 * @brief Read single byte from register
 */
static esp_err_t qmi8658_read_reg(uint8_t reg, uint8_t *value)
{
    esp_err_t ret = i2c_master_write_read_device(s_i2c_port, s_i2c_address, 
                                                 &reg, 1, value, 1, 
                                                 pdMS_TO_TICKS(100));
    
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read register 0x%02X: %s", reg, esp_err_to_name(ret));
    }
    
    return ret;
}

/**
 * @brief Read multiple bytes from register
 */
static esp_err_t qmi8658_read_bytes(uint8_t reg, uint8_t *data, size_t len)
{
    esp_err_t ret = i2c_master_write_read_device(s_i2c_port, s_i2c_address, 
                                                 &reg, 1, data, len, 
                                                 pdMS_TO_TICKS(100));
    
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read %d bytes from register 0x%02X: %s", 
                 len, reg, esp_err_to_name(ret));
    }
    
    return ret;
}

// ========================================
// Scale Factor Calculation
// ========================================

static void qmi8658_calculate_scale_factors(qmi8658_accel_range_t accel_range, 
                                            qmi8658_gyro_range_t gyro_range)
{
    // Accelerometer scale factor (LSB to m/s^2)
    // QMI8658 uses 16-bit signed values
    const float accel_ranges[] = {2.0f, 4.0f, 8.0f, 16.0f};
    if (accel_range < 4) {
        s_accel_scale = (accel_ranges[accel_range] * 9.80665f) / 32768.0f;
    }
    
    // Gyroscope scale factor (LSB to deg/s)
    const float gyro_ranges[] = {16.0f, 32.0f, 64.0f, 128.0f, 256.0f, 512.0f, 1024.0f, 2048.0f};
    if (gyro_range < 8) {
        s_gyro_scale = gyro_ranges[gyro_range] / 32768.0f;
    }
    
    ESP_LOGI(TAG, "Scale factors - Accel: %.6f m/s^2/LSB, Gyro: %.6f deg/s/LSB", 
             s_accel_scale, s_gyro_scale);
}

// ========================================
// Public Functions
// ========================================

esp_err_t qmi8658_init(const qmi8658_config_t *config)
{
    if (config == NULL) {
        ESP_LOGE(TAG, "Config is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    ESP_LOGI(TAG, "Initializing QMI8658C IMU...");
    
    // Configure and install I2C master bus
    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = config->sda_pin,
        .scl_io_num = config->scl_pin,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = config->i2c_freq_hz,
    };
    
    ESP_ERROR_CHECK(i2c_param_config(config->i2c_port, &conf));
    ESP_ERROR_CHECK(i2c_driver_install(config->i2c_port, conf.mode, 0, 0, 0));
    
    s_i2c_port = config->i2c_port;
    s_i2c_address = config->i2c_address;
    s_i2c_owned = true;  // We created the I2C bus
    
    // Continue with sensor initialization
    return qmi8658_init_sensor(config);
}

esp_err_t qmi8658_init_from_existing_bus(i2c_port_t i2c_port, uint8_t i2c_address,
                                         qmi8658_accel_range_t accel_range,
                                         qmi8658_gyro_range_t gyro_range,
                                         qmi8658_odr_t accel_odr,
                                         qmi8658_odr_t gyro_odr)
{
    ESP_LOGI(TAG, "Initializing QMI8658C from existing I2C bus...");
    
    s_i2c_port = i2c_port;
    s_i2c_address = i2c_address;
    s_i2c_owned = false;  // We don't own the I2C bus
    
    // Create temporary config for sensor init
    qmi8658_config_t config = {
        .accel_range = accel_range,
        .gyro_range = gyro_range,
        .accel_odr = accel_odr,
        .gyro_odr = gyro_odr,
    };
    
    return qmi8658_init_sensor(&config);
}

static esp_err_t qmi8658_init_sensor(const qmi8658_config_t *config)
{
    // Small delay for sensor power-up
    vTaskDelay(pdMS_TO_TICKS(50));
    
    // Verify WHO_AM_I
    uint8_t chip_id;
    ESP_ERROR_CHECK(qmi8658_read_reg(QMI8658_REG_WHO_AM_I, &chip_id));
    
    if (chip_id != QMI8658_CHIP_ID) {
        ESP_LOGE(TAG, "Invalid chip ID: 0x%02X (expected 0x%02X)", chip_id, QMI8658_CHIP_ID);
        return ESP_ERR_NOT_FOUND;
    }
    
    ESP_LOGI(TAG, "QMI8658C detected, Chip ID: 0x%02X", chip_id);
    
    // Software reset
    ESP_LOGI(TAG, "Performing software reset...");
    ESP_ERROR_CHECK(qmi8658_write_reg(QMI8658_REG_RESET, 0xB0));
    vTaskDelay(pdMS_TO_TICKS(20));
    
    // CRITICAL: Enable auto-increment for multi-byte I2C reads
    // Without this, reading multiple bytes returns the same register value repeatedly
    ESP_LOGI(TAG, "Enabling register auto-increment...");
    ESP_ERROR_CHECK(qmi8658_write_reg(QMI8658_REG_CTRL1, 0x40));  // Bit 6 = auto-increment enable
    vTaskDelay(pdMS_TO_TICKS(10));
    
    // Disable all sensors first
    ESP_ERROR_CHECK(qmi8658_write_reg(QMI8658_REG_CTRL7, QMI8658_CTRL7_DISABLE_ALL));
    vTaskDelay(pdMS_TO_TICKS(10));
    
    // Configure accelerometer
    // CTRL2: Accel range and ODR
    uint8_t ctrl2 = (config->accel_range << 4) | config->accel_odr;
    ESP_ERROR_CHECK(qmi8658_write_reg(QMI8658_REG_CTRL2, ctrl2));
    
    // Configure gyroscope
    // CTRL3: Gyro range and ODR
    uint8_t ctrl3 = (config->gyro_range << 4) | config->gyro_odr;
    ESP_ERROR_CHECK(qmi8658_write_reg(QMI8658_REG_CTRL3, ctrl3));
    
    // Enable accelerometer and gyroscope
    ESP_ERROR_CHECK(qmi8658_write_reg(QMI8658_REG_CTRL7, 
                                      QMI8658_CTRL7_ACC_ENABLE | QMI8658_CTRL7_GYR_ENABLE));
    
    vTaskDelay(pdMS_TO_TICKS(50));
    
    // Calculate scale factors
    qmi8658_calculate_scale_factors(config->accel_range, config->gyro_range);
    
    s_initialized = true;
    ESP_LOGI(TAG, "QMI8658C initialized successfully");
    
    return ESP_OK;
}

esp_err_t qmi8658_deinit(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    // Disable all sensors
    qmi8658_write_reg(QMI8658_REG_CTRL7, QMI8658_CTRL7_DISABLE_ALL);
    
    // Only delete I2C bus if we own it
    esp_err_t ret = ESP_OK;
    if (s_i2c_owned) {
        ret = i2c_driver_delete(s_i2c_port);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to delete I2C driver: %s", esp_err_to_name(ret));
        }
    }
    
    s_initialized = false;
    ESP_LOGI(TAG, "QMI8658C deinitialized");
    
    return ret;
}

esp_err_t qmi8658_read_data(imu_data_t *imu_data)
{
    if (!s_initialized || imu_data == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    
    // Read accelerometer data (6 bytes)
    uint8_t accel_data[6];
    esp_err_t ret = qmi8658_read_bytes(QMI8658_REG_AX_L, accel_data, 6);
    if (ret != ESP_OK) {
        return ret;
    }
    
    // Read gyroscope data (6 bytes)
    uint8_t gyro_data[6];
    ret = qmi8658_read_bytes(QMI8658_REG_GX_L, gyro_data, 6);
    if (ret != ESP_OK) {
        return ret;
    }
    
    // Convert accelerometer data (little-endian)
    int16_t accel_raw[3];
    accel_raw[0] = (int16_t)(accel_data[0] | (accel_data[1] << 8));
    accel_raw[1] = (int16_t)(accel_data[2] | (accel_data[3] << 8));
    accel_raw[2] = (int16_t)(accel_data[4] | (accel_data[5] << 8));
    
    // Convert gyroscope data (little-endian)
    int16_t gyro_raw[3];
    gyro_raw[0] = (int16_t)(gyro_data[0] | (gyro_data[1] << 8));
    gyro_raw[1] = (int16_t)(gyro_data[2] | (gyro_data[3] << 8));
    gyro_raw[2] = (int16_t)(gyro_data[4] | (gyro_data[5] << 8));
    
    // Debug: Print raw values (comment out after testing)
    /*
    ESP_LOGI(TAG, "Raw Accel: %d, %d, %d | Raw Gyro: %d, %d, %d",
             accel_raw[0], accel_raw[1], accel_raw[2],
             gyro_raw[0], gyro_raw[1], gyro_raw[2]);
    */
    
    // Apply scale factors and calibration
    imu_data->accel_x = (accel_raw[0] * s_accel_scale) - s_accel_bias[0];
    imu_data->accel_y = (accel_raw[1] * s_accel_scale) - s_accel_bias[1];
    imu_data->accel_z = (accel_raw[2] * s_accel_scale) - s_accel_bias[2];
    
    imu_data->gyro_x = (gyro_raw[0] * s_gyro_scale) - s_gyro_bias[0];
    imu_data->gyro_y = (gyro_raw[1] * s_gyro_scale) - s_gyro_bias[1];
    imu_data->gyro_z = (gyro_raw[2] * s_gyro_scale) - s_gyro_bias[2];
    
    return ESP_OK;
}

esp_err_t qmi8658_read_accel(float accel[3])
{
    if (!s_initialized || accel == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    
    imu_data_t data;
    ESP_ERROR_CHECK(qmi8658_read_data(&data));
    
    accel[0] = data.accel_x;
    accel[1] = data.accel_y;
    accel[2] = data.accel_z;
    
    return ESP_OK;
}

esp_err_t qmi8658_read_gyro(float gyro[3])
{
    if (!s_initialized || gyro == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    
    imu_data_t data;
    ESP_ERROR_CHECK(qmi8658_read_data(&data));
    
    gyro[0] = data.gyro_x;
    gyro[1] = data.gyro_y;
    gyro[2] = data.gyro_z;
    
    return ESP_OK;
}

esp_err_t qmi8658_read_temperature(float *temp_celsius)
{
    if (!s_initialized || temp_celsius == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    
    uint8_t temp_data[2];
    ESP_ERROR_CHECK(qmi8658_read_bytes(QMI8658_REG_TEMP_L, temp_data, 2));
    
    int16_t temp_raw = (int16_t)((temp_data[1] << 8) | temp_data[0]);
    
    // Temperature conversion formula from datasheet
    *temp_celsius = (float)temp_raw / 256.0f;
    
    return ESP_OK;
}

esp_err_t qmi8658_self_test(void)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "Performing self-test...");
    
    // Read some samples to verify sensor is responsive
    imu_data_t data;
    for (int i = 0; i < 10; i++) {
        esp_err_t ret = qmi8658_read_data(&data);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Self-test failed: cannot read data");
            return ESP_FAIL;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    
    // Check if data is reasonable (not all zeros or saturated)
    float accel_magnitude = sqrtf(data.accel_x * data.accel_x + 
                                  data.accel_y * data.accel_y + 
                                  data.accel_z * data.accel_z);
    
    if (accel_magnitude < 5.0f || accel_magnitude > 15.0f) {
        ESP_LOGW(TAG, "Self-test warning: Unusual acceleration magnitude: %.2f m/s^2", 
                 accel_magnitude);
    }
    
    ESP_LOGI(TAG, "Self-test passed");
    return ESP_OK;
}

// ========================================
// Calibration Functions (adapted from FastIMU)
// ========================================

/**
 * @brief Calibrate accelerometer and gyroscope (keep IMU stationary)
 * 
 * This function assumes the IMU is level and stationary
 * Similar to FastIMU's calibrateAccelGyro()
 * 
 * @param num_samples Number of samples to average (default: 1000)
 * @return esp_err_t ESP_OK on success
 */
esp_err_t qmi8658_calibrate_accel_gyro(uint16_t num_samples)
{
    if (!s_initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    
    ESP_LOGI(TAG, "Starting accel/gyro calibration (keep IMU level and stationary)");
    ESP_LOGI(TAG, "Collecting %d samples...", num_samples);
    
    float accel_sum[3] = {0};
    float gyro_sum[3] = {0};
    
    for (uint16_t i = 0; i < num_samples; i++) {
        imu_data_t data;
        
        // Read without calibration applied
        uint8_t raw_data[12];
        qmi8658_read_bytes(QMI8658_REG_AX_L, raw_data, sizeof(raw_data));
        
        int16_t accel_raw[3];
        accel_raw[0] = (int16_t)((raw_data[1] << 8) | raw_data[0]);
        accel_raw[1] = (int16_t)((raw_data[3] << 8) | raw_data[2]);
        accel_raw[2] = (int16_t)((raw_data[5] << 8) | raw_data[4]);
        
        int16_t gyro_raw[3];
        gyro_raw[0] = (int16_t)((raw_data[7] << 8) | raw_data[6]);
        gyro_raw[1] = (int16_t)((raw_data[9] << 8) | raw_data[8]);
        gyro_raw[2] = (int16_t)((raw_data[11] << 8) | raw_data[10]);
        
        accel_sum[0] += accel_raw[0] * s_accel_scale;
        accel_sum[1] += accel_raw[1] * s_accel_scale;
        accel_sum[2] += accel_raw[2] * s_accel_scale;
        
        gyro_sum[0] += gyro_raw[0] * s_gyro_scale;
        gyro_sum[1] += gyro_raw[1] * s_gyro_scale;
        gyro_sum[2] += gyro_raw[2] * s_gyro_scale;
        
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    
    // Calculate biases
    // For accelerometer, Z-axis should read +1g, so bias is (measured - 9.80665)
    s_accel_bias[0] = accel_sum[0] / num_samples;
    s_accel_bias[1] = accel_sum[1] / num_samples;
    s_accel_bias[2] = (accel_sum[2] / num_samples) - 9.80665f;
    
    // For gyroscope, all axes should read 0
    s_gyro_bias[0] = gyro_sum[0] / num_samples;
    s_gyro_bias[1] = gyro_sum[1] / num_samples;
    s_gyro_bias[2] = gyro_sum[2] / num_samples;
    
    ESP_LOGI(TAG, "Calibration complete:");
    ESP_LOGI(TAG, "  Accel bias (m/s^2): X=%.4f, Y=%.4f, Z=%.4f", 
             s_accel_bias[0], s_accel_bias[1], s_accel_bias[2]);
    ESP_LOGI(TAG, "  Gyro bias (deg/s):  X=%.4f, Y=%.4f, Z=%.4f", 
             s_gyro_bias[0], s_gyro_bias[1], s_gyro_bias[2]);
    
    return ESP_OK;
}

/**
 * @brief Set calibration values manually
 */
esp_err_t qmi8658_set_calibration(const float accel_bias[3], const float gyro_bias[3])
{
    if (accel_bias != NULL) {
        memcpy(s_accel_bias, accel_bias, sizeof(s_accel_bias));
    }
    
    if (gyro_bias != NULL) {
        memcpy(s_gyro_bias, gyro_bias, sizeof(s_gyro_bias));
    }
    
    ESP_LOGI(TAG, "Calibration values updated");
    return ESP_OK;
}

/**
 * @brief Get current calibration values
 */
esp_err_t qmi8658_get_calibration(float accel_bias[3], float gyro_bias[3])
{
    if (accel_bias != NULL) {
        memcpy(accel_bias, s_accel_bias, sizeof(s_accel_bias));
    }
    
    if (gyro_bias != NULL) {
        memcpy(gyro_bias, s_gyro_bias, sizeof(s_gyro_bias));
    }
    
    return ESP_OK;
}
