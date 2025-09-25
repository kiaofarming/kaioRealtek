#ifndef TIMESYNC_NTP_H
#define TIMESYNC_NTP_H

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include "DS3231.h"

class TimeSyncNTP {
public:
    struct NTPServer {
        const char* host;
        int port;
    };

private:
    DS3231* rtc;
    bool debug_enabled;
    unsigned long sync_interval;
    unsigned long last_sync_time;
    WiFiUDP udp;

    bool sendNTPRequest(const char* timeServer);
    bool parseNTPResponse(int* year, int* month, int* day, int* hour, int* minute, int* second);
    bool getNetworkTimeNTP(int* year, int* month, int* day, int* hour, int* minute, int* second);
    bool isValidDateTime(int year, int month, int day, int hour, int minute, int second);

public:
    TimeSyncNTP(DS3231* rtcInstance);

    bool syncTime();
    bool needSync();
    void setSyncInterval(unsigned long intervalMs);
    void enableDebug(bool enable);
    unsigned long getTimeSinceLastSync();
    bool hasEverSynced() { return last_sync_time > 0; }
    bool forceSyncTime();
    void printSyncStatus();
};

#endif