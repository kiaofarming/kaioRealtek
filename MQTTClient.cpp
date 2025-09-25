#include "MQTTClient.h"
#include "DS3231.h"  // 包含完整的 DS3231 類別定義
#include "Relay.h"

// RTL8720DN 平台重啟功能 - 使用 Watchdog 重啟
extern "C" {
    void wdt_enable(uint32_t timeout_ms);  // 啟用看門狗
}

// 靜態成員初始化
MQTTClient* MQTTClient::instance = nullptr;

// MQTT伺服器設定
#define MQTT_SERVER_TEST        "test.mosquitto.org";
#define MQTT_SERVER_PRODUCTION  "mqtt.kiaofarming.com";
#define MQTT_PORT               1883;

// SYSEX命令定義 (只支援 ESP 格式)
#define START_SYSEX     0xF0
#define END_SYSEX       0xF7
#define ESP_CMD         0x0E

// ESP 命令類型
#define CMD_SET_RELAY       0x01  // 設定繼電器
#define CMD_SOFT_RESTART    0x03  // 軟重啟
#define CMD_HARD_RESTART    0x04  // 硬重啟

// 設備命令碼
#define CMD_GET_VERSION     0x05
#define CMD_SCAN_WIFI      0x0A
#define CMD_GET_CONFIG     0x0E

// 設備版本 (可配置常數)
#define DEVICE_VERSION     "1.0.0 2025-09-25 RTL8720DN"

MQTTClient::MQTTClient(String device_id) {
    deviceID = device_id;
    deviceSSID = "";  // 必須透過setDeviceSSID()設定
    mqttClient = new PubSubClient(wifiClient);

    // 設定MQTT參數以避免錯誤碼 -4
    mqttClient->setBufferSize(512);      // 增加緩衝區大小
    mqttClient->setKeepAlive(120);       // 🔧 改為120秒，避免60秒超時問題
    mqttClient->setSocketTimeout(15);    // 🔧 改回15秒，給心跳包足夠時間

    // 設定預設值
    currentMode = MODE_TEST;
    isConnected = false;
    lastReconnectAttempt = 0;
    reconnectInterval = 5000;  // 5秒
    lastPublishTime = 0;
    publishInterval = 60000;   // 60秒
    debug_enabled = false;

    // 初始化繼電器狀態
    relayStatus.relay1 = false;
    relayStatus.relay2 = false;
    relayStatus.relay3 = false;
    relayStatus.relay4 = false;
    relayStatus.lastUpdate = 0;

    // 初始化回調
    relayCallback = nullptr;
    messageCallback = nullptr;
    connectionCallback = nullptr;

    // 初始化硬體參考
    relayHardware = nullptr;
    rtcClock = nullptr;

    // 設定靜態實例指標
    instance = this;

    // 設定MQTT回調
    mqttClient->setCallback(mqttCallbackWrapper);
}

MQTTClient::~MQTTClient() {
    disconnect();
    // 注意: PubSubClient 沒有虛擬析構函數，但這裡是安全的
    // 因為我們沒有使用繼承，直接刪除基類指標
    delete mqttClient;
    if (instance == this) {
        instance = nullptr;
    }
}

bool MQTTClient::begin(MQTTMode mode) {
    setMode(mode);
    setupTopics();

    // 設定緩衝區大小
    mqttClient->setBufferSize(512);

    if (debug_enabled) {
        Serial.print("MQTT客戶端初始化 - 設備ID: ");
        Serial.println(deviceID);
        Serial.print("MQTT伺服器: ");
        Serial.print(mqttServer);
        Serial.print(":");
        Serial.println(mqttPort);
    }

    return connect();
}

void MQTTClient::setMode(MQTTMode mode) {
    currentMode = mode;

    if (mode == MODE_TEST) {
        mqttServer = MQTT_SERVER_TEST;
        mqttPort = MQTT_PORT;
    } else {
        mqttServer = MQTT_SERVER_PRODUCTION;
        mqttPort = MQTT_PORT;
    }

    // 設定MQTT伺服器
    mqttClient->setServer(mqttServer.c_str(), mqttPort);

    if (debug_enabled) {
        Serial.print("MQTT模式: ");
        Serial.println(mode == MODE_TEST ? "測試模式" : "正式模式");
        Serial.print("伺服器: ");
        Serial.println(mqttServer);
    }
}

void MQTTClient::setupTopics() {
    topicPing = deviceID + "/PING";
    topicPong = deviceID + "/PONG";
    topicStatus = deviceID + "/STATUS";
    topicSensing = "_channel_";  // 基本規格確認：通用頻道
    topicRelay = deviceID + "/RELAY";
}

bool MQTTClient::connect() {
    if (mqttClient->connected()) {
        return true;
    }

    if (debug_enabled) {
        Serial.print("連接MQTT伺服器: ");
        Serial.println(mqttServer);
    }

    // 使用設備ID + 隨機數作為客戶端ID，避免重複
    String clientId = "RTL8720DN_" + deviceID + "_" + String(random(10000));

    if (debug_enabled) {
        Serial.print("客戶端ID: ");
        Serial.println(clientId);
    }

    if (mqttClient->connect(clientId.c_str())) {
        if (debug_enabled) {
            Serial.println("MQTT連接成功");
        }

        // 訂閱 PING 主題 (單一訂閱模式，參照 mqtt.c)
        mqttClient->subscribe(topicPing.c_str());

        if (debug_enabled) {
            Serial.print("訂閱主題: ");
            Serial.println(topicPing);
        }

        // 發送上線訊息到 STATUS 主題
        String onlineMsg = "{\"device\":\"" + deviceID + "\",\"status\":\"online\"}";
        mqttClient->publish(topicStatus.c_str(), onlineMsg.c_str());

        // 🎯 主動發送版本資訊 (模擬 mqtt.c 的 check_version 行為)
        sendVersionInfo();

        isConnected = true;

        // 🎯 觸發連接成功回調 (用於立即發布感測器資料)
        if (connectionCallback) {
            connectionCallback();
        }

        return true;
    } else {
        if (debug_enabled) {
            Serial.print("MQTT連接失敗，錯誤碼: ");
            Serial.println(mqttClient->state());

            // 詳細錯誤說明
            switch (mqttClient->state()) {
                case -4:
                    Serial.println("錯誤說明: 連接超時");
                    break;
                case -3:
                    Serial.println("錯誤說明: 連接中斷");
                    break;
                case -2:
                    Serial.println("錯誤說明: 網路失敗");
                    break;
                case -1:
                    Serial.println("錯誤說明: 連線中斷");
                    break;
                case 1:
                    Serial.println("錯誤說明: 錯誤的協議版本");
                    break;
                case 2:
                    Serial.println("錯誤說明: 客戶端ID被拒絕");
                    break;
                case 3:
                    Serial.println("錯誤說明: 伺服器無法使用");
                    break;
                case 4:
                    Serial.println("錯誤說明: 錯誤的使用者名稱或密碼");
                    break;
                case 5:
                    Serial.println("錯誤說明: 未授權");
                    break;
            }
        }
        isConnected = false;
        return false;
    }
}

void MQTTClient::disconnect() {
    if (mqttClient->connected()) {
        // 發送離線訊息
        String offlineMsg = "{\"device\":\"" + deviceID + "\",\"status\":\"offline\"}";
        mqttClient->publish(topicStatus.c_str(), offlineMsg.c_str());

        mqttClient->disconnect();
        isConnected = false;

        if (debug_enabled) {
            Serial.println("MQTT已斷開連接");
        }
    }
}

bool MQTTClient::connected() {
    return mqttClient->connected();
}

bool MQTTClient::reconnect() {
    unsigned long now = millis();

    if (now - lastReconnectAttempt > reconnectInterval) {
        lastReconnectAttempt = now;

        if (debug_enabled) {
            Serial.println("嘗試重新連接MQTT...");
        }

        if (connect()) {
            lastReconnectAttempt = 0;
            return true;
        }
    }

    return false;
}

bool MQTTClient::publishEnvData(float temp, float humidity, float pressure, float illuminance) {
    Env4in1Data data;
    data.temperature = temp;
    data.humidity = humidity;
    data.pressure = pressure;
    data.illuminance = illuminance;
    data.valid = true;
    data.timestamp = millis() / 1000;  // 暫時使用系統時間，建議透過 ModbusClient 定期發布使用 RTC

    return publishEnvData(data);
}

bool MQTTClient::publishEnvData(Env4in1Data& data) {
    if (!mqttClient->connected()) {
        return false;
    }

    // 檢查DeviceSSID是否已設定
    if (deviceSSID.length() == 0) {
        if (debug_enabled) {
            Serial.println("錯誤: DeviceSSID未設定，請先呼叫setDeviceSSID()");
        }
        return false;
    }

    lastEnvData = data;
    String csvData = buildEnvDataCSV();

    if (debug_enabled) {
        Serial.print("發布環境資料 (CSV格式): ");
        Serial.println(csvData);
    }

    // 根據基本規格，感測器資料發布到 "_channel_"
    bool result = mqttClient->publish(topicSensing.c_str(), csvData.c_str());

    if (result) {
        lastPublishTime = millis();
    }

    return result;
}

String MQTTClient::buildEnvDataCSV() {
    char csvBuffer[256];

    // 根據basic_specification.md的真實格式
    // 格式: _channel_ {SSID} {溫度},{濕度},{光度},{氣壓},{土濕},INFO,M605,{SN},{timestamp}

    unsigned long currentTime = lastEnvData.timestamp;
    static unsigned long serialNumber = 1;

    // 使用可配置的SSID
    String ssid = deviceSSID;

    // 溫度 (1位小數)
    char tempStr[16];
    snprintf(tempStr, sizeof(tempStr), "%.1f", lastEnvData.temperature);

    // 濕度 (1位小數)
    char humStr[16];
    snprintf(humStr, sizeof(humStr), "%.1f", lastEnvData.humidity);

    // 光照度 (整數)
    char luxStr[16];
    if (lastEnvData.illuminance > 0) {
        snprintf(luxStr, sizeof(luxStr), "%.0f", lastEnvData.illuminance);
    } else {
        strcpy(luxStr, "0");
    }

    // 氣壓 (1位小數)
    char pressStr[16];
    if (lastEnvData.pressure > 0) {
        snprintf(pressStr, sizeof(pressStr), "%.1f", lastEnvData.pressure);
    } else {
        strcpy(pressStr, "0");
    }

    // 土濕度 (暫時設為0，未來可擴展)
    char soilMoistureStr[16] = "0";

    // 建構CSV格式字串 (符合基本規格) - 移除_channel_前綴
    snprintf(csvBuffer, sizeof(csvBuffer),
        "%s %s,%s,%s,%s,%s,INFO,M605,%lu,%lu",
        ssid.c_str(),
        tempStr,      // 溫度
        humStr,       // 濕度
        luxStr,       // 光度
        pressStr,     // 氣壓
        soilMoistureStr, // 土濕
        serialNumber++,
        currentTime
    );

    return String(csvBuffer);
}

bool MQTTClient::publishRelayStatus() {
    if (!mqttClient->connected()) {
        return false;
    }

    String jsonData = buildRelayStatusJSON();

    if (debug_enabled) {
        Serial.print("發布繼電器狀態: ");
        Serial.println(jsonData);
    }

    return mqttClient->publish(topicStatus.c_str(), jsonData.c_str());
}

bool MQTTClient::publishRelayStatus(uint8_t relay, bool state) {
    setRelayState(relay, state);
    return publishRelayStatus();
}

String MQTTClient::buildRelayStatusJSON() {
    JsonDocument doc;

    doc["device"] = deviceID;
    // 使用 RTC 時間戳記，如果 RTC 未設定則回退到 millis()
    if (rtcClock != nullptr) {
        doc["timestamp"] = rtcClock->getUnixTimestamp();
    } else {
        doc["timestamp"] = millis() / 1000;  // 備用方案
    }

    JsonObject relays = doc["relays"].to<JsonObject>();
    relays["relay1"] = relayStatus.relay1;
    relays["relay2"] = relayStatus.relay2;
    relays["relay3"] = relayStatus.relay3;
    relays["relay4"] = relayStatus.relay4;

    String output;
    serializeJson(doc, output);
    return output;
}

String MQTTClient::buildRelayStatusCSV() {
    char csvBuffer[256];

    // 根據basic_specification.md的真實格式
    // 控制器格式: _channel_ {SSID} {繼電器狀態},0,0,0,INFO,M804,{SN},{timestamp}

    // 使用 RTC 時間戳記，如果 RTC 未設定則回退到 millis()
    unsigned long currentTime;
    if (rtcClock != nullptr) {
        currentTime = rtcClock->getUnixTimestamp();
    } else {
        currentTime = millis() / 1000;  // 備用方案
    }
    static unsigned long serialNumber = 1;

    // 使用可配置的SSID
    String ssid = deviceSSID;

    // 建構繼電器狀態字串 (8位元)
    char relayStateStr[16];
    uint8_t relayMask = 0;
    if (relayStatus.relay1) relayMask |= 0x01;
    if (relayStatus.relay2) relayMask |= 0x02;
    if (relayStatus.relay3) relayMask |= 0x04;
    if (relayStatus.relay4) relayMask |= 0x08;

    snprintf(relayStateStr, sizeof(relayStateStr), "%02X", relayMask);

    // 建構CSV格式字串 - 移除_channel_前綴
    snprintf(csvBuffer, sizeof(csvBuffer),
        "%s %s,0,0,0,INFO,M804,%lu,%lu",
        ssid.c_str(),
        relayStateStr,    // 繼電器狀態
        serialNumber++,
        currentTime
    );

    return String(csvBuffer);
}

bool MQTTClient::publishRelayStatusCSV() {
    if (!mqttClient->connected()) {
        return false;
    }

    // 檢查DeviceSSID是否已設定
    if (deviceSSID.length() == 0) {
        if (debug_enabled) {
            Serial.println("錯誤: DeviceSSID未設定，請先呼叫setDeviceSSID()");
        }
        return false;
    }

    String csvData = buildRelayStatusCSV();

    if (debug_enabled) {
        Serial.print("發布繼電器狀態 (CSV格式): ");
        Serial.println(csvData);
    }

    // 根據基本規格，繼電器狀態也發布到 "_channel_"
    bool result = mqttClient->publish(topicSensing.c_str(), csvData.c_str());

    return result;
}

bool MQTTClient::publishRelayStatusToPong() {
    if (mqttClient == nullptr || !mqttClient->connected()) {
        return false;
    }

    if (debug_enabled) {
        Serial.println("🔍 PING查詢：直接從 ModbusRTU 硬體讀取實際狀態...");
    }

    // 直接從 ModbusRTU 硬體讀取狀態，不依賴內存記錄
    if (relayHardware != nullptr) {
        if (relayHardware->readCoils(0, 4)) {
            // 更新到 relayStatus 供建構 JSON 使用
            for (int i = 0; i < 4; i++) {
                bool actualState = relayHardware->getCoilState(i);
                setRelayState(i + 1, actualState);

                if (debug_enabled) {
                    Serial.print("  Relay");
                    Serial.print(i + 1);
                    Serial.print(": ");
                    Serial.println(actualState ? "ON" : "OFF");
                }
            }
        } else {
            if (debug_enabled) {
                Serial.println("❌ 無法讀取 ModbusRTU 硬體狀態，使用內存記錄");
            }
        }
    } else {
        if (debug_enabled) {
            Serial.println("⚠️  硬體參考未設定，使用內存記錄");
        }
    }

    // 建構JSON格式繼電器狀態 (用於PING查詢回應)
    String jsonMessage = buildRelayStatusJSON();

    // 發布到PONG topic (PING查詢的回應)
    bool result = mqttClient->publish(topicPong.c_str(), jsonMessage.c_str());

    if (debug_enabled) {
        Serial.print("PING查詢回應發布到PONG: ");
        Serial.println(result ? "成功" : "失敗");
        Serial.print("Topic: ");
        Serial.println(topicPong);
        Serial.print("內容: ");
        Serial.println(jsonMessage);
    }

    return result;
}

void MQTTClient::setRelayState(uint8_t relay, bool state) {
    switch (relay) {
        case 1:
            relayStatus.relay1 = state;
            break;
        case 2:
            relayStatus.relay2 = state;
            break;
        case 3:
            relayStatus.relay3 = state;
            break;
        case 4:
            relayStatus.relay4 = state;
            break;
    }
    relayStatus.lastUpdate = millis();
}

bool MQTTClient::getRelayState(uint8_t relay) {
    switch (relay) {
        case 1: return relayStatus.relay1;
        case 2: return relayStatus.relay2;
        case 3: return relayStatus.relay3;
        case 4: return relayStatus.relay4;
        default: return false;
    }
}

void MQTTClient::mqttCallbackWrapper(char* topic, byte* payload, unsigned int length) {
    if (instance != nullptr) {
        instance->handleMessage(topic, payload, length);
    }
}

void MQTTClient::handleMessage(char* topic, byte* payload, unsigned int length) {
    String topicStr = String(topic);

    // 單一訂閱模式：只處理 PING 主題 (參照 mqtt.c 行為)
    if (topicStr != topicPing) {
        if (debug_enabled) {
            Serial.print("忽略非PING主題: ");
            Serial.println(topicStr);
        }
        return;
    }

    if (debug_enabled) {
        Serial.print("收到相關MQTT訊息 - Topic: ");
        Serial.print(topicStr);
        Serial.print(", 長度: ");
        Serial.println(length);

        // 顯示原始資料 (前16個位元組)
        Serial.print("原始資料: ");
        for (unsigned int i = 0; i < length && i < 16; i++) {
            Serial.print("0x");
            if (payload[i] < 16) Serial.print("0");
            Serial.print(payload[i], HEX);
            Serial.print(" ");
        }
        Serial.println();
    }

    // 檢查是否為SYSEX格式
    if (isSysexMessage(payload, length)) {
        if (debug_enabled) {
            Serial.println("辨識為SYSEX命令，開始處理...");
        }
        processSysexCommand(payload, length);
    } else {
        if (debug_enabled) {
            Serial.println("一般文字訊息，非SYSEX格式");
        }

        // 處理簡單PING查詢 - 回應當前繼電器狀態
        if (length > 0) {
            char* message = new char[length + 1];
            memcpy(message, payload, length);
            message[length] = '\0';

            // 簡單PING查詢：回應繼電器狀態到PONG
            if (debug_enabled) {
                Serial.print("PING查詢，回應當前狀態到PONG - 訊息: ");
                Serial.println(message);
            }

            // 發布繼電器狀態到PONG (JSON格式)
            publishRelayStatusToPong();

            // 如果有訊息回調，也傳遞過去
            if (messageCallback != nullptr) {
                messageCallback(topicStr, String(message));
            }

            delete[] message;
        }
    }
}

bool MQTTClient::isSysexMessage(byte* payload, unsigned int length) {
    return (length >= 3 && payload[0] == START_SYSEX && payload[length-1] == END_SYSEX);
}

void MQTTClient::processSysexCommand(byte* payload, unsigned int length) {
    if (length < 4) return;

    uint8_t msgType = payload[1];
    uint8_t command = payload[2];

    if (debug_enabled) {
        Serial.print("SYSEX命令 - 類型: 0x");
        Serial.print(msgType, HEX);
        Serial.print(", 命令: 0x");
        Serial.println(command, HEX);
    }

    // 🔍 WEBDUINO修正標記 - 確認程式碼有更新
    Serial.println("🔍 [WEBDUINO修正版本] - 已進入processSysexCommand");

    // 處理 WEBDUINO 格式命令 (0x10)
    if (msgType == 0x10) {
        if (debug_enabled) {
            Serial.println("進入WEBDUINO格式處理");
        }

        // WEBDUINO 繼電器控制命令: [0xF0, 0x10, 0x0F, relay_states, 0xF7]
        if (command == 0x0F && length >= 5) {
            if (debug_enabled) {
                Serial.println("辨識為WEBDUINO繼電器控制命令");
            }
            uint8_t relayStates = payload[3];

            // 解析繼電器狀態位元組 (位元0-3對應繼電器1-4)
            bool relay1State = (relayStates & 0x01) != 0;
            bool relay2State = (relayStates & 0x02) != 0;
            bool relay3State = (relayStates & 0x04) != 0;
            bool relay4State = (relayStates & 0x08) != 0;

            // 設定繼電器狀態
            setRelayState(1, relay1State);
            setRelayState(2, relay2State);
            setRelayState(3, relay3State);
            setRelayState(4, relay4State);

            // 🔧 批次觸發回調 - 傳遞批次狀態資訊
            // 使用全域變數傳遞狀態 (因為回調函數參數限制)
            if (relayCallback != nullptr) {
                // 宣告外部全域變數
                extern uint8_t batchRelayStates;
                batchRelayStates = relayStates;
                relayCallback(0, true);  // relay=0 + state=true 表示批次更新
            }

            // 原始ESP32設計：SYSEX控制後不主動回應狀態，定期發布機制會處理狀態更新

            if (debug_enabled) {
                Serial.print("WEBDUINO繼電器控制 - 狀態: 0x");
                Serial.print(relayStates, HEX);
                Serial.print(" -> R1:");
                Serial.print(relay1State ? "ON" : "OFF");
                Serial.print(" R2:");
                Serial.print(relay2State ? "ON" : "OFF");
                Serial.print(" R3:");
                Serial.print(relay3State ? "ON" : "OFF");
                Serial.print(" R4:");
                Serial.println(relay4State ? "ON" : "OFF");
            }

            return;
        }

        // 其他WEBDUINO命令的基本回應
        byte pongResponse[] = {START_SYSEX, 0x10, command, 0x01, END_SYSEX};
        mqttClient->publish(topicPong.c_str(), pongResponse, sizeof(pongResponse));
        return;
    }

    // 處理ESP命令 (依據mqtt.c:410-427規範)
    if (msgType == ESP_CMD) {
        // 特殊處理：ESP VERSION 命令
        if (command == CMD_GET_VERSION) {
            // ESP 版本回應 - 使用 cmdResponeMQTT 格式
            // 格式: [0xF0, 0x0E, CMD_GET_VERSION, 版本字串..., 0xF7]
            String version = DEVICE_VERSION;
            byte versionResponse[64];
            int len = 0;

            versionResponse[len++] = START_SYSEX;     // 0xF0
            versionResponse[len++] = ESP_CMD;         // 0x0E
            versionResponse[len++] = CMD_GET_VERSION; // 命令碼

            // 加入版本字串
            for (unsigned int i = 0; i < version.length(); i++) {
                versionResponse[len++] = version[i];
            }

            versionResponse[len++] = END_SYSEX;       // 0xF7

            mqttClient->publish(topicPong.c_str(), versionResponse, len);

            if (debug_enabled) {
                Serial.print("ESP版本回應: ");
                Serial.println(version);
            }
            return;
        }

        // 處理重啟命令 (依據mqtt.c第478-483行)
        if (command == CMD_SOFT_RESTART) {
            if (debug_enabled) {
                Serial.println("收到軟重啟命令，3秒後重啟...");
            }

            // 發送確認回應
            byte restartResponse[] = {START_SYSEX, ESP_CMD, CMD_SOFT_RESTART, 0x01, END_SYSEX};
            mqttClient->publish(topicPong.c_str(), restartResponse, sizeof(restartResponse));

            delay(3000);  // 等待回應發送完成
            // RTL8720DN Watchdog 重啟 (100ms 後觸發重啟)
            wdt_enable(100);
            return;
        }

        if (command == CMD_HARD_RESTART) {
            if (debug_enabled) {
                Serial.println("收到硬重啟命令，立即重啟...");
            }

            // 發送確認回應
            byte restartResponse[] = {START_SYSEX, ESP_CMD, CMD_HARD_RESTART, 0x01, END_SYSEX};
            mqttClient->publish(topicPong.c_str(), restartResponse, sizeof(restartResponse));

            delay(1000);   // 短暫等待
            // RTL8720DN Watchdog 重啟 (100ms 後觸發重啟)
            wdt_enable(100);
            return;
        }

        // 基本ESP命令回應 - SYSEX格式到/PONG
        byte pongResponse[] = {START_SYSEX, ESP_CMD, command, 0x01, END_SYSEX};
        mqttClient->publish(topicPong.c_str(), pongResponse, sizeof(pongResponse));

        // 特殊處理：WiFi掃描命令需要額外的JSON回應
        if (command == CMD_SCAN_WIFI) {
            // WiFi掃描回應 - JSON格式到/PONG/WIFI/RSSI (依據mqtt.c:461規範)
            String wifiTopic = deviceID + "/PONG/WIFI/RSSI";
            String jsonResponse = "{\"dev_rssi\":-65,\"wifi_list\":[{\"ssid\":\"Current_WiFi\",\"rssi\":-65}]}";

            mqttClient->publish(wifiTopic.c_str(), jsonResponse.c_str());

            if (debug_enabled) {
                Serial.println("已發送WiFi掃描結果 (JSON格式)");
            }
        }

        if (debug_enabled) {
            Serial.print("已回應ESP命令: 0x");
            Serial.println(command, HEX);
        }
        return; // 重要：避免重複處理
    }

    // 處理繼電器控制命令 (移至 ESP 格式)
    if (msgType == ESP_CMD && command == CMD_SET_RELAY && length >= 5) { // ESP 繼電器命令
        // 解析繼電器控制: [0xF0, 0x0E, 0x01, relay_num, state, 0xF7]
        uint8_t relayNum = payload[3];
        uint8_t state = payload[4];

        if (relayNum >= 1 && relayNum <= 4) {
            setRelayState(relayNum, state == 1);

            // 觸發回調
            if (relayCallback != nullptr) {
                relayCallback(relayNum, state == 1);
            }

            // 原始ESP32設計：SYSEX控制後不主動回應狀態，定期發布機制會處理狀態更新

            if (debug_enabled) {
                Serial.print("繼電器 ");
                Serial.print(relayNum);
                Serial.print(" 設定為: ");
                Serial.println(state == 1 ? "開啟" : "關閉");
            }
        }
        return; // 重要：避免重複處理
    }

    // 未知命令也給基本回應
    byte pongResponse[] = {START_SYSEX, msgType, command, 0x00, END_SYSEX};
    mqttClient->publish(topicPong.c_str(), pongResponse, sizeof(pongResponse));
}

void MQTTClient::sendVersionInfo() {
    // 模擬 mqtt.c 的 responeMQTT(5, getVersion()) 行為
    // 格式: [0xF0, 0x04, 0x10, 0x05, 版本字串..., 0xF7]
    String version = DEVICE_VERSION;
    byte versionResponse[64];
    int len = 0;

    versionResponse[len++] = START_SYSEX;    // 0xF0
    versionResponse[len++] = 0x04;           // WEBDUINO 格式 (mqtt.c用法)
    versionResponse[len++] = 0x10;           // 固定標識
    versionResponse[len++] = 0x05;           // CMD_GET_VERSION

    // 加入版本字串
    for (unsigned int i = 0; i < version.length(); i++) {
        versionResponse[len++] = version[i];
    }

    versionResponse[len++] = END_SYSEX;      // 0xF7

    // 發送到 /PONG (與 mqtt.c 行為一致)
    mqttClient->publish(topicPong.c_str(), versionResponse, len);

    if (debug_enabled) {
        Serial.print("主動發送版本資訊: ");
        Serial.println(version);
    }
}

void MQTTClient::setRelayCallback(void (*callback)(uint8_t relay, bool state)) {
    relayCallback = callback;
}

void MQTTClient::setMessageCallback(void (*callback)(String topic, String message)) {
    messageCallback = callback;
}

void MQTTClient::setConnectionCallback(void (*callback)()) {
    connectionCallback = callback;
}

void MQTTClient::setRelayHardware(class Relay* hardware) {
    relayHardware = hardware;
    if (debug_enabled) {
        Serial.println("✅ 設定 ModbusRTU 硬體參考");
    }
}

void MQTTClient::loop() {
    // 🔍 診斷60秒重連問題 - 詳細觀察訊息
    static unsigned long lastCheckTime = 0;
    static bool lastConnectedState = true;
    unsigned long now = millis();

    // 每10秒輸出一次連接狀態
    if (now - lastCheckTime > 10000) {
        lastCheckTime = now;
        bool currentState = mqttClient->connected();
        int mqttState = mqttClient->state();

        Serial.print("[MQTT診斷] 時間:");
        Serial.print(now / 1000);
        Serial.print("秒, 連接狀態:");
        Serial.print(currentState ? "已連接" : "未連接");
        Serial.print(", 狀態碼:");
        Serial.print(mqttState);
        Serial.print(", 上次發布:");
        Serial.print((now - lastPublishTime) / 1000);
        Serial.println("秒前");
    }

    // 偵測連接狀態變化
    bool currentConnected = mqttClient->connected();
    if (lastConnectedState && !currentConnected) {
        // 剛斷線 - 輸出詳細診斷資訊
        Serial.println("==== MQTT連接中斷 ====");
        Serial.print("斷線時間: ");
        Serial.print(millis() / 1000);
        Serial.println("秒");
        Serial.print("MQTT狀態碼: ");
        Serial.print(mqttClient->state());
        Serial.print(" - ");

        // 解釋狀態碼
        switch(mqttClient->state()) {
            case -4: Serial.println("MQTT_CONNECTION_TIMEOUT"); break;
            case -3: Serial.println("MQTT_CONNECTION_LOST"); break;
            case -2: Serial.println("MQTT_CONNECT_FAILED"); break;
            case -1: Serial.println("MQTT_DISCONNECTED"); break;
            case 0:  Serial.println("MQTT_CONNECTED"); break;
            default: Serial.println("未知狀態"); break;
        }

        Serial.print("上次發布時間: ");
        Serial.print((millis() - lastPublishTime) / 1000);
        Serial.println("秒前");
        Serial.println("準備重連...");
        Serial.println("===================");
    }
    lastConnectedState = currentConnected;

    if (!mqttClient->connected()) {
        reconnect();
    }

    mqttClient->loop();

    // 🔧 保持連接活躍 - 心跳包機制 (暫時註解，因伺服器端有連接時間限制)
    /*
    static unsigned long lastActivityTime = 0;
    unsigned long currentTime = millis();

    // 檢查是否需要發送保活訊息（Keep-Alive = 120秒，我們90秒發一次）
    if (mqttClient->connected() && (currentTime - lastPublishTime > 90000)) {
        // 發送一個輕量的保活訊息到STATUS
        String keepAliveMsg = "{\"device\":\"" + deviceID + "\",\"heartbeat\":1}";
        if (mqttClient->publish(topicStatus.c_str(), keepAliveMsg.c_str())) {
            if (debug_enabled) {
                Serial.println("[MQTT保活] 發送心跳訊息，防止連接超時");
            }
            lastPublishTime = currentTime;  // 更新最後發布時間
        }
    }
    */

    // 定期發布環境資料
    if (publishInterval > 0) {
        unsigned long now = millis();
        if (now - lastPublishTime > publishInterval) {
            // 如果有有效的環境資料，重新發布
            if (lastEnvData.valid) {
                publishEnvData(lastEnvData);
            }
        }
    }
}

void MQTTClient::setPublishInterval(unsigned long interval_ms) {
    publishInterval = interval_ms;
}

void MQTTClient::setReconnectInterval(unsigned long interval_ms) {
    reconnectInterval = interval_ms;
}

void MQTTClient::enableDebug(bool enable) {
    debug_enabled = enable;
}

void MQTTClient::printStatus() {
    Serial.println("=== MQTT客戶端狀態 ===");
    Serial.print("設備ID: ");
    Serial.println(deviceID);
    Serial.print("模式: ");
    Serial.println(currentMode == MODE_TEST ? "測試模式" : "正式模式");
    Serial.print("伺服器: ");
    Serial.print(mqttServer);
    Serial.print(":");
    Serial.println(mqttPort);
    Serial.print("連接狀態: ");
    Serial.println(mqttClient->connected() ? "已連接" : "未連接");
    Serial.print("上次發布: ");
    Serial.print((millis() - lastPublishTime) / 1000);
    Serial.println(" 秒前");
    Serial.print("繼電器狀態: ");
    Serial.print(relayStatus.relay1 ? "1" : "0");
    Serial.print(relayStatus.relay2 ? "1" : "0");
    Serial.print(relayStatus.relay3 ? "1" : "0");
    Serial.println(relayStatus.relay4 ? "1" : "0");
    Serial.println("===================");
}