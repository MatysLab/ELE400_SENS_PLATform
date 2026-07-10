/**
 * @file SHT4x.h
 * @brief Public interface for SHT4x temperature and humidity sensors.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#ifndef SHT4X_H
#define SHT4X_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SHT4X_DEFAULT_ADDRESS 0x44U

typedef enum {
    SHT4X_OK = 0,
    SHT4X_ERROR_INVALID_ARGUMENT,
    SHT4X_ERROR_NOT_INITIALIZED,
    SHT4X_ERROR_I2C,
    SHT4X_ERROR_CRC
} sht4x_status_t;

typedef enum {
    SHT4X_PRECISION_HIGH = 0,
    SHT4X_PRECISION_MEDIUM,
    SHT4X_PRECISION_LOW
} sht4x_precision_t;

typedef enum {
    SHT4X_HEATER_200MW_1S = 0,
    SHT4X_HEATER_200MW_100MS,
    SHT4X_HEATER_110MW_1S,
    SHT4X_HEATER_110MW_100MS,
    SHT4X_HEATER_20MW_1S,
    SHT4X_HEATER_20MW_100MS
} sht4x_heater_t;

typedef struct {
    uint16_t raw_temperature;
    uint16_t raw_humidity;
    float temperature_c;
    float temperature_f;
    float humidity_percent;
    float dew_point_c;
} sht4x_measurement_t;

/** Configure or join the project I2C bus using address 0x44. */
sht4x_status_t sht4x_begin(int sda_pin, int scl_pin, uint32_t frequency_hz);

/** Configure or join the bus using another supported SHT4x address. */
sht4x_status_t sht4x_begin_address(int sda_pin, int scl_pin,
                                   uint32_t frequency_hz, uint8_t address);

bool sht4x_is_connected(void);

/** Measure temperature and humidity at the requested repeatability. */
sht4x_status_t sht4x_read(sht4x_measurement_t *measurement,
                          sht4x_precision_t precision);

/** Convenience function for the datasheet-recommended high precision mode. */
sht4x_status_t sht4x_read_high_precision(sht4x_measurement_t *measurement);

/** Read the factory-programmed 32-bit sensor serial number. */
sht4x_status_t sht4x_read_serial_number(uint32_t *serial_number);

/** Reset the sensor and wait until it is ready (maximum 1 ms). */
sht4x_status_t sht4x_soft_reset(void);

/**
 * Run one heater pulse and return the measurement taken before heater-off.
 * Datasheet limits: heater duty cycle below 10%, ambient below 65 degrees C.
 */
sht4x_status_t sht4x_run_heater(sht4x_heater_t heater,
                                sht4x_measurement_t *measurement);

const char *sht4x_status_string(sht4x_status_t status);

#ifdef __cplusplus
}
#endif

#endif /* SHT4X_H */
