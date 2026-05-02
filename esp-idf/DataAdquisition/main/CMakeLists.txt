# Main component CMakeLists.txt

set(EI_MODEL_DIR "${CMAKE_CURRENT_LIST_DIR}/../models/doordetection-cpp-mcu-v4-impulse-#2")

# Main application source files (mode-dependent compilation)
set(SRCS "main.c")

# Mode-specific source files
if(CONFIG_CALIBRATION_MODE)
    message(STATUS "Building for CALIBRATION MODE")
    list(APPEND SRCS "main_calibration.c")
endif()

if(CONFIG_PRODUCTION_MODE)
    message(STATUS "Building for PRODUCTION MODE")
    list(APPEND SRCS
        "main_production.c"
        "tasks/sensor_tasks.c"
        "inference/inference_engine.c"
        "normalization/input_normalization.c"
        "storage/data_storage.c"
        "detection/maneuver_detector.c"
        "safety_output/safety_output.c"
    )

    if(CONFIG_INFERENCE_MODEL_TFLM)
        message(STATUS "Inference backend: TFLite Micro (custom TCN int8)")
        list(APPEND SRCS "inference/tflite_model.cc")
    else()
        message(STATUS "Inference backend: Edge Impulse export")
        list(APPEND SRCS
            "inference/edge_impulse_model.cpp"
            "inference/ei_platform_porting.cpp"
        )
        list(APPEND SRCS
            "${EI_MODEL_DIR}/tflite-model/tflite_learn_907603_7_compiled.cpp"
            # Edge Impulse / TFLM runtime sources required by compiled model
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/c/common.c"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/core/api/common.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/core/api/error_reporter.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/core/api/flatbuffer_conversions.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/core/api/op_resolver.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/core/api/tensor_utils.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/kernels/internal/quantization_util.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/kernels/internal/portable_tensor_utils.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/kernels/internal/reference_portable_tensor_utils.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/kernels/internal/tensor_utils.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/kernels/kernel_util_lite.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/micro_allocator.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/micro_allocation_info.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/micro_context.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/micro_graph.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/micro_interpreter.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/micro_log.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/micro_resource_variable.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/micro_utils.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/flatbuffer_utils.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/memory_helpers.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/memory_planner/greedy_memory_planner.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/memory_planner/linear_memory_planner.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/non_persistent_arena_buffer_allocator.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/persistent_arena_buffer_allocator.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/single_arena_buffer_allocator.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/kernels/kernel_util_micro.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/kernels/fully_connected_common.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/kernels/fully_connected.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/kernels/softmax_common.cc"
            "${EI_MODEL_DIR}/edge-impulse-sdk/tensorflow/lite/micro/kernels/softmax.cc"
        )
    endif()
endif()

# Build the REQUIRES list — add esp-tflite-micro only for the TFLite backend
set(MAIN_REQUIRES
    imu_qmi8658
    hx711
    time_sync
    display_lvgl
    spi_coordinator
    esp_timer
    fatfs
    driver
)
if(CONFIG_PRODUCTION_MODE AND CONFIG_INFERENCE_MODEL_TFLM)
    list(APPEND MAIN_REQUIRES esp-tflite-micro)
endif()

idf_component_register(
    SRCS ${SRCS}
    INCLUDE_DIRS
        "include"
        "inference"
        "normalization"
        "tasks"
        "storage"
        "detection"
        "safety_output"
    REQUIRES ${MAIN_REQUIRES}
)

if(CONFIG_PRODUCTION_MODE AND NOT CONFIG_INFERENCE_MODEL_TFLM)
    # Edge Impulse backend: expose EI SDK headers and definitions
    target_include_directories(${COMPONENT_LIB} PRIVATE
        "${EI_MODEL_DIR}"
        "${EI_MODEL_DIR}/edge-impulse-sdk"
        "${EI_MODEL_DIR}/model-parameters"
        "${EI_MODEL_DIR}/tflite-model"
    )
    target_compile_definitions(${COMPONENT_LIB} PRIVATE
        EI_C_LINKAGE=1
    )
endif()
