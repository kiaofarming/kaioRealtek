#ifndef MODBUS_RTU_H
#define MODBUS_RTU_H

#include <Arduino.h>

// 基於 Simple_Working_Test 成功經驗的 MODBUS RTU 模組

class ModbusRTU {
private:
    const int DE_RE_PIN = 2;  // 使用數字引腳 2 (對應 PA_30)
    uint8_t response_buffer[256];
    int response_length;
    bool debug_enabled;

    uint16_t calculateCRC(uint8_t *data, int length);

public:
    ModbusRTU();
    void begin();
    void enableDebug(bool enable) { debug_enabled = enable; }

    // 核心通訊方法 (基於 Simple_Working_Test)
    void sendCommand(uint8_t *cmd, int len);
    bool receiveResponse(int timeout_ms = 1000);

    // 實用方法
    void addCRC(uint8_t *data, int length);
    bool verifyCRC(uint8_t *data, int length);

    // 獲取回應
    uint8_t* getResponse() { return response_buffer; }
    int getResponseLength() { return response_length; }

    // 除錯輸出
    void printHex(uint8_t *data, int length, const char* prefix = "");
};

#endif