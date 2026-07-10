#include <Arduino.h>

#include "SHT4x.h"
#include "pinout.h"

void setup()
{
    Serial.begin(115200);
    delay(500);
    const sht4x_status_t status =
        sht4x_begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQUENCY_HZ);
    Serial.printf("SHT4x initialization: %s\n", sht4x_status_string(status));
}

void loop()
{
    sht4x_measurement_t measurement = {};
    const sht4x_status_t status =
        sht4x_read_high_precision(&measurement);

    if (status == SHT4X_OK) {
        Serial.printf("Temperature: %.2f C / %.2f F\n",
                      measurement.temperature_c,
                      measurement.temperature_f);
        Serial.printf("Humidity: %.2f %%RH\n",
                      measurement.humidity_percent);
        Serial.printf("Dew point: %.2f C\n", measurement.dew_point_c);
        Serial.printf("Raw T/RH: %u / %u\n",
                      measurement.raw_temperature,
                      measurement.raw_humidity);
    } else {
        Serial.printf("SHT4x read error: %s\n", sht4x_status_string(status));
    }
    delay(2000);
}

