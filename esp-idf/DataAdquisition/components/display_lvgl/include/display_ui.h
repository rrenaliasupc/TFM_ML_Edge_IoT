/**
 * @file display_ui.h
 * @brief User Interface for garage door acquisition system
 */

#ifndef DISPLAY_UI_H
#define DISPLAY_UI_H

#include "lvgl.h"
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

// ========================================
// Data Structures
// ========================================

typedef enum {
    UI_STATE_INITIALIZING,
    UI_STATE_WAITING,
    UI_STATE_RECORDING,
    UI_STATE_FINISHED
} ui_state_t;

typedef enum {
    RUNTIME_MODE_DATA_ACQUISITION = 0,
    RUNTIME_MODE_MODEL_INFERENCE
} runtime_mode_t;

typedef struct {
    // IMU Data
    float accel_x;
    float accel_y;
    float accel_z;
    float gyro_x;
    float gyro_y;
    float gyro_z;
    
    // HX711 Data
    float pressure_kg;
    
    // System Info
    uint32_t sample_count;
    bool maneuver_active;
    runtime_mode_t runtime_mode;
    bool inference_storage_enabled;
    bool inference_valid;
    char inference_label[24];
    float inference_confidence_no_impact;
    float inference_confidence_impact;
    ui_state_t state;
} ui_data_t;

// ========================================
// Button Callback Types
// ========================================

typedef void (*ui_btn_callback_t)(void);

typedef struct {
    ui_btn_callback_t on_start_recording;    // Called when "Start" button pressed
    ui_btn_callback_t on_stop_recording;     // Called when "Stop" button pressed
    ui_btn_callback_t on_new_recording;      // Called when "New" button pressed
    ui_btn_callback_t on_toggle_mode;        // Called when "Mode" button pressed
    ui_btn_callback_t on_config;             // Called when "Config" button pressed
    ui_btn_callback_t on_view_data;          // Called when "View" button pressed
} ui_callbacks_t;

// ========================================
// Functions
// ========================================

/**
 * @brief Initialize UI
 * 
 * Must be called after display_lvgl_init() and within lvgl_lock()
 * 
 * @param parent Parent LVGL object (usually lv_scr_act())
 */
void ui_init(lv_obj_t *parent);

/**
 * @brief Update UI with new data
 * 
 * Call within lvgl_lock()
 * 
 * @param data Pointer to UI data structure
 */
void ui_update(const ui_data_t *data);

/**
 * @brief Register button callbacks
 * 
 * @param callbacks Pointer to callbacks structure (can be NULL to disable callbacks)
 */
void ui_set_callbacks(const ui_callbacks_t *callbacks);

#ifdef __cplusplus
}
#endif

#endif // DISPLAY_UI_H
