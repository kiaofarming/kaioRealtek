#include "Relay.h"

Relay::Relay(uint8_t addr) {
    deviceAddr = addr;
    currentData.valid = false;
    for (int i = 0; i < 8; i++) {
        currentData.states[i] = 0;
    }
}

void Relay::begin() {
    modbus.begin();
    Serial.println("Relay 模組初始化完成");
}

bool Relay::writeCoil(uint16_t coil_addr, bool state) {
    // MODBUS 功能碼 0x05 - Write Single Coil
    uint8_t cmd[] = {deviceAddr, 0x05,
                    (uint8_t)(coil_addr >> 8), (uint8_t)(coil_addr & 0xFF),
                    (uint8_t)(state ? 0xFF : 0x00), 0x00, 0x00, 0x00};
    modbus.addCRC(cmd, 6);

    modbus.sendCommand(cmd, 8);
    delay(200);

    if (modbus.receiveResponse(1000)) {
        uint8_t* response = modbus.getResponse();
        int length = modbus.getResponseLength();

        if (length >= 8 && modbus.verifyCRC(response, length)) {
            // 驗證回應是否正確
            if (response[0] == deviceAddr && response[1] == 0x05) {
                return true;
            }
        }
    }

    return false;
}

bool Relay::readCoils(uint16_t start_addr, uint16_t quantity) {
    // MODBUS 功能碼 0x01 - Read Coils
    uint8_t cmd[] = {deviceAddr, 0x01,
                    (uint8_t)(start_addr >> 8), (uint8_t)(start_addr & 0xFF),
                    (uint8_t)(quantity >> 8), (uint8_t)(quantity & 0xFF),
                    0x00, 0x00};
    modbus.addCRC(cmd, 6);

    currentData.valid = false;

    modbus.sendCommand(cmd, 8);
    delay(300);

    if (modbus.receiveResponse(1000)) {
        uint8_t* response = modbus.getResponse();
        int length = modbus.getResponseLength();

        if (length >= 5 && modbus.verifyCRC(response, length)) {
            if (response[0] == deviceAddr && response[1] == 0x01) {
                int data_bytes = response[2];

                // 解析線圈狀態
                for (int i = 0; i < 8 && i < quantity; i++) {
                    int byte_index = i / 8;
                    int bit_index = i % 8;
                    if (byte_index < data_bytes) {
                        currentData.states[i] = (response[3 + byte_index] >> bit_index) & 0x01;
                    }
                }

                currentData.valid = true;
                currentData.timestamp = millis() / 1000;
                return true;
            }
        }
    }

    return false;
}

bool Relay::turnOnAll() {
    Serial.println("開啟所有繼電器...");
    bool success = true;
    for (int i = 0; i < 8; i++) {
        if (!writeCoil(i, true)) {
            success = false;
        }
        delay(100);
    }
    return success;
}

bool Relay::turnOffAll() {
    Serial.println("關閉所有繼電器...");
    bool success = true;
    for (int i = 0; i < 8; i++) {
        if (!writeCoil(i, false)) {
            success = false;
        }
        delay(100);
    }
    return success;
}

void Relay::printStatus() {
    if (!currentData.valid) {
        Serial.println("無有效繼電器狀態數據");
        return;
    }

    Serial.println("\n🔌 繼電器狀態:");
    Serial.println("=====================================");
    for (int i = 0; i < 8; i++) {
        Serial.print("  繼電器 ");
        Serial.print(i + 1);
        Serial.print(": ");
        Serial.println(currentData.states[i] ? "開啟" : "關閉");
    }
    Serial.println("=====================================");
}