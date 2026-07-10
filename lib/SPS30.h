/**
 * @file SPS30.h
 * @brief Public interface for the Sensirion SPS30 particle sensor.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#ifndef SPS30_H
#define SPS30_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SPS30_DEFAULT_ADDRESS 0x69U

typedef enum {
    SPS30_OK = 0,
    SPS30_ERROR_INVALID_ARGUMENT,
    SPS30_ERROR_NOT_INITIALIZED,
    SPS30_ERROR_I2C,
    SPS30_ERROR_CRC,
    SPS30_ERROR_NOT_READY
} sps30_status_t;

typedef struct {
    float pm1_0;
    float pm2_5;
    float pm4_0;
    float pm10;
    float particles_0_5um;
    float particles_1_0um;
    float particles_2_5um;
    float particles_4_0um;
    float particles_10um;
    float typical_particle_size_um;
} sps30_measurement_t;

sps30_status_t sps30_begin(void);
bool sps30_is_connected(void);
sps30_status_t sps30_start_measurement(void);
sps30_status_t sps30_data_ready(bool *ready);
sps30_status_t sps30_read(sps30_measurement_t *measurement);
sps30_status_t sps30_stop_measurement(void);
sps30_status_t sps30_sleep(void);
const char *sps30_status_string(sps30_status_t status);

#ifdef __cplusplus
}
#endif
#endif
