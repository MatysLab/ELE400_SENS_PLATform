#include <Arduino.h>

#include "SHT4x.h"
#include "pinout.h"

void setup()
{
    Serial.begin(115200);
    delay(500);

    const sht4x_status_t begin_status =
        sht4x_begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQUENCY_HZ);
    Serial.printf("SHT4x initialization: %s\n",
                  sht4x_status_string(begin_status));

    uint32_t serial_number = 0;
    const sht4x_status_t serial_status =
        sht4x_read_serial_number(&serial_number);
    if (serial_status == SHT4X_OK) {
        Serial.printf("Serial number: 0x%08lX\n",
                      (unsigned long)serial_number);
    } else {
        Serial.printf("Serial read error: %s\n",
                      sht4x_status_string(serial_status));
    }
}

void loop()
{
    Serial.printf("SHT4x at 0x%02X: %s\n", SHT4X_DEFAULT_ADDRESS,
                  sht4x_is_connected() ? "connected" : "not found");
    delay(2000);
}

