#include "AppWeb.hpp"

#include <WebServer.h>
#include <cJSON.h>
#include <LittleFS.h>
#include <WString.h>
#include <esp_adc_cal.h>

#include <SensirionI2CScd4x.h>
#include <SensirionI2CSen5x.h>

#include "config.h"
#include "DataBase.hpp"
#include "Sensor.hpp"

WebServer server(80);
static TaskHandle_t webTaskHandler;
bool webServerState = false;

extern SensirionI2CScd4x scd4x;
extern SensirionI2CSen5x sen5x;
extern Sensor sensor;
extern DataBase db;

static void postWiFiConnect();
static void getWiFiStatus();
static void getWiFiList();
static void postEzDataConfig();
static void getStatus();
static void getInfo();
static void getConfig();
static void postConfig();
static void postAPControl();
static void postCo2Recalibrate();
static void webTask(void *);


void appWebServer(void) {
    if (webServerState == true) {
        return;
    }
    server.serveStatic("/", FILESYSTEM, "/www/index.html");
    // onServeStatic("/www");

    server.on("/api/v1/wifi_connect", HTTP_POST, postWiFiConnect);
    server.on("/api/v1/wifi_connect", HTTP_OPTIONS, []() {
        server.sendHeader("Access-Control-Allow-Origin", "*");
        server.sendHeader("Access-Control-Allow-Methods", "POST, GET, OPTIONS");
        server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
        server.send(200, "text/plain", "");
    });
    server.on("/api/v1/wifi_status", HTTP_GET, getWiFiStatus);
    server.on("/api/v1/wifi_list", HTTP_GET, getWiFiList);
    server.on("/api/v1/ezdata_config", HTTP_POST, postEzDataConfig);
    server.on("/api/v1/status", HTTP_GET, getStatus);
    server.on("/api/v1/info", HTTP_GET, getInfo);
    server.on("/api/v1/config", HTTP_GET, getConfig);
    server.on("/api/v1/config", HTTP_POST, postConfig);
    server.on("/api/v1/ap_control", HTTP_POST, postAPControl);
    server.on("/api/v1/co2_recalibrate", HTTP_POST, postCo2Recalibrate);
    server.on("/api/v1/co2_recalibrate", HTTP_OPTIONS, []() {
        server.sendHeader("Access-Control-Allow-Origin", "*");
        server.sendHeader("Access-Control-Allow-Methods", "POST, GET, OPTIONS");
        server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
        server.send(200, "text/plain", "");
    });
    // called when the url is not defined here
    server.onNotFound([]() {
        server.send(404, "text/plain", "FileNotFound");
    });

    server.begin();
    webServerState = true;
    log_i("HTTP server started");
    xTaskCreatePinnedToCore(webTask, "webTask", 8192, NULL, 5, &webTaskHandler, APP_CPU_NUM);
}


void appWebServerClose(void) {
    server.close();
    webServerState = false;
    vTaskDelete(webTaskHandler);
}



static void webTask(void *) {
    for (;;) {
        server.handleClient();
        delay(10);
    }
    vTaskDelete(NULL);
}


static void postWiFiConnect() {
    // Add CORS headers
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.sendHeader("Access-Control-Allow-Methods", "POST, GET, OPTIONS");
    server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
    
    cJSON *reqObject = NULL;
    cJSON *wifiObject = NULL;
    bool flag = false;

    String content = server.arg("plain");
    log_d("POST /api/v1/wifi_connect content: '%s'", content.c_str());
    reqObject = cJSON_Parse(content.c_str());
    if (reqObject == NULL) {
        log_w("JSON parse error");
        log_w("payload: '%s'", server.arg("plain").c_str());
        return;
    }

    wifiObject = cJSON_GetObjectItem(reqObject, "wifi");
    if (wifiObject) {
        cJSON *ssidObject = cJSON_GetObjectItem(wifiObject, "ssid");
        if (ssidObject != NULL) {
            db.wifi.ssid = ssidObject->valuestring;
            flag = true;
        }
        cJSON *pskObject = cJSON_GetObjectItem(wifiObject, "password");
        if (ssidObject != NULL) {
            db.wifi.password = pskObject->valuestring;
            flag = true;
        }
    }

    db.factoryState = false;
    db.saveToFile();
    db.saveToNVS();  // Also save user settings to NVS

    if (flag || WiFi.isConnected() != true) {
        WiFi.disconnect();
        delay(200);
        WiFi.begin(db.wifi.ssid.c_str(), db.wifi.password.c_str());
        log_i("WiFi connect ...");
        db.isConfigState = true;
    }

    server.send(200, "application/json", content);
    log_d("POST /api/v1/wifi_connect response: '%s'", content.c_str());
    return;
}


static void getWiFiStatus() {
    // Add CORS headers
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.sendHeader("Access-Control-Allow-Methods", "POST, GET, OPTIONS");
    server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
    
    cJSON *rspObject = NULL;
    char *str = NULL;

    rspObject = cJSON_CreateObject();
    if (rspObject == NULL) {
        return;
    }

    String mac = WiFi.macAddress();
    if (WiFi.status() == WL_CONNECTED) {
        cJSON_AddBoolToObject(rspObject, "status", true);
    } else {
        cJSON_AddBoolToObject(rspObject, "status", false);
    }
    cJSON_AddStringToObject(rspObject, "mac", mac.c_str());
    cJSON_AddStringToObject(rspObject, "ip", WiFi.localIP().toString().c_str());
    cJSON_AddBoolToObject(rspObject, "psk_status", db.pskStatus);

    str = cJSON_Print(rspObject);
    log_d("GET /api/v1/wifi_status response: '%s'", str);
    server.send(200, "application/json", str);

    free(str);
    cJSON_Delete(rspObject);
    return;
}


static void getWiFiList() {
    // Add CORS headers
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.sendHeader("Access-Control-Allow-Methods", "POST, GET, OPTIONS");
    server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
    
    cJSON *rspObject = NULL;
    cJSON *apListObject = NULL;
    int n = 0;
    char *str = NULL;

    rspObject = cJSON_CreateObject();
    if (rspObject == NULL) {
        return ;
    }
    apListObject = cJSON_CreateArray();
    if (apListObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(rspObject, "ap_list", apListObject);

    log_i("WiFi Scan start");
    n = WiFi.scanNetworks();
    for (int i = 0; i < n; ++i) {
        log_i("%s", WiFi.SSID(i).c_str());
        cJSON_AddItemToArray(apListObject, cJSON_CreateString(WiFi.SSID(i).c_str()));
    }
    log_i("WiFi Scan done");
    WiFi.scanDelete();
    str = cJSON_Print(rspObject);
    server.send(200, "application/json", str);
    log_d("GET /api/v1/wifi_list response: '%s'", str);
OUT:
    free(str);
    cJSON_Delete(rspObject);
    return ;
}


static void postEzDataConfig() {
    cJSON *reqObject = NULL;
    cJSON *ezdataObject = NULL;
    cJSON *rspObject = NULL;

    String content = server.arg("plain");
    log_d("POST /api/v1/ezdata_config content: '%s'", server.arg("plain").c_str());
    reqObject = cJSON_Parse(content.c_str());
    if (reqObject == NULL) {
        log_w("JSON parse error");
        log_w("payload: '%s'", server.arg("plain").c_str());
        return;
    }

    ezdataObject = cJSON_GetObjectItem(reqObject, "ezdata2");
    if (ezdataObject) {
        cJSON *tokenObject = cJSON_GetObjectItem(ezdataObject, "dev_token");
        db.ezdata2.devToken = tokenObject->valuestring;
        db.factoryState = false;
    }

    server.send(200, "application/json", server.arg("plain"));
    log_d("POST /api/v1/ezdata_config response: '%s'", server.arg("plain").c_str());

    db.saveToFile();
    db.saveToNVS();  // Also save user settings to NVS

    cJSON_Delete(reqObject);
    cJSON_Delete(rspObject);
    return;
}


static void postCo2Recalibrate() {
    // Add CORS headers
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.sendHeader("Access-Control-Allow-Methods", "POST, GET, OPTIONS");
    server.sendHeader("Access-Control-Allow-Headers", "Content-Type");

    cJSON *reqObject = NULL;
    cJSON *rspObject = NULL;
    char *str = NULL;
    uint16_t targetCo2 = SCD40_FRC_TARGET_DEFAULT;
    int16_t correction = 0;
    bool ok = false;

    String content = server.arg("plain");
    log_d("POST /api/v1/co2_recalibrate content: '%s'", content.c_str());

    if (content.length() > 0) {
        reqObject = cJSON_Parse(content.c_str());
        if (reqObject) {
            cJSON *targetObject = cJSON_GetObjectItem(reqObject, "target_co2");
            if (targetObject) {
                targetCo2 = (uint16_t)cJSON_GetNumberValue(targetObject);
            }
        }
    }

    ok = sensor.recalibrateCo2(targetCo2, correction);

    rspObject = cJSON_CreateObject();
    if (rspObject != NULL) {
        cJSON_AddBoolToObject(rspObject, "status", ok);
        cJSON_AddNumberToObject(rspObject, "target_co2", targetCo2);
        if (ok) {
            cJSON_AddNumberToObject(rspObject, "correction", correction);
        } else {
            cJSON_AddStringToObject(rspObject, "error",
                "the sensor has to measure the target concentration "
                "undisturbed for a few minutes before it can be recalibrated");
        }
        str = cJSON_Print(rspObject);
        // 409: the request is fine, the sensor is just not in a state to honour it
        server.send(ok ? 200 : 409, "application/json", str);
        log_d("POST /api/v1/co2_recalibrate response: '%s'", str);
    }

    free(str);
    cJSON_Delete(rspObject);
    cJSON_Delete(reqObject);
    return;
}


static void getStatus() {
    cJSON *rspObject = NULL;
    cJSON *sen55Object = NULL;
    cJSON *scd40Object = NULL;
    cJSON *batteryObject = NULL;
    char *str = NULL;

    // Declare SCD40 variables early to avoid goto issues
    uint16_t co2 = 0;
    float humidity = 0.0f;
    float temperature = 0.0f;
    bool scd40Valid = false;

    // Declare all variables before any goto statements
    float massConcentrationPm1p0;
    float massConcentrationPm2p5;
    float massConcentrationPm4p0;
    float massConcentrationPm10p0;
    float ambientHumidity;
    float ambientTemperature;
    float vocIndex;
    float noxIndex;
    bool sen55Valid = false;

    rspObject = cJSON_CreateObject();
    if (rspObject == NULL) {
        goto OUT1;
    }

    sen55Object = cJSON_CreateObject();
    if (sen55Object == NULL) {
        goto OUT;
    }

    // Use cached reading system for consistency - allows 10 second old readings
    sen55Valid = sensor.getSEN55CachedResult(massConcentrationPm1p0, massConcentrationPm2p5,
                                             massConcentrationPm4p0, massConcentrationPm10p0,
                                             ambientHumidity, ambientTemperature,
                                             vocIndex, noxIndex, 10000);

    cJSON_AddItemToObject(rspObject, "sen55", sen55Object);
    if (sen55Valid) {
        cJSON_AddNumberToObject(sen55Object, "pm1.0", massConcentrationPm1p0);
        cJSON_AddNumberToObject(sen55Object, "pm2.5", massConcentrationPm2p5);
        cJSON_AddNumberToObject(sen55Object, "pm4.0", massConcentrationPm4p0);
        cJSON_AddNumberToObject(sen55Object, "pm10.0", massConcentrationPm10p0);
        // The temperature correction lives in the sensor's offset register,
        // so ambientTemperature is already corrected; humidity gets the trim.
        float calibratedSen55Humidity = ambientHumidity + db.calibration.sen55HumidityOffset;
        cJSON_AddNumberToObject(sen55Object, "humidity", calibratedSen55Humidity);
        cJSON_AddNumberToObject(sen55Object, "temperature", ambientTemperature);
        cJSON_AddNumberToObject(sen55Object, "voc", vocIndex);
        cJSON_AddNumberToObject(sen55Object, "nox", noxIndex);
    } else {
        // No valid data available, return 0/NaN values
        cJSON_AddNumberToObject(sen55Object, "pm1.0", 0.0);
        cJSON_AddNumberToObject(sen55Object, "pm2.5", 0.0);
        cJSON_AddNumberToObject(sen55Object, "pm4.0", 0.0);
        cJSON_AddNumberToObject(sen55Object, "pm10.0", 0.0);
        cJSON_AddNumberToObject(sen55Object, "humidity", 0.0);
        cJSON_AddNumberToObject(sen55Object, "temperature", 0.0);
        cJSON_AddNumberToObject(sen55Object, "voc", 0.0);
        cJSON_AddNumberToObject(sen55Object, "nox", 0.0);
    }

    scd40Object = cJSON_CreateObject();
    if (scd40Object == NULL) {
        goto OUT;
    }
    // Use cached reading system for consistency - allows 10 second old readings
    scd40Valid = sensor.getSCD40CachedResult(co2, temperature, humidity, 10000);

    cJSON_AddItemToObject(rspObject, "scd40", scd40Object);
    if (scd40Valid) {
        // Temperature is corrected by the sensor itself; humidity gets the trim.
        float calibratedHumidity = humidity + db.calibration.scd40HumidityOffset;

        cJSON_AddNumberToObject(scd40Object, "co2", co2);
        cJSON_AddNumberToObject(scd40Object, "humidity", calibratedHumidity);
        cJSON_AddNumberToObject(scd40Object, "temperature", temperature);
    } else {
        // No valid data available, return 0
        cJSON_AddNumberToObject(scd40Object, "co2", 0);
        cJSON_AddNumberToObject(scd40Object, "humidity", 0.0);
        cJSON_AddNumberToObject(scd40Object, "temperature", 0.0);
    }

    // Add battery information
    batteryObject = cJSON_CreateObject();
    if (batteryObject != NULL) {
        // Get battery voltage using same method as display (calibrated ADC)
        esp_adc_cal_characteristics_t adc_chars;
        esp_adc_cal_characterize(
            ADC_UNIT_1,
            ADC_ATTEN_DB_11,
            ADC_WIDTH_BIT_12,
            1100,
            &adc_chars
        );
        uint32_t batteryRaw = analogRead(14); // Battery monitoring pin
        uint32_t batteryCalibrated = esp_adc_cal_raw_to_voltage(batteryRaw, &adc_chars);
        float batteryVoltage = (((float)batteryCalibrated / 1000) * 2); // Same calculation as display
        
        // Calculate battery percentage (assuming 3.0V - 4.2V range for Li-ion)
        float batteryPercent = 0.0f;
        if (batteryVoltage >= 4.2f) {
            batteryPercent = 100.0f;
        } else if (batteryVoltage <= 3.0f) {
            batteryPercent = 0.0f;
        } else {
            batteryPercent = ((batteryVoltage - 3.0f) / (4.2f - 3.0f)) * 100.0f;
        }
        
        cJSON_AddNumberToObject(batteryObject, "voltage", batteryVoltage);
        cJSON_AddNumberToObject(batteryObject, "percentage", batteryPercent);
        cJSON_AddNumberToObject(batteryObject, "raw", batteryRaw);
        cJSON_AddItemToObject(rspObject, "battery", batteryObject);
    }

    struct tm timeinfo;
    getLocalTime(&timeinfo, 1000);
    char timeStr[64];
    strftime(timeStr, sizeof(timeStr), "%a %b %d %H:%M:%S %Y", &timeinfo);
    cJSON_AddStringToObject(rspObject, "time", timeStr);
    cJSON_AddNumberToObject(rspObject, "interval", db.rtc.sleepInterval);

    str = cJSON_Print(rspObject);
    server.send(200, "application/json", str);
    log_d("GET /api/v1/status response: '%s'", str);
OUT:
    free(str);
    cJSON_Delete(rspObject);
OUT1:
    return;
}


static void getInfo() {
    cJSON *rspObject = NULL;
    cJSON *sysObject = NULL;
    cJSON *archObject = NULL;
    cJSON *memObject = NULL;
    cJSON *fsObject = NULL;
    cJSON *apObject = NULL;
    cJSON *staObject = NULL;
    char *str = NULL;

    rspObject = cJSON_CreateObject();
    if (rspObject == NULL) {
        goto OUT1;
    }

    sysObject = cJSON_CreateObject();
    if (sysObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(rspObject, "sys", sysObject);
    cJSON_AddStringToObject(sysObject, "model", "M5STACK AirQ");
    cJSON_AddStringToObject(sysObject, "fw", APP_VERSION);
    cJSON_AddStringToObject(sysObject, "sdk", ESP.getSdkVersion());
    archObject = cJSON_CreateObject();
    if (archObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(rspObject, "arch", archObject);
    cJSON_AddStringToObject(archObject, "mfr", "Espressif");
    cJSON_AddStringToObject(archObject, "model", ESP.getChipModel());
    cJSON_AddNumberToObject(archObject, "revision", ESP.getChipRevision());
    if (!strncmp(ESP.getChipModel(), "ESP32-S3", strlen("ESP32-S3"))) {
        cJSON_AddStringToObject(archObject, "cpu", "XTensa® dual-core LX7");
    } else if (!strncmp(ESP.getChipModel(), "ESP32-S2", strlen("ESP32-S2"))) {
        cJSON_AddStringToObject(archObject, "cpu", "XTensa® single-core LX7");
    } else if (!strncmp(ESP.getChipModel(), "ESP32-C3", strlen("ESP32-C3"))) {
        cJSON_AddStringToObject(archObject, "cpu", "RISC-V");
    } else if (!strncmp(ESP.getChipModel(), "ESP32", strlen("ESP32"))) {
        cJSON_AddStringToObject(archObject, "cpu", "XTensa® dual-core LX6");
    }
    cJSON_AddNumberToObject(archObject, "freq", ESP.getCpuFreqMHz());

    memObject = cJSON_CreateObject();
    if (memObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(rspObject, "mem", memObject);
    cJSON_AddNumberToObject(memObject, "total", ESP.getHeapSize());
    cJSON_AddNumberToObject(memObject, "free", ESP.getFreeHeap());

    fsObject = cJSON_CreateObject();
    if (fsObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(rspObject, "fs", fsObject);
    cJSON_AddNumberToObject(fsObject, "total", FILESYSTEM.totalBytes());
    cJSON_AddNumberToObject(fsObject, "used", FILESYSTEM.usedBytes());
    cJSON_AddNumberToObject(fsObject, "free", FILESYSTEM.totalBytes() - FILESYSTEM.usedBytes());

    apObject = cJSON_CreateObject();
    if (apObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(rspObject, "ap", apObject);
    cJSON_AddStringToObject(apObject, "ssid", WiFi.softAPSSID().c_str());
    cJSON_AddNumberToObject(apObject, "num", WiFi.softAPgetStationNum());

    staObject = cJSON_CreateObject();
    if (staObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(rspObject, "sta", staObject);
    cJSON_AddStringToObject(staObject, "ssid", db.wifi.ssid.c_str());
    cJSON_AddStringToObject(staObject, "status", WiFi.isConnected() ? "connected" : "disconnect");

    cJSON_AddBoolToObject(rspObject, "factory_state", db.factoryState);

    str = cJSON_Print(rspObject);
    server.send(200, "application/json", str);
    log_d("GET /api/v1/info response: '%s'", str);
OUT:
    free(str);
    cJSON_Delete(rspObject);
OUT1:
    return;
}


static void getConfig() {
    // Add CORS headers
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.sendHeader("Access-Control-Allow-Methods", "POST, GET, OPTIONS");
    server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
    
    File file = FILESYSTEM.open("/db.json", "r");
    server.streamFile(file, "application/json");
    log_d("GET /api/v1/config response: '/db.json'");
    file.close();
    return;
}


static void postConfig() {

    cJSON *reqObject = NULL;
    cJSON *configObject = NULL;
    cJSON *wifiObject = NULL;
    cJSON *rtcObject = NULL;
    cJSON *ntpObject = NULL;
    cJSON *ezdataObject = NULL;
    cJSON *buzzerObject = NULL;
    cJSON *unitsObject = NULL;
    cJSON *nicknameObject = NULL;
    bool flag = false;

    String content = server.arg("plain");
    log_d("POST /api/v1/config content: '%s'", content.c_str());
    reqObject = cJSON_Parse(content.c_str());
    if (reqObject == NULL) {
        log_w("JSON parse error");
        log_w("payload: '%s'", server.arg("plain").c_str());
        return;
    }

    configObject = cJSON_GetObjectItem(reqObject, "config");
    wifiObject = cJSON_GetObjectItem(configObject, "wifi");
    if (wifiObject) {
        cJSON *ssidObject = cJSON_GetObjectItem(wifiObject, "ssid");
        if (String(ssidObject->valuestring) != db.wifi.ssid && db.wifi.ssid.length() > 0) {
            db.wifi.ssid = ssidObject->valuestring;
            flag = true;
        }
        cJSON *pskObject = cJSON_GetObjectItem(wifiObject, "password");
        if (db.wifi.ssid.length() > 0 && String(pskObject->valuestring) != db.wifi.password) {
            db.wifi.password = pskObject->valuestring;
            flag = true;
        }
    }

    rtcObject = cJSON_GetObjectItem(configObject, "rtc");
    if (rtcObject) {
        cJSON * sleepIntervalObject = cJSON_GetObjectItem(rtcObject, "sleep_interval");
        db.rtc.sleepInterval = sleepIntervalObject->valueint;
    }

    ntpObject = cJSON_GetObjectItem(configObject, "ntp");
    if (ntpObject) {
        cJSON *ntpServer0Object = cJSON_GetObjectItem(ntpObject, "server_0");
        cJSON *ntpServer1Object = cJSON_GetObjectItem(ntpObject, "server_1");
        cJSON *tzObject = cJSON_GetObjectItem(ntpObject, "tz");
        if (String(ntpServer0Object->valuestring) != db.ntp.ntpServer0
            || String(ntpServer1Object->valuestring) != db.ntp.ntpServer1
            || String(tzObject->valuestring) != db.ntp.tz
        ) {
            db.ntp.ntpServer0 = String(ntpServer0Object->valuestring);
            db.ntp.ntpServer1 = String(ntpServer1Object->valuestring);
            db.ntp.tz = String(tzObject->valuestring);
            String tz;
            extern void TZConvert(const String &old, String &out);
            TZConvert(db.ntp.tz, tz);
            configTzTime(
                tz.c_str(),
                db.ntp.ntpServer0.c_str(),
                db.ntp.ntpServer1.c_str(),
                "pool.ntp.org"
            );
        }
    }

    ezdataObject = cJSON_GetObjectItem(configObject, "ezdata2");
    if (ezdataObject) {
        cJSON *tokenObject = cJSON_GetObjectItem(ezdataObject, "dev_token");
        db.ezdata2.devToken = tokenObject->valuestring;
        db.factoryState = false;
    }

    buzzerObject = cJSON_GetObjectItem(configObject, "buzzer");
    if (buzzerObject) {
        if (cJSON_IsTrue(cJSON_GetObjectItem(buzzerObject, "mute"))) {
            db.buzzer.onoff = true;
            ledcAttachPin(BUZZER_PIN, 0);
        } else {
            db.buzzer.onoff = false;
            ledcDetachPin(BUZZER_PIN);
        }
    }

    unitsObject = cJSON_GetObjectItem(configObject, "units");
    if (unitsObject) {
        cJSON *fahrenheitObject = cJSON_GetObjectItem(unitsObject, "use_fahrenheit");
        cJSON *feetObject = cJSON_GetObjectItem(unitsObject, "use_feet");
        cJSON *use24HourObject = cJSON_GetObjectItem(unitsObject, "use_24_hour");

        if (fahrenheitObject) db.units.useFahrenheit = cJSON_IsTrue(fahrenheitObject);
        if (feetObject) db.units.useFeet = cJSON_IsTrue(feetObject);
        if (use24HourObject) db.units.use24Hour = cJSON_IsTrue(use24HourObject);
    }

    cJSON *co2Object = cJSON_GetObjectItem(configObject, "co2");
    if (co2Object) {
        cJSON *ascObject = cJSON_GetObjectItem(co2Object, "auto_calibration");
        cJSON *altitudeObject = cJSON_GetObjectItem(co2Object, "altitude");

        if (ascObject) db.co2.autoCalibration = cJSON_IsTrue(ascObject);
        if (altitudeObject) db.co2.altitude = (uint16_t)cJSON_GetNumberValue(altitudeObject);
    }

    cJSON *calibrationObject = cJSON_GetObjectItem(configObject, "calibration");
    if (calibrationObject) {
        cJSON *scd40TempObj = cJSON_GetObjectItem(calibrationObject, "scd40_temp_offset");
        cJSON *sen55TempObj = cJSON_GetObjectItem(calibrationObject, "sen55_temp_offset");
        cJSON *scd40HumidityObj = cJSON_GetObjectItem(calibrationObject, "scd40_humidity_offset");
        cJSON *sen55HumidityObj = cJSON_GetObjectItem(calibrationObject, "sen55_humidity_offset");
        
        if (scd40TempObj) db.calibration.scd40TempOffset = (float)cJSON_GetNumberValue(scd40TempObj);
        if (sen55TempObj) db.calibration.sen55TempOffset = (float)cJSON_GetNumberValue(sen55TempObj);
        if (scd40HumidityObj) db.calibration.scd40HumidityOffset = (float)cJSON_GetNumberValue(scd40HumidityObj);
        if (sen55HumidityObj) db.calibration.sen55HumidityOffset = (float)cJSON_GetNumberValue(sen55HumidityObj);
    }

    nicknameObject = cJSON_GetObjectItem(configObject, "nickname");
    if (nicknameObject) {
        db.nickname = nicknameObject->valuestring;
    }

    cJSON_AddBoolToObject(reqObject, "factory_state", db.factoryState);

    db.saveToFile();
    db.saveToNVS();  // Also save user settings to NVS
    // Push the settings into the sensors now rather than at the next boot,
    // so the change shows up on the following reading.
    sensor.applySettings(
        db.calibration.scd40TempOffset,
        db.calibration.sen55TempOffset,
        db.co2.autoCalibration,
        db.co2.altitude
    );

    server.send(200, "application/json", server.arg("plain"));
    log_d("POST /api/v1/config response: '%s'", content.c_str());

    if (flag || WiFi.isConnected() != true) {
        WiFi.disconnect();
        delay(200);
        WiFi.begin(db.wifi.ssid.c_str(), db.wifi.password.c_str());
    }

    cJSON_Delete(reqObject);
    return;
}


static void postAPControl() {
    cJSON *rspObject = NULL;
    char *str = NULL;

    rspObject = cJSON_CreateObject();
    if (rspObject == NULL) {
        return;
    }

    bool status = WiFi.softAPdisconnect();

    cJSON_AddBoolToObject(rspObject, "status", status);

    str = cJSON_Print(rspObject);
    server.send(200, "application/json", str);

    log_d("POST /api/v1/ap_control response: '%s'", str);

    delay(1000);

    free(str);
    cJSON_Delete(rspObject);
    return;
}
