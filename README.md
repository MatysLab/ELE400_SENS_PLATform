# Clean Room IoT Sensor Firmware

Low-power firmware for the ELE400 clean-room sensor node based on the ESP32-C3FH4 and Wio-SX1262.

**Author:** Matys Labbee

**Initial firmware date:** 2026-07-10

## Operation

The node wakes from deep sleep, detects and reads an SPS30 or the configured IPS particle-sensor interface, reads the SHT4x and 2S battery voltage, sends one packed binary LoRa P2P frame, listens briefly for server commands, and returns to deep sleep.

Wi-Fi is normally disabled. It is enabled only after the parent LoRa server sends `TIME_SYNC`, then disabled immediately after NTP synchronization.

## Build

Copy `include/local_secrets.example.h` to `include/local_secrets.h` and set
the deployment Wi-Fi credentials. The local secrets file is ignored by Git.

```sh
pio run -e esp32-c3-fh4
```

## Native regression tests

Tests run on the development computer and are not included in the microcontroller firmware:

```sh
pio test -e native
```

The suite verifies the packed-frame size and offsets, CRC-16/CCITT, numeric scaling, saturation, unavailable-value handling, and packed status bits.

## Serial configuration

Open a terminal at 115200 baud and send `config` during the startup window. Available commands are:

```text
show
set <key> <value>
save
defaults
run
```

Particle modes:

```text
pmode=0  Automatic detection
pmode=1  Require SPS30
pmode=2  Require IPS interface
```

Configuration is stored in ESP32 NVS. Do not commit deployed Wi-Fi credentials to this repository.

## LoRa server commands

## Pairing mode

GPIO9/SW3 uses the ESP32-C3 internal pull-up. After the board has booted, hold
the switch to GND for at least two seconds. The node resets its advertised name
to `device-bind`, repeatedly broadcasts its factory eFuse identifier, accepts a
name from the server, stores it in NVS, and waits for SW3 to return high before
restarting in normal measurement mode.

GPIO9 is also an ESP32-C3 strapping pin. Do not hold SW3 low while resetting or
powering the board, because that can select the ROM download boot mode.

The parent server may answer during the receive window with:

```text
TIME_SYNC
CFG key=value
```

`TIME_SYNC` requests Wi-Fi/NTP synchronization. `CFG` updates one supported setting and persists it in NVS.

## Hardware notes

- The IPS-7100 driver uses address `0x4B`, wakes/sleeps the sensor with `0x23`, detects either the V1.0.2 XOR format or the newer CRC-16 format, normalizes units with `0x24`, reads all seven particle-count bins with `0x11`, and reads all seven PM bins with `0x12`.
- For I2C mode, power the IPS-7100 from 5 V and connect its SEL pin to GND. The sensor needs approximately five seconds of sampling warm-up before a reading.
- The SPS30 uses I2C address `0x69`; after acquisition the firmware stops measurement and sends the sensor sleep command.
- External-power detection remains unknown until the hardware provides a dedicated detection signal.
- Battery-divider values `R1` and `R2` are runtime-configurable.
