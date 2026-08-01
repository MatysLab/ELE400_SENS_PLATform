/**
 * @file SensorProtocol.h
 * @brief Portable packed LoRa frame, CRC, scaling, and status helpers.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#ifndef SENSOR_PROTOCOL_H
#define SENSOR_PROTOCOL_H
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <limits.h>

#define SENSOR_FRAME_MAGIC 0x534EU
#define SENSOR_FRAME_VERSION 2U
#define SENSOR_TIME_UNKNOWN UINT32_MAX

#pragma pack(push, 1)
typedef struct {
    uint16_t magic; uint8_t version, type; uint32_t sequence; int64_t unixTime;
    int16_t pm1, pm25, pm10;
    int16_t count01, count03, count05, count10, count25, count50, count100;
    int16_t temperature, humidity; uint16_t vbatMv; uint8_t batteryPercent;
    uint16_t statusBits;
    uint8_t configBits;
    uint16_t sleepSeconds;
    uint16_t dischargeMvPerHour;
    uint32_t batteryMinutesLeft; uint64_t hardwareId; char deviceName[28];
    uint16_t crc;
} sensor_frame_t;
#pragma pack(pop)

static inline uint16_t sensor_crc16(const uint8_t *p, size_t n) {
    uint16_t crc=0xFFFFU;
    while(n--){crc^=(uint16_t)*p++<<8;for(uint8_t i=0;i<8;i++)crc=crc&0x8000U?(uint16_t)((crc<<1)^0x1021U):(uint16_t)(crc<<1);}
    return crc;
}
static inline int16_t sensor_scaled(float value, float factor) {
    if (isnan(value)) return -1;
    long v=lroundf(value*factor); if(v<INT16_MIN)v=INT16_MIN;if(v>INT16_MAX)v=INT16_MAX;
    return (int16_t)v;
}
static inline uint16_t sensor_status_pack(uint8_t sensor,uint8_t power,uint8_t batteryError,
                                          uint8_t particleError,uint8_t climateError,uint8_t valid) {
    return (sensor&3U)|((power&3U)<<2)|((batteryError&3U)<<4)|
           ((particleError&7U)<<6)|((climateError&7U)<<9)|((uint16_t)(valid&15U)<<12);
}
#endif
