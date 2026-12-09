#pragma once
#include "main.h"

#include <Arduino.h>

#include <Wire.h>
#include <RTClib.h>
#include "RTC.h"

#include "arduino_secrets.h"
#include "publisher_mqtt.h"

class ClockExternal{
    public:
        bool begin();
        String getDate();
        bool sync(int ntp);

        bool isMuonReady();
        bool clearMuon();
        bool isDataReady();
        bool clearData();
        bool isDailyReady();
        bool clearDaily;

    protected:
};