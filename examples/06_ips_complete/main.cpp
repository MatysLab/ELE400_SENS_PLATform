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
    ips_measurement_t value = {};
    const ips_status_t status = ips_read(&value);

    /* Data is decoded even when the sensor itself reports an error byte. */
    if (status == IPS_OK || status == IPS_ERROR_SENSOR) {
        Serial.println("--- Complete IPS frame ---");
        Serial.printf("Standard PM1.0/2.5/10: %u / %u / %u ug/m3\n",
                      value.pm1_0_standard, value.pm2_5_standard,
                      value.pm10_standard);
        Serial.printf("Atmospheric PM1.0/2.5/10: %u / %u / %u ug/m3\n",
                      value.pm1_0_atmospheric, value.pm2_5_atmospheric,
                      value.pm10_atmospheric);
        Serial.printf("Counts >=0.3/0.5/1.0 um: %u / %u / %u\n",
                      value.particles_0_3um, value.particles_0_5um,
                      value.particles_1_0um);
        Serial.printf("Counts >=2.5/5.0/10 um: %u / %u / %u\n",
                      value.particles_2_5um, value.particles_5_0um,
                      value.particles_10um);
        Serial.printf("Firmware: %u | Sensor error: 0x%02X | Checksum: 0x%04X\n",
                      value.firmware_version, value.sensor_error,
                      value.checksum);
    } else {
        Serial.printf("Frame error: %s\n", ips_status_string(status));
    }

    delay(2000);
}

