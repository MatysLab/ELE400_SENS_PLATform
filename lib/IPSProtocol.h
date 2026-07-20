/** @file IPSProtocol.h Portable IPS-7100 decoding and checksum helpers. */
#ifndef IPS_PROTOCOL_H
#define IPS_PROTOCOL_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/** XOR checksum used by IPS protocol V1.0.2 measurement responses. */
static inline uint8_t ips_protocol_xor(const uint8_t *bytes, size_t length)
{
    uint8_t checksum = 0U;
    while (length-- > 0U) {
        checksum ^= *bytes++;
    }
    return checksum;
}

/** Reflected CRC-16 used by newer IPS firmware (polynomial 0x8408). */
static inline uint16_t ips_protocol_crc16(const uint8_t *bytes, size_t length)
{
    uint16_t crc = 0xFFFFU;
    while (length-- > 0U) {
        uint16_t data = *bytes++;
        for (uint8_t bit = 0; bit < 8U; ++bit, data >>= 1U) {
            crc = ((crc ^ data) & 1U) != 0U
                ? (uint16_t)((crc >> 1U) ^ 0x8408U)
                : (uint16_t)(crc >> 1U);
        }
    }
    crc = (uint16_t)~crc;
    return (uint16_t)((crc << 8U) | (crc >> 8U));
}

static inline uint16_t ips_protocol_u16_be(const uint8_t *bytes)
{
    return (uint16_t)(((uint16_t)bytes[0] << 8U) | bytes[1]);
}

static inline uint32_t ips_protocol_u32_be(const uint8_t *bytes)
{
    return ((uint32_t)bytes[0] << 24U) |
           ((uint32_t)bytes[1] << 16U) |
           ((uint32_t)bytes[2] << 8U) |
           (uint32_t)bytes[3];
}

static inline float ips_protocol_float_le(const uint8_t *bytes)
{
    const uint32_t bits = (uint32_t)bytes[0] |
                          ((uint32_t)bytes[1] << 8U) |
                          ((uint32_t)bytes[2] << 16U) |
                          ((uint32_t)bytes[3] << 24U);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

#endif /* IPS_PROTOCOL_H */
