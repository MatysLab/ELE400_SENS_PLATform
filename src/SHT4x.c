/**
 * @file SHT4x.c
 * @brief I2C driver for SHT4x temperature and humidity sensors.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#include "SHT4x.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

#include "driver/i2c.h"
#include "esp_err.h"

#define SHT4X_I2C_PORT       I2C_NUM_0
#define SHT4X_TIMEOUT_MS     1000U
#define SHT4X_RESPONSE_SIZE  6U

#define SHT4X_CMD_HIGH_PRECISION    0xFDU
#define SHT4X_CMD_MEDIUM_PRECISION  0xF6U
#define SHT4X_CMD_LOW_PRECISION     0xE0U
#define SHT4X_CMD_SERIAL_NUMBER     0x89U
#define SHT4X_CMD_SOFT_RESET        0x94U

static uint8_t s_address = SHT4X_DEFAULT_ADDRESS;
static bool s_initialized = false;

static uint16_t read_u16_be(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
}

/* Sensirion CRC-8: polynomial 0x31, initial value 0xFF, no final XOR. */
static uint8_t calculate_crc(const uint8_t *data, size_t length)
{
    uint8_t crc = 0xFFU;
    for (size_t byte = 0; byte < length; ++byte) {
        crc ^= data[byte];
        for (uint8_t bit = 0; bit < 8U; ++bit) {
            crc = (crc & 0x80U) != 0U
                ? (uint8_t)((crc << 1) ^ 0x31U)
                : (uint8_t)(crc << 1);
        }
    }
    return crc;
}

static sht4x_status_t write_command(uint8_t command)
{
    const esp_err_t result = i2c_master_write_to_device(
        SHT4X_I2C_PORT, s_address, &command, 1,
        pdMS_TO_TICKS(SHT4X_TIMEOUT_MS));
    return result == ESP_OK ? SHT4X_OK : SHT4X_ERROR_I2C;
}

static void decode_measurement(const uint8_t response[SHT4X_RESPONSE_SIZE],
                               sht4x_measurement_t *measurement)
{
    measurement->raw_temperature = read_u16_be(&response[0]);
    measurement->raw_humidity = read_u16_be(&response[3]);

    const float scale = 65535.0f;
    measurement->temperature_c =
        -45.0f + 175.0f * measurement->raw_temperature / scale;
    measurement->temperature_f =
        -49.0f + 315.0f * measurement->raw_temperature / scale;
    measurement->humidity_percent =
        -6.0f + 125.0f * measurement->raw_humidity / scale;

    /* Crop non-physical humidity as recommended in datasheet section 4.6. */
    if (measurement->humidity_percent < 0.0f) {
        measurement->humidity_percent = 0.0f;
    } else if (measurement->humidity_percent > 100.0f) {
        measurement->humidity_percent = 100.0f;
    }

    /* Magnus approximation for dew point; avoid log(0) at 0% RH. */
    if (measurement->humidity_percent <= 0.0f) {
        measurement->dew_point_c = -INFINITY;
    } else {
        const float a = 17.62f;
        const float b = 243.12f;
        const float gamma = logf(measurement->humidity_percent / 100.0f) +
            (a * measurement->temperature_c) /
            (b + measurement->temperature_c);
        measurement->dew_point_c = (b * gamma) / (a - gamma);
    }
}

static sht4x_status_t read_response(uint32_t wait_ms,
                                    sht4x_measurement_t *measurement)
{
    vTaskDelay(pdMS_TO_TICKS(wait_ms));

    uint8_t response[SHT4X_RESPONSE_SIZE] = {0};
    const esp_err_t result = i2c_master_read_from_device(
        SHT4X_I2C_PORT, s_address, response, sizeof(response),
        pdMS_TO_TICKS(SHT4X_TIMEOUT_MS));
    if (result != ESP_OK) {
        return SHT4X_ERROR_I2C;
    }
    if (calculate_crc(&response[0], 2) != response[2] ||
        calculate_crc(&response[3], 2) != response[5]) {
        return SHT4X_ERROR_CRC;
    }

    decode_measurement(response, measurement);
    return SHT4X_OK;
}

sht4x_status_t sht4x_begin(int sda_pin, int scl_pin, uint32_t frequency_hz)
{
    return sht4x_begin_address(sda_pin, scl_pin, frequency_hz,
                               SHT4X_DEFAULT_ADDRESS);
}

sht4x_status_t sht4x_begin_address(int sda_pin, int scl_pin,
                                   uint32_t frequency_hz, uint8_t address)
{
    if (sda_pin < 0 || scl_pin < 0 || frequency_hz == 0U || address > 0x7FU) {
        return SHT4X_ERROR_INVALID_ARGUMENT;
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

    if (i2c_param_config(SHT4X_I2C_PORT, &config) != ESP_OK) {
        return SHT4X_ERROR_I2C;
    }

    /* ESP_ERR_INVALID_STATE means another library already installed this bus. */
    const esp_err_t install_result =
        i2c_driver_install(SHT4X_I2C_PORT, config.mode, 0, 0, 0);
    if (install_result != ESP_OK && install_result != ESP_ERR_INVALID_STATE) {
        return SHT4X_ERROR_I2C;
    }

    s_address = address;
    s_initialized = true;
    vTaskDelay(pdMS_TO_TICKS(1));
    return sht4x_is_connected() ? SHT4X_OK : SHT4X_ERROR_I2C;
}

bool sht4x_is_connected(void)
{
    if (!s_initialized) return false;
    i2c_cmd_handle_t command = i2c_cmd_link_create();
    if (command == NULL) return false;
    i2c_master_start(command);
    i2c_master_write_byte(command, (uint8_t)(s_address << 1), true);
    i2c_master_stop(command);
    const esp_err_t result = i2c_master_cmd_begin(
        SHT4X_I2C_PORT, command, pdMS_TO_TICKS(SHT4X_TIMEOUT_MS));
    i2c_cmd_link_delete(command);
    return result == ESP_OK;
}

sht4x_status_t sht4x_read(sht4x_measurement_t *measurement,
                          sht4x_precision_t precision)
{
    if (measurement == NULL) return SHT4X_ERROR_INVALID_ARGUMENT;
    memset(measurement, 0, sizeof(*measurement));
    if (!s_initialized) return SHT4X_ERROR_NOT_INITIALIZED;

    uint8_t command;
    uint32_t wait_ms;
    switch (precision) {
        case SHT4X_PRECISION_HIGH:
            command = SHT4X_CMD_HIGH_PRECISION;
            wait_ms = 10U;
            break;
        case SHT4X_PRECISION_MEDIUM:
            command = SHT4X_CMD_MEDIUM_PRECISION;
            wait_ms = 5U;
            break;
        case SHT4X_PRECISION_LOW:
            command = SHT4X_CMD_LOW_PRECISION;
            wait_ms = 2U;
            break;
        default:
            return SHT4X_ERROR_INVALID_ARGUMENT;
    }

    const sht4x_status_t status = write_command(command);
    return status == SHT4X_OK ? read_response(wait_ms, measurement) : status;
}

sht4x_status_t sht4x_read_high_precision(sht4x_measurement_t *measurement)
{
    return sht4x_read(measurement, SHT4X_PRECISION_HIGH);
}

sht4x_status_t sht4x_read_serial_number(uint32_t *serial_number)
{
    if (serial_number == NULL) return SHT4X_ERROR_INVALID_ARGUMENT;
    *serial_number = 0U;
    if (!s_initialized) return SHT4X_ERROR_NOT_INITIALIZED;

    sht4x_status_t status = write_command(SHT4X_CMD_SERIAL_NUMBER);
    if (status != SHT4X_OK) return status;
    vTaskDelay(pdMS_TO_TICKS(1));

    uint8_t response[SHT4X_RESPONSE_SIZE] = {0};
    if (i2c_master_read_from_device(SHT4X_I2C_PORT, s_address,
        response, sizeof(response), pdMS_TO_TICKS(SHT4X_TIMEOUT_MS)) != ESP_OK) {
        return SHT4X_ERROR_I2C;
    }
    if (calculate_crc(&response[0], 2) != response[2] ||
        calculate_crc(&response[3], 2) != response[5]) {
        return SHT4X_ERROR_CRC;
    }
    *serial_number = ((uint32_t)read_u16_be(&response[0]) << 16) |
                     read_u16_be(&response[3]);
    return SHT4X_OK;
}

sht4x_status_t sht4x_soft_reset(void)
{
    if (!s_initialized) return SHT4X_ERROR_NOT_INITIALIZED;
    const sht4x_status_t status = write_command(SHT4X_CMD_SOFT_RESET);
    if (status == SHT4X_OK) vTaskDelay(pdMS_TO_TICKS(1));
    return status;
}

sht4x_status_t sht4x_run_heater(sht4x_heater_t heater,
                                sht4x_measurement_t *measurement)
{
    static const uint8_t commands[] = {0x39U, 0x32U, 0x2FU,
                                       0x24U, 0x1EU, 0x15U};
    if (measurement == NULL || heater > SHT4X_HEATER_20MW_100MS) {
        return SHT4X_ERROR_INVALID_ARGUMENT;
    }
    memset(measurement, 0, sizeof(*measurement));
    if (!s_initialized) return SHT4X_ERROR_NOT_INITIALIZED;

    const sht4x_status_t status = write_command(commands[heater]);
    if (status != SHT4X_OK) return status;
    const bool long_pulse = (heater == SHT4X_HEATER_200MW_1S ||
                             heater == SHT4X_HEATER_110MW_1S ||
                             heater == SHT4X_HEATER_20MW_1S);
    return read_response(long_pulse ? 1100U : 110U, measurement);
}

const char *sht4x_status_string(sht4x_status_t status)
{
    switch (status) {
        case SHT4X_OK:                     return "OK";
        case SHT4X_ERROR_INVALID_ARGUMENT: return "invalid argument";
        case SHT4X_ERROR_NOT_INITIALIZED:  return "not initialized";
        case SHT4X_ERROR_I2C:              return "I2C communication error";
        case SHT4X_ERROR_CRC:              return "CRC mismatch";
        default:                           return "unknown error";
    }
}
