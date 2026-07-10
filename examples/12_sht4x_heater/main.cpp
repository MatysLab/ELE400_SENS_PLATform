#include <Arduino.h>

#include "SHT4x.h"
#include "pinout.h"

void setup()
{
    Serial.begin(115200);
    delay(500);
    sht4x_begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQUENCY_HZ);
    Serial.println("SHT4x heater test: 20 mW for 100 ms");
}

void loop()
{
    sht4x_measurement_t before = {};
    sht4x_measurement_t heated = {};

    if (sht4x_read_high_precision(&before) != SHT4X_OK) {
        Serial.println("Initial measurement failed");
        delay(5000);
        return;
    }

    /* The datasheet permits heater use only below 65 C ambient. */
    if (before.temperature_c >= 65.0f) {
        Serial.println("Too warm to run heater safely");
        delay(10000);
        return;
    }

    const sht4x_status_t status =
        sht4x_run_heater(SHT4X_HEATER_20MW_100MS, &heated);
    if (status == SHT4X_OK) {
        Serial.printf("Before: %.2f C, %.2f %%RH\n",
                      before.temperature_c, before.humidity_percent);
        Serial.printf("Heated: %.2f C, %.2f %%RH\n",
                      heated.temperature_c, heated.humidity_percent);
    } else {
        Serial.printf("Heater error: %s\n", sht4x_status_string(status));
    }

    /* 100 ms on followed by 10 s off stays well below 10% duty cycle. */
    delay(10000);
}

