/*
 * MQTT客戶端測試程式
 * 支援環境四合一感測器資料上傳和繼電器控制
 *
 * 測試模式: test.mosquitto.org:1883
 * 正式模式: mqtt.kiaofarming.com:1883
 */
#include "WiFiManager.h"
#include "MQTTClient.h"
#include "ModbusClient.h"
#include "Relay.h"
#include "Env4in1.h"
#include "DS3231.h"
#include "TimeSync_NTP.h"
#include "WS2812Controller.h"

// ===== 設定區域 =====
// 設備型號指定 (🎯 唯一需要修改的核心設定)
// "M605" (環境四合一感測器) 
#define DEVICE_MODEL "M605"              // 連接的設備型號
#define DEVICE_ID "pNkvK3"              // DeviceID (MQTT路徑用)
#define DEVICE_SSID "fw9031"             // DeviceSSID (資料內容用)

// "M804" (四路繼電器控制器)
// #define DEVICE_MODEL "M804"              // 連接的設備型號
// #define DEVICE_ID "x2eDy3"              // DeviceID (MQTT路徑用)
// #define DEVICE_SSID "fw9033"             // DeviceSSID (資料內容用)

// WiFi連線設定
// #define WIFI_SSID "Kiaofarming"            // WiFi名稱
// #define WIFI_PASSWORD "hello12345"         // WiFi密碼
#define WIFI_SSID "DOFI Test"            // WiFi名稱
#define WIFI_PASSWORD "dofi1234"         // WiFi密碼

// MQTT伺服器設定
#define USE_TEST_MODE false              // true=測試模式, false=正式模式
#define MQTT_PORT 1883                   // MQTT埠號

// 資料上傳間隔設定
#define SENSOR_PUBLISH_INTERVAL 60000    // 感測器資料發布間隔(毫秒) 預設60秒
#define STATUS_DISPLAY_INTERVAL 10000    // 狀態顯示間隔(毫秒) 預設10秒
#define MQTT_RECONNECT_INTERVAL 3000     // MQTT重連間隔(毫秒) 改為3秒 (更快重連)
#define MQTT_KEEPALIVE_INTERVAL 60       // MQTT保持連線間隔(秒) 改為60秒 (更頻繁心跳)

// 除錯設定
#define DEBUG_MODE true                  // 是否啟用除錯輸出
#define SERIAL_BAUDRATE 115200           // 序列埠速率

// 注意: 繼電器控制透過 ModbusRTU 協議，不使用 GPIO

// ===== 自動設備類型判斷系統 =====
enum DeviceType {
    ENV_SENSOR,        // 環境四合一感測器
    RELAY_CONTROLLER   // 四路繼電器控制器
};

// 全域設備配置變數
DeviceType deviceType;
bool enableSensorPublishing = false;
bool enableRelayControl = false;
uint8_t modbusAddr = 0x01;
String currentModel = "";

// 🚦 系統初始化同步控制
bool systemReadyForPublishing = false;  // 主控制開關：RTC 同步完成後才允許發布

// 設備配置函數
void setupDeviceConfig() {
    if (String(DEVICE_MODEL) == "M605") {
        deviceType = ENV_SENSOR;
        modbusAddr = 0x06;
        enableSensorPublishing = true;
        enableRelayControl = false;
        currentModel = "M605";
        Serial.println("✅ 設備模式: 環境四合一感測器 (M605)");
        Serial.println("   功能: 感測器資料發布 | RS485地址: 0x06");
    }
    else if (String(DEVICE_MODEL) == "M804") {
        deviceType = RELAY_CONTROLLER;
        modbusAddr = 0x01;
        enableSensorPublishing = false;
        enableRelayControl = true;
        currentModel = "M804";
        Serial.println("✅ 設備模式: 四路繼電器控制器 (M804)");
        Serial.println("   功能: 繼電器控制 | RS485地址: 0x01");
    }
    else {
        Serial.println("❌ 錯誤: 不支援的設備型號 " + String(DEVICE_MODEL));
        Serial.println("   支援型號: M605 (環境感測器) 或 M804 (繼電器)");
        while(1) { delay(1000); } // 停止程式
    }
}
// ===================

// 函數前置宣告
bool getSensorData(SensorData& data);
void setLED1(struct RGB color);
void setLED2(struct RGB color);
void updateLEDStatus();

// 模組實例
WiFiManager wifi(WIFI_SSID, WIFI_PASSWORD);
MQTTClient mqtt(DEVICE_ID);
ModbusClient modbus(DEVICE_ID, DEVICE_SSID,
                   (String(DEVICE_MODEL) == "M605") ? MODEL_M605 : MODEL_M804);

// 🕐 RTC 時間模組
DS3231 rtc;
TimeSyncNTP timeSync(&rtc);

// 🌈 WS2812 狀態燈控制器
WS2812Controller statusLED;

// 📡 真正的 ModbusRTU 硬體控制物件 (根據設備類型動態使用)
Relay* relayController = nullptr;  // M804 模式才會初始化
Env4in1* envSensor = nullptr;      // M605 模式才會初始化

// 模擬環境感測器資料
float simTemperature = 25.0;
float simHumidity = 65.0;
float simPressure = 1013.25;
float simIlluminance = 500.0;

// 繼電器本地狀態
bool localRelay1 = false;
bool localRelay2 = false;
bool localRelay3 = false;
bool localRelay4 = false;

// 時間管理
unsigned long lastSensorPublish = 0;
unsigned long lastStatusDisplay = 0;
unsigned long lastTimeSync = 0;

// 設備狀態追蹤
bool lastSensorStatus = true;  // 記錄上次感測器狀態
int sensorFailCount = 0;       // 連續失敗次數

// 🌈 LED狀態管理 (SmartIoT自己維護)
RGB current_led1_color;  // LED1 (WiFi) 當前顏色
RGB current_led2_color;  // LED2 (MQTT) 當前顏色

// 🌈 LED狀態更新函數
void updateLEDStatus() {
    statusLED.writeDualColors(current_led1_color, current_led2_color);
}

// 🌈 設定LED1狀態 (WiFi)
void setLED1(struct RGB color) {
    current_led1_color = color;
    updateLEDStatus();
}

// 🌈 設定LED2狀態 (MQTT)
void setLED2(struct RGB color) {
    current_led2_color = color;
    updateLEDStatus();
}

// 🌈 SmartIoT WiFi連接函數 - 個別控制LED1
bool smartiot_wifi_connect() {
    Serial.println("SmartIoT: 開始WiFi連接流程...");

    // 🔴 步驟1: 連接前先亮LED1 (紅色恆亮)
    Serial.println("LED1 亮起紅色 (WiFi連接中)");
    setLED1(statusLED.wifi_color);

    // 🔗 步驟2: 準備連接參數
    char ssid_buf[64], pwd_buf[64];
    String(WIFI_SSID).toCharArray(ssid_buf, sizeof(ssid_buf));
    String(WIFI_PASSWORD).toCharArray(pwd_buf, sizeof(pwd_buf));

    Serial.print("連接WiFi: ");
    Serial.println(WIFI_SSID);

    // 🔗 步驟3: 開始連接 (這裡會阻塞)
    WiFi.begin(ssid_buf, pwd_buf);

    // 🔗 步驟4: 等待連接完成
    unsigned long start_time = millis();
    unsigned long timeout_ms = 30000;  // 30秒超時

    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - start_time > timeout_ms) {
            Serial.println("\n❌ WiFi連接超時");
            // 🔴 連接失敗 - LED1閃爍表示錯誤後關閉
            for (int i = 0; i < 3; i++) {
                setLED1(statusLED.wifi_color);
                delay(200);
                setLED1(statusLED.off_color);
                delay(200);
            }
            return false;
        }
        Serial.print(".");
        delay(500);
    }

    // ✅ 步驟5: 連接成功 - 關閉LED1，保持LED2狀態
    Serial.println();
    Serial.print("✅ WiFi連接成功，耗時: ");
    Serial.print((millis() - start_time) / 1000.0);
    Serial.println(" 秒");

    // 🟢 LED1關閉表示連接成功
    Serial.println("LED1 關閉 (WiFi連接成功)");
    setLED1(statusLED.off_color);

    // 📄 顯示連接詳情
    Serial.print("IP地址: ");
    IPAddress ip = WiFi.localIP();
    Serial.print(ip[0]); Serial.print(".");
    Serial.print(ip[1]); Serial.print(".");
    Serial.print(ip[2]); Serial.print(".");
    Serial.println(ip[3]);
    Serial.print("信號強度: ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");

    return true;
}

// 🔧 批次繼電器狀態傳遞 (因為回調函數參數限制，使用全域變數)
uint8_t batchRelayStates = 0;

// 📥 繼電器控制回調函數 (事件驅動 - 收到PING命令時立即觸發)
void onRelayControl(uint8_t relay, bool state) {
    // 檢查設備類型，只有繼電器控制器才處理
    if (!enableRelayControl) {
        Serial.println("警告: 當前設備 (" + currentModel + ") 不支援繼電器控制");
        return;
    }


    // 🔧 處理批次更新 (relay=0 表示批次模式)
    if (relay == 0) {
        uint8_t relayStates = batchRelayStates;  // 從全域變數讀取狀態

        Serial.print("🔧 批次繼電器控制 - 狀態: 0x");
        Serial.print(relayStates, HEX);
        Serial.print(" (");
        Serial.print(relayStates, BIN);
        Serial.println(")");

        // 批次設定所有繼電器
        for (int i = 0; i < 4; i++) {
            bool relayState = (relayStates & (1 << i)) != 0;

            Serial.print("  設定Relay");
            Serial.print(i + 1);
            Serial.print(": ");
            Serial.print(relayState ? "開" : "關");

            if (relayController != nullptr && relayController->writeCoil(i, relayState)) {
                Serial.println(" ✅");
                // 更新本地狀態記錄
                switch(i) {
                    case 0: localRelay1 = relayState; break;
                    case 1: localRelay2 = relayState; break;
                    case 2: localRelay3 = relayState; break;
                    case 3: localRelay4 = relayState; break;
                }
            } else {
                Serial.println(" ❌");
            }

            delay(20);  // 優化延遲：從50ms減少到20ms，提升批次控制效能
        }

        // 📊 批次完成後讀取並顯示最終狀態
        if (relayController != nullptr && relayController->readCoils(0, 4)) {
            Serial.println("📊 批次更新後 ModbusRTU 繼電器狀態:");
            for (int i = 0; i < 4; i++) {
                Serial.print("  Relay");
                Serial.print(i + 1);
                Serial.print(": ");
                Serial.println(relayController->getCoilState(i) ? "開啟" : "關閉");
            }
        }

        return;
    }

    // 🔹 單一繼電器控制 (原有邏輯)
    Serial.print("繼電器控制 - Relay");
    Serial.print(relay);
    Serial.print(": ");
    Serial.println(state ? "開" : "關");

    // 📡 ModbusRTU 繼電器控制
    if (relay >= 1 && relay <= 4 && relayController != nullptr) {
        uint8_t coil_addr = relay - 1;  // 轉換為0-3的線圈地址

        if (relayController->writeCoil(coil_addr, state)) {
            Serial.print("✅ ModbusRTU 繼電器");
            Serial.print(relay);
            Serial.println(state ? "開啟成功" : "關閉成功");

            // 更新本地狀態記錄
            switch(relay) {
                case 1: localRelay1 = state; break;
                case 2: localRelay2 = state; break;
                case 3: localRelay3 = state; break;
                case 4: localRelay4 = state; break;
            }

            // 📊 顯示當前所有繼電器狀態
            if (relayController->readCoils(0, 4)) {
                Serial.println("📊 ModbusRTU 繼電器狀態:");
                for (int i = 0; i < 4; i++) {
                    Serial.print("  Relay");
                    Serial.print(i + 1);
                    Serial.print(": ");
                    Serial.println(relayController->getCoilState(i) ? "開" : "關");
                }
            }
        } else {
            Serial.print("❌ ModbusRTU 繼電器");
            Serial.print(relay);
            Serial.println(" 控制失敗");
        }
    } else {
        Serial.println("❌ 無效的繼電器控制請求");
    }

    // 📤 狀態發布機制說明 (基於原始ESP32設計分析)
    // 原始ESP32設計中繼電器狀態發布有兩種途徑：
    // 1. 定期發布: 每60秒自動發布到 _channel_ (CSV格式)
    // 2. 查詢回應: PING查詢時回應到 PONG (JSON格式)
    // 注意: SYSEX控制指令執行後不主動發布，由定期機制處理
    Serial.println("繼電器狀態管理 (" + currentModel + ") - 定期發布模式");
}

// 一般訊息回調函數
void onMessage(String topic, String message) {
    Serial.print("收到訊息 - Topic: ");
    Serial.print(topic);
    Serial.print(", 內容: ");
    Serial.println(message);

    // 可以在這裡處理JSON格式的控制命令
    // 例如: {"relay1": true, "relay2": false}
}

// 📊 感測器數據回調 (給 ModbusClient 使用)
bool getSensorData(SensorData& data) {
    // 🚦 系統未準備好時不發布數據
    if (!systemReadyForPublishing) {
        if (DEBUG_MODE) {
            Serial.println("⏳ 系統尚未準備好發布數據 (等待 RTC 同步完成)");
        }
        data.valid = false;
        return false;
    }

    if (deviceType == ENV_SENSOR) {
        // 📡 從真正的 ModbusRTU M605 環境感測器讀取數據
        if (envSensor != nullptr && envSensor->readSensorData()) {
            // 成功讀取 - 追蹤連線恢復
            if (lastSensorStatus == false) {
                // 從斷線狀態恢復
                Serial.println("✅ ========== 感測器恢復連線 ==========");
                Serial.println("✅ M605 感測器重新上線！");
                Serial.print("   恢復時間: ");
                Serial.println(millis() / 1000);
                Serial.print("   離線時長: ");
                Serial.print(sensorFailCount);
                Serial.println(" 次嘗試");
                Serial.println("✅ =====================================");
                lastSensorStatus = true;
                sensorFailCount = 0;
            }

            // MQTT 訊息次序: {溫度},{濕度},{光度},{氣壓}
            data.value1 = envSensor->getTemperature();  // 溫度
            data.value2 = envSensor->getHumidity();     // 濕度
            data.value3 = envSensor->getCO2();          // 光度 (暫存在CO2欄位)
            data.value4 = envSensor->getPressure();     // 氣壓 (kPa)
            data.valid = true;
            data.timestamp = rtc.getUnixTimestamp();    // 使用真正的 Unix timestamp
            return true;
        } else {
            // ModbusRTU 讀取失敗，不提供任何數據
            data.value1 = 0;  // 無數據
            data.value2 = 0;  // 無數據
            data.value3 = 0;  // 無數據
            data.value4 = 0;  // 無數據
            data.valid = false;  // 標記為無效數據
            data.timestamp = rtc.getUnixTimestamp();

            // 追蹤感測器狀態變化
            sensorFailCount++;
            if (lastSensorStatus == true) {
                // 第一次偵測到斷線
                Serial.println("⚠️ ========== 感測器斷線警報 ==========");
                Serial.println("❌ M605 感測器失去連線！");
                Serial.print("   時間: ");
                Serial.println(millis() / 1000);
                Serial.println("   狀態: ModbusRTU 無回應");
                Serial.println("⚠️ =====================================");
                lastSensorStatus = false;
            } else if (sensorFailCount % 10 == 0) {
                // 每10次失敗提醒一次
                Serial.print("⚠️  感測器持續離線 (");
                Serial.print(sensorFailCount);
                Serial.println(" 次失敗)");
            }

            return false;
        }
    } else if (deviceType == RELAY_CONTROLLER) {
        // 📡 從真正的 ModbusRTU 繼電器讀取狀態
        if (relayController != nullptr && relayController->readCoils(0, 4) && relayController->isDataValid()) {
            data.value1 = relayController->getCoilState(0) ? 1 : 0;  // 繼電器1
            data.value2 = relayController->getCoilState(1) ? 1 : 0;  // 繼電器2
            data.value3 = relayController->getCoilState(2) ? 1 : 0;  // 繼電器3
            data.value4 = relayController->getCoilState(3) ? 1 : 0;  // 繼電器4
            data.valid = true;
            data.timestamp = rtc.getUnixTimestamp();    // 使用真正的 Unix timestamp
            return true;
        } else {
            // ModbusRTU 讀取失敗，使用本地狀態作為備用
            data.value1 = localRelay1 ? 1 : 0;
            data.value2 = localRelay2 ? 1 : 0;
            data.value3 = localRelay3 ? 1 : 0;
            data.value4 = localRelay4 ? 1 : 0;
            data.valid = false;  // 標記為無效數據
            data.timestamp = rtc.getUnixTimestamp();
            return false;
        }
    }
    return false;
}

// 🎯 MQTT連接成功回調函數 (觸發快速發布使用 RTC 時間)
void onMQTTConnected() {
    // 🟢 LED2關閉表示MQTT連接成功
    Serial.println("LED2 關閉 (MQTT連接成功)");
    setLED2(statusLED.off_color);

    if (enableSensorPublishing) {
        Serial.println("MQTT連接成功 - 預約 5 秒後發布第一筆資料 (使用 RTC 時間戳記)");

        // 📅 透過 ModbusClient 預約 5 秒後發布，確保使用 RTC 時間戳記
        modbus.scheduleNextPublish(5000); // 5秒後觸發第一次 ModbusClient 發布
    }

    Serial.println("MQTT重連流程完成，恢復正常運作");
}

void setup() {
    Serial.begin(SERIAL_BAUDRATE);
    delay(2000);

    Serial.println("==========================");
    Serial.println("MQTT客戶端測試程式啟動");
    Serial.println("==========================");

    // 🎯 設備類型自動配置 (基於 DEVICE_MODEL)
    setupDeviceConfig();

    // 📡 根據設備類型初始化對應的 ModbusRTU 硬體
    if (enableRelayControl) {
        Serial.println("🔧 M804 模式 - 初始化繼電器控制...");

        // 動態建立 M804 繼電器控制物件
        relayController = new Relay(modbusAddr);  // 使用配置的地址 (0x01)
        if (relayController == nullptr) {
            Serial.println("❌ 記憶體分配失敗：無法建立繼電器控制物件");
            while(1) { delay(1000); } // 停止程式
        }
        relayController->begin();
        relayController->enableDebug(DEBUG_MODE);

        // 讀取並同步初始繼電器狀態
        if (relayController->readCoils(0, 4)) {
            Serial.println("✅ M804 ModbusRTU 繼電器初始化成功");
            relayController->printStatus();

            // 🔄 同步本地狀態與硬體狀態 (不強制改變硬體)
            localRelay1 = relayController->getCoilState(0);
            localRelay2 = relayController->getCoilState(1);
            localRelay3 = relayController->getCoilState(2);
            localRelay4 = relayController->getCoilState(3);

            Serial.println("📊 本地狀態已同步硬體狀態");
        } else {
            Serial.println("⚠️  M804 ModbusRTU 繼電器讀取失敗 (設備可能未連接)");
            Serial.println("使用預設關閉狀態");

            // ModbusRTU 失敗時使用預設關閉狀態
            localRelay1 = false;
            localRelay2 = false;
            localRelay3 = false;
            localRelay4 = false;
        }

        // M804 使用純 ModbusRTU 控制，無 GPIO 繼電器

    } else if (enableSensorPublishing) {
        Serial.println("🌡️ M605 模式 - 初始化環境感測器...");

        // 建立 M605 環境感測器控制物件
        envSensor = new Env4in1(modbusAddr);  // 使用配置的地址 (0x06)
        if (envSensor == nullptr) {
            Serial.println("❌ 記憶體分配失敗：無法建立環境感測器控制物件");
            while(1) { delay(1000); } // 停止程式
        }
        envSensor->begin();
        envSensor->enableDebug(DEBUG_MODE);

        // 測試感測器通訊 (嘗試3次)
        bool sensorDetected = false;
        for (int i = 0; i < 3; i++) {
            Serial.print("嘗試連接感測器 (");
            Serial.print(i + 1);
            Serial.println("/3)...");

            if (envSensor->readSensorData()) {
                sensorDetected = true;
                Serial.println("✅ M605 ModbusRTU 環境感測器偵測成功！");
                envSensor->printData();
                break;
            }
            delay(1000);
        }

        if (!sensorDetected) {
            Serial.println("❌ M605 ModbusRTU 環境感測器未偵測到！");
            Serial.println("⚠️  請檢查：");
            Serial.println("    1. 感測器是否已連接到 RS485 匯流排");
            Serial.println("    2. Modbus 地址是否正確 (預期: 0x06)");
            Serial.println("    3. RS485 線路是否正確 (A+/B-)");
            Serial.println("    系統將繼續運作但不會有實際數據");

            // 可選：如果感測器是必要的，可以停止執行
            // while(1) { delay(1000); }
        }

    } else {
        Serial.println("❌ 錯誤: 無效的設備配置");
    }

    // 🕐 初始化 RTC 時間模組
    Serial.println("\n🕐 初始化 RTC 時間模組...");
    if (rtc.begin()) {
        Serial.println("✅ RTC 初始化成功");
        Serial.print("當前時間: ");
        Serial.println(rtc.getFormattedTime());
    } else {
        Serial.println("❌ RTC 初始化失敗");
        // RTC 失敗不影響主要功能，繼續執行
    }

    // 🌈 初始化狀態LED
    Serial.println("\n🌈 初始化狀態LED...");
    statusLED.begin();

    // 初始化LED狀態變數
    current_led1_color = statusLED.off_color;  // LED1 (WiFi) 初始熄滅
    current_led2_color = statusLED.off_color;  // LED2 (MQTT) 初始熄滅
    updateLEDStatus();  // 應用初始狀態

    Serial.println("✅ 狀態LED初始化完成");

    // 連接WiFi - 使用我們自己的函數 (包含LED控制)
    Serial.println("\n📶 連接WiFi...");
    if (smartiot_wifi_connect()) {
        Serial.println("✅ WiFi連接成功");

        // WiFi 連接成功後進行時間同步
        Serial.println("\n🕐 執行 NTP 時間同步...");
        if (timeSync.forceSyncTime()) {
            Serial.println("✅ NTP 時間同步成功");
            Serial.print("同步後時間: ");
            Serial.println(rtc.getFormattedTime());

            // 🚦 時間同步完成，允許其他模組開始發布數據
            systemReadyForPublishing = true;
            Serial.println("🚦 系統準備完成 - 允許數據發布 (使用 RTC 時間戳記)");
        } else {
            Serial.println("⚠️  NTP 時間同步失敗，使用 RTC 時間");

            // 即使 NTP 同步失敗，也允許發布 (使用 RTC 原有時間)
            systemReadyForPublishing = true;
            Serial.println("🚦 系統準備完成 - 允許數據發布 (使用 RTC 預設時間)");
        }
    } else {
        Serial.println("❌ WiFi連接失敗");
        while(1) {
            delay(1000);
        }
    }

    // 初始化MQTT
    Serial.println("初始化MQTT客戶端...");
    mqtt.enableDebug(DEBUG_MODE);  // 除錯模式
    mqtt.setDeviceSSID(DEVICE_SSID);  // 設定DeviceSSID
    mqtt.setRelayCallback(onRelayControl);
    mqtt.setMessageCallback(onMessage);
    mqtt.setConnectionCallback(onMQTTConnected);  // 🎯 設定連接成功回調

    // 🕐 設定 RTC 參考，讓 MQTT 可以使用真正的時間戳記
    mqtt.setRTC(&rtc);
    Serial.println("✅ 已將 RTC 參考設定給 MQTT 物件");

    // 🔗 設定硬體參考，讓 MQTT 可以直接讀取硬體狀態
    if (DEVICE_MODEL == "M804") {
        mqtt.setRelayHardware(relayController);
        Serial.println("✅ 已將 ModbusRTU 硬體參考設定給 MQTT 物件");
    }

    // 設定模式和連接
    MQTTMode mode = USE_TEST_MODE ? MODE_TEST : MODE_PRODUCTION;

    // 🔴 MQTT連接前先亮LED2 (紅色急閃狀態)
    if (WiFi.status() == WL_CONNECTED && !mqtt.connected()) {
        Serial.println("LED2 亮起 (MQTT連接中...)");
        setLED2(statusLED.mqtt_color);  // 紅色
    }

    if (mqtt.begin(mode)) {
        Serial.println("MQTT連接成功");
        mqtt.printStatus();
    } else {
        Serial.println("MQTT連接失敗");
    }

    // 設定自動發布間隔
    mqtt.setPublishInterval(SENSOR_PUBLISH_INTERVAL);
    mqtt.setReconnectInterval(MQTT_RECONNECT_INTERVAL);

    // 🎯 修正連發問題：初始化定時器，避免 loop() 中立即觸發第二次發布
    lastSensorPublish = millis();
    lastStatusDisplay = millis();
    lastTimeSync = millis();

    // 初始化 ModbusClient
    modbus.enableDebug(DEBUG_MODE);

    // 基於原始ESP32設計：M605和M804都需要定時發佈狀態到_channel_
    if (DEVICE_MODEL == "M605") {
        modbus.setPublishInterval(SENSOR_PUBLISH_INTERVAL);  // 感測器60秒定時發佈
        Serial.println("✅ M605感測器模式：60秒定時發佈環境資料");
    } else if (DEVICE_MODEL == "M804") {
        modbus.setPublishInterval(SENSOR_PUBLISH_INTERVAL);  // 繼電器也要60秒定時發佈
        Serial.println("✅ M804繼電器模式：60秒定時發佈繼電器狀態 (符合原始ESP32設計)");
    }

    // 📡 設定感測器讀取回調 (使用真正的 ModbusRTU)
    modbus.setSensorCallback(getSensorData);

    // 初始化 ModbusClient 並連接到 MQTT
    if (modbus.begin(mqtt.getMqttClient())) {
        Serial.println("✅ ModbusClient 初始化成功");
    } else {
        Serial.println("❌ ModbusClient 初始化失敗");
    }

    Serial.println("系統初始化完成");
    Serial.println("==========================");
}

void loop() {
    // 檢查WiFi連接
    if (!wifi.isConnected()) {
        Serial.println("WiFi斷線，嘗試重連...");
        wifi.reconnect();
        delay(5000);
        return;
    }

    // 🌈 MQTT連接狀態監控 (重連時亮LED2)
    static bool lastMqttConnected = true;  // 假設初始連接成功
    bool currentMqttConnected = mqtt.connected();

    if (lastMqttConnected && !currentMqttConnected) {
        // 剛斷線，準備重連時亮燈
        Serial.println("LED2 亮起 (MQTT重新連接中...)");
        setLED2(statusLED.mqtt_color);  // 紅色
    }
    lastMqttConnected = currentMqttConnected;

    // MQTT主循環
    mqtt.loop();

    // 📡 ModbusClient 主循環 (處理自動發布)
    modbus.loop();

    // ⏰ 根據設備類型執行相應功能
    unsigned long now = millis();

    // 🕐 定期時間同步 (每24小時同步一次)
    if (now - lastTimeSync > 24 * 60 * 60 * 1000UL) {  // 24小時 = 86400000ms
        if (wifi.isConnected()) {
            Serial.println("\n🕐 執行定期時間同步...");
            if (timeSync.syncTime()) {
                Serial.println("✅ 定期時間同步成功");
                Serial.print("同步時間: ");
                Serial.println(rtc.getFormattedTime());
            } else {
                Serial.println("⚠️  定期時間同步失敗");
            }
        }
        lastTimeSync = now;
    }

    // 📡 所有定期發布都由 ModbusClient 負責 (使用 RTC 時間戳記)
    // 這樣可以確保：
    // 1. 使用真正的 ModbusRTU 感測器資料 (不是模擬資料)
    // 2. 使用 RTC Unix timestamp (不是 millis())
    // 3. 避免雙重發布

    /*
    // ❌ 已停用：避免與 ModbusClient 雙重發布
    if (enableSensorPublishing && (now - lastSensorPublish > SENSOR_PUBLISH_INTERVAL)) {
        lastSensorPublish = now;
        // ... 模擬資料發布邏輯 (已停用)
    }
    */

    // ✅ 正確: 定期顯示系統狀態 (僅Serial輸出，不發布MQTT)
    if (now - lastStatusDisplay > STATUS_DISPLAY_INTERVAL) {
        lastStatusDisplay = now;
        Serial.println("---系統狀態---");
        Serial.print("設備型號: ");
        Serial.print(currentModel);
        Serial.print(" (");
        Serial.print(deviceType == ENV_SENSOR ? "環境感測器" : "繼電器控制器");
        Serial.println(")");
        Serial.print("WiFi: ");
        Serial.print(wifi.isConnected() ? "已連接" : "未連接");
        Serial.print(" (");
        Serial.print(wifi.getSignalStrength());
        Serial.println(" dBm)");
        Serial.print("MQTT: ");
        Serial.println(mqtt.connected() ? "已連接" : "未連接");

        // 只有繼電器控制器才顯示繼電器狀態
        if (enableRelayControl) {
            // 📡 優先顯示 ModbusRTU 狀態，失敗時顯示本地狀態
            if (relayController != nullptr && relayController->readCoils(0, 4) && relayController->isDataValid()) {
                Serial.print("繼電器(ModbusRTU): ");
                Serial.print(relayController->getCoilState(0) ? "1" : "0");
                Serial.print(relayController->getCoilState(1) ? "1" : "0");
                Serial.print(relayController->getCoilState(2) ? "1" : "0");
                Serial.println(relayController->getCoilState(3) ? "1" : "0");
            } else {
                Serial.print("繼電器(本地記錄): ");
                Serial.print(localRelay1 ? "1" : "0");
                Serial.print(localRelay2 ? "1" : "0");
                Serial.print(localRelay3 ? "1" : "0");
                Serial.println(localRelay4 ? "1" : "0");
            }
        } else {
            Serial.println("模式: 感測器資料發布");
        }
        Serial.println("--------------");

        // 注意: 這裡只是Serial輸出狀態，用於除錯
        // 實際MQTT發布由ModbusClient的定期機制處理
    }

    delay(100);
}

/*
 * 測試說明 - 正確的發布時機實作：
 *
 * 1. 環境感測器資料上傳 ⏰ 定時發布 (唯一的定時發布)
 *    - 每60秒自動發布一次模擬的環境資料 (可透過SENSOR_PUBLISH_INTERVAL調整)
 *    - 資料格式: "MyFarmDevice 25.5,65.0,500,1013.25,0,INFO,M605,1,1694764800"
 *    - Topic: "_channel_" (通用頻道，所有設備共用)
 *
 * 2. 繼電器控制 📥 事件驅動 (收到命令時立即處理)
 *    - 接收SYSEX格式的控制命令
 *    - Topic: {deviceID}/PING
 *    - 格式: [0xF0][類型][命令][繼電器狀態][0xF7]
 *    - 收到命令後立即回報狀態到 {deviceID}/STATUS (JSON格式)
 *    - 定期發布狀態到 _channel_ (CSV格式，60秒間隔)
 *
 * 3. 設備狀態管理 📡 連接事件驅動
 *    - 上線時: 發布"OK"到 {deviceID}/STATUS (Retain=true)
 *    - 離線時: Last Will自動發布""到 {deviceID}/STATUS
 *    - 定期發布狀態到 _channel_ (遵循原始ESP32設計)
 *
 * 4. 模式切換
 *    - 修改 USE_TEST_MODE 變數
 *    - true = 使用 test.mosquitto.org (公開測試伺服器)
 *    - false = 使用 mqtt.kiaofarming.com (正式伺服器)
 *
 * 5. MQTT測試工具
 *    - 可使用 MQTT Explorer 或 MQTT.fx 監看訊息
 *    - 訂閱 "_channel_" 查看感測器資料 (CSV格式，每60秒一次)
 *    - 訂閱 {deviceID}/# 查看設備特定訊息 (事件驅動)
 *
 * 6. 重要: 系統狀態顯示 vs MQTT發布的差異
 *    - Serial輸出的"系統狀態": 每10秒顯示 (僅供除錯，不發布MQTT)
 *    - MQTT STATUS發布: 只在連接/斷線時發布 (遵循原系統協定)
 *
 * 5. 繼電器測試命令範例
 *    - 開啟繼電器1: [0xF0, 0x10, 0x0F, 0x01, 0xF7]
 *    - 開啟繼電器1和3: [0xF0, 0x10, 0x0F, 0x05, 0xF7]
 *    - 關閉所有: [0xF0, 0x10, 0x0F, 0x00, 0xF7]
 *
 * 6. 實際資料格式範例 (常數區域可設定)
 *    感測器資料 (Topic: _channel_):
 *    "MyFarmDevice 23.5,67.2,850,1014.75,0,INFO,M605,123,1694764800"
 *
 *    繼電器狀態JSON (Topic: RTL8720DN_001/STATUS):
 *    {"device":"RTL8720DN_001","timestamp":1694764800,"relays":{"relay1":true,"relay2":false,"relay3":false,"relay4":true}}
 *
 *    繼電器狀態CSV (Topic: _channel_):
 *    "MyFarmDevice 0F,0,0,0,INFO,M804,456,1694764800"
 *
 * 7. 重要修正：DeviceID 和 DeviceSSID 是兩個獨立的客製化常數
 *    - DEVICE_ID: MQTT路徑識別 (如 RTL8720DN_001/PING)
 *    - DEVICE_SSID: 資料內容識別 (如 CSV中的 MyFarmDevice)
 *    - 兩者完全獨立，客戶可自由指定不同的值
 */