#include "WS2812Controller.h"

WS2812Controller::WS2812Controller() {
    use_spi = false;
    spi = nullptr;

    led1_state = LED_OFF;
    led2_state = LED_OFF;

    led1_last_toggle = 0;
    led2_last_toggle = 0;
    led1_flash_on = false;
    led2_flash_on = false;

    // 初始化顏色 (依據設定的亮度) - 紅色為主
    wifi_color = RGB(LED_BRIGHTNESS, 0, 0);        // 紅色 - WiFi
    mqtt_color = RGB(LED_BRIGHTNESS, 0, 0);        // 紅色 - MQTT
}

void WS2812Controller::begin() {
    Serial.println("WS2812Controller 初始化...");
    initSPI();

    // 簡單初始化測試
    writeDualColors(RGB(32, 0, 0), RGB(32, 0, 0));  // 短暫紅色
    delay(200);
    writeDualColors(RGB(0, 0, 0), RGB(0, 0, 0));    // 熄滅

    Serial.println("WS2812Controller 初始化完成");
}

void WS2812Controller::initSPI() {
    Serial.print("初始化 SPI 模式...");

    // 嘗試 SPI 初始化
    spi = &SPI;
    spi->begin();
    spi->beginTransaction(SPISettings(6400000, MSBFIRST, SPI_MODE0));  // 6.4MHz

    use_spi = true;
    Serial.println(" 成功 (6.4MHz)");
}

void WS2812Controller::colorToSPIData(RGB color, uint8_t* buffer) {
    // WS2812 使用 GRB 順序
    uint32_t grb_data = ((uint32_t)color.g << 16) | ((uint32_t)color.r << 8) | color.b;

    // 轉換為 SPI 資料
    // WS2812 時序編碼: 1 = 0xFE, 0 = 0x80
    for (int i = 23; i >= 0; i--) {  // 從最高位開始
        uint8_t bit = (grb_data >> i) & 1;
        buffer[23 - i] = bit ? 0xFE : 0x80;
    }
}

void WS2812Controller::writeDualColors(RGB led1_rgb, RGB led2_rgb) {
    if (use_spi && spi) {
        uint8_t spi_buffer[48];  // 24 bytes per LED * 2 LEDs

        // 準備 LED1 和 LED2 資料
        colorToSPIData(led1_rgb, spi_buffer);
        colorToSPIData(led2_rgb, spi_buffer + 24);

        // 發送資料
        spi->transfer(spi_buffer, 48);

        // Reset 信號 (低電平 > 50μs)
        delayMicroseconds(60);
    }
}

void WS2812Controller::updateLEDs() {
    RGB led1_rgb = off_color;
    RGB led2_rgb = off_color;

    // LED1 (WiFi) 狀態處理
    if (led1_state == LED_CONNECTING) {
        if (led1_flash_on) {
            led1_rgb = wifi_color;
        }
    }

    // LED2 (MQTT) 狀態處理
    if (led2_state == LED_CONNECTING) {
        if (led2_flash_on) {
            led2_rgb = mqtt_color;
        }
    }

    // 更新 LED 顯示
    writeDualColors(led1_rgb, led2_rgb);
}

void WS2812Controller::setWiFiState(LEDState state) {
    led1_state = state;

    if (state == LED_CONNECTING) {
        led1_last_toggle = millis();
        led1_flash_on = true;
        Serial.println("WiFi 連接中... (LED1 緩閃 300ms)");
    } else {
        led1_flash_on = false;
        Serial.println("WiFi 已連接 (LED1 熄滅)");
    }

    updateLEDs();
}

void WS2812Controller::setMQTTState(LEDState state) {
    led2_state = state;

    if (state == LED_CONNECTING) {
        led2_last_toggle = millis();
        led2_flash_on = true;
        Serial.println("MQTT 連接中... (LED2 急閃 100ms)");
    } else {
        led2_flash_on = false;
        Serial.println("MQTT 已連接 (LED2 熄滅)");
    }

    updateLEDs();
}

void WS2812Controller::loop() {
    // ✅ 空函數 - 所有LED控制邏輯已移至 SmartIoT.ino 的 updateStatusLEDs()
    // 避免與主循環的集中控制衝突
}

void WS2812Controller::allOff() {
    led1_state = LED_OFF;
    led2_state = LED_OFF;
    led1_flash_on = false;
    led2_flash_on = false;

    writeDualColors(off_color, off_color);
    Serial.println("所有 LED 熄滅");
}

void WS2812Controller::testSequence() {
    Serial.println("=== WS2812Controller 測試序列 ===");

    // 測試全亮
    Serial.println("測試 LED 全亮...");
    writeDualColors(RGB(LED_BRIGHTNESS, LED_BRIGHTNESS, LED_BRIGHTNESS),
                   RGB(LED_BRIGHTNESS, LED_BRIGHTNESS, LED_BRIGHTNESS));  // 統一亮度白光
    delay(1000);

    // 測試 WiFi 狀態
    Serial.println("測試 WiFi 連接狀態...");
    wifiConnecting();
    delay(3000);  // 觀察閃爍 3 秒
    wifiConnected();
    delay(1000);

    // 測試 MQTT 狀態
    Serial.println("測試 MQTT 連接狀態...");
    mqttConnecting();
    delay(3000);  // 觀察閃爍 3 秒
    mqttConnected();
    delay(1000);

    // 測試同時連接
    Serial.println("測試同時連接狀態...");
    wifiConnecting();
    mqttConnecting();
    delay(3000);  // 觀察雙閃爍
    wifiConnected();
    mqttConnected();

    Serial.println("測試序列完成");
}