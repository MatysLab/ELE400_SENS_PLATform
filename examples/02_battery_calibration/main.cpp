#include <Arduino.h>

#include "Battery.h"

/*
 * Measure VBAT with a multimeter and compare it with the serial reading.
 * New gain = old gain * multimeter voltage / displayed voltage.
 */
static constexpr float BATTERY_GAIN = 1.000f;
static constexpr float BATTERY_OFFSET_VOLTS = 0.000f;

void setup()
{
    Serial.begin(115200);
    delay(500);

    battery_begin();
    battery_set_calibration(BATTERY_GAIN, BATTERY_OFFSET_VOLTS);
    Serial.println("Battery calibration test started");
}

void loop()
{
    battery_measurement_t battery = {};
    const battery_status_t status = battery_read_samples(&battery, 64);

    if (status == BATTERY_OK) {
        Serial.printf("Calibrated VBAT: %.4f V (ADC pin: %lu mV)\n",
                      battery.voltage,
                      (unsigned long)battery.adc_millivolts);
    } else {
        Serial.printf("Error: %s\n", battery_status_string(status));
    }

    delay(3000);
}

