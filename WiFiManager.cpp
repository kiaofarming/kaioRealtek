#include "WiFiManager.h"

WiFiManager::WiFiManager(const String& wifi_ssid, const String& wifi_password) {
    ssid = wifi_ssid;
    password = wifi_password;
    timeout_ms = 30000;  // 30秒預設超時
}

bool WiFiManager::connect() {
    Serial.print("連接WiFi: ");
    Serial.println(ssid);

    // 開始連接 - RTL8720DN需要非const char*
    char ssid_buf[64];
    char pwd_buf[64];
    ssid.toCharArray(ssid_buf, sizeof(ssid_buf));
    password.toCharArray(pwd_buf, sizeof(pwd_buf));
    WiFi.begin(ssid_buf, pwd_buf);

    unsigned long start_time = millis();

    // 等待連接
    while (WiFi.status() != WL_CONNECTED) {
        if (millis() - start_time > timeout_ms) {
            Serial.println("\n❌ WiFi連接超時");
            return false;
        }
        Serial.print(".");
        delay(500);
    }

    Serial.println();
    Serial.print("✅ WiFi連接成功，耗時: ");
    Serial.print((millis() - start_time) / 1000.0);
    Serial.println(" 秒");

    printConnectionDetails();
    return true;
}

void WiFiManager::disconnect() {
    Serial.println("斷開WiFi連接");
    WiFi.disconnect();
}

bool WiFiManager::isConnected() {
    return WiFi.status() == WL_CONNECTED;
}

bool WiFiManager::reconnect() {
    Serial.println("重新連接WiFi");
    disconnect();
    delay(1000);
    return connect();
}

String WiFiManager::getSSID() {
    if (isConnected()) {
        return WiFi.SSID();
    }
    return "";
}

String WiFiManager::getIP() {
    if (isConnected()) {
        IPAddress ip = WiFi.localIP();
        return String(ip[0]) + "." + String(ip[1]) + "." + String(ip[2]) + "." + String(ip[3]);
    }
    return "0.0.0.0";
}

int WiFiManager::getSignalStrength() {
    if (isConnected()) {
        return WiFi.RSSI();
    }
    return 0;
}

wl_status_t WiFiManager::getStatus() {
    return (wl_status_t)WiFi.status();
}

String WiFiManager::getStatusText() {
    switch (WiFi.status()) {
        case WL_IDLE_STATUS:
            return "閒置";
        case WL_NO_SSID_AVAIL:
            return "找不到SSID";
        case WL_SCAN_COMPLETED:
            return "掃描完成";
        case WL_CONNECTED:
            return "已連接";
        case WL_CONNECT_FAILED:
            return "連接失敗";
        case WL_CONNECTION_LOST:
            return "連接斷開";
        case WL_DISCONNECTED:
            return "已斷開";
        default:
            return "未知狀態";
    }
}

void WiFiManager::setTimeout(unsigned long timeout) {
    timeout_ms = timeout;
}

void WiFiManager::printStatus() {
    Serial.println("=== WiFi 狀態 ===");
    Serial.print("狀態: ");
    Serial.println(getStatusText());

    if (isConnected()) {
        Serial.print("SSID: ");
        Serial.println(getSSID());
        Serial.print("IP地址: ");
        Serial.println(getIP());
        Serial.print("信號強度: ");
        Serial.print(getSignalStrength());
        Serial.println(" dBm");
    }
    Serial.println("================");
}

void WiFiManager::printConnectionDetails() {
    if (isConnected()) {
        Serial.print("IP地址: ");
        Serial.println(getIP());
        Serial.print("信號強度: ");
        Serial.print(getSignalStrength());
        Serial.println(" dBm");
        Serial.print("MAC地址: ");
        uint8_t mac[6];
        WiFi.macAddress(mac);
        for (int i = 0; i < 6; i++) {
            if (mac[i] < 16) Serial.print("0");
            Serial.print(mac[i], HEX);
            if (i < 5) Serial.print(":");
        }
        Serial.println();
    }
}