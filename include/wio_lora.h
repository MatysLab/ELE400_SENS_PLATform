/**
 * @file wio_lora.h
 * @brief Wio-SX1262 module identity and board-level pin mapping.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#ifndef WIO_LORA_H
#define WIO_LORA_H

#include "pinout.h"

/* Seeed Studio Wio-SX1262 module fitted as A1 in the schematic. */
#define WIO_LORA_MODEL             "Wio-SX1262"

/* ESP32 GPIO connections. */
#define WIO_LORA_PIN_MOSI          PIN_LORA_MOSI
#define WIO_LORA_PIN_MISO          PIN_LORA_MISO
#define WIO_LORA_PIN_SCK           PIN_LORA_SCK
#define WIO_LORA_PIN_NSS           PIN_LORA_NSS
#define WIO_LORA_PIN_RESET         PIN_LORA_RESET
#define WIO_LORA_PIN_BUSY          PIN_LORA_BUSY
#define WIO_LORA_PIN_DIO1          PIN_LORA_DIO1
#define WIO_LORA_PIN_RF_SWITCH     PIN_LORA_RF_SWITCH

/* Physical A1 module-pad numbers, useful when checking the PCB. */
#define WIO_LORA_PAD_RF_SWITCH      1
#define WIO_LORA_PAD_MISO           2
#define WIO_LORA_PAD_MOSI           3
#define WIO_LORA_PAD_SCK            4
#define WIO_LORA_PAD_RESET          5
#define WIO_LORA_PAD_NSS            6
#define WIO_LORA_PAD_GND_1          7
#define WIO_LORA_PAD_VCC            8
#define WIO_LORA_PAD_ANTENNA        9
#define WIO_LORA_PAD_GND_2         10
#define WIO_LORA_PAD_BUSY          11
#define WIO_LORA_PAD_DIO1          12

/*
 * RadioLib-style SX1262 constructor order:
 *   Module(WIO_LORA_PIN_NSS, WIO_LORA_PIN_DIO1,
 *          WIO_LORA_PIN_RESET, WIO_LORA_PIN_BUSY)
 *
 * Configure the SPI bus separately with SCK, MISO, MOSI, and NSS above.
 * The RF_SWITCH signal is module-specific and must be driven as required by
 * the selected LoRa library/module operating mode.
 */

#endif /* WIO_LORA_H */
