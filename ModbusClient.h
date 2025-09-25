#ifndef MODBUS_CLIENT_H
#define MODBUS_CLIENT_H

#include <Arduino.h>
#include <PubSubClient.h>

// 發佈間隔常數 (基於 modbus.c 分析)
#define POLLING_SEC        60    // 一般模式: 60秒
#define SPORT_POLLING      10    // 運動模式: 10秒 (測試用途)

// 支援設備型號
enum DeviceModel {
    MODEL_M605,  // 環境五合一感測器
    MODEL_M804   // 四路繼電器
};

// 感測器數據結構
struct SensorData {
    float value1;  // 溫度 或 繼電器1狀態
    float value2;  // 濕度 或 繼電器2狀態
    float value3;  // 壓力 或 繼電器3狀態
    float value4;  // 照度 或 繼電器4狀態
    bool valid;
    unsigned long timestamp;
};

class ModbusClient {
private:
    PubSubClient* mqttClient;

    // 設備資訊
    String deviceID;
    String deviceSSID;
    DeviceModel model;

    // 發佈設定
    unsigned long lastPublishTime;
    unsigned long publishInterval;
    bool sportMode;

    // 序號管理
    unsigned long serialNumber;

    // 回調函數
    bool (*sensorCallback)(SensorData& data);  // 感測器讀取回調

    // 私有方法
    String buildChannelMessage(const SensorData& data);
    String getModelString();

public:
    ModbusClient(String device_id, String device_ssid, DeviceModel model_type);

    // 初始化
    bool begin(PubSubClient* mqtt_client);

    // 設定方法
    void setSensorCallback(bool (*callback)(SensorData& data));
    void setSportMode(bool enable);
    void setPublishInterval(unsigned long interval_ms);

    // 主動發佈
    bool publishSensorData();
    bool publishSensorData(const SensorData& data);

    // 維護方法
    void loop();

    // 觸發方法
    void scheduleNextPublish(unsigned long delay_ms = 5000);  // 設定下次發布延遲

    // 狀態查詢
    unsigned long getLastPublishTime() { return lastPublishTime; }
    unsigned long getPublishInterval() { return publishInterval; }
    bool isSportMode() { return sportMode; }
    String getDeviceSSID() { return deviceSSID; }

    // 除錯
    void enableDebug(bool enable);

private:
    bool debug_enabled;
};

#endif // MODBUS_CLIENT_H