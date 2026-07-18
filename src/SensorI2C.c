#include "SensorI2C.h"

#include <stdbool.h>
#include "driver/i2c.h"

#define SENSOR_I2C_PORT I2C_NUM_0

static bool s_installed = false;
static int s_sda_pin = -1;
static int s_scl_pin = -1;
static uint32_t s_frequency_hz = 0;

esp_err_t sensor_i2c_begin(int sda_pin, int scl_pin, uint32_t frequency_hz)
{
    if (sda_pin < 0 || scl_pin < 0 || frequency_hz == 0U) {
        return ESP_ERR_INVALID_ARG;
    }

    if (s_installed) {
        return sda_pin == s_sda_pin && scl_pin == s_scl_pin &&
                       frequency_hz == s_frequency_hz
            ? ESP_OK
            : ESP_ERR_INVALID_STATE;
    }

    const i2c_config_t config = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = (gpio_num_t)sda_pin,
        .scl_io_num = (gpio_num_t)scl_pin,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = frequency_hz,
        .clk_flags = 0
    };

    esp_err_t result = i2c_param_config(SENSOR_I2C_PORT, &config);
    if (result != ESP_OK) return result;

    result = i2c_driver_install(SENSOR_I2C_PORT, config.mode, 0, 0, 0);
    if (result == ESP_OK) {
        s_installed = true;
        s_sda_pin = sda_pin;
        s_scl_pin = scl_pin;
        s_frequency_hz = frequency_hz;
    }
    return result;
}
