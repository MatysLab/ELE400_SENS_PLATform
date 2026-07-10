#include <Arduino.h>

#include "IPS.h"
#include "pinout.h"

void setup()
{
    Serial.begin(115200);
    delay(500);

    Serial.printf("Starting I2C: SDA=%d, SCL=%d, address=0x%02X\n",
                  PIN_I2C_SDA, PIN_I2C_SCL, IPS_DEFAULT_ADDRESS);

    const ips_status_t status =
        ips_begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQUENCY_HZ);
    Serial.printf("IPS initialization: %s\n", ips_status_string(status));
}

void loop()
{
    Serial.printf("IPS sensor: %s\n",
                  ips_is_connected() ? "connected" : "not found");
    delay(2000);
}

