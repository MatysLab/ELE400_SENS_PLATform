#include <Arduino.h>

#include "Battery.h"

void setup()
{
    Serial.begin(115200);
    delay(500);

    const battery_status_t status = battery_begin();
    Serial.printf("Battery initialization: %s\n",
                  battery_status_string(status));
}

void loop()
{
    battery_measurement_t battery = {};
    const battery_status_t status = battery_read(&battery);

    if (status == BATTERY_OK) {
        Serial.printf("Voltage: %.3f V | Charge: %u%% | Level: %s\n",
                      battery.voltage,
                      battery.percentage,
                      battery_level_string(battery.level));
        Serial.printf("ADC: %u raw, %lu mV at GPIO\n",
                      battery.adc_raw,
                      (unsigned long)battery.adc_millivolts);
    } else {
        Serial.printf("Battery error: %s\n", battery_status_string(status));
    }

    delay(2000);
}

