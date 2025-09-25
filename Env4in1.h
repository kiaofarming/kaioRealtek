#ifndef ENV4IN1_H
#define ENV4IN1_H

#include "ModbusRTU.h"

// 環境四合一感測器內部數據結構
struct Env4in1InternalData {
    float temperature;    // 溫度 (°C)
    float humidity;       // 濕度 (%)
    uint16_t co2;        // CO2 (ppm)
    float pressure;      // 氣壓 (kPa)
    bool valid;          // 數據是否有效
    uint32_t timestamp;  // 時間戳記
};

class Env4in1 {
private:
    ModbusRTU modbus;
    uint8_t deviceAddr;
    Env4in1InternalData currentData;
    bool debugEnabled;

    void parseData(uint8_t* data, int len);

public:
    Env4in1(uint8_t addr = 0x06);

    void begin();
    void enableDebug(bool enable) {
        debugEnabled = enable;
        modbus.enableDebug(enable);
    }

    // 主要功能
    bool getDeviceAddress(uint8_t& address);
    bool readSensorData();

    // 數據存取
    Env4in1InternalData getData() { return currentData; }
    float getTemperature() { return currentData.temperature; }
    float getHumidity() { return currentData.humidity; }
    uint16_t getCO2() { return currentData.co2; }
    float getPressure() { return currentData.pressure; }
    bool isDataValid() { return currentData.valid; }

    // 顯示數據
    void printData();
};

#endif