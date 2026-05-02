/*
 * @file input_normalization.c
 * @brief Input normalization scaffold for inference preprocessing
 */

#include "input_normalization.h"

#include <math.h>
#include <string.h>

static normalization_profile_t s_profile = {
    .accel_x = { .mean = 0.0f, .stddev = 1.0f },
    .accel_y = { .mean = 0.0f, .stddev = 1.0f },
    .accel_z = { .mean = 0.0f, .stddev = 1.0f },
    .gyro_x = { .mean = 0.0f, .stddev = 1.0f },
    .gyro_y = { .mean = 0.0f, .stddev = 1.0f },
    .gyro_z = { .mean = 0.0f, .stddev = 1.0f },
    .pressure = { .mean = 0.0f, .stddev = 1.0f },
};

static float normalize_value(float value, normalization_channel_t channel)
{
    float stddev = (fabsf(channel.stddev) < 1e-6f) ? 1.0f : channel.stddev;
    return (value - channel.mean) / stddev;
}

void input_normalization_reset_profile(void)
{
    s_profile.accel_x.mean = 0.0f;
    s_profile.accel_x.stddev = 1.0f;
    s_profile.accel_y.mean = 0.0f;
    s_profile.accel_y.stddev = 1.0f;
    s_profile.accel_z.mean = 0.0f;
    s_profile.accel_z.stddev = 1.0f;
    s_profile.gyro_x.mean = 0.0f;
    s_profile.gyro_x.stddev = 1.0f;
    s_profile.gyro_y.mean = 0.0f;
    s_profile.gyro_y.stddev = 1.0f;
    s_profile.gyro_z.mean = 0.0f;
    s_profile.gyro_z.stddev = 1.0f;
    s_profile.pressure.mean = 0.0f;
    s_profile.pressure.stddev = 1.0f;
}

esp_err_t input_normalization_set_profile(const normalization_profile_t *profile)
{
    if (profile == NULL) {
        input_normalization_reset_profile();
        return ESP_OK;
    }

    s_profile = *profile;
    return ESP_OK;
}

esp_err_t input_normalization_normalize_imu(const imu_data_t *input, float output[6])
{
    if ((input == NULL) || (output == NULL)) {
        return ESP_ERR_INVALID_ARG;
    }

    output[0] = normalize_value(input->accel_x, s_profile.accel_x);
    output[1] = normalize_value(input->accel_y, s_profile.accel_y);
    output[2] = normalize_value(input->accel_z, s_profile.accel_z);
    output[3] = normalize_value(input->gyro_x, s_profile.gyro_x);
    output[4] = normalize_value(input->gyro_y, s_profile.gyro_y);
    output[5] = normalize_value(input->gyro_z, s_profile.gyro_z);
    return ESP_OK;
}

esp_err_t input_normalization_normalize_pressure(float pressure_kg, float *output)
{
    if (output == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    *output = normalize_value(pressure_kg, s_profile.pressure);
    return ESP_OK;
}