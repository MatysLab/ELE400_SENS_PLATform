# ELE400_CLN_SENS examples

Each example is independent and contains its own `main.cpp`.

To run one example, copy its `main.cpp` over `src/main.cpp`, then build and
upload normally with PlatformIO. For example:

```sh
cp examples/01_battery_basic/main.cpp src/main.cpp
pio run --target upload
pio device monitor
```

Examples:

1. `01_battery_basic`: voltage, percentage, level, and raw ADC information.
2. `02_battery_calibration`: compare and calibrate against a multimeter.
3. `03_ips_connection`: initialize I2C and verify the sensor address.
4. `04_ips_pm_mass`: PM1.0, PM2.5, and PM10 mass concentrations.
5. `05_ips_particle_counts`: all available particle-count channels.
6. `06_ips_complete`: every value plus firmware, error, and checksum.
7. `07_combined_monitor`: battery and IPS measurements together.
8. `08_i2c_scanner`: scan the configured I2C bus for device addresses.
9. `09_sht4x_connection`: initialize the SHT4x and read its serial number.
10. `10_sht4x_temperature_humidity`: temperature, humidity, and dew point.
11. `11_sht4x_precision_modes`: compare all three repeatability modes.
12. `12_sht4x_heater`: safely test a short, low-power heater pulse.

The IPS/PMSA003I protocol provides cumulative counts for particles greater
than 0.3, 0.5, 1.0, 2.5, 5.0, and 10 micrometres. It does not provide a
separate 0.1 micrometre channel.

The SHT4x on the schematic normally appears at I2C address `0x44`.
