#pragma once

#include <stdint.h>
#include <cstring>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include "I2C_BM8563.h"
#include <SensirionI2CScd4x.h>
#include <SensirionI2CSen5x.h>


class Sensor
{
public:
    Sensor(SensirionI2CScd4x &scd4x, SensirionI2CSen5x &sen5x, I2C_BM8563 &bm8563):
        _scd4x(scd4x),
        _sen5x(sen5x),
        _bm8563(bm8563) {
        // Initialize sensor data to safe default values
        scd40.co2 = 0;
        scd40.temperature = 0.0f;
        scd40.humidity = 0.0f;
        
        // Initialize last good readings
        scd40LastGood.co2 = 0;
        scd40LastGood.temperature = 0.0f;
        scd40LastGood.humidity = 0.0f;
        scd40LastGood.hasValidData = false;
        scd40LastGood.timestamp = 0;
        
        // Initialize SEN55 last good readings
        sen55LastGood.massConcentrationPm1p0 = 0.0f;
        sen55LastGood.massConcentrationPm2p5 = 0.0f;
        sen55LastGood.massConcentrationPm4p0 = 0.0f;
        sen55LastGood.massConcentrationPm10p0 = 0.0f;
        sen55LastGood.ambientHumidity = 0.0f;
        sen55LastGood.ambientTemperature = 0.0f;
        sen55LastGood.vocIndex = 0.0f;
        sen55LastGood.noxIndex = 0.0f;
        sen55LastGood.hasValidData = false;
        sen55LastGood.timestamp = 0;
        
        sen55.massConcentrationPm1p0 = 0.0f;
        sen55.massConcentrationPm2p5 = 0.0f;
        sen55.massConcentrationPm4p0 = 0.0f;
        sen55.massConcentrationPm10p0 = 0.0f;
        sen55.ambientHumidity = 0.0f;
        sen55.ambientTemperature = 0.0f;
        sen55.vocIndex = 0.0f;
        sen55.noxIndex = 0.0f;
        
        battery.raw = 0;
        
        strcpy(time.time, "00:00:00");
        strcpy(time.date, "0000-00-00");

        // Recursive: the cached readers call the raw readers, and both lock.
        _busMutex = xSemaphoreCreateRecursiveMutex();
        _periodicSince = 0;
    }

    ~Sensor() {}

    /* All three chips share one I2C bus, and the web server task reaches
     * them at the same time as the display loop. Individual Wire
     * transactions are locked by the driver, but a sensor read is a command
     * write followed by a separate read, and interleaving those returns one
     * sensor's data in answer to the other's command. Anything touching the
     * bus takes this first. */
    bool lockBus(uint32_t timeoutMs = 1000);
    void unlockBus();

    /* RAII helper for lockBus()/unlockBus(). */
    class BusLock {
    public:
        explicit BusLock(Sensor &sensor) : _sensor(sensor), _held(sensor.lockBus()) {}
        ~BusLock() { if (_held) { _sensor.unlockBus(); } }
        bool held() const { return _held; }
    private:
        Sensor &_sensor;
        bool _held;
    };

    /* Program the user's corrections into the sensors themselves. Both
     * sensors derive their humidity output from their own temperature
     * reading, so a correction applied to the number afterwards cannot fix
     * RH - only the sensor's offset register can. The SCD40 settings all
     * need the sensor idle, so they are written in one go. */
    void applySettings(float scd40Offset, float sen55Offset,
                       bool co2AutoCalibration, uint16_t co2Altitude);

    /* Tell the SCD40 what the air around it actually is, so it can correct
     * its own baseline. Only meaningful once the sensor has been measuring
     * that air for SCD40_FRC_WARMUP_TIME - typically outdoors, against
     * SCD40_FRC_TARGET_DEFAULT - and refused before then. On success
     * correction is what the sensor moved its baseline by, in ppm. */
    bool recalibrateCo2(uint16_t targetCo2Ppm, int16_t &correction);

    bool getSCD40MeasurementResult();
    bool getSCD40CachedResult(uint16_t& co2, float& temperature, float& humidity, unsigned long maxAgeMs = 10000);
    bool getSEN55MeasurementResult();
    bool getSEN55CachedResult(float& pm1p0, float& pm2p5, float& pm4p0, float& pm10p0, 
                             float& humidity, float& temperature, float& voc, float& nox, 
                             unsigned long maxAgeMs = 10000);
    void getBatteryVoltageRaw();
    void getTimeString();
    void getDateString();

public:
   struct {
        float massConcentrationPm1p0;
        float massConcentrationPm2p5;
        float massConcentrationPm4p0;
        float massConcentrationPm10p0;
        float ambientHumidity;
        float ambientTemperature;
        float vocIndex;
        float noxIndex;
    } sen55;
    struct {
        uint16_t co2;
        float temperature;
        float humidity;
    } scd40;
    
    struct {
        uint16_t co2;
        float temperature;
        float humidity;
        bool hasValidData;
        unsigned long timestamp;  // When this reading was taken
    } scd40LastGood;
    
    struct {
        float massConcentrationPm1p0;
        float massConcentrationPm2p5;
        float massConcentrationPm4p0;
        float massConcentrationPm10p0;
        float ambientHumidity;
        float ambientTemperature;
        float vocIndex;
        float noxIndex;
        bool hasValidData;
        unsigned long timestamp;  // When this reading was taken
    } sen55LastGood;

    struct {
        uint32_t raw;
    } battery;

    struct {
        char time[10];
        char date[17];
    } time;

private:
    SensirionI2CScd4x &_scd4x;
    SensirionI2CSen5x &_sen5x;
    I2C_BM8563 &_bm8563;

    char _errorMessage[256];
    SemaphoreHandle_t _busMutex;
    uint32_t _periodicSince;    // millis() when periodic measurement last started
};

extern Sensor sensor;
