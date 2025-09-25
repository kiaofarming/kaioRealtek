#ifndef RELAY_H
#define RELAY_H

#include "ModbusRTU.h"

// 繼電器數據結構
struct RelayData {
    uint8_t states[8];    // 8個繼電器狀態
    bool valid;           // 數據是否有效
    uint32_t timestamp;   // 時間戳記
};

class Relay {
private:
    ModbusRTU modbus;
    uint8_t deviceAddr;
    RelayData currentData;

public:
    Relay(uint8_t addr = 0x01);

    void begin();
    void enableDebug(bool enable) { modbus.enableDebug(enable); }

    // 繼電器控制
    bool writeCoil(uint16_t coil_addr, bool state);
    bool readCoils(uint16_t start_addr, uint16_t quantity);

    // 數據存取
    RelayData getData() { return currentData; }
    bool getCoilState(uint8_t coil) { return (coil < 8) ? currentData.states[coil] : false; }
    bool isDataValid() { return currentData.valid; }

    // 便利方法
    bool turnOn(uint8_t relay_num) { return writeCoil(relay_num, true); }
    bool turnOff(uint8_t relay_num) { return writeCoil(relay_num, false); }
    bool turnOnAll();
    bool turnOffAll();

    // 顯示狀態
    void printStatus();
};

#endif