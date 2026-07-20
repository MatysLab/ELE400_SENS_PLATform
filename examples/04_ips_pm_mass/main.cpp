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
    if (status == IPS_OK) {
        ips_wake();
        delay(IPS_WARMUP_MS);
        Serial.printf("IPS start: %s\n", ips_status_string(ips_start_measurement()));
        delay(IPS_SAMPLE_TIME_MS);
    }
}

void loop()
{
    ips_measurement_t pm = {};
    const ips_status_t status = ips_read(&pm);

    if (status == IPS_OK) {
        Serial.println("IPS-7100 PM concentrations (ug/m3):");
        Serial.printf("  PM0.1/0.3/0.5: %.2f / %.2f / %.2f\n",
                      pm.pm0_1, pm.pm0_3, pm.pm0_5);
        Serial.printf("  PM1.0/2.5/5.0/10: %.2f / %.2f / %.2f / %.2f\n",
                      pm.pm1_0, pm.pm2_5, pm.pm5_0, pm.pm10);
    } else {
        Serial.printf("IPS read error: %s\n", ips_status_string(status));
    }

    delay(2000);
}
