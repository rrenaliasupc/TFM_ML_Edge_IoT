/**
 * @file main_common.h
 * @brief Common definitions shared between calibration and production modes
 */

#ifndef MAIN_COMMON_H
#define MAIN_COMMON_H

// ========================================
// Pin Definitions
// ========================================

// IMU (QMI8658C) I2C pins
#define IMU_SDA_PIN     48
#define IMU_SCL_PIN     47
#define IMU_I2C_ADDR    0x6B
#define IMU_I2C_FREQ    400000

// HX711 Load Cell pins
#define HX711_DOUT_PIN  6
#define HX711_SCK_PIN   7

#endif // MAIN_COMMON_H
