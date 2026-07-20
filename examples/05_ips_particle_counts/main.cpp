#include <Arduino.h>

#include "IPS.h"
#include "pinout.h"

void setup()
{
    Serial.begin(115200);
    delay(500);
    if (ips_begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQUENCY_HZ) == IPS_OK) {
        ips_wake();
        delay(IPS_WARMUP_MS);
        ips_start_measurement();
        delay(IPS_SAMPLE_TIME_MS);
    }
}

void loop()
{
    ips_measurement_t particles = {};
    const ips_status_t status = ips_read(&particles);

    if (status == IPS_OK) {
        Serial.println("IPS-7100 particle counts (#/L):");
        Serial.printf("  0.1/0.3/0.5 um: %lu / %lu / %lu\n",
                      (unsigned long)particles.particles_0_1um,
                      (unsigned long)particles.particles_0_3um,
                      (unsigned long)particles.particles_0_5um);
        Serial.printf("  1.0/2.5/5.0/10 um: %lu / %lu / %lu / %lu\n",
                      (unsigned long)particles.particles_1_0um,
                      (unsigned long)particles.particles_2_5um,
                      (unsigned long)particles.particles_5_0um,
                      (unsigned long)particles.particles_10um);
    } else {
        Serial.printf("IPS read error: %s\n", ips_status_string(status));
    }

    delay(2000);
}
