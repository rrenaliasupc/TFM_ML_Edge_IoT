/**
 * @file imu_qmi8658.h
 * @brief QMI8658C IMU driver for ESP32-S3
 * 
 * Driver for QMI8658C 6-axis IMU (accelerometer + gyroscope)
 * Communication via I2C interface
 */

#ifndef IMU_QMI8658_H
#define IMU_QMI8658_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"
#include "driver/i2c.h"

// ========================================
// Data Types
// ========================================

/**
 * @brief IMU sensor data structure
 * Contains 3-axis accelerometer and gyroscope readings
 */
typedef struct {
    float accel_x;      ///< Acceleration X-axis (m/s^2)
    float accel_y;      ///< Acceleration Y-axis (m/s^2)
    float accel_z;      ///< Acceleration Z-axis (m/s^2)
    float gyro_x;       ///< Gyroscope X-axis (deg/s)
    float gyro_y;       ///< Gyroscope Y-axis (deg/s)
    float gyro_z;       ///< Gyroscope Z-axis (deg/s)
} imu_data_t;

// ========================================
// QMI8658C I2C Configuration
// ========================================

#define QMI8658_I2C_ADDR_DEFAULT    0x6B    ///< Default I2C address
#define QMI8658_I2C_ADDR_ALT        0x6A    ///< Alternative I2C address

// ========================================
// QMI8658C Register Definitions
// ========================================

#define QMI8658_WHO_AM_I        0x00
#define QMI8658_CHIP_ID         0x05

#define QMI8658_CTRL1           0x02
#define QMI8658_CTRL2           0x03
#define QMI8658_CTRL3           0x04
#define QMI8658_CTRL7           0x08

#define QMI8658_ACCEL_XOUT_L    0x35
#define QMI8658_GYRO_XOUT_L     0x3B

// ========================================
// Configuration Enumerations
// ========================================

/**
 * @brief Accelerometer range options
 */
typedef enum {
    QMI8658_ACCEL_RANGE_2G = 0,
    QMI8658_ACCEL_RANGE_4G,
    QMI8658_ACCEL_RANGE_8G,
    QMI8658_ACCEL_RANGE_16G,
} qmi8658_accel_range_t;

/**
 * @brief Gyroscope range options
 */
typedef enum {
    QMI8658_GYRO_RANGE_16DPS = 0,
    QMI8658_GYRO_RANGE_32DPS,
    QMI8658_GYRO_RANGE_64DPS,
    QMI8658_GYRO_RANGE_128DPS,
    QMI8658_GYRO_RANGE_256DPS,
    QMI8658_GYRO_RANGE_512DPS,
    QMI8658_GYRO_RANGE_1024DPS,
    QMI8658_GYRO_RANGE_2048DPS,
} qmi8658_gyro_range_t;

/**
 * @brief Output data rate options (applies to both accel and gyro)
 */
typedef enum {
    QMI8658_ODR_8000HZ = 0,
    QMI8658_ODR_4000HZ,
    QMI8658_ODR_2000HZ,
    QMI8658_ODR_1000HZ,
    QMI8658_ODR_500HZ,
    QMI8658_ODR_250HZ,
    QMI8658_ODR_125HZ,
    QMI8658_ODR_62_5HZ,
    QMI8658_ODR_31_25HZ,
} qmi8658_odr_t;

/**
 * @brief QMI8658 configuration structure
 */
typedef struct {
    i2c_port_t i2c_port;            ///< I2C port number (I2C_NUM_0 or I2C_NUM_1)
    int sda_pin;                    ///< SDA GPIO pin
    int scl_pin;                    ///< SCL GPIO pin
    uint32_t i2c_freq_hz;           ///< I2C clock frequency (Hz)
    uint8_t i2c_address;            ///< I2C device address (0x6A or 0x6B)
    
    qmi8658_accel_range_t accel_range;  ///< Accelerometer range
    qmi8658_gyro_range_t gyro_range;    ///< Gyroscope range
    qmi8658_odr_t accel_odr;            ///< Accelerometer ODR
    qmi8658_odr_t gyro_odr;             ///< Gyroscope ODR
} qmi8658_config_t;

// ========================================
// Function Prototypes
// ========================================

/**
 * @brief Initialize QMI8658C IMU
 * 
 * @param config Pointer to configuration structure
 * @return esp_err_t ESP_OK on success, error code otherwise
 */
esp_err_t qmi8658_init(const qmi8658_config_t *config);

/**
 * @brief Initialize QMI8658C from an existing I2C bus
 * 
 * Use this when I2C bus is already initialized (e.g., shared with touch controller)
 * 
 * @param i2c_port I2C port number (I2C_NUM_0 or I2C_NUM_1)
 * @param i2c_address I2C device address (0x6A or 0x6B)
 * @param accel_range Accelerometer range
 * @param gyro_range Gyroscope range
 * @param accel_odr Accelerometer output data rate
 * @param gyro_odr Gyroscope output data rate
 * @return esp_err_t ESP_OK on success, error code otherwise
 */
esp_err_t qmi8658_init_from_existing_bus(i2c_port_t i2c_port, uint8_t i2c_address,
                                         qmi8658_accel_range_t accel_range,
                                         qmi8658_gyro_range_t gyro_range,
                                         qmi8658_odr_t accel_odr,
                                         qmi8658_odr_t gyro_odr);

/**
 * @brief Deinitialize QMI8658C IMU
 * 
 * @return esp_err_t ESP_OK on success
 */
esp_err_t qmi8658_deinit(void);

/**
 * @brief Read accelerometer and gyroscope data
 * 
 * @param imu_data Pointer to IMU data structure to fill
 * @return esp_err_t ESP_OK on success, error code otherwise
 */
esp_err_t qmi8658_read_data(imu_data_t *imu_data);

/**
 * @brief Read only accelerometer data
 * 
 * @param accel Array to store X, Y, Z acceleration (m/s^2)
 * @return esp_err_t ESP_OK on success
 */
esp_err_t qmi8658_read_accel(float accel[3]);

/**
 * @brief Read only gyroscope data
 * 
 * @param gyro Array to store X, Y, Z angular velocity (deg/s)
 * @return esp_err_t ESP_OK on success
 */
esp_err_t qmi8658_read_gyro(float gyro[3]);

/**
 * @brief Perform self-test
 * 
 * @return esp_err_t ESP_OK if self-test passes
 */
esp_err_t qmi8658_self_test(void);

/**
 * @brief Get current temperature from IMU
 * 
 * @param temp_celsius Pointer to store temperature in Celsius
 * @return esp_err_t ESP_OK on success
 */
esp_err_t qmi8658_read_temperature(float *temp_celsius);

/**
 * @brief Calibrate accelerometer and gyroscope
 * 
 * Keep IMU level and stationary during calibration
 * Adapted from FastIMU calibrateAccelGyro() method
 * 
 * @param num_samples Number of samples to average (typical: 1000)
 * @return esp_err_t ESP_OK on success
 */
esp_err_t qmi8658_calibrate_accel_gyro(uint16_t num_samples);

/**
 * @brief Set calibration values manually
 * 
 * @param accel_bias Accelerometer bias values [x, y, z] in m/s^2
 * @param gyro_bias Gyroscope bias values [x, y, z] in deg/s
 * @return esp_err_t ESP_OK on success
 */
esp_err_t qmi8658_set_calibration(const float accel_bias[3], const float gyro_bias[3]);

/**
 * @brief Get current calibration values
 * 
 * @param accel_bias Buffer to store accel bias [x, y, z]
 * @param gyro_bias Buffer to store gyro bias [x, y, z]
 * @return esp_err_t ESP_OK on success
 */
esp_err_t qmi8658_get_calibration(float accel_bias[3], float gyro_bias[3]);

#endif // IMU_QMI8658_H
