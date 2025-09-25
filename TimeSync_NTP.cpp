#include "TimeSync_NTP.h"

// NTP 時間伺服器列表 (根據官方推薦)
const TimeSyncNTP::NTPServer NTP_SERVERS[] = {
    {"pool.ntp.org", 123},
    {"us.pool.ntp.org", 123},
    {"time.nist.gov", 123},
    {"time.google.com", 123},
    {"tw.pool.ntp.org", 123}
};

const int NUM_NTP_SERVERS = sizeof(NTP_SERVERS) / sizeof(NTP_SERVERS[0]);

// NTP 封包大小 (RFC 5905 標準)
const int NTP_PACKET_SIZE = 48;

// NTP 時間常數 - Unix epoch 轉換 (1900到1970的秒數)
const unsigned long NTP_TIMESTAMP_DELTA = 2208988800UL;

TimeSyncNTP::TimeSyncNTP(DS3231* rtcInstance) {
    rtc = rtcInstance;
    debug_enabled = true;
    sync_interval = 24 * 60 * 60 * 1000; // 24小時預設間隔
    last_sync_time = 0;
}

bool TimeSyncNTP::syncTime() {
    if (!rtc || !rtc->isInitialized()) {
        if (debug_enabled) {
            Serial.println("❌ RTC 未初始化，無法同步時間");
        }
        return false;
    }

    if (WiFi.status() != WL_CONNECTED) {
        if (debug_enabled) {
            Serial.println("❌ WiFi 未連接，無法同步時間");
        }
        return false;
    }

    if (debug_enabled) {
        Serial.println("開始 NTP 時間同步...");
    }

    int year, month, day, hour, minute, second;
    if (getNetworkTimeNTP(&year, &month, &day, &hour, &minute, &second)) {
        // 同步到 RTC
        if (rtc->setTime(year, month, day, hour, minute, second)) {
            last_sync_time = millis();
            if (debug_enabled) {
                Serial.println("✅ NTP 時間同步成功");
                Serial.print("同步時間: ");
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
                Serial.println(second);
            }
            return true;
        } else {
            if (debug_enabled) {
                Serial.println("❌ RTC 時間設定失敗");
            }
            return false;
        }
    } else {
        if (debug_enabled) {
            Serial.println("❌ NTP 時間獲取失敗");
        }
        return false;
    }
}

bool TimeSyncNTP::getNetworkTimeNTP(int* year, int* month, int* day, int* hour, int* minute, int* second) {
    for (int i = 0; i < NUM_NTP_SERVERS; i++) {
        if (debug_enabled) {
            Serial.print("嘗試 NTP 伺服器 ");
            Serial.print(i + 1);
            Serial.print("/");
            Serial.print(NUM_NTP_SERVERS);
            Serial.print(": ");
            Serial.println(NTP_SERVERS[i].host);
        }

        if (sendNTPRequest(NTP_SERVERS[i].host)) {
            if (parseNTPResponse(year, month, day, hour, minute, second)) {
                if (debug_enabled) {
                    Serial.println("✅ NTP 時間獲取成功");
                }
                return true;
            }
        }

        if (debug_enabled) {
            Serial.println("❌ 此 NTP 伺服器無法取得時間");
        }

        delay(1000); // 嘗試下一個伺服器前等待
    }

    return false;
}

bool TimeSyncNTP::sendNTPRequest(const char* timeServer) {
    // 初始化 UDP
    udp.begin(2390); // 本地端口

    if (debug_enabled) {
        Serial.print("發送 NTP 請求到: ");
        Serial.println(timeServer);
    }

    // 建立 NTP 封包 (RFC 5905 標準格式)
    byte ntpPacket[NTP_PACKET_SIZE];
    memset(ntpPacket, 0, NTP_PACKET_SIZE);

    // 設定 NTP 標頭 (根據官方實現)
    // LI = 0 (無閏秒), VN = 3 (版本3), Mode = 3 (客戶端)
    ntpPacket[0] = 0x1b;   // 00|011|011 = 0x1b = 27
    ntpPacket[1] = 0;      // Stratum (未指定)
    ntpPacket[2] = 6;      // Poll Interval (6 = 64秒)
    ntpPacket[3] = 0xEC;   // Precision (-20 = ~1微秒)

    // Root Delay 和 Root Dispersion (設為0)
    // 位置 4-7: Root Delay
    // 位置 8-11: Root Dispersion

    // Reference Identifier (可選，位置12-15)
    ntpPacket[12] = 49;    // ASCII '1'
    ntpPacket[13] = 0x4E;  // ASCII 'N'
    ntpPacket[14] = 49;    // ASCII '1'
    ntpPacket[15] = 52;    // ASCII '4'

    // 發送封包
    udp.beginPacket(timeServer, 123);
    udp.write(ntpPacket, NTP_PACKET_SIZE);
    int result = udp.endPacket();

    if (debug_enabled) {
        Serial.print("NTP 封包發送結果: ");
        Serial.println(result ? "成功" : "失敗");
    }

    return result;
}

bool TimeSyncNTP::parseNTPResponse(int* year, int* month, int* day, int* hour, int* minute, int* second) {
    // 等待回應
    unsigned long startTime = millis();
    while (millis() - startTime < 5000) { // 5秒超時
        if (udp.parsePacket()) {
            if (debug_enabled) {
                Serial.println("✅ 收到 NTP 回應");
            }

            byte ntpPacket[NTP_PACKET_SIZE];
            udp.read(ntpPacket, NTP_PACKET_SIZE);

            // 提取 Transmit Timestamp (位置40-47，8字節)
            // 前4字節是秒數，後4字節是分數部分
            unsigned long highWord = word(ntpPacket[40], ntpPacket[41]);
            unsigned long lowWord = word(ntpPacket[42], ntpPacket[43]);

            // NTP 時間戳 (自1900年1月1日以來的秒數)
            unsigned long secsSince1900 = highWord << 16 | lowWord;

            if (debug_enabled) {
                Serial.print("NTP 時間戳 (自1900): ");
                Serial.println(secsSince1900);
            }

            // 驗證時間戳有效性
            if (secsSince1900 == 0) {
                if (debug_enabled) {
                    Serial.println("❌ 無效的 NTP 時間戳");
                }
                udp.stop();
                return false;
            }

            // 轉換為 Unix 時間戳 (自1970年1月1日以來的秒數)
            // 使用官方常數：70年的秒數 = 2208988800
            unsigned long epoch = secsSince1900 - NTP_TIMESTAMP_DELTA;

            // 轉換為台灣時間 (UTC+8)
            epoch += 8 * 3600;

            if (debug_enabled) {
                Serial.print("Unix 時間戳 (UTC+8): ");
                Serial.println(epoch);
            }

            // 轉換為年月日時分秒
            *second = epoch % 60;
            epoch /= 60;
            *minute = epoch % 60;
            epoch /= 60;
            *hour = epoch % 24;
            epoch /= 24;

            // 計算年月日
            unsigned long days = epoch;
            *year = 1970;

            while (days >= 365) {
                bool isLeapYear = (*year % 4 == 0 && *year % 100 != 0) || (*year % 400 == 0);
                unsigned long daysInYear = isLeapYear ? 366 : 365;
                if (days >= daysInYear) {
                    days -= daysInYear;
                    (*year)++;
                } else {
                    break;
                }
            }

            // 計算月份
            int daysInMonth[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
            bool isLeapYear = (*year % 4 == 0 && *year % 100 != 0) || (*year % 400 == 0);
            if (isLeapYear) {
                daysInMonth[1] = 29;
            }

            *month = 1;
            while (days >= daysInMonth[*month - 1]) {
                days -= daysInMonth[*month - 1];
                (*month)++;
                if (*month > 12) {
                    *month = 1;
                    (*year)++;
                }
            }
            *day = days + 1;

            if (debug_enabled) {
                Serial.print("解析結果: ");
                Serial.print(*year);
                Serial.print("-");
                Serial.print(*month);
                Serial.print("-");
                Serial.print(*day);
                Serial.print(" ");
                Serial.print(*hour);
                Serial.print(":");
                Serial.print(*minute);
                Serial.print(":");
                Serial.println(*second);
            }

            udp.stop();

            if (isValidDateTime(*year, *month, *day, *hour, *minute, *second)) {
                if (debug_enabled) {
                    Serial.println("✅ 時間驗證通過");
                }
                return true;
            } else {
                if (debug_enabled) {
                    Serial.println("❌ 時間驗證失敗");
                }
            }
        }
        delay(10);
    }

    udp.stop();
    if (debug_enabled) {
        Serial.println("❌ NTP 回應超時");
    }
    return false;
}

bool TimeSyncNTP::isValidDateTime(int year, int month, int day, int hour, int minute, int second) {
    return (year >= 2000 && year <= 2100) &&
           (month >= 1 && month <= 12) &&
           (day >= 1 && day <= 31) &&
           (hour >= 0 && hour <= 23) &&
           (minute >= 0 && minute <= 59) &&
           (second >= 0 && second <= 59);
}

bool TimeSyncNTP::needSync() {
    if (last_sync_time == 0) {
        return true; // 從未同步
    }

    unsigned long elapsed = millis() - last_sync_time;
    return elapsed >= sync_interval;
}

bool TimeSyncNTP::forceSyncTime() {
    return syncTime();
}

void TimeSyncNTP::setSyncInterval(unsigned long intervalMs) {
    sync_interval = intervalMs;
}

void TimeSyncNTP::enableDebug(bool enable) {
    debug_enabled = enable;
}

unsigned long TimeSyncNTP::getTimeSinceLastSync() {
    if (last_sync_time == 0) {
        return ULONG_MAX; // 從未同步
    }
    return millis() - last_sync_time;
}

void TimeSyncNTP::printSyncStatus() {
    Serial.println("=== NTP 時間同步狀態 ===");
    Serial.print("RTC 狀態: ");
    Serial.println((rtc && rtc->isInitialized()) ? "已初始化" : "未初始化");

    Serial.print("WiFi 狀態: ");
    Serial.println(WiFi.status() == WL_CONNECTED ? "已連接" : "未連接");

    Serial.print("上次同步: ");
    if (last_sync_time == 0) {
        Serial.println("從未同步");
    } else {
        unsigned long elapsed = getTimeSinceLastSync();
        Serial.print(elapsed / 1000);
        Serial.println(" 秒前");
    }

    Serial.print("需要同步: ");
    Serial.println(needSync() ? "是" : "否");

    if (rtc && rtc->isInitialized()) {
        Serial.print("當前時間: ");
        Serial.println(rtc->getFormattedTime());
    }

    Serial.println("======================");
}