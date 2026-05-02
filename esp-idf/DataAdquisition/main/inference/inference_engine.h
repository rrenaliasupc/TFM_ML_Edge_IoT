/*
 * @file inference_engine.h
 * @brief Inference engine scaffold for runtime model classification
 */

#ifndef INFERENCE_ENGINE_H
#define INFERENCE_ENGINE_H

#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "common_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    INFERENCE_PREDICTION_UNKNOWN = 0,
    INFERENCE_PREDICTION_NO_IMPACT,
    INFERENCE_PREDICTION_IMPACT,
} inference_prediction_t;

typedef struct {
    inference_prediction_t label;
    float confidence_no_impact;
    float confidence_impact;
    uint32_t window_samples;
    bool valid;
} inference_result_t;

esp_err_t inference_engine_init(void);
esp_err_t inference_engine_reset(void);
esp_err_t inference_engine_feed_sample(const sensor_sample_t *sample);
bool inference_engine_window_ready(void);
esp_err_t inference_engine_invoke(inference_result_t *result);
const inference_result_t *inference_engine_get_last_result(void);

#ifdef __cplusplus
}
#endif

#endif /* INFERENCE_ENGINE_H */