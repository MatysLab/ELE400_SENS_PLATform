/**
 * @file IPS.c
 * @brief Piera IPS-7100 request/response I2C driver.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#include "IPS.h"

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "driver/i2c.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "IPSProtocol.h"
#include "SensorI2C.h"

#define IPS_I2C_PORT          I2C_NUM_0
#define IPS_TIMEOUT_MS        1000U
#define IPS_COMMAND_START     0x10U
#define IPS_COMMAND_READ_PC   0x11U
#define IPS_COMMAND_READ_PM   0x12U
#define IPS_COMMAND_POWER     0x23U

typedef enum {
    IPS_PROTOCOL_UNKNOWN = 0,
    IPS_PROTOCOL_V1_XOR = 1,
    IPS_PROTOCOL_V2_CRC = 2
} ips_protocol_t;

static uint8_t s_address = IPS_DEFAULT_ADDRESS;
static bool s_initialized = false;
static ips_protocol_t s_protocol = IPS_PROTOCOL_UNKNOWN;

static ips_status_t write_parameter(uint8_t command, uint8_t parameter)
{
    const uint8_t request[] = {command, parameter};
    const esp_err_t result = i2c_master_write_to_device(
        IPS_I2C_PORT, s_address, request, sizeof(request),
        pdMS_TO_TICKS(IPS_TIMEOUT_MS));
    return result == ESP_OK ? IPS_OK : IPS_ERROR_I2C;
}

static ips_status_t read_polling_response(uint8_t command, uint8_t *response,
                                          size_t response_size)
{
    /*
     * The IPS is a polling device. Its firmware latches the command on STOP
     * and needs time to prepare the response before the separate read.
     */
    esp_err_t result = i2c_master_write_to_device(
        IPS_I2C_PORT, s_address, &command, 1U,
        pdMS_TO_TICKS(IPS_TIMEOUT_MS));
    if (result != ESP_OK) {
        return IPS_ERROR_I2C;
    }
    vTaskDelay(pdMS_TO_TICKS(IPS_READ_SPACING_MS));
    result = i2c_master_read_from_device(
        IPS_I2C_PORT, s_address, response, response_size,
        pdMS_TO_TICKS(IPS_TIMEOUT_MS));
    return result == ESP_OK ? IPS_OK : IPS_ERROR_I2C;
}

static ips_status_t read_v1_measurement(uint8_t command, uint8_t *response,
                                        size_t response_size)
{
    ips_status_t status = read_polling_response(command, response, response_size);
    if (status != IPS_OK) {
        return status;
    }
    const uint8_t calculated = ips_protocol_xor(response, response_size - 1U);
    return calculated == response[response_size - 1U]
        ? IPS_OK : IPS_ERROR_CHECKSUM;
}

static ips_status_t read_v2_crc(uint8_t command, uint8_t *response,
                                size_t response_size)
{
    ips_status_t status = read_polling_response(command, response, response_size);
    if (status != IPS_OK) {
        return status;
    }
    const uint16_t calculated = ips_protocol_crc16(response, response_size - 2U);
    const uint16_t received = ips_protocol_u16_be(&response[response_size - 2U]);
    return calculated == received ? IPS_OK : IPS_ERROR_CHECKSUM;
}

static void print_checksum_diagnostic(const char *label,
                                      const uint8_t *response,
                                      size_t response_size)
{
    printf("IPS-7100 %s checksum diagnostic (%u bytes):",
           label, (unsigned int)response_size);
    for (size_t i = 0; i < response_size; ++i) {
        printf(" %02X", response[i]);
    }
    printf(" | XOR calc=%02X recv=%02X",
           ips_protocol_xor(response, response_size - 1U),
           response[response_size - 1U]);
    if (response_size >= 30U) {
        printf(" | CRC calc=%04X recv=%04X",
               ips_protocol_crc16(response, response_size - 2U),
               ips_protocol_u16_be(&response[response_size - 2U]));
    }
    printf("\n");
}

ips_status_t ips_begin(int sda_pin, int scl_pin, uint32_t frequency_hz)
{
    return ips_begin_address(sda_pin, scl_pin, frequency_hz,
                             IPS_DEFAULT_ADDRESS);
}

ips_status_t ips_begin_address(int sda_pin, int scl_pin,
                               uint32_t frequency_hz, uint8_t address)
{
    if (sda_pin < 0 || scl_pin < 0 || frequency_hz == 0U || address > 0x7FU) {
        return IPS_ERROR_INVALID_ARGUMENT;
    }
    if (sensor_i2c_begin(sda_pin, scl_pin, frequency_hz) != ESP_OK) {
        return IPS_ERROR_I2C;
    }

    s_address = address;
    s_initialized = true;
    s_protocol = IPS_PROTOCOL_UNKNOWN;
    return ips_is_connected() ? IPS_OK : IPS_ERROR_I2C;
}

bool ips_is_connected(void)
{
    if (!s_initialized) {
        return false;
    }

    i2c_cmd_handle_t command = i2c_cmd_link_create();
    if (command == NULL) {
        return false;
    }
    i2c_master_start(command);
    i2c_master_write_byte(command, (uint8_t)(s_address << 1U), true);
    i2c_master_stop(command);
    const esp_err_t result = i2c_master_cmd_begin(
        IPS_I2C_PORT, command, pdMS_TO_TICKS(IPS_TIMEOUT_MS));
    i2c_cmd_link_delete(command);
    return result == ESP_OK;
}

uint8_t ips_protocol_version(void)
{
    return (uint8_t)s_protocol;
}

ips_status_t ips_wake(void)
{
    if (!s_initialized) {
        return IPS_ERROR_NOT_INITIALIZED;
    }
    return write_parameter(IPS_COMMAND_POWER, 0U);
}

ips_status_t ips_start_measurement(void)
{
    if (!s_initialized) {
        return IPS_ERROR_NOT_INITIALIZED;
    }
    /* Parameter 3 requests the datasheet-defined 1,000 ms sample. */
    return write_parameter(IPS_COMMAND_START, 3U);
}

ips_status_t ips_stop_measurement(void)
{
    if (!s_initialized) {
        return IPS_ERROR_NOT_INITIALIZED;
    }
    return write_parameter(IPS_COMMAND_START, 0U);
}

ips_status_t ips_sleep(void)
{
    if (!s_initialized) {
        return IPS_ERROR_NOT_INITIALIZED;
    }
    return write_parameter(IPS_COMMAND_POWER, 1U);
}

ips_status_t ips_read(ips_measurement_t *measurement)
{
    if (measurement == NULL) {
        return IPS_ERROR_INVALID_ARGUMENT;
    }
    memset(measurement, 0, sizeof(*measurement));
    if (!s_initialized) {
        return IPS_ERROR_NOT_INITIALIZED;
    }

    uint8_t pc_response[IPS_V2_PC_RESPONSE_SIZE] = {0};
    size_t pc_size = IPS_V2_PC_RESPONSE_SIZE;
    ips_status_t status = read_v2_crc(IPS_COMMAND_READ_PC, pc_response,
                                      pc_size);
    if (status == IPS_OK) {
        s_protocol = IPS_PROTOCOL_V2_CRC;
    } else {
        if (status == IPS_ERROR_CHECKSUM) {
            print_checksum_diagnostic("PC CRC", pc_response, pc_size);
        }
        vTaskDelay(pdMS_TO_TICKS(IPS_READ_SPACING_MS));
        memset(pc_response, 0, sizeof(pc_response));
        pc_size = IPS_V1_PC_RESPONSE_SIZE;
        status = read_v1_measurement(IPS_COMMAND_READ_PC, pc_response,
                                     pc_size);
        if (status == IPS_OK) {
            s_protocol = IPS_PROTOCOL_V1_XOR;
        } else {
            print_checksum_diagnostic("PC", pc_response, pc_size);
            s_protocol = IPS_PROTOCOL_UNKNOWN;
            return status;
        }
    }

    measurement->protocol_version = (uint8_t)s_protocol;
    /* Both supplied datasheet and factory configuration define unit 0. */
    measurement->data_unit = 0U;
    if (status != IPS_OK) {
        return status;
    }

    /* Conservative spacing between successive polling commands. */
    vTaskDelay(pdMS_TO_TICKS(IPS_READ_SPACING_MS));

    uint8_t pm_response[IPS_V2_PM_RESPONSE_SIZE] = {0};
    const size_t pm_size = s_protocol == IPS_PROTOCOL_V1_XOR
        ? IPS_V1_PM_RESPONSE_SIZE : IPS_V2_PM_RESPONSE_SIZE;
    status = s_protocol == IPS_PROTOCOL_V1_XOR
        ? read_v1_measurement(IPS_COMMAND_READ_PM, pm_response, pm_size)
        : read_v2_crc(IPS_COMMAND_READ_PM, pm_response, pm_size);
    if (status != IPS_OK) {
        print_checksum_diagnostic("PM", pm_response, pm_size);
        return status;
    }

    uint32_t *counts[] = {
        &measurement->particles_0_1um, &measurement->particles_0_3um,
        &measurement->particles_0_5um, &measurement->particles_1_0um,
        &measurement->particles_2_5um, &measurement->particles_5_0um,
        &measurement->particles_10um
    };
    float *pm_values[] = {
        &measurement->pm0_1, &measurement->pm0_3, &measurement->pm0_5,
        &measurement->pm1_0, &measurement->pm2_5, &measurement->pm5_0,
        &measurement->pm10
    };

    for (size_t i = 0; i < IPS_BIN_COUNT; ++i) {
        *counts[i] = ips_protocol_u32_be(&pc_response[i * 4U]);
        *pm_values[i] = ips_protocol_float_le(&pm_response[i * 4U]);
        if (!isfinite(*pm_values[i]) || *pm_values[i] < 0.0f) {
            memset(measurement, 0, sizeof(*measurement));
            return IPS_ERROR_BAD_RESPONSE;
        }
    }

    if (s_protocol == IPS_PROTOCOL_V1_XOR) {
        measurement->particle_checksum = pc_response[28];
        measurement->pm_checksum = pm_response[28];
    } else {
        measurement->event_info = ips_protocol_u16_be(&pm_response[28]);
        measurement->particle_checksum = ips_protocol_u16_be(&pc_response[28]);
        measurement->pm_checksum = ips_protocol_u16_be(&pm_response[30]);
    }
    return IPS_OK;
}

const char *ips_status_string(ips_status_t status)
{
    switch (status) {
        case IPS_OK:                     return "OK";
        case IPS_ERROR_INVALID_ARGUMENT: return "invalid argument";
        case IPS_ERROR_NOT_INITIALIZED:  return "not initialized";
        case IPS_ERROR_I2C:              return "I2C communication error";
        case IPS_ERROR_BAD_RESPONSE:     return "invalid measurement data";
        case IPS_ERROR_BAD_LENGTH:       return "invalid response length";
        case IPS_ERROR_CHECKSUM:         return "checksum mismatch";
        case IPS_ERROR_UNSUPPORTED_UNIT: return "unsupported IPS data unit (expected #/L and ug/m3)";
        default:                         return "unknown error";
    }
}
