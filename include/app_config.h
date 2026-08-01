/**
 * @file app_config.h
 * @brief Compile-time defaults used before settings are stored in NVS.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/* Local credentials override these placeholders and are excluded from Git. */
#if __has_include("local_secrets.h")
#include "local_secrets.h"
#else
#define APP_WIFI_SSID       "CHANGE_ME"
#define APP_WIFI_PASSWORD   "CHANGE_ME"
#endif
#define APP_WIFI_CONNECT_TIMEOUT_MS 45000U

#define APP_NTP_SERVER      "pool.ntp.org"
#define APP_TIMEZONE        "EST5EDT,M3.2.0,M11.1.0"
#define APP_SLEEP_SECONDS   30U

/* Wio-SX1262 module is installed on the board. */
#define APP_LORA_ENABLED    1

/* Must match the receiver (raw LoRa P2P, not LoRaWAN). */
#define APP_LORA_FREQUENCY_MHZ  915.0f
#define APP_LORA_BANDWIDTH_KHZ  125.0f
#define APP_LORA_SPREADING      9
#define APP_LORA_CODING_RATE    7
#define APP_LORA_SYNC_WORD      0x12
#define APP_LORA_TX_POWER_DBM   14
#define APP_PAIRING_HOLD_MS     2000U

#endif
