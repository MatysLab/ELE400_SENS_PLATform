/**
 * @file IPS.h
 * @brief Public interface for the existing I2C particle-sensor protocol.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#ifndef IPS_H
#define IPS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Default 7-bit I2C address of the PMSA003I/IPS sensor. */
#define IPS_DEFAULT_ADDRESS 0x12U
#define IPS_FRAME_SIZE      32U

typedef enum {
    IPS_OK = 0,                    /**< Operation completed successfully. */
    IPS_ERROR_INVALID_ARGUMENT,   /**< A pointer or configuration was invalid. */
    IPS_ERROR_NOT_INITIALIZED,    /**< ips_begin() has not been called. */
    IPS_ERROR_I2C,                /**< The I2C transaction failed. */
    IPS_ERROR_BAD_HEADER,         /**< Frame did not begin with 0x42, 0x4D. */
    IPS_ERROR_BAD_LENGTH,         /**< Sensor returned an unexpected length. */
    IPS_ERROR_CHECKSUM,           /**< Frame data was corrupted or incomplete. */
    IPS_ERROR_SENSOR              /**< Sensor's internal error byte is nonzero. */
} ips_status_t;

/** One complete measurement frame from the sensor. */
typedef struct {
    /* Factory/calibration-environment mass concentration, in ug/m3. */
    uint16_t pm1_0_standard;
    uint16_t pm2_5_standard;
    uint16_t pm10_standard;

    /* Atmospheric-environment mass concentration, in ug/m3. */
    uint16_t pm1_0_atmospheric;
    uint16_t pm2_5_atmospheric;
    uint16_t pm10_atmospheric;

    /* Particle counts per 0.1 litre of air. Each value is cumulative. */
    uint16_t particles_0_3um;
    uint16_t particles_0_5um;
    uint16_t particles_1_0um;
    uint16_t particles_2_5um;
    uint16_t particles_5_0um;
    uint16_t particles_10um;

    uint8_t firmware_version; /**< Firmware version reported by the sensor. */
    uint8_t sensor_error;     /**< Raw sensor error/status byte. */
    uint16_t checksum;        /**< Checksum received with this frame. */
} ips_measurement_t;

/**
 * Configure the ESP32 I2C controller and sensor.
 * Call once from setup(). Internal pull-ups are enabled, but external
 * 4.7k pull-ups to 3.3 V are recommended for a reliable I2C bus.
 */
ips_status_t ips_begin(int sda_pin, int scl_pin, uint32_t frequency_hz);

/** Same as ips_begin(), with a non-default 7-bit device address. */
ips_status_t ips_begin_address(int sda_pin, int scl_pin,
                               uint32_t frequency_hz, uint8_t address);

/** Return true when the sensor acknowledges its I2C address. */
bool ips_is_connected(void);

/** Read, validate, and decode one complete 32-byte sensor frame. */
ips_status_t ips_read(ips_measurement_t *measurement);

/** Return a short printable description of a library status code. */
const char *ips_status_string(ips_status_t status);

#ifdef __cplusplus
}
#endif

#endif /* IPS_H */
