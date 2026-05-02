/*
 * @file input_normalization.h
 * @brief Input normalization scaffold for inference preprocessing
 */

#ifndef INPUT_NORMALIZATION_H
#define INPUT_NORMALIZATION_H

#include <stddef.h>
#include "esp_err.h"
#include "imu_qmi8658.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float mean;
    float stddev;
} normalization_channel_t;

typedef struct {
    normalization_channel_t accel_x;
    normalization_channel_t accel_y;
    normalization_channel_t accel_z;
    normalization_channel_t gyro_x;
    normalization_channel_t gyro_y;
    normalization_channel_t gyro_z;
    normalization_channel_t pressure;
} normalization_profile_t;

void input_normalization_reset_profile(void);
esp_err_t input_normalization_set_profile(const normalization_profile_t *profile);
esp_err_t input_normalization_normalize_imu(const imu_data_t *input, float output[6]);
esp_err_t input_normalization_normalize_pressure(float pressure_kg, float *output);

#ifdef __cplusplus
}
#endif

#endif /* INPUT_NORMALIZATION_H */