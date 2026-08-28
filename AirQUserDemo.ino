#include <Arduino.h>

#include <Wire.h>
#include <LittleFS.h>
#include <M5Unified.h>
#include <lgfx/v1/panel/Panel_GDEW0154D67.hpp>
#include <WiFi.h>
#include <esp_sntp.h>
#include <freertos/queue.h>

#include "I2C_BM8563.h"
#include <SensirionI2CScd4x.h>
#include <SensirionI2CSen5x.h>
#include <OneButton.h>
#include <cJSON.h>
#include <Preferences.h>

#include "EzData.hpp"
#include "config.h"
#include "misc.h"
#include "DataBase.hpp"
#include "MainAppView.hpp"
#include "Sensor.hpp"
#include "AppWeb.hpp"


class AirQ_GFX : public lgfx::LGFX_Device {
    lgfx::Panel_GDEW0154D67 _panel_instance;
    lgfx::Bus_SPI           _spi_bus_instance;

   public:
    AirQ_GFX(void) {
        {
            auto cfg = _spi_bus_instance.config();

            cfg.pin_mosi   = EPD_MOSI;
            cfg.pin_miso   = EPD_MISO;
            cfg.pin_sclk   = EPD_SCLK;
            cfg.pin_dc     = EPD_DC;
            cfg.freq_write = EPD_FREQ;

            _spi_bus_instance.config(cfg);
            _panel_instance.setBus(&_spi_bus_instance);
        }
        {
            auto cfg = _panel_instance.config();

            cfg.invert       = false;
            cfg.pin_cs       = EPD_CS;
            cfg.pin_rst      = EPD_RST;
            cfg.pin_busy     = EPD_BUSY;
            cfg.panel_width  = 200;
            cfg.panel_height = 200;
            cfg.offset_x     = 0;
            cfg.offset_y     = 0;

            _panel_instance.config(cfg);
        }
        setPanel(&_panel_instance);
    }
    bool begin(void) { return init_impl(true , false); };
};


typedef enum WakeupType_t {
    E_WAKEUP_TYPE_UNKNOWN = 0,
    E_WAKEUP_TYPE_RTC,
    E_WAKEUP_TYPE_USER,
    E_WAKEUP_TYPE_USB,
} WakeupType_t;

typedef enum RunMode_t {
    E_RUN_MODE_FACTORY = 0,
    E_RUN_MODE_MAIN,
    E_RUN_MODE_SETTING,
    E_RUN_MODE_APSETTING,
    E_RUN_MODE_EZDATA,
} RunMode_t;


typedef enum FactoryState_t {
    E_FACTORY_STATE_INIT = 0,
    E_FACTORY_STATE_COUNTDOWN,
} FactoryState_t;


typedef enum SettingState_t {
    E_SETTING_STATE_INIT = 0,
    E_SETTING_STATE_AP,
    E_SETTING_STATE_WEB,
    E_SETTING_STATE_DONE,
} SettingState_t;


typedef enum APSettingState_t {
    E_AP_SETTING_STATE_INIT = 0,
    E_AP_SETTING_STATE_AP,
    E_AP_SETTING_STATE_WEB,
    E_AP_SETTING_STATE_WAIT,
    E_AP_SETTING_STATE_DONE,
} APSettingState_t;


typedef enum ButtonID_t {
    E_BUTTON_NONE,
    E_BUTTON_A,
    E_BUTTON_B,
    E_BUTTON_POWER,
} ButtonID_t;


typedef enum ButtonClickType_t {
    E_BUTTON_CLICK_TYPE_NONE,
    E_BUTTON_CLICK_TYPE_SINGLE,
    E_BUTTON_CLICK_TYPE_PRESS,
} ButtonClickType_t;


typedef struct ButtonEvent_t {
    ButtonID_t id;
    ButtonClickType_t type;
} ButtonEvent_t;

typedef struct NetworkStatusMsgEvent_t {
    char title[16];
    char content[16];
} NetworkStatusMsgEvent_t;

typedef struct WiFiStatusEvent_t {
    WiFiEvent_t event;
    WiFiEventInfo_t info;
} WiFiStatusEvent_t;

typedef enum EzDataState_t {
    E_EZDATA_STATE_INIT = 0,
    E_EZDATA_STATE_SUCCESS,
    E_EZDATA_STATE_FAILURE,
} EzDataState_t;


WakeupType_t wakeupType = E_WAKEUP_TYPE_UNKNOWN;

RunMode_t runMode = E_RUN_MODE_MAIN;

// Flag to track when initial display draw is complete
bool initialDrawComplete = false;

// Flag to trigger immediate IP display from main loop
bool shouldDisplayIPImmediate = false;
String pendingIPAddress = "";

// WiFi link supervision. The device no longer reboots every sleep interval,
// so nothing else gets the link back once it drops.
bool wifiLinkUp = false;
uint32_t wifiReconnectAttempts = 0;
int64_t wifiNextReconnectMs = 0;

AirQ_GFX lcd;
M5Canvas mainCanvas(&lcd);
StatusView statusView(&lcd, &mainCanvas);

SensirionI2CScd4x scd4x;
SensirionI2CSen5x sen5x;
I2C_BM8563 bm8563(I2C_BM8563_DEFAULT_ADDRESS, Wire);
Sensor sensor(scd4x, sen5x, bm8563);

EzData ezdataHanlder(db.ezdata2.devToken, "raw");
bool ezdataStatus = false;
EzDataState_t ezdataState = E_EZDATA_STATE_INIT;

String ezdataMonitorServer = "https://airq.m5stack.com";

Preferences preferences;
// Removed successCounter and failCounter - no longer needed for always-on local operation

OneButton btnA = OneButton(
    USER_BTN_A,  // Input pin for the button
    true,        // Button is active LOW
    true         // Enable internal pull-up resistor
);

OneButton btnB = OneButton(
    USER_BTN_B,  // Input pin for the button
    true,        // Button is active LOW
    true         // Enable internal pull-up resistor
);

OneButton btnPower = OneButton(
    USER_BUTTON_POWER,  // Input pin for the button
    true,        // Button is active LOW
    false         // Enable internal pull-up resistor
);

QueueHandle_t buttonEventQueue;
QueueHandle_t networkStatusMsgEventQueue;
QueueHandle_t wifiStatusEventQueue;

String mac;
String apSSID;

void listDirectory(fs::FS &fs, const char * dirname, uint8_t levels);
void splitLongString(String &text, int32_t maxWidth, const lgfx::IFont* font);

void setup() {
    Serial.begin(115200);

    log_i("Project name: AirQ demo");
    log_i("Build: %s %s", __DATE__, __TIME__);
    log_i("Version: %s", APP_VERSION);

    log_i("Turn on main power");
    pinMode(POWER_HOLD, OUTPUT);
    digitalWrite(POWER_HOLD, HIGH);

    esp_sleep_wakeup_cause_t wakeup_reason = esp_sleep_get_wakeup_cause();
    if (wakeup_reason == ESP_SLEEP_WAKEUP_TIMER) {
        // gpio_hold_dis((gpio_num_t)SEN55_POWER_EN);
        // gpio_deep_sleep_hold_dis();
    } else {
        log_i("Turn on SEN55 power");
        pinMode(SEN55_POWER_EN, OUTPUT);
        digitalWrite(SEN55_POWER_EN, LOW);
    }

    log_i("LittleFS init");
    if (FORMAT_FILESYSTEM) {
        FILESYSTEM.format();
    }
    FILESYSTEM.begin();
    listDirectory(FILESYSTEM, "/", 1);
    
    // Load defaults from file first
    db.loadFromFile();
    
    // If user has saved settings in NVS, override with those
    if (db.hasNVSSettings()) {
        Serial.println("Loading user settings from NVS...");
        db.loadFromNVS();
    } else {
        Serial.println("No user settings found, using defaults from file");
    }
    
    db.dump();

    if (db.isFactoryTestMode) {
        ezdataHanlder.setServer("192.168.20.236:8299");
        ezdataMonitorServer = "http://192.168.20.236:5173";
    }

    /** Start Beep */
    if (db.buzzer.onoff == true) {
        ledcAttachPin(BUZZER_PIN, 0);
    } else {
        ledcDetachPin(BUZZER_PIN);
    }
    BUTTON_TONE();

    log_i("NVS init");
    preferences.begin("airq", false);
    // Removed loading of upload counters - no longer used in always-on operation

    log_i("Screen init");
    lcd.begin();
    lcd.setEpdMode(epd_mode_t::epd_fastest);
    // lcd.sleep();

    statusView.begin();

    networkStatusMsgEventQueue = xQueueCreate(16, sizeof(NetworkStatusMsgEvent_t));
    wifiStatusEventQueue = xQueueCreate(8, sizeof(WiFiStatusEvent_t));
    wifiAPSTASetup();
    appWebServer();

    log_i("I2C init");
    pinMode(GROVE_SDA, OUTPUT);
    pinMode(GROVE_SCL, OUTPUT);
    Wire.begin(I2C1_SDA_PIN, I2C1_SCL_PIN);

    log_i("RTC(BM8563) init");
    bm8563.begin();
    bm8563.clearIRQ();

    wakeupType = getDeviceWakeupType();

    log_i("NTP init");
    esp_sntp_servermode_dhcp(1);
    String tz;
    TZConvert(db.ntp.tz, tz);
    configTzTime(
        tz.c_str(),
        db.ntp.ntpServer0.c_str(),
        db.ntp.ntpServer1.c_str(),
        "pool.ntp.org"
    );
    sntp_set_time_sync_notification_cb(timeavailable);

    log_i("SCD40 sensor init");
    char errorMessage[256];
    scd4x.begin(Wire);
    
    /** stop potentially previously started measurement */
    uint16_t error = scd4x.stopPeriodicMeasurement();
    if (error) {
        errorToString(error, errorMessage, 256);
        log_w("Error trying to execute stopPeriodicMeasurement(): %s", errorMessage);
    }
    
    // Wait a bit for sensor to settle
    delay(1000);
    
    /** Start Measurement */
    error = scd4x.startPeriodicMeasurement();
    if (error) {
        errorToString(error, errorMessage, 256);
        log_w("Error trying to execute startPeriodicMeasurement(): %s", errorMessage);
    }
    log_i("SCD40 measurement started, first reading will be available in ~5 seconds");

    /** Init SEN55 */
    log_i("SEN55 sensor init");
    sen5x.begin(Wire);
    if (wakeup_reason != ESP_SLEEP_WAKEUP_TIMER) {
        error = sen5x.deviceReset();
        if (error) {
            errorToString(error, errorMessage, 256);
            log_w("Error trying to execute deviceReset(): %s", errorMessage);
        }
        float tempOffset = db.calibration.sen55TempOffset;  // Use calibrated offset from database
        error = sen5x.setTemperatureOffsetSimple(tempOffset);
        if (error) {
            errorToString(error, errorMessage, 256);
            log_w("Error trying to execute setTemperatureOffsetSimple(): %s", errorMessage);
        } else {
            log_i("Temperature Offset set to %f deg. Celsius (SEN54/SEN55 only)", tempOffset);
        }
        /** Start Measurement */
        error = sen5x.startMeasurement();
        if (error) {
            errorToString(error, errorMessage, 256);
            log_w("Error trying to execute startMeasurement(): %s", errorMessage);
        }
    }

    /** fixme: 超时处理 */
    bool isDataReady = false;
    do {
        error = scd4x.getDataReadyFlag(isDataReady);
        if (error) {
            errorToString(error, errorMessage, 256);
            log_w("Error trying to execute getDataReadyFlag(): %s", errorMessage);
            return ;
        }
    } while (!isDataReady);

    if (db.factoryState || wakeupType == E_WAKEUP_TYPE_USER) {
        FAIL_TONE();
        runMode = E_RUN_MODE_FACTORY;
    }

    btnA.attachClick(btnAClickEvent);
    btnA.attachLongPressStart(btnALongPressStartEvent);
    btnA.setPressMs(5000);
    btnB.attachClick(btnBClickEvent);
    btnB.attachLongPressStart(btnBLongPressStartEvent);
    btnB.setPressMs(5000);
    // btnPower.attachClick(btnPowerClickEvent);
    buttonEventQueue = xQueueCreate(16, sizeof(ButtonEvent_t));

    xTaskCreatePinnedToCore(buttonTask, "Button Task", 4096, NULL, 5, NULL, APP_CPU_NUM);
}


void loop() {

    ButtonEvent_t buttonEvent = {
        .id = E_BUTTON_NONE,
        .type = E_BUTTON_CLICK_TYPE_NONE
    };
    xQueueReceive(buttonEventQueue, &buttonEvent, (TickType_t)10);

    switch (runMode) {
        case E_RUN_MODE_FACTORY: {
            factoryApp(&buttonEvent);
        }
        break;

        case E_RUN_MODE_MAIN: {
            mainApp(&buttonEvent);
        }
        break;

        case E_RUN_MODE_SETTING: {
            settingApp(&buttonEvent);
        }
        break;

        case E_RUN_MODE_APSETTING: {
            apSettingApp(&buttonEvent);
        }
        break;

        // case E_RUN_MODE_EZDATA: {
        //     ezdataApp(&buttonEvent);
        // }
        // break;

        default: break;
    }
    networkStatusUpdateServiceTask();
    wifiReconnectServiceTask();
    // ezdataServiceTask(); // Disabled for local-only operation
    countdownServiceTask();
    // shutdownServiceTask(&buttonEvent); // Disabled for always-on operation
    buttonEvent.id = E_BUTTON_NONE;
    buttonEvent.type = E_BUTTON_CLICK_TYPE_NONE;
    delay(10);
}


void factoryApp(ButtonEvent_t *buttonEvent) {
    static bool refresh = true;
    static FactoryState_t factoryState = E_FACTORY_STATE_INIT;
    static int64_t lastCountDownUpdate = esp_timer_get_time() / 1000;
    static int64_t lastCountDown = 5;

    int64_t currentMillisecond = esp_timer_get_time() / 1000;

    if (refresh) {
        switch (factoryState) {
            case E_FACTORY_STATE_INIT:
                refresh = false;
                lcd.clear(TFT_BLACK);
                lcd.waitDisplay();
                lcd.clear(TFT_WHITE);
                lcd.waitDisplay();
                lcd.drawJpgFile(FILESYSTEM, "/init.jpg", 0, 0);
                lcd.drawString(String(lastCountDown), 86, 173, &fonts::FreeSansBold12pt7b);
                lcd.waitDisplay();

                factoryState = E_FACTORY_STATE_COUNTDOWN;
                refresh = true;
                break;

            case E_FACTORY_STATE_COUNTDOWN:
                if (currentMillisecond - lastCountDownUpdate > 1000) {
                    lastCountDown--;
                    lcd.drawString(String(lastCountDown), 86, 173, &fonts::FreeSansBold12pt7b);
                    lcd.waitDisplay();
                    if (lastCountDown == 0) {
                        lastCountDown = 5;
                        // The countdown is over, enter the main application
                        runMode = E_RUN_MODE_MAIN;
                    }
                    lastCountDownUpdate = currentMillisecond;
                }
                if (
                    buttonEvent->id == E_BUTTON_B
                    && buttonEvent->type == E_BUTTON_CLICK_TYPE_SINGLE
                ) {
                    runMode = E_RUN_MODE_APSETTING;
                    factoryState = E_FACTORY_STATE_INIT;
                    refresh = true;
                }
            break;

            default:
                break;
        }
    }

}


void mainApp(ButtonEvent_t *buttonEvent) {
    static bool refresh = true;
    static int64_t lastMillisecond = esp_timer_get_time() / 1000;
    static int64_t lastCountDownUpdate = lastMillisecond;
    static int64_t lastCountDown = db.rtc.sleepInterval; // Use configurable refresh interval

    int64_t currentMillisecond = esp_timer_get_time() / 1000;

    if (
        buttonEvent->id == E_BUTTON_B
        && buttonEvent->type == E_BUTTON_CLICK_TYPE_SINGLE
    ) {
        // Only Button B goes to settings, Button A disabled for always-on operation
        runMode = E_RUN_MODE_SETTING;
        refresh = true;
        return ;
    }

    if (refresh) {
        refresh = false;
        log_d("refresh");

        // Use cached reading system for consistency with web API
        uint16_t displayCo2;
        float displayTemp, displayHumidity;
        bool scd40Valid = sensor.getSCD40CachedResult(displayCo2, displayTemp, displayHumidity, 10000);

        // Use cached SEN55 readings for consistency
        float displayPm1p0, displayPm2p5, displayPm4p0, displayPm10p0;
        float displaySen55Humidity, displaySen55Temp, displayVoc, displayNox;
        bool sen55Valid = sensor.getSEN55CachedResult(displayPm1p0, displayPm2p5, displayPm4p0, displayPm10p0,
                                                       displaySen55Humidity, displaySen55Temp, displayVoc, displayNox, 10000);

        sensor.getBatteryVoltageRaw();
        sensor.getTimeString();
        sensor.getDateString();

        if (!scd40Valid) {
            // No valid data available - use zeros
            displayCo2 = 0;
            displayTemp = 0.0f;
            displayHumidity = 0.0f;
        }

        if (!sen55Valid) {
            // No valid SEN55 data available - use zeros
            displayPm1p0 = displayPm2p5 = displayPm4p0 = displayPm10p0 = 0.0f;
            displaySen55Humidity = displaySen55Temp = displayVoc = displayNox = 0.0f;
        }

        // Apply calibration offsets for display (same as web API)
        float calibratedScd40Temp = displayTemp + db.calibration.scd40TempOffset;
        float calibratedScd40Humidity = displayHumidity + db.calibration.scd40HumidityOffset;
        float calibratedSen55Temp = displaySen55Temp + db.calibration.sen55TempOffset;
        float calibratedSen55Humidity = displaySen55Humidity + db.calibration.sen55HumidityOffset;

        // Debug logging for calibration
        log_i("SCD40 raw: %.2f°C, offset: %.2f, calibrated: %.2f°C",
              displayTemp, db.calibration.scd40TempOffset, calibratedScd40Temp);
        log_i("SEN55 raw: %.2f°C, offset: %.2f, calibrated: %.2f°C",
              displaySen55Temp, db.calibration.sen55TempOffset, calibratedSen55Temp);

        statusView.updateSCD40(
            displayCo2,
            calibratedScd40Temp,
            calibratedScd40Humidity
        );
        statusView.updatePower(sensor.battery.raw);
        statusView.updateCountdown(db.rtc.sleepInterval);
        statusView.updateSEN55(
            displayPm1p0,
            displayPm2p5,
            displayPm4p0,
            displayPm10p0,
            calibratedSen55Humidity,
            calibratedSen55Temp,
            displayVoc,
            displayNox
        );
        statusView.updateTime(sensor.time.time, sensor.time.date);

        // Partial updates are cheap but leave residue behind, so every
        // AIRQ_EPD_FULL_REFRESH_CYCLES frames the panel gets a proper full
        // refresh - the flashing kind, in epd_quality, which is what
        // actually clears ghosting.
        static uint32_t framesSinceFullRefresh = AIRQ_EPD_FULL_REFRESH_CYCLES;
        if (framesSinceFullRefresh >= AIRQ_EPD_FULL_REFRESH_CYCLES) {
            framesSinceFullRefresh = 0;
            lcd.setEpdMode(epd_mode_t::epd_quality);
            statusView.load();
            lcd.setEpdMode(epd_mode_t::epd_fastest);
        } else {
            framesSinceFullRefresh++;
            statusView.update();
        }

        // Mark initial draw as complete after first display update
        if (!initialDrawComplete) {
            initialDrawComplete = true;
            log_i("Initial draw completed");
        }

        lastMillisecond = currentMillisecond;
    }

    // Continuous refresh cycle for always-on operation
    if (currentMillisecond - lastCountDownUpdate > 1000) {
        lastCountDown--;
        // The countdown used to drive the panel once a second, which on its
        // own is ~86k partial updates a day. Keep the value current in the
        // frame and only touch the panel at the configured granularity.
        uint32_t countdownStep = AIRQ_COUNTDOWN_DISPLAY_STEP;
        if (countdownStep > 0 && lastCountDown > 0 && (lastCountDown % countdownStep) == 0) {
            statusView.displayCountdown(lastCountDown);
        } else {
            statusView.updateCountdown(lastCountDown);
        }
        if (lastCountDown == 0) {
            lastCountDown = db.rtc.sleepInterval; // Use configurable refresh interval
            refresh = true;
        }
        lastCountDownUpdate = currentMillisecond;
    }

    // Handle immediate IP display (like countdown timer)
    if (shouldDisplayIPImmediate) {
        log_i("Processing immediate IP display: %s", pendingIPAddress.c_str());
        statusView.displayNetworkStatus("IP", pendingIPAddress.c_str());
        shouldDisplayIPImmediate = false;
        pendingIPAddress = "";
    }

}


void ezdataApp(ButtonEvent_t *buttonEvent) {
    static bool refresh = true;
    static String devToken = db.ezdata2.devToken;

    String url = ezdataMonitorServer + String("/") + mac;

    if (buttonEvent->id == E_BUTTON_A) {
        runMode = E_RUN_MODE_MAIN;
        refresh = true;
        return ;
    }

    if (refresh || devToken != db.ezdata2.devToken) {
        lcd.clear(TFT_BLACK);
        lcd.waitDisplay();
        lcd.clear(TFT_WHITE);
        lcd.waitDisplay();
        lcd.drawJpgFile(FILESYSTEM, "/ezdata.jpg", 0, 0);
        lcd.waitDisplay();
        lcd.qrcode(url, 35, 35, 130);
        lcd.waitDisplay();
        refresh = false;
    }
}


void settingApp(ButtonEvent_t *buttonEvent) {
    static bool refresh = true;

    if (
        buttonEvent->id == E_BUTTON_A
        && buttonEvent->type == E_BUTTON_CLICK_TYPE_SINGLE
    ) {
        runMode = E_RUN_MODE_MAIN;
        refresh = true;
        return;
    }

    if (
        buttonEvent->id == E_BUTTON_A
        && buttonEvent->type == E_BUTTON_CLICK_TYPE_PRESS
    ) {
        if (db.buzzer.onoff == true) {
            db.buzzer.onoff = false;
            ledcDetachPin(BUZZER_PIN);
        } else {
            db.buzzer.onoff = true;
            ledcAttachPin(BUZZER_PIN, 0);
            BUTTON_TONE();
        }
        refresh = true;
    }

    if (
        buttonEvent->id == E_BUTTON_B
        && buttonEvent->type == E_BUTTON_CLICK_TYPE_SINGLE
    ) {
        runMode = E_RUN_MODE_APSETTING;
        refresh = true;
        return;
    }

    if (
        buttonEvent->id == E_BUTTON_B
        && buttonEvent->type == E_BUTTON_CLICK_TYPE_PRESS
    ) {
        factoryReset();
    }

    if (refresh) {
        if (db.buzzer.onoff == true) {
            lcd.clear(TFT_BLACK);
            lcd.waitDisplay();
            lcd.clear(TFT_WHITE);
            lcd.waitDisplay();
            lcd.drawJpgFile(FILESYSTEM, "/settings1.jpg", 0, 0);
            lcd.waitDisplay();
        } else {
            lcd.clear(TFT_BLACK);
            lcd.waitDisplay();
            lcd.clear(TFT_WHITE);
            lcd.waitDisplay();
            lcd.drawJpgFile(FILESYSTEM, "/settings.jpg", 0, 0);
            lcd.waitDisplay();
        }

        lcd.drawString(mac, 34, 144, &fonts::efontCN_14);
        lcd.waitDisplay();
        showWiFiSSID();
        String intervalString;
        _ctime(db.rtc.sleepInterval, intervalString);
        lcd.drawString(intervalString, 72, 180, &fonts::efontCN_14);
        lcd.waitDisplay();

        refresh = false;
    }
}


void apSettingApp(ButtonEvent_t *buttonEvent) {
    static bool refresh = true;
    static APSettingState_t settingState = E_AP_SETTING_STATE_INIT;
    static int64_t lastMillisecond = esp_timer_get_time() / 1000;
    WiFiStatusEvent_t wifiStatusEvent;
    memset(&wifiStatusEvent, 0, sizeof(WiFiStatusEvent_t));

    String apQrcode = "WIFI:T:nopass;S:" + apSSID + ";P:;H:false;;";

    if (
        buttonEvent->id == E_BUTTON_A
        && buttonEvent->type == E_BUTTON_CLICK_TYPE_SINGLE
    ) {
        if (
            settingState == E_AP_SETTING_STATE_AP
            || settingState == E_AP_SETTING_STATE_WEB
        ) {
            WiFi.softAPdisconnect();
            // appWebServerClose();
            if (WiFi.isConnected() != true) {
                WiFi.disconnect();
                delay(200);
                WiFi.begin(db.wifi.ssid.c_str(), db.wifi.password.c_str());
            }
        }
        runMode = E_RUN_MODE_MAIN;
        settingState = E_AP_SETTING_STATE_INIT;
        refresh = true;
        return;
    }

    switch (settingState) {
        case E_AP_SETTING_STATE_INIT:
                wifiStartAP();
                // appWebServer();
                settingState = E_AP_SETTING_STATE_AP;
                db.isConfigState = false;
                refresh = true;
        break;

        case E_AP_SETTING_STATE_AP: {
            if (WiFi.softAPgetStationNum() > 0) {
                settingState = E_AP_SETTING_STATE_WEB;
                refresh = true;
            }
        }
        break;

        case E_AP_SETTING_STATE_WEB: {
            if (db.isConfigState == false && WiFi.softAPgetStationNum() == 0) {
                settingState = E_AP_SETTING_STATE_AP;
                refresh = true;
            }
            if (WiFi.isConnected() == true) {
                settingState = E_AP_SETTING_STATE_DONE;
                lastMillisecond = esp_timer_get_time() / 1000;
                refresh = true;
            } else if (WiFi.isConnected() == false && db.isConfigState == true) {
                settingState = E_AP_SETTING_STATE_WAIT;
                lastMillisecond = esp_timer_get_time() / 1000;
            }
        }
        break;

        case E_AP_SETTING_STATE_WAIT: {
            if (xQueueReceive(wifiStatusEventQueue, &wifiStatusEvent, (TickType_t)10) == pdTRUE) {
                if (
                    wifiStatusEvent.info.wifi_sta_disconnected.reason == 201
                    || wifiStatusEvent.info.wifi_sta_disconnected.reason == 15
                ) {
                    settingState = E_AP_SETTING_STATE_DONE;
                    lastMillisecond = esp_timer_get_time() / 1000;
                    refresh = true;
                    log_d("wifiStatusEventQueue receive success");
                    log_d("settingState set to E_AP_SETTING_STATE_DONE");
                }
            } else if (WiFi.isConnected() == true) {
                settingState = E_AP_SETTING_STATE_DONE;
                lastMillisecond = esp_timer_get_time() / 1000;
                refresh = true;
            } else if ((esp_timer_get_time() / 1000 - lastMillisecond) > WIFI_CONNECT_TIMEOUT * 1000) {
                settingState = E_AP_SETTING_STATE_DONE;
                lastMillisecond = esp_timer_get_time() / 1000;
                refresh = true;
                log_d("wifiStatusEventQueue receive timeout");
                log_d("settingState set to E_AP_SETTING_STATE_DONE");
            }
        }
        break;

        case E_AP_SETTING_STATE_DONE: {
            if (esp_timer_get_time() / 1000 - lastMillisecond > 1000) {
                runMode = E_RUN_MODE_MAIN;
                settingState = E_AP_SETTING_STATE_INIT;
                refresh = true;
                WiFi.softAPdisconnect();
                WiFi.begin(db.wifi.ssid.c_str(), db.wifi.password.c_str());
                // appWebServerClose();
                db.isConfigState = false;
                return ;
            }
        }
        break;

        default:
            break;
    }

    if (refresh) {
        switch (settingState)
        {
            case E_AP_SETTING_STATE_INIT:
            break;

            case E_AP_SETTING_STATE_AP:
                apQrcode = "WIFI:T:nopass;S:" + apSSID + ";P:;H:false;;";
                SUCCESS_TONE();
                lcd.clear(TFT_BLACK);
                lcd.waitDisplay();
                lcd.clear(TFT_WHITE);
                lcd.waitDisplay();
                lcd.drawJpgFile(FILESYSTEM, "/ap.jpg", 0, 0);
                lcd.qrcode(apQrcode, 35, 35, 130);
                lcd.drawString(apSSID, 66, 175, &fonts::FreeSansBold9pt7b);
                lcd.waitDisplay();
            break;

            case E_AP_SETTING_STATE_WEB:
                SUCCESS_TONE();
                lcd.clear(TFT_BLACK);
                lcd.waitDisplay();
                lcd.clear(TFT_WHITE);
                lcd.waitDisplay();
                lcd.drawJpgFile(FILESYSTEM, "/web.jpg", 0, 0);
                lcd.qrcode("http://192.168.4.1", 35, 35, 130);
                lcd.waitDisplay();
            break;

            case E_AP_SETTING_STATE_DONE:
                SUCCESS_TONE();
                lcd.clear(TFT_BLACK);
                lcd.waitDisplay();
                lcd.clear(TFT_WHITE);
                lcd.waitDisplay();
                lcd.drawJpgFile(FILESYSTEM, "/done.jpg", 0, 0);
                lcd.waitDisplay();

                lastMillisecond = esp_timer_get_time() / 1000;
            break;

            default:
            break;
        }
        refresh = false;
    }
}

void ezdataServiceTask() {
    static int64_t lastMillisecond = esp_timer_get_time() / 1000;

    if (
        WiFi.isConnected() == false
        || ezdataStatus == true
        || (esp_timer_get_time() / 1000) - lastMillisecond < 1000
    ) {
        return ;
    }

    if (registeredDevice(mac, db.ezdata2.loginName, db.ezdata2.password, db.ezdata2.devToken)) {
        log_w("registeredDevice success");
    } else {
        log_w("registeredDevice error");
        log_i("Login ...");
        db.ezdata2.loginName = "USER_" + mac;
        db.ezdata2.password = "12345678";
        if (login(db.ezdata2.loginName, db.ezdata2.password, db.ezdata2.devToken)) {
            log_w("login success");
        } else {
            log_w("login error");
        }
    }

    ezdataStatus = true;
    lastMillisecond = esp_timer_get_time() / 1000;
    db.saveToFile();

}


void networkStatusUpdateServiceTask() {

    NetworkStatusMsgEvent_t networkStatusMsgEvent;
    memset(&networkStatusMsgEvent, 0, sizeof(NetworkStatusMsgEvent_t));
    static String nickname = "";

    if (xQueueReceive(networkStatusMsgEventQueue, &networkStatusMsgEvent, (TickType_t)10) == pdTRUE) {
        // Use displayNetworkStatus for immediate screen refresh if initial draw is complete
        if (initialDrawComplete) {
            statusView.displayNetworkStatus(
                networkStatusMsgEvent.title,
                networkStatusMsgEvent.content
            );
        } else {
            statusView.updateNetworkStatus(
                networkStatusMsgEvent.title,
                networkStatusMsgEvent.content
            );
        }
    }
    if (runMode == E_RUN_MODE_MAIN && nickname != db.nickname) {
        nickname = db.nickname;
        if (nickname.length() == 0) {
            nickname = "AirQ";
        }
        log_d("%s", db.nickname.c_str());
        statusView.displayNickname(nickname);
        nickname = db.nickname;
    }

}


void shutdownServiceTask(ButtonEvent_t *buttonEvent) {

    if (buttonEvent->id == E_BUTTON_POWER) {
        shutdown();
    }

}


void buttonTask(void *) {

    for (;;) {
        btnA.tick();
        btnB.tick();
        btnPower.tick();
        delay(10);
    }

    vTaskDelete(NULL);
}


void btnAClickEvent() {
    log_d("btnAClickEvent");

    BUTTON_TONE();

    ButtonEvent_t buttonEvent = { .id = E_BUTTON_A, .type = E_BUTTON_CLICK_TYPE_SINGLE };
    if (xQueueSendToBack(buttonEventQueue, &buttonEvent, ( TickType_t ) 10 ) != pdPASS) {
        log_w("buttonEventQueue send Failed");
    }
}


void btnALongPressStartEvent() {
    log_d("btnALongPressStartEvent");

    BUTTON_TONE();

    ButtonEvent_t buttonEvent = { .id = E_BUTTON_A, .type = E_BUTTON_CLICK_TYPE_PRESS };
    if (xQueueSendToBack(buttonEventQueue, &buttonEvent, ( TickType_t ) 10 ) != pdPASS) {
        log_w("buttonEventQueue send Failed");
    }
}


void btnBClickEvent() {
    log_d("btnBClickEvent");

    BUTTON_TONE();

    ButtonEvent_t buttonEvent = { .id = E_BUTTON_B, .type = E_BUTTON_CLICK_TYPE_SINGLE };
    if (xQueueSendToBack(buttonEventQueue, &buttonEvent, ( TickType_t ) 10 ) != pdPASS) {
        log_w("buttonEventQueue send Failed");
    }
}


void btnBLongPressStartEvent() {
    log_d("btnBLongPressStartEvent");

    BUTTON_TONE();

    ButtonEvent_t buttonEvent = { .id = E_BUTTON_B, .type = E_BUTTON_CLICK_TYPE_PRESS };
    if (xQueueSendToBack(buttonEventQueue, &buttonEvent, ( TickType_t ) 10 ) != pdPASS) {
        log_w("buttonEventQueue send Failed");
    }
}


void btnPowerClickEvent() {
    log_d("btnPowerClickEvent");

    BUTTON_TONE();

    ButtonEvent_t buttonEvent = { .id = E_BUTTON_POWER, .type = E_BUTTON_CLICK_TYPE_SINGLE };
    if (xQueueSendToBack(buttonEventQueue, &buttonEvent, ( TickType_t ) 10 ) != pdPASS) {
        log_w("buttonEventQueue send Failed");
    }
}


void listDirectory(fs::FS &fs, const char * dirname, uint8_t levels) {
    log_i("Listing directory: %s", dirname);

    File root = fs.open(dirname);
    if(!root) {
        log_w("- failed to open directory");
        return;
    }
    if (!root.isDirectory()) {
        log_w(" - not a directory");
        return;
    }

    File file = root.openNextFile();
    while (file) {
        if (file.isDirectory()) {
            log_i("  DIR : %s", file.name());
            if(levels){
                listDirectory(fs, file.path(), levels -1);
            }
        } else {
            log_i("  FILE : %s\tSIZE: %d", file.name(), file.size());
        }
        file = root.openNextFile();
    }
}


void wifiAPSTASetup() {
    log_i("WiFi setup...");

    WiFi.disconnect();
    delay(1000);

    log_i("WiFi: Set mode to WIFI_AP_STA");
    WiFi.mode(WIFI_AP_STA);
    // Let the driver retry on its own; wifiReconnectServiceTask() covers the
    // cases it gives up on. persistent(false) keeps every begin() from
    // rewriting the credentials into flash.
    WiFi.setAutoReconnect(true);
    WiFi.persistent(false);
    WiFi.onEvent(onWiFiGotIP, WiFiEvent_t::ARDUINO_EVENT_WIFI_STA_GOT_IP);
    WiFi.onEvent(onWiFiDisconnected, WiFiEvent_t::ARDUINO_EVENT_WIFI_STA_DISCONNECTED);

    if (db.wifi.ssid.length() == 0) {
        log_w("SSID missing");
        statusView.updateNetworkStatus("WiFi", "No Config");
    } else {
        statusView.updateNetworkStatus("WiFi", "Connecting");
    }

    WiFi.begin(db.wifi.ssid.c_str(), db.wifi.password.c_str());

    log_i("Waiting for WiFi");

    mac = WiFi.macAddress();
    mac.toUpperCase();
    mac.replace(":", "");
    apSSID = "AirQ-" + mac.substring(6, 12);
    log_i("softAP MAC: %s", mac.c_str());
}


void wifiStartAP() {
    WiFi.softAPdisconnect();
    WiFi.disconnect();
    delay(200);
    if (WiFi.softAP(apSSID.c_str()) != true) {
        log_i("WiFi: failed to create softAP");
        return;
    }

    log_i("WiFi: softAP has been established");
    log_i("WiFi: please connect to the %s\r\n", apSSID.c_str());
}


// Callback function (gets called when time adjusts via NTP)
void timeavailable(struct timeval *t) {
    log_i("Got time adjustment from NTP!");
    struct tm timeinfo;
    if (getLocalTime(&timeinfo, 1000)) {
        I2C_BM8563_TimeTypeDef I2C_BM8563_TimeStruct;
        I2C_BM8563_TimeStruct.hours = timeinfo.tm_hour;
        I2C_BM8563_TimeStruct.minutes = timeinfo.tm_min;
        I2C_BM8563_TimeStruct.seconds = timeinfo.tm_sec;
        bm8563.setTime(&I2C_BM8563_TimeStruct);

        I2C_BM8563_DateTypeDef I2C_BM8563_DateStruct;
        I2C_BM8563_DateStruct.year = 1900 + timeinfo.tm_year;
        I2C_BM8563_DateStruct.month = timeinfo.tm_mon + 1;
        I2C_BM8563_DateStruct.date = timeinfo.tm_mday;
        I2C_BM8563_DateStruct.weekDay = timeinfo.tm_wday;
        bm8563.setDate(&I2C_BM8563_DateStruct);
        Serial.println(&timeinfo, "%A, %B %d %Y %H:%M:%S");
    }
}

void onWiFiGotIP(WiFiEvent_t event, WiFiEventInfo_t info) {
    wifiLinkUp = true;
    wifiReconnectAttempts = 0;
    wifiNextReconnectMs = 0;

    log_i("WiFi connected");
    log_i("IP address: %s", IPAddress(info.got_ip.ip_info.ip.addr).toString().c_str());

    db.pskStatus = true;
    db.factoryState = false;
    db.saveToFile();

    esp_sntp_servermode_dhcp(1);
    String tz;
    TZConvert(db.ntp.tz, tz);
    configTzTime(
        tz.c_str(),
        db.ntp.ntpServer0.c_str(),
        db.ntp.ntpServer1.c_str(),
        "pool.ntp.org"
    );

    String localIP = WiFi.localIP().toString();
    
    // Trigger immediate display if initial draw is complete, otherwise queue normally
    if (initialDrawComplete) {
        log_i("Setting IP display flag: %s", localIP.c_str());
        pendingIPAddress = localIP;
        shouldDisplayIPImmediate = true;
    } else {
        log_i("Initial draw not complete, queuing IP: %s", localIP.c_str());
        // Queue for later processing if initial draw not complete
        NetworkStatusMsgEvent_t networkStatusMsgEvent;
        memset(&networkStatusMsgEvent, 0, sizeof(NetworkStatusMsgEvent_t));
        memcpy(networkStatusMsgEvent.title, "IP", strlen("IP"));
        memcpy(networkStatusMsgEvent.content, localIP.c_str(), min((int)localIP.length(), (int)sizeof(networkStatusMsgEvent.content)-1));

        if (xQueueSendToBack(networkStatusMsgEventQueue, &networkStatusMsgEvent, ( TickType_t ) 10 ) != pdPASS) {
            log_w("networkStatusMsgEventQueue send Failed");
        }
    }
}


void wifiReconnectServiceTask() {
    // Nothing to reconnect to, or the AP setup screen owns the radio. Note
    // that db.isConfigState is deliberately not consulted: it is set when
    // credentials arrive over the web API and only ever cleared by the AP
    // setup screen, so honouring it would disable this for good the first
    // time WiFi is configured from the station-mode page. Retrying with the
    // credentials that were just stored is the right behaviour anyway.
    if (db.wifi.ssid.length() == 0 || runMode == E_RUN_MODE_APSETTING) {
        return;
    }

    int64_t currentMillisecond = esp_timer_get_time() / 1000;

    if (WiFi.status() == WL_CONNECTED) {
        wifiLinkUp = true;
        wifiReconnectAttempts = 0;
        wifiNextReconnectMs = 0;
        return;
    }

    if (wifiLinkUp || wifiNextReconnectMs == 0) {
        // Link just went down, or we have never been up: arm the first retry.
        wifiLinkUp = false;
        wifiNextReconnectMs = currentMillisecond + (int64_t)WIFI_RECONNECT_INTERVAL * 1000;
        return;
    }

    if (currentMillisecond < wifiNextReconnectMs) {
        return;
    }

    wifiReconnectAttempts++;
    log_w("WiFi reconnect attempt %u", wifiReconnectAttempts);
    // Frame only - the panel gets it on the next refresh. Writing to the
    // e-paper once per attempt would cost display life for no benefit.
    statusView.updateNetworkStatus("WiFi", "Retrying");

    if (wifiReconnectAttempts % WIFI_RECONNECT_RADIO_CYCLE_ATTEMPTS == 0) {
        // Re-associating does not always recover from a router reboot or a
        // wedged driver, so cycle the radio every few failures.
        log_w("WiFi: cycling radio");
        WiFi.disconnect(true);
        delay(200);
        WiFi.mode(WIFI_AP_STA);
    } else {
        WiFi.disconnect();
        delay(200);
    }
    WiFi.begin(db.wifi.ssid.c_str(), db.wifi.password.c_str());

    // Back off so an AP that is gone for good does not turn into a retry
    // storm, and so the radio is not hammered while the router boots.
    uint32_t shift = (wifiReconnectAttempts > 5) ? 5 : (wifiReconnectAttempts - 1);
    uint32_t backoff = WIFI_RECONNECT_INTERVAL << shift;
    if (backoff > WIFI_RECONNECT_MAX_INTERVAL) {
        backoff = WIFI_RECONNECT_MAX_INTERVAL;
    }
    wifiNextReconnectMs = currentMillisecond + (int64_t)backoff * 1000;
    log_i("WiFi: next reconnect attempt in %us", backoff);
}


void onWiFiDisconnected(WiFiEvent_t event, WiFiEventInfo_t info) {
    wifiLinkUp = false;

    log_w("WiFi lost connection. Reason: %d", info.wifi_sta_disconnected.reason);

    db.pskStatus = true;
    NetworkStatusMsgEvent_t networkStatusMsgEvent;
    memset(&networkStatusMsgEvent, 0, sizeof(NetworkStatusMsgEvent_t));

    WiFiStatusEvent_t wifiStatusEvent;
    memset(&wifiStatusEvent, 0, sizeof(WiFiStatusEvent_t));
    memcpy(&wifiStatusEvent.event, &event, sizeof(WiFiEvent_t));
    memcpy(&wifiStatusEvent.info, &info, sizeof(WiFiEventInfo_t));

    if (db.wifi.ssid.length() == 0) {
        memcpy(networkStatusMsgEvent.title, "WiFi", strlen("WiFi"));
        memcpy(networkStatusMsgEvent.content, "No Config", strlen("No Config"));
        if (xQueueSendToBack(networkStatusMsgEventQueue, &networkStatusMsgEvent, (TickType_t)10) != pdPASS) {
            log_w("networkStatusMsgEventQueue send Failed");
        }
    } else {
        if (info.wifi_sta_disconnected.reason == 201) {
            memcpy(networkStatusMsgEvent.title, "WiFi", strlen("WiFi"));
            memcpy(networkStatusMsgEvent.content, "Not Found", strlen("Not Found"));
            if (xQueueSendToBack(networkStatusMsgEventQueue, &networkStatusMsgEvent, (TickType_t)10) != pdPASS) {
                log_w("networkStatusMsgEventQueue send Failed");
            }
        } else if (info.wifi_sta_disconnected.reason == 15) {
            memcpy(networkStatusMsgEvent.title, "WiFi", strlen("WiFi"));
            memcpy(networkStatusMsgEvent.content, "Bad Pass", strlen("Bad Pass"));
            if (xQueueSendToBack(networkStatusMsgEventQueue, &networkStatusMsgEvent, (TickType_t)10) != pdPASS) {
                log_w("networkStatusMsgEventQueue send Failed");
            }
            db.pskStatus = false;
        } else {
            memcpy(networkStatusMsgEvent.title, "WiFi", strlen("WiFi"));
            memcpy(networkStatusMsgEvent.content, "Offline", strlen("Offline"));
            if (xQueueSendToBack(networkStatusMsgEventQueue, &networkStatusMsgEvent, (TickType_t)10) != pdPASS) {
                log_w("networkStatusMsgEventQueue send Failed");
            }
        }
        if (
            db.isConfigState == true
            && (
                info.wifi_sta_disconnected.reason == 201 // NO AP FOUND
                || info.wifi_sta_disconnected.reason == 15 // PSK ERROR
            )
        ) {
            if (xQueueSendToBack(wifiStatusEventQueue, &wifiStatusEvent, (TickType_t)10) != pdPASS) {
                log_w("wifiStatusEventQueue send Failed");
            }
        }
    }
}


bool uploadSensorRawData(EzData &ezdataHanlder) {
    bool ret = false;
    cJSON *rspObject = NULL;
    cJSON *sen55Object = NULL;
    cJSON *scd40Object = NULL;
    cJSON *rtcObject = NULL;
    cJSON *profileObject = NULL;

    rspObject = cJSON_CreateObject();
    if (rspObject == NULL) {
        goto OUT1;
    }

    sen55Object = cJSON_CreateObject();
    if (sen55Object == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(rspObject, "sen55", sen55Object);

    scd40Object = cJSON_CreateObject();
    if (scd40Object == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(rspObject, "scd40", scd40Object);

    rtcObject = cJSON_CreateObject();
    if (rtcObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(rspObject, "rtc", rtcObject);

    profileObject = cJSON_CreateObject();
    if (profileObject == NULL) {
        goto OUT;
    }
    cJSON_AddItemToObject(rspObject, "profile", profileObject);

    cJSON_AddNumberToObject(sen55Object, "pm1.0", sensor.sen55.massConcentrationPm1p0);
    cJSON_AddNumberToObject(sen55Object, "pm2.5", sensor.sen55.massConcentrationPm2p5);
    cJSON_AddNumberToObject(sen55Object, "pm4.0", sensor.sen55.massConcentrationPm4p0);
    cJSON_AddNumberToObject(sen55Object, "pm10.0", sensor.sen55.massConcentrationPm10p0);
    cJSON_AddNumberToObject(sen55Object, "humidity", sensor.sen55.ambientHumidity);
    cJSON_AddNumberToObject(sen55Object, "temperature", sensor.sen55.ambientTemperature);
    cJSON_AddNumberToObject(sen55Object, "voc", sensor.sen55.vocIndex);
    cJSON_AddNumberToObject(sen55Object, "nox", sensor.sen55.noxIndex);

    cJSON_AddNumberToObject(scd40Object, "co2", sensor.scd40.co2);
    cJSON_AddNumberToObject(scd40Object, "humidity", sensor.scd40.humidity);
    cJSON_AddNumberToObject(scd40Object, "temperature", sensor.scd40.temperature);

    cJSON_AddNumberToObject(rtcObject, "sleep_interval", db.rtc.sleepInterval);
    cJSON_AddStringToObject(profileObject, "nickname", db.nickname.c_str());

    if (ezdataHanlder.set(rspObject)) {
        log_i("ok");
        ret = true;
    } else {
        log_w("error");
        ret = false;
    }
OUT:
    cJSON_Delete(rspObject);
OUT1:
    return ret;
}


/**
 * This method of obtaining wake status is not 100% accurate.
 */
WakeupType_t getDeviceWakeupType() {
    WakeupType_t wakeupType = E_WAKEUP_TYPE_UNKNOWN;
    time_t seconds = (time_t)preferences.getLong("sleep_timestamp");
    log_d("bm8563 timestamp: %ld", bm8563ToTime(bm8563));
    log_d("last sleep timestamp: %ld", seconds);
    // if (bm8563ToTime(bm8563) - seconds < (db.rtc.sleepInterval - 3)) {
        pinMode(USER_BUTTON_POWER, INPUT);
        if (digitalRead(USER_BUTTON_POWER) == 0) {
            log_i("Button triggers wake-up");
            wakeupType = E_WAKEUP_TYPE_USER;
        } else {
            log_i("USB wake-up");
            wakeupType = E_WAKEUP_TYPE_USB;
        }
    // } else
    if (abs(bm8563ToTime(bm8563) - seconds - db.rtc.sleepInterval) < 3) {
        log_i("RTC wake-up");
        wakeupType = E_WAKEUP_TYPE_RTC;
    }
    return wakeupType;
}


time_t bm8563ToTime(I2C_BM8563 &bm8563) {
    I2C_BM8563_TimeTypeDef I2C_BM8563_TimeStruct;
    bm8563.getTime(&I2C_BM8563_TimeStruct);
    I2C_BM8563_DateTypeDef I2C_BM8563_DateStruct;
    bm8563.getDate(&I2C_BM8563_DateStruct);
    struct tm tm = {
        .tm_sec = I2C_BM8563_TimeStruct.seconds,
        .tm_min = I2C_BM8563_TimeStruct.minutes,
        .tm_hour = I2C_BM8563_TimeStruct.hours,
        .tm_mday = I2C_BM8563_DateStruct.date,
        .tm_mon = I2C_BM8563_DateStruct.month - 1,
        .tm_year = (int)(I2C_BM8563_DateStruct.year - 1900),
    };

    /**
     * The time obtained by BM8563 is the time in the current time zone.
     * Use the mktime function to convert the time into a timestamp, and you
     * need to eliminate the difference caused by the time zone.
     */
    configTzTime(
        "GMT0",
        db.ntp.ntpServer0.c_str(),
        db.ntp.ntpServer1.c_str(),
        "pool.ntp.org"
    );
    time_t time = mktime(&tm);
    String tz;
    TZConvert(db.ntp.tz, tz);
    configTzTime(
        tz.c_str(),
        db.ntp.ntpServer0.c_str(),
        db.ntp.ntpServer1.c_str(),
        "pool.ntp.org"
    );
    return time;
}


void countdownServiceTask() {
    // Modified for always-on operation: no automatic shutdown
    // Device stays awake to continuously serve JSON data
    static uint32_t cur = esp_timer_get_time() / 1000;
    
    // Update timer but don't trigger shutdown
    if (runMode != E_RUN_MODE_MAIN) {
        cur = esp_timer_get_time() / 1000;
    }
    
    // Note: EzData success no longer triggers shutdown
}


void shutdown() {
    // Modified for always-on operation: no deep sleep, just log
    log_i("shutdown() called - keeping device awake for always-on operation");
    
    time_t timestamp = bm8563ToTime(bm8563);
    log_i("BM8653 timestamp: %ld", timestamp);
    
    // Keep power hold high to stay awake
    digitalWrite(POWER_HOLD, HIGH);
    
    // Note: Device stays awake and continues serving JSON data
}


void splitLongString(String &text, int32_t maxWidth, const lgfx::IFont* font) {
    int32_t w = lcd.textWidth(text, font);
    int32_t start = 1;
    int32_t end = 0;
    if (w < maxWidth) {
        return ;
    }

    w = lcd.textWidth("...", font);
    for (;;) {
        int32_t ww = lcd.textWidth(text.substring(0, end), font);
        ww = lcd.textWidth(text.substring(0, end), font);
        if (ww > (maxWidth / 2 - w)) {
            end -= 1;
            break;
        }
        end += 1;
    }

    start = end;
    for (;;) {
        int32_t ww = lcd.textWidth(text.substring(start, -1), font);
        if (ww < (maxWidth / 2 - w)) {
            start += 1;
            break;
        }
        start += 1;
    }

    text = text.substring(0, end) + "..." + text.substring(start);
}


void showWiFiSSID() {
    if (db.wifi.ssid.length() == 0) {
        lcd.drawString("NO SET", 50, 162, &fonts::efontCN_14);
    } else {
        String ssid = db.wifi.ssid;
        splitLongString(ssid, 150, &fonts::efontCN_14);
        lcd.drawString(ssid, 50, 162, &fonts::efontCN_14);
    }
    lcd.waitDisplay();
}


void factoryReset() {
    log_i("factory reset ...");
    
    // Clear NVS settings first
    db.clearNVS();
    
    // Restore factory defaults from backup file
    File sourceFile = FILESYSTEM.open("/db.backup", "r");
    File targetFile = FILESYSTEM.open("/db.json", "w");

    while (sourceFile.available()) {
        char data = sourceFile.read();
        targetFile.write(data);
    }

    sourceFile.close();
    targetFile.close();

    lcd.clear(TFT_BLACK);
    lcd.waitDisplay();
    lcd.clear(TFT_WHITE);
    lcd.waitDisplay();
    lcd.sleep();
    lcd.waitDisplay();

    ESP.restart();
}


void _ctime(uint32_t seconds, String &text) {
    int remainingSeconds = 0;
    uint32_t h = 0;
    uint32_t m = 0;
    uint32_t s = 0;

    h = seconds / 3600;
    remainingSeconds = seconds % 3600;
    m = remainingSeconds / 60;
    s = remainingSeconds % 60;
    text = "";
    if (h != 0) {
        text += String(h) + "H";
    }
    if (h != 0 || m != 0 || (h != 0 && s != 0)) {
        text += String(m) + "M";
    }
    if (s != 0) {
        text += String(s) + "S";
    }
}


void TZConvert(const String &old, String &out) {
    out = old;
    if (out.indexOf("-") != -1) {
        out.replace("-", "+");
    } else if (out.indexOf("+") != -1) {
        out.replace("+", "-");
    }
    log_i("tz %s to %s", old.c_str(), out.c_str());
}
