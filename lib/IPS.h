/**
 * @file IPS.h
 * @brief Piera IPS-7100 I2C particle-sensor interface.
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

/** Fixed 7-bit I2C address used by the IPS-7100. */
#define IPS_DEFAULT_ADDRESS       0x4BU
#define IPS_BIN_COUNT             7U
#define IPS_V1_PC_RESPONSE_SIZE   29U
#define IPS_V1_PM_RESPONSE_SIZE   29U
#define IPS_V2_PC_RESPONSE_SIZE   30U
#define IPS_V2_PM_RESPONSE_SIZE   32U
#define IPS_READ_SPACING_MS       100U
#define IPS_WARMUP_MS             5000U
#define IPS_SAMPLE_TIME_MS        1000U

typedef enum {
    IPS_OK = 0,                    /**< Operation completed successfully. */
    IPS_ERROR_INVALID_ARGUMENT,   /**< A pointer or configuration was invalid. */
    IPS_ERROR_NOT_INITIALIZED,    /**< ips_begin() has not been called. */
    IPS_ERROR_I2C,                /**< The I2C transaction failed. */
    IPS_ERROR_BAD_RESPONSE,       /**< The response contained invalid data. */
    IPS_ERROR_BAD_LENGTH,         /**< Sensor returned an unexpected length. */
    IPS_ERROR_CHECKSUM,           /**< Response failed its XOR or CRC check. */
    IPS_ERROR_UNSUPPORTED_UNIT    /**< Data is not configured as #/L and ug/m3. */
} ips_status_t;

/**
 * One IPS-7100 measurement. Particle counts default to #/L and PM values
 * default to ug/m3 unless the sensor's persistent data-unit setting changed.
 */
typedef struct {
    uint32_t particles_0_1um;
    uint32_t particles_0_3um;
    uint32_t particles_0_5um;
    uint32_t particles_1_0um;
    uint32_t particles_2_5um;
    uint32_t particles_5_0um;
    uint32_t particles_10um;

    float pm0_1;
    float pm0_3;
    float pm0_5;
    float pm1_0;
    float pm2_5;
    float pm5_0;
    float pm10;

    uint8_t protocol_version;     /**< 1=V1.0.2 XOR, 2=newer CRC-16 format. */
    uint8_t data_unit;            /**< Must be 0 for #/L and ug/m3. */
    uint16_t event_info;          /**< Newer protocol event value; 0 on V1.0.2. */
    uint16_t particle_checksum;   /**< XOR or CRC-16 returned by command 0x11. */
    uint16_t pm_checksum;         /**< XOR or CRC-16 returned by command 0x12. */
} ips_measurement_t;

/** Configure or join the I2C bus and confirm that address 0x4B responds. */
ips_status_t ips_begin(int sda_pin, int scl_pin, uint32_t frequency_hz);

/** Same as ips_begin(), with a non-default 7-bit address for diagnostics. */
ips_status_t ips_begin_address(int sda_pin, int scl_pin,
                               uint32_t frequency_hz, uint8_t address);

/** Return true when the configured sensor address acknowledges. */
bool ips_is_connected(void);

/** Return 0 before detection, 1 for V1.0.2 XOR, or 2 for newer CRC-16. */
uint8_t ips_protocol_version(void);

/** Leave sensor power-saving mode. Allow IPS_WARMUP_MS before sampling. */
ips_status_t ips_wake(void);

/** Detect protocol, normalize units, and start sampling. */
ips_status_t ips_start_measurement(void);

/** Stop IPS sampling without entering power-saving mode. */
ips_status_t ips_stop_measurement(void);

/** Enter power-saving mode, disabling the fan, laser, and sensing circuit. */
ips_status_t ips_sleep(void);

/** Read 0x11/0x12 with the detected format and decode all seven bins. */
ips_status_t ips_read(ips_measurement_t *measurement);

/** Return a short printable description of a library status code. */
const char *ips_status_string(ips_status_t status);

#ifdef __cplusplus
}
#endif

#endif /* IPS_H */
