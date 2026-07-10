/**
 * @file pinout.h
 * @brief ESP32-C3FH4 application pin assignments from the board schematic.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#ifndef PROJECT_PINOUT_H
#define PROJECT_PINOUT_H

/*
 * ELE400_CLN_SENS ESP32-C3FH4 pinout
 *
 * Source: Microcontroller.kicad_sch, component U3.
 * This file uses ESP32 GPIO numbers, not QFN package pad numbers.
 */

/* I2C bus; U4 (SHT40) and the external sensor connection share these nets. */
#define PIN_I2C_SDA             20
#define PIN_I2C_SCL             21
#define I2C_FREQUENCY_HZ        100000U

/* Wio-SX1262 LoRa module (A1). */
#define PIN_LORA_MOSI            3
#define PIN_LORA_MISO            7
#define PIN_LORA_SCK             6
#define PIN_LORA_NSS             4
#define PIN_LORA_RESET           5
#define PIN_LORA_BUSY            8
#define PIN_LORA_DIO1            1
#define PIN_LORA_RF_SWITCH      10

/* Battery-monitor input. This net is connected through a resistor divider. */
#define PIN_VBAT_SENSE           2

/* ESP32 control pins. */
#define PIN_ESP_BOOT             9

/*
 * GPIO0 and GPIO11-GPIO17 are not connected to application signals in the
 * supplied schematic. GPIO9 is reserved for the BOOT circuit.
 */

#endif /* PROJECT_PINOUT_H */
