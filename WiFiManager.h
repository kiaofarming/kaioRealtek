#ifndef WIFIMANAGER_H
#define WIFIMANAGER_H

#include <WiFi.h>
#include <Arduino.h>

// WiFi 管理模組 - Arduino 標準版本
// 基於標準 Arduino WiFi 庫的簡潔實作

class WiFiManager {
private:
    String ssid;
    String password;
    unsigned long timeout_ms;

public:
    WiFiManager(const String& wifi_ssid, const String& wifi_password);

    // 核心功能
    bool connect();
    void disconnect();
    bool isConnected();
    bool reconnect();

    // 狀態資訊
    String getSSID();
    String getIP();
    int getSignalStrength();
    wl_status_t getStatus();
    String getStatusText();

    // 設定
    void setTimeout(unsigned long timeout);

    // 調試
    void printStatus();
    void printConnectionDetails();
};

#endif