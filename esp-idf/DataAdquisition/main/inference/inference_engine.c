/*
 * @file inference_engine.c
 * @brief Inference engine scaffold for runtime model classification
 */

#include "inference_engine.h"

#include "edge_impulse_model.h"

#include <string.h>
#include "esp_log.h"

// Window / frame size constants — provided by the EI model metadata header when
// using the Edge Impulse backend, or defined here for the TFLite Micro backend.
#ifdef CONFIG_INFERENCE_MODEL_TFLM
#  define EI_CLASSIFIER_RAW_SAMPLE_COUNT      100
#  define EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME 6
#  define EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE  (EI_CLASSIFIER_RAW_SAMPLE_COUNT * EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME)
#else
#  include "model-parameters/model_metadata.h"
#endif

static const char *TAG = "INFERENCE";

typedef struct {
    float imu_window[EI_CLASSIFIER_RAW_SAMPLE_COUNT][EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME];
    float flattened[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
    size_t imu_count;
    size_t imu_head;
} inference_state_t;

static inference_state_t s_state = {0};
static inference_result_t s_last_result = {0};

esp_err_t inference_engine_init(void)
{
    memset(&s_state, 0, sizeof(s_state));
    memset(&s_last_result, 0, sizeof(s_last_result));
    return edge_impulse_model_init();
}

esp_err_t inference_engine_reset(void)
{
    memset(&s_state, 0, sizeof(s_state));
    memset(&s_last_result, 0, sizeof(s_last_result));
    return edge_impulse_model_reset();
}

esp_err_t inference_engine_feed_sample(const sensor_sample_t *sample)
{
    if (sample == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    if (sample->type == SENSOR_TYPE_IMU) {
        s_state.imu_window[s_state.imu_head][0] = sample->data.imu.accel_x;
        s_state.imu_window[s_state.imu_head][1] = sample->data.imu.accel_y;
        s_state.imu_window[s_state.imu_head][2] = sample->data.imu.accel_z;
        s_state.imu_window[s_state.imu_head][3] = sample->data.imu.gyro_x;
        s_state.imu_window[s_state.imu_head][4] = sample->data.imu.gyro_y;
        s_state.imu_window[s_state.imu_head][5] = sample->data.imu.gyro_z;

        s_state.imu_head = (s_state.imu_head + 1U) % EI_CLASSIFIER_RAW_SAMPLE_COUNT;
        if (s_state.imu_count < EI_CLASSIFIER_RAW_SAMPLE_COUNT) {
            s_state.imu_count++;
        }
        return ESP_OK;
    }

    return ESP_OK;
}

bool inference_engine_window_ready(void)
{
    return (s_state.imu_count >= EI_CLASSIFIER_RAW_SAMPLE_COUNT);
}

esp_err_t inference_engine_invoke(inference_result_t *result)
{
    if (result == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    size_t oldest_index = (s_state.imu_head + EI_CLASSIFIER_RAW_SAMPLE_COUNT - s_state.imu_count) % EI_CLASSIFIER_RAW_SAMPLE_COUNT;
    size_t flattened_index = 0;

    for (size_t sample_index = 0; sample_index < EI_CLASSIFIER_RAW_SAMPLE_COUNT; sample_index++) {
        size_t window_index = (oldest_index + sample_index) % EI_CLASSIFIER_RAW_SAMPLE_COUNT;
        for (size_t axis_index = 0; axis_index < EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME; axis_index++) {
            s_state.flattened[flattened_index++] = s_state.imu_window[window_index][axis_index];
        }
    }

    result->window_samples = (uint32_t)s_state.imu_count;

    esp_err_t ret = edge_impulse_model_invoke(s_state.flattened, EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE, result);
    if (ret == ESP_OK) {
        s_last_result = *result;
        return ESP_OK;
    }

    memset(&s_last_result, 0, sizeof(s_last_result));
    s_last_result.label = INFERENCE_PREDICTION_UNKNOWN;
    s_last_result.window_samples = (uint32_t)s_state.imu_count;
    s_last_result.valid = false;
    *result = s_last_result;

    ESP_LOGW(TAG, "Inference model is not wired yet; returning not supported");
    return ret;
}

const inference_result_t *inference_engine_get_last_result(void)
{
    return &s_last_result;
}