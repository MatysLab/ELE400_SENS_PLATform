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
#include <esp_system.h>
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
    INIT_BUS, DETECT_PM, START_PM, WAIT_IPS_WAKE, WAIT_PM, READ_PM, READ_CLIMATE,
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
    float count01 = -1, count03 = -1, count05 = -1, count10 = -1;
    float count25 = -1, count50 = -1, count100 = -1;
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
static bool radioInitialized = false;
RTC_DATA_ATTR static time_t retainedEpoch = 0;
static SPIClass loraSpi(FSPI);
static SX1262 radio = new Module(WIO_LORA_PIN_NSS, WIO_LORA_PIN_DIO1,
                                 WIO_LORA_PIN_RESET, WIO_LORA_PIN_BUSY,
                                 loraSpi);
static volatile uint8_t lastWifiDisconnectReason = 0;

static String hardwareId() {
    char value[17];
    snprintf(value, sizeof(value), "%016llX", (unsigned long long)ESP.getEfuseMac());
    return String(value);
}

static String percentDecode(const String &value) {
    String decoded;
    for (size_t i=0;i<value.length();++i) {
        if (value[i]=='%' && i+2<value.length()) {
            char hex[3]={value[i+1],value[i+2],0}; decoded+=(char)strtol(hex,nullptr,16); i+=2;
        } else if (value[i]=='+') decoded+=' '; else decoded+=value[i];
    }
    return decoded;
}

static bool pairingRequested() {
    /*
     * GPIO8 is normally driven by the SX1262 BUSY output. For pairing only,
     * the installer disconnects BUSY and pulls GPIO8 high. A normal BUSY line
     * should settle low well before this five-second qualification completes.
     */
    pinMode(WIO_LORA_PIN_BUSY, INPUT);
    const uint32_t start=millis();
    while (millis()-start<APP_PAIRING_DETECT_MS) {
        if (digitalRead(WIO_LORA_PIN_BUSY)!=HIGH) return false;
        delay(20);
    }
    Serial.println("Pairing selected; reconnect GPIO8 to SX1262 BUSY");
    while (digitalRead(WIO_LORA_PIN_BUSY)==HIGH) delay(20);
    delay(50);
    return true;
}

static void runPairingMode() {
    settings.deviceName="device-bind"; configSave(settings);
    loraSpi.begin(WIO_LORA_PIN_SCK,WIO_LORA_PIN_MISO,WIO_LORA_PIN_MOSI,WIO_LORA_PIN_NSS);
    pinMode(WIO_LORA_PIN_RF_SWITCH,OUTPUT); digitalWrite(WIO_LORA_PIN_RF_SWITCH,HIGH);
    // Pairing always uses the gateway's well-known channel. Saved runtime
    // settings may differ and must not make a device undiscoverable.
    const int16_t beginResult=radio.begin(APP_LORA_FREQUENCY_MHZ,APP_LORA_BANDWIDTH_KHZ,
        APP_LORA_SPREADING,APP_LORA_CODING_RATE,APP_LORA_SYNC_WORD,
        APP_LORA_TX_POWER_DBM,8,1.8f);
    Serial.printf("Pairing mode, radio=%d, id=%s, %.1fMHz BW%.1f SF%d CR%d sync=0x%02X\n",
        beginResult,hardwareId().c_str(),APP_LORA_FREQUENCY_MHZ,APP_LORA_BANDWIDTH_KHZ,
        APP_LORA_SPREADING,APP_LORA_CODING_RATE,APP_LORA_SYNC_WORD);
    if (beginResult!=RADIOLIB_ERR_NONE) return;
    while (true) {
        String ready="PAIR_READY|"+hardwareId()+"|device-bind";
        digitalWrite(WIO_LORA_PIN_RF_SWITCH,LOW);
        const int16_t txResult=radio.transmit(ready);
        Serial.printf("PAIR_READY TX=%d\n",txResult);
        digitalWrite(WIO_LORA_PIN_RF_SWITCH,HIGH);
        String reply; const int16_t rc=radio.receive(reply,0,1500); reply.trim();
        const String prefix="PAIR_SET|"+hardwareId()+"|";
        if (rc==RADIOLIB_ERR_NONE && reply.startsWith(prefix)) {
            const String name=percentDecode(reply.substring(prefix.length()));
            if (name.length()>0 && name.length()<29) {
                settings.deviceName=name; configSave(settings);
                digitalWrite(WIO_LORA_PIN_RF_SWITCH,LOW);
                radio.transmit("PAIR_OK|"+hardwareId()+"|"+settings.deviceName);
                Serial.printf("Paired as %s\n",settings.deviceName.c_str());
                delay(250); ESP.restart();
            }
        }
        delay(500);
    }
}

static void onWifiDisconnected(WiFiEvent_t event, WiFiEventInfo_t info) {
    (void)event;
    lastWifiDisconnectReason = info.wifi_sta_disconnected.reason;
}

static const char *sensorName() {
    if (data.sensor == PmSensor::SPS30) return "SPS30";
    if (data.sensor == PmSensor::IPS_EXISTING) return "IPS";
    return "NONE";
}

static bool configureLowestWifiPower() {
    /*
     * WiFi.mode() starts the driver synchronously, but Arduino records the
     * STA_STARTED event asynchronously. Allow that event to arrive before
     * applying the power settings, otherwise the Arduino wrapper can reject
     * them. This runs before scanning or associating with an access point.
     */
    delay(150);
    const bool txPowerSet = WiFi.setTxPower(WIFI_POWER_MINUS_1dBm);
    const bool modemSleepSet = WiFi.setSleep(WIFI_PS_MAX_MODEM);
    Serial.printf("Wi-Fi TX power: -1 dBm (%s)\n",
                  txPowerSet ? "configured" : "configuration failed");
    Serial.printf("Wi-Fi power saving: maximum modem sleep (%s)\n",
                  modemSleepSet ? "configured" : "configuration failed");
    return txPowerSet && modemSleepSet;
}

static const char *wifiAuthName(wifi_auth_mode_t authMode) {
    switch (authMode) {
        case WIFI_AUTH_OPEN: return "open";
        case WIFI_AUTH_WEP: return "WEP";
        case WIFI_AUTH_WPA_PSK: return "WPA";
        case WIFI_AUTH_WPA2_PSK: return "WPA2";
        case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/WPA2";
        case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2-Enterprise";
        case WIFI_AUTH_WPA3_PSK: return "WPA3";
        case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/WPA3";
        default: return "unknown";
    }
}

static void scanWifiAtBoot() {
    Serial.println("Scanning for Wi-Fi networks...");
    WiFi.mode(WIFI_STA);
    (void)configureLowestWifiPower();
    WiFi.disconnect(false, false);
    delay(100);

    /* Passive scanning listens for beacons without transmitting probe frames. */
    const int16_t count = WiFi.scanNetworks(false, true, true);
    if (count < 0) {
        Serial.printf("Wi-Fi scan failed: %d\n", count);
    } else if (count == 0) {
        Serial.println("No Wi-Fi networks found");
    } else {
        Serial.printf("Found %d Wi-Fi network%s:\n", count,
                      count == 1 ? "" : "s");
        for (int16_t i = 0; i < count; ++i) {
            Serial.printf("%2d. %-32s RSSI=%4d dBm  channel=%2d  security=%s%s\n",
                          i + 1, WiFi.SSID(i).c_str(), WiFi.RSSI(i),
                          WiFi.channel(i), wifiAuthName(WiFi.encryptionType(i)),
                          WiFi.SSID(i) == settings.wifiSsid ? "  <-- configured" : "");
        }
    }

    WiFi.scanDelete();
}

static void connectWifiAndSyncTimeAtBoot() {
    Serial.printf("Connecting to Wi-Fi: %s\n", settings.wifiSsid.c_str());
    lastWifiDisconnectReason = 0;
    const bool connectionPowerSet = WiFi.setTxPower(WIFI_POWER_8_5dBm);
    WiFi.setSleep(WIFI_PS_NONE);
    Serial.printf("Wi-Fi connection TX power: 8.5 dBm (%s)\n",
                  connectionPowerSet ? "configured" : "configuration failed");
    WiFi.begin(settings.wifiSsid.c_str(), settings.wifiPassword.c_str());

    const uint32_t connectDeadline = millis() + APP_WIFI_CONNECT_TIMEOUT_MS;
    uint32_t nextProgress = millis() + 1000U;
    while (WiFi.status() != WL_CONNECTED &&
           (int32_t)(millis() - connectDeadline) < 0) {
        delay(100);
        if ((int32_t)(millis() - nextProgress) >= 0) {
            Serial.print('.');
            Serial.flush();
            nextProgress += 1000U;
        }
    }
    Serial.println();

    if (WiFi.status() != WL_CONNECTED) {
        Serial.printf("Wi-Fi connection timeout after %lu seconds (status=%d)\n",
                      (unsigned long)(APP_WIFI_CONNECT_TIMEOUT_MS / 1000U),
                      (int)WiFi.status());
        Serial.printf("Last Wi-Fi disconnect reason: %u\n",
                      (unsigned int)lastWifiDisconnectReason);
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
        return;
    }

    Serial.printf("Wi-Fi connected, RSSI=%d dBm, IP=%s\n",
                  WiFi.RSSI(), WiFi.localIP().toString().c_str());
    const bool lowTxPowerSet = WiFi.setTxPower(WIFI_POWER_MINUS_1dBm);
    const bool modemSleepSet = WiFi.setSleep(WIFI_PS_MAX_MODEM);
    Serial.printf("Connected Wi-Fi TX power: -1 dBm (%s)\n",
                  lowTxPowerSet ? "configured" : "configuration failed");
    Serial.printf("Connected Wi-Fi power saving: maximum modem sleep (%s)\n",
                  modemSleepSet ? "configured" : "configuration failed");
    configTzTime(APP_TIMEZONE, settings.ntpServer.c_str());

    struct tm localTime;
    bool timeReady = false;
    for (uint8_t i = 0; i < 20 && !timeReady; ++i) {
        timeReady = getLocalTime(&localTime, 500);
    }

    if (timeReady) {
        char dateTime[32];
        strftime(dateTime, sizeof(dateTime), "%Y-%m-%d %H:%M:%S %Z", &localTime);
        time(&data.timestamp);
        data.time_valid = data.timestamp > 1700000000;
        if (data.time_valid) retainedEpoch = data.timestamp;
        Serial.printf("Network date and time: %s\n", dateTime);
    } else {
        Serial.println("NTP time synchronization failed");
    }

    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    Serial.println("Wi-Fi disabled");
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
        case State::DETECT_PM: {
            if (settings.particleMode != 2 && sps30_is_connected()) {
                data.sensor = PmSensor::SPS30;
            } else if (settings.particleMode != 1) {
                ips_status_t s = ips_begin(PIN_I2C_SDA, PIN_I2C_SCL,
                                           I2C_FREQUENCY_HZ);
                if (s != IPS_OK) {
                    /* A sleeping IPS may ignore an address-only probe. */
                    for (uint8_t attempt = 1U; attempt <= 5U; ++attempt) {
                        s = ips_wake();
                        if (s == IPS_OK) {
                            Serial.printf("IPS-7100 answered wake during detection "
                                          "(attempt %u)\n", attempt);
                            break;
                        }
                        delay(100);
                    }
                }
                if (s == IPS_OK) data.sensor = PmSensor::IPS_EXISTING;
            }
            if (data.sensor == PmSensor::NONE) data.particle_error = IPS_ERROR_I2C;
            Serial.printf("Particle sensor: %s\n", sensorName());
            enter(State::START_PM);
            break;
        }

        case State::START_PM:
            if (data.sensor == PmSensor::SPS30) {
                sps30_status_t s = sps30_begin();
                if (s == SPS30_OK) s = sps30_start_measurement();
                data.particle_error = s;
                Serial.printf("SPS30 start: %s\n", sps30_status_string(s));
                deadline = millis() + 30000U;
                state = s == SPS30_OK ? State::WAIT_PM : State::READ_CLIMATE;
            } else if (data.sensor == PmSensor::IPS_EXISTING) {
                const ips_status_t s = ips_wake();
                data.particle_error = s;
                Serial.printf("IPS-7100 wake: %s\n", ips_status_string(s));
                deadline = millis() + IPS_WARMUP_MS;
                state = s == IPS_OK ? State::WAIT_IPS_WAKE : State::READ_CLIMATE;
            } else {
                enter(State::READ_CLIMATE);
            }
            break;

        case State::WAIT_IPS_WAKE:
            if ((int32_t)(millis() - deadline) >= 0) {
                const ips_status_t s = ips_start_measurement();
                data.particle_error = s;
                Serial.printf("IPS-7100 start sample: %s\n",
                              ips_status_string(s));
                deadline = millis() + IPS_SAMPLE_TIME_MS;
                if (s == IPS_OK) state = State::WAIT_PM;
                else {
                    delay(100);
                    (void)ips_sleep();
                    state = State::READ_CLIMATE;
                }
            } else delay(100);
            break;

        case State::WAIT_PM: {
            if (data.sensor == PmSensor::SPS30) {
                bool ready = false;
                const sps30_status_t s = sps30_data_ready(&ready);
                if (s == SPS30_OK && ready) enter(State::READ_PM);
                else if ((int32_t)(millis() - deadline) >= 0) {
                    Serial.println("SPS30 measurement timeout");
                    enter(State::READ_CLIMATE);
                } else delay(100);
            } else if (data.sensor == PmSensor::IPS_EXISTING) {
                if ((int32_t)(millis() - deadline) >= 0) enter(State::READ_PM);
                else delay(100);
            } else {
                enter(State::READ_CLIMATE);
            }
            break;
        }
        case State::READ_PM:
            if (data.sensor == PmSensor::SPS30) {
                sps30_measurement_t m;
                const sps30_status_t s = sps30_read(&m);
                data.particle_error = s;
                if (s == SPS30_OK) {
                    data.pm1 = m.pm1_0; data.pm25 = m.pm2_5; data.pm10 = m.pm10;
                    data.pm_valid = true;
                    data.count05=m.particles_0_5um; data.count10=m.particles_1_0um;
                    data.count25=m.particles_2_5um; data.count50=m.particles_4_0um;
                    data.count100=m.particles_10um; data.particle_error=SPS30_OK;
                } else {
                    Serial.printf("SPS30 read failed: %s\n", sps30_status_string(s));
                }
                (void)sps30_stop_measurement();
                delay(100);
                (void)sps30_sleep();
            } else if (data.sensor == PmSensor::IPS_EXISTING) {
                ips_measurement_t m;
                const ips_status_t s = ips_read(&m);
                data.particle_error = s;
                if (s == IPS_OK) {
                    data.pm1 = m.pm1_0;
                    data.pm25 = m.pm2_5;
                    data.pm10 = m.pm10;
                    data.pm_valid = true;
                    data.count01=m.particles_0_1um; data.count03=m.particles_0_3um;
                    data.count05=m.particles_0_5um;
                    data.count10=m.particles_1_0um; data.count25=m.particles_2_5um;
                    data.count50=m.particles_5_0um; data.count100=m.particles_10um;
                    Serial.printf("IPS-7100 PM ug/m3 [0.1,0.3,0.5,1.0,2.5,5.0,10]: "
                                  "%.2f, %.2f, %.2f, %.2f, %.2f, %.2f, %.2f\n",
                                  m.pm0_1, m.pm0_3, m.pm0_5, m.pm1_0,
                                  m.pm2_5, m.pm5_0, m.pm10);
                    Serial.printf("IPS-7100 PC #/L [0.1,0.3,0.5,1.0,2.5,5.0,10]: "
                                  "%lu, %lu, %lu, %lu, %lu, %lu, %lu\n",
                                  (unsigned long)m.particles_0_1um,
                                  (unsigned long)m.particles_0_3um,
                                  (unsigned long)m.particles_0_5um,
                                  (unsigned long)m.particles_1_0um,
                                  (unsigned long)m.particles_2_5um,
                                  (unsigned long)m.particles_5_0um,
                                  (unsigned long)m.particles_10um);
                    if (m.protocol_version == 1U) {
                        Serial.printf("IPS-7100 protocol V1.0.2, XOR: PC=0x%02X, PM=0x%02X\n",
                                      m.particle_checksum, m.pm_checksum);
                    } else {
                        Serial.printf("IPS-7100 newer protocol, CRC16: PC=0x%04X, "
                                      "PM=0x%04X, event=%u\n",
                                      m.particle_checksum, m.pm_checksum,
                                      m.event_info);
                    }
                } else {
                    Serial.printf("IPS-7100 read failed: %s\n", ips_status_string(s));
                }
                delay(100);
                const ips_status_t stop_status = ips_stop_measurement();
                Serial.printf("IPS-7100 stop sample: %s\n",
                              ips_status_string(stop_status));
                delay(100);
                const ips_status_t sleep_status = ips_sleep();
                Serial.printf("IPS-7100 sleep: %s\n",
                              ips_status_string(sleep_status));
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
                Serial.printf("SHT4x: %.2f C, %.2f %%RH\n",
                              m.temperature_c, m.humidity_percent);
            } else {
                Serial.printf("SHT4x read failed: %s\n",
                              sht4x_status_string(cs));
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
                (void)configureLowestWifiPower();
                WiFi.begin(settings.wifiSsid.c_str(), settings.wifiPassword.c_str());
                deadline = millis() + APP_WIFI_CONNECT_TIMEOUT_MS;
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
            configTzTime(APP_TIMEZONE, settings.ntpServer.c_str());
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
#if !APP_LORA_ENABLED
            Serial.println("LoRa disabled; skipping radio initialization and transmission");
            enter(State::SLEEP);
            break;
#else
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
            radioInitialized = rc == RADIOLIB_ERR_NONE;
            state = radioInitialized ? State::TRANSMIT : State::SLEEP;
            break;
#endif
        }
        case State::TRANSMIT: {
            sensor_frame_t f={}; f.magic=SENSOR_FRAME_MAGIC; f.version=SENSOR_FRAME_VERSION; f.type=1; f.sequence=++frameSequence; f.unixTime=data.timestamp;
            f.pm1=sensor_scaled(data.pm1,100);f.pm25=sensor_scaled(data.pm25,100);f.pm10=sensor_scaled(data.pm10,100);
            f.count01=sensor_scaled(data.count01,1);f.count03=sensor_scaled(data.count03,1);f.count05=sensor_scaled(data.count05,1);f.count10=sensor_scaled(data.count10,1);f.count25=sensor_scaled(data.count25,1);f.count50=sensor_scaled(data.count50,1);f.count100=sensor_scaled(data.count100,1);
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
            f.hardwareId=ESP.getEfuseMac();
            strncpy(f.deviceName,settings.deviceName.c_str(),sizeof(f.deviceName)-1);
            f.crc=sensor_crc16((uint8_t*)&f,sizeof(f)-2);
            digitalWrite(WIO_LORA_PIN_RF_SWITCH, LOW);
            int16_t rc=radio.transmit((uint8_t*)&f,sizeof(f));
            Serial.printf("LoRa TX binary (%d), %u bytes, CRC=0x%04X\n",rc,sizeof(f),f.crc);
            enter(syncedThisCycle ? State::SLEEP : State::WAIT_SERVER);
            break;
        }
        case State::WAIT_SERVER: {
            String request;
            digitalWrite(WIO_LORA_PIN_RF_SWITCH, HIGH);
            Serial.printf("Fenetre de requete serveur: %lu ms\n",
                          (unsigned long)settings.serverWindowMs);
            int16_t rc = radio.receive(request, 0, settings.serverWindowMs);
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
#if APP_LORA_ENABLED
            if (radioInitialized) radio.sleep();
            digitalWrite(WIO_LORA_PIN_RF_SWITCH, LOW);
#endif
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
    WiFi.onEvent(onWifiDisconnected, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
    configLoad(settings);
    if (pairingRequested()) runPairingMode();

    /* Keep the USB serial console active and visibly confirm every boot. */
    for (uint8_t second = 1; second <= 10; ++second) {
        Serial.printf("ESP32-C3 booting... %u/10 seconds\n", second);
        Serial.flush();
        delay(1000);
    }

    const esp_reset_reason_t resetReason = esp_reset_reason();
    Serial.printf("Reset reason: %d\n", (int)resetReason);
    Serial.printf("Wake-up cause: %d\n", esp_sleep_get_wakeup_cause());
    battery_set_divider(settings.batteryR1, settings.batteryR2);
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER && retainedEpoch > 0)
        retainedEpoch += settings.sleepSeconds;
    if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_TIMER)
        batteryElapsedSeconds += settings.sleepSeconds;
    data.timestamp = retainedEpoch;
    data.time_valid = retainedEpoch > 1700000000;
    configPanel(settings, esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_UNDEFINED ? 5000 : 300);
    battery_set_divider(settings.batteryR1, settings.batteryR2);

    scanWifiAtBoot();
    connectWifiAndSyncTimeAtBoot();
    Serial.println("Waiting 2 seconds for particle-sensor power to settle...");
    delay(2000);
}

void loop() {
    runStateMachine();
}
