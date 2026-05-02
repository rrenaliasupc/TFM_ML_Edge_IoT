/*
 * @file edge_impulse_model.h
 * @brief Edge Impulse model adapter for inference engine
 *
 * Replace the stub implementation in edge_impulse_model.c with the generated
 * Edge Impulse export files for the selected model.
 */

#ifndef EDGE_IMPULSE_MODEL_H
#define EDGE_IMPULSE_MODEL_H

#include "esp_err.h"
#include "inference_engine.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t edge_impulse_model_init(void);
esp_err_t edge_impulse_model_reset(void);
esp_err_t edge_impulse_model_invoke(const float *features, size_t feature_count, inference_result_t *result);

#ifdef __cplusplus
}
#endif

#endif /* EDGE_IMPULSE_MODEL_H */