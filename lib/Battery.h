/**
 * @file Battery.h
 * @brief Public battery-monitoring interface and 2S voltage thresholds.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#ifndef BATTERY_H
#define BATTERY_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Voltage divider: VBAT -- R1 -- ADC -- R2 -- GND.
 * TODO: replace these two nominal values with the final fitted resistors.
 */
#define BATTERY_R1_OHMS             1000000.0f
#define BATTERY_R2_OHMS              330000.0f
#define BATTERY_DIVIDER_RATIO      \
    ((BATTERY_R1_OHMS + BATTERY_R2_OHMS) / BATTERY_R2_OHMS)

#define BATTERY_DEFAULT_SAMPLES          16U
#define BATTERY_SERIES_CELLS               2U
#define BATTERY_FULL_VOLTAGE              8.40f
#define BATTERY_LOW_VOLTAGE               7.00f
#define BATTERY_CRITICAL_VOLTAGE          6.60f
#define BATTERY_EMPTY_VOLTAGE             6.40f

typedef enum {
    BATTERY_OK = 0,
    BATTERY_ERROR_INVALID_ARGUMENT,
    BATTERY_ERROR_NOT_INITIALIZED,
    BATTERY_ERROR_ADC
} battery_status_t;

typedef enum {
    BATTERY_LEVEL_UNKNOWN = 0,
    BATTERY_LEVEL_CRITICAL,
    BATTERY_LEVEL_LOW,
    BATTERY_LEVEL_NORMAL,
    BATTERY_LEVEL_FULL
} battery_level_t;

typedef struct {
    uint16_t adc_raw;          /**< Averaged 12-bit ADC reading. */
    uint32_t adc_millivolts;   /**< Calibrated voltage at GPIO2. */
    float voltage;             /**< Calculated voltage before the divider. */
    uint8_t percentage;        /**< Approximate single-cell Li-ion charge. */
    battery_level_t level;
} battery_measurement_t;

/** Configure the schematic's VBAT_SENSE ADC input. */
battery_status_t battery_begin(void);

/**
 * Apply optional board calibration: corrected = measured * gain + offset.
 * Use gain=1.0 and offset=0.0 for the schematic's nominal resistor values.
 */
battery_status_t battery_set_calibration(float gain, float offset_volts);
battery_status_t battery_set_divider(float r1_ohms, float r2_ohms);

/** Read the default number of ADC samples and calculate battery information. */
battery_status_t battery_read(battery_measurement_t *measurement);

/** Read a caller-selected number of averaged ADC samples (1 to 255). */
battery_status_t battery_read_samples(battery_measurement_t *measurement,
                                      uint8_t sample_count);

/** Convert the configured 2S Li-ion pack voltage to approximately 0-100%. */
uint8_t battery_percentage_from_voltage(float voltage);

/** Classify a measured battery voltage. */
battery_level_t battery_level_from_voltage(float voltage);

const char *battery_status_string(battery_status_t status);
const char *battery_level_string(battery_level_t level);

#ifdef __cplusplus
}
#endif

#endif /* BATTERY_H */
