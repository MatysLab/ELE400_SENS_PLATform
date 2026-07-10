#include <Arduino.h>
#include <Wire.h>

#include "pinout.h"

void setup()
{
    Serial.begin(115200);
    delay(500);
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQUENCY_HZ);
    Serial.printf("I2C scanner started on SDA=%d, SCL=%d\n",
                  PIN_I2C_SDA, PIN_I2C_SCL);
}

void loop()
{
    uint8_t devices = 0;
    Serial.println("Scanning...");

    for (uint8_t address = 1; address < 0x7F; ++address) {
        Wire.beginTransmission(address);
        const uint8_t error = Wire.endTransmission();
        if (error == 0) {
            Serial.printf("  Device found at 0x%02X\n", address);
            ++devices;
        }
    }

    Serial.printf("Scan complete: %u device(s) found\n", devices);
    delay(5000);
}

