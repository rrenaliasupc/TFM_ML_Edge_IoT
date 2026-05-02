/*
 * @file edge_impulse_model.c
 * @brief Edge Impulse model adapter for inference engine
 *
 * This is a placeholder adapter. Replace its internals with the generated
 * Edge Impulse export for the selected classification model.
 */

#include "edge_impulse_model.h"

#include <string.h>
#include "esp_log.h"

static const char *TAG = "EI_MODEL";

esp_err_t edge_impulse_model_init(void)
{
    ESP_LOGI(TAG, "Selected backend: Edge Impulse export");
    ESP_LOGW(TAG, "Edge Impulse model export not wired yet");
    return ESP_OK;
}

esp_err_t edge_impulse_model_reset(void)
{
    return ESP_OK;
}

esp_err_t edge_impulse_model_invoke(inference_result_t *result)
{
    if (result == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(result, 0, sizeof(*result));
    result->label = INFERENCE_PREDICTION_UNKNOWN;
    result->valid = false;
    return ESP_ERR_NOT_SUPPORTED;
}