/**
 * @file Battery.cpp
 * @brief Battery ADC acquisition, calibration, and 2S charge estimation.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#include "Battery.h"

#include <Arduino.h>

#include "pinout.h"

/* ADC correction applied after the resistor-divider calculation. */
static float s_voltage_gain = 1.0f;
static float s_voltage_offset = 0.0f;
static float s_divider_ratio = BATTERY_DIVIDER_RATIO;
static bool s_initialized = false;

/* Interpolate between two points on the approximate Li-ion discharge curve. */
static uint8_t interpolate_percentage(float voltage,
                                      float voltage_low,
                                      float voltage_high,
                                      uint8_t percent_low,
                                      uint8_t percent_high)
{
    const float position =
        (voltage - voltage_low) / (voltage_high - voltage_low);
    const float percentage = percent_low +
        position * (float)(percent_high - percent_low);
    return (uint8_t)(percentage + 0.5f);
}

battery_status_t battery_begin(void)
{
    /*
     * An 8.4 V 2S battery produces about 2.08 V after the 1M/330k divider.
     * Use the ESP32's widest ADC range because a full 2S pack can place
     * roughly 2.08 V on the ADC with the current nominal divider.
     */
    pinMode(PIN_VBAT_SENSE, INPUT);
    analogReadResolution(12);
    analogSetPinAttenuation(PIN_VBAT_SENSE, ADC_11db);

    /* Discard the first conversion after changing ADC configuration. */
    (void)analogRead(PIN_VBAT_SENSE);
    s_initialized = true;
    return BATTERY_OK;
}

battery_status_t battery_set_calibration(float gain, float offset_volts)
{
    if (gain <= 0.0f) {
        return BATTERY_ERROR_INVALID_ARGUMENT;
    }
    s_voltage_gain = gain;
    s_voltage_offset = offset_volts;
    return BATTERY_OK;
}

battery_status_t battery_set_divider(float r1_ohms, float r2_ohms)
{
    if (r1_ohms <= 0.0f || r2_ohms <= 0.0f) return BATTERY_ERROR_INVALID_ARGUMENT;
    s_divider_ratio = (r1_ohms + r2_ohms) / r2_ohms;
    return BATTERY_OK;
}

battery_status_t battery_read(battery_measurement_t *measurement)
{
    return battery_read_samples(measurement, BATTERY_DEFAULT_SAMPLES);
}

battery_status_t battery_read_samples(battery_measurement_t *measurement,
                                      uint8_t sample_count)
{
    if (measurement == nullptr || sample_count == 0U) {
        return BATTERY_ERROR_INVALID_ARGUMENT;
    }
    if (!s_initialized) {
        return BATTERY_ERROR_NOT_INITIALIZED;
    }

    uint32_t millivolt_sum = 0;

    /* Averaging reduces noise from the ADC and the high-value divider. */
    for (uint8_t i = 0; i < sample_count; ++i) {
        millivolt_sum += analogReadMilliVolts(PIN_VBAT_SENSE);
        delayMicroseconds(250);
    }

    /* Raw ADC is diagnostic only; avoid a second conversion for every sample. */
    measurement->adc_raw = (uint16_t)analogRead(PIN_VBAT_SENSE);
    measurement->adc_millivolts = millivolt_sum / sample_count;
    if (measurement->adc_raw == 0U && measurement->adc_millivolts == 0U) {
        measurement->voltage = 0.0f;
        measurement->percentage = 0U;
        measurement->level = BATTERY_LEVEL_CRITICAL;
        return BATTERY_ERROR_ADC;
    }

    const float adc_voltage = measurement->adc_millivolts / 1000.0f;
    measurement->voltage =
        (adc_voltage * s_divider_ratio * s_voltage_gain) +
        s_voltage_offset;
    measurement->percentage =
        battery_percentage_from_voltage(measurement->voltage);
    measurement->level = battery_level_from_voltage(measurement->voltage);
    return BATTERY_OK;
}

uint8_t battery_percentage_from_voltage(float voltage)
{
    /* Estimate SOC from per-cell resting voltage, independent of series count. */
    const float cell = voltage / (float)BATTERY_SERIES_CELLS;
    if (cell >= 4.20f) return 100U;
    if (cell >= 4.00f) return interpolate_percentage(cell, 4.00f, 4.20f, 80U, 100U);
    if (cell >= 3.85f) return interpolate_percentage(cell, 3.85f, 4.00f, 60U, 80U);
    if (cell >= 3.75f) return interpolate_percentage(cell, 3.75f, 3.85f, 40U, 60U);
    if (cell >= 3.65f) return interpolate_percentage(cell, 3.65f, 3.75f, 20U, 40U);
    if (cell >= 3.50f) return interpolate_percentage(cell, 3.50f, 3.65f, 10U, 20U);
    if (cell >= 3.20f) return interpolate_percentage(cell, 3.20f, 3.50f, 0U, 10U);
    return 0U;
}

battery_level_t battery_level_from_voltage(float voltage)
{
    if (voltage >= BATTERY_FULL_VOLTAGE) return BATTERY_LEVEL_FULL;
    if (voltage >= BATTERY_LOW_VOLTAGE) return BATTERY_LEVEL_NORMAL;
    if (voltage >= BATTERY_CRITICAL_VOLTAGE) return BATTERY_LEVEL_LOW;
    return BATTERY_LEVEL_CRITICAL;
}

const char *battery_status_string(battery_status_t status)
{
    switch (status) {
        case BATTERY_OK:                     return "OK";
        case BATTERY_ERROR_INVALID_ARGUMENT: return "invalid argument";
        case BATTERY_ERROR_NOT_INITIALIZED:  return "not initialized";
        case BATTERY_ERROR_ADC:              return "ADC reading failed";
        default:                             return "unknown error";
    }
}

const char *battery_level_string(battery_level_t level)
{
    switch (level) {
        case BATTERY_LEVEL_CRITICAL: return "critical";
        case BATTERY_LEVEL_LOW:      return "low";
        case BATTERY_LEVEL_NORMAL:   return "normal";
        case BATTERY_LEVEL_FULL:     return "full";
        default:                     return "unknown";
    }
}
