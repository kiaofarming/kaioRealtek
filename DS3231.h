#ifndef DS3231_H
#define DS3231_H

#include <Arduino.h>
#include <Wire.h>

// DS3231 RTC 模組 - Arduino 版本
// 基於 RTL8720DN I2C 實作，參考 MicroPython 版本功能

class DS3231 {
private:
    // DS3231 I2C 地址和暫存器定義
    static const uint8_t DS3231_ADDR = 0x68;

    // 暫存器地址
    static const uint8_t REG_SECONDS = 0x00;
    static const uint8_t REG_MINUTES = 0x01;
    static const uint8_t REG_HOURS = 0x02;
    static const uint8_t REG_DAY = 0x03;
    static const uint8_t REG_DATE = 0x04;
    static const uint8_t REG_MONTH = 0x05;
    static const uint8_t REG_YEAR = 0x06;
    static const uint8_t REG_CONTROL = 0x0E;
    static const uint8_t REG_STATUS = 0x0F;
    static const uint8_t REG_TEMP_MSB = 0x11;
    static const uint8_t REG_TEMP_LSB = 0x12;

    // 狀態
    bool initialized;

    // 內部方法
    uint8_t bcdToDec(uint8_t val);
    uint8_t decToBcd(uint8_t val);
    bool writeRegister(uint8_t reg, uint8_t data);
    bool readRegister(uint8_t reg, uint8_t* data);
    bool readRegisters(uint8_t reg, uint8_t* buffer, uint8_t length);
    uint8_t calculateWeekday(int year, int month, int day);

public:
    DS3231();
    bool begin();

    // 時間設定和讀取
    bool setTime(int year, int month, int day, int hour, int minute, int second, int weekday = 0);
    bool getTime(int* year, int* month, int* day, int* hour, int* minute, int* second, int* weekday = nullptr);

    // 格式化輸出
    String getFormattedTime();
    String getDateString();
    String getTimeString();
    String getTimestamp();

    // Unix 時間戳記
    unsigned long getUnixTimestamp();

    // 溫度讀取
    float getTemperature();

    // 狀態檢查
    bool isRunning();
    bool isInitialized() { return initialized; }

    // 工具方法
    String getWeekdayName(int weekday);
    void printStatus();

    // 時間結構
    struct DateTime {
        int year;
        int month;
        int day;
        int hour;
        int minute;
        int second;
        int weekday;
        bool valid;
    };

    DateTime getDateTime();
};

#endif