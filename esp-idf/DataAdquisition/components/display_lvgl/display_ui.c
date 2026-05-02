/**
 * @file display_ui.c
 * @brief User Interface implementation
 */

#include "display_ui.h"
#include "lvgl.h"
#include <stdio.h>

// ========================================
// UI Elements
// ========================================

static lv_obj_t *label_state;
static lv_obj_t *label_accel_x;
static lv_obj_t *label_accel_y;
static lv_obj_t *label_accel_z;
static lv_obj_t *label_gyro_x;
static lv_obj_t *label_gyro_y;
static lv_obj_t *label_gyro_z;
static lv_obj_t *label_pressure;
static lv_obj_t *label_samples;
static lv_obj_t *label_maneuver;
static lv_obj_t *label_mode;
static lv_obj_t *label_storage;
static lv_obj_t *label_prediction;
static lv_obj_t *label_confidence;

// Buttons
static lv_obj_t *btn_left;
static lv_obj_t *btn_right;
static lv_obj_t *btn_left_label;
static lv_obj_t *btn_right_label;

// Current UI state
static ui_state_t current_state = UI_STATE_INITIALIZING;

// External callbacks
static ui_callbacks_t user_callbacks = {0};

// ========================================
// Button Callbacks
// ========================================

static void btn_left_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_CLICKED) {
        switch (current_state) {
            case UI_STATE_WAITING:
                // "Start" button - Start recording
                if (user_callbacks.on_start_recording) {
                    user_callbacks.on_start_recording();
                }
                break;
                
            case UI_STATE_RECORDING:
                // "Stop" button - Stop recording
                if (user_callbacks.on_stop_recording) {
                    user_callbacks.on_stop_recording();
                }
                break;
                
            case UI_STATE_FINISHED:
                // "New" button - New recording
                if (user_callbacks.on_new_recording) {
                    user_callbacks.on_new_recording();
                }
                break;
                
            default:
                // Button disabled in INITIALIZING state
                break;
        }
    }
}

static void btn_right_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_CLICKED) {
        switch (current_state) {
            case UI_STATE_WAITING:
                // "Config" button - Open configuration
                if (user_callbacks.on_toggle_mode) {
                    user_callbacks.on_toggle_mode();
                } else if (user_callbacks.on_config) {
                    user_callbacks.on_config();
                }
                break;
                
            case UI_STATE_FINISHED:
                // "View" button - View recorded data
                if (user_callbacks.on_view_data) {
                    user_callbacks.on_view_data();
                }
                break;
                
            default:
                // Button disabled in INITIALIZING and RECORDING states
                break;
        }
    }
}

// ========================================
// UI Initialization
// ========================================

void ui_init(lv_obj_t *parent)
{
    // Create scrollable container
    lv_obj_t *cont = lv_obj_create(parent);
    lv_obj_set_size(cont, lv_pct(100), lv_pct(80));
    lv_obj_set_flex_flow(cont, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(cont, 5, 0);
    lv_obj_set_style_pad_row(cont, 2, 0);
    
    // State header
    label_state = lv_label_create(cont);
    lv_label_set_text(label_state, "State: INITIALIZING");
    lv_obj_set_style_text_font(label_state, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(label_state, lv_color_hex(0x00FF00), 0);
    
    // Separator
    lv_obj_t *sep1 = lv_label_create(cont);
    lv_label_set_text(sep1, "-- Accelerometer (m/s2) --");
    lv_obj_set_style_text_color(sep1, lv_color_hex(0xFFFF00), 0);
    
    // Accelerometer
    label_accel_x = lv_label_create(cont);
    lv_label_set_text(label_accel_x, "X: 0.00");
    
    label_accel_y = lv_label_create(cont);
    lv_label_set_text(label_accel_y, "Y: 0.00");
    
    label_accel_z = lv_label_create(cont);
    lv_label_set_text(label_accel_z, "Z: 0.00");
    
    // Separator
    lv_obj_t *sep2 = lv_label_create(cont);
    lv_label_set_text(sep2, "-- Gyroscope (deg/s) --");
    lv_obj_set_style_text_color(sep2, lv_color_hex(0xFFFF00), 0);
    
    // Gyroscope
    label_gyro_x = lv_label_create(cont);
    lv_label_set_text(label_gyro_x, "X: 0.00");
    
    label_gyro_y = lv_label_create(cont);
    lv_label_set_text(label_gyro_y, "Y: 0.00");
    
    label_gyro_z = lv_label_create(cont);
    lv_label_set_text(label_gyro_z, "Z: 0.00");
    
    // Separator
    lv_obj_t *sep3 = lv_label_create(cont);
    lv_label_set_text(sep3, "-- System --");
    lv_obj_set_style_text_color(sep3, lv_color_hex(0xFFFF00), 0);
    
    // System info
    label_pressure = lv_label_create(cont);
    lv_label_set_text(label_pressure, "Pressure: 0.00 kg");
    
    label_samples = lv_label_create(cont);
    lv_label_set_text(label_samples, "Samples: 0");
    
    label_maneuver = lv_label_create(cont);
    lv_label_set_text(label_maneuver, "Maneuver: IDLE");
    lv_obj_set_style_text_color(label_maneuver, lv_color_hex(0x808080), 0);

    label_mode = lv_label_create(cont);
    lv_label_set_text(label_mode, "Mode: DATA ACQUISITION");
    lv_obj_set_style_text_color(label_mode, lv_color_hex(0x00BFFF), 0);

    label_storage = lv_label_create(cont);
    lv_label_set_text(label_storage, "SD in inference: OFF");
    lv_obj_set_style_text_color(label_storage, lv_color_hex(0x808080), 0);

    label_prediction = lv_label_create(cont);
    lv_label_set_text(label_prediction, "Prediction: --");
    lv_obj_set_style_text_color(label_prediction, lv_color_hex(0xFFFFFF), 0);

    label_confidence = lv_label_create(cont);
    lv_label_set_text(label_confidence, "Confidence: --");
    lv_obj_set_style_text_color(label_confidence, lv_color_hex(0xAAAAAA), 0);
    
    // ========================================
    // Bottom buttons container
    // ========================================
    lv_obj_t *btn_cont = lv_obj_create(parent);
    lv_obj_set_size(btn_cont, lv_pct(100), lv_pct(20));
    lv_obj_align(btn_cont, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_flex_flow(btn_cont, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn_cont, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(btn_cont, 10, 0);
    
    // Left button
    btn_left = lv_btn_create(btn_cont);
    lv_obj_set_size(btn_left, 100, 50);
    lv_obj_add_event_cb(btn_left, btn_left_cb, LV_EVENT_CLICKED, NULL);
    btn_left_label = lv_label_create(btn_left);
    lv_label_set_text(btn_left_label, "Wait");
    lv_obj_center(btn_left_label);
    
    // Right button
    btn_right = lv_btn_create(btn_cont);
    lv_obj_set_size(btn_right, 100, 50);
    lv_obj_add_event_cb(btn_right, btn_right_cb, LV_EVENT_CLICKED, NULL);
    btn_right_label = lv_label_create(btn_right);
    lv_label_set_text(btn_right_label, "Info");
    lv_obj_center(btn_right_label);
}

// ========================================
// UI Update
// ========================================

void ui_update(const ui_data_t *data)
{
    if (data == NULL) return;
    
    static char buf[64];  // Buffer for formatting
    
    // Save current state
    current_state = data->state;
    
    // Update state
    switch (data->state) {
        case UI_STATE_INITIALIZING:
            lv_label_set_text(label_state, "State: INITIALIZING");
            lv_obj_set_style_text_color(label_state, lv_color_hex(0xFFFF00), 0);
            // Disable buttons during initialization
            lv_obj_add_state(btn_left, LV_STATE_DISABLED);
            lv_obj_add_state(btn_right, LV_STATE_DISABLED);
            lv_label_set_text(btn_left_label, "Wait");
            lv_label_set_text(btn_right_label, "Wait");
            break;
        case UI_STATE_WAITING:
            lv_label_set_text(label_state, "State: WAITING");
            lv_obj_set_style_text_color(label_state, lv_color_hex(0x00FF00), 0);
            // Enable recording and configuration
            lv_obj_clear_state(btn_left, LV_STATE_DISABLED);
            lv_obj_clear_state(btn_right, LV_STATE_DISABLED);
            lv_label_set_text(btn_left_label, "Start");
            lv_label_set_text(btn_right_label, "Mode");
            break;
        case UI_STATE_RECORDING:
            lv_label_set_text(label_state, "State: RECORDING");
            lv_obj_set_style_text_color(label_state, lv_color_hex(0xFF0000), 0);
            // Enable stop, disable config
            lv_obj_clear_state(btn_left, LV_STATE_DISABLED);
            lv_obj_add_state(btn_right, LV_STATE_DISABLED);
            lv_label_set_text(btn_left_label, "Stop");
            lv_label_set_text(btn_right_label, "---");
            break;
        case UI_STATE_FINISHED:
            lv_label_set_text(label_state, "State: FINISHED");
            lv_obj_set_style_text_color(label_state, lv_color_hex(0x0000FF), 0);
            // Enable new recording and view data
            lv_obj_clear_state(btn_left, LV_STATE_DISABLED);
            lv_obj_clear_state(btn_right, LV_STATE_DISABLED);
            lv_label_set_text(btn_left_label, "New");
            lv_label_set_text(btn_right_label, "View");
            break;
    }
    
    // Update IMU data (use snprintf for float support)
    snprintf(buf, sizeof(buf), "X: %.2f", data->accel_x);
    lv_label_set_text(label_accel_x, buf);
    
    snprintf(buf, sizeof(buf), "Y: %.2f", data->accel_y);
    lv_label_set_text(label_accel_y, buf);
    
    snprintf(buf, sizeof(buf), "Z: %.2f", data->accel_z);
    lv_label_set_text(label_accel_z, buf);
    
    snprintf(buf, sizeof(buf), "X: %.2f", data->gyro_x);
    lv_label_set_text(label_gyro_x, buf);
    
    snprintf(buf, sizeof(buf), "Y: %.2f", data->gyro_y);
    lv_label_set_text(label_gyro_y, buf);
    
    snprintf(buf, sizeof(buf), "Z: %.2f", data->gyro_z);
    lv_label_set_text(label_gyro_z, buf);
    
    // Update system data
    snprintf(buf, sizeof(buf), "Pressure: %.2f kg", data->pressure_kg);
    lv_label_set_text(label_pressure, buf);
    
    snprintf(buf, sizeof(buf), "Samples: %lu", (unsigned long)data->sample_count);
    lv_label_set_text(label_samples, buf);
    
    // Update maneuver status
    if (data->maneuver_active) {
        lv_label_set_text(label_maneuver, "Maneuver: ACTIVE");
        lv_obj_set_style_text_color(label_maneuver, lv_color_hex(0xFF0000), 0);
    } else {
        lv_label_set_text(label_maneuver, "Maneuver: IDLE");
        lv_obj_set_style_text_color(label_maneuver, lv_color_hex(0x808080), 0);
    }

    if (data->runtime_mode == RUNTIME_MODE_MODEL_INFERENCE) {
        lv_label_set_text(label_mode, "Mode: MODEL INFERENCE");
        lv_obj_set_style_text_color(label_mode, lv_color_hex(0xFF8C00), 0);
        if (data->inference_storage_enabled) {
            lv_label_set_text(label_storage, "SD in inference: ON");
            lv_obj_set_style_text_color(label_storage, lv_color_hex(0x00FF00), 0);
        } else {
            lv_label_set_text(label_storage, "SD in inference: OFF");
            lv_obj_set_style_text_color(label_storage, lv_color_hex(0x808080), 0);
        }
    } else {
        lv_label_set_text(label_mode, "Mode: DATA ACQUISITION");
        lv_obj_set_style_text_color(label_mode, lv_color_hex(0x00BFFF), 0);
        lv_label_set_text(label_storage, "SD in inference: OFF");
        lv_obj_set_style_text_color(label_storage, lv_color_hex(0x808080), 0);
    }

    if (data->inference_valid) {
        snprintf(buf, sizeof(buf), "Prediction: %s", data->inference_label);
        lv_label_set_text(label_prediction, buf);
        lv_obj_set_style_text_color(label_prediction, lv_color_hex(0x00FF00), 0);

        snprintf(buf, sizeof(buf), "Confidence: no-impact %.2f | impact %.2f",
                 data->inference_confidence_no_impact,
                 data->inference_confidence_impact);
        lv_label_set_text(label_confidence, buf);
        lv_obj_set_style_text_color(label_confidence, lv_color_hex(0x00FF00), 0);
    } else {
        lv_label_set_text(label_prediction, "Prediction: --");
        lv_obj_set_style_text_color(label_prediction, lv_color_hex(0xFFFFFF), 0);
        lv_label_set_text(label_confidence, "Confidence: --");
        lv_obj_set_style_text_color(label_confidence, lv_color_hex(0xAAAAAA), 0);
    }
}

// ========================================
// Callback Registration
// ========================================

void ui_set_callbacks(const ui_callbacks_t *callbacks)
{
    if (callbacks) {
        user_callbacks = *callbacks;
    } else {
        // Clear all callbacks
        user_callbacks.on_start_recording = NULL;
        user_callbacks.on_stop_recording = NULL;
        user_callbacks.on_new_recording = NULL;
        user_callbacks.on_toggle_mode = NULL;
        user_callbacks.on_config = NULL;
        user_callbacks.on_view_data = NULL;
    }
}
