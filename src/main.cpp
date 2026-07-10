/**
 * @file main.cpp
 * @brief Low-power firmware state machine for the clean-room sensor node.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#include <Arduino.h>
#include <RadioLib.h>
#include <SPI.h>
#include <WiFi.h>
#include <esp_sleep.h>
#include <time.h>

#include "IPS.h"
#include "Battery.h"
#include "SHT4x.h"
#include "SPS30.h"
#include "app_config.h"
#include "pinout.h"
#include "wio_lora.h"
#include "ConfigManager.h"
#include "SensorProtocol.h"

enum class State {
    INIT_BUS, DETECT_PM, START_PM, WAIT_PM, READ_PM, READ_CLIMATE,
    READ_BATTERY, INIT_LORA, TRANSMIT, WAIT_SERVER,
    CONNECT_WIFI, WAIT_WIFI, SYNC_TIME, SLEEP
};

enum class PmSensor { NONE, IPS_EXISTING, SPS30 };

struct CycleData {
    PmSensor sensor = PmSensor::NONE;
    bool pm_valid = false;
    float pm1 = NAN, pm25 = NAN, pm10 = NAN;
    bool climate_valid = false;
    float temperature = NAN, humidity = NAN;
    bool time_valid = false;
    time_t timestamp = 0;
    bool battery_valid = false;
    float battery_voltage = NAN;
    uint8_t battery_percent = 0;
    float count03 = -1, count05 = -1, count10 = -1, count25 = -1, count50 = -1, count100 = -1;
    uint8_t battery_error = BATTERY_ERROR_NOT_INITIALIZED;
    uint8_t particle_error = 0;
    uint8_t climate_error = SHT4X_ERROR_NOT_INITIALIZED;
    uint16_t dischargeMvPerHour = 0;
    uint32_t batteryMinutesLeft = UINT32_MAX;
};
static CycleData data;

RTC_DATA_ATTR static uint32_t frameSequence = 0;
RTC_DATA_ATTR static uint32_t batteryElapsedSeconds = 0;
RTC_DATA_ATTR static uint16_t batteryBaselineMv = 0;
RTC_DATA_ATTR static uint32_t batteryBaselineSeconds = 0;
RTC_DATA_ATTR static uint16_t filteredDischargeMvPerHour = 0;

static void updateBatteryEstimate(uint16_t currentMv) {
    if (batteryBaselineMv == 0 || currentMv > batteryBaselineMv + 20) {
        /* First sample or charging/external supply: start a new discharge window. */
        batteryBaselineMv=currentMv; batteryBaselineSeconds=batteryElapsedSeconds;
        filteredDischargeMvPerHour=0; return;
    }
    const uint32_t elapsed=batteryElapsedSeconds-batteryBaselineSeconds;
    const uint16_t drop=batteryBaselineMv>currentMv?batteryBaselineMv-currentMv:0;
    if (elapsed>=3600 || drop>=10) {
        const uint32_t rate=elapsed?((uint32_t)drop*3600U+elapsed/2)/elapsed:0;
        if (rate>0 && rate<65536) filteredDischargeMvPerHour=
            filteredDischargeMvPerHour?(uint16_t)((filteredDischargeMvPerHour*3U+rate)/4U):(uint16_t)rate;
        batteryBaselineMv=currentMv; batteryBaselineSeconds=batteryElapsedSeconds;
    }
    data.dischargeMvPerHour=filteredDischargeMvPerHour;
    if (filteredDischargeMvPerHour && currentMv>(uint16_t)(BATTERY_EMPTY_VOLTAGE*1000.0f)) {
        const uint32_t remainingMv=currentMv-(uint16_t)(BATTERY_EMPTY_VOLTAGE*1000.0f);
        data.batteryMinutesLeft=(uint32_t)(((uint64_t)remainingMv*60ULL)/filteredDischargeMvPerHour);
    }
}


static State state = State::INIT_BUS;
static uint32_t deadline;
static AppSettings settings;
static bool syncedThisCycle = false;
RTC_DATA_ATTR static time_t retainedEpoch = 0;
static SPIClass loraSpi(FSPI);
static SX1262 radio = new Module(WIO_LORA_PIN_NSS, WIO_LORA_PIN_DIO1,
                                 WIO_LORA_PIN_RESET, WIO_LORA_PIN_BUSY,
                                 loraSpi);

static const char *sensorName() {
    if (data.sensor == PmSensor::SPS30) return "SPS30";
    if (data.sensor == PmSensor::IPS_EXISTING) return "IPS";
    return "NONE";
}

static void enter(State next) {
    state = next;
    deadline = millis();
}

static void runStateMachine() {
    switch (state) {
        case State::INIT_BUS: {
            sht4x_status_t s = sht4x_begin(PIN_I2C_SDA, PIN_I2C_SCL,
                                            I2C_FREQUENCY_HZ);
            Serial.printf("I2C/SHT4x init: %s\n", sht4x_status_string(s));
            enter(State::DETECT_PM);
            break;
        }
        case State::DETECT_PM:
            if (settings.particleMode != 2 && sps30_is_connected()) data.sensor = PmSensor::SPS30;
            else if (settings.particleMode != 1 && ips_begin(PIN_I2C_SDA, PIN_I2C_SCL,
                               I2C_FREQUENCY_HZ) == IPS_OK) data.sensor = PmSensor::IPS_EXISTING;
            if (data.sensor == PmSensor::NONE) data.particle_error = IPS_ERROR_I2C;
            Serial.printf("Particle sensor: %s\n", sensorName());
            enter(State::START_PM);
            break;

        case State::START_PM:
            if (data.sensor == PmSensor::SPS30) {
                sps30_status_t s = sps30_begin();
                if (s == SPS30_OK) s = sps30_start_measurement();
                data.particle_error = s;
                Serial.printf("SPS30 start: %s\n", sps30_status_string(s));
                deadline = millis() + 30000U;
                state = s == SPS30_OK ? State::WAIT_PM : State::READ_CLIMATE;
            } else {
                enter(State::READ_PM);
            }
            break;

        case State::WAIT_PM: {
            bool ready = false;
            sps30_status_t s = sps30_data_ready(&ready);
            if (s == SPS30_OK && ready) enter(State::READ_PM);
            else if ((int32_t)(millis() - deadline) >= 0) {
                Serial.println("SPS30 measurement timeout");
                enter(State::READ_CLIMATE);
            } else delay(100);
            break;
        }
        case State::READ_PM:
            if (data.sensor == PmSensor::SPS30) {
                sps30_measurement_t m;
                if (sps30_read(&m) == SPS30_OK) {
                    data.pm1 = m.pm1_0; data.pm25 = m.pm2_5; data.pm10 = m.pm10;
                    data.pm_valid = true;
                    data.count05=m.particles_0_5um; data.count10=m.particles_1_0um;
                    data.count25=m.particles_2_5um; data.count50=m.particles_4_0um;
                    data.count100=m.particles_10um; data.particle_error=SPS30_OK;
                }
                (void)sps30_stop_measurement();
                delay(100);
                (void)sps30_sleep();
            } else if (data.sensor == PmSensor::IPS_EXISTING) {
                ips_measurement_t m;
                if (ips_read(&m) == IPS_OK) {
                    data.pm1 = m.pm1_0_atmospheric;
                    data.pm25 = m.pm2_5_atmospheric;
                    data.pm10 = m.pm10_atmospheric;
                    data.pm_valid = true;
                    data.count03=m.particles_0_3um; data.count05=m.particles_0_5um;
                    data.count10=m.particles_1_0um; data.count25=m.particles_2_5um;
                    data.count50=m.particles_5_0um; data.count100=m.particles_10um;
                    data.particle_error=IPS_OK;
                }
            }
            enter(State::READ_CLIMATE);
            break;

        case State::READ_CLIMATE: {
            sht4x_measurement_t m;
            sht4x_status_t cs=sht4x_read_high_precision(&m); data.climate_error=cs;
            if (cs == SHT4X_OK) {
                data.temperature = m.temperature_c;
                data.humidity = m.humidity_percent;
                data.climate_valid = true;
            }
            enter(State::READ_BATTERY);
            break;
        }
        case State::READ_BATTERY: {
            battery_measurement_t m;
            battery_status_t s = battery_begin();
            if (s == BATTERY_OK) s = battery_read(&m);
            if (s == BATTERY_OK) {
                data.battery_voltage = m.voltage;
                data.battery_percent = m.percentage;
                data.battery_valid = true;
                updateBatteryEstimate((uint16_t)(m.voltage*1000.0f));
                Serial.printf("Battery: %.2f V, %u%%\n", m.voltage, m.percentage);
            } else {
                Serial.printf("Battery: %s\n", battery_status_string(s));
            }
            data.battery_error=s;
            enter(State::INIT_LORA);
            break;
        }
        case State::CONNECT_WIFI:
            if (settings.wifiSsid == "CHANGE_ME" || settings.wifiSsid.isEmpty()) {
                Serial.println("Wi-Fi credentials not configured");
                enter(State::SLEEP);
            } else {
                WiFi.mode(WIFI_STA);
                WiFi.begin(settings.wifiSsid.c_str(), settings.wifiPassword.c_str());
                deadline = millis() + 15000U;
                state = State::WAIT_WIFI;
            }
            break;

        case State::WAIT_WIFI:
            if (WiFi.status() == WL_CONNECTED) enter(State::SYNC_TIME);
            else if ((int32_t)(millis() - deadline) >= 0) {
                Serial.println("Wi-Fi connection timeout");
                WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
                enter(State::SLEEP);
            } else delay(100);
            break;

        case State::SYNC_TIME: {
            configTime(APP_GMT_OFFSET_SEC, 0, settings.ntpServer.c_str());
            struct tm utc;
            for (uint8_t i = 0; i < 20 && !getLocalTime(&utc, 250); ++i) delay(250);
            if (getLocalTime(&utc, 10)) {
                time(&data.timestamp);
                data.time_valid = data.timestamp > 1700000000;
                if (data.time_valid) retainedEpoch = data.timestamp;
            }
            WiFi.disconnect(true); WiFi.mode(WIFI_OFF);
            syncedThisCycle = true;
            enter(State::TRANSMIT);
            break;
        }
        case State::INIT_LORA: {
            loraSpi.begin(WIO_LORA_PIN_SCK, WIO_LORA_PIN_MISO,
                          WIO_LORA_PIN_MOSI, WIO_LORA_PIN_NSS);
            pinMode(WIO_LORA_PIN_RF_SWITCH, OUTPUT);
            digitalWrite(WIO_LORA_PIN_RF_SWITCH, HIGH);
            int16_t rc = radio.begin(settings.loraFrequency,
                                     settings.loraBandwidth,
                                     settings.loraSpreading,
                                     settings.loraCodingRate,
                                     settings.loraSyncWord,
                                     settings.loraPower, 8, 1.8f);
            Serial.printf("LoRa init: %d\n", rc);
            state = rc == RADIOLIB_ERR_NONE ? State::TRANSMIT : State::SLEEP;
            break;
        }
        case State::TRANSMIT: {
            sensor_frame_t f={}; f.magic=SENSOR_FRAME_MAGIC; f.version=SENSOR_FRAME_VERSION; f.type=1; f.sequence=++frameSequence; f.unixTime=data.timestamp;
            f.pm1=sensor_scaled(data.pm1,100);f.pm25=sensor_scaled(data.pm25,100);f.pm10=sensor_scaled(data.pm10,100);
            f.count01=-1;f.count03=sensor_scaled(data.count03,1);f.count05=sensor_scaled(data.count05,1);f.count10=sensor_scaled(data.count10,1);f.count25=sensor_scaled(data.count25,1);f.count50=sensor_scaled(data.count50,1);f.count100=sensor_scaled(data.count100,1);
            f.temperature=sensor_scaled(data.temperature,100);f.humidity=sensor_scaled(data.humidity,100);f.vbatMv=data.battery_valid?(uint16_t)(data.battery_voltage*1000):0;f.batteryPercent=data.battery_percent;
            const uint8_t sensor=data.sensor==PmSensor::SPS30?1:data.sensor==PmSensor::IPS_EXISTING?2:0;
            const uint8_t power=2; /* Unknown until a hardware detect signal exists. */
            const uint8_t valid=(data.pm_valid?1:0)|(data.climate_valid?2:0)|
                                (data.battery_valid?4:0)|(data.time_valid?8:0);
            f.statusBits=sensor_status_pack(sensor,power,data.battery_error,
                                            data.particle_error,data.climate_error,valid);
            f.configBits=settings.particleMode&3;
            f.sleepSeconds=min(settings.sleepSeconds,65535UL);
            f.dischargeMvPerHour=data.dischargeMvPerHour;
            f.batteryMinutesLeft=data.batteryMinutesLeft;
            f.crc=sensor_crc16((uint8_t*)&f,sizeof(f)-2);
            int16_t rc=radio.transmit((uint8_t*)&f,sizeof(f));
            Serial.printf("LoRa TX binary (%d), %u bytes, CRC=0x%04X\n",rc,sizeof(f),f.crc);
            enter(syncedThisCycle ? State::SLEEP : State::WAIT_SERVER);
            break;
        }
        case State::WAIT_SERVER: {
            String request;
            Serial.printf("Fenetre de requete serveur: %lu ms\n",
                          (unsigned long)settings.serverWindowMs);
            int16_t rc = radio.receive(request, 0, settings.serverWindowMs * 1000ULL);
            request.trim();
            if (rc == RADIOLIB_ERR_NONE) Serial.printf("LoRa RX: %s\n", request.c_str());
            if (rc == RADIOLIB_ERR_NONE && request == "TIME_SYNC")
                enter(State::CONNECT_WIFI);
            else if (rc == RADIOLIB_ERR_NONE && request.startsWith("CFG ")) {
                String body=request.substring(4); int eq=body.indexOf('=');
                if(eq>0 && configSet(settings,body.substring(0,eq),body.substring(eq+1))){
                    configSave(settings); Serial.println("Configuration LoRa sauvegardee");
                }
                enter(State::SLEEP);
            }
            else enter(State::SLEEP);
            break;
        }
        case State::SLEEP:
            radio.sleep();
            digitalWrite(WIO_LORA_PIN_RF_SWITCH, LOW);
            Serial.printf("Deep sleep for %lu seconds\n", (unsigned long)settings.sleepSeconds);
            Serial.flush();
            esp_sleep_enable_timer_wakeup((uint64_t)settings.sleepSeconds * 1000000ULL);
            esp_deep_sleep_start();
            break;
    }
}

void setup() {
    Serial.begin(115200);
    delay(300);
    Serial.printf("Wake-up cause: %d\n", esp_sleep_get_wakeup_cause());
    configLoad(settings);
    battery_set_divider(settings.batteryR1, settings.batteryR2);
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER && retainedEpoch > 0)
        retainedEpoch += settings.sleepSeconds;
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER)
        batteryElapsedSeconds += settings.sleepSeconds;
    data.timestamp = retainedEpoch;
    data.time_valid = retainedEpoch > 1700000000;
    configPanel(settings, esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_UNDEFINED ? 5000 : 300);
    battery_set_divider(settings.batteryR1, settings.batteryR2);
}

void loop() {
    runStateMachine();
}
