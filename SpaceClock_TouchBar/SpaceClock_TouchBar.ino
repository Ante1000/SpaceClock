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
 *   - PAGE 2, long press on the right half of TFT2 : clock digits: normal <-> SAN
 *   - PAGE 2, long press on the left half of TFT2  : clock UTC <-> local time
 *   - two fingers held at once, one on TFT1 and one on TFT2 (1 s) : diagnostic mode (orange);
 *     long press on TFT1 leaves it; TFT2 left/right half dims/brightens the backlight
 *
 * Data (downloaded in a background task, the UI never blocks):
 *   - NTP sync of the RTC (UTC) + drift measurement + temperature/drift RTC correction
 *   - MUF(3000), foF2 and foE from the KC2G ionosonde network (PQ052, fallback SO148)
 *   - K index and SFI from hamqsl.com
 *   - LUF is estimated from foE / MUF / foF2 (see estimate_luf()); when foE is missing the label
 *     becomes "*LUF": a night model (P.372 noise table: month, UT hour; K, SFI) or the solar zenith angle + SFI by day (lufWithoutFoe())
 *   - NCDXF beacon schedule is computed from the RTC (UTC)
 *   - Storm warning (Open-Meteo, 5 points: QTH and ~18.5 km N/E/S/W): see "Storm detection" below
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
#include <esp_sleep.h>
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

// The RTC always runs on UTC and the PAGE 2 clock starts in UTC. A long press on the left
// half of TFT2 switches it to local time (this time zone) and back. Beacons always use UTC.
// The local time zone is also used for the download window below.
// set your local time parameters (POSIX TZ string):
#define TZ_LOCAL_STRING  "CET-1CEST,M3.5.0,M10.5.0/3"

// Time servers (NTP). Keep the pair that is closest to you, comment out the others.
static const char *NTP_SERVER_1 = "tempus2.gum.gov.pl";      // Poland (GUM)
static const char *NTP_SERVER_2 = "pl.pool.ntp.org";
// ...time server if your location is Europe (Germany: PTB, France: pool):
//static const char *NTP_SERVER_1 = "ptbtime1.ptb.de";
//static const char *NTP_SERVER_2 = "fr.pool.ntp.org";
// ...time server if your location is the Americas (USA: NIST, plus the regional pool):
//static const char *NTP_SERVER_1 = "time.nist.gov";
//static const char *NTP_SERVER_2 = "north-america.pool.ntp.org";   // South America: "south-america.pool.ntp.org"
// ...time server if your location is Asia (Japan: NICT, plus the regional pool):
//static const char *NTP_SERVER_1 = "ntp.nict.jp";
//static const char *NTP_SERVER_2 = "asia.pool.ntp.org";
// ...time server if your location is Australia / Oceania:
//static const char *NTP_SERVER_1 = "au.pool.ntp.org";
//static const char *NTP_SERVER_2 = "oceania.pool.ntp.org";
// Display off (backlight 0) from this local hour up to DOWNLOAD_HOUR_FROM (1..8 = 01:00-07:59 local)
#define DISPLAY_OFF_HOUR_FROM  1

// Light sleep between the loop passes (saves power): ONLY while the display is switched off (night hours,
// backlight 0), so the backlight PWM is not a problem. Never while WiFi is on / a network session runs
// or while a finger is on the glass.
// NOTE: light sleep drops the USB-CDC serial connection (use a board with a UART bridge or set to 0 while debugging).
#define LIGHT_SLEEP_ENABLE     1
#define LIGHT_SLEEP_SLICE_MS   30                // longest sleep: the touch panel is polled at least this often
#define NTP_DAILY_HOUR_UTC  8        // daily NTP sync + drift measurement at HH:15 UTC

// Data downloads (storm check, ionosonde, K/SFI) happen only in this window of the day, in LOCAL time
// (TZ_LOCAL_STRING). TO is exclusive: 8..24 = 08:00-23:59 local.
// Outside the window nothing is downloaded (except the first session after power-up and the daily NTP sync).
#define DOWNLOAD_HOUR_FROM  8
#define DOWNLOAD_HOUR_TO    24

// ---- Storm detection ----
// Open-Meteo is asked for 5 points: C = your QTH and N/E/S/W = 18.5 km from it. Every point gets a
// storm level 0..3 (0 none, 1 high probability, 2 thunder / normal storm, 3 severe storm).
// Normal mode: one check every STORM_POLL_NORMAL_MIN minutes inside the download window. The ionosonde
// data is fetched together with every STORM_IONO_EVERY-th check and K/SFI with every STORM_INDICES_EVERY-th
// check (no separate WiFi sessions for them).
// Storm mode (any level > 0): check every STORM_POLL_ACTIVE_MIN minutes, ionosonde and K/SFI downloads are
// suspended, the blue LED blinks and the warning text flashes on TFT1. The mode ends after
// STORM_CLEAR_POLLS consecutive all-zero answers (2 x 4 min = 8 min) or when the download window ends.
static const float qthLat  = 50.04f;            // your QTH (Krakow)
static const float qthLong = 19.95f;
#define STORM_POLL_NORMAL_MIN  18
#define STORM_POLL_ACTIVE_MIN  4
#define STORM_CLEAR_POLLS      2
#define STORM_IONO_EVERY       2                // ionosonde every 2nd check  (~36 min)
#define STORM_INDICES_EVERY    3                // K/SFI every 3rd check      (~54 min)
#define STORM_LED_PIN          21               // blue LED, active HIGH
#define STORM_LED_ON_MS        50
#define STORM_LED_PERIOD_MS    2000
#define STORM_TEXT_PERIOD_MS   10000            // warning text: shown for STORM_TEXT_SHOW_MS (3 s) every 10 s
#define STORM_TEXT_SHOW_MS     3000
#define STORM_LETTER_SPACE   -1                 // slightly tighter letters, so a larger font fits
#define STORM_COL_APPROACH    0xFFFFFF          // "APR. STORM" (level 1): white
#define STORM_COL_STORM       0xFFD400          // level 2: yellow
#define STORM_COL_SEVERE      0xFF8A8A          // level 3: light red (easier to read than pure red)

// ---- Propagation alerts blinking above "MHz" (page 1, TFT2) ----
// From hamqsl.com (the same file as K and SFI):
//   "Es"  sporadic E in Europe: <phenomenon name="E-Skip" ...> whose value contains "EsEU"
//   "Au"  mid-latitude aurora:  <phenomenon name="vhf-aurora" ...> whose value contains "MID LAT AUR" (replaces "Es")
//   "X-r" strong solar flare:   <xray> class M.. or X..
// One alert blinks ALERT_BLINK_MS on / ALERT_BLINK_MS off; with several alerts they take turns.
// Demo mode: hold TFT1 (page 1, navy) for DEMO_PRESS_MS - see demoStart().
// A status older than ALERT_STALE_MS is ignored (these phenomena are short-lived).
#define ALERT_COLOR       0xFFF176              // bright yellow
#define ALERT_BLINK_MS    2000
#define ALERT_STALE_MS    (3UL * 3600UL * 1000UL)
#define ALERT_RAISE_PX    3                     // the text is raised by this much above "MHz"
#define ALERT_ES  1
#define ALERT_AU  2
#define ALERT_XR  4

// KC2G ionosonde stations: the primary one and a fallback (taken from the original program)
// define your nearest ionosonde stations (primary and backup); station codes are listed at https://prop.kc2g.com
static const char *IONO_URL         = "https://prop.kc2g.com/api/stations.json";
static const char *STATION_PRIMARY  = "PQ052";   // Pruhonice, Czechia
static const char *STATION_FALLBACK = "SO148";   // Sopron, Hungary
#define FALLBACK_NEWER_SEC  (20L * 60L)   // the backup station is preferred only if its data is more than 20 min newer
#define FOE_BORROW_MAX_SEC  (60L * 60L)   // backup station without foE: use the primary station's foE if not older than 60 min
static const char *INDICES_URL      = "https://www.hamqsl.com/solarxml.php";
static const char *HTTP_USER_AGENT  = "ESP32-SpaceClock";

// If a download fails, the last good values stay on the screen for this long, then "--" is shown
#define IONO_STALE_MS   (3UL  * 3600UL * 1000UL)  // MUF / LUF (ionosonde data): 3 h
#define INDICES_STALE_MS (24UL * 3600UL * 1000UL) // K and SFI: 24 h

// RTC temperature compensation (from the original program). These constants were tuned for
// another board/CPU - re-calibrate them for this one (see rtcCorrection()).
#define RTC_TEMP_REF_C  38.0f
#define RTC_TEMP_COEF   1.0f                     // ms per degree C per hour

#define LONG_PRESS_MS   600                      // long press threshold on the clock
#define DIAG_TIMEOUT_MS 60000                    // diagnostic mode ends after this long without a touch
#define DIAG_PRESS_MS   1000                     // two-finger hold (TFT1 + TFT2) that opens the diagnostic mode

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
#define BACKLIGHT_LEVEL 255                     // 0..255 (start value)
#define BACKLIGHT_STEP   32                     // diagnostic mode: step of the brightness change
#define BACKLIGHT_MIN    16                     // never fully dark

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

// diagnostic mode - dark orange
#define COL_ORANGE_TOP     0x9A4A0A
#define COL_ORANGE_BOTTOM  0x4A2204
#define COL_ORANGE_BORDER  0xF59E0B
#define COL_ORANGE_CAPTION 0xFCD9A0

#define COL_OK         0x4ADE80                 // green: good value
#define COL_WARN       0xFB923C                 // orange: warning
#define COL_BAD        0xF87171                 // red: bad value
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
    uint32_t ionoMs, idxMs;       // millis() of the observation (ionosonde) / of the download (indices)
    bool     fallback;            // ionosonde data comes from the backup station
    float    lat, lon;            // position of the ionosonde station [deg], NAN if unknown
    uint8_t  alerts;              // ALERT_* bits from hamqsl.com, valid with idxMs
};
// Result of the last storm check: levels 0..3 for the centre and the four directions
struct StormData {
    int  c, n, e, s, w;
    bool valid;                                  // false: the HTTP request / parsing failed
    float capeC, liC;                            // CAPE [J/kg] and lifted index of the centre point (NAN: unknown)
};
static StormData      g_storm = { 0, 0, 0, 0, 0, false, NAN, NAN };
static volatile bool  g_stormNew = false;        // a new answer is waiting to be processed
static SpaceData      g_data = { NAN, NAN, NAN, -1, -1, false, false, 0, 0, false, NAN, NAN, 0 };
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
// Every digit is a combination of strokes (same shapes as the original 5x8 bitmaps).
enum { SEG_TOP = 1, SEG_BOTTOM = 2, SEG_LEFT = 4, SEG_RIGHT = 8, SEG_CENTER = 16 };
static const uint8_t SAN_SEGMENTS[10] = {
    SEG_TOP | SEG_BOTTOM | SEG_LEFT | SEG_RIGHT,   // 0
    SEG_CENTER,                                    // 1
    SEG_TOP | SEG_BOTTOM,                          // 2
    SEG_TOP | SEG_BOTTOM | SEG_RIGHT,              // 3
    SEG_LEFT | SEG_RIGHT | SEG_BOTTOM,             // 4
    SEG_LEFT | SEG_BOTTOM,                         // 5
    SEG_TOP | SEG_LEFT,                            // 6
    SEG_TOP | SEG_RIGHT,                           // 7
    SEG_TOP | SEG_LEFT | SEG_RIGHT,                // 8
    SEG_RIGHT | SEG_BOTTOM                         // 9
};
#define SAN_W          13                       // digit width  [px]  (Montserrat 26 digits: ~14 x 19 px)
#define SAN_H          20                       // digit height [px]
#define SAN_STROKE      3                       // stroke thickness [px] (was 6)
#define SAN_DOT         3                       // colon dot size [px]
#define SAN_GAP         3                       // gap between two digits
#define SAN_COLON_GAP   6                       // gap between a digit and a colon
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
static lv_obj_t *lblLuf, *lblLufCap, *lblMuf, *lblK, *lblSfi;
static lv_obj_t *lblTime, *lblTimeCap, *lblTimeCap2, *sanBox, *lblBand, *lblBand2, *lblBeacon;
static lv_obj_t *timeRow, *lblHH, *lblC1, *lblMM, *lblC2, *lblSS;   // clock with wider spaces around the colons
static lv_obj_t *lblUnit;                       // "MHz" / "*MHz"
static lv_obj_t *lblEs;                         // blinking alert text above the unit ("Es", "Au", "X-r")
static uint8_t   alertFlags = 0;                // ALERT_* bits currently valid (or the test stub)
static lv_obj_t *cardDiag, *lblDrift, *lblAdj;  // diagnostic mode (TFT1)
static lv_obj_t *cardStorm, *lblStorm;          // storm warning over TFT1
static lv_obj_t *lblTemp, *lblStormInfo;        // diagnostic mode (TFT2): chip temperature, CAPE/LI of the centre point                       // diagnostic mode (TFT2): internal chip temperature
static bool      diagMode  = false;
static bool      touchHeld = false;             // a finger is on the glass
static int       backlightApplied = -1;         // last value written to the backlight (-1: unknown)
static int       backlightLevel = BACKLIGHT_LEVEL;   // changed in the diagnostic mode
static int       lastAdjMs = 0;                 // last correction passed to adjtime() [ms per 10 min]

// Alternative LUF display: long press on TFT2 (page 1) while foE is available
#define LUF_ALT_MS 3000
static bool     lufAltActive  = false;
static uint32_t lufAltUntilMs = 0;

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

// Daytime multiplier of foE: 0.92 base + seasonal part (0.05 in mid January ... 0.15 in mid July)
// + logarithmic SFI part (above SFI 80, no upper limit). doy = day of year 1..366 (<= 0: unknown,
// then the annual mean 0.10 is used); sfi <= 0 means unknown: no SFI part.
// The LUF means "the lowest frequency usable on ANY path": the base 0.92 (it was 1.70 for a single typical
// path) was calibrated against ITU-R P.533 (lowest LUF over 24 paths: 8 azimuths x 800/1800/3500 km around
// the QTH, 100 W isotropic, SNR >= 10 dB in 2.4 kHz, months 1,2,4,5,7,8,10,11, SFI 80..150, 47 daytime points,
// mean error 0.5 MHz). The shortest and westernmost paths set that minimum, hence the lower multiplier.
static float lufMultiplier(int doy, float sfi)
{
    const float mBase   = 0.92f;
    const float mSeason = (doy > 0) ? 0.10f + 0.05f * sinf(2.0f * (float)M_PI * ((float)doy - 105.0f) / 365.0f) : 0.10f;
    float mSfi = 0.0f;
    if (sfi > 80.0f) mSfi = 0.11f * logf(sfi / 80.0f);
    return mBase + mSeason + mSfi;
}

// Day of year used for the seasonal part of the multiplier: seasons are swapped on the southern hemisphere.
// 0 = unknown (RTC not set): lufMultiplier() then uses the annual mean.
static int lufDoy(float latDeg, const struct tm *u)
{
    if (u == nullptr) return 0;
    int doy = u->tm_yday + 1;
    if (!isnan(latDeg) && latDeg < 0.0f) doy += 183;
    return doy;
}

// Propagation ceiling: LUF never exceeds the MUF (or, when only foF2 is known, 2.8 * foF2).
static float lufCeiling(float luf, float mufd, float fof2)
{
    if (!isnan(mufd) && mufd > 0.0f)       return (luf > mufd) ? mufd : luf;
    if (!isnan(fof2) && fof2 > 0.0f)       { const float approxMuf = fof2 * 2.8f; return (luf > approxMuf) ? approxMuf : luf; }
    return luf;
}

// LUF from a measured foE (shown as "LUF"): multiplier(doy, SFI) * foE, at most 25 MHz and at most the MUF.
// No lower limit. NAN when foE is missing. Unknown SFI (sfi <= 0): LUF_SFI_DEFAULT is used.
#define LUF_SFI_DEFAULT 100.0f
static double estimate_luf(const IonoReading *r, int doy, float sfi)
{
    if (r == NULL || isnan(r->foe) || r->foe <= 0.0) return NAN;
    if (!(sfi > 0.0f)) sfi = LUF_SFI_DEFAULT;                  // SFI unknown: assume a medium flux
    double est = (double)lufMultiplier(doy, sfi) * r->foe;
    if (est > 25.0) est = 25.0;                 // upper sanity limit only
    return (double)lufCeiling((float)est, (float)r->mufd, (float)r->fof2);
}

// ----------------------------------------------------------------------------
//  RTC: NTP sync, drift measurement, drift/temperature correction
// ----------------------------------------------------------------------------
#define MIN_VALID_EPOCH 1700000000L             // anything earlier means "RTC not set yet"

static Preferences prefs;
static int64_t drift   = 0;                     // last measured offset [ms]
static float   driftAv = 0;                     // accumulated drift correction [ms/day]
static time_t  lastSyncEpoch  = 0;                 // UTC time of the last NTP sync (kept in flash): reference for the drift per day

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

// Solar zenith angle [rad] at a place and time (NOAA approximation, good to about 1 degree)
static float solarZenithRad(float latDeg, float lonDeg, time_t t)
{
    struct tm u;
    gmtime_r(&t, &u);
    const float hours = u.tm_hour + u.tm_min / 60.0f + u.tm_sec / 3600.0f;
    const float g = 2.0f * (float)M_PI / 365.0f * (u.tm_yday + (hours - 12.0f) / 24.0f);   // fractional year [rad]
    const float eqtMin = 229.18f * (0.000075f + 0.001868f * cosf(g) - 0.032077f * sinf(g)
                                    - 0.014615f * cosf(2 * g) - 0.040849f * sinf(2 * g));  // equation of time
    const float decl = 0.006918f - 0.399912f * cosf(g) + 0.070257f * sinf(g)
                       - 0.006758f * cosf(2 * g) + 0.000907f * sinf(2 * g)
                       - 0.002697f * cosf(3 * g) + 0.00148f * sinf(3 * g);                 // solar declination [rad]
    const float solarTime = hours + lonDeg / 15.0f + eqtMin / 60.0f;                       // true solar time [h]
    const float hourAngle = (solarTime - 12.0f) * 15.0f * (float)M_PI / 180.0f;
    const float lat = latDeg * (float)M_PI / 180.0f;
    float cz = sinf(lat) * sinf(decl) + cosf(lat) * cosf(decl) * cosf(hourAngle);
    if (cz > 1.0f) cz = 1.0f;
    if (cz < -1.0f) cz = -1.0f;
    return acosf(cz);
}

// ---- Night-time LUF base (used when foE is missing) ------------------------------------------------
// Lowest frequency at which the natural radio noise (atmospheric + galactic, ITU-R P.372-15, no man-made
// noise) drops to a fixed reference level. The level was chosen so that a January night (22-03 LMT)
// gives 1.5 MHz (63.72 dB above kT0b, 1 Hz). The table was generated with the ITU reference code
// (github.com/ITU-R-Study-Group-3/ITU-R-HF, P372) for one place, one row per P.372 season, one column per UT hour.
// It is a RELATIVE scale (noise-limited frequency), not a measured LUF. P.372 itself has only four
// seasons (Dec-Feb, Mar-May, Jun-Aug, Sep-Nov) and four-hour time blocks (sharp drop after 03 LMT); the
// values are interpolated linearly between the full hours and smoothly between the seasons (see below). Spread of the real noise (deciles) is about +-8 dB, i.e. a factor 2 in frequency.
//
// Data: Central Europe (Krakow, 50.04 N, 19.95 E). The table is for the QTH, not for the ionosonde.
// For another place regenerate it, or use the commented Orleans (central France, 47.90 N, 1.91 E)
// table below (same reference level; there P.372 gives almost the same noise in summer and in winter).
// The table values are used as they are (no lower or upper limit): before dawn they fall to about 0.3 MHz.

static const float NIGHT_LUF_TABLE[4][24] = {
//   UT hour:      0     1     2     3     4     5     6     7     8     9    10    11    12    13    14    15    16    17    18    19    20    21    22    23
    { 1.57f, 1.44f, 1.29f, 1.09f, 0.99f, 0.87f, 0.72f, 0.32f, 0.32f, 0.32f, 0.32f, 0.32f, 0.44f, 0.50f, 0.54f, 0.57f, 0.80f, 0.94f, 1.06f, 1.15f, 1.32f, 1.45f, 1.57f, 1.68f },   // winter (Dec-Feb)
    { 1.22f, 1.06f, 0.87f, 0.46f, 0.45f, 0.42f, 0.39f, 0.35f, 0.42f, 0.45f, 0.48f, 0.49f, 0.80f, 0.93f, 1.02f, 1.09f, 1.24f, 1.38f, 1.52f, 1.65f, 1.59f, 1.52f, 1.44f, 1.36f },   // spring (Mar-May)
    { 2.50f, 2.11f, 1.61f, 0.73f, 0.69f, 0.65f, 0.58f, 0.45f, 0.75f, 0.84f, 0.90f, 0.95f, 1.30f, 1.52f, 1.68f, 1.82f, 2.16f, 2.47f, 2.73f, 2.97f, 2.94f, 2.91f, 2.87f, 2.84f },   // summer (Jun-Aug)
    { 2.11f, 1.83f, 1.46f, 0.80f, 0.74f, 0.68f, 0.59f, 0.38f, 0.40f, 0.41f, 0.42f, 0.43f, 0.75f, 0.88f, 0.97f, 1.05f, 1.80f, 2.20f, 2.51f, 2.76f, 2.67f, 2.57f, 2.46f, 2.34f },   // autumn (Sep-Nov)
};

// Orleans (central France, 47.90 N, 1.91 E): replace the table above by this one (uncomment, same layout).
// static const float NIGHT_LUF_TABLE[4][24] = {
//    { 1.90f, 1.75f, 1.59f, 1.39f, 1.12f, 1.01f, 0.89f, 0.73f, 0.33f, 0.34f, 0.34f, 0.35f, 0.35f, 0.56f, 0.65f, 0.72f, 0.78f, 1.08f, 1.28f, 1.44f, 1.58f, 1.67f, 1.75f, 1.82f },   // winter (Dec-Feb)
//    { 1.62f, 1.44f, 1.24f, 0.99f, 0.46f, 0.45f, 0.42f, 0.39f, 0.35f, 0.37f, 0.39f, 0.40f, 0.41f, 0.52f, 0.58f, 0.63f, 0.66f, 1.03f, 1.25f, 1.44f, 1.60f, 1.60f, 1.61f, 1.61f },   // spring (Mar-May)
//    { 1.41f, 1.26f, 1.11f, 0.91f, 0.55f, 0.52f, 0.49f, 0.46f, 0.39f, 0.40f, 0.42f, 0.43f, 0.44f, 0.57f, 0.64f, 0.69f, 0.73f, 1.03f, 1.22f, 1.38f, 1.52f, 1.49f, 1.47f, 1.44f },   // summer (Jun-Aug)
//    { 2.00f, 1.80f, 1.57f, 1.27f, 0.77f, 0.72f, 0.66f, 0.58f, 0.40f, 0.41f, 0.42f, 0.44f, 0.44f, 0.71f, 0.82f, 0.91f, 0.98f, 1.46f, 1.77f, 2.01f, 2.22f, 2.17f, 2.12f, 2.06f },   // autumn (Sep-Nov)
// };

// Smooth seasons: P.372 has four seasons that change abruptly on 1 March, 1 June, 1 September and 1 December
// (the evening value jumps by up to 1.35 MHz). Here the neighbouring seasons are blended with a smooth
// (cosine) transition of +-NIGHT_LUF_BLEND_DAYS around each of these dates, so the result is continuous for
// every day of the year and equals the P.372 table outside the transitions.
#define NIGHT_LUF_BLEND_DAYS 15
static const int NIGHT_SEASON_START[4] = { 60, 152, 244, 335 };   // day of year of 1 Mar, 1 Jun, 1 Sep, 1 Dec

// Season rows of the table: 0 = winter, 1 = spring, 2 = summer, 3 = autumn.
// doy: day of year of the UT date, 1..366. Returns the two seasons to blend and the weight of the second one.
static void nightSeasons(int doy, int *s0, int *s1, float *w)
{
    if (doy < 1) doy = 1;
    int base = 0;                                                       // winter: 1 Dec .. 28 Feb
    if      (doy >= NIGHT_SEASON_START[3]) base = 0;
    else if (doy >= NIGHT_SEASON_START[2]) base = 3;
    else if (doy >= NIGHT_SEASON_START[1]) base = 2;
    else if (doy >= NIGHT_SEASON_START[0]) base = 1;
    *s0 = *s1 = base;
    *w = 0.0f;
    for (int i = 0; i < 4; i++) {
        int dist = doy - NIGHT_SEASON_START[i];                         // days after the season change
        if (dist < -200) dist += 365;                                   // 1 Dec seen from early January
        if (dist > 200)  dist -= 365;                                   // 1 Mar seen from late December
        if (dist > -NIGHT_LUF_BLEND_DAYS && dist < NIGHT_LUF_BLEND_DAYS) {
            const int next = (i + 1) % 4;
            const float x = ((float)dist + NIGHT_LUF_BLEND_DAYS) / (2.0f * NIGHT_LUF_BLEND_DAYS);   // 0..1
            *s0 = (next + 3) % 4;
            *s1 = next;
            *w  = x * x * (3.0f - 2.0f * x);                            // smoothstep
            return;
        }
    }
}

// doy: day of year of the UT date 1..366, utHour: 0..23.99 (UT, with minutes); k, sfi: NAN if unknown.
// The corrections below (geomagnetic K, high solar flux) are added to the table value.
static float nightLufBase(int doy, float utHour, float k, float sfi)
{
    if (utHour < 0.0f) utHour = 0.0f;
    int h0 = (int)utHour;
    if (h0 > 23) h0 = 23;
    const int h1 = (h0 + 1) % 24;
    const float fr = utHour - (float)h0;

    int s0, s1;
    float w;
    nightSeasons(doy, &s0, &s1, &w);
    const float *r0 = NIGHT_LUF_TABLE[s0];
    const float *r1 = NIGHT_LUF_TABLE[s1];
    const float v0 = r0[h0] + (r0[h1] - r0[h0]) * fr;                   // linear interpolation between hours
    const float v1 = r1[h0] + (r1[h1] - r1[h0]) * fr;
    float luf = v0 + (v1 - v0) * w;                                     // smooth season change

    if (!isnan(k) && k > 2.0f)       luf += 0.25f * (k - 2.0f);   // geomagnetic disturbance
    if (!isnan(sfi) && sfi > 120.0f) luf += 0.15f;                // high solar flux
    return luf;
}

// LUF when foE is not available (shown as "*LUF"):
//   LUF = max( night base, multiplier(doy, SFI) * foE_model ),  foE_model = 1.70 * (cos(z) + 0.04)^0.25 * SFI^0.140
//   always limited to the MUF; z = solar zenith angle at the ionosonde.
// foE_model was fitted to the foE measurements of Pruhonice (PQ052) and Sopron (SO148) of 2021, 2025 and 2026
// (about 190000 readings with confidence score CS > 50) against the 10.7 cm flux (DRAO, interpolated to the
// time of each reading); one common K and q for both stations (mean error 0.16..0.18 MHz against the method
// with foE; Pruhonice alone would give K = 1.53, q = 0.154, Sopron alone K = 1.93, q = 0.12). The 0.04 offset
// extends the day branch slightly beyond the geometric horizon (the E layer is still lit at z = 85..92 deg).
// The multiplier is the same as in estimate_luf() (with foE), so both methods use one scale.
#define LUF_FOE_K        1.70f
#define LUF_FOE_COS_OFF  0.04f
#define LUF_FOE_SFI_EXP  0.140f
// The last known SFI/K are used even when older than INDICES_STALE_MS. Daytime without any SFI
// gives NAN (shown as "--"); at night SFI is not required. NAN also if no position / no RTC.
static float lufWithoutFoe(float latDeg, float lonDeg, int sfi, int k, float fof2, float mufd, time_t now)
{
    if (isnan(latDeg) || isnan(lonDeg) || !timeIsValid(now)) return NAN;
    const float c = cosf(solarZenithRad(latDeg, lonDeg, now)) + LUF_FOE_COS_OFF;

    struct tm u;
    gmtime_r(&now, &u);
    const int doy = lufDoy(latDeg, &u);

    const float sfiF = (sfi > 0) ? (float)sfi : NAN;
    const float kF   = (k >= 0) ? (float)k : NAN;
    float luf = nightLufBase(u.tm_yday + 1, (float)u.tm_hour + (float)u.tm_min / 60.0f + (float)u.tm_sec / 3600.0f, kF, sfiF);

    if (c > 0.0f) {                                           // sun above the (extended) horizon
        if (isnan(sfiF)) return NAN;
        const float foeModel = LUF_FOE_K * sqrtf(sqrtf(c)) * powf(sfiF, LUF_FOE_SFI_EXP);   // c^0.25
        const float day = lufMultiplier(doy, sfiF) * foeModel;
        if (day > luf) luf = day;
    }

    return lufCeiling(luf, mufd, fof2);                       // never above the propagation ceiling
}

// Several NTP measurements, drift = average offset. Only the daily sync (~24 h after the
// previous one) is folded into driftAv (ms per day): the measured offset is scaled to 24 h using the
// time since the previous sync, which is kept in flash (survives reboots and does not depend on esp_timer).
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
    const time_t prevSyncEpoch = lastSyncEpoch;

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
    time_t nowEpoch = 0;
    if (anySync) {                              // the clock has just been set by the server: remember when (flash)
        nowEpoch = time(nullptr);
        if (nowEpoch > MIN_VALID_EPOCH) {
            lastSyncEpoch = nowEpoch;
            Preferences pf;                     // own handle: the shared one may be open in another task
            if (pf.begin("spaceclock", false)) { pf.putULong("lastSync", (uint32_t)lastSyncEpoch); pf.end(); }
        }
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
    // Fold the measurement into the daily drift estimate: the offset has built up since the previous sync,
    // so it is scaled to 24 h (accepted: 6 ... 60 h since the previous sync, known from flash)
    const int64_t elapsedS = (prevSyncEpoch > MIN_VALID_EPOCH && nowEpoch > prevSyncEpoch) ? (int64_t)(nowEpoch - prevSyncEpoch) : 0;
    if (daily && elapsedS >= 6LL * 3600 && elapsedS <= 60LL * 3600) {
        const float perDay = (float)drift * 86400.0f / (float)elapsedS;
        driftAv = driftAv + perDay / 2.0f;
        Preferences pf;
        if (pf.begin("spaceclock", false)) { pf.putFloat("driftAv", driftAv); pf.end(); }
        Serial.print("[NTP] offset ");
        Serial.print((long)drift);
        Serial.print(" ms after ");
        Serial.print((long)(elapsedS / 60));
        Serial.print(" min -> driftAv = ");
        Serial.println(driftAv);
    } else {
        Serial.print("[NTP] drift not folded (daily=");
        Serial.print(daily ? 1 : 0);
        Serial.print(", minutes since the previous sync: ");
        Serial.print((long)(elapsedS / 60));
        Serial.println(")");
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
    lastAdjMs = calculatedDrift;                // shown in the diagnostic mode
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

// Days since 1970-01-01 for a civil date (no timegm() on every toolchain)
static long daysFromCivil(int y, int m, int d)
{
    y -= (m <= 2);
    const long era = (y >= 0 ? y : y - 399) / 400;
    const long yoe = y - era * 400;
    const long doy = (153L * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097L + doe - 719468L;
}

// Age of a KC2G record (field "time", UTC) in seconds; -1 if unknown (RTC not set / no field).
// stations.json also contains stations that stopped reporting long ago, so the age matters.
static long recordAgeSec(const String &rec)
{
    const time_t now = time(nullptr);
    if (!timeIsValid(now)) return -1;
    int k = rec.indexOf("\"time\"");
    if (k < 0) return -1;
    const char *q = strchr(rec.c_str() + k + 6, '"');       // opening quote of the value
    if (!q) return -1;
    int Y, M, D, h, m, sec;
    if (sscanf(q + 1, "%d-%d-%dT%d:%d:%d", &Y, &M, &D, &h, &m, &sec) != 6) return -1;
    const long obs = daysFromCivil(Y, M, D) * 86400L + h * 3600L + m * 60L + sec;
    const long age = (long)now - obs;
    return (age < 0) ? 0 : age;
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

// Alerts from the hamqsl.com file: ALERT_ES when an E-Skip phenomenon reads "EsEU", ALERT_AU when the
// vhf-aurora phenomenon reads "MID LAT AUR" (both inside <calculatedvhfconditions>), ALERT_XR when the
// X-ray class (<xray>) is M or X. Case does not matter.
static uint8_t parseAlerts(const String &xml)
{
    uint8_t flags = 0;
    int a = xml.indexOf("<calculatedvhfconditions>");
    if (a >= 0) {
        int b = xml.indexOf("</calculatedvhfconditions>", a);
        if (b < 0) b = xml.length();
        int p = a;
        while (true) {
            p = xml.indexOf("<phenomenon", p);
            if (p < 0 || p >= b) break;
            const int tagEnd = xml.indexOf('>', p);
            if (tagEnd < 0 || tagEnd >= b) break;
            const int close = xml.indexOf("</phenomenon>", tagEnd);
            if (close < 0 || close > b) break;
            String head = xml.substring(p, tagEnd);
            String v = xml.substring(tagEnd + 1, close);
            v.trim();
            v.toLowerCase();
            if (head.indexOf("E-Skip") >= 0 && v.indexOf("eseu") >= 0)             flags |= ALERT_ES;
            if (head.indexOf("vhf-aurora") >= 0 && v.indexOf("mid lat aur") >= 0)  flags |= ALERT_AU;
            p = close + 13;
        }
    }
    String x = xmlTag(xml, "xray");
    if (x.length() > 0 && (x[0] == 'M' || x[0] == 'm' || x[0] == 'X' || x[0] == 'x')) flags |= ALERT_XR;
    return flags;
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

    // Take all three values from ONE station: the primary one if it has a fresh MUF, otherwise the fallback.
    // If both have fresh data, the fallback is used only when its observation is more than
    // FALLBACK_NEWER_SEC newer than the primary's.
    const String *rec = nullptr;
    const char   *used = nullptr;
    bool  usedFallback = false;
    long  ageSec = -1;
    for (int i = 0; i < 2; i++) {
        if (!scanner.hasEntry(i)) continue;
        const float m = jsonNumber(scanner.entry(i), "\"mufd\"");
        if (isnan(m) || m <= 0.5f) continue;
        const long age = recordAgeSec(scanner.entry(i));
        if (age >= 0 && age > (long)(IONO_STALE_MS / 1000UL)) {
            Serial.printf("[IONO] station %s record is %ld s old - skipped\n", (i == 0) ? STATION_PRIMARY : STATION_FALLBACK, age);
            continue;
        }
        const bool fresher = (rec != nullptr) && (age >= 0) && (ageSec >= 0) && (age < ageSec - FALLBACK_NEWER_SEC);
        if (rec == nullptr || fresher) {
            rec          = &scanner.entry(i);
            used         = (i == 0) ? STATION_PRIMARY : STATION_FALLBACK;
            usedFallback = (i == 1);
            ageSec       = age;
        }
    }
    if (!rec) {
        Serial.println("[IONO] no usable (fresh) station record");
        return false;
    }
    const float mufd = jsonNumber(*rec, "\"mufd\"");
    const float lat = jsonNumber(*rec, "\"latitude\"");      // station position (needed for LUF without foE)
    const float lon = jsonNumber(*rec, "\"longitude\"");
    float fof2 = jsonNumber(*rec, "\"fof2\"");
    float foe  = jsonNumber(*rec, "\"foe\"");
    if (!(fof2 > 0.5f)) fof2 = NAN;
    if (!(foe  > 0.0f)) foe  = NAN;
    // Backup station without foE: take foE from the primary station if it has one that is not older than FOE_BORROW_MAX_SEC
    if (usedFallback && isnan(foe) && scanner.hasEntry(0)) {
        const float foeP = jsonNumber(scanner.entry(0), "\"foe\"");
        const long  ageP = recordAgeSec(scanner.entry(0));
        if (foeP > 0.0f && ageP >= 0 && ageP <= FOE_BORROW_MAX_SEC) {
            foe = foeP;
            Serial.printf("[IONO] foE %.2f taken from %s (%ld s old)\n", foeP, STATION_PRIMARY, ageP);
        }
    }
    Serial.printf("[IONO] station %s: MUF %.2f foF2 %.2f foE %.2f\n", used, mufd, fof2, foe);

    portENTER_CRITICAL(&g_mux);
    g_data.mufd   = mufd;
    g_data.fof2   = fof2;
    g_data.foe    = foe;
    g_data.ionoOk = true;
    g_data.ionoMs = millis() - ((ageSec > 0) ? (uint32_t)ageSec * 1000UL : 0UL);   // age counts from the observation
    g_data.fallback = usedFallback;
    g_data.lat      = lat;
    g_data.lon      = lon;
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
    const uint8_t alerts = parseAlerts(xml);
    Serial.printf("[IDX] alerts: Es %d Au %d X-r %d\n", (alerts & ALERT_ES) != 0, (alerts & ALERT_AU) != 0, (alerts & ALERT_XR) != 0);

    portENTER_CRITICAL(&g_mux);
    g_data.alerts = alerts;
    g_data.sfi   = sfi;
    g_data.k     = k;
    g_data.idxOk = true;
    g_data.idxMs = millis();
    g_dirty      = true;
    portEXIT_CRITICAL(&g_mux);
    return true;
}

// Level 0..3 from the Open-Meteo values: WMO weather code, CAPE [J/kg], lifted index
static int stormLevel(int wmoCode, float cape, float liftedIndex)
{
    // 3: severe storm (thunderstorm with hail, WMO 96/99, or WMO 95 with high CAPE)
    if (wmoCode == 96 || wmoCode == 99 || (wmoCode == 95 && cape >= 1500.0f)) return 3;
    // 2: single thunder / normal storm (WMO 95)
    if (wmoCode == 95) return 2;
    // 1: high probability of a storm (strong convection)
    if (cape >= 800.0f || liftedIndex <= -3.0f) return 1;
    // 0: no storm and no convective threat
    return 0;
}

// Asks Open-Meteo for the 5 points (C, N, E, S, W; ~18.5 km from the QTH) and stores the levels.
static bool readStorm()
{
    Serial.println("[STORM] check start");
    if (WiFi.status() != WL_CONNECTED) {
        Serial.println("[STORM] no WiFi");
        return false;
    }
    const float distKm  = 18.5f;                 // middle of the 17-20 km range
    const float degToRad = 0.0174532925f;
    const float dLat = distKm / 111.1f;
    float cosLat = cosf(qthLat * degToRad);
    if (cosLat < 0.1f) cosLat = 0.1f;
    const float dLon = distKm / (111.1f * cosLat);
    float latN = qthLat + dLat, latS = qthLat - dLat;
    float lonE = qthLong + dLon, lonW = qthLong - dLon;
    if (latN > 90.0f)   latN = 90.0f;
    if (latS < -90.0f)  latS = -90.0f;
    if (lonE > 180.0f)  lonE -= 360.0f;
    if (lonW < -180.0f) lonW += 360.0f;

    // point order: C, N, E, S, W
    String url = "https://api.open-meteo.com/v1/forecast?latitude=";
    url += String(qthLat, 4) + "," + String(latN, 4) + "," + String(qthLat, 4) + "," + String(latS, 4) + "," + String(qthLat, 4);
    url += "&longitude=";
    url += String(qthLong, 4) + "," + String(qthLong, 4) + "," + String(lonE, 4) + "," + String(qthLong, 4) + "," + String(lonW, 4);
    url += "&current=weather_code,cape,lifted_index";

    WiFiClientSecure sslClient;
    sslClient.setInsecure();
    sslClient.setTimeout(15);
    HTTPClient http;
    http.setTimeout(15000);
    if (!http.begin(sslClient, url)) {
        Serial.println("[STORM] http.begin() failed");
        return false;
    }
    http.addHeader("User-Agent", HTTP_USER_AGENT);
    const int httpCode = http.GET();
    Serial.printf("[STORM] HTTP code: %d\n", httpCode);
    if (httpCode != HTTP_CODE_OK) {
        http.end();
        return false;
    }
    String body = http.getString();
    http.end();

    // The answer is an array of 5 objects, each with a "current":{...} part. Find them one by one.
    int level[5];
    float capeC = NAN, liC = NAN;                 // CAPE / lifted index of the centre point (shown in the diagnostic mode)
    int found = 0, pos = 0;
    while (found < 5) {
        int k = body.indexOf("\"current\"", pos);
        if (k < 0) break;
        int open = body.indexOf('{', k);
        int close = (open >= 0) ? body.indexOf('}', open) : -1;
        if (open < 0 || close < 0) break;
        const String cur = body.substring(open, close + 1);
        pos = close + 1;
        float wmo = jsonNumber(cur, "\"weather_code\"");
        float cape = jsonNumber(cur, "\"cape\"");
        float li = jsonNumber(cur, "\"lifted_index\"");
        if (isnan(wmo))  wmo = 0.0f;             // missing / null values count as "nothing"
        if (isnan(cape)) cape = 0.0f;
        if (isnan(li))   li = 0.0f;
        if (found == 0) { capeC = cape; liC = li; }
        level[found++] = stormLevel((int)(wmo + 0.5f), cape, li);
    }
    if (found != 5) {
        Serial.printf("[STORM] unexpected answer (%d of 5 points)\n", found);
        return false;
    }
    Serial.printf("[STORM] C%d N%d E%d S%d W%d\n", level[0], level[1], level[2], level[3], level[4]);

    portENTER_CRITICAL(&g_mux);
    g_storm = { level[0], level[1], level[2], level[3], level[4], true, capeC, liC };
    g_stormNew = true;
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
    REQ_INDICES = 8,     // K / SFI
    REQ_STORM   = 16     // storm check (Open-Meteo)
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
        if (req & REQ_STORM) {
            bool ok = false;
            for (int i = 0; i < 2 && !ok; i++) {
                ok = readStorm();
                if (!ok && i < 1) vTaskDelay(pdMS_TO_TICKS(1000));
            }
            if (!ok) {                           // tell the UI that the check failed (the mode stays as it is)
                portENTER_CRITICAL(&g_mux);
                g_storm.valid = false;
                g_stormNew = true;
                portEXIT_CRITICAL(&g_mux);
            }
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

static void fillRect(lv_draw_ctx_t *ctx, const lv_draw_rect_dsc_t *dsc, int x, int y, int w, int h)
{
    lv_area_t a;
    a.x1 = x;
    a.y1 = y;
    a.x2 = x + w - 1;
    a.y2 = y + h - 1;
    lv_draw_rect(ctx, dsc, &a);
}

// Custom drawing of the SAN digits: HH:MM:SS made of strokes (rectangles)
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

    // 8 elements: d d : d d : d d   (gaps: 3 digit-digit, 4 next to a colon)
    const int totalW = 6 * SAN_W + 2 * SAN_DOT + 3 * SAN_GAP + 4 * SAN_COLON_GAP;
    int x = box.x1 + ((int)lv_area_get_width(&box) - totalW) / 2;
    const int y0 = box.y1 + ((int)lv_area_get_height(&box) - SAN_H) / 2;

    for (int pos = 0; pos < 8; pos++) {
        if (pos == 2 || pos == 5) {                 // colon: two dots
            fillRect(ctx, &dsc, x, y0 + SAN_H / 4,         SAN_DOT, SAN_DOT);
            fillRect(ctx, &dsc, x, y0 + (SAN_H * 5) / 8,   SAN_DOT, SAN_DOT);
            x += SAN_DOT;
        } else {
            const int di = (pos < 2) ? pos : ((pos < 5) ? pos - 1 : pos - 2);
            const uint8_t seg = SAN_SEGMENTS[sanDigit[di]];
            if (seg & SEG_TOP)    fillRect(ctx, &dsc, x, y0, SAN_W, SAN_STROKE);
            if (seg & SEG_BOTTOM) fillRect(ctx, &dsc, x, y0 + SAN_H - SAN_STROKE, SAN_W, SAN_STROKE);
            if (seg & SEG_LEFT)   fillRect(ctx, &dsc, x, y0, SAN_STROKE, SAN_H);
            if (seg & SEG_RIGHT)  fillRect(ctx, &dsc, x + SAN_W - SAN_STROKE, y0, SAN_STROKE, SAN_H);
            if (seg & SEG_CENTER) fillRect(ctx, &dsc, x + (SAN_W - SAN_STROKE) / 2, y0, SAN_STROKE, SAN_H);
            x += SAN_W;
        }
        if (pos < 7) x += (pos == 1 || pos == 2 || pos == 4 || pos == 5) ? SAN_COLON_GAP : SAN_GAP;
    }
}

static void setHidden(lv_obj_t *o, bool hidden)
{
    if (hidden) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    else        lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static void setCardTheme(lv_obj_t *c, uint32_t top, uint32_t bottom, uint32_t border)
{
    lv_obj_set_style_bg_color(c, lv_color_hex(top), 0);
    lv_obj_set_style_bg_grad_color(c, lv_color_hex(bottom), 0);
    lv_obj_set_style_border_color(c, lv_color_hex(border), 0);
}

// Fixed-size label: its box never changes when the text gets shorter, so no remnants of the old text
// are left on the screen (a thin vertical line used to stay behind a shorter callsign).
static void fixLabel(lv_obj_t *l, lv_align_t al, lv_coord_t dx, lv_coord_t dy)
{
    lv_obj_set_width(l, 150);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(l, al, dx, dy);
}

// "Bold" caption: LVGL has no bold Montserrat here, so the same text is drawn twice, 1 px apart
static void makeBoldCaption(lv_obj_t *cap, lv_obj_t **copy, const lv_font_t *font, uint32_t color, const char *text)
{
    *copy = makeLabel(lv_obj_get_parent(cap), font, color, text);
    fixLabel(cap, LV_ALIGN_TOP_MID, 0, 0);
    fixLabel(*copy, LV_ALIGN_TOP_MID, 1, 0);
}

static void setBoldText(lv_obj_t *a, lv_obj_t *b, const char *text)
{
    lv_label_set_text(a, text);
    lv_label_set_text(b, text);
}

// Decides which cards are visible: page 1, page 2 or the diagnostic mode
static void applyView()
{
    static int lastDiag = -1;
    const bool p1 = (!diagMode && page == 0);
    const bool p2 = (!diagMode && page == 1);
    setHidden(cardBands,  !p1);
    setHidden(cardSolar,  !p1);
    setHidden(cardBeacon, !p2);
    setHidden(cardTime,   p1);                      // TFT2 clock: page 2 and diagnostic mode
    setHidden(cardDiag,   !diagMode);
    if (lastDiag != (int)diagMode) {                // recolor the clock card only when the mode changes
        lastDiag = diagMode;
        if (diagMode) setCardTheme(cardTime, COL_ORANGE_TOP, COL_ORANGE_BOTTOM, COL_ORANGE_BORDER);
        else          setCardTheme(cardTime, COL_GREEN_TOP,  COL_GREEN_BOTTOM,  COL_GREEN_BORDER);
        const uint32_t cap = diagMode ? COL_ORANGE_CAPTION : COL_GREEN_CAPTION;
        lv_obj_set_style_text_color(lblTimeCap,  lv_color_hex(cap), 0);
        lv_obj_set_style_text_color(lblTimeCap2, lv_color_hex(cap), 0);
    }
}

// Shows the page's cards, hides the others
static void showPage(int p)
{
    page = p;
    applyView();
}

static void applyClockMode(bool valid);           // defined below

static char diagDriftTxt[12] = "";
static char diagAdjTxt[12]   = "";

static void setDiag(bool on)
{
    diagMode = on;
    diagDriftTxt[0] = diagAdjTxt[0] = '\0';          // force a redraw of the values
    applyView();
    applyClockMode(timeIsValid(time(nullptr)));      // clock <-> temperature on TFT2
}

static void buildUi()
{
    lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(lv_scr_act(), LV_OPA_COVER, 0);
    lv_obj_clear_flag(lv_scr_act(), LV_OBJ_FLAG_SCROLLABLE);

    // ---- Page 1 (navy) ----
    // TFT2 (left): LUF - MUF  MHz
    cardBands = makeCard(0, COL_BLUE_TOP, COL_BLUE_BOTTOM, COL_BLUE_BORDER);
    lblLuf = makeBlock(cardBands, "LUF", 40, COL_BLUE_CAPTION, &lblLufCap);
    lv_obj_t *dash = makeLabel(cardBands, FONT_DASH, COL_BLUE_CAPTION, "-");
    lv_obj_set_style_translate_y(dash, 4, 0);       // align to the height of the digits
    lblMuf = makeBlock(cardBands, "MUF", 30, COL_BLUE_CAPTION, nullptr);
    lblUnit = makeLabel(cardBands, FONT_UNIT, COL_UNIT, "MHz");
    lv_obj_set_style_translate_y(lblUnit, 6, 0);    // vertically centered against the LUF-MUF digits
    lblEs = makeLabel(cardBands, FONT_UNIT, ALERT_COLOR, "Es");
    lv_obj_add_flag(lblEs, LV_OBJ_FLAG_FLOATING);   // outside the flex layout: placed by placeEs()
    lv_obj_add_flag(lblEs, LV_OBJ_FLAG_HIDDEN);

    // TFT1 (right): K  SFI
    cardSolar = makeCard(HALF_W, COL_BLUE_TOP, COL_BLUE_BOTTOM, COL_BLUE_BORDER);
    lblK   = makeBlock(cardSolar, "K", 30, COL_BLUE_CAPTION, nullptr);
    lblSfi = makeBlock(cardSolar, "SFI", 50, COL_BLUE_CAPTION, nullptr);

    // ---- Page 2 (dark green) ----
    // TFT2 (left): RTC clock (normal font digits or SAN digits)
    cardTime = makeCard(0, COL_GREEN_TOP, COL_GREEN_BOTTOM, COL_GREEN_BORDER);
    lblTime = makeBlock(cardTime, "RTC UTC", 150, COL_GREEN_CAPTION, &lblTimeCap);
    lv_label_set_text(lblTime, "--:--:--");         // shown until the RTC is set
    makeBoldCaption(lblTimeCap, &lblTimeCap2, FONT_CAPTION, COL_GREEN_CAPTION, "RTC UTC");
    lv_obj_t *timeBlock = lv_obj_get_parent(lblTime);

    lblTemp = makeLabel(timeBlock, FONT_UNIT, COL_VALUE, "TEMP=--.-C");   // diagnostic mode instead of the clock
    lv_obj_align(lblTemp, LV_ALIGN_BOTTOM_MID, 0, -1);
    lv_obj_add_flag(lblTemp, LV_OBJ_FLAG_HIDDEN);
    lblStormInfo = makeLabel(timeBlock, FONT_UNIT, COL_VALUE, "C=--J LI=--");   // last CAPE / LI of the centre cell
    lv_obj_align(lblStormInfo, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_add_flag(lblStormInfo, LV_OBJ_FLAG_HIDDEN);

    // normal digits: HH : MM : SS as separate labels in a row, so the gaps around the colons can be wider
    timeRow = lv_obj_create(timeBlock);
    lv_obj_remove_style_all(timeRow);
    lv_obj_set_size(timeRow, 150, 30);
    lv_obj_align(timeRow, LV_ALIGN_BOTTOM_MID, 0, 1);
    lv_obj_clear_flag(timeRow, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(timeRow, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(timeRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(timeRow, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(timeRow, 3, 0);     // extra space on both sides of every colon
    lblHH = makeLabel(timeRow, FONT_VALUE, COL_VALUE, "00");
    lblC1 = makeLabel(timeRow, FONT_VALUE, COL_VALUE, ":");
    lblMM = makeLabel(timeRow, FONT_VALUE, COL_VALUE, "00");
    lblC2 = makeLabel(timeRow, FONT_VALUE, COL_VALUE, ":");
    lblSS = makeLabel(timeRow, FONT_VALUE, COL_VALUE, "00");
    {   // Seconds label gets a fixed width (widest digit x 2): the row is re-centered only when the minute changes
        lv_coord_t wMax = 0;
        for (char ch = '0'; ch <= '9'; ch++) {
            char one[2] = { ch, 0 };
            lv_point_t sz;
            lv_txt_get_size(&sz, one, FONT_VALUE, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            if (sz.x > wMax) wMax = sz.x;
        }
        lv_obj_set_style_text_letter_space(lblSS, 0, 0);
        lv_label_set_long_mode(lblSS, LV_LABEL_LONG_CLIP);   // never wrap: a too narrow label would push the 2nd digit to a new line
        lv_obj_set_width(lblSS, 2 * wMax + 6);              // + margin for letter spacing / kerning of the pair
        lv_obj_set_style_text_align(lblSS, LV_TEXT_ALIGN_LEFT, 0);
    }
    lv_obj_add_flag(timeRow, LV_OBJ_FLAG_HIDDEN);

    sanBox = lv_obj_create(timeBlock);              // SAN digits: same place as the value label
    lv_obj_remove_style_all(sanBox);
    lv_obj_set_size(sanBox, 150, 24);               // the digits (20 px) sit where the font digits are
    lv_obj_align(sanBox, LV_ALIGN_BOTTOM_MID, 0, -2);
    lv_obj_clear_flag(sanBox, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(sanBox, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(sanBox, sanDrawCb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_flag(sanBox, LV_OBJ_FLAG_HIDDEN);

    // TFT1 (right): NCDXF band (bold caption, larger font) + beacon transmitting now (value)
    cardBeacon = makeCard(HALF_W, COL_GREEN_TOP, COL_GREEN_BOTTOM, COL_GREEN_BORDER);
    lblBeacon = makeBlock(cardBeacon, bandName[bandIdx], 150, COL_GREEN_CAPTION, &lblBand);
    lv_obj_set_style_text_font(lblBand, FONT_BAND, 0);
    makeBoldCaption(lblBand, &lblBand2, FONT_BAND, COL_GREEN_CAPTION, bandName[bandIdx]);
    lv_label_set_text(lblBeacon, "--");
    fixLabel(lblBeacon, LV_ALIGN_BOTTOM_MID, 0, 1);

    // ---- Diagnostic mode (dark orange) ----
    // TFT1 (right): daily drift and the last RTC correction (TFT2 shows the clock as usual)
    cardDiag = makeCard(HALF_W, COL_ORANGE_TOP, COL_ORANGE_BOTTOM, COL_ORANGE_BORDER);
    lblDrift = makeBlock(cardDiag, "DRIFT ms/day", 85, COL_ORANGE_CAPTION, nullptr);
    lblAdj   = makeBlock(cardDiag, "ADJ ms/10m", 65, COL_ORANGE_CAPTION, nullptr);
    lv_obj_add_flag(cardDiag, LV_OBJ_FLAG_HIDDEN);

    // ---- Storm warning (over TFT1 on every page, hidden most of the time) ----
    cardStorm = makeCard(HALF_W, COL_BLUE_TOP, COL_BLUE_BOTTOM, COL_BLUE_BORDER);   // theme is set when shown
    lblStorm  = makeLabel(cardStorm, &lv_font_montserrat_16, STORM_COL_APPROACH, "");
    lv_obj_set_style_border_width(cardStorm, 0, 0);            // no border of its own (it would show as a line)
    lv_obj_set_style_text_letter_space(lblStorm, STORM_LETTER_SPACE, 0);
    lv_obj_set_width(lblStorm, HALF_W - 4);                    // fixed width: no resize artifacts
    lv_label_set_long_mode(lblStorm, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(lblStorm, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_translate_y(lblStorm, 3, 0);               // the warning sits 3 px lower
    lv_obj_add_flag(cardStorm, LV_OBJ_FLAG_HIDDEN);

    applyView();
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

// Month 1..12 from the RTC (UTC), 0 if the RTC is not set
static int currentMonth()
{
    const time_t now = time(nullptr);
    if (!timeIsValid(now)) return 0;
    struct tm t;
    gmtime_r(&now, &t);
    return t.tm_mon + 1;
}

// K: <= 3 green, 4 or 5 orange, >= 6 red
static uint32_t kColor(int k)
{
    if (k < 0)  return COL_VALUE;
    if (k <= 3) return COL_OK;
    if (k <= 5) return COL_WARN;
    return COL_BAD;
}

// "Very good propagation" SFI limit, summer value, following the 11-year solar cycle.
// Cosine model: maximum 180 at 2024.5, minimum 85 at 2019.0 and 2030.0 (period 11 years):
//   limit = 132.5 + 47.5 * cos(2*pi*(year - 2024.5) / 11)
#define SFI_LIMIT_MAX        180.0f
#define SFI_LIMIT_MIN         85.0f
#define SFI_CYCLE_MAX_YEAR  2024.5f
#define SFI_CYCLE_YEARS      11.0f
#define SFI_WINTER_FACTOR     0.8f   // November-February: 0.8 * summer limit
#define SFI_LIMIT_NO_RTC    100      // used until the RTC is valid

// Decimal year (UTC) of "now"; NAN when the RTC is not valid
static float currentDecimalYear()
{
    const time_t now = time(nullptr);
    if (!timeIsValid(now)) return NAN;
    struct tm t;
    gmtime_r(&now, &t);
    const float daysInYear = (((t.tm_year + 1900) % 4 == 0) && (((t.tm_year + 1900) % 100 != 0) || ((t.tm_year + 1900) % 400 == 0))) ? 366.0f : 365.0f;
    return (float)(t.tm_year + 1900) + ((float)t.tm_yday + 0.5f) / daysInYear;
}

static float sfiSummerLimit(float decimalYear)
{
    const float mid = 0.5f * (SFI_LIMIT_MAX + SFI_LIMIT_MIN);
    const float amp = 0.5f * (SFI_LIMIT_MAX - SFI_LIMIT_MIN);
    return mid + amp * cosf(2.0f * (float)M_PI * (decimalYear - SFI_CYCLE_MAX_YEAR) / SFI_CYCLE_YEARS);
}

// Limit actually applied for the given month (1..12; 0 = RTC not set)
static int sfiLimitNow(int month)
{
    const float y = currentDecimalYear();
    if (isnan(y) || month == 0) return SFI_LIMIT_NO_RTC;
    float lim = sfiSummerLimit(y);
    if (month == 11 || month == 12 || month == 1 || month == 2) lim *= SFI_WINTER_FACTOR;
    return (int)(lim + 0.5f);
}

// SFI: green when it reaches the current limit, otherwise white
static uint32_t sfiColor(int sfi, int month)
{
    if (sfi <= 0) return COL_VALUE;
    return (sfi >= sfiLimitNow(month)) ? COL_OK : COL_VALUE;
}

// The alert text centered above the unit label (its width changes between "MHz" and "*MHz")
static void placeEs()
{
    if (lblEs == nullptr) return;
    lv_obj_update_layout(cardBands);
    lv_coord_t x = lv_obj_get_x(lblUnit) + (lv_obj_get_width(lblUnit) - lv_obj_get_width(lblEs)) / 2;
    lv_coord_t y = lv_obj_get_y(lblUnit) + 6 - lv_obj_get_height(lblEs);   // 6 = translate_y of the unit label
    if (y < 0) y = 0;
    lv_obj_set_pos(lblEs, x, y - ALERT_RAISE_PX);
}

// Text of the alert to show now (nullptr: none, or the "off" half of the blink). Several alerts take turns,
// one blink period (on + off) each; "Au" replaces "Es".
static const char *alertTextNow(uint8_t flags, uint32_t ms)
{
    const char *list[2];
    int n = 0;
    if (flags & ALERT_XR) list[n++] = "X-r";
    if (flags & ALERT_AU)      list[n++] = "Au";
    else if (flags & ALERT_ES) list[n++] = "Es";
    if (n == 0) return nullptr;
    const char *t = list[(ms / (2UL * ALERT_BLINK_MS)) % n];
    return ((ms / ALERT_BLINK_MS) % 2 == 0) ? t : nullptr;
}

// ---- Demo mode ---------------------------------------------------------------------------------
// Hold TFT1 on page 1 (navy) for DEMO_PRESS_MS to start a demonstration of all the warnings:
//   1. Es, Au, X-r blink twice each (6 blinks of 2 s on / 2 s off)
//   2. the blue LED blinks and the storm texts appear: "APR. STORM N!" (white), then "STORM !" (red)
//   3. the diagnostic mode for DEMO_DIAG_MS
//   4. the clock page; the demo ends.
// Nothing is downloaded or changed by the demo; it only drives the displays and the blue LED.
#define DEMO_PRESS_MS   5000
#define DEMO_ALERT_MS   (6UL * 2UL * ALERT_BLINK_MS)   // 6 blinks
#define DEMO_STORM_MS   10000UL
#define DEMO_DIAG_MS    5000UL
static bool     demoActive  = false;
static uint32_t demoStartMs = 0;
static int      demoLastPhase = -1;

static uint32_t demoTime() { return millis() - demoStartMs; }

// Phase of the demo: 0 alerts, 1 storm, 2 diagnostic mode, 3 finished
static int demoPhaseOf(uint32_t t)
{
    if (t < DEMO_ALERT_MS) return 0;
    if (t < DEMO_ALERT_MS + DEMO_STORM_MS) return 1;
    if (t < DEMO_ALERT_MS + DEMO_STORM_MS + DEMO_DIAG_MS) return 2;
    return 3;
}

static const char *demoAlertText(uint32_t t)
{
    static const char *const list[3] = { "Es", "Au", "X-r" };
    if (demoPhaseOf(t) != 0) return nullptr;
    return ((t / ALERT_BLINK_MS) % 2 == 0) ? list[(t / (2UL * ALERT_BLINK_MS)) % 3] : nullptr;
}

static bool demoStormPhase() { return demoActive && demoPhaseOf(demoTime()) == 1; }

// Storm text of the demo (nullptr: none right now); the colour goes to *color
static const char *demoStormText(uint32_t *color)
{
    if (!demoStormPhase()) return nullptr;
    const uint32_t tb = demoTime() - DEMO_ALERT_MS;
    if (tb < 3000)                  { *color = STORM_COL_APPROACH; return "APR. STORM N!"; }
    if (tb >= 5000 && tb < 8000)    { *color = STORM_COL_SEVERE;   return "STORM !"; }
    return nullptr;
}

static void demoStart()
{
    demoActive    = true;
    demoStartMs   = millis();
    demoLastPhase = -1;
    Serial.println("[DEMO] start");
}

static void demoUpdate()
{
    if (!demoActive) return;
    const int ph = demoPhaseOf(demoTime());
    if (ph == demoLastPhase) return;
    demoLastPhase = ph;
    if (ph == 2) setDiag(true);
    if (ph == 3) {
        setDiag(false);
        showPage(1);                                // the clock page
        demoActive = false;
        Serial.println("[DEMO] end");
    }
}

static void updateEs()
{
    static const char *shown = (const char *)1;      // impossible value: forces the first update
    const char *want = demoActive ? demoAlertText(demoTime()) : alertTextNow(alertFlags, millis());
    if (want == shown) return;
    shown = want;
    if (want != nullptr) {
        lv_label_set_text(lblEs, want);
        placeEs();
    }
    setHidden(lblEs, want == nullptr);
}

static void showSolarData(float lufMHz, float mufMHz, int k, int sfiValue, bool backupStation, int month, bool lufStar)
{
    char buf[12];

    fmtFreq(buf, sizeof(buf), lufMHz, (lufMHz < 10.0f) ? 1 : 0);   // the block is narrow: no decimals from 10 MHz
    lv_label_set_text(lblLuf, buf);
    lv_label_set_text(lblLufCap, lufStar ? "*LUF" : "LUF");        // "*" = estimated without foE

    fmtFreq(buf, sizeof(buf), mufMHz, 0);
    lv_label_set_text(lblMuf, buf);
    lv_label_set_text(lblUnit, backupStation ? "*MHz" : "MHz");    // "*" = data from the backup station
    placeEs();

    if (k >= 0) snprintf(buf, sizeof(buf), "%d", k); else snprintf(buf, sizeof(buf), "--");
    lv_label_set_text(lblK, buf);
    lv_obj_set_style_text_color(lblK, lv_color_hex(kColor(k)), 0);

    if (sfiValue > 0) snprintf(buf, sizeof(buf), "%d", sfiValue); else snprintf(buf, sizeof(buf), "--");
    lv_label_set_text(lblSfi, buf);
    lv_obj_set_style_text_color(lblSfi, lv_color_hex(sfiColor(sfiValue, month)), 0);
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
    const int  month  = currentMonth();

    alertFlags = (d.idxOk && (uint32_t)(nowMs - d.idxMs) < ALERT_STALE_MS) ? d.alerts : 0;

    const bool haveFoe = !isnan(d.foe) && d.foe > 0.0f;
    // Long press on TFT2 (page 1) with foE available: show the foE-less LUF (with "*") for LUF_ALT_MS
    if (lufAltActive && (int32_t)(lufAltUntilMs - nowMs) <= 0) lufAltActive = false;
    const bool altActive = lufAltActive && ionoOk && haveFoe;
    const bool lufStar = ionoOk && (!haveFoe || altActive);   // "*LUF": computed without foE (changes with time)
    const time_t nowT  = time(nullptr);
    const long   minuteKey = lufStar ? (long)(nowT / 60) : 0;

    static int  lastState  = -1;
    static long lastMinute = -1;
    const int state = (ionoOk ? 2 : 0) + (idxOk ? 1 : 0) + 4 * month + (lufStar ? 64 : 0) + 1000 * sfiLimitNow(month) + (altActive ? 100000 : 0);
    if (!fresh && state == lastState && minuteKey == lastMinute) return;
    lastState  = state;
    lastMinute = minuteKey;

    float luf = NAN, muf = NAN;
    if (ionoOk) {
        muf = d.mufd;
        if (haveFoe && !altActive) {
            IonoReading r = { d.fof2, d.mufd, d.foe };
            int doy = 0;
            if (timeIsValid(nowT)) { struct tm u; gmtime_r(&nowT, &u); doy = lufDoy(d.lat, &u); }
            luf = (float)estimate_luf(&r, doy, d.idxOk ? (float)d.sfi : -1.0f);   // the author's method (needs foE)
        } else {
            luf = lufWithoutFoe(d.lat, d.lon, d.idxOk ? d.sfi : -1, d.idxOk ? d.k : -1, d.fof2, d.mufd, nowT);
        }
    }
    showSolarData(luf, muf, idxOk ? d.k : -1, idxOk ? d.sfi : -1, ionoOk && d.fallback, month, lufStar);
}

// Diagnostic mode, TFT1: daily drift [ms/day] and the last correction passed to adjtime() [ms per 10 min]
static void updateDiag()
{
    if (!diagMode) return;
    char a[12], b[12];
    snprintf(a, sizeof(a), "%.0f", driftAv);
    snprintf(b, sizeof(b), "%d", lastAdjMs);
    if (strcmp(a, diagDriftTxt) != 0) { strcpy(diagDriftTxt, a); lv_label_set_text(lblDrift, a); }
    if (strcmp(b, diagAdjTxt)   != 0) { strcpy(diagAdjTxt, b);   lv_label_set_text(lblAdj, b); }

    static uint32_t lastTempMs = 0;                  // chip temperature on TFT2, read once a second
    static char     tempTxt[16] = "";
    const uint32_t  nowMs = millis();
    if (tempTxt[0] == '\0' || (nowMs - lastTempMs) >= 1000) {
        lastTempMs = nowMs;
        char t[16];
        snprintf(t, sizeof(t), "TEMP=%.1fC", temperatureRead());
        if (strcmp(t, tempTxt) != 0) { strcpy(tempTxt, t); lv_label_set_text(lblTemp, t); }

        StormData sd;                                // last CAPE / lifted index of the centre cell
        portENTER_CRITICAL(&g_mux);
        sd = g_storm;
        portEXIT_CRITICAL(&g_mux);
        char info[24];
        if (isnan(sd.capeC) || isnan(sd.liC)) snprintf(info, sizeof(info), "C=--J LI=--");
        else                                  snprintf(info, sizeof(info), "C=%.0fJ LI=%.1f", sd.capeC, sd.liC);
        static char lastInfo[24] = "";
        if (strcmp(info, lastInfo) != 0) { strcpy(lastInfo, info); lv_label_set_text(lblStormInfo, info); }
    }
}

// Shows the right clock object: dashes (RTC not set), normal digits or SAN digits
static void applyClockMode(bool valid)
{
    const bool san    = useSan && valid;
    const bool normal = valid && !useSan;
    setHidden(lblTimeCap,  diagMode);               // diagnostic mode: temperature instead of the clock
    setHidden(lblTimeCap2, diagMode);
    setHidden(lblTemp,     !diagMode);
    setHidden(lblStormInfo, !diagMode);
    setHidden(lblTime, valid || diagMode);
    setHidden(timeRow, !normal || diagMode);
    setHidden(sanBox,  !san || diagMode);
    if (san) lv_obj_invalidate(sanBox);
}

// Only reads and displays the system time (the RTC). Setting/correcting it is done elsewhere.
static void updateClock()
{
    static time_t lastKey = (time_t)-1;
    static bool   lastSan = false;
    static bool   lastLocal = false;
    static char   cHH[3] = "", cMM[3] = "", cSS[3] = "";
    const time_t now   = time(nullptr);
    const bool   valid = timeIsValid(now);
    const time_t key   = valid ? now : 0;
    if (key == lastKey && useSan == lastSan && useLocal == lastLocal) return;    // refresh only once per second
    const bool modeChanged = (useSan != lastSan) || (lastKey == (time_t)-1) || ((key == 0) != (lastKey == 0));
    if (useLocal != lastLocal || lastKey == (time_t)-1) {
        setBoldText(lblTimeCap, lblTimeCap2, useLocal ? "RTC LOCAL" : "RTC UTC");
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
        char hh[3], mm[3], ss[3];
        snprintf(hh, sizeof(hh), "%02d", t.tm_hour);
        snprintf(mm, sizeof(mm), "%02d", t.tm_min);
        snprintf(ss, sizeof(ss), "%02d", t.tm_sec);
        if (strcmp(hh, cHH)) { strcpy(cHH, hh); lv_label_set_text(lblHH, hh); }
        if (strcmp(mm, cMM)) { strcpy(cMM, mm); lv_label_set_text(lblMM, mm); }
        if (strcmp(ss, cSS)) { strcpy(cSS, ss); lv_label_set_text(lblSS, ss); }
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
    setBoldText(lblBand, lblBand2, bandName[bandIdx]);
    updateBeacon(true);
}

// ----------------------------------------------------------------------------
//  Scheduling: storm checks (with ionosonde and K/SFI riding on them), daily NTP, RTC correction
// ----------------------------------------------------------------------------
static bool stormMode = false;                  // storm mode: fast checks, blue LED, warning text
static int  stormZeroPolls = 0;                 // consecutive all-zero answers in storm mode
static uint32_t stormNextPollMs = 0;
static int  stormSig[5] = { 0, 0, 0, 0, 0 };    // last answer: C, N, E, S, W
static int  stormMax = 0;

static bool inDownloadWindow(time_t now)
{
    struct tm lt;                               // local hour of the day (TZ_LOCAL_STRING)
    localtime_r(&now, &lt);
    return (lt.tm_hour >= DOWNLOAD_HOUR_FROM && lt.tm_hour < DOWNLOAD_HOUR_TO);
}

static void stormEnd(bool refreshData)
{
    stormMode = false;
    stormZeroPolls = 0;
    for (int i = 0; i < 5; i++) stormSig[i] = 0;
    stormMax = 0;
    Serial.println("[STORM] storm mode off");
    if (refreshData) requestNet(REQ_IONO | REQ_INDICES);   // the data may have gone stale meanwhile
}

// Takes a new storm answer from the network task and updates the storm mode
static void stormProcessResult()
{
    if (!g_stormNew) return;
    StormData d;
    portENTER_CRITICAL(&g_mux);
    d = g_storm;
    g_stormNew = false;
    portEXIT_CRITICAL(&g_mux);
    if (!d.valid) return;                       // failed check: nothing changes

    stormSig[0] = d.c; stormSig[1] = d.n; stormSig[2] = d.e; stormSig[3] = d.s; stormSig[4] = d.w;
    stormMax = 0;
    for (int i = 0; i < 5; i++) if (stormSig[i] > stormMax) stormMax = stormSig[i];

    if (stormMax > 0) {
        stormZeroPolls = 0;
        if (!stormMode) {
            stormMode = true;
            stormNextPollMs = millis() + STORM_POLL_ACTIVE_MIN * 60000UL;
            Serial.println("[STORM] storm mode on");
            if (diagMode) setDiag(false);       // the diagnostic mode is left when a storm starts
        }
    } else if (stormMode) {
        if (++stormZeroPolls >= STORM_CLEAR_POLLS) stormEnd(inDownloadWindow(time(nullptr)));
    }
}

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

    struct tm lt;
    localtime_r(&now, &lt);
    const bool inWindow = (lt.tm_hour >= DOWNLOAD_HOUR_FROM && lt.tm_hour < DOWNLOAD_HOUR_TO);

    if (stormMode && !inWindow) stormEnd(false);          // nothing is downloaded outside the window

    if (stormMode) {
        // storm mode: fast storm checks only (no ionosonde / K/SFI)
        if (!netBusy && (int32_t)(millis() - stormNextPollMs) >= 0) {
            stormNextPollMs = millis() + STORM_POLL_ACTIVE_MIN * 60000UL;
            requestNet(REQ_STORM);
        }
    }

    if (token != lastNetToken) {
        uint32_t req = 0;
        if (inWindow && !stormMode) {
            // storm check every STORM_POLL_NORMAL_MIN minutes counted from the start of the window;
            // the ionosonde and K/SFI downloads ride on every n-th check (the first one fetches everything)
            const int minutes = (lt.tm_hour - DOWNLOAD_HOUR_FROM) * 60 + lt.tm_min;
            if (minutes % STORM_POLL_NORMAL_MIN == 0) {
                const int n = minutes / STORM_POLL_NORMAL_MIN;
                req |= REQ_STORM;
                if (n % STORM_IONO_EVERY == 0)    req |= REQ_IONO;
                if (n % STORM_INDICES_EVERY == 0) req |= REQ_INDICES;
            }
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

// Blue LED: 50 ms pulse every 2 s in storm mode
static void stormLedUpdate()
{
    static bool lastOn = false;
    const bool on = (stormMode || demoStormPhase()) && ((millis() % STORM_LED_PERIOD_MS) < STORM_LED_ON_MS);
    if (on != lastOn) {
        lastOn = on;
        digitalWrite(STORM_LED_PIN, on ? HIGH : LOW);
    }
}

// Warning text over TFT1: for STORM_TEXT_SHOW_MS every STORM_TEXT_PERIOD_MS while the last answer has a level > 0.
//  - all levels <= 1 : white "APR. STORM X!" (X = directions with level 1; N, E, S, W, C; up to 2 of them)
//  - any level >= 2  : yellow (max 2) / red (max 3) "STORM X!" (X = directions with level >= 2, 1-2 letters,
//                      none of them C); more than 2 directions or C: "STORM !"
// No warnings in the diagnostic mode (it is left when a storm starts).
// A cover card in the colours of the current TFT1 page (navy / green) hides the normal
// content while the text is shown; afterwards the page content is visible again.
static void stormTextUpdate()
{
    static bool shown = false;
    static char lastTxt[24] = "";
    uint32_t demoColor = 0;
    const char *demoTxt = demoStormText(&demoColor);                    // the demo mode overrides the real warnings
    const bool want = (demoTxt != nullptr) ||
                      (!demoActive && stormMode && !diagMode && stormMax > 0 && ((millis() % STORM_TEXT_PERIOD_MS) < STORM_TEXT_SHOW_MS));
    if (!want) {
        if (shown) {
            shown = false;
            setHidden(cardStorm, true);
            lv_obj_invalidate(lv_scr_act());            // full repaint: no remnants of the warning (thin line)
        }
        return;
    }

    char txt[24];
    uint32_t color;
    if (demoTxt != nullptr) {
        snprintf(txt, sizeof(txt), "%s", demoTxt);
        color = demoColor;
    } else {
        const char  dirChar[5]  = { 'C', 'N', 'E', 'S', 'W' };
        const int   order[5]    = { 1, 2, 3, 4, 0 };               // N, E, S, W, C
        const int   minLevel    = (stormMax <= 1) ? 1 : 2;
        char letters[6] = "";
        int  count = 0;
        bool hasC = false;
        for (int j = 0; j < 5; j++) {
            const int i = order[j];
            if (stormSig[i] >= minLevel) {
                letters[count < 5 ? count : 4] = dirChar[i];
                count++;
                if (i == 0) hasC = true;
            }
        }
        letters[count < 5 ? count : 5] = '\0';

        if (stormMax <= 1) {
            color = STORM_COL_APPROACH;
            if (count <= 2) snprintf(txt, sizeof(txt), "APR. STORM %s!", letters);
            else            snprintf(txt, sizeof(txt), "APR. STORM !");
        } else {
            color = (stormMax == 2) ? STORM_COL_STORM : STORM_COL_SEVERE;
            if (count >= 1 && count <= 2 && !hasC) snprintf(txt, sizeof(txt), "STORM %s!", letters);
            else                                  snprintf(txt, sizeof(txt), "STORM !");
        }
    }

    // colours of the page currently shown on TFT1
    static int lastTheme = -1;
    const int theme = page;                                      // 0 navy, 1 green
    if (theme != lastTheme) {
        lastTheme = theme;
        if (theme == 1) setCardTheme(cardStorm, COL_GREEN_TOP,  COL_GREEN_BOTTOM,  COL_GREEN_BORDER);
        else                 setCardTheme(cardStorm, COL_BLUE_TOP,   COL_BLUE_BOTTOM,   COL_BLUE_BORDER);
    }

    if (!shown || strcmp(txt, lastTxt) != 0) {
        // largest enabled Montserrat size whose text fits into the display (enable 18..24 in lv_conf.h for more choice)
        static const lv_font_t *const stormFonts[] = {
            &lv_font_montserrat_26,
#if LV_FONT_MONTSERRAT_24
            &lv_font_montserrat_24,
#endif
#if LV_FONT_MONTSERRAT_22
            &lv_font_montserrat_22,
#endif
#if LV_FONT_MONTSERRAT_20
            &lv_font_montserrat_20,
#endif
#if LV_FONT_MONTSERRAT_18
            &lv_font_montserrat_18,
#endif
            &lv_font_montserrat_16
        };
        const lv_font_t *font = stormFonts[(sizeof(stormFonts) / sizeof(stormFonts[0])) - 1];
        for (size_t i = 0; i < sizeof(stormFonts) / sizeof(stormFonts[0]); i++) {
            lv_point_t sz;
            lv_txt_get_size(&sz, txt, stormFonts[i], STORM_LETTER_SPACE, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            if (sz.x <= HALF_W - 6) { font = stormFonts[i]; break; }
        }
        lv_obj_set_style_text_font(lblStorm, font, 0);
        lv_obj_set_style_text_color(lblStorm, lv_color_hex(color), 0);
        lv_label_set_text(lblStorm, txt);
        strcpy(lastTxt, txt);
        lv_obj_move_foreground(cardStorm);
        setHidden(cardStorm, false);
        lv_obj_invalidate(lv_scr_act());
        shown = true;
    }
}

// ----------------------------------------------------------------------------
//  Touch
//    TFT2 (left):  short tap = switch page; long press on the right half = SAN digits (page 2);
//                  long press on the left half = clock UTC <-> local (page 2)
//    TFT1 (right): page 2 only: short tap on the left half = band down, on the right half = band up
//    TFT1 + TFT2 : two fingers held for DIAG_PRESS_MS = diagnostic mode; long press on TFT1 leaves it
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
    static uint32_t    bothMs      = 0;              // when two fingers (TFT1 + TFT2) were first seen together
    static bool        diagFired   = false;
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
    }

    // Demo mode: hold TFT1 on page 1 (navy) for DEMO_PRESS_MS
    static bool demoFired = false;
    if (!down) demoFired = false;
    if (down && active == 1 && !demoFired && !demoActive && !diagMode && !stormMode && page == 0 &&
        (region == REG_TFT1_LEFT || region == REG_TFT1_RIGHT) && (nowMs - pressMs) >= DEMO_PRESS_MS) {
        demoFired   = true;
        longHandled = true;                         // the release is not a tap
        demoStart();
    }

    // Two fingers held at once, one on TFT1 and one on TFT2: enter the diagnostic mode.
    // (Leaving it: long press on TFT1, see below.)
    if (active == 2 && !diagMode) {
        const TouchRegion r0 = classifyTouch(tp.tp[0].y);
        const TouchRegion r1 = classifyTouch(tp.tp[1].y);
        const bool t1_0 = (r0 == REG_TFT1_LEFT || r0 == REG_TFT1_RIGHT);
        const bool t1_1 = (r1 == REG_TFT1_LEFT || r1 == REG_TFT1_RIGHT);
        if (t1_0 != t1_1) {                         // exactly one of them is on TFT1
            longHandled = true;                     // this touch is no longer a tap / long press
            if (bothMs == 0) bothMs = nowMs;
            if (!diagFired && (nowMs - bothMs) >= DIAG_PRESS_MS) {
                diagFired = true;
                setDiag(true);
            }
        } else {
            bothMs = 0;
        }
    } else {
        bothMs = 0;
        if (active == 0) diagFired = false;
    }

    // Diagnostic mode: long press on TFT1 leaves it
    if (diagMode && down && !longHandled && (nowMs - pressMs) >= LONG_PRESS_MS &&
        (region == REG_TFT1_LEFT || region == REG_TFT1_RIGHT)) {
        longHandled = true;
        setDiag(false);
    }

    if (down && !longHandled && !diagMode && (nowMs - pressMs) >= LONG_PRESS_MS) {
        longHandled = true;                         // after this the release is no longer a tap
        if (page == 0 && (region == REG_TFT2_LEFT || region == REG_TFT2_RIGHT)) {
            lufAltActive  = true;                   // page 1: show the foE-less LUF for 3 s (only has an effect if foE exists)
            lufAltUntilMs = nowMs + LUF_ALT_MS;
        }
        if (page == 1) {
            if (region == REG_TFT2_RIGHT) useSan = !useSan;        // SAN digits <-> normal digits
            if (region == REG_TFT2_LEFT)  useLocal = !useLocal;    // UTC <-> local time
        }
    }

    if (!down && wasDown) {                         // release (edge) = short tap
        if (!longHandled && diagMode) {
            // diagnostic mode: TFT2 left half dims the backlight, right half brightens it
            if (region == REG_TFT2_LEFT || region == REG_TFT2_RIGHT) {
                backlightLevel += (region == REG_TFT2_RIGHT) ? BACKLIGHT_STEP : -BACKLIGHT_STEP;
                if (backlightLevel > 255) backlightLevel = 255;
                if (backlightLevel < BACKLIGHT_MIN) backlightLevel = BACKLIGHT_MIN;
                backlightApplied = -1;                           // applied in the main loop
                prefs.begin("spaceclock", false);                 // keep the setting over power cycles
                prefs.putUChar("backlight", (uint8_t)backlightLevel);
                prefs.end();
            }
        } else if (!longHandled) {
            if (region == REG_TFT2_LEFT || region == REG_TFT2_RIGHT) {
                showPage(page == 0 ? 1 : 0);        // short tap on TFT2: switch page
            } else if (page == 1 && region == REG_TFT1_LEFT) {
                bandStep(-1);                       // TFT1 left half: band down
            } else if (page == 1 && region == REG_TFT1_RIGHT) {
                bandStep(+1);                       // TFT1 right half: band up
            }
        }
    }
    wasDown = down;
    touchHeld = down;

    // Diagnostic mode: leave it after DIAG_TIMEOUT_MS without any touch
    static uint32_t lastTouchMs = 0;
    if (down || !diagMode) lastTouchMs = nowMs;
    else if ((uint32_t)(nowMs - lastTouchMs) >= DIAG_TIMEOUT_MS) setDiag(false);
}

// ----------------------------------------------------------------------------
void setup()
{
    Serial.begin(115200);

    pinMode(STORM_LED_PIN, OUTPUT);
    digitalWrite(STORM_LED_PIN, LOW);
    pinMode(TOUCH_CE_PIN, OUTPUT);
    digitalWrite(TOUCH_CE_PIN, HIGH);

    prefs.begin("spaceclock", true);            // stored brightness (flash)
    backlightLevel = prefs.getUChar("backlight", BACKLIGHT_LEVEL);
    prefs.end();
    if (backlightLevel < BACKLIGHT_MIN) backlightLevel = BACKLIGHT_MIN;

    tft.begin();                                // init of both panels (CS1 and CS2 are then both LOW)
    tft.backlight(backlightLevel);
    backlightApplied = backlightLevel;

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
    showSolarData(NAN, NAN, -1, -1, false, 0, false);

    // The RTC runs on UTC; the TZ variable only matters for localtime_r() (local clock, download window)
    setenv("TZ", TZ_LOCAL_STRING, 1);
    tzset();

    // Stored daily drift estimate (flash)
    prefs.begin("spaceclock", true);
    driftAv = prefs.getFloat("driftAv", 0.0f);
    lastSyncEpoch = (time_t)prefs.getULong("lastSync", 0);
    prefs.end();
    Serial.print("[RTC] driftAv from flash = ");
    Serial.println(driftAv);

    sntp_set_time_sync_notification_cb(ntpSyncCallback);

    // Background network task; first session: set the RTC and download all the data
    xTaskCreatePinnedToCore(netTask, "net", 16384, NULL, 1, &netTaskHandle, 0);
    requestNet(REQ_NTP | REQ_IONO | REQ_INDICES | REQ_STORM);   // the first check also fills CAPE / LI in the diagnostic mode

    updateClock();
    updateBeacon(true);
}

// Display off in the night hours (local time), otherwise the stored brightness
static void updateBacklight()
{
    static uint32_t lastMs = 0;
    const uint32_t nowMs = millis();
    if (backlightApplied >= 0 && (nowMs - lastMs) < 1000) return;      // checked once a second (or right after a change)
    lastMs = nowMs;
    int want = backlightLevel;
    const time_t now = time(nullptr);
    if (timeIsValid(now) && DISPLAY_OFF_HOUR_FROM < DOWNLOAD_HOUR_FROM) {
        struct tm lt;
        localtime_r(&now, &lt);
        if (lt.tm_hour >= DISPLAY_OFF_HOUR_FROM && lt.tm_hour < DOWNLOAD_HOUR_FROM) want = 0;
    }
    if (want != backlightApplied) {
        backlightApplied = want;
        tft.backlight(want);
    }
}

// Waits for the next pass of loop(): light sleep when allowed, otherwise a short delay
static void idleWait()
{
#if LIGHT_SLEEP_ENABLE
    const bool wifiOff = (WiFi.getMode() == WIFI_OFF);
    const bool displayOff = (backlightApplied == 0);             // only with the display off
    if (!netBusy && wifiOff && !touchHeld && displayOff) {
        uint32_t waitMs = LIGHT_SLEEP_SLICE_MS;
        struct timeval tv;                                       // wake at the next full second
        gettimeofday(&tv, nullptr);
        const uint32_t toSecond = (uint32_t)((1000000UL - (uint32_t)tv.tv_usec) / 1000UL) + 2;
        if (toSecond < waitMs) waitMs = toSecond;
        if (stormMode) {                                         // blue LED edges
            const uint32_t m = millis() % STORM_LED_PERIOD_MS;
            const uint32_t toEdge = (m < STORM_LED_ON_MS) ? (STORM_LED_ON_MS - m) : (STORM_LED_PERIOD_MS - m);
            if (toEdge < waitMs) waitMs = toEdge;
        }
        if (waitMs < 1) waitMs = 1;
        Serial.flush();
        esp_sleep_enable_timer_wakeup((uint64_t)waitMs * 1000ULL);
        esp_light_sleep_start();
        return;
    }
#endif
    delay(5);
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
    demoUpdate();
    updateEs();
    updateDiag();
    stormProcessResult();
    scheduler();
    stormLedUpdate();
    stormTextUpdate();
    lv_timer_handler();
    updateBacklight();
    idleWait();
}
