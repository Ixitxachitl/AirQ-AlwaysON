#include "DataBase.hpp"
#include "config.h"

#include <cJSON.h>
#include <LittleFS.h>
#include <Preferences.h>


void DataBase::saveToFile() {
    cJSON *rootObject = NULL;
    cJSON *configObject = NULL;
    cJSON *wifiObject = NULL;
    cJSON *rtcObject = NULL;
    cJSON *ntpObject = NULL;
    cJSON *ezdataObject = NULL;
    cJSON *buzzerObject = NULL;
    cJSON *unitsObject = NULL;
    cJSON *calibrationObject = NULL;
    cJSON *co2Object = NULL;
    File configfile;
    char *str = NULL;

    rootObject = cJSON_CreateObject();
    if (rootObject == NULL) {
        goto OUT;
    }

    configObject = cJSON_CreateObject();
    if (configObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(rootObject, "config", configObject);

    cJSON_AddBoolToObject(configObject, "factory_state", factoryState);

    wifiObject = cJSON_CreateObject();
    if (wifiObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(configObject, "wifi", wifiObject);
    cJSON_AddStringToObject(wifiObject, "ssid", wifi.ssid.c_str());
    cJSON_AddStringToObject(wifiObject, "password", wifi.password.c_str());

    rtcObject = cJSON_CreateObject();
    if (rtcObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(configObject, "rtc", rtcObject);
    cJSON_AddNumberToObject(rtcObject, "sleep_interval", rtc.sleepInterval);

    ntpObject = cJSON_CreateObject();
    if (ntpObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(configObject, "ntp", ntpObject);
    cJSON_AddStringToObject(ntpObject, "server_0", ntp.ntpServer0.c_str());
    cJSON_AddStringToObject(ntpObject, "server_1", ntp.ntpServer1.c_str());
    cJSON_AddStringToObject(ntpObject, "tz", ntp.tz.c_str());

    ezdataObject = cJSON_CreateObject();
    if (ezdataObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(configObject, "ezdata2", ezdataObject);
    cJSON_AddStringToObject(ezdataObject, "dev_token", ezdata2.devToken.c_str());

    buzzerObject = cJSON_CreateObject();
    if (buzzerObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(configObject, "buzzer", buzzerObject);
    cJSON_AddBoolToObject(buzzerObject, "mute", buzzer.onoff);

    unitsObject = cJSON_CreateObject();
    if (unitsObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(configObject, "units", unitsObject);
    cJSON_AddBoolToObject(unitsObject, "use_fahrenheit", units.useFahrenheit);
    cJSON_AddBoolToObject(unitsObject, "use_feet", units.useFeet);
    cJSON_AddBoolToObject(unitsObject, "use_24_hour", units.use24Hour);

    calibrationObject = cJSON_CreateObject();
    if (calibrationObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(configObject, "calibration", calibrationObject);
    cJSON_AddNumberToObject(calibrationObject, "scd40_temp_offset", calibration.scd40TempOffset);
    cJSON_AddNumberToObject(calibrationObject, "sen55_temp_offset", calibration.sen55TempOffset);
    cJSON_AddNumberToObject(calibrationObject, "scd40_humidity_offset", calibration.scd40HumidityOffset);
    cJSON_AddNumberToObject(calibrationObject, "sen55_humidity_offset", calibration.sen55HumidityOffset);

    co2Object = cJSON_CreateObject();
    if (co2Object == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(configObject, "co2", co2Object);
    cJSON_AddBoolToObject(co2Object, "auto_calibration", co2.autoCalibration);
    cJSON_AddNumberToObject(co2Object, "altitude", co2.altitude);

    cJSON_AddStringToObject(configObject, "nickname", nickname.c_str());

    cJSON_AddBoolToObject(rootObject, "test", isFactoryTestMode);

    configfile = FILESYSTEM.open("/db.json", FILE_WRITE);
    str = cJSON_Print(rootObject);
    configfile.write((const uint8_t *)str, strlen(str));
    configfile.close();

OUT:
    free(str);
    cJSON_Delete(rootObject);
    return;
}


void DataBase::dump() {
    log_d("config:");
    log_d("  factory_state: %d", factoryState);

    log_d("  wifi:");
    log_d("    ssid: %s", wifi.ssid.c_str());
    log_d("    password: %s", wifi.password.c_str());

    log_d("  rtc:");
    log_d("    sleep_interval: %d", rtc.sleepInterval);

    log_d("  ntp:");
    log_d("    server_0: %s", ntp.ntpServer0.c_str());
    log_d("    server_1: %s", ntp.ntpServer1.c_str());
    log_d("    tz: %s", ntp.tz.c_str());

    log_d("  ezdata2:");
    log_d("    dev_token: %s", ezdata2.devToken.c_str());

    log_d("  buzzer:");
    log_d("    onoff: %d", buzzer.onoff);

    log_d("  units:");
    log_d("    use_fahrenheit: %d", units.useFahrenheit);
    log_d("    use_feet: %d", units.useFeet);
    log_d("    use_24_hour: %d", units.use24Hour);

    log_d("  co2:");
    log_d("    auto_calibration: %d", co2.autoCalibration);
    log_d("    altitude: %u", co2.altitude);

    log_d("  nickname: %s", nickname.c_str());
    log_d("  isFactoryTestMode: %d", isFactoryTestMode);
}


void DataBase::loadFromFile(void) {
    log_i("Load DateBase...");

    File dbfile = FILESYSTEM.open("/db.json", "r");
    if (!dbfile) {
        log_i("Error opening file.");
        return;
    }

    char *buffer = (char *)malloc(dbfile.size());
    size_t buffer_len = dbfile.size();

    while (dbfile.available()) {
        dbfile.readBytes(buffer, dbfile.size());
    }
    dbfile.close();

    cJSON *rootObject = cJSON_ParseWithLength(buffer, buffer_len);
    if (rootObject == NULL) {
        log_i("Error opening file.");
        return;
    }

    cJSON *configObject = cJSON_GetObjectItem(rootObject, "config");
    cJSON *wifiObject = cJSON_GetObjectItem(configObject, "wifi");
    cJSON *ssidObject = cJSON_GetObjectItem(wifiObject, "ssid");
    cJSON *pskObject = cJSON_GetObjectItem(wifiObject, "password");
    wifi.ssid = String(ssidObject->valuestring);
    wifi.password = String(pskObject->valuestring);

    cJSON *factoryStateObject = cJSON_GetObjectItem(configObject, "factory_state");
    factoryState = cJSON_IsTrue(factoryStateObject);

    cJSON *rtcObject = cJSON_GetObjectItem(configObject, "rtc");
    cJSON *sleepIntervalObject = cJSON_GetObjectItem(rtcObject, "sleep_interval");
    rtc.sleepInterval = sleepIntervalObject->valueint;

    cJSON *ntpObject = cJSON_GetObjectItem(configObject, "ntp");
    cJSON *server0Object = cJSON_GetObjectItem(ntpObject, "server_0");
    cJSON *server1Object = cJSON_GetObjectItem(ntpObject, "server_1");
    cJSON *tzObject = cJSON_GetObjectItem(ntpObject, "tz");
    ntp.ntpServer0 = String(server0Object->valuestring);
    ntp.ntpServer1 = String(server1Object->valuestring);
    ntp.tz = String(tzObject->valuestring);

    cJSON *ezdataObject = cJSON_GetObjectItem(configObject, "ezdata2");
    cJSON *tokenObject = cJSON_GetObjectItem(ezdataObject, "dev_token");
    ezdata2.devToken = String(tokenObject->valuestring);

    cJSON *buzzerObject = cJSON_GetObjectItem(configObject, "buzzer");
    if (cJSON_IsTrue(cJSON_GetObjectItem(buzzerObject, "mute"))) {
        buzzer.onoff = true;
    } else {
        buzzer.onoff = false;
    }

    cJSON *unitsObject = cJSON_GetObjectItem(configObject, "units");
    if (unitsObject) {
        cJSON *use24HourObject = cJSON_GetObjectItem(unitsObject, "use_24_hour");

        units.useFahrenheit = cJSON_IsTrue(cJSON_GetObjectItem(unitsObject, "use_fahrenheit"));
        units.useFeet = cJSON_IsTrue(cJSON_GetObjectItem(unitsObject, "use_feet"));
        // Absent means the 24-hour clock the device has always shown
        units.use24Hour = use24HourObject ? cJSON_IsTrue(use24HourObject) : true;
    } else {
        units.useFahrenheit = false; // Default to Celsius
        units.useFeet = false;       // and metres
        units.use24Hour = true;      // and a 24-hour clock
    }

    cJSON *calibrationObject = cJSON_GetObjectItem(configObject, "calibration");
    if (calibrationObject) {
        cJSON *scd40TempObj = cJSON_GetObjectItem(calibrationObject, "scd40_temp_offset");
        cJSON *sen55TempObj = cJSON_GetObjectItem(calibrationObject, "sen55_temp_offset");
        cJSON *scd40HumidityObj = cJSON_GetObjectItem(calibrationObject, "scd40_humidity_offset");
        cJSON *sen55HumidityObj = cJSON_GetObjectItem(calibrationObject, "sen55_humidity_offset");
        
        calibration.scd40TempOffset = scd40TempObj ? (float)cJSON_GetNumberValue(scd40TempObj) : 0.0f;
        calibration.sen55TempOffset = sen55TempObj ? (float)cJSON_GetNumberValue(sen55TempObj) : 0.0f;
        calibration.scd40HumidityOffset = scd40HumidityObj ? (float)cJSON_GetNumberValue(scd40HumidityObj) : 0.0f;
        calibration.sen55HumidityOffset = sen55HumidityObj ? (float)cJSON_GetNumberValue(sen55HumidityObj) : 0.0f;
    } else {
        // Default values if calibration section is missing
        calibration.scd40TempOffset = 0.0f;
        calibration.sen55TempOffset = 0.0f;
        calibration.scd40HumidityOffset = 0.0f;
        calibration.sen55HumidityOffset = 0.0f;
    }

    cJSON *co2Object = cJSON_GetObjectItem(configObject, "co2");
    if (co2Object) {
        cJSON *ascObject = cJSON_GetObjectItem(co2Object, "auto_calibration");
        cJSON *altitudeObject = cJSON_GetObjectItem(co2Object, "altitude");

        // ASC is on unless the config says otherwise, matching the sensor default
        co2.autoCalibration = ascObject ? cJSON_IsTrue(ascObject) : true;
        co2.altitude = altitudeObject ? (uint16_t)cJSON_GetNumberValue(altitudeObject) : 0;
    } else {
        co2.autoCalibration = true;
        co2.altitude = 0;
    }

    cJSON *nicknameObject = cJSON_GetObjectItem(configObject, "nickname");
    if (nicknameObject) {
        nickname = String(nicknameObject->valuestring);
    }

    // Test code, please ignore it.
    cJSON *testObject = cJSON_GetObjectItem(rootObject, "test");
    if (testObject) {
        isFactoryTestMode = cJSON_IsTrue(testObject);
    }

    cJSON_Delete(rootObject);
    free(buffer);
}

void DataBase::saveToNVS() {
    Preferences prefs;
    prefs.begin("airq_config", false);
    
    // Save WiFi settings
    prefs.putString("wifi_ssid", wifi.ssid);
    prefs.putString("wifi_password", wifi.password);
    
    // Save calibration settings (shortened key names for NVS 15-char limit)
    prefs.putFloat("scd40_temp", calibration.scd40TempOffset);
    prefs.putFloat("sen55_temp", calibration.sen55TempOffset);
    prefs.putFloat("scd40_hum", calibration.scd40HumidityOffset);
    prefs.putFloat("sen55_hum", calibration.sen55HumidityOffset);
    
    // Save other user settings (shortened keys)
    prefs.putBool("asc", co2.autoCalibration);
    prefs.putUShort("alt", co2.altitude);
    prefs.putBool("use_f", units.useFahrenheit);
    prefs.putBool("use_ft", units.useFeet);
    prefs.putBool("use_24h", units.use24Hour);
    prefs.putBool("buzzer", buzzer.onoff);
    prefs.putUInt("interval", rtc.sleepInterval);
    prefs.putString("ntp0", ntp.ntpServer0);
    prefs.putString("ntp1", ntp.ntpServer1);
    prefs.putString("tz", ntp.tz);
    prefs.putString("name", nickname);
    prefs.putString("token", ezdata2.devToken);
    
    // Mark that we have saved calibration settings (shortened key)
    prefs.putBool("cal_saved", true);
    
    prefs.end();
    Serial.println("Settings saved to NVS");
}

void DataBase::loadFromNVS() {
    Preferences prefs;
    prefs.begin("airq_config", true); // read-only
    
    Serial.println("Loading settings from NVS...");
    
    // Load WiFi settings
    wifi.ssid = prefs.getString("wifi_ssid", "");
    wifi.password = prefs.getString("wifi_password", "");
    
    // Load calibration settings (shortened key names)
    calibration.scd40TempOffset = prefs.getFloat("scd40_temp", 0.0f);
    calibration.sen55TempOffset = prefs.getFloat("sen55_temp", 0.0f);
    calibration.scd40HumidityOffset = prefs.getFloat("scd40_hum", 0.0f);
    calibration.sen55HumidityOffset = prefs.getFloat("sen55_hum", 0.0f);
    
    Serial.printf("Loaded calibration: SCD40 temp=%.2f, SCD40 hum=%.2f, SEN55 temp=%.2f, SEN55 hum=%.2f\n",
                  calibration.scd40TempOffset, calibration.scd40HumidityOffset,
                  calibration.sen55TempOffset, calibration.sen55HumidityOffset);
    
    // Load other user settings (shortened keys)
    co2.autoCalibration = prefs.getBool("asc", true);
    co2.altitude = prefs.getUShort("alt", 0);
    units.useFahrenheit = prefs.getBool("use_f", false);
    units.useFeet = prefs.getBool("use_ft", false);
    units.use24Hour = prefs.getBool("use_24h", true);
    buzzer.onoff = prefs.getBool("buzzer", true);
    rtc.sleepInterval = prefs.getUInt("interval", 30);
    ntp.ntpServer0 = prefs.getString("ntp0", "pool.ntp.org");
    ntp.ntpServer1 = prefs.getString("ntp1", "time.nist.gov");
    ntp.tz = prefs.getString("tz", "GMT0");
    nickname = prefs.getString("name", "AirQ-AlwaysOn");
    ezdata2.devToken = prefs.getString("token", "");
    
    prefs.end();
}

bool DataBase::hasNVSSettings() {
    Preferences prefs;
    prefs.begin("airq_config", true);
    bool hasSettings = prefs.isKey("wifi_ssid") || prefs.isKey("scd40_temp") || prefs.isKey("cal_saved");
    Serial.printf("NVS Check - wifi_ssid: %s, scd40_temp: %s, has_settings: %s\n", 
                  prefs.isKey("wifi_ssid") ? "yes" : "no",
                  prefs.isKey("scd40_temp") ? "yes" : "no",
                  hasSettings ? "yes" : "no");
    prefs.end();
    return hasSettings;
}

void DataBase::clearNVS() {
    Preferences prefs;
    prefs.begin("airq_config", false);
    
    Serial.println("Clearing all NVS settings...");
    
    // Clear all stored keys
    prefs.clear();
    
    prefs.end();
    Serial.println("NVS settings cleared successfully");
}


DataBase db;
