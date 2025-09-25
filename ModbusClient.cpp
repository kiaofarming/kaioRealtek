#include "ModbusClient.h"

ModbusClient::ModbusClient(String device_id, String device_ssid, DeviceModel model_type) {
    deviceID = device_id;
    deviceSSID = device_ssid;
    model = model_type;

    // 設定預設值
    lastPublishTime = 0;
    publishInterval = POLLING_SEC * 1000;  // 轉換為毫秒
    sportMode = false;
    serialNumber = 1;
    debug_enabled = false;

    // 初始化回調
    sensorCallback = nullptr;
    mqttClient = nullptr;
}

bool ModbusClient::begin(PubSubClient* mqtt_client) {
    if (mqtt_client == nullptr) {
        return false;
    }

    mqttClient = mqtt_client;

    if (debug_enabled) {
        Serial.println("ModbusClient 初始化完成");
        Serial.print("設備ID: ");
        Serial.println(deviceID);
        Serial.print("設備SSID: ");
        Serial.println(deviceSSID);
        Serial.print("型號: ");
        Serial.println(getModelString());
        Serial.print("發佈間隔: ");
        Serial.print(publishInterval / 1000);
        Serial.println(" 秒");
    }

    return true;
}

void ModbusClient::setSensorCallback(bool (*callback)(SensorData& data)) {
    sensorCallback = callback;
}

void ModbusClient::setSportMode(bool enable) {
    sportMode = enable;
    publishInterval = (enable ? SPORT_POLLING : POLLING_SEC) * 1000;

    if (debug_enabled) {
        Serial.print("運動模式: ");
        Serial.println(enable ? "啟用" : "停用");
        Serial.print("新發佈間隔: ");
        Serial.print(publishInterval / 1000);
        Serial.println(" 秒");
    }
}

void ModbusClient::setPublishInterval(unsigned long interval_ms) {
    publishInterval = interval_ms;
}

void ModbusClient::enableDebug(bool enable) {
    debug_enabled = enable;
}

String ModbusClient::getModelString() {
    switch (model) {
        case MODEL_M605:
            return "M605";
        case MODEL_M804:
            return "M804";
        default:
            return "M000";
    }
}

String ModbusClient::buildChannelMessage(const SensorData& data) {
    // 構建 _channel_ 格式: {SSID} {value1},{value2},{value3},{value4},info,M{model},{serial},{timestamp}
    String message = deviceSSID + " ";

    // 根據設備型號格式化數據
    if (model == MODEL_M605) {
        // M605: 環境感測器 - 浮點數格式
        message += String(data.value1, 1) + ",";  // 溫度
        message += String(data.value2, 1) + ",";  // 濕度
        message += String(data.value3, 2) + ","; // 壓力
        message += String(data.value4, 0);       // 照度
    } else if (model == MODEL_M804) {
        // M804: 繼電器 - 整數格式 (0/1)
        message += String((int)data.value1) + ",";
        message += String((int)data.value2) + ",";
        message += String((int)data.value3) + ",";
        message += String((int)data.value4);
    }

    // 加入設備資訊
    message += ",info," + getModelString() + ",";
    message += String(serialNumber++) + ",";
    message += String(data.timestamp);

    return message;
}

bool ModbusClient::publishSensorData() {
    if (mqttClient == nullptr || !mqttClient->connected()) {
        return false;
    }

    // 使用回調獲取感測器數據
    SensorData data;
    if (sensorCallback && sensorCallback(data)) {
        return publishSensorData(data);
    }

    return false;
}

bool ModbusClient::publishSensorData(const SensorData& data) {
    if (mqttClient == nullptr || !mqttClient->connected()) {
        return false;
    }

    if (!data.valid) {
        if (debug_enabled) {
            Serial.println("感測器數據無效，跳過發佈");
        }
        return false;
    }

    // 構建 _channel_ 訊息
    String channelMessage = buildChannelMessage(data);

    // 發佈到 _channel_
    bool result = mqttClient->publish("_channel_", channelMessage.c_str());

    if (result) {
        lastPublishTime = millis();

        if (debug_enabled) {
            Serial.println("感測器數據發佈成功:");
            Serial.println(channelMessage);
        }
    } else {
        if (debug_enabled) {
            Serial.println("感測器數據發佈失敗");
        }
    }

    return result;
}

void ModbusClient::loop() {
    unsigned long currentTime = millis();

    // 檢查是否需要發佈數據 (publishInterval = 0 表示不定時發佈)
    if (publishInterval > 0 && currentTime - lastPublishTime >= publishInterval) {
        if (mqttClient && mqttClient->connected()) {
            publishSensorData();
        } else {
            if (debug_enabled) {
                Serial.println("MQTT未連接，跳過數據發佈");
            }
        }
    }
}

void ModbusClient::scheduleNextPublish(unsigned long delay_ms) {
    // 設定 lastPublishTime，使得下次 loop() 檢查時會在 delay_ms 後觸發發布
    lastPublishTime = millis() - (publishInterval - delay_ms);

    if (debug_enabled) {
        Serial.print("📅 預約下次發布: ");
        Serial.print(delay_ms);
        Serial.println(" 毫秒後");
    }
}