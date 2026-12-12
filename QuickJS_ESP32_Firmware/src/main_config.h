#ifndef _MAIN_CONFIG_H_
#define _MAIN_CONFIG_H_

#include <Arduino.h>

//#define _WEBSERV_DISABLE_
//#define ENABLE_STATIC_WEB_PAGE
#define STATIC_REDIRECT_PAGE  "https://poruruba.github.io/QuickJS_ESP32_IoT_Device_M5Unified/QuickJS_ESP32_Firmware/data/html/"

#if 0
#define _UNIT_AIRQUALITY_ENABLE_
#define _UNIT_ANGLE8_ENABLE_
#define _UNIT_ASR_ENABLE_
#define _UNIT_AUDIOPLAYER_ENABLE_
#define _UNIT_BYTEBUTTON_ENABLE_
#define _UNIT_COLOR_ENABLE_
#define _UNIT_ENVPRO_ENABLE_
#define _UNIT_GAS_ENABLE_
#define _UNIT_GESTURE_ENABLE_
#define _UNIT_IMUPRO_ENABLE_
#define _UNIT_PBHUB_ENABLE_
#define _UNIT_SONICIO_ENABLE_
#define _UNIT_STEP16_ENABLE_
#define _UNIT_SYNTH_ENABLE_
#define _AUDIO_ENABLE_
#define _BLEPERIPHERAL_ENABLE_
#define _CAMERA_ENABLE_
#define _COAP_ENABLE_
#define _CRYPTO_ENABLE_
#define _ENV_ENABLE_
#define _ESPNOW_ENABLE_
#define _GRAPHQL_ENABLE_
#define _IMU_ENABLE_
#define _IR_ENABLE_
#define _LCD_ENABLE_
#define _LEDC_ENABLE_
#define _MCP_ENABLE_
#define _MML_ENABLE_
#define _MQTT_ENABLE_
#define _PREFS_ENABLE_
#define _RTC_ENABLE_
#define _SD_ENABLE_
#define _SNMP_AGENT_ENABLE_
#define _UART_ENABLE_
#define _WEBSOCKET_ENABLE_
#define _WEBSOCKET_CLIENT_ENABLE_
#endif

#if defined(ARDUINO_M5Stack_ATOM)
#include <M5Unified.h>
#define _IMU_ENABLE_
#define _AUDIO_ENABLE_
#define _IR_ENABLE_
#define MDNS_NAME "QuickJS_ESP32_M5Atom" // mDNSサービスホスト名
#elif defined(ARDUINO_M5Stick_C)
#include <M5Unified.h>
#define _LCD_ENABLE_
#define _RTC_ENABLE_
#define _IR_ENABLE_
#define _IMU_ENABLE_
#define MDNS_NAME "QuickJS_ESP32_M5StickC" // mDNSサービスホスト名
#elif defined(ARDUINO_M5STACK_FIRE)
#define M5STACK_MPU6886
#include <SD.h>
#include <M5Unified.h>
#define _LCD_ENABLE_
#define _SD_ENABLE_
#define _IMU_ENABLE_
#define _AUDIO_ENABLE_
#define MDNS_NAME "QuickJS_ESP32_M5Stack" // mDNSサービスホスト名
#elif defined(ARDUINO_M5STACK_Core2)
#include <SD.h>
#include <M5Unified.h>
#define _LCD_ENABLE_
#define _RTC_ENABLE_
#define _IMU_ENABLE_
#define _SD_ENABLE_
#define _AUDIO_ENABLE_
#define MDNS_NAME "QuickJS_ESP32_M5Core2" // mDNSサービスホスト名
#elif defined(ARDUINO_M5Stack_StampC3)
#include <M5Unified.h>
#define MDNS_NAME "QuickJS_ESP32_M5StampC3" // mDNSサービスホスト名
#elif defined(ARDUINO_M5Stack_StampC3U)
#include <M5Unified.h>
#define MDNS_NAME "QuickJS_ESP32_M5StampC3U" // mDNSサービスホスト名
#elif defined(ARDUINO_M5Stack_ATOMS3R)
#include <M5Unified.h>
#define _LCD_ENABLE_
#define _IMU_ENABLE_
#define _IR_ENABLE_
#define MDNS_NAME "QuickJS_ESP32_M5AtomS3R" // mDNSサービスホスト名
#elif defined(ARDUINO_M5Stack_ATOMS3)
#include <M5Unified.h>
#define _LCD_ENABLE_
#define _IMU_ENABLE_
#define MDNS_NAME "QuickJS_ESP32_M5AtomS3" // mDNSサービスホスト名
#elif defined(ARDUINO_M5Stack_StampS3)
#include <M5Unified.h>
#define MDNS_NAME "QuickJS_ESP32_M5StampS3" // mDNSサービスホスト名
#elif defined(ARDUINO_M5Stick_S3)
#include <M5Unified.h>
#define _LCD_ENABLE_
#define _RTC_ENABLE_
#define _IMU_ENABLE_
#define _IR_ENABLE_
#define _AUDIO_ENABLE_
#define MDNS_NAME "QuickJS_ESP32_M5StickS3" // mDNSサービスホスト名
#elif defined(ARDUINO_M5Stack_NanoC6)
#include <M5Unified.h>
#define _IR_ENABLE_
#define MDNS_NAME "QuickJS_ESP32_M5NanoC6" // mDNSサービスホスト名
#elif defined(ARDUINO_ESP32_M5Camera)
#include <M5Unified.h>
#define _CAMERA_ENABLE_
#define MDNS_NAME "QuickJS_ESP32_M5CAMERA" // mDNSサービスホスト名
#elif defined(ARDUINO_ESP32_S3_35INCH_TOUCH_LCD)
#include <SD_MMC.h>
#include <M5Unified.h>
#include "Driver/Panel_Pin_Config.h"
#include "Driver/Audio_Pin_Config.h"
#define _LCD_ENABLE_
#define _PANEL_ST7796_
#define _SD_ENABLE_
#define SD_TYPE_MMC
#define _AUDIO_ENABLE_
#define _AUDIO_ES8311_
#define MDNS_NAME "QuickJS_ESP32_S3" // mDNSサービスホスト名
#elif defined(ARDUINO_ESP32_WT32_SC01)
#include <M5Unified.h>
#include "Driver/Panel_Pin_Config.h"
#include "Driver/Audio_Pin_Config.h"
#define _LCD_ENABLE_
#define _PANEL_ST7789_
#define MDNS_NAME "QuickJS_ESP32_WT32_SC01" // mDNSサービスホスト名
#elif defined(ARDUINO_ESP32_S3_BOX)
#include <SD.h>
#include <M5Unified.h>
#define _SD_ENABLE_
#define _CAMERA_ENABLE_
#define MDNS_NAME "QuickJS_ESP32_UnitCamS3" // mDNSサービスホスト名
#elif defined(ARDUINO_ESP32_TEMP)
#include <M5Unified.h>
#define _LCD_ENABLE_
#define MDNS_NAME "QuickJS_ESP32_TEMP" // mDNSサービスホスト名
#endif

#define DUMMY_FNAME  "/dummy"
#define MAIN_FNAME  "/main.js"
#define MODULE_DIR  "/modules"
#define CONFIG_FNAME  "/config.ini"
#define CONFIG_FNAME_SYSLOG  "/syslog.ini"
#define CONFIG_FNAME_MQTT  "/mqtt.ini"
#define CONFIG_FNAME_BRIDGE  "/bridge.ini"
#define CONFIG_FNAME_SOURCE  "/source.ini"
#define CONFIG_FNAME_CONFIG  "/config.ini"
#define CONFIG_AWS_CREDENTIAL1  "/awscred1.ini"
#define CONFIG_AWS_CREDENTIAL2  "/awscred2.ini"
#define CONFIG_AWS_CREDENTIAL3  "/awscred3.ini"

#define CONFIG_INDEX_AUTOSYSLOG 1

//#define WIFI_SSID "【固定のWiFiアクセスポイントのSSID】" // WiFiアクセスポイントのSSID
//#define WIFI_PASSWORD "【固定のWiFIアクセスポイントのパスワード】" // WiFIアクセスポイントのパスワード
#define WIFI_SSID NULL // WiFiアクセスポイントのSSID
#define WIFI_PASSWORD NULL // WiFIアクセスポイントのパスワード
#define MDNS_SERVICE "quickjs" // mDNSサービスタイプ
#define HTTP_PORT 80

#define WIFI_TIMEOUT  10000
#define SERIAL_TIMEOUT1  10000
#define SERIAL_TIMEOUT2  20000
#define SEMAPHORE_TIMEOUT   2000

#define DEFAULT_BUFFER_SIZE 5000
#define PACKET_JSON_DOCUMENT_SIZE  DEFAULT_BUFFER_SIZE
#define FILE_BUFFER_SIZE DEFAULT_BUFFER_SIZE

#define NUM_BTN_FUNC 8

#define FILE_LOADING_NONE     0
#define FILE_LOADING_RESTART  1
#define FILE_LOADING_REBOOT   2
#define FILE_LOADING_EXEC     3
#define FILE_LOADING_TEXT     4
#define FILE_LOADING_PAUSE    5
#define FILE_LOADING_START    6
#define FILE_LOADING_STOPPING 7
#define FILE_LOADING_STOP     8
extern unsigned char g_fileloading;
extern char g_download_buffer[FILE_BUFFER_SIZE];
extern esp_sleep_wakeup_cause_t g_sleepReason;
extern uint32_t jscode_size;
extern uint32_t jsmodule_size;

extern SemaphoreHandle_t binSem;

long save_jscode(const char *p_code);
uint32_t get_jscode_max_size(void);
long save_module(const char* p_fname, const char *p_code);
long delete_module(const char *p_fname);
long read_module(const char* p_fname, char *p_buffer, uint32_t maxlen);
long read_jscode(char *p_buffer, uint32_t maxlen);

#endif
