#pragma once

#include <WString.h>


class DataBase {
public:
    DataBase() {}
    ~DataBase() {}

    void saveToFile();
    void dump();
    void loadFromFile();
    
    // NVS (Non-Volatile Storage) methods - survive filesystem updates
    void saveToNVS();
    void loadFromNVS();
    bool hasNVSSettings();
    void clearNVS();  // Clear all NVS settings for factory reset

public:
    bool factoryState;
    struct {
        String ssid;
        String password;
    } wifi;
    struct {
        int sleepInterval;
    } rtc;
    struct {
        String ntpServer0;
        String ntpServer1;
        String tz;
    } ntp;
    struct {
        String devToken;
        String loginName;
        String password;
    } ezdata2;
    struct {
        bool onoff;
    } buzzer;
    struct {
        bool useFahrenheit; // true for °F, false for °C
        bool useFeet;       // true for ft, false for m (altitude entry)
        bool use24Hour;     // true for a 24-hour clock, false for 12-hour
    } units;
    struct {
        bool     autoCalibration;  // SCD40 automatic self-calibration (ASC)
        uint16_t altitude;         // Sensor altitude in metres above sea level
    } co2;
    struct {
        float scd40TempOffset;     // Temperature offset for SCD40 sensor (°C)
        float sen55TempOffset;     // Temperature offset for SEN55 sensor (°C)
        float scd40HumidityOffset; // Humidity offset for SCD40 sensor (%RH)
        float sen55HumidityOffset; // Humidity offset for SEN55 sensor (%RH)
    } calibration;

    String nickname;

    bool isFactoryTestMode = false;

    // 不需要保存到文件
    bool isConfigState;
    bool pskStatus = true;
};


extern DataBase db;
