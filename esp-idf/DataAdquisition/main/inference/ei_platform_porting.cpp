/*
 * @file ei_platform_porting.cpp
 * @brief ESP-IDF platform porting layer for Edge Impulse inferencing SDK
 */

#include <cstdarg>
#include <cstdio>
#include <cstdlib>

#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "edge-impulse-sdk/porting/ei_classifier_porting.h"

extern "C" {

EI_IMPULSE_ERROR ei_run_impulse_check_canceled()
{
    return EI_IMPULSE_OK;
}

void ei_serial_set_baudrate(int baudrate)
{
    (void)baudrate;
}

EI_IMPULSE_ERROR ei_sleep(int32_t time_ms)
{
    if (time_ms > 0) {
        vTaskDelay(pdMS_TO_TICKS(time_ms));
    }
    return EI_IMPULSE_OK;
}

uint64_t ei_read_timer_us()
{
    return static_cast<uint64_t>(esp_timer_get_time());
}

uint64_t ei_read_timer_ms()
{
    return ei_read_timer_us() / 1000U;
}

void ei_putchar(char c)
{
    putchar(c);
}

char ei_getchar(void)
{
    return 0;
}

void ei_printf(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
}

void ei_printf_float(float f)
{
    ei_printf("%f", f);
}

void *ei_malloc(size_t size)
{
    return malloc(size);
}

void *ei_calloc(size_t nitems, size_t size)
{
    return calloc(nitems, size);
}

void ei_free(void *ptr)
{
    free(ptr);
}

void DebugLog(const char *s)
{
    ei_printf("%s", s);
}

}
