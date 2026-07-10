#include <Arduino.h>

#include "IPS.h"
#include "pinout.h"

void setup()
{
    Serial.begin(115200);
    delay(500);
    ips_begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQUENCY_HZ);
}

void loop()
{
    ips_measurement_t particles = {};
    const ips_status_t status = ips_read(&particles);

    if (status == IPS_OK) {
        Serial.println("Cumulative particles per 0.1 litre:");
        Serial.printf("  >= 0.3 um: %u\n", particles.particles_0_3um);
        Serial.printf("  >= 0.5 um: %u\n", particles.particles_0_5um);
        Serial.printf("  >= 1.0 um: %u\n", particles.particles_1_0um);
        Serial.printf("  >= 2.5 um: %u\n", particles.particles_2_5um);
        Serial.printf("  >= 5.0 um: %u\n", particles.particles_5_0um);
        Serial.printf("  >= 10  um: %u\n", particles.particles_10um);
    } else {
        Serial.printf("IPS read error: %s\n", ips_status_string(status));
    }

    delay(2000);
}

