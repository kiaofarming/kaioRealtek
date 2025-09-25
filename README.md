# SmartIoT Arduino 專案

## 🌱 專案概述

**SmartIoT** 是一個基於 RTL8720DN 的智慧農業 IoT 控制器，支援環境感測器資料收集和繼電器遠端控制功能。

### 核心功能
- 🌡️ **環境監測**: 溫度、濕度、CO2、氣壓感測
- 🔌 **遠端控制**: 四路繼電器遠端開關控制
- 📡 **雲端通訊**: MQTT 雲端資料上傳
- 🕐 **時間同步**: RTC + NTP 時間同步機制
- 🌈 **狀態指示**: WS2812 LED 狀態燈顯示

### 支援設備
- **M605**: 環境四合一感測器 (溫度、濕度、CO2、氣壓)
- **M804**: 四路繼電器控制器

## 🔧 硬體需求

### 主控制器
- **RTL8720DN**: WiFi 晶片，支援 802.11 b/g/n
- **DS3231**: RTC 時鐘模組
- **WS2812**: RGB LED 狀態指示燈

### 通訊介面
- **RS485**: ModbusRTU 通訊匯流排
- **WiFi**: 無線網路連線
- **MQTT**: 雲端通訊協定

### 感測器設備
- **M605**: 環境四合一感測器 (Modbus 地址: 0x06)
- **M804**: 四路繼電器控制器 (Modbus 地址: 0x01)

## 📦 安裝指南

### 1. 環境準備
- Arduino IDE 1.8.19 或更新版本
- RTL8720DN 開發板支援包
- 必要的 Arduino 函式庫

### 2. 函式庫依賴
```cpp
#include <WiFi.h>          // WiFi 連線
#include <PubSubClient.h>   // MQTT 客戶端
#include <ArduinoJson.h>    // JSON 處理
#include <Wire.h>          // I2C 通訊
```

### 3. 硬體連接
- **RS485 匯流排**: A+ 和 B- 連接
- **WiFi 天線**: 確保良好訊號
- **電源供應**: 3.3V 穩定供電

## ⚙️ 配置設定

### 設備配置
```cpp
// 設備型號選擇
#define DEVICE_MODEL "M605"    // 或 "M804"
#define DEVICE_ID "pNkvK3"     // 設備識別碼
#define DEVICE_SSID "fw9031"   // 設備 SSID
```

### 網路配置
```cpp
// WiFi 設定
#define WIFI_SSID "YourWiFi"
#define WIFI_PASSWORD "YourPassword"

// MQTT 設定
#define USE_TEST_MODE false    // true=測試模式, false=正式模式
```

### 時間間隔設定
```cpp
#define SENSOR_PUBLISH_INTERVAL 60000    // 感測器發布間隔 (60秒)
#define STATUS_DISPLAY_INTERVAL 10000    // 狀態顯示間隔 (10秒)
#define MQTT_RECONNECT_INTERVAL 3000     // MQTT 重連間隔 (3秒)
```

## 🚀 使用說明

### 1. 基本操作
1. 上傳程式到 RTL8720DN
2. 連接硬體設備 (M605 或 M804)
3. 配置 WiFi 和 MQTT 設定
4. 重啟設備開始運作

### 2. M605 環境感測器模式
- 每 60 秒自動發布環境資料
- 支援溫度、濕度、CO2、氣壓監測
- 資料格式: CSV 格式發布到 `_channel_` 主題

### 3. M804 繼電器控制器模式
- 支援遠端繼電器控制
- 每 60 秒發布繼電器狀態
- 支援 SYSEX 控制命令
- 支援 PING/PONG 查詢

### 4. MQTT 主題結構
```
_channel_                    # 定期資料發布
{deviceID}/PING             # 控制命令接收
{deviceID}/PONG             # 狀態回應
{deviceID}/STATUS           # 設備狀態
```

## 📊 資料格式

### 環境感測器資料 (CSV)
```
"DeviceSSID 溫度,濕度,CO2,氣壓,0,INFO,M605,123,1694764800"
```

### 繼電器狀態 (JSON)
```json
{
  "device": "RTL8720DN_001",
  "timestamp": 1694764800,
  "relays": {
    "relay1": true,
    "relay2": false,
    "relay3": false,
    "relay4": true
  }
}
```

### 繼電器狀態 (CSV)
```
"DeviceSSID 0F,0,0,0,INFO,M804,456,1694764800"
```

## 🔧 開發工具

### 程式碼結構
- **模組化設計**: 每個功能獨立封裝
- **物件導向**: 使用 C++ 類別設計
- **錯誤處理**: 完整的異常處理機制
- **除錯支援**: 詳細的日誌輸出功能

## 📁 專案結構

```
SmartIoT/
├── SmartIoT.ino              # 主程式
├── WiFiManager.h/.cpp        # WiFi 連線管理
├── MQTTClient.h/.cpp         # MQTT 通訊客戶端
├── ModbusClient.h/.cpp       # Modbus 協定封裝
├── ModbusRTU.h/.cpp          # ModbusRTU 硬體通訊
├── Relay.h/.cpp              # 繼電器控制
├── Env4in1.h/.cpp            # 環境感測器
├── DS3231.h/.cpp             # RTC 時鐘
├── TimeSync_NTP.h/.cpp       # NTP 時間同步
├── WS2812Controller.h/.cpp   # LED 狀態燈
├── test_cases.md             # 測試案例
└── README.md                 # 專案說明
```

## 🧪 測試

### 功能測試
- [ ] WiFi 連線測試
- [ ] MQTT 通訊測試
- [ ] ModbusRTU 通訊測試
- [ ] 感測器資料讀取測試
- [ ] 繼電器控制測試

### 效能測試
- [ ] 連線穩定性測試
- [ ] 資料傳輸效能測試
- [ ] 記憶體使用監控
- [ ] 長時間運行測試

## 📝 版本記錄

### v2.2 (2025-01-27)
- 修正 M804 繼電器定期發布機制
- 優化 MQTT 連線穩定性
- 改善錯誤處理機制
- 整合 Agent 協同系統

### v2.1
- 實作雙模式支援 (M605/M804)
- 添加 RTC 時間同步
- 優化 ModbusRTU 通訊

### v2.0
- 重構系統架構
- 實作 MQTT 雲端通訊
- 添加 LED 狀態指示

## 🤝 貢獻指南

1. Fork 本專案
2. 建立功能分支 (`git checkout -b feature/AmazingFeature`)
3. 提交變更 (`git commit -m 'Add some AmazingFeature'`)
4. 推送到分支 (`git push origin feature/AmazingFeature`)
5. 開啟 Pull Request

## 📄 授權條款

本專案採用 MIT 授權條款 - 詳見 [LICENSE](LICENSE) 檔案

## 📞 聯絡資訊

- **專案維護者**: SmartIoT Team
- **技術支援**: 透過 GitHub Issues
- **文件更新**: 2025-01-27

---

*SmartIoT Arduino 專案 - 智慧農業 IoT 解決方案*