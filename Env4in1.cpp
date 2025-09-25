#include "Env4in1.h"

Env4in1::Env4in1(uint8_t addr) {
    deviceAddr = addr;
    currentData.valid = false;
    debugEnabled = false;
}

void Env4in1::begin() {
    modbus.begin();
    Serial.println("Env4in1 感測器模組初始化完成");
}

bool Env4in1::getDeviceAddress(uint8_t& address) {
    // getAddress 指令
    uint8_t cmd[] = {0xFF, 0x03, 0x07, 0xD0, 0x00, 0x01, 0x91, 0x59};

    modbus.sendCommand(cmd, sizeof(cmd));
    delay(200);

    if (modbus.receiveResponse(1000)) {
        uint8_t* response = modbus.getResponse();
        int length = modbus.getResponseLength();

        if (length >= 7 && modbus.verifyCRC(response, length)) {
            address = response[0];  // 設備地址在第一個字節
            return true;
        }
    }

    return false;
}

bool Env4in1::readSensorData() {
    // getData 指令
    uint8_t cmd[] = {deviceAddr, 0x03, 0x01, 0xF4, 0x00, 0x08, 0x00, 0x00};
    modbus.addCRC(cmd, 6);

    currentData.valid = false;

    modbus.sendCommand(cmd, 8);
    delay(1000);  // 感測器數據需要更長時間

    if (modbus.receiveResponse(2000)) {
        uint8_t* response = modbus.getResponse();
        int length = modbus.getResponseLength();

        if (length >= 19 && modbus.verifyCRC(response, length)) {
            parseData(response, length);
            currentData.valid = true;
            currentData.timestamp = millis() / 1000;
            return true;
        }
    }

    return false;
}

void Env4in1::parseData(uint8_t* data, int len) {
    if (len < 19) return;

    // 基於 Simple_Working_Test 驗證的解析邏輯
    // 環境四合一 = 溫度 + 濕度 + CO2 + 氣壓
    uint16_t raw_values[8];  // 增加到8個，讀取所有值
    int offset = 3;  // 從第3字節開始

    // 除錯：顯示原始數據
    if (debugEnabled) {
        Serial.print("原始數據: ");
        for (int i = 0; i < len; i++) {
            if (data[i] < 0x10) Serial.print("0");
            Serial.print(data[i], HEX);
            Serial.print(" ");
        }
        Serial.println();
    }

    // 讀取所有8個2字節數值
    for (int i = 0; i < 8 && offset + 1 < len; i++) {
        raw_values[i] = (data[offset] << 8) | data[offset + 1];
        offset += 2;

        if (debugEnabled) {
            Serial.print("  [");
            Serial.print(i);
            Serial.print("] = ");
            Serial.print(raw_values[i]);
            Serial.print(" (0x");
            Serial.print(raw_values[i], HEX);
            Serial.println(")");
        }
    }

    // 根據 sensors.js 的 env4in1 定義：
    // divisor:[10,10,0,0,0,10,1]
    // symbol:['%','°C','db','ppm','ppm','Kpa','Lux']
    // [0]=濕度%, [1]=溫度°C, [2-4]=無效, [5]=氣壓Kpa, [6-7]=光度Lux(32-bit)

    currentData.humidity = raw_values[0] / 10.0;      // [0] 濕度 % ÷ 10
    currentData.temperature = raw_values[1] / 10.0;   // [1] 溫度 °C ÷ 10

    // [2][3][4] 是無效數據 (db, ppm, ppm)，跳過

    currentData.pressure = raw_values[5] / 10.0;      // [5] 氣壓 Kpa ÷ 10

    // 光度是32-bit，佔用 [6][7] 兩個暫存器
    uint32_t illuminance = (raw_values[6] << 16) | raw_values[7];
    currentData.co2 = illuminance;  // 暫存光度值在co2欄位 (給MQTT用)

    // 範圍檢查，過濾異常值
    if (currentData.temperature < -40 || currentData.temperature > 80) {
        if (debugEnabled) {
            Serial.print("溫度異常: ");
            Serial.println(currentData.temperature);
        }
        currentData.temperature = 25.0;
    }
    if (currentData.humidity < 0 || currentData.humidity > 100) {
        if (debugEnabled) {
            Serial.print("濕度異常: ");
            Serial.println(currentData.humidity);
        }
        currentData.humidity = 50.0;
    }
    if (currentData.pressure < 90 || currentData.pressure > 110) {
        if (debugEnabled) {
            Serial.print("氣壓異常: ");
            Serial.println(currentData.pressure);
        }
        currentData.pressure = 101.3;
    }
}

void Env4in1::printData() {
    if (!currentData.valid) {
        Serial.println("無有效數據");
        return;
    }

    Serial.println("\n🌡️ 環境四合一感測器數據:");
    Serial.println("=====================================");
    Serial.print("  1. 溫度: ");
    Serial.print(currentData.temperature, 1);
    Serial.println(" °C");

    Serial.print("  2. 濕度: ");
    Serial.print(currentData.humidity, 1);
    Serial.println(" %");

    Serial.print("  3. 光度: ");
    Serial.print(currentData.co2);  // 實際是光度值
    Serial.println(" Lux");

    Serial.print("  4. 氣壓: ");
    Serial.print(currentData.pressure, 1);
    Serial.println(" kPa");
    Serial.println("=====================================");
}