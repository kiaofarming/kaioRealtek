#include "DS3231.h"

const char* WEEKDAY_NAMES[] = {"", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六", "星期日"};

DS3231::DS3231() {
    initialized = false;
}

bool DS3231::begin() {
    Serial.println("初始化 DS3231 RTC 模組...");

    // 初始化 I2C - RTL8720DN 使用 PA25/PA26
    Wire.begin();
    delay(100);

    // 檢查設備是否存在
    Wire.beginTransmission(DS3231_ADDR);
    if (Wire.endTransmission() != 0) {
        Serial.println("❌ 找不到 DS3231 設備");
        return false;
    }

    // 檢查振盪器是否運行
    uint8_t status;
    if (!readRegister(REG_STATUS, &status)) {
        Serial.println("❌ 無法讀取 DS3231 狀態");
        return false;
    }

    // 確保振盪器啟動
    uint8_t control;
    if (readRegister(REG_CONTROL, &control)) {
        control &= ~0x80;  // 清除 EOSC 位
        writeRegister(REG_CONTROL, control);
    }

    initialized = true;
    Serial.println("✅ DS3231 初始化成功");

    return true;
}

uint8_t DS3231::bcdToDec(uint8_t val) {
    return ((val >> 4) * 10) + (val & 0x0F);
}

uint8_t DS3231::decToBcd(uint8_t val) {
    return ((val / 10) << 4) + (val % 10);
}

bool DS3231::writeRegister(uint8_t reg, uint8_t data) {
    Wire.beginTransmission(DS3231_ADDR);
    Wire.write(reg);
    Wire.write(data);
    return Wire.endTransmission() == 0;
}

bool DS3231::readRegister(uint8_t reg, uint8_t* data) {
    Wire.beginTransmission(DS3231_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission() != 0) return false;

    Wire.requestFrom(DS3231_ADDR, (uint8_t)1);
    if (Wire.available()) {
        *data = Wire.read();
        return true;
    }
    return false;
}

bool DS3231::readRegisters(uint8_t reg, uint8_t* buffer, uint8_t length) {
    Wire.beginTransmission(DS3231_ADDR);
    Wire.write(reg);
    if (Wire.endTransmission() != 0) return false;

    Wire.requestFrom(DS3231_ADDR, length);
    for (uint8_t i = 0; i < length; i++) {
        if (Wire.available()) {
            buffer[i] = Wire.read();
        } else {
            return false;
        }
    }
    return true;
}

uint8_t DS3231::calculateWeekday(int year, int month, int day) {
    // Zeller's congruence algorithm
    if (month < 3) {
        month += 12;
        year--;
    }
    int k = year % 100;
    int j = year / 100;
    int h = (day + ((13 * (month + 1)) / 5) + k + (k / 4) + (j / 4) - 2 * j) % 7;
    return ((h + 5) % 7) + 1;  // 轉換為 1=星期一...7=星期日
}

bool DS3231::setTime(int year, int month, int day, int hour, int minute, int second, int weekday) {
    if (!initialized) return false;

    // 自動計算星期如果沒有提供
    if (weekday == 0) {
        weekday = calculateWeekday(year, month, day);
    }

    // 轉換為 BCD 格式並寫入
    uint8_t timeData[7];
    timeData[0] = decToBcd(second);
    timeData[1] = decToBcd(minute);
    timeData[2] = decToBcd(hour);
    timeData[3] = weekday;
    timeData[4] = decToBcd(day);
    timeData[5] = decToBcd(month);
    timeData[6] = decToBcd(year % 100);

    // 批量寫入時間暫存器
    Wire.beginTransmission(DS3231_ADDR);
    Wire.write(REG_SECONDS);
    for (int i = 0; i < 7; i++) {
        Wire.write(timeData[i]);
    }
    bool success = Wire.endTransmission() == 0;

    if (success) {
        Serial.print("✅ 時間設定成功: ");
        Serial.print(year);
        Serial.print("-");
        if (month < 10) Serial.print("0");
        Serial.print(month);
        Serial.print("-");
        if (day < 10) Serial.print("0");
        Serial.print(day);
        Serial.print(" ");
        if (hour < 10) Serial.print("0");
        Serial.print(hour);
        Serial.print(":");
        if (minute < 10) Serial.print("0");
        Serial.print(minute);
        Serial.print(":");
        if (second < 10) Serial.print("0");
        Serial.print(second);
        Serial.print(" ");
        Serial.println(getWeekdayName(weekday));
    } else {
        Serial.println("❌ 時間設定失敗");
    }

    return success;
}

bool DS3231::getTime(int* year, int* month, int* day, int* hour, int* minute, int* second, int* weekday) {
    if (!initialized) return false;

    uint8_t timeData[7];
    if (!readRegisters(REG_SECONDS, timeData, 7)) {
        return false;
    }

    *second = bcdToDec(timeData[0] & 0x7F);
    *minute = bcdToDec(timeData[1] & 0x7F);
    *hour = bcdToDec(timeData[2] & 0x3F);
    if (weekday) *weekday = timeData[3] & 0x07;
    *day = bcdToDec(timeData[4] & 0x3F);
    *month = bcdToDec(timeData[5] & 0x1F);
    *year = 2000 + bcdToDec(timeData[6]);

    return true;
}

String DS3231::getFormattedTime() {
    int year, month, day, hour, minute, second, weekday;
    if (!getTime(&year, &month, &day, &hour, &minute, &second, &weekday)) {
        return "時間讀取失敗";
    }

    String result = "";
    result += year;
    result += "-";
    if (month < 10) result += "0";
    result += month;
    result += "-";
    if (day < 10) result += "0";
    result += day;
    result += " ";
    if (hour < 10) result += "0";
    result += hour;
    result += ":";
    if (minute < 10) result += "0";
    result += minute;
    result += ":";
    if (second < 10) result += "0";
    result += second;
    result += " ";
    result += getWeekdayName(weekday);
    return result;
}

String DS3231::getDateString() {
    int year, month, day, hour, minute, second;
    if (!getTime(&year, &month, &day, &hour, &minute, &second)) {
        return "讀取失敗";
    }

    String result = "";
    result += year;
    result += "-";
    if (month < 10) result += "0";
    result += month;
    result += "-";
    if (day < 10) result += "0";
    result += day;
    return result;
}

String DS3231::getTimeString() {
    int year, month, day, hour, minute, second;
    if (!getTime(&year, &month, &day, &hour, &minute, &second)) {
        return "讀取失敗";
    }

    String result = "";
    if (hour < 10) result += "0";
    result += hour;
    result += ":";
    if (minute < 10) result += "0";
    result += minute;
    result += ":";
    if (second < 10) result += "0";
    result += second;
    return result;
}

String DS3231::getTimestamp() {
    int year, month, day, hour, minute, second;
    if (!getTime(&year, &month, &day, &hour, &minute, &second)) {
        return "20240101000000";
    }

    String result = "";
    result += year;
    if (month < 10) result += "0";
    result += month;
    if (day < 10) result += "0";
    result += day;
    if (hour < 10) result += "0";
    result += hour;
    if (minute < 10) result += "0";
    result += minute;
    if (second < 10) result += "0";
    result += second;
    return result;
}

// Unix 時間戳記計算 (自 1970-01-01 00:00:00 UTC 以來的秒數，台灣時區 UTC+8)
unsigned long DS3231::getUnixTimestamp() {
    int year, month, day, hour, minute, second;
    if (!getTime(&year, &month, &day, &hour, &minute, &second)) {
        return 0; // 讀取失敗返回 0
    }

    // Unix timestamp 計算演算法
    // 參考年份：1970
    int days = 0;

    // 計算年份天數
    for (int y = 1970; y < year; y++) {
        if ((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0)) {
            days += 366; // 閏年
        } else {
            days += 365; // 平年
        }
    }

    // 計算月份天數
    int monthDays[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

    // 檢查當年是否為閏年
    if ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0)) {
        monthDays[1] = 29; // 閏年2月有29天
    }

    for (int m = 1; m < month; m++) {
        days += monthDays[m - 1];
    }

    // 加上當月天數 (day 從 1 開始，所以要減 1)
    days += (day - 1);

    // 轉換為秒數
    unsigned long timestamp = (unsigned long)days * 86400UL; // 86400 = 24 * 60 * 60
    timestamp += (unsigned long)hour * 3600UL;
    timestamp += (unsigned long)minute * 60UL;
    timestamp += (unsigned long)second;

    // DS3231 儲存的是台灣時間 (UTC+8)，需要轉換為 UTC 時間
    timestamp -= 8 * 3600UL; // 減去 8 小時

    return timestamp;
}

float DS3231::getTemperature() {
    if (!initialized) return NAN;

    uint8_t tempData[2];
    if (!readRegisters(REG_TEMP_MSB, tempData, 2)) {
        return NAN;
    }

    int16_t temp = (tempData[0] << 8) | tempData[1];
    return temp / 256.0;
}

bool DS3231::isRunning() {
    if (!initialized) return false;

    uint8_t status;
    if (!readRegister(REG_STATUS, &status)) {
        return false;
    }

    return !(status & 0x80);  // OSF (Oscillator Stop Flag) 位
}

String DS3231::getWeekdayName(int weekday) {
    if (weekday >= 1 && weekday <= 7) {
        return String(WEEKDAY_NAMES[weekday]);
    }
    return "未知";
}

void DS3231::printStatus() {
    Serial.println("=== DS3231 RTC 狀態 ===");
    Serial.print("初始化狀態: ");
    Serial.println(initialized ? "成功" : "失敗");

    if (initialized) {
        Serial.print("運行狀態: ");
        Serial.println(isRunning() ? "正常" : "停止");

        Serial.print("當前時間: ");
        Serial.println(getFormattedTime());

        float temp = getTemperature();
        Serial.print("內建溫度: ");
        if (!isnan(temp)) {
            Serial.print(temp, 2);
            Serial.println(" °C");
        } else {
            Serial.println("讀取失敗");
        }
    }
    Serial.println("======================");
}

DS3231::DateTime DS3231::getDateTime() {
    DateTime dt;
    dt.valid = getTime(&dt.year, &dt.month, &dt.day, &dt.hour, &dt.minute, &dt.second, &dt.weekday);
    return dt;
}