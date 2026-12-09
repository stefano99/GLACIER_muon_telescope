#pragma once
#include "main.h"
#include <Arduino.h>
#include "RTC.h"
#include "publisher_mqtt.h"

class Clock_internal {
    public:
        bool begin();
        String getDate();
        bool sync(int ntp);

    protected:
};