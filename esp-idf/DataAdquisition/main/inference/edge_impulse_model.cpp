/*
 * @file edge_impulse_model.cpp
 * @brief Edge Impulse model adapter for inference engine
 */

#include "edge_impulse_model.h"

#include <cstring>

#include "esp_log.h"
#include "edge-impulse-sdk/classifier/ei_run_classifier.h"

static const char *TAG = "EI_MODEL";

static const float *s_features = nullptr;
static size_t s_features_count = 0;

static int signal_get_data(size_t offset, size_t length, float *out_ptr)
{
    if ((out_ptr == nullptr) || (s_features == nullptr)) {
        return -1;
    }

    if ((offset + length) > s_features_count) {
        return -2;
    }

    memcpy(out_ptr, s_features + offset, length * sizeof(float));
    return 0;
}

esp_err_t edge_impulse_model_init(void)
{
    ESP_LOGI(TAG, "Selected backend: Edge Impulse export");
    return ESP_OK;
}

esp_err_t edge_impulse_model_reset(void)
{
    s_features = nullptr;
    s_features_count = 0;
    return ESP_OK;
}

esp_err_t edge_impulse_model_invoke(const float *features, size_t feature_count, inference_result_t *result)
{
    if ((features == nullptr) || (result == nullptr)) {
        return ESP_ERR_INVALID_ARG;
    }

    if (feature_count != EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE) {
        ESP_LOGE(TAG, "Unexpected feature count: %u, expected %u",
                 static_cast<unsigned>(feature_count),
                 static_cast<unsigned>(EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE));
        return ESP_ERR_INVALID_SIZE;
    }

    s_features = features;
    s_features_count = feature_count;

    signal_t signal;
    signal.get_data = &signal_get_data;
    signal.total_length = feature_count;

    ei_impulse_result_t ei_result = {0};
    EI_IMPULSE_ERROR ei_error = run_classifier(&signal, &ei_result, false);
    if (ei_error != EI_IMPULSE_OK) {
        ESP_LOGE(TAG, "run_classifier failed: %d", static_cast<int>(ei_error));
        result->label = INFERENCE_PREDICTION_UNKNOWN;
        result->confidence_no_impact = 0.0f;
        result->confidence_impact = 0.0f;
        result->window_samples = static_cast<uint32_t>(feature_count / EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME);
        result->valid = false;
        return ESP_FAIL;
    }

    const float confidence_no_impact = ei_result.classification[0].value;
    const float confidence_impact = ei_result.classification[1].value;

    result->confidence_no_impact = confidence_no_impact;
    result->confidence_impact = confidence_impact;
    result->window_samples = static_cast<uint32_t>(feature_count / EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME);
    result->valid = true;

    if (confidence_impact >= confidence_no_impact) {
        result->label = INFERENCE_PREDICTION_IMPACT;
    } else {
        result->label = INFERENCE_PREDICTION_NO_IMPACT;
    }

    return ESP_OK;
}
