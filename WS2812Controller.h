#ifndef WS2812_CONTROLLER_H
#define WS2812_CONTROLLER_H

#include <Arduino.h>
#include <SPI.h>

// 簡潔的 WS2812 狀態燈控制器 - SmartIoT 專用版本
// LED1: WiFi 狀態, LED2: MQTT 狀態

struct RGB {
    uint8_t r, g, b;
    RGB(uint8_t red = 0, uint8_t green = 0, uint8_t blue = 0) : r(red), g(green), b(blue) {}
};

enum LEDState {
    LED_OFF,         // 熄滅
    LED_CONNECTING   // 連接中 (閃爍)
};

class WS2812Controller {
private:
    // 硬體配置
    const int LED_PIN = PA_12;  // SPI MOSI 引腳
    const int NUM_LEDS = 2;

    // SPI 控制
    bool use_spi;
    SPIClass* spi;

    // LED 狀態
    LEDState led1_state;  // WiFi 狀態
    LEDState led2_state;  // MQTT 狀態

    // 閃爍控制
    unsigned long led1_last_toggle;
    unsigned long led2_last_toggle;
    bool led1_flash_on;
    bool led2_flash_on;

    const unsigned long LED1_FLASH_INTERVAL = 300;  // WiFi 緩閃 300ms
    const unsigned long LED2_FLASH_INTERVAL = 100;  // MQTT 急閃 100ms

    // 亮度控制 (0-255, 可手動調整)
#define LED_BRIGHTNESS 32                // 統一亮度，約 25% (可調整 0-255)

    // 內部方法
    void initSPI();
    void colorToSPIData(RGB color, uint8_t* buffer);
    void updateLEDs();

public:
    // 顏色定義 (供外部直接存取)
    RGB wifi_color;   // 紅色 - WiFi (依亮度調整)
    RGB mqtt_color;   // 紅色 - MQTT (依亮度調整)
    RGB off_color = RGB(0, 0, 0);      // 熄滅

    WS2812Controller();

    // 公開的顏色控制方法
    void writeDualColors(RGB led1_rgb, RGB led2_rgb);

    // 初始化
    void begin();

    // 主要控制方法
    void setWiFiState(LEDState state);    // 設定 LED1 (WiFi) 狀態
    void setMQTTState(LEDState state);    // 設定 LED2 (MQTT) 狀態

    // 便利方法
    void wifiConnecting() { setWiFiState(LED_CONNECTING); }
    void wifiConnected() { setWiFiState(LED_OFF); }
    void mqttConnecting() { setMQTTState(LED_CONNECTING); }
    void mqttConnected() { setMQTTState(LED_OFF); }

    // 維護方法 (必須在 loop() 中調用)
    void loop();

    // 全部熄滅
    void allOff();

    // 測試方法
    void testSequence();

    // 顏色自訂 (可選)
    void setWiFiColor(uint8_t r, uint8_t g, uint8_t b) { wifi_color = RGB(r, g, b); }
    void setMQTTColor(uint8_t r, uint8_t g, uint8_t b) { mqtt_color = RGB(r, g, b); }
};

#endif // WS2812_CONTROLLER_H