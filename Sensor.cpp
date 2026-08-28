#include "Sensor.hpp"

#include "config.h"
#include <esp_adc_cal.h>
#include <cmath>

bool Sensor::lockBus(uint32_t timeoutMs) {
    if (_busMutex == NULL) {
        return true;    // no mutex to take: nothing to serialise against
    }
    if (xSemaphoreTakeRecursive(_busMutex, pdMS_TO_TICKS(timeoutMs)) != pdTRUE) {
        log_w("I2C bus busy, gave up after %ums", timeoutMs);
        return false;
    }
    return true;
}

void Sensor::unlockBus() {
    if (_busMutex != NULL) {
        xSemaphoreGiveRecursive(_busMutex);
    }
}


void Sensor::applySettings(float scd40Offset, float sen55Offset,
                           bool co2AutoCalibration, uint16_t co2Altitude) {
    uint16_t error;

    BusLock lock(*this);
    if (!lock.held()) {
        log_w("Could not apply sensor settings: I2C bus busy");
        return;
    }

    /* SCD4x: the offset register is subtracted from the raw reading, and the
     * sensor compensates its humidity output with it too. Our config stores
     * a correction to add to the reading, so it goes in negated, relative to
     * the offset the sensor ships with. Only writable in idle mode. */
    float scd40Register = SCD40_FACTORY_TEMP_OFFSET - scd40Offset;
    error = _scd4x.stopPeriodicMeasurement();
    if (error) {
        errorToString(error, _errorMessage, 256);
        log_w("Error trying to execute stopPeriodicMeasurement(): %s", _errorMessage);
    }
    delay(500);
    error = _scd4x.setTemperatureOffset(scd40Register);
    if (error) {
        errorToString(error, _errorMessage, 256);
        log_w("Error trying to execute setTemperatureOffset(): %s", _errorMessage);
    } else {
        log_i("SCD40 offset register set to %.2f C (correction %.2f C)", scd40Register, scd40Offset);
    }
    /* Automatic self-calibration assumes the sensor sees fresh air - about
     * 400 ppm - regularly, and pulls its baseline towards that if it does
     * not. A sensor that lives indoors and never goes outside is exactly the
     * case where it drifts, hence the switch. Idle mode only. */
    error = _scd4x.setAutomaticSelfCalibration(co2AutoCalibration ? 1 : 0);
    if (error) {
        errorToString(error, _errorMessage, 256);
        log_w("Error trying to execute setAutomaticSelfCalibration(): %s", _errorMessage);
    } else {
        log_i("SCD40 automatic self-calibration %s", co2AutoCalibration ? "enabled" : "disabled");
    }

    /* CO2 readings are pressure dependent, and the sensor compensates from
     * the altitude it is told. Idle mode only. */
    error = _scd4x.setSensorAltitude(co2Altitude);
    if (error) {
        errorToString(error, _errorMessage, 256);
        log_w("Error trying to execute setSensorAltitude(): %s", _errorMessage);
    } else {
        log_i("SCD40 sensor altitude set to %um", co2Altitude);
    }

    error = _scd4x.startPeriodicMeasurement();
    if (error) {
        errorToString(error, _errorMessage, 256);
        log_w("Error trying to execute startPeriodicMeasurement(): %s", _errorMessage);
    }
    _periodicSince = millis();

    /* SEN5x adds its offset register to the raw reading instead of
     * subtracting it, so the stored correction goes in as-is. Writable while
     * the sensor is measuring. */
    error = _sen5x.setTemperatureOffsetSimple(sen55Offset);
    if (error) {
        errorToString(error, _errorMessage, 256);
        log_w("Error trying to execute setTemperatureOffsetSimple(): %s", _errorMessage);
    } else {
        log_i("SEN55 offset register set to %.2f C", sen55Offset);
    }

    /* Samples taken under the old offsets are not comparable with what the
     * sensors will report from here on. */
    scd40LastGood.hasValidData = false;
    sen55LastGood.hasValidData = false;
}


bool Sensor::recalibrateCo2(uint16_t targetCo2Ppm, int16_t &correction) {
    uint16_t error;
    uint16_t frcCorrection = 0xFFFF;

    BusLock lock(*this);
    if (!lock.held()) {
        log_w("Could not recalibrate CO2: I2C bus busy");
        return false;
    }

    /* The sensor works out its correction from what it has been measuring,
     * so recalibrating a sensor that has just been restarted - or that has
     * spent the warmup somewhere else - writes a baseline that is simply
     * wrong. Refuse rather than silently make the readings worse. */
    if (_periodicSince == 0 || (millis() - _periodicSince) < SCD40_FRC_WARMUP_TIME) {
        log_w("SCD40 forced recalibration needs %ums of undisturbed measurement first",
              SCD40_FRC_WARMUP_TIME);
        return false;
    }

    error = _scd4x.stopPeriodicMeasurement();
    if (error) {
        errorToString(error, _errorMessage, 256);
        log_w("Error trying to execute stopPeriodicMeasurement(): %s", _errorMessage);
    }
    delay(500);

    error = _scd4x.performForcedRecalibration(targetCo2Ppm, frcCorrection);
    if (error) {
        errorToString(error, _errorMessage, 256);
        log_w("Error trying to execute performForcedRecalibration(): %s", _errorMessage);
    }

    uint16_t startError = _scd4x.startPeriodicMeasurement();
    if (startError) {
        errorToString(startError, _errorMessage, 256);
        log_w("Error trying to execute startPeriodicMeasurement(): %s", _errorMessage);
    }
    _periodicSince = millis();

    /* Whatever the sensor reported before is on the old baseline. */
    scd40LastGood.hasValidData = false;

    if (error) {
        return false;
    }
    if (frcCorrection == 0xFFFF) {
        log_w("SCD40 rejected the forced recalibration");
        return false;
    }

    correction = (int16_t)(frcCorrection - 0x8000);
    log_i("SCD40 recalibrated to %uppm, baseline moved by %dppm", targetCo2Ppm, correction);
    return true;
}


bool Sensor::getSCD40MeasurementResult() {
    BusLock lock(*this);
    if (!lock.held()) {
        return false;
    }

    // Read Measurement  SCD40
    // uint16_t co2 = 0;
    // float temperature = 0.0f;
    // float humidity = 0.0f;
    bool isDataReady = false;
    uint16_t error = _scd4x.getDataReadyFlag(isDataReady);
    if (error) {
        errorToString(error, _errorMessage, 256);
        log_w("Error trying to execute getDataReadyFlag(): %s", _errorMessage);
        return false;
    }
    if (!isDataReady) {
        log_d("SCD40 data not ready, using last good reading if available");
        return false;
    }

    error = _scd4x.readMeasurement(scd40.co2, scd40.temperature, scd40.humidity);
    if (error) {
        errorToString(error, _errorMessage, 256);
        log_w("Error trying to execute readMeasurement(): %s", _errorMessage);
        return false;
    } else if (scd40.co2 == 0) {
        log_w("Invalid sample detected, skipping.");
        return false;
    } else {
        // Store raw reading with timestamp - calibration will be applied later
        scd40LastGood.co2 = scd40.co2;
        scd40LastGood.temperature = scd40.temperature;
        scd40LastGood.humidity = scd40.humidity;
        scd40LastGood.hasValidData = true;
        scd40LastGood.timestamp = millis();
        
        log_d("SCD40 Raw Measurement Result:");
        log_d("  Co2: %d ppm", scd40.co2);
        log_d("  Temperature: %f °C (raw)", scd40.temperature);
        log_d("  Humidity: %f %RH (raw)", scd40.humidity);
        return true;
    }
    return false;
}

bool Sensor::getSCD40CachedResult(uint16_t& co2, float& temperature, float& humidity, unsigned long maxAgeMs) {
    BusLock lock(*this);
    if (!lock.held()) {
        return false;
    }

    // Try to get fresh reading first
    if (getSCD40MeasurementResult()) {
        co2 = scd40.co2;
        temperature = scd40.temperature;
        humidity = scd40.humidity;
        log_d("SCD40: Using fresh reading");
        return true;
    }
    
    // If no fresh reading, use cached reading if it's recent enough
    if (scd40LastGood.hasValidData) {
        unsigned long age = millis() - scd40LastGood.timestamp;
        if (age <= maxAgeMs) {
            co2 = scd40LastGood.co2;
            temperature = scd40LastGood.temperature;
            humidity = scd40LastGood.humidity;
            log_d("SCD40: Using cached reading (age: %lu ms)", age);
            return true;
        } else {
            log_w("SCD40: Cached reading too old (%lu ms), max age %lu ms", age, maxAgeMs);
        }
    }
    
    log_w("SCD40: No valid reading available");
    return false;
}

bool Sensor::getSEN55MeasurementResult() {
    BusLock lock(*this);
    if (!lock.held()) {
        return false;
    }

    // Read Measurement SEN55
    uint16_t error = _sen5x.readMeasuredValues(
        sen55.massConcentrationPm1p0,
        sen55.massConcentrationPm2p5,
        sen55.massConcentrationPm4p0,
        sen55.massConcentrationPm10p0,
        sen55.ambientHumidity,
        sen55.ambientTemperature,
        sen55.vocIndex,
        sen55.noxIndex
    );

    if (error) {
        errorToString(error, _errorMessage, 256);
        log_w("Error trying to execute readMeasuredValues(): %s", _errorMessage);
        return false;
    } else {
        log_d("SEN55 Measurement Result:");
        log_d("  PM1.0: %f µg/m³", sen55.massConcentrationPm1p0);
        log_d("  PM2.5: %f µg/m³", sen55.massConcentrationPm2p5);
        log_d("  PM4.0: %f µg/m³", sen55.massConcentrationPm4p0);
        log_d("  PM10.0: %f µg/m³", sen55.massConcentrationPm10p0);
        if (isnan(sen55.ambientHumidity)) {
            log_d("  AmbientHumidity: n/a");
        } else {
            log_d("  AmbientHumidity: %f %RH",sen55.ambientHumidity);
        }
        if (isnan(sen55.ambientTemperature)) {
            log_d("  AmbientTemperature: n/a");
        } else {
            log_d("  AmbientTemperature: %f °C", sen55.ambientTemperature);
        }

        if (isnan(sen55.vocIndex)) {
            log_d("  VOC Index: n/a");
        } else {
            log_d("  VOC Index: %f", sen55.vocIndex);
        }

        if (isnan(sen55.noxIndex)) {
            log_d("  NOx Index: n/a");
        } else {
            log_d("  NOx Index: %f", sen55.noxIndex);
        }
        
        // Store last good reading with timestamp
        sen55LastGood.massConcentrationPm1p0 = sen55.massConcentrationPm1p0;
        sen55LastGood.massConcentrationPm2p5 = sen55.massConcentrationPm2p5;
        sen55LastGood.massConcentrationPm4p0 = sen55.massConcentrationPm4p0;
        sen55LastGood.massConcentrationPm10p0 = sen55.massConcentrationPm10p0;
        sen55LastGood.ambientHumidity = sen55.ambientHumidity;
        sen55LastGood.ambientTemperature = sen55.ambientTemperature;
        sen55LastGood.vocIndex = sen55.vocIndex;
        sen55LastGood.noxIndex = sen55.noxIndex;
        sen55LastGood.hasValidData = true;
        sen55LastGood.timestamp = millis();
        
        return true;
    }
    return false;
}

bool Sensor::getSEN55CachedResult(float& pm1p0, float& pm2p5, float& pm4p0, float& pm10p0, 
                                  float& humidity, float& temperature, float& voc, float& nox, 
                                  unsigned long maxAgeMs) {
    BusLock lock(*this);
    if (!lock.held()) {
        return false;
    }

    // Try to get fresh reading first
    if (getSEN55MeasurementResult()) {
        pm1p0 = sen55.massConcentrationPm1p0;
        pm2p5 = sen55.massConcentrationPm2p5;
        pm4p0 = sen55.massConcentrationPm4p0;
        pm10p0 = sen55.massConcentrationPm10p0;
        humidity = sen55.ambientHumidity;
        temperature = sen55.ambientTemperature;
        voc = sen55.vocIndex;
        nox = sen55.noxIndex;
        log_d("SEN55: Using fresh reading");
        return true;
    }
    
    // If no fresh reading, use cached reading if it's recent enough
    if (sen55LastGood.hasValidData) {
        unsigned long age = millis() - sen55LastGood.timestamp;
        if (age <= maxAgeMs) {
            pm1p0 = sen55LastGood.massConcentrationPm1p0;
            pm2p5 = sen55LastGood.massConcentrationPm2p5;
            pm4p0 = sen55LastGood.massConcentrationPm4p0;
            pm10p0 = sen55LastGood.massConcentrationPm10p0;
            humidity = sen55LastGood.ambientHumidity;
            temperature = sen55LastGood.ambientTemperature;
            voc = sen55LastGood.vocIndex;
            nox = sen55LastGood.noxIndex;
            log_d("SEN55: Using cached reading (age: %lu ms)", age);
            return true;
        } else {
            log_w("SEN55: Cached reading too old (%lu ms), max age %lu ms", age, maxAgeMs);
        }
    }
    
    log_w("SEN55: No valid reading available");
    return false;
}

void Sensor::getBatteryVoltageRaw() {
    esp_adc_cal_characteristics_t adc_chars;
    esp_adc_cal_characterize(
        ADC_UNIT_1,
        ADC_ATTEN_DB_11,
        ADC_WIDTH_BIT_12,
        1100,
        &adc_chars
    );
    battery.raw = esp_adc_cal_raw_to_voltage(analogRead(BAT_ADC_PIN), &adc_chars);
}


void Sensor::getTimeString() {
    BusLock lock(*this);
    if (!lock.held()) {
        return;
    }
    I2C_BM8563_TimeTypeDef time;
    _bm8563.getTime(&time);
    sprintf(this->time.time, "%02d:%02d", time.hours, time.minutes);
}


void Sensor::getDateString() {
    BusLock lock(*this);
    if (!lock.held()) {
        return;
    }
    I2C_BM8563_DateTypeDef date;
    _bm8563.getDate(&date);
    sprintf(this->time.date, "%04d-%02d-%02d", date.year, date.month, date.date);
}
