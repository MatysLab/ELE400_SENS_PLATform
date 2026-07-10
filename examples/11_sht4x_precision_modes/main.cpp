#include <Arduino.h>

#include "SHT4x.h"
#include "pinout.h"

static void read_mode(const char *name, sht4x_precision_t precision)
{
    sht4x_measurement_t measurement = {};
    const uint32_t started = micros();
    const sht4x_status_t status = sht4x_read(&measurement, precision);
    const uint32_t elapsed = micros() - started;

    if (status == SHT4X_OK) {
        Serial.printf("%-6s: %6.2f C, %6.2f %%RH (%lu us)\n",
                      name, measurement.temperature_c,
                      measurement.humidity_percent, (unsigned long)elapsed);
    } else {
        Serial.printf("%-6s: %s\n", name, sht4x_status_string(status));
    }
}

void setup()
{
    Serial.begin(115200);
    delay(500);
    sht4x_begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQUENCY_HZ);
}

void loop()
{
    read_mode("High", SHT4X_PRECISION_HIGH);
    read_mode("Medium", SHT4X_PRECISION_MEDIUM);
    read_mode("Low", SHT4X_PRECISION_LOW);
    Serial.println();
    delay(3000);
}

