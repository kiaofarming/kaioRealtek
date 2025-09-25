#ifndef MQTT_CLIENT_H
#define MQTT_CLIENT_H

#include <Arduino.h>
#include <WiFiClient.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>

// 前置宣告
class DS3231;

// MQTT運行模式
enum MQTTMode {
    MODE_TEST,      // 測試模式 (test.mosquitto.org)
    MODE_PRODUCTION // 正式模式 (mqtt.kiaofarming.com)
};

// 環境感測器資料結構
struct Env4in1Data {
    float temperature;  // 溫度
    float humidity;     // 濕度
    float pressure;     // 壓力
    float illuminance;  // 光照度
    bool valid;        // 資料有效性
    unsigned long timestamp;  // 時間戳記 (Unix timestamp)
};

// 繼電器狀態結構
struct RelayStatus {
    bool relay1;
    bool relay2;
    bool relay3;
    bool relay4;
    unsigned long lastUpdate;
};

class MQTTClient {
private:
    WiFiClient wifiClient;
    PubSubClient* mqttClient;

    // 連線設定
    String deviceID;
    String mqttServer;
    int mqttPort;
    MQTTMode currentMode;
    String deviceSSID;  // 可配置的SSID名稱

    // Topic定義
    String topicPing;
    String topicPong;
    String topicStatus;
    String topicSensing;
    String topicRelay;

    // 狀態管理
    bool isConnected;
    unsigned long lastReconnectAttempt;
    unsigned long reconnectInterval;
    unsigned long lastPublishTime;
    unsigned long publishInterval;

    // 資料緩存
    Env4in1Data lastEnvData;
    RelayStatus relayStatus;

    // 回調函數指標
    void (*relayCallback)(uint8_t relay, bool state);
    void (*messageCallback)(String topic, String message);
    void (*connectionCallback)(); // 新增: MQTT連接成功回調

    // 硬體物件參考 (用於直接讀取真實狀態)
    class Relay* relayHardware; // M804模式下的實際硬體參考
    DS3231* rtcClock;           // RTC 時鐘參考 (用於時間戳記)

    // 操作模式
    bool simplifiedMode;  // true: 只訂閱PING (如mqtt.c), false: 多主題模式

    // 私有方法
    void setupTopics();
    bool reconnect();
    void handleMessage(char* topic, byte* payload, unsigned int length);
    String buildEnvDataCSV();
    String buildRelayStatusJSON();
    String buildRelayStatusCSV();  // 新增：建構繼電器CSV格式
    void parseRelayCommand(byte* payload, unsigned int length);
    void sendVersionInfo();  // 新增：主動發送版本資訊

    // SYSEX處理
    bool isSysexMessage(byte* payload, unsigned int length);
    void processSysexCommand(byte* payload, unsigned int length);

public:
    MQTTClient(String device_id);
    ~MQTTClient();

    // 初始化和連接
    bool begin(MQTTMode mode = MODE_TEST);
    bool connect();
    void disconnect();
    bool connected();

    // 模式切換
    void setMode(MQTTMode mode);
    MQTTMode getMode() { return currentMode; }
    String getMQTTServer() { return mqttServer; }

    // 環境感測器資料
    bool publishEnvData(float temp, float humidity, float pressure = 0, float illuminance = 0);
    bool publishEnvData(Env4in1Data& data);

    // 繼電器控制
    bool publishRelayStatus();
    bool publishRelayStatus(uint8_t relay, bool state);
    bool publishRelayStatusCSV();  // 新增：CSV格式繼電器狀態
    bool publishRelayStatusToPong();  // 新增：PING查詢回應到PONG
    void setRelayState(uint8_t relay, bool state);
    bool getRelayState(uint8_t relay);

    // 回調設定
    void setRelayCallback(void (*callback)(uint8_t relay, bool state));
    void setMessageCallback(void (*callback)(String topic, String message));
    void setConnectionCallback(void (*callback)()); // 新增: 設定連接成功回調

    // 硬體物件設定
    void setRelayHardware(class Relay* hardware); // 設定實際硬體參考
    void setRTC(DS3231* rtc) { rtcClock = rtc; }  // 設定 RTC 時鐘參考

    // 維護方法
    void loop();
    void setPublishInterval(unsigned long interval_ms);
    void setReconnectInterval(unsigned long interval_ms);

    // 配置方法
    void setDeviceSSID(String ssid) { deviceSSID = ssid; }
    String getDeviceSSID() { return deviceSSID; }
    void setSimplifiedMode(bool simplified) { simplifiedMode = simplified; }
    bool getSimplifiedMode() { return simplifiedMode; }

    // 除錯方法
    void enableDebug(bool enable);
    void printStatus();
    String getDeviceID() { return deviceID; }
    unsigned long getLastPublishTime() { return lastPublishTime; }

    // 獲取內部 MQTT 客戶端 (用於 ModbusClient 整合)
    PubSubClient* getMqttClient() { return mqttClient; }

private:
    bool debug_enabled;
    static void mqttCallbackWrapper(char* topic, byte* payload, unsigned int length);
    static MQTTClient* instance;
};

#endif // MQTT_CLIENT_H