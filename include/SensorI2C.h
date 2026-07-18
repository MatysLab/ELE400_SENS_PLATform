#ifndef SENSOR_I2C_H
#define SENSOR_I2C_H

#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Configure and install the sensor I2C bus once, then share it. */
esp_err_t sensor_i2c_begin(int sda_pin, int scl_pin, uint32_t frequency_hz);

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_I2C_H */
