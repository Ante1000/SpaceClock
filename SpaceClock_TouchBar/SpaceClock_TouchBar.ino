/*
 * SpaceClock - LilyGO T-Touch Bar (LCD version, 2 x TFT GC9D01N 40x160) - LVGL
 *
 * Rounded-corner cards, each one covering a whole display.
 * Left display = TFT2, right display = TFT1.
 *
 *   PAGE 1 (navy)  :  TFT2: LUF - MUF MHz             TFT1: K   SFI
 *   PAGE 2 (green) :  TFT2: RTC clock (UTC / local)   TFT1: NCDXF band + beacon transmitting now
 *
 * Touch:
 *   - short tap on TFT2 (left display)             : switch PAGE 1 <-> PAGE 2
 *   - PAGE 2, tap on the left half of TFT1         : NCDXF band down  (20 -> 17 -> 15 -> 12 -> 10 m is "up")
 *   - PAGE 2, tap on the right half of TFT1        : NCDXF band up
 *   - PAGE 2, long press on the right part of TFT2 : clock digits: normal <-> SAN
 *   - PAGE 2, two fingers at once, one on the left and one on the right part of TFT2 : clock UTC <-> local time
 *
 * Data (downloaded in a background task, the UI never blocks):
 *   - NTP sync of the RTC (UTC) + drift measurement + temperature/drift RTC correction
 *   - MUF(3000), foF2 and foE from the KC2G ionosonde network (PQ052, fallback SO148)
 *   - K index and SFI from hamqsl.com
 *   - LUF is estimated from foE / MUF / foF2 (see estimate_luf())
 *   - NCDXF beacon schedule is computed from the RTC (UTC)
 *
 * Required libraries (all are in the lib/ folder of the repository
 * https://github.com/Xinyuan-LilyGO/T-Touch_Bar - copy them to Arduino/libraries):
 *   - T-0.99TFT      (GC9D01N driver, file TFT_GC9D01N.h)
 *   - Arduino-FT6336U (touch, file FT6336U.h)
 *   - lvgl           (8.3.x - NOT version 9)
 *   - lv_conf.h      (next to the lvgl folder; has the needed Montserrat fonts enabled)
 *
 * Arduino IDE: board "ESP32S3 Dev Module", Flash Size 16MB.
 * ESP32 core (Boards Manager): 2.0.x - the driver uses ledcSetup()/ledcAttachPin(),
 * which do not exist in core 3.x.
 */

#include <Arduino.h>
#include <SPI.h>
#include <time.h>
#include <sys/time.h>
#include <math.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <esp_timer.h>
#include <esp_sntp.h>
#include <Preferences.h>
#include <TFT_GC9D01N.h>   // defines e.g. TFT1_CS=14, TFT2_CS=13, TFT_WIDTH=40, TFT_HEIGHT=160
#include <FT6336U.h>
#include <lvgl.h>

// ----------------------------------------------------------------------------
//  User settings
// ----------------------------------------------------------------------------
#define WIFI_SSID        "YOUR_WIFI_SSID"
#define WIFI_PASSWORD    "YOUR_WIFI_PASSWORD"
#define WIFI_TIMEOUT_MS  20000UL

// The RTC always runs on UTC and the PAGE 2 clock starts in UTC. A two-finger touch on TFT2
// switches it to local time (this time zone) and back. Beacons always use UTC.
// The local time zone is also used for the download window below.
#define TZ_LOCAL_STRING  "CET-1CEST,M3.5.0,M10.5.0/3"

static const char *NTP_SERVER_1 = "tempus2.gum.gov.pl";
static const char *NTP_SERVER_2 = "pl.pool.ntp.org";
#define NTP_DAILY_HOUR_UTC  7        // daily NTP sync + drift measurement at HH:15 UTC

// Data downloads (ionosonde, K/SFI) happen only in this window of the day, in LOCAL time
// (TZ_LOCAL_STRING). TO is exclusive: 8..24 = 08:00-23:59 local.
// Ionosonde data (MUF/foF2/foE) is fetched every 30 min (HH:15, HH:45), K and SFI every hour (HH:45).
// Outside the window nothing is downloaded (except the first session after power-up and the daily NTP sync).
#define DOWNLOAD_HOUR_FROM  8
#define DOWNLOAD_HOUR_TO    24

// KC2G ionosonde stations: the primary one and a fallback (taken from the original program)
static const char *IONO_URL         = "https://prop.kc2g.com/api/stations.json";
static const char *STATION_PRIMARY  = "PQ052";   // Pruhonice, Czechia
static const char *STATION_FALLBACK = "SO148";   // Sopron, Hungary
static const char *INDICES_URL      = "https://www.hamqsl.com/solarxml.php";
static const char *HTTP_USER_AGENT  = "ESP32-SpaceClock";

// If a download fails, the last good values stay on the screen for this long, then "--" is shown
#define IONO_STALE_MS   (3UL  * 3600UL * 1000UL)  // MUF / LUF (ionosonde data): 3 h
#define INDICES_STALE_MS (12UL * 3600UL * 1000UL) // K and SFI: 12 h

// RTC temperature compensation (from the original program). These constants were tuned for
// another board/CPU - re-calibrate them for this one (see rtcCorrection()).
#define RTC_TEMP_REF_C  38.0f
#define RTC_TEMP_COEF   1.0f                     // ms per degree C per hour

#define LONG_PRESS_MS   600                      // long press threshold on the clock

// ----------------------------------------------------------------------------
//  Pins and board geometry
// ----------------------------------------------------------------------------
#define I2C_SDA       10
#define I2C_SCL       11
#define INT_N_PIN     12
#define RST_N_PIN     9
#define TOUCH_CE_PIN  39                        // as in the official LilyGO examples
#define TFT1_EN { digitalWrite(TFT2_CS, HIGH); digitalWrite(TFT1_CS, LOW);  }
#define TFT2_EN { digitalWrite(TFT1_CS, HIGH); digitalWrite(TFT2_CS, LOW);  }

// Native buffer: both 40x160 panels one below the other = 40 x 320.
// LVGL rotates it in software by 90 degrees -> logical landscape screen 320 x 40.
static const uint32_t PHYS_W = 40;
static const uint32_t PHYS_H = 320;
static const lv_coord_t UI_W = 320;             // after rotation
static const lv_coord_t UI_H = 40;
static const lv_coord_t HALF_W = UI_W / 2;      // width of one display (160)

#define UI_ROTATION LV_DISP_ROT_90              // as in the official landscape examples
                                                // (if the text is upside down: LV_DISP_ROT_270)
#define BACKLIGHT_LEVEL 255                     // 0..255

// FT6336U touch: tp.x is the SHORT axis (0..39), tp.y is the LONG axis of the bar (as in the
// official examples: y > 165 => subtract 40, because there is a gap of about 40 points between
// the panels). Region y < 180 = TFT1 (right), y >= 180 = TFT2 (left). If it is the other way
// round, set TOUCH_FLIP to 1.
#define TOUCH_FLIP 0
#define TOUCH_SPLIT_Y 180
#define TOUCH_HIGH_PANEL_START_Y 200            // raw y where the upper panel starts (SPLIT + gap/2)

// ----------------------------------------------------------------------------
//  Look
// ----------------------------------------------------------------------------
// page 1 - navy
#define COL_BLUE_TOP     0x1A3C94
#define COL_BLUE_BOTTOM  0x08184A
#define COL_BLUE_BORDER  0x4F7FE0
#define COL_BLUE_CAPTION 0x93B8F2               // LUF/MUF/K/SFI captions
// page 2 - dark green
#define COL_GREEN_TOP     0x1C6B3C
#define COL_GREEN_BOTTOM  0x06301A
#define COL_GREEN_BORDER  0x4FCB82
#define COL_GREEN_CAPTION 0x9BE3B6

#define COL_VALUE      0xFFFFFF
#define COL_UNIT       0xFFC857                 // amber - "MHz"

#define CARD_W   HALF_W                         // card covers the whole display width
#define CARD_H   UI_H                           // and the whole height (no margin)
#define CARD_R   10                             // corner radius

#define FONT_CAPTION  (&lv_font_montserrat_10)  // LUF / MUF / K / SFI captions
#define FONT_VALUE    (&lv_font_montserrat_26)  // numbers
#define FONT_UNIT     (&lv_font_montserrat_16)  // "MHz"
#define FONT_DASH     (&lv_font_montserrat_26)

#if !LV_FONT_MONTSERRAT_10 || !LV_FONT_MONTSERRAT_16 || !LV_FONT_MONTSERRAT_26
#error "Enable Montserrat fonts 10, 16 and 26 in lv_conf.h (or use lv_conf.h from the T-Touch_Bar/lib repository folder)"
#endif

// Band caption on PAGE 2: one size larger than FONT_CAPTION (10 -> 12)
#if LV_FONT_MONTSERRAT_12
#define FONT_BAND  (&lv_font_montserrat_12)
#elif LV_FONT_MONTSERRAT_14
#define FONT_BAND  (&lv_font_montserrat_14)
#warning "LV_FONT_MONTSERRAT_12 is disabled in lv_conf.h - using 14 for the band caption"
#else
#define FONT_BAND  (&lv_font_montserrat_16)
#warning "LV_FONT_MONTSERRAT_12 is disabled in lv_conf.h - using 16 for the band caption"
#endif

// ----------------------------------------------------------------------------
//  Shared data (written by the network task, read by the UI)
// ----------------------------------------------------------------------------
struct SpaceData {
    float    fof2, mufd, foe;     // MHz, NAN when missing
    int      k, sfi;
    bool     ionoOk, idxOk;
    uint32_t ionoMs, idxMs;       // millis() of the last successful download
};
static SpaceData      g_data = { NAN, NAN, NAN, -1, -1, false, false, 0, 0 };
static volatile bool  g_dirty = false;                 // new data waiting to be displayed
static portMUX_TYPE   g_mux = portMUX_INITIALIZER_UNLOCKED;

// ----------------------------------------------------------------------------
//  NCDXF beacons
// ----------------------------------------------------------------------------
static const char *ncdxfBeacon[18] = {
    "4U1UN", "VE8AT", "W6WX", "KH6RS", "ZL6B", "VK6RBP", "JA2IGY", "RR9O", "VR2B",
    "4S7B", "ZS6DN", "5Z4B", "4X6TU", "OH2B", "CS3B", "LU4AA", "OA4B", "YV5B"
};
// Bands in order of rising frequency (14.100, 18.110, 21.150, 24.930, 28.200 MHz).
// On every band the schedule is the 20 m one shifted by "offset" 10-second slots.
static const char *bandName[5]   = { "20m", "17m", "15m", "12m", "10m" };
static const int   bandOffset[5] = {  0,     1,     2,     3,     4    };
static int bandIdx = 0;

// ----------------------------------------------------------------------------
//  Digits in the SAN system (5x8 bitmaps, drawn with rectangles)
// ----------------------------------------------------------------------------
static const uint8_t SAN_DIGITS[10][8] = {
    { 0b11111, 0b11111, 0b11011, 0b11011, 0b11011, 0b11011, 0b11111, 0b11111 },  // 0
    { 0b00110, 0b00110, 0b00110, 0b00110, 0b00110, 0b00110, 0b00110, 0b00110 },  // 1
    { 0b11111, 0b11111, 0b00000, 0b00000, 0b00000, 0b00000, 0b11111, 0b11111 },  // 2
    { 0b11111, 0b11111, 0b00011, 0b00011, 0b00011, 0b00011, 0b11111, 0b11111 },  // 3
    { 0b11011, 0b11011, 0b11011, 0b11011, 0b11011, 0b11011, 0b11111, 0b11111 },  // 4
    { 0b11000, 0b11000, 0b11000, 0b11000, 0b11000, 0b11000, 0b11111, 0b11111 },  // 5
    { 0b11111, 0b11111, 0b11000, 0b11000, 0b11000, 0b11000, 0b11000, 0b11000 },  // 6
    { 0b11111, 0b11111, 0b00011, 0b00011, 0b00011, 0b00011, 0b00011, 0b00011 },  // 7
    { 0b11111, 0b11111, 0b11011, 0b11011, 0b11011, 0b11011, 0b11011, 0b11011 },  // 8
    { 0b00011, 0b00011, 0b00011, 0b00011, 0b00011, 0b00011, 0b11111, 0b11111 }   // 9
};
#define SAN_CELL 3                              // size of one bitmap pixel on the screen
#define SAN_GAP  3                              // gap between characters
static uint8_t sanDigit[6] = { 0, 0, 0, 0, 0, 0 };
static bool    useSan   = false;
static bool    useLocal = false;                // false = clock shows UTC, true = local time

// Touch regions. NOTE: must stay above the first function - the Arduino IDE inserts
// auto-generated function prototypes there and they need this type.
enum TouchRegion { REG_TFT2_LEFT, REG_TFT2_RIGHT, REG_TFT1_LEFT, REG_TFT1_RIGHT };

// ----------------------------------------------------------------------------
TFT_GC9D01N_Class tft;
FT6336U           ft6336u(I2C_SDA, I2C_SCL, RST_N_PIN, INT_N_PIN);

static lv_disp_draw_buf_t draw_buf;
static lv_disp_drv_t      disp_drv;
static lv_color_t        *frame_buf = nullptr;

static lv_obj_t *cardBands, *cardSolar;         // page 1
static lv_obj_t *cardTime,  *cardBeacon;        // page 2
static lv_obj_t *lblLuf, *lblMuf, *lblK, *lblSfi;
static lv_obj_t *lblTime, *lblTimeCap, *sanBox, *lblBand, *lblBeacon;

static int page = 0;                            // 0 = page 1 (navy), 1 = page 2 (green)

// ----------------------------------------------------------------------------
//  LUF estimate (method supplied by the author)
// ----------------------------------------------------------------------------
struct IonoReading {
    double fof2;   // MHz, NAN if missing
    double mufd;   // MHz, NAN if missing
    double foe;    // MHz, NAN if missing
};

static double clamp_double(double val, double min_val, double max_val)
{
    if (val < min_val) return min_val;
    if (val > max_val) return max_val;
    return val;
}

static double estimate_luf(const IonoReading *r)
{
    if (r == NULL) return NAN;

    bool has_foe  = (!isnan(r->foe)  && r->foe  > 0.0);
    bool has_mufd = (!isnan(r->mufd) && r->mufd > 0.0);
    bool has_fof2 = (!isnan(r->fof2) && r->fof2 > 0.0);

    if (!has_foe && !has_mufd && !has_fof2) {
        return NAN;
    }

    double est = has_foe ? (1.8 * r->foe) : 2.2;
    est = clamp_double(est, 1.5, 25.0);

    if (has_mufd && est > r->mufd) {
        est = r->mufd;
    } else if (has_fof2 && est > r->fof2 * 2.5) {
        est = r->fof2 * 2.5;
    }

    return est;
}

// ----------------------------------------------------------------------------
//  RTC: NTP sync, drift measurement, drift/temperature correction
// ----------------------------------------------------------------------------
#define MIN_VALID_EPOCH 1700000000L             // anything earlier means "RTC not set yet"

static Preferences prefs;
static int64_t drift   = 0;                     // last measured offset [ms]
static float   driftAv = 0;                     // accumulated drift correction [ms/day]
static int64_t lastSyncMonoUs = 0;

// SNTP callback: remembers the server time and our monotonic clock at that moment
static volatile bool    ntpSyncReceived   = false;
static volatile int64_t ntpServerTimeUs   = 0;
static volatile int64_t ntpCallbackMonoUs = 0;

static void ntpSyncCallback(struct timeval *tv)
{
    if (tv == nullptr) {
        return;
    }
    const int64_t serverTimeUs   = ((int64_t)tv->tv_sec * 1000000LL) + tv->tv_usec;
    const int64_t callbackMonoUs = esp_timer_get_time();
    // Store the data first, set the flag last.
    ntpServerTimeUs   = serverTimeUs;
    ntpCallbackMonoUs = callbackMonoUs;
    ntpSyncReceived   = true;
}

static bool timeIsValid(time_t t)
{
    return t >= MIN_VALID_EPOCH;
}

// Several NTP measurements, drift = average offset. Only the daily sync (~24 h after the
// previous one) is folded into driftAv, because driftAv is expressed in ms per day.
// Returns true if the RTC was set by NTP at least once.
static bool syncTime(bool daily)
{
    if (WiFi.status() != WL_CONNECTED) {
        return false;
    }
    int64_t totalDriftMs = 0;
    int successfulMeasurements = 0;
    bool anySync = false;
    const int targetMeasurements = 4;
    const uint32_t timeoutMs = 5000;
    const int64_t prevSyncMonoUs = lastSyncMonoUs;

    for (int i = 0; i < targetMeasurements; i++) {
        ntpSyncReceived = false;
        struct timeval tvBefore;
        if (gettimeofday(&tvBefore, nullptr) != 0) {
            continue;                           // skip this measurement on error
        }
        const int64_t localBeforeUs = ((int64_t)tvBefore.tv_sec * 1000000LL) + tvBefore.tv_usec;
        const int64_t monoBeforeUs  = esp_timer_get_time();
        // Force a new synchronization with the NTP server
        configTzTime(TZ_LOCAL_STRING, NTP_SERVER_1, NTP_SERVER_2);
        uint32_t startMs = millis();
        while (!ntpSyncReceived && (uint32_t)(millis() - startMs) < timeoutMs) {
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        if (!ntpSyncReceived) {
            continue;                           // no packet within the timeout
        }
        anySync = true;
        const int64_t serverTimeUs    = ntpServerTimeUs;
        const int64_t callbackMonoUs  = ntpCallbackMonoUs;
        const int64_t localPredictedUs = localBeforeUs + (callbackMonoUs - monoBeforeUs);
        const int64_t offsetMs = (localPredictedUs - serverTimeUs) / 1000LL;
        // Reject an obviously wrong single result (e.g. the very first sync after power-up)
        if (llabs(offsetMs) >= 100000LL) {
            continue;
        }
        totalDriftMs += offsetMs;
        successfulMeasurements++;
        Serial.println(offsetMs);
        if (i < targetMeasurements - 1) {
            vTaskDelay(pdMS_TO_TICKS(50));      // do not overload the server
        }
    }
    if (anySync) {
        lastSyncMonoUs = esp_timer_get_time();
    }
    if (successfulMeasurements == 0) {
        return anySync;
    }
    drift = totalDriftMs / (int64_t)successfulMeasurements;
    Serial.print("[NTP] drift ");
    Serial.println((long)drift);
    if (drift < -60000 || drift > 60000) {
        drift = 0;
        Serial.println("[NTP] drift too large (over a minute), using 0");
    }
    // Fold the measurement into the daily drift estimate (only when ~24 h passed since the last sync)
    const int64_t elapsedUs = lastSyncMonoUs - prevSyncMonoUs;
    const bool intervalOk = (prevSyncMonoUs > 0) &&
                            (elapsedUs > 20LL * 3600LL * 1000000LL) &&
                            (elapsedUs < 28LL * 3600LL * 1000000LL);
    if (daily && intervalOk) {
        driftAv = driftAv + drift / 2;
        prefs.begin("spaceclock", false);
        prefs.putFloat("driftAv", driftAv);
        prefs.end();
        Serial.print("[NTP] driftAv = ");
        Serial.println(driftAv);
    }
    return true;
}

// Gently adjusts the system clock (the RTC) using adjtime()
static void compensateRTC(int driftMs)          // safe for +/- 35 min without overflow
{
    struct timeval adj;
    adj.tv_sec  = driftMs / 1000;
    adj.tv_usec = (driftMs % 1000) * 1000;
    // Normalization: tv_usec must be >= 0
    if (adj.tv_usec < 0) {
        adj.tv_sec -= 1;
        adj.tv_usec += 1000000;
    }
    adjtime(&adj, NULL);
}

// Called every 10 minutes: temperature compensation + daily drift, converted to a 10 min correction
static void rtcCorrection()
{
    float rc = temperatureRead();               // internal chip temperature
    if (rc <= 0 || rc > 80) rc = 25;            // sanity check
    float compensationTemp = roundf((RTC_TEMP_REF_C - rc) * RTC_TEMP_COEF);
    // compensationTemp is per hour -> /6 for 10 min; driftAv is per 24 h -> /144 for 10 min
    int calculatedDrift = (int)(-(compensationTemp / 6.0f) - (driftAv / 144.0f));
    Serial.print("[RTC] chip temp ");
    Serial.print(rc);
    Serial.print(" C, correction ");
    Serial.print(calculatedDrift);
    Serial.println(" ms");
    compensateRTC(calculatedDrift);
}

// ----------------------------------------------------------------------------
//  Download helpers
// ----------------------------------------------------------------------------
// Reads the number following the (quoted) JSON key, NAN if the key is missing or the value is not a number.
static float jsonNumber(const String &s, const char *key)
{
    int k = s.indexOf(key);
    if (k < 0) return NAN;
    int p = k + strlen(key);
    while (p < (int)s.length() && (s[p] == ' ' || s[p] == ':' || s[p] == '"')) p++;
    if (p >= (int)s.length()) return NAN;
    char c = s[p];
    if (!(isdigit((unsigned char)c) || c == '-' || c == '.')) return NAN;   // e.g. null
    return (float)atof(s.c_str() + p);
}

static String xmlTag(const String &xml, const char *tag)
{
    String open  = String("<") + tag + ">";
    String close = String("</") + tag + ">";
    int a = xml.indexOf(open);
    int b = xml.indexOf(close);
    if (a < 0 || b <= a) return "";
    String v = xml.substring(a + open.length(), b);
    v.trim();
    return v;
}

// Receives the (huge) stations.json as a stream - the whole file is never kept in RAM.
// It keeps a sliding window, finds the station codes and cuts out the JSON record around each.
// A record is delimited by "}, {" (as served by KC2G) or "},{" (compact JSON) between array
// elements; if neither is found nearby, a fixed window around the code is used.
class StationScanner : public Stream {
public:
    StationScanner(const char *primary, const char *secondary)
    {
        code_[0] = primary;
        code_[1] = secondary;
        for (int i = 0; i < 2; i++) { pos_[i] = -1; done_[i] = false; }
        win_.reserve(WINDOW_MAX + 1600);
    }
    bool          hasEntry(int i) const { return done_[i]; }
    const String &entry(int i)    const { return entry_[i]; }

    size_t write(const uint8_t *buf, size_t len) override
    {
        win_.concat((const char *)buf, len);
        for (int i = 0; i < 2; i++) scan(i);
        trim();
        return len;
    }
    size_t write(uint8_t b) override { return write(&b, 1); }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }

private:
    static const int AFTER_MAX       = 1200;    // max record length after the station code
    static const int BEFORE_MAX      = 500;     // max record length before the station code
    static const int BEFORE_FALLBACK = 300;
    static const int WINDOW_MAX      = 3000;
    static const int KEEP            = 800;

    void scan(int i)
    {
        if (done_[i]) return;
        if (pos_[i] < 0) {
            int idx = win_.indexOf(code_[i]);
            if (idx < 0) return;
            pos_[i] = idx;
        }
        const int idx = pos_[i];
        int end = sepAfter(idx);
        if (end < 0 || end - idx > AFTER_MAX) {
            if ((int)win_.length() - idx < AFTER_MAX) return;   // wait for more data
            end = idx + AFTER_MAX;
        }
        int start = sepBefore(idx);                              // index of the '{' that opens the record
        if (start < 0 || idx - start > BEFORE_MAX) {
            start = idx - BEFORE_FALLBACK;
            if (start < 0) start = 0;
        }
        entry_[i] = win_.substring(start, end);
        done_[i]  = true;
    }

    // First record separator after "from": index of its closing '}'; -1 if none
    int sepAfter(int from) const
    {
        int a = win_.indexOf("}, {", from);
        int b = win_.indexOf("},{", from);
        if (a < 0) return b;
        if (b < 0) return a;
        return (a < b) ? a : b;
    }

    // Last record separator before "from": index of the '{' that follows it; -1 if none
    int sepBefore(int from) const
    {
        int a = win_.lastIndexOf("}, {", from);
        int b = win_.lastIndexOf("},{", from);
        a = (a >= 0) ? a + 3 : -1;
        b = (b >= 0) ? b + 2 : -1;
        return (a > b) ? a : b;
    }

    void trim()
    {
        for (int i = 0; i < 2; i++) {
            if (pos_[i] >= 0 && !done_[i]) return;               // positions must stay valid
        }
        if ((int)win_.length() > WINDOW_MAX) {
            win_.remove(0, win_.length() - KEEP);
            for (int i = 0; i < 2; i++) pos_[i] = -1;
        }
    }

    const char *code_[2];
    int    pos_[2];
    bool   done_[2];
    String entry_[2];
    String win_;
};

// MUF(3000), foF2 and foE from the KC2G ionosonde network
static bool readIono()
{
    Serial.println("[IONO] download start");
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[IONO] no WiFi");
        return false;
    }
    WiFiClientSecure sslClient;
    sslClient.setInsecure();                    // skip CA verification (as in the original program)
    sslClient.setTimeout(30);
    HTTPClient http;
    http.setTimeout(30000);
    http.useHTTP10(true);                       // no chunked transfer encoding
    if (!http.begin(sslClient, IONO_URL)) {
        Serial.println("[IONO] http.begin() failed");
        return false;
    }
    http.addHeader("User-Agent", HTTP_USER_AGENT);
    http.addHeader("Accept", "application/json");
    int httpCode = http.GET();
    Serial.printf("[IONO] HTTP code: %d\n", httpCode);
    if (httpCode != HTTP_CODE_OK) {
        http.end();
        return false;
    }
    StationScanner scanner(STATION_PRIMARY, STATION_FALLBACK);
    http.writeToStream(&scanner);
    http.end();

    // Take all three values from ONE station: the primary one if it has a MUF, otherwise the fallback.
    const String *rec = nullptr;
    const char   *used = nullptr;
    for (int i = 0; i < 2 && !rec; i++) {
        if (!scanner.hasEntry(i)) continue;
        float m = jsonNumber(scanner.entry(i), "\"mufd\"");
        if (!isnan(m) && m > 0.5f) {
            rec  = &scanner.entry(i);
            used = (i == 0) ? STATION_PRIMARY : STATION_FALLBACK;
        }
    }
    if (!rec) {
        Serial.println("[IONO] no usable station record");
        return false;
    }
    const float mufd = jsonNumber(*rec, "\"mufd\"");
    float fof2 = jsonNumber(*rec, "\"fof2\"");
    float foe  = jsonNumber(*rec, "\"foe\"");
    if (!(fof2 > 0.5f)) fof2 = NAN;
    if (!(foe  > 0.0f)) foe  = NAN;
    Serial.printf("[IONO] station %s: MUF %.2f foF2 %.2f foE %.2f\n", used, mufd, fof2, foe);

    portENTER_CRITICAL(&g_mux);
    g_data.mufd   = mufd;
    g_data.fof2   = fof2;
    g_data.foe    = foe;
    g_data.ionoOk = true;
    g_data.ionoMs = millis();
    g_dirty       = true;
    portEXIT_CRITICAL(&g_mux);
    return true;
}

// K index and SFI from hamqsl.com
static bool readIndices()
{
    Serial.println("[IDX] download start");
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[IDX] no WiFi");
        return false;
    }
    WiFiClientSecure sslClient;
    sslClient.setInsecure();
    sslClient.setTimeout(15);
    HTTPClient http;
    http.setTimeout(15000);
    if (!http.begin(sslClient, INDICES_URL)) {
        Serial.println("[IDX] http.begin() failed");
        return false;
    }
    http.addHeader("User-Agent", HTTP_USER_AGENT);
    http.addHeader("Accept", "application/xml");
    int httpCode = http.GET();
    Serial.printf("[IDX] HTTP code: %d\n", httpCode);
    if (httpCode != HTTP_CODE_OK) {
        http.end();
        return false;
    }
    String xml = http.getString();
    http.end();

    String sSfi = xmlTag(xml, "solarflux");
    String sK   = xmlTag(xml, "kindex");
    if (sSfi.length() == 0 || sK.length() == 0) {
        Serial.println("[IDX] incomplete data");
        return false;
    }
    const int sfi = sSfi.toInt();
    const int k   = sK.toInt();
    Serial.printf("[IDX] SFI %d K %d\n", sfi, k);
    if (sfi <= 0 || k < 0 || k > 9) return false;

    portENTER_CRITICAL(&g_mux);
    g_data.sfi   = sfi;
    g_data.k     = k;
    g_data.idxOk = true;
    g_data.idxMs = millis();
    g_dirty      = true;
    portEXIT_CRITICAL(&g_mux);
    return true;
}

// ----------------------------------------------------------------------------
//  Network task (core 0) - the UI never waits for the network
// ----------------------------------------------------------------------------
enum : uint32_t {
    REQ_NTP     = 1,     // set the RTC from NTP
    REQ_DAILY   = 2,     // together with REQ_NTP: this is the daily sync (update the drift estimate)
    REQ_IONO    = 4,     // MUF / foF2 / foE
    REQ_INDICES = 8      // K / SFI
};
static TaskHandle_t  netTaskHandle = nullptr;
static volatile bool netBusy = false;

static void requestNet(uint32_t req)
{
    if (netTaskHandle) xTaskNotify(netTaskHandle, req, eSetBits);
}

static bool connectToWiFi()
{
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.print("[WIFI] connecting");
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && (uint32_t)(millis() - t0) < WIFI_TIMEOUT_MS) {
        vTaskDelay(pdMS_TO_TICKS(100));
        Serial.print(".");
    }
    Serial.println();
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[WIFI] connection failed");
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
        return false;
    }
    // Wait for the IP address
    t0 = millis();
    while (WiFi.localIP() == IPAddress(0, 0, 0, 0) && (uint32_t)(millis() - t0) < 500) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    Serial.println("[WIFI] connected");
    return true;
}

static void runNetSession(uint32_t req)
{
    Serial.println("========== WIFI SESSION START ==========");
    if (connectToWiFi()) {
        if (req & REQ_NTP) {
            syncTime((req & REQ_DAILY) != 0);
            Serial.println("[NTP] sync done");
        }
        if (req & REQ_IONO) {
            bool ok = false;
            for (int i = 0; i < 3 && !ok; i++) {
                ok = readIono();
                if (!ok && i < 2) vTaskDelay(pdMS_TO_TICKS(1000));
            }
        }
        if (req & REQ_INDICES) {
            bool ok = false;
            for (int i = 0; i < 3 && !ok; i++) {
                ok = readIndices();
                if (!ok && i < 2) vTaskDelay(pdMS_TO_TICKS(1000));
            }
        }
        WiFi.disconnect(true);
        WiFi.mode(WIFI_OFF);
    }
    Serial.println("========== WIFI SESSION END ==========");
}

static void netTask(void *)
{
    for (;;) {
        uint32_t req = 0;
        xTaskNotifyWait(0, 0xFFFFFFFFUL, &req, portMAX_DELAY);
        netBusy = true;
        runNetSession(req);
        netBusy = false;
    }
}

// ----------------------------------------------------------------------------
//  Writing a block of pixels to one of the panels (rows counted in the panel's own system)
// ----------------------------------------------------------------------------
static void pushRows(uint8_t panel, int32_t x1, int32_t x2, int32_t ya, int32_t yb, const uint16_t *px)
{
    if (panel == 1) { TFT1_EN } else { TFT2_EN }

    tft.BlockWrite(x1, x2, ya, yb);

    const uint32_t count = (uint32_t)(x2 - x1 + 1) * (uint32_t)(yb - ya + 1);
    SPI.beginTransaction(SPISettings(SPI_FREQUENCY, MSBFIRST, SPI_MODE0));
    DC_D;
    for (uint32_t i = 0; i < count; i++) {
        SPI.write16(px[i]);
    }
    SPI.endTransaction();
}

// The area from LVGL is in the native 40x320 system: rows 0..159 -> panel 1, 160..319 -> panel 2
static void my_disp_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p)
{
    const uint16_t *px = (const uint16_t *)color_p;
    const int32_t   w  = area->x2 - area->x1 + 1;

    if (area->y1 < TFT_HEIGHT) {
        const int32_t yEnd = (area->y2 < TFT_HEIGHT) ? area->y2 : (TFT_HEIGHT - 1);
        pushRows(1, area->x1, area->x2, area->y1, yEnd, px);
        px += (uint32_t)(yEnd - area->y1 + 1) * w;
    }
    if (area->y2 >= TFT_HEIGHT) {
        const int32_t yStart = (area->y1 > TFT_HEIGHT) ? area->y1 : TFT_HEIGHT;
        pushRows(2, area->x1, area->x2, yStart - TFT_HEIGHT, area->y2 - TFT_HEIGHT, px);
    }

    lv_disp_flush_ready(drv);
}

static void lvgl_port_init()
{
    lv_init();

    frame_buf = (lv_color_t *)heap_caps_malloc(sizeof(lv_color_t) * PHYS_W * PHYS_H,
                                               MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
    if (!frame_buf) {
        while (true) { delay(1000); }           // out of memory - nothing more we can do
    }
    lv_disp_draw_buf_init(&draw_buf, frame_buf, NULL, PHYS_W * PHYS_H);

    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res    = PHYS_W;
    disp_drv.ver_res    = PHYS_H;
    disp_drv.flush_cb   = my_disp_flush;
    disp_drv.draw_buf   = &draw_buf;
    disp_drv.sw_rotate  = 1;
    disp_drv.rotated    = UI_ROTATION;
    lv_disp_drv_register(&disp_drv);
}

// ----------------------------------------------------------------------------
//  Building the user interface
// ----------------------------------------------------------------------------
static lv_obj_t *makeCard(lv_coord_t x, uint32_t top, uint32_t bottom, uint32_t border)
{
    lv_obj_t *c = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(c);
    lv_obj_set_size(c, CARD_W, CARD_H);
    lv_obj_set_pos(c, x, 0);

    lv_obj_set_style_radius(c, CARD_R, 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(c, lv_color_hex(top), 0);
    lv_obj_set_style_bg_grad_color(c, lv_color_hex(bottom), 0);
    lv_obj_set_style_bg_grad_dir(c, LV_GRAD_DIR_VER, 0);
    lv_obj_set_style_border_width(c, 1, 0);
    lv_obj_set_style_border_color(c, lv_color_hex(border), 0);
    lv_obj_set_style_border_opa(c, LV_OPA_COVER, 0);
    lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return c;
}

static lv_obj_t *makeLabel(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, text);
    return l;
}

// Block: caption (e.g. "LUF") at the top edge of the card, a large value below it (e.g. "3.5").
// Returns the value label; the caption label is returned through capOut (may be nullptr).
static lv_obj_t *makeBlock(lv_obj_t *parent, const char *caption, lv_coord_t width, uint32_t capColor,
                           lv_obj_t **capOut)
{
    lv_obj_t *b = lv_obj_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, width, CARD_H - 2);          // -2 = 1 px border on each side
    lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *cap = makeLabel(b, FONT_CAPTION, capColor, caption);
    lv_obj_align(cap, LV_ALIGN_TOP_MID, 0, 0);
    if (capOut) *capOut = cap;

    lv_obj_t *val = makeLabel(b, FONT_VALUE, COL_VALUE, "--");
    lv_obj_align(val, LV_ALIGN_BOTTOM_MID, 0, 1);
    return val;                                     // returns the value label
}

// Custom drawing of the SAN digits: HH:MM:SS made of rectangles
static void sanDrawCb(lv_event_t *e)
{
    lv_obj_t      *obj = lv_event_get_target(e);
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);

    lv_area_t box;
    lv_obj_get_coords(obj, &box);

    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_color = lv_color_hex(COL_VALUE);
    dsc.bg_opa   = LV_OPA_COVER;
    dsc.radius   = 0;

    const int totalW = 6 * (5 * SAN_CELL) + 2 * SAN_CELL + 7 * SAN_GAP;
    int x = box.x1 + ((int)lv_area_get_width(&box) - totalW) / 2;
    const int y0 = box.y1 + ((int)lv_area_get_height(&box) - 8 * SAN_CELL) / 2;

    for (int pos = 0; pos < 8; pos++) {
        if (pos == 2 || pos == 5) {                 // colon: two dots
            const int rows[2] = { 2, 5 };
            for (int r = 0; r < 2; r++) {
                lv_area_t a;
                a.x1 = x;
                a.x2 = x + SAN_CELL - 1;
                a.y1 = y0 + rows[r] * SAN_CELL;
                a.y2 = a.y1 + SAN_CELL - 1;
                lv_draw_rect(ctx, &dsc, &a);
            }
            x += SAN_CELL + SAN_GAP;
        } else {
            const int di = (pos < 2) ? pos : ((pos < 5) ? pos - 1 : pos - 2);
            const uint8_t *bmp = SAN_DIGITS[sanDigit[di]];
            for (int row = 0; row < 8; row++) {
                int col = 0;
                while (col < 5) {                   // one rectangle per run of set pixels
                    if (bmp[row] & (1 << (4 - col))) {
                        int run = 1;
                        while (col + run < 5 && (bmp[row] & (1 << (4 - col - run)))) run++;
                        lv_area_t a;
                        a.x1 = x + col * SAN_CELL;
                        a.x2 = x + (col + run) * SAN_CELL - 1;
                        a.y1 = y0 + row * SAN_CELL;
                        a.y2 = a.y1 + SAN_CELL - 1;
                        lv_draw_rect(ctx, &dsc, &a);
                        col += run;
                    } else {
                        col++;
                    }
                }
            }
            x += 5 * SAN_CELL + SAN_GAP;
        }
    }
}

// Shows the page's cards, hides the others
static void showPage(int p)
{
    page = p;
    const bool first = (p == 0);
    if (first) { lv_obj_clear_flag(cardBands, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(cardSolar, LV_OBJ_FLAG_HIDDEN);
                 lv_obj_add_flag(cardTime, LV_OBJ_FLAG_HIDDEN);    lv_obj_add_flag(cardBeacon, LV_OBJ_FLAG_HIDDEN); }
    else       { lv_obj_add_flag(cardBands, LV_OBJ_FLAG_HIDDEN);   lv_obj_add_flag(cardSolar, LV_OBJ_FLAG_HIDDEN);
                 lv_obj_clear_flag(cardTime, LV_OBJ_FLAG_HIDDEN);  lv_obj_clear_flag(cardBeacon, LV_OBJ_FLAG_HIDDEN); }
}

static void buildUi()
{
    lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(lv_scr_act(), LV_OPA_COVER, 0);
    lv_obj_clear_flag(lv_scr_act(), LV_OBJ_FLAG_SCROLLABLE);

    // ---- Page 1 (navy) ----
    // TFT2 (left): LUF - MUF  MHz
    cardBands = makeCard(0, COL_BLUE_TOP, COL_BLUE_BOTTOM, COL_BLUE_BORDER);
    lblLuf = makeBlock(cardBands, "LUF", 40, COL_BLUE_CAPTION, nullptr);
    lv_obj_t *dash = makeLabel(cardBands, FONT_DASH, COL_BLUE_CAPTION, "-");
    lv_obj_set_style_translate_y(dash, 4, 0);       // align to the height of the digits
    lblMuf = makeBlock(cardBands, "MUF", 30, COL_BLUE_CAPTION, nullptr);
    lv_obj_t *unit = makeLabel(cardBands, FONT_UNIT, COL_UNIT, "MHz");
    lv_obj_set_style_translate_y(unit, 6, 0);       // vertically centered against the LUF-MUF digits

    // TFT1 (right): K  SFI
    cardSolar = makeCard(HALF_W, COL_BLUE_TOP, COL_BLUE_BOTTOM, COL_BLUE_BORDER);
    lblK   = makeBlock(cardSolar, "K", 30, COL_BLUE_CAPTION, nullptr);
    lblSfi = makeBlock(cardSolar, "SFI", 50, COL_BLUE_CAPTION, nullptr);

    // ---- Page 2 (dark green) ----
    // TFT2 (left): RTC clock (normal font digits or SAN digits)
    cardTime = makeCard(0, COL_GREEN_TOP, COL_GREEN_BOTTOM, COL_GREEN_BORDER);
    lblTime = makeBlock(cardTime, "RTC UTC", 150, COL_GREEN_CAPTION, &lblTimeCap);
    lv_label_set_text(lblTime, "--:--:--");
    lv_obj_t *timeBlock = lv_obj_get_parent(lblTime);
    sanBox = lv_obj_create(timeBlock);              // SAN digits: same place as the value label
    lv_obj_remove_style_all(sanBox);
    lv_obj_set_size(sanBox, 150, 26);
    lv_obj_align(sanBox, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_clear_flag(sanBox, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(sanBox, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(sanBox, sanDrawCb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_flag(sanBox, LV_OBJ_FLAG_HIDDEN);

    // TFT1 (right): NCDXF band (caption, larger font) + beacon transmitting now (value)
    cardBeacon = makeCard(HALF_W, COL_GREEN_TOP, COL_GREEN_BOTTOM, COL_GREEN_BORDER);
    lblBeacon = makeBlock(cardBeacon, bandName[bandIdx], 150, COL_GREEN_CAPTION, &lblBand);
    lv_obj_set_style_text_font(lblBand, FONT_BAND, 0);
    lv_label_set_text(lblBeacon, "--");

    showPage(0);
}

// ----------------------------------------------------------------------------
//  Updating the values
// ----------------------------------------------------------------------------
// 3.5 -> "3.5", 7.0 -> "7"; invalid -> "--"
static void fmtFreq(char *out, size_t n, float v, int decimals)
{
    if (isnan(v) || v <= 0) {
        snprintf(out, n, "--");
        return;
    }
    snprintf(out, n, "%.*f", decimals, v);
    size_t len = strlen(out);
    if (decimals > 0 && len > 2 && out[len - 1] == '0' && out[len - 2] == '.') out[len - 2] = '\0';
}

// K: 0-2 quiet (green), 3-4 unsettled (yellow), 5+ storm (red)
static uint32_t kColor(int k)
{
    if (k < 0)  return COL_VALUE;
    if (k <= 2) return 0x4ADE80;
    if (k <= 4) return 0xFACC15;
    return 0xF87171;
}

static void showSolarData(float lufMHz, float mufMHz, int k, int sfiValue)
{
    char buf[12];

    fmtFreq(buf, sizeof(buf), lufMHz, (lufMHz < 10.0f) ? 1 : 0);   // the block is narrow: no decimals from 10 MHz
    lv_label_set_text(lblLuf, buf);

    fmtFreq(buf, sizeof(buf), mufMHz, 0);
    lv_label_set_text(lblMuf, buf);

    if (k >= 0) snprintf(buf, sizeof(buf), "%d", k); else snprintf(buf, sizeof(buf), "--");
    lv_label_set_text(lblK, buf);
    lv_obj_set_style_text_color(lblK, lv_color_hex(kColor(k)), 0);

    if (sfiValue > 0) snprintf(buf, sizeof(buf), "%d", sfiValue); else snprintf(buf, sizeof(buf), "--");
    lv_label_set_text(lblSfi, buf);
}

// Takes freshly downloaded data (or notices that it got stale), computes LUF and refreshes page 1
static void refreshSolar()
{
    SpaceData d;
    bool fresh;
    portENTER_CRITICAL(&g_mux);
    d = g_data;
    fresh = g_dirty;
    g_dirty = false;
    portEXIT_CRITICAL(&g_mux);

    const uint32_t nowMs = millis();
    const bool ionoOk = d.ionoOk && (uint32_t)(nowMs - d.ionoMs) < IONO_STALE_MS;
    const bool idxOk  = d.idxOk  && (uint32_t)(nowMs - d.idxMs)  < INDICES_STALE_MS;

    static int lastState = -1;
    const int state = (ionoOk ? 2 : 0) + (idxOk ? 1 : 0);
    if (!fresh && state == lastState) return;
    lastState = state;

    float luf = NAN, muf = NAN;
    if (ionoOk) {
        IonoReading r = { d.fof2, d.mufd, d.foe };
        luf = (float)estimate_luf(&r);
        muf = d.mufd;
    }
    showSolarData(luf, muf, idxOk ? d.k : -1, idxOk ? d.sfi : -1);
}

// Applies "normal digits" / "SAN digits" to the visible objects
static void applyClockMode(bool valid)
{
    if (useSan && valid) {
        lv_obj_add_flag(lblTime, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(sanBox, LV_OBJ_FLAG_HIDDEN);
        lv_obj_invalidate(sanBox);
    } else {
        lv_obj_clear_flag(lblTime, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(sanBox, LV_OBJ_FLAG_HIDDEN);
    }
}

// Only reads and displays the system time (the RTC). Setting/correcting it is done elsewhere.
static void updateClock()
{
    static time_t lastKey = (time_t)-1;
    static bool   lastSan = false;
    static bool   lastLocal = false;
    const time_t now   = time(nullptr);
    const bool   valid = timeIsValid(now);
    const time_t key   = valid ? now : 0;
    if (key == lastKey && useSan == lastSan && useLocal == lastLocal) return;    // refresh only once per second
    const bool modeChanged = (useSan != lastSan) || (lastKey == (time_t)-1) || ((key == 0) != (lastKey == 0));
    if (useLocal != lastLocal || lastKey == (time_t)-1) {
        lv_label_set_text(lblTimeCap, useLocal ? "RTC LOCAL" : "RTC UTC");
    }
    lastKey   = key;
    lastSan   = useSan;
    lastLocal = useLocal;

    if (!valid) {
        lv_label_set_text(lblTime, "--:--:--");
        applyClockMode(false);
        return;
    }

    struct tm t;
    if (useLocal) localtime_r(&now, &t);                // local time zone (TZ_LOCAL_STRING)
    else          gmtime_r(&now, &t);                   // UTC
    if (useSan) {
        sanDigit[0] = t.tm_hour / 10; sanDigit[1] = t.tm_hour % 10;
        sanDigit[2] = t.tm_min  / 10; sanDigit[3] = t.tm_min  % 10;
        sanDigit[4] = t.tm_sec  / 10; sanDigit[5] = t.tm_sec  % 10;
        lv_obj_invalidate(sanBox);
    } else {
        char buf[12];
        snprintf(buf, sizeof(buf), "%02d:%02d:%02d", t.tm_hour, t.tm_min, t.tm_sec);
        lv_label_set_text(lblTime, buf);
    }
    if (modeChanged) applyClockMode(true);
}

// Which NCDXF beacon is transmitting now on the selected band (from the RTC, UTC).
// Slot = 10 s, 18 slots per 3-minute cycle starting at minute 0, 3, 6, ...
// On 20 m beacon number "slot" transmits, on the next bands the one that was on 20 m 1, 2, 3, 4 slots earlier.
static void updateBeacon(bool force)
{
    static time_t lastSec = (time_t)-1;
    const time_t now = time(nullptr);
    if (!force && now == lastSec) return;
    lastSec = now;

    const char *cs = "--";
    if (timeIsValid(now)) {
        struct tm t;
        gmtime_r(&now, &t);
        const int slot20 = (((t.tm_min * 60) + t.tm_sec) / 10) % 18;
        const int idx = (slot20 + 18 - bandOffset[bandIdx]) % 18;
        cs = ncdxfBeacon[idx];
    }
    static char lastCs[12] = "";
    if (force || strcmp(lastCs, cs) != 0) {
        strncpy(lastCs, cs, sizeof(lastCs) - 1);
        lv_label_set_text(lblBeacon, cs);
    }
}

static void bandStep(int dir)
{
    bandIdx = (bandIdx + dir + 5) % 5;
    lv_label_set_text(lblBand, bandName[bandIdx]);
    updateBeacon(true);
}

// ----------------------------------------------------------------------------
//  Scheduling (UTC): network sessions every :15 and :45, RTC correction every 10 min
// ----------------------------------------------------------------------------
static void scheduler()
{
    static int lastNetToken   = -1;
    static int lastCalToken   = -1;
    static uint32_t lastRetry = 0;

    const time_t now = time(nullptr);
    if (!timeIsValid(now)) {
        // RTC not set (WiFi was down at start-up): try again every minute
        if (!netBusy && (uint32_t)(millis() - lastRetry) > 60000UL) {
            lastRetry = millis();
            requestNet(REQ_NTP | REQ_IONO | REQ_INDICES);
        }
        return;
    }

    struct tm t;
    gmtime_r(&now, &t);
    const int token = t.tm_yday * 1440 + t.tm_hour * 60 + t.tm_min;

    struct tm lt;                                             // local hour of the day (TZ_LOCAL_STRING)
    localtime_r(&now, &lt);
    const bool inWindow = (lt.tm_hour >= DOWNLOAD_HOUR_FROM && lt.tm_hour < DOWNLOAD_HOUR_TO);

    if (token != lastNetToken) {
        uint32_t req = 0;
        if (inWindow) {
            if (t.tm_min == 15 || t.tm_min == 45) req |= REQ_IONO;       // MUF/foF2/foE every 30 min
            if (t.tm_min == 45) req |= REQ_INDICES;                       // K/SFI every hour
            // first minute of the window: the data went stale overnight, refresh both at once
            if (lt.tm_hour == DOWNLOAD_HOUR_FROM && t.tm_min == 0) req |= REQ_IONO | REQ_INDICES;
        }
        if (t.tm_hour == NTP_DAILY_HOUR_UTC && t.tm_min == 15) req |= REQ_NTP | REQ_DAILY;
        if (req) {
            lastNetToken = token;
            requestNet(req);
        }
    }

    if (t.tm_min % 10 == 0 && token != lastCalToken) {
        lastCalToken = token;
        rtcCorrection();
    }
}

// ----------------------------------------------------------------------------
//  Touch
//    TFT2 (left):  short tap = switch page; long press on the right part = SAN digits (page 2);
//                  two fingers (left part + right part) = clock UTC <-> local (page 2)
//    TFT1 (right): page 2 only: left half = band down, right half = band up
// ----------------------------------------------------------------------------
static TouchRegion classifyTouch(int y)
{
    const bool lowPanel = (y < TOUCH_SPLIT_Y);                // panel at the low end of the Y axis
    int p = y - (lowPanel ? 0 : TOUCH_HIGH_PANEL_START_Y);    // position along the panel 0..159
    if (p < 0) p = 0;
    if (p > HALF_W - 1) p = HALF_W - 1;
#if TOUCH_FLIP
    const bool isTft2 = lowPanel;
    const int  xLocal = p;                                    // X grows with Y
#else
    const bool isTft2 = !lowPanel;
    const int  xLocal = (HALF_W - 1) - p;                     // X shrinks as Y grows
#endif
    const bool rightHalf = (xLocal >= HALF_W / 2);
    if (isTft2) return rightHalf ? REG_TFT2_RIGHT : REG_TFT2_LEFT;
    return rightHalf ? REG_TFT1_RIGHT : REG_TFT1_LEFT;
}

static void handleTouch()
{
    static bool        wasDown     = false;
    static uint32_t    pressMs     = 0;
    static bool        longHandled = false;
    static bool        twoFired    = false;
    static TouchRegion region      = REG_TFT2_LEFT;

    FT6336U_TouchPointType tp = ft6336u.scan();

    int idx = -1;                                   // first active point
    int active = 0;                                 // number of fingers on the glass
    if (tp.tp[0].status != release)      { idx = 0; active++; }
    if (tp.tp[1].status != release)      { if (idx < 0) idx = 1; active++; }

    const bool     down  = (idx >= 0);
    const uint32_t nowMs = millis();

    if (down && !wasDown) {                         // new touch (edge)
        region      = classifyTouch(tp.tp[idx].y);
        pressMs     = nowMs;
        longHandled = false;
        if (page == 1) {                            // band selection works at once on touch-down
            if (region == REG_TFT1_LEFT)  bandStep(-1);
            if (region == REG_TFT1_RIGHT) bandStep(+1);
        }
    }

    // Two fingers on TFT2, one on its left part and one on its right part: UTC <-> local time.
    // Fires once per gesture and cancels the tap / long press of this touch.
    if (active == 2) {
        const TouchRegion r0 = classifyTouch(tp.tp[0].y);
        const TouchRegion r1 = classifyTouch(tp.tp[1].y);
        const bool onTft2 = (r0 == REG_TFT2_LEFT || r0 == REG_TFT2_RIGHT) &&
                            (r1 == REG_TFT2_LEFT || r1 == REG_TFT2_RIGHT);
        if (onTft2) {
            longHandled = true;
            if (!twoFired && r0 != r1) {
                twoFired = true;
                if (page == 1) useLocal = !useLocal;
            }
        }
    } else if (active == 0) {
        twoFired = false;
    }

    if (down && !longHandled && (nowMs - pressMs) >= LONG_PRESS_MS) {
        longHandled = true;                         // after this the release is no longer a tap
        if (page == 1 && region == REG_TFT2_RIGHT) {
            useSan = !useSan;                       // SAN digits <-> normal digits
        }
    }

    if (!down && wasDown) {                         // release (edge)
        if (!longHandled && (region == REG_TFT2_LEFT || region == REG_TFT2_RIGHT)) {
            showPage(page == 0 ? 1 : 0);            // short tap on TFT2
        }
    }
    wasDown = down;
}

// ----------------------------------------------------------------------------
void setup()
{
    Serial.begin(115200);

    pinMode(TOUCH_CE_PIN, OUTPUT);
    digitalWrite(TOUCH_CE_PIN, HIGH);

    tft.begin();                                // init of both panels (CS1 and CS2 are then both LOW)
    tft.backlight(BACKLIGHT_LEVEL);

    pinMode(TFT1_CS, OUTPUT);
    pinMode(TFT2_CS, OUTPUT);
    digitalWrite(TFT1_CS, LOW);
    digitalWrite(TFT2_CS, LOW);
    delay(200);

    // Panel 2 is mounted the opposite way to panel 1 - scan direction as in the official examples
    TFT2_EN
    tft.writecommand(0x36);
    tft.writedata(0x00);

    ft6336u.begin();                            // touch (I2C)
    delay(200);

    TFT1_EN
    tft.DispColor(0, 0, TFT_WIDTH, TFT_HEIGHT, BLACK);
    TFT2_EN
    tft.DispColor(0, 0, TFT_WIDTH, TFT_HEIGHT, BLACK);

    lvgl_port_init();
    buildUi();
    showSolarData(NAN, NAN, -1, -1);

    // The RTC runs on UTC; the TZ variable only matters for localtime_r() (local clock, download window)
    setenv("TZ", TZ_LOCAL_STRING, 1);
    tzset();

    // Stored daily drift estimate (flash)
    prefs.begin("spaceclock", true);
    driftAv = prefs.getFloat("driftAv", 0.0f);
    prefs.end();
    Serial.print("[RTC] driftAv from flash = ");
    Serial.println(driftAv);

    sntp_set_time_sync_notification_cb(ntpSyncCallback);

    // Background network task; first session: set the RTC and download all the data
    xTaskCreatePinnedToCore(netTask, "net", 16384, NULL, 1, &netTaskHandle, 0);
    requestNet(REQ_NTP | REQ_IONO | REQ_INDICES);

    updateClock();
    updateBeacon(true);
}

void loop()
{
#if !LV_TICK_CUSTOM
    static uint32_t lastTick = 0;
    uint32_t now = millis();
    lv_tick_inc(now - lastTick);
    lastTick = now;
#endif
    handleTouch();
    updateClock();
    updateBeacon(false);
    refreshSolar();
    scheduler();
    lv_timer_handler();
    delay(5);
}
