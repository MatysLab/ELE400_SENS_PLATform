#include <Arduino.h>

#include "IPS.h"
#include "pinout.h"

void setup()
{
    Serial.begin(115200);
    delay(500);

    const ips_status_t status =
        ips_begin(PIN_I2C_SDA, PIN_I2C_SCL, I2C_FREQUENCY_HZ);
    Serial.printf("IPS initialization: %s\n", ips_status_string(status));
}

void loop()
{
    ips_measurement_t pm = {};
    const ips_status_t status = ips_read(&pm);

    if (status == IPS_OK) {
        Serial.println("Atmospheric concentrations:");
        Serial.printf("  PM1.0: %u ug/m3\n", pm.pm1_0_atmospheric);
        Serial.printf("  PM2.5: %u ug/m3\n", pm.pm2_5_atmospheric);
        Serial.printf("  PM10 : %u ug/m3\n", pm.pm10_atmospheric);

        Serial.println("Standard concentrations:");
        Serial.printf("  PM1.0: %u ug/m3\n", pm.pm1_0_standard);
        Serial.printf("  PM2.5: %u ug/m3\n", pm.pm2_5_standard);
        Serial.printf("  PM10 : %u ug/m3\n", pm.pm10_standard);
    } else {
        Serial.printf("IPS read error: %s\n", ips_status_string(status));
    }

    delay(2000);
}

