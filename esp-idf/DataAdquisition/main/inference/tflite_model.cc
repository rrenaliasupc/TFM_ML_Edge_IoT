/*
 * @file tflite_model.cc
 * @brief TFLite Micro backend for inference engine.
 *
 * Implements the same API as edge_impulse_model.cpp so that inference_engine.c
 * can call either backend without modification.  Selected at compile time via
 * CONFIG_INFERENCE_MODEL_TFLM.
 *
 * Supported models (T1):
 *   TCN int8   : QUANTIZE, EXPAND_DIMS, CONV_2D, RESHAPE, ADD, PAD,
 *                SPACE_TO_BATCH_ND, BATCH_TO_SPACE_ND, MEAN,
 *                FULLY_CONNECTED, LOGISTIC, DEQUANTIZE
 *   Conv1D int8: QUANTIZE, EXPAND_DIMS, CONV_2D, MAX_POOL_2D, RESHAPE,
 *                MEAN, FULLY_CONNECTED, RELU, LOGISTIC, DEQUANTIZE
 *   FFNN int8  : QUANTIZE, RESHAPE, FULLY_CONNECTED, RELU, LOGISTIC, DEQUANTIZE
 */

#include "edge_impulse_model.h"   // same public API

#include <cstring>
#include <cstdint>

#include "esp_log.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/schema/schema_generated.h"

#include "model_data.h"           // impact_tcn_model_data[], IMPACT_TCN_MODEL_DATA_LEN

static const char *TAG = "TFLM_MODEL";

// ---------------------------------------------------------------------------
// Model constants
// ---------------------------------------------------------------------------
#define TCN_WINDOW_SAMPLES   100
#define TCN_N_CHANNELS       6
#define TCN_IMPACT_THRESHOLD 0.44000f
#define TCN_TENSOR_ARENA_KB  80
#define TCN_TENSOR_ARENA_SZ  (TCN_TENSOR_ARENA_KB * 1024)

// ---------------------------------------------------------------------------
// Z-score normalisation stats (enrotllable1 training set)
// ---------------------------------------------------------------------------
static const float k_mean[TCN_N_CHANNELS] = {
    0.20542f,    10.25769f,     0.59965f,
    1.95774f,     1.11908f,    -0.21801f
};
static const float k_std[TCN_N_CHANNELS] = {
    0.23852f,     0.60275f,     0.29431f,
    5.63223f,     0.29852f,     0.54639f
};

// ---------------------------------------------------------------------------
// Static TFLite Micro state
// ---------------------------------------------------------------------------
static uint8_t s_tensor_arena[TCN_TENSOR_ARENA_SZ] __attribute__((aligned(16)));

static const tflite::Model         *s_model      = nullptr;
static tflite::MicroInterpreter    *s_interpreter = nullptr;
static TfLiteTensor                *s_input       = nullptr;
static TfLiteTensor                *s_output      = nullptr;

// Persistent storage for interpreter and resolver (must outlive calls)
static uint8_t s_interpreter_buf[sizeof(tflite::MicroInterpreter)] __attribute__((aligned(16)));
static tflite::MicroMutableOpResolver<14> s_resolver;

// ---------------------------------------------------------------------------
// Public API — matches edge_impulse_model.h
// ---------------------------------------------------------------------------

esp_err_t edge_impulse_model_init(void)
{
    s_model = tflite::GetModel(impact_tcn_model_data);
    if (s_model->version() != TFLITE_SCHEMA_VERSION) {
        ESP_LOGE(TAG, "Model schema version %lu != expected %d",
                 static_cast<unsigned long>(s_model->version()),
                 TFLITE_SCHEMA_VERSION);
        return ESP_FAIL;
    }

    // Register ops used by T1 models (TCN, Conv1D, FFNN)
    s_resolver.AddQuantize();
    s_resolver.AddExpandDims();
    s_resolver.AddConv2D();
    s_resolver.AddMaxPool2D();       // Conv1D model
    s_resolver.AddReshape();
    s_resolver.AddAdd();             // TCN residual connections
    s_resolver.AddPad();             // TCN dilated convolutions
    s_resolver.AddSpaceToBatchNd();  // TCN dilated convolutions
    s_resolver.AddBatchToSpaceNd();  // TCN dilated convolutions
    s_resolver.AddMean();            // Global Average Pooling
    s_resolver.AddFullyConnected();
    s_resolver.AddRelu();            // Conv1D / FFNN dense layers
    s_resolver.AddLogistic();
    s_resolver.AddDequantize();

    // Build interpreter in pre-allocated buffer
    s_interpreter = new (s_interpreter_buf) tflite::MicroInterpreter(
        s_model, s_resolver, s_tensor_arena, TCN_TENSOR_ARENA_SZ);

    TfLiteStatus status = s_interpreter->AllocateTensors();
    if (status != kTfLiteOk) {
        ESP_LOGE(TAG, "AllocateTensors failed");
        s_interpreter = nullptr;
        return ESP_FAIL;
    }

    s_input  = s_interpreter->input(0);
    s_output = s_interpreter->output(0);

    ESP_LOGI(TAG, "TFLite Micro backend ready — arena used %u / %u bytes",
             static_cast<unsigned>(s_interpreter->arena_used_bytes()),
             TCN_TENSOR_ARENA_SZ);

    return ESP_OK;
}

esp_err_t edge_impulse_model_reset(void)
{
    // Nothing to reset for a stateless model; window managed by inference_engine
    return ESP_OK;
}

esp_err_t edge_impulse_model_invoke(const float *features,
                                    size_t       feature_count,
                                    inference_result_t *result)
{
    if ((features == nullptr) || (result == nullptr)) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_interpreter == nullptr) {
        ESP_LOGE(TAG, "Interpreter not initialised");
        result->valid = false;
        return ESP_FAIL;
    }

    const size_t expected = TCN_WINDOW_SAMPLES * TCN_N_CHANNELS;
    if (feature_count != expected) {
        ESP_LOGE(TAG, "feature_count %u, expected %u",
                 static_cast<unsigned>(feature_count),
                 static_cast<unsigned>(expected));
        result->valid = false;
        return ESP_ERR_INVALID_SIZE;
    }

    // Copy raw features into input tensor with z-score normalisation
    float *in = s_input->data.f;
    for (size_t s = 0; s < TCN_WINDOW_SAMPLES; ++s) {
        for (size_t c = 0; c < TCN_N_CHANNELS; ++c) {
            float raw = features[s * TCN_N_CHANNELS + c];
            float std = (k_std[c] > 1e-6f) ? k_std[c] : 1.0f;
            in[s * TCN_N_CHANNELS + c] = (raw - k_mean[c]) / std;
        }
    }

    TfLiteStatus status = s_interpreter->Invoke();
    if (status != kTfLiteOk) {
        ESP_LOGE(TAG, "Invoke failed");
        result->valid = false;
        return ESP_FAIL;
    }

    float score = s_output->data.f[0];

    result->confidence_impact    = score;
    result->confidence_no_impact = 1.0f - score;
    result->window_samples       = static_cast<uint32_t>(TCN_WINDOW_SAMPLES);
    result->valid                = true;

    if (score >= TCN_IMPACT_THRESHOLD) {
        result->label = INFERENCE_PREDICTION_IMPACT;
    } else {
        result->label = INFERENCE_PREDICTION_NO_IMPACT;
    }

    return ESP_OK;
}
