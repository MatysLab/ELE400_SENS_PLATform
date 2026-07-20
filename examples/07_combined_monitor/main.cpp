#include <Arduino.h>

#include "Battery.h"
#include "IPS.h"
#include "pinout.h"

void setup()
{
    Serial.begin(115200);
    delay(500);

    Serial.printf("Battery: %s\n", battery_status_string(battery_begin()));
    const ips_status_t ips =
        ips_begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQUENCY_HZ);
    Serial.printf("IPS: %s\n", ips_status_string(ips));
    if (ips == IPS_OK) {
        ips_wake();
        delay(IPS_WARMUP_MS);
        ips_start_measurement();
        delay(IPS_SAMPLE_TIME_MS);
    }
}

void loop()
{
    battery_measurement_t battery = {};
    ips_measurement_t particles = {};

    const battery_status_t battery_status = battery_read(&battery);
    const ips_status_t ips_status = ips_read(&particles);

    Serial.println("--- Sensor monitor ---");
    if (battery_status == BATTERY_OK) {
        Serial.printf("Battery: %.2f V, %u%%, %s\n",
                      battery.voltage, battery.percentage,
                      battery_level_string(battery.level));
    } else {
        Serial.printf("Battery: %s\n", battery_status_string(battery_status));
    }

    if (ips_status == IPS_OK) {
        Serial.printf("PM1.0: %.2f | PM2.5: %.2f | PM10: %.2f ug/m3\n",
                      particles.pm1_0, particles.pm2_5, particles.pm10);
        Serial.printf("Particles 0.3 um: %lu #/L\n",
                      (unsigned long)particles.particles_0_3um);
    } else {
        Serial.printf("IPS: %s\n", ips_status_string(ips_status));
    }

    delay(5000);
}
