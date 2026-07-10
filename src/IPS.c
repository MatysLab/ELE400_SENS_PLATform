/**
 * @file IPS.c
 * @brief I2C particle-sensor frame acquisition and validation.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#include "IPS.h"

#include <stddef.h>
#include <string.h>

#include "driver/i2c.h"
#include "esp_err.h"

/* ESP32 I2C controller and PMSA003I frame constants. */
#define IPS_I2C_PORT        I2C_NUM_0
#define IPS_READ_REGISTER   0x00U
#define IPS_TIMEOUT_MS      1000U
#define IPS_HEADER_1        0x42U
#define IPS_HEADER_2        0x4DU
#define IPS_PAYLOAD_LENGTH  28U

/* Current sensor configuration, shared by all calls to this C library. */
static uint8_t s_address = IPS_DEFAULT_ADDRESS;
static bool s_initialized = false;

/* Convert a two-byte, big-endian sensor value to a native uint16_t. */
static uint16_t read_u16_be(const uint8_t *data)
{
    return (uint16_t)(((uint16_t)data[0] << 8) | data[1]);
}

/* Initialize the sensor using its standard 7-bit I2C address (0x12). */
ips_status_t ips_begin(int sda_pin, int scl_pin, uint32_t frequency_hz)
{
    return ips_begin_address(sda_pin, scl_pin, frequency_hz,
                             IPS_DEFAULT_ADDRESS);
}

ips_status_t ips_begin_address(int sda_pin, int scl_pin,
                               uint32_t frequency_hz, uint8_t address)
{
    /* Reject invalid GPIOs, clock values, and non-7-bit I2C addresses. */
    if (sda_pin < 0 || scl_pin < 0 || frequency_hz == 0U || address > 0x7FU) {
        return IPS_ERROR_INVALID_ARGUMENT;
    }

    /* Configure the ESP32 as an I2C master with internal pull-up resistors. */
    const i2c_config_t config = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = (gpio_num_t)sda_pin,
        .scl_io_num = (gpio_num_t)scl_pin,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = frequency_hz,
        .clk_flags = 0
    };

    /* Allow setup() to call begin again after changing pins or clock. */
    if (s_initialized) {
        (void)i2c_driver_delete(IPS_I2C_PORT);
        s_initialized = false;
    }

    /* Apply the bus configuration, then install the ESP-IDF I2C driver. */
    if (i2c_param_config(IPS_I2C_PORT, &config) != ESP_OK ||
        i2c_driver_install(IPS_I2C_PORT, config.mode, 0, 0, 0) != ESP_OK) {
        return IPS_ERROR_I2C;
    }

    s_address = address;
    s_initialized = true;

    /* Confirm that a device acknowledges the configured address. */
    return ips_is_connected() ? IPS_OK : IPS_ERROR_I2C;
}

bool ips_is_connected(void)
{
    if (!s_initialized) {
        return false;
    }

    /* Build a minimal address-only transaction used as an I2C probe. */
    i2c_cmd_handle_t command = i2c_cmd_link_create();
    if (command == NULL) {
        return false;
    }

    i2c_master_start(command);
    i2c_master_write_byte(command, (uint8_t)(s_address << 1), true);
    i2c_master_stop(command);
    const esp_err_t result = i2c_master_cmd_begin(
        IPS_I2C_PORT, command, pdMS_TO_TICKS(IPS_TIMEOUT_MS));
    i2c_cmd_link_delete(command);
    return result == ESP_OK;
}

ips_status_t ips_read(ips_measurement_t *measurement)
{
    /* A valid output structure must be supplied by the caller. */
    if (measurement == NULL) {
        return IPS_ERROR_INVALID_ARGUMENT;
    }

    /* Never leave old measurement values in the output after an error. */
    memset(measurement, 0, sizeof(*measurement));
    if (!s_initialized) {
        return IPS_ERROR_NOT_INITIALIZED;
    }

    /*
     * Tell the sensor to read register 0x00, then receive its complete
     * 32-byte measurement frame in the same I2C transaction.
     */
    const uint8_t reg = IPS_READ_REGISTER;
    uint8_t frame[IPS_FRAME_SIZE] = {0};
    const esp_err_t result = i2c_master_write_read_device(
        IPS_I2C_PORT, s_address, &reg, 1, frame, sizeof(frame),
        pdMS_TO_TICKS(IPS_TIMEOUT_MS));
    if (result != ESP_OK) {
        return IPS_ERROR_I2C;
    }
    /* Every valid Plantower frame begins with the bytes 0x42 and 0x4D. */
    if (frame[0] != IPS_HEADER_1 || frame[1] != IPS_HEADER_2) {
        return IPS_ERROR_BAD_HEADER;
    }

    /* Bytes 2-3 give the number of remaining bytes in the frame. */
    if (read_u16_be(&frame[2]) != IPS_PAYLOAD_LENGTH) {
        return IPS_ERROR_BAD_LENGTH;
    }

    /*
     * The checksum is the 16-bit sum of bytes 0 through 29. The sensor's
     * expected checksum is stored big-endian in the final two bytes.
     */
    uint16_t calculated_checksum = 0;
    for (uint8_t i = 0; i < IPS_FRAME_SIZE - 2U; ++i) {
        calculated_checksum = (uint16_t)(calculated_checksum + frame[i]);
    }
    const uint16_t received_checksum = read_u16_be(&frame[30]);
    if (calculated_checksum != received_checksum) {
        return IPS_ERROR_CHECKSUM;
    }

    /* Bytes 4-15: mass concentrations measured in micrograms per m3. */
    measurement->pm1_0_standard      = read_u16_be(&frame[4]);
    measurement->pm2_5_standard      = read_u16_be(&frame[6]);
    measurement->pm10_standard       = read_u16_be(&frame[8]);
    measurement->pm1_0_atmospheric   = read_u16_be(&frame[10]);
    measurement->pm2_5_atmospheric   = read_u16_be(&frame[12]);
    measurement->pm10_atmospheric    = read_u16_be(&frame[14]);
    /* Bytes 16-27: cumulative particle counts per 0.1 litre of air. */
    measurement->particles_0_3um     = read_u16_be(&frame[16]);
    measurement->particles_0_5um     = read_u16_be(&frame[18]);
    measurement->particles_1_0um     = read_u16_be(&frame[20]);
    measurement->particles_2_5um     = read_u16_be(&frame[22]);
    measurement->particles_5_0um     = read_u16_be(&frame[24]);
    measurement->particles_10um      = read_u16_be(&frame[26]);
    /* Bytes 28-29 contain the sensor firmware version and error code. */
    measurement->firmware_version    = frame[28];
    measurement->sensor_error        = frame[29];
    measurement->checksum            = received_checksum;

    /* Measurement data remains available even if the sensor reports a fault. */
    return measurement->sensor_error == 0U ? IPS_OK : IPS_ERROR_SENSOR;
}

const char *ips_status_string(ips_status_t status)
{
    /* Convert status values to messages suitable for Serial.println(). */
    switch (status) {
        case IPS_OK:                     return "OK";
        case IPS_ERROR_INVALID_ARGUMENT: return "invalid argument";
        case IPS_ERROR_NOT_INITIALIZED:  return "not initialized";
        case IPS_ERROR_I2C:              return "I2C communication error";
        case IPS_ERROR_BAD_HEADER:       return "invalid frame header";
        case IPS_ERROR_BAD_LENGTH:       return "invalid frame length";
        case IPS_ERROR_CHECKSUM:         return "checksum mismatch";
        case IPS_ERROR_SENSOR:           return "sensor reported an error";
        default:                         return "unknown error";
    }
}
