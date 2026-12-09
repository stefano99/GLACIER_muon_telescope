#include clock_external.cpp

//DS1307 declaration
RTC_DS1307 rtc_ds1307;
Ds1307SqwPinMode modes[] = { DS1307_OFF, DS1307_ON, DS1307_SquareWave1HZ, DS1307_SquareWave4kHz, DS1307_SquareWave8kHz, DS1307_SquareWave32kHz};

bool RTC1307begin();
void ds1307PeriodicCallback();
void set_mode(Ds1307SqwPinMode mode = DS1307_SquareWave1HZ);
void print_mode();

bool ds1307Sync();
bool syncRTCirq();

// RTC variables (IRQ)
volatile bool RTCirqFlag_muon = false;
volatile bool RTCirqFlag_temp = false;
volatile bool RTCirqFlag_daily = false;
volatile uint8_t RTCirqCounter_temp = 0;
volatile uint8_t seconds = 0;
volatile uint8_t minutes = 0;
volatile uint8_t hours = 0;


////////////////////////
// RTC DS1307 section //
////////////////////////

// RTC DS1307 initialization and sync
bool RTC1307begin() {

    #if DEBUG == 1
    Serial.println("mqtt: Initializing RTC DS1307...");
    #endif

    #if DEBUG == 1
    Serial.println("mqtt: Initializing I2C bus...");
    #endif

    Wire.begin(); // initialize I2C
    Wire1.begin(); // initialize I2C1

    #if DEBUG == 1
    Serial.println("mqtt: I2C bus initialized.");
    #endif

    delay(500);

    if(!rtc_ds1307.begin()){
        #if DEBUG == 1
        Serial.println("mqtt: Couldn't find RTC DS1307. Trying again...");
        #endif
        delay(1000);
        if(!rtc_ds1307.begin()){
            #if DEBUG == 1
            Serial.println("mqtt: RTC DS1307 initialization failed twice.");
            #endif
            return false;
        }
    } else {
        #if DEBUG == 1
        Serial.println("mqtt: RTC DS1307 initialized successfully. Stored time is: " + String(rtc_ds1307.now().unixtime()));
        #endif

        #if DEBUG == 0
        rtc_ds1307.now();
        #endif
    }

    if(!ds1307Sync()) { // sync RTC DS1307 time
        #if DEBUG == 1
        Serial.println("mqtt: RTC DS1307 time sync failed.");
        #endif
        return false;
    }

    set_mode(DS1307_SquareWave1HZ); // set DS1307 SQW pin to 1Hz
    delay(100);

    #if DEBUG == 1
    print_mode();               // check DS1307 SQW pin mode
    if(rtc_ds1307.readSqwPinMode() != DS1307_SquareWave1HZ) {
        Serial.println("mqtt: RTC DS1307 SQW pin mode not set correctly!");
    } else {
        Serial.println("mqtt: RTC DS1307 SQW pin mode set correctly to 1Hz.");
    }
    #endif

    #if DEBUG == 0
    rtc_ds1307.readSqwPinMode();
    #endif

    // Ensure interrupt pin configured before attaching ISR
    pinMode(RTC_INTERRUPTPIN, INPUT);
    // DS1307 irq init
    attachInterrupt(digitalPinToInterrupt(RTC_INTERRUPTPIN), ds1307PeriodicCallback, RISING);
    
    #if DEBUG == 1
    Serial.println("mqtt: RTC DS1307 current date/time: " + (rtc_ds1307.now()).timestamp());
    #endif

    return true;
}

bool ds1307Sync() {
    // If the DS1307 isn't running, try to set it from NTP; otherwise fall back to
    // compile time. If it is running, we may still update it from NTP if NTP is
    // valid and differs by more than a small threshold.
    const unsigned long MIN_VALID_EPOCH = 1763078400UL;
    const unsigned long MAX_VALID_EPOCH = 3340915200UL;
    const unsigned long WRITE_THRESHOLD_SEC = 5UL; // only write DS1307 if drift > threshold

    DateTime ntp = DateTime(WiFi.getTime());
    uint32_t unixtime_ntp = ntp.unixtime();
    DateTime rtc = rtc_ds1307.now();
    uint32_t unixtime_rtc = rtc.unixtime(); // get current DS1307 epoch
    unsigned long drift = 0;

    delay(100);

    #if DEBUG == 1
    Serial.println("mqtt: Current RTC DS1307 epoch: " + String(unixtime_rtc));
    Serial.println("mqtt: Current NTP epoch: " + String(unixtime_ntp));
    #endif

    if(!rtc_ds1307.isrunning()) {

        #if DEBUG == 1
        Serial.println("mqtt: RTC DS1307 is NOT running, attempting to start and set time from NTP! Else, defaulting to compile time.");
        #endif

        rtc_ds1307.begin(); // try to restart DS1307

        unixtime_ntp = ntp.unixtime();
        unixtime_rtc = rtc.unixtime(); // get current DS1307 epoch

        if (unixtime_ntp != 0UL && unixtime_ntp >= MIN_VALID_EPOCH && unixtime_ntp <= MAX_VALID_EPOCH) {
            rtc_ds1307.adjust(DateTime(unixtime_ntp)); // set RTC DS1307 time from NTP
            
            #if DEBUG == 1
            Serial.println("mqtt: DS1307 set from NTP epoch: " + String(rtc.unixtime()));
            #endif

            #if DEBUG == 0
            rtc_ds1307.now();
            #endif
        } else {
            #if DEBUG == 1
            Serial.println("mqtt: NTP time is invalid, cannot set RTC DS1307 time from NTP. Setting from compile time.");
            #endif
            rtc_ds1307.adjust(DateTime(F(__DATE__), F(__TIME__))); // set RTC DS1307 time from compile time
        }
    } else {
        // DS12307 is running. Updating from NTP only if valid and drift > threshold

        unixtime_ntp = ntp.unixtime();
        unixtime_rtc = rtc.unixtime(); // get current DS1307 epoch

        #if DEBUG == 1
        Serial.println("mqtt: RTC DS1307 is running. Current DS1307 epoch: " + String(unixtime_rtc));
        Serial.println("mqtt: Current NTP epoch: " + String(unixtime_ntp));
        #endif

        if (ntp.unixtime() != 0UL && unixtime_ntp >= MIN_VALID_EPOCH && unixtime_ntp <= MAX_VALID_EPOCH) { // NTP time is valid
            drift = (unixtime_ntp > unixtime_rtc) ? (unixtime_ntp - unixtime_rtc) : (unixtime_rtc - unixtime_ntp); // calculate drift in seconds
            
            if (drift > WRITE_THRESHOLD_SEC) {
                rtc_ds1307.adjust(DateTime(unixtime_ntp)); // set RTC DS1307 time from NTP

                #if DEBUG == 1
                Serial.println("mqtt: DS1307 time updated from NTP epoch due to drift of " + String(drift) + " seconds.");
                #endif

            } else {
                #if DEBUG == 1
                Serial.println("mqtt: DS1307 time NOT updated from NTP epoch. Drift of " + String(drift) + " seconds is within threshold.");
                #endif
            }
        } else {
            #if DEBUG == 1
            Serial.println("mqtt: NTP time is invalid, not updating RTC DS1307 time from NTP.");
            #endif
        }
    }

    // check if RTC is running after sync
    if(!rtc_ds1307.isrunning()) {
        #if DEBUG == 1
        Serial.println("mqtt: RTC DS1307 not running after sync.");
        #endif
        return false;
    }

    return true;
}

bool Publisher_mqtt::sync() {
    #if DEBUG == 1
    Serial.println("mqtt: Syncing RTC DS1307...");
    #endif

    if (getRTCTimestamp() == String("") | rtc_ds1307.isrunning() == false) {
        #if DEBUG == 1
        Serial.println("mqtt: RTC crashed, try to reinitialize.");
        #endif
        RTC1307begin(); // try to reinitialize DS1307
    }

    if(ds1307Sync() && syncRTCirq()) {
        return true;
    }

    return false;
}

void set_mode(Ds1307SqwPinMode mode) {
    rtc_ds1307.writeSqwPinMode(mode);
}

// print RTC DS1307 SQW pin mode to Serial
void print_mode() {
  Ds1307SqwPinMode mode = rtc_ds1307.readSqwPinMode();

  Serial.print("mqtt: RTC DS1307 Sqw Pin Mode: ");
  switch(mode) {
  case DS1307_OFF:              Serial.println("OFF");       break;
  case DS1307_ON:               Serial.println("ON");        break;
  case DS1307_SquareWave1HZ:    Serial.println("1Hz");       break;
  case DS1307_SquareWave4kHz:   Serial.println("4.096kHz");  break;
  case DS1307_SquareWave8kHz:   Serial.println("8.192kHz");  break;
  case DS1307_SquareWave32kHz:  Serial.println("32.768kHz"); break;
  default:                      Serial.println("UNKNOWN");   break;
  }
}

// get current timestamp as string FROM RTC
String Publisher_mqtt::getRTCTimestamp() {

    ArduinoJson::StaticJsonDocument<200> logMessage;

    const unsigned long MIN_VALID_EPOCH = 1763078400UL;
    const unsigned long MAX_VALID_EPOCH = 3340915200UL;
    unsigned long currentTime = 0UL;

    DateTime dt = rtc_ds1307.now();

    if (!rtc_ds1307.isrunning()) {
        #if DEBUG == 1
        Serial.println("mqtt: RTC DS1307 not running, reinitializing.");
        #endif

        RTC1307begin(); // try to restart DS1307
        
        if (!rtc_ds1307.isrunning())
        {
            #if DEBUG == 1
            Serial.println("mqtt: RTC DS1307 still not running after reinitialization, cannot get timestamp.");
            #endif

            return String("");
        }

        sync(); // sync time and RTC IRQ values after reinitialization
        
        #if DEBUG == 1
        Serial.println("mqtt: RTC DS1307 running after reinitialization.");
        #endif
    }


    // Basic validation of components
    uint16_t y = dt.year();
    uint8_t mo = dt.month();
    uint8_t d = dt.day();
    uint8_t h = dt.hour();
    uint8_t mi = dt.minute();
    uint8_t s = dt.second();

    bool fields_ok = (y >= 2025 && y <= 2099) &&
                     (mo >= 1 && mo <= 12) &&
                     (d >= 1 && d <= 31) &&
                     (h <= 23) &&
                     (mi <= 59) &&
                     (s <= 59);

    currentTime = dt.unixtime();

    if (!fields_ok) {
        #if DEBUG == 1
        Serial.println("mqtt: RTC DS1307 returned invalid date/time fields - rejecting timestamp.");
        #endif

        return String("");
    }


    if (currentTime != 0UL && currentTime >= MIN_VALID_EPOCH && currentTime <= MAX_VALID_EPOCH) {  // check for extremes, errors
        #if DEBUG == 1
        Serial.println("mqtt: RTC time obtained: " + String(currentTime));
        #endif

        return dt.timestamp();

    } else {
        #if DEBUG == 1
        Serial.println("mqtt: RTC DS1307 time is invalid, cannot get timestamp. Unixtime: " + String(currentTime));
        #endif
    }
    
    return String("");
}

// get current date
String Publisher_mqtt::getDate() {

    String day = rtc_ds1307.now().day() >= 10 ? String(rtc_ds1307.now().day()) : "0" + String(rtc_ds1307.now().day());
    String month = rtc_ds1307.now().month() >= 10 ? String(rtc_ds1307.now().month()) : "0" + String(rtc_ds1307.now().month());

    if(!rtc_ds1307.isrunning()) {
        #if DEBUG == 1
        Serial.println("mqtt: RTC DS1307 not running, cannot get date.");
        #endif
        return String("");
    }

    String date = String(rtc_ds1307.now().year()) + month + day;
    return date;
}

// external RTC periodic callback(IRQ)
void ds1307PeriodicCallback()
{
    seconds++;
    if (seconds >= 60) { // every 60 seconds{
        RTCirqFlag_muon = true;
        minutes++;
        seconds = 0;
    }
    if(minutes >= 60) { // every 60 minutes
        minutes = 0;
        hours ++;
    }
    if (hours >= 24 && minutes == 0 && seconds == 0) { // every 24 hours
        hours = 0;
        RTCirqFlag_daily = true;
    }
    if (minutes%TEMPMINUTES_INTERVAL == 0 && seconds == 0) { // every TEMPMINUTES_INTERVAL minutes
        RTCirqFlag_temp = true;
    }
}

// check if RTC irq flag is set for muon readings
bool Publisher_mqtt::isRTCirqFlagSetMuon() {
    return RTCirqFlag_muon;
}
// check if RTC irq flag is set for temperature readings
bool Publisher_mqtt::isRTCirqFlagSetTemp() {
    return RTCirqFlag_temp;
}
// check if RTC irq flag is set for daily tasks
bool Publisher_mqtt::isRTCirqFlagSetDaily() {
    return RTCirqFlag_daily;
}

// clear RTC irq flag for muon tasks
bool Publisher_mqtt::clearRTCirqFlagMuon() {
    RTCirqFlag_muon = false;    // clear flag
    return true;
}
// clear RTC irq flag for temp tasks
bool Publisher_mqtt::clearRTCirqFlagTemp() {
    RTCirqFlag_temp = false;    // clear flag
    return true;
}
// clear RTC irq flag for daily tasks
bool Publisher_mqtt::clearRTCirqFlagDaily() {
    RTCirqFlag_daily = false;    // clear flag
    return true;
}

bool syncRTCirq() {

    DateTime dt = rtc_ds1307.now();

    if (!rtc_ds1307.isrunning() || dt.unixtime() == 0UL) {
        #if DEBUG == 1
        Serial.println("mqtt: RTC DS1307 not running, cannot sync IRQ flags.");
        #endif
        return false; // RTC not running
    }
    seconds = dt.second();
    minutes = dt.minute();
    hours = dt.hour();

    #if DEBUG == 1
    Serial.println("mqtt: RTC IRQ counters synced. Counters set to - Hours: " + String(hours) + " Minutes: " + String(minutes) + " Seconds: " + String(seconds)); 
    #endif

    return true;
}