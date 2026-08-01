/**
 * @file ConfigManager.h
 * @brief Public interface for persistent sensor-node configuration.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#ifndef CONFIG_MANAGER_H
#define CONFIG_MANAGER_H
#include <Arduino.h>
#include "Battery.h"
struct AppSettings {
    String wifiSsid, wifiPassword, ntpServer, deviceName;
    uint32_t sleepSeconds, serverWindowMs;
    float loraFrequency, loraBandwidth, batteryR1, batteryR2;
    int loraSpreading, loraCodingRate, loraSyncWord, loraPower;
    int particleMode;
};
void configLoad(AppSettings &c);
void configPanel(AppSettings &c, uint32_t entryWindowMs);
bool configSet(AppSettings &c, const String &key, const String &value);
void configSave(const AppSettings &c);
#endif
