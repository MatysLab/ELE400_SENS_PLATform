#include <Arduino.h>

#include "Battery.h"
#include "IPS.h"
#include "pinout.h"

void setup()
{
    Serial.begin(115200);
    delay(500);

    Serial.printf("Battery: %s\n", battery_status_string(battery_begin()));
    Serial.printf("IPS: %s\n", ips_status_string(
        ips_begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQUENCY_HZ)));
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
        Serial.printf("PM1.0: %u | PM2.5: %u | PM10: %u ug/m3\n",
                      particles.pm1_0_atmospheric,
                      particles.pm2_5_atmospheric,
                      particles.pm10_atmospheric);
        Serial.printf("Particles >=0.3 um: %u per 0.1 L\n",
                      particles.particles_0_3um);
    } else {
        Serial.printf("IPS: %s\n", ips_status_string(ips_status));
    }

    delay(5000);
}

