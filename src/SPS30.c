/**
 * @file SPS30.c
 * @brief Lightweight I2C driver for the Sensirion SPS30 particle sensor.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#include "SPS30.h"

#include <stddef.h>
#include <string.h>
#include "driver/i2c.h"
#include "esp_err.h"

#define PORT I2C_NUM_0
#define TIMEOUT pdMS_TO_TICKS(1000)
static bool initialized;

static uint8_t crc8(const uint8_t *p, size_t n) {
    uint8_t crc = 0xFF;
    while (n--) {
        crc ^= *p++;
        for (uint8_t i = 0; i < 8; ++i)
            crc = crc & 0x80 ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
    }
    return crc;
}

static sps30_status_t write_bytes(const uint8_t *data, size_t size) {
    return i2c_master_write_to_device(PORT, SPS30_DEFAULT_ADDRESS, data, size,
                                      TIMEOUT) == ESP_OK ? SPS30_OK : SPS30_ERROR_I2C;
}

static sps30_status_t command(uint16_t cmd) {
    uint8_t b[] = {(uint8_t)(cmd >> 8), (uint8_t)cmd};
    return write_bytes(b, sizeof(b));
}

static sps30_status_t read_words(uint16_t cmd, uint8_t *out, size_t words) {
    uint8_t c[] = {(uint8_t)(cmd >> 8), (uint8_t)cmd};
    uint8_t raw[60];
    if (words * 3 > sizeof(raw)) return SPS30_ERROR_INVALID_ARGUMENT;
    if (i2c_master_write_read_device(PORT, SPS30_DEFAULT_ADDRESS, c, 2, raw,
                                     words * 3, TIMEOUT) != ESP_OK) return SPS30_ERROR_I2C;
    for (size_t i = 0; i < words; ++i) {
        if (crc8(&raw[i * 3], 2) != raw[i * 3 + 2]) return SPS30_ERROR_CRC;
        out[i * 2] = raw[i * 3];
        out[i * 2 + 1] = raw[i * 3 + 1];
    }
    return SPS30_OK;
}

sps30_status_t sps30_begin(void) {
    initialized = sps30_is_connected();
    return initialized ? SPS30_OK : SPS30_ERROR_I2C;
}

bool sps30_is_connected(void) {
    i2c_cmd_handle_t c = i2c_cmd_link_create();
    if (!c) return false;
    i2c_master_start(c);
    i2c_master_write_byte(c, SPS30_DEFAULT_ADDRESS << 1, true);
    i2c_master_stop(c);
    esp_err_t e = i2c_master_cmd_begin(PORT, c, TIMEOUT);
    i2c_cmd_link_delete(c);
    return e == ESP_OK;
}

sps30_status_t sps30_start_measurement(void) {
    if (!initialized) return SPS30_ERROR_NOT_INITIALIZED;
    uint8_t b[] = {0x00, 0x10, 0x03, 0x00, 0xAC}; /* IEEE-754 float output. */
    return write_bytes(b, sizeof(b));
}

sps30_status_t sps30_data_ready(bool *ready) {
    if (!ready) return SPS30_ERROR_INVALID_ARGUMENT;
    if (!initialized) return SPS30_ERROR_NOT_INITIALIZED;
    uint8_t b[2];
    sps30_status_t s = read_words(0x0202, b, 1);
    if (s == SPS30_OK) *ready = b[1] != 0;
    return s;
}

sps30_status_t sps30_read(sps30_measurement_t *m) {
    if (!m) return SPS30_ERROR_INVALID_ARGUMENT;
    memset(m, 0, sizeof(*m));
    if (!initialized) return SPS30_ERROR_NOT_INITIALIZED;
    uint8_t b[40];
    sps30_status_t s = read_words(0x0300, b, 20);
    if (s != SPS30_OK) return s;
    float *values = (float *)m;
    for (size_t i = 0; i < 10; ++i) {
        uint32_t u = ((uint32_t)b[i*4] << 24) | ((uint32_t)b[i*4+1] << 16) |
                     ((uint32_t)b[i*4+2] << 8) | b[i*4+3];
        memcpy(&values[i], &u, sizeof(u));
    }
    return SPS30_OK;
}

sps30_status_t sps30_stop_measurement(void) {
    if (!initialized) return SPS30_ERROR_NOT_INITIALIZED;
    return command(0x0104);
}
sps30_status_t sps30_sleep(void) {
    if (!initialized) return SPS30_ERROR_NOT_INITIALIZED;
    return command(0x1001);
}

const char *sps30_status_string(sps30_status_t s) {
    switch (s) {
        case SPS30_OK: return "OK";
        case SPS30_ERROR_INVALID_ARGUMENT: return "invalid argument";
        case SPS30_ERROR_NOT_INITIALIZED: return "not initialized";
        case SPS30_ERROR_I2C: return "I2C communication error";
        case SPS30_ERROR_CRC: return "CRC mismatch";
        case SPS30_ERROR_NOT_READY: return "measurement not ready";
        default: return "unknown error";
    }
}
