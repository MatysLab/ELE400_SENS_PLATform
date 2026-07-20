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
    ips_measurement_t value = {};
    const ips_status_t status = ips_read(&value);

    if (status == IPS_OK) {
        Serial.println("--- Complete IPS-7100 measurement ---");
        Serial.printf("PM [0.1,0.3,0.5,1.0,2.5,5.0,10] ug/m3: "
                      "%.2f, %.2f, %.2f, %.2f, %.2f, %.2f, %.2f\n",
                      value.pm0_1, value.pm0_3, value.pm0_5, value.pm1_0,
                      value.pm2_5, value.pm5_0, value.pm10);
        Serial.printf("PC [0.1,0.3,0.5,1.0,2.5,5.0,10] #/L: "
                      "%lu, %lu, %lu, %lu, %lu, %lu, %lu\n",
                      (unsigned long)value.particles_0_1um,
                      (unsigned long)value.particles_0_3um,
                      (unsigned long)value.particles_0_5um,
                      (unsigned long)value.particles_1_0um,
                      (unsigned long)value.particles_2_5um,
                      (unsigned long)value.particles_5_0um,
                      (unsigned long)value.particles_10um);
        Serial.printf("Protocol: %s\n",
                      value.protocol_version == 1U ? "V1.0.2 XOR" : "newer CRC-16");
        Serial.printf("Checksums: PC=0x%04X | PM=0x%04X\n",
                      value.particle_checksum, value.pm_checksum);
    } else {
        Serial.printf("Frame error: %s\n", ips_status_string(status));
    }

    delay(2000);
}
