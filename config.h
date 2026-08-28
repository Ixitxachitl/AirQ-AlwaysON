#pragma once

#define USER_BTN_A 0
#define USER_BTN_B 8

#define POWER_HOLD 46
#define BUZZER_PIN 9

#define GROVE_SDA 13
#define GROVE_SCL 15

#define I2C1_SDA_PIN 11
#define I2C1_SCL_PIN 12

#define BAT_ADC_PIN 14

#define SEN55_POWER_EN 10

#define USER_BUTTON_POWER 42

#define EPD_MOSI 6
#define EPD_MISO -1
#define EPD_SCLK 5
#define EPD_DC   3
#define EPD_FREQ 40000000

#define EPD_CS   4
#define EPD_RST  2
#define EPD_BUSY 1

#define APP_VERSION "0.2.0"

#define FORMAT_FILESYSTEM false
#define FILESYSTEM LittleFS

/* Number of retries for ezdata failed data upload
 *
 * ezdata上传数据失败的重试次数
 */
#define EZDATA_UPLOAD_RETRY_COUNT 3

/* EzData HTTP request/response trace logging (0=off, 1=on)
 *
 * EzData HTTP 完整报文调试日志开关
 */
#ifndef EZDATA_HTTP_DEBUG
#define EZDATA_HTTP_DEBUG 0
#endif

/* AirQ shutdown timeout in wake state, unit is seconds
 *
 * AirQ在唤醒状态下的关机超时时间，单位是秒
 */
#define AIRQ_SHUTDOWN_TIMEOUT 10

/* WiFi connection timeout, unit is seconds
 *
 * WiFi连接超时时间，单位是秒
 */
#define WIFI_CONNECT_TIMEOUT 10

/* Delay before the first reconnect attempt after the WiFi link drops, unit
 * is seconds. Each further failure doubles the wait, up to
 * WIFI_RECONNECT_MAX_INTERVAL.
 *
 * WiFi断开后首次重连的等待时间，单位是秒
 */
#define WIFI_RECONNECT_INTERVAL 15

/* Upper bound for the reconnect backoff, unit is seconds
 *
 * 重连退避时间的上限，单位是秒
 */
#define WIFI_RECONNECT_MAX_INTERVAL 300

/* Consecutive failed reconnects after which the radio is cycled rather than
 * just re-associated
 *
 * 连续重连失败多少次后重启射频
 */
#define WIFI_RECONNECT_RADIO_CYCLE_ATTEMPTS 5

/* Number of partial display refreshes between full e-paper refreshes.
 * Partial updates leave residue behind; the full refresh flashes the panel
 * black and white to clear it.
 *
 * 两次整屏刷新之间的局部刷新次数
 */
#define AIRQ_EPD_FULL_REFRESH_CYCLES 20

/* Granularity of the on-screen countdown, unit is seconds. Every step is
 * another partial panel update, and the panel is only good for so many, so
 * 0 - redraw the countdown with the rest of the frame - is the gentlest
 * setting.
 *
 * 屏幕倒计时的更新粒度，单位是秒，0表示只随整屏刷新
 */
#define AIRQ_COUNTDOWN_DISPLAY_STEP 0

/* Temperature offset the SCD4x ships with, in degrees Celsius. The sensor
 * subtracts its offset register from the raw reading, so a correction of
 * +1 degree means writing 4.0 - 1.0 into the register.
 *
 * SCD4x出厂时的温度偏移值，单位是摄氏度
 */
#define SCD40_FACTORY_TEMP_OFFSET 4.0f

/* How long the SCD40 has to have been measuring undisturbed before a forced
 * recalibration is accepted, unit is milliseconds. Sensirion asks for at
 * least 3 minutes at a constant, known CO2 concentration; recalibrating
 * before that just writes a wrong baseline.
 *
 * 强制重新校准前SCD40需要连续测量的时间，单位是毫秒
 */
#define SCD40_FRC_WARMUP_TIME 180000

/* CO2 concentration a forced recalibration targets when the request does not
 * name one, unit is ppm. Outdoor air is around 400 ppm.
 *
 * 强制重新校准的默认目标浓度，单位是ppm
 */
#define SCD40_FRC_TARGET_DEFAULT 400
