/**
 * @file ConfigManager.cpp
 * @brief Persistent NVS and serial configuration management.
 * @author Matys Labbee
 * @date 2026-07-10
 */
#include "ConfigManager.h"
#include <Preferences.h>
#include "app_config.h"
static Preferences p;

void configSave(const AppSettings &c) {
    p.begin("sensor", false);
    p.putString("ssid",c.wifiSsid); p.putString("pass",c.wifiPassword);
    p.putString("ntp",c.ntpServer); p.putUInt("sleep",c.sleepSeconds);
    p.putFloat("freq",c.loraFrequency); p.putFloat("bw",c.loraBandwidth);
    p.putInt("sf",c.loraSpreading); p.putInt("cr",c.loraCodingRate);
    p.putInt("sync",c.loraSyncWord); p.putInt("power",c.loraPower);
    p.putUInt("rxwin",c.serverWindowMs); p.putFloat("r1",c.batteryR1);
    p.putFloat("r2",c.batteryR2); p.putInt("pmode",c.particleMode);
    p.putString("devname",c.deviceName); p.end();
}
void configLoad(AppSettings &c) {
    p.begin("sensor",true);
    c.wifiSsid=p.getString("ssid",APP_WIFI_SSID); c.wifiPassword=p.getString("pass",APP_WIFI_PASSWORD);
    c.ntpServer=p.getString("ntp",APP_NTP_SERVER); c.sleepSeconds=p.getUInt("sleep",APP_SLEEP_SECONDS);
    c.loraFrequency=p.getFloat("freq",APP_LORA_FREQUENCY_MHZ); c.loraBandwidth=p.getFloat("bw",APP_LORA_BANDWIDTH_KHZ);
    c.loraSpreading=p.getInt("sf",APP_LORA_SPREADING); c.loraCodingRate=p.getInt("cr",APP_LORA_CODING_RATE);
    c.loraSyncWord=p.getInt("sync",APP_LORA_SYNC_WORD); c.loraPower=p.getInt("power",APP_LORA_TX_POWER_DBM);
    c.serverWindowMs=p.getUInt("rxwin",30000); c.batteryR1=p.getFloat("r1",BATTERY_R1_OHMS);
    c.batteryR2=p.getFloat("r2",BATTERY_R2_OHMS); c.particleMode=p.getInt("pmode",0);
    c.deviceName=p.getString("devname","device-bind"); p.end();

    /* Migrate boards that retained the old placeholder values in NVS. */
    if (c.wifiSsid == "CHANGE_ME" || c.wifiSsid.isEmpty()) {
        c.wifiSsid = APP_WIFI_SSID;
        c.wifiPassword = APP_WIFI_PASSWORD;
    }
}
bool configSet(AppSettings &c, const String &keyIn, const String &v) {
    String k=keyIn; k.toLowerCase();
    if(k=="ssid")c.wifiSsid=v; else if(k=="password")c.wifiPassword=v;
    else if(k=="ntp")c.ntpServer=v; else if(k=="sleep")c.sleepSeconds=max(10L,v.toInt());
    else if(k=="frequency")c.loraFrequency=v.toFloat(); else if(k=="bandwidth")c.loraBandwidth=v.toFloat();
    else if(k=="sf")c.loraSpreading=v.toInt(); else if(k=="cr")c.loraCodingRate=v.toInt();
    else if(k=="sync")c.loraSyncWord=strtol(v.c_str(),nullptr,0); else if(k=="power")c.loraPower=v.toInt();
    else if(k=="rxwindow")c.serverWindowMs=max(100L,v.toInt()); else if(k=="r1")c.batteryR1=v.toFloat();
    else if(k=="r2")c.batteryR2=v.toFloat(); else if(k=="pmode")c.particleMode=constrain(v.toInt(),0,2);
    else if(k=="name" && v.length()>0 && v.length()<29)c.deviceName=v;
    else return false; return true;
}
static void show(const AppSettings&c) {
    Serial.println("\n--- CONFIGURATION 115200 BAUD ---");
    Serial.printf("ssid=%s\npassword=%s\nntp=%s\nsleep=%lu\n",c.wifiSsid.c_str(),c.wifiPassword.length()?"********":"",c.ntpServer.c_str(),(unsigned long)c.sleepSeconds);
    Serial.printf("frequency=%.3f\nbandwidth=%.1f\nsf=%d\ncr=%d\nsync=0x%02X\npower=%d\nrxwindow=%lu\nr1=%.0f\nr2=%.0f\npmode=%d\n",c.loraFrequency,c.loraBandwidth,c.loraSpreading,c.loraCodingRate,c.loraSyncWord,c.loraPower,(unsigned long)c.serverWindowMs,c.batteryR1,c.batteryR2,c.particleMode);
    Serial.printf("name=%s\n",c.deviceName.c_str());
    Serial.println("pmode: 0=AUTO, 1=SPS30, 2=IPS7100\nshow | set cle valeur | save | defaults | run");
}
void configPanel(AppSettings&c,uint32_t window) {
    Serial.println("Tapez 'config' pour configurer..."); uint32_t end=millis()+window;
    while((int32_t)(millis()-end)<0&&!Serial.available())delay(10); if(!Serial.available())return;
    String s=Serial.readStringUntil('\n');s.trim();if(!s.equalsIgnoreCase("config"))return;show(c);
    for(;;){if(!Serial.available()){delay(10);continue;}s=Serial.readStringUntil('\n');s.trim();
        if(s=="run")return; if(s=="show"||s=="help")show(c);
        else if(s=="save"){configSave(c);Serial.println("Sauvegarde OK");}
        else if(s=="defaults"){p.begin("sensor",false);p.clear();p.end();configLoad(c);show(c);}
        else if(s.startsWith("set ")){int x=s.indexOf(' ',4);Serial.println(x>4&&configSet(c,s.substring(4,x),s.substring(x+1))?"OK; tapez save":"Invalide");}
        else Serial.println("Commande inconnue");}
}
