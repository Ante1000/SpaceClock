/*
 * SpaceClock - Freenove ESP32-S3 Display 2.8" (FNK0104B: ILI9341 240x320, capacitive FT6336U touch) - LVGL
 *
 * Landscape 320 x 240, ONE screen: everything sits in a single rounded "capsule" along the screen edges.
 *
 *   top      : LUF [MHz]   <middle field>   MUF [MHz]   ("MHz" is a small amber label right behind the caption)
 *              middle field, a tap switches it in a loop: 1. date + weather (temperature, pressure with a 3 h trend arrow,
 *              sky)  2. the bands 160 ... 10 m (green: inside LUF..MUF, grey: outside)  3. VOACAP reliability chart (home QTH ->
 *              one of 6 regions, a new region every 15 s).  An alert blinks over it (2 s on / 2 s off): E sporadic ! / MID LAT
 *              Aurora / HI LAT Aurora / Flare! / Blackout!
 *   2nd row  : K   SFI   SN   B   X-ray   (bright orange when high; the "X" caption is dropped for an X-class flare)
 *   middle   : RTC clock (UTC or local; normal digits or SAN digits)
 *   bottom   : NCDXF band, the beacon transmitting now, its frequency and its QTH
 *   diag mode (dark orange): CAPE / LI, chip temperature, clock, RTC drift + correction, brightness
 *
 * Touch (landscape coordinates, x 0..319, y 0..239):
 *   - top line = 4 quarters of 80 px; its middle field loops: logo only -> date + weather -> bands -> VOACAP chart -> ...
 *       tap on the left quarter                   : previous page of the loop
 *       tap on the right quarter                  : next page of the loop
 *       tap on the two middle quarters            : VOACAP chart: next region (NAE, NAW, JA, ...);
 *                                                    date page: date + weather <-> date alone (bigger, centred);
 *                                                    logo / bands page: nothing
 *       long press on the two middle quarters (0.8 s) : the VOACAP settings menu; on the logo page instead the
 *                                                    hands of the logo switch between local time (LOC) and UTC
 *   - long press on LUF, the left quarter (0.6 s): show the "*LUF" (estimated without foE) for 3 s
 *   - tap on the clock                          : UTC <-> local time
 *   - long press on the clock (0.6 s)           : normal digits <-> SAN digits
 *   - tap on the left / right quarter of the bottom field : NCDXF band down / up (20 -> 17 -> 15 -> 12 -> 10 m)
 *   - tap on the middle of the bottom field (quarters 2 and 3) : next page: NCDXF beacon -> random ham radio maxims
 *                                                  (italic, centred, a new one every 20 s) -> [DX cluster, reserved, if switched on in Settings]
 *   - long press in the right quarter of the top line (1 s) : diagnostic mode on / off (it also ends after 60 s without a touch);
 *                                                  (also ends when a storm starts)
 *   - tap on the small gear (bottom left, above the line over the NCDXF field) : settings menu
 *   - tap on the "?" (bottom right, same height)    : About screen (any tap or 60 s closes it)
 *   - hold the K / SFI / SN / B / X-ray row for 5 s: demo of the alerts and storm warnings
 *
 * Settings menu (green; small gear on the main screen, everything is kept in flash):
 *   WiFi SSID and password (on-screen keyboard), background brightness (%), QTH latitude / longitude (decimal, 3 decimals,
 *   used for the storm check), local time zone (city list), ionosonde and backup ionosonde (list), ON hour (data downloads and
 *   screen switch on) and OFF hour (screen switches off, up to the ON hour), region of the "E sporadic" alert (Europe / North
 *   America), storm alert ON / OFF. The values in the source are only the defaults for a fresh board.
 *
 * Data (downloaded in a background task, the UI never blocks):
 *   - NTP sync of the RTC (UTC) + drift measurement + temperature/drift RTC correction
 *   - MUF(3000), foF2 and foE from the KC2G ionosonde network (PQ052, fallback SO148)
 *   - K index, SFI, sunspot number, X-ray class and the E-sporadic / aurora alerts from hamqsl.com
 *   - LUF is estimated from foE / MUF / foF2 (see estimate_luf()); when foE is missing the label
 *     becomes "*LUF": a night model (P.372 noise table: month, UT hour; K, SFI) or the solar zenith angle + SFI by day (lufWithoutFoe())
 *   - VOACAP band reliability (UTC hour x band) for 6 regions from a HamClock-compatible "fetchBandConditions" service
 *     (server URL in the VOACAP settings; downloaded only while the chart page is on the screen,
 *     when the data are older than 90 min; see the credits in README.md)
 *   - NCDXF beacon schedule is computed from the RTC (UTC)
 *   - Storm warning (Open-Meteo, 5 points: QTH and ~18.5 km N/E/S/W): see "Storm detection" below; the same request also
 *     brings the temperature, the sea-level pressure and the weather code of the QTH (shown in the middle of the top field)
 *
 * Required libraries (Arduino Library Manager, or the zip files in the Freenove repository
 * https://github.com/Freenove/Freenove_ESP32_S3_Display, folder Libraries/FNK0104AB):
 *   - lvgl 8.3.x or 8.4.x (NOT version 9) with the lv_conf.h from the folder "lvgl_config" of this sketch
 *     (overwrite libraries/lvgl/src/lv_conf.h with it when that file exists - it overrides every other lv_conf.h)
 *     (if the library has no lvgl/src/lv_conf.h, copy it next to the lvgl folder in Arduino/libraries)
 *   - LovyanGFX 1.x (Library Manager, author lovyan03): the display driver; no setup file is needed, the pins are in the sketch.
 *     (DISPLAY_LOVYANGFX 0 in the source switches back to TFT_eSPI 2.5.43 with the Freenove setup file
 *     FNK0104AB_2.8_240x320_ILI9341.h from Libraries/FNK0104AB/TFT_eSPI_Setups_v1.3.zip - on the Arduino core 3.x it reset the board)
 *   The touch controller is read by a small software I2C (or through Wire, see TOUCH_SOFT_I2C); the RGB LED needs no library either.
 *
 * Arduino IDE: board "ESP32S3 Dev Module", Flash Size 16MB. Works with ESP32 core 2.0.x and 3.x.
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
#include <esp_system.h>
#include <Preferences.h>
#include <ctype.h>
#include <strings.h>
// The boot trace showed the board resetting (interrupt watchdog) inside Wire.begin() on the Freenove board, so the FT6336U
// touch controller is read with a small software (bit-banged) I2C by default. 0 = the hardware I2C of the Arduino core (Wire).
#define TOUCH_SOFT_I2C 1
#if !TOUCH_SOFT_I2C
#include <Wire.h>
#endif
// Display driver. LovyanGFX (default): on the Freenove board with the Arduino core 3.x TFT_eSPI.begin() made the next WiFi.mode() /
// Wire.begin() reset the board (interrupt watchdog; found with a boot bisect), while LovyanGFX works. 0 = TFT_eSPI.
#define DISPLAY_LOVYANGFX 1
#if DISPLAY_LOVYANGFX
#define LGFX_USE_V1
#include <LovyanGFX.hpp>
#else
#include <TFT_eSPI.h>      // ILI9341 driver (Freenove setup selected in User_Setup_Select.h)
#endif
#include <lvgl.h>

// The sketch needs these LVGL fonts and widgets. If one is missing, the lv_conf.h that LVGL really uses is not the one
// from lvgl_config/ (see the README, "lv_conf.h": it must replace libraries/lvgl/src/lv_conf.h).
#if !(LV_FONT_MONTSERRAT_8 && LV_FONT_MONTSERRAT_10 && LV_FONT_MONTSERRAT_12 && LV_FONT_MONTSERRAT_14 && LV_FONT_MONTSERRAT_16 && \
      LV_FONT_MONTSERRAT_20 && LV_FONT_MONTSERRAT_22 && LV_FONT_MONTSERRAT_24 && LV_FONT_MONTSERRAT_26 && LV_FONT_MONTSERRAT_28 && \
      LV_FONT_MONTSERRAT_32 && LV_FONT_MONTSERRAT_36 && LV_FONT_MONTSERRAT_40 && LV_FONT_MONTSERRAT_48)
#error "Missing Montserrat fonts: copy lvgl_config/lv_conf.h over libraries/lvgl/src/lv_conf.h (sizes 8 10 12 14 16 20 22 24 26 28 32 36 40 48 are needed)."
#endif
#if !(LV_USE_KEYBOARD && LV_USE_TEXTAREA && LV_USE_ROLLER && LV_USE_SLIDER && LV_USE_CHART && LV_USE_CANVAS)
#error "Missing LVGL widgets: copy lvgl_config/lv_conf.h over libraries/lvgl/src/lv_conf.h (keyboard, textarea, roller, slider, chart, canvas are needed)."
#endif
#include "logo.h"          // SpaceClock logo (About screen)
#include "ham_maxims.h"   // 180 ham radio maxims (page 2 of the bottom field)
#include "nondx_stations.h"   // the non-DX prefix lists of the DX spots (Exclude non-DX spots)

// Boot trace on the serial monitor (115200): the last "[BOOT]" line before a reset shows the step that hangs or crashes
#define DEBUG_NO_NET   0                        // 1 = do not start the network task (to find out whether it causes a reset loop)
// (a macro, not a function: the Arduino IDE puts the prototypes of the first function of a sketch above the type definitions)
#define bootStep(what) do { \
        Serial.printf("[BOOT] %-14s t=%lu ms  free heap=%u\n", (what), (unsigned long)millis(), (unsigned)ESP.getFreeHeap()); \
        Serial.flush();                         /* so that the line is not lost when the board resets right after it */ \
    } while (0)

extern "C" { extern const lv_font_t font_italic_12; extern const lv_font_t font_italic_16; }   // Montserrat Medium Italic 12 / 16 px (font_italic_12.c, font_italic_16.c)
extern "C" { extern const lv_font_t font_tiny_7; }      // Montserrat Medium 7 px, only L O C U T (font_tiny_7.c): "LOC" / "UTC" on the logo dial

// ----------------------------------------------------------------------------
//  User settings
// ----------------------------------------------------------------------------
// WiFi: these are only the defaults. Normally you enter the name and the password in the settings menu
// (gear on the main screen); they are then kept in flash.
#define WIFI_SSID        "YOUR_WIFI_SSID"
#define WIFI_PASSWORD    "YOUR_WIFI_PASSWORD"
#define WIFI_TIMEOUT_MS  20000UL

// The RTC always runs on UTC and the clock starts in UTC. A tap on the clock switches it to
// local time (this time zone) and back. Beacons always use UTC.
// The local time zone is also used for the download window and the display-off hours below.
// set your local time parameters: default = index of a city in the list tzCity[] below
// (2 = Paris, Warsaw: "CET-1CEST,M3.5.0,M10.5.0/3"); it can be changed in the settings menu
#define TZ_DEFAULT_INDEX 2
#define TZ_LOCAL_STRING  (tzCity[cfg.tz].posix)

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
// ---- Settings kept in flash (settings menu: small gear on the main screen) ----
// The values written here are only the defaults used until the menu saves something.
#define QTH_LAT_DEFAULT   50.040f               // your QTH (Krakow), used for the storm check (Open-Meteo)
#define QTH_LON_DEFAULT   19.950f
// VOACAP band-conditions service (HamClock "fetchBandConditions" protocol), e.g. your own instance of
// https://github.com/openhamclock/voacap-service (AGPLv3):  "http://your-server:8080/ham/HamClock/fetchBandConditions.pl"
// Default: the public server of the OpenHamClock / HamClock project (please keep the refresh rate low: about every 3 hours;
// see the credits in the README). A URL typed in the VOACAP settings (long press on the middle of the top field) is kept in flash.
#define VOACAP_URL_DEFAULT "https://ohb.hamclock.app/ham/HamClock/fetchBandConditions.pl"
#define VC_REGIONS          6
#define VC_BANDS            9                   // reliability columns of the service: 80 60 40 30 20 17 15 12 10 m
#define ON_HOUR_DEFAULT    7                    // data downloads and the screen are ON from this local hour ...
#define OFF_HOUR_DEFAULT   1                    // ... the screen is OFF from this local hour up to the ON hour (01:00-06:59)

struct TzCity { const char *name; const char *posix; };
static const TzCity tzCity[] = {
    { "London",                      "GMT0BST,M3.5.0/1,M10.5.0" },
    { "Lisbon",                      "WET0WEST,M3.5.0/1,M10.5.0" },
    { "Paris, Warsaw",       "CET-1CEST,M3.5.0,M10.5.0/3" },
    { "Athens, Helsinki",      "EET-2EEST,M3.5.0/3,M10.5.0/4" },
    { "Istanbul",                    "<+03>-3" },
    { "Moscow",                      "MSK-3" },
    { "Dubai",                       "<+04>-4" },
    { "Delhi",                       "IST-5:30" },
    { "Bangkok",                     "<+07>-7" },
    { "Singapore",          "CST-8" },
    { "Tokyo, Seoul",                "JST-9" },
    { "Sydney",                      "AEST-10AEDT,M10.1.0,M4.1.0/3" },
    { "Auckland",                    "NZST-12NZDT,M9.5.0,M4.1.0/3" },
    { "Honolulu",                    "HST10" },
    { "Anchorage",                   "AKST9AKDT,M3.2.0,M11.1.0" },
    { "Los Angeles",                 "PST8PDT,M3.2.0,M11.1.0" },
    { "Denver",                      "MST7MDT,M3.2.0,M11.1.0" },
    { "Chicago",                     "CST6CDT,M3.2.0,M11.1.0" },
    { "New York",                    "EST5EDT,M3.2.0,M11.1.0" },
    { "Sao Paulo",                   "<-03>3" },
    { "UTC",                         "UTC0" }
};
#define TZ_COUNT (sizeof(tzCity) / sizeof(tzCity[0]))

// KC2G ionosondes that were reporting in the stations.json snapshot (alphabetical); more codes: https://prop.kc2g.com
struct IonoStation { const char *code; const char *name; };
static const IonoStation ionoStation[] = {
    { "AT138", "Athens, Greece" },
    { "BBJ3R", "Bahia Blanca, Argentina" },
    { "BVJ03", "Boa Vista, Brazil" },
    { "CGK21", "Campo Grande, Brazil" },
    { "CB53N", "Canberra, Australia" },
    { "DW41K", "Darwin, Australia" },
    { "DB049", "Dourbes, Belgium" },
    { "FF051", "Fairford, England" },
    { "GA762", "Gakona, AK, USA" },
    { "GM037", "Gibilmanna, Italy" },
    { "GR13L", "Grahamstown, South Africa" },
    { "GU513", "Guam, USA" },
    { "HE13N", "Hermanus, South Africa" },
    { "HO54K", "Hobart, Australia" },
    { "IF843", "Idaho Natl Lab, ID, USA" },
    { "JR055", "Juliusruh, Germany" },
    { "MHJ45", "Millstone Hill, MA, USA" },
    { "NI135", "Nicosia, Cyprus" },
    { "ND61R", "Niue Island" },
    { "PF765", "Poker Flat, AK, USA" },
    { "PQ052", "Pruhonice, Czech Republic" },
    { "RM041", "Rome, Italy" },
    { "RO041", "Rome, Italy" },
    { "EB040", "Roquetes, Spain" },
    { "SAA0K", "Sao Luis, Brazil" },
    { "SO148", "Sopron, Hungary" },
    { "TV51R", "Townsville, Australia" },
    { "TR169", "Tromso, Norway" },
    { "TUJ2O", "Tucuman, Argentina" },
    { "MZ152", "Warsaw, Poland" }
};
#define IONO_COUNT (sizeof(ionoStation) / sizeof(ionoStation[0]))

struct VcRegion { char abbr[5]; char name[16]; float lat, lon; };   // a VOACAP target: shown abbreviation, name, position [deg]
struct Settings {
    char     ssid[33];
    char     pass[65];
    float    lat, lon;            // QTH [deg], decimal, 3 decimals are enough (~110 m)
    uint8_t  tz;                  // index in tzCity[]
    char     stPrimary[8];        // ionosonde codes (KC2G)
    char     stBackup[8];
    uint8_t  onHour, offHour;     // local hours: see ON_HOUR_DEFAULT / OFF_HOUR_DEFAULT
    uint8_t  esNA;                // E sporadic alert: 0 = Europe, 1 = North America
    uint8_t  stormOn;             // storm alert: 1 = ON
    uint8_t  dxcOn;               // DX cluster page in the loop of the bottom field: 1 = ON (needs a permanent internet connection)
    char     vcUrl[100];          // VOACAP service URL ("" = off)
    uint16_t vcPower;             // transmitter power [W]
    uint8_t  vcMode;              // index in vcMode[]
    float    vcToa;               // minimum take-off angle [deg]
    VcRegion vcReg[VC_REGIONS];   // the 6 targets of the chart
    char     dxHost[40];          // DX cluster (telnet): host, port, the callsign used to log in, poll period [s], max spot age [min]
    uint16_t dxPort;
    char     dxCall[12];
    char     dxFlt[40];           // callsign filter: spots of these callsigns only (prefixes or patterns with * ?, separated by spaces / commas), "" = all
    uint16_t dxInt;
    uint16_t dxAge;
    uint8_t  dxHist;              // pages of the history of the DX spots, 1 ... 40 (4 spots per page; 1 = no history)
    uint32_t dxBands;             // bit i = band i is shown (<160 160 80 60 40 30 20 17 15 12 10 6 4 2 1.25 m, 70 cm, 33 cm+)
    uint8_t  dxModes;             // bit 0 = CW, 1 = SSB, 2 = digital
    uint16_t dxSub;               // digital submodes: bit 0 = all (no filtering), 1 = FT4, 2 = FT8, 3 = RTTY, 4 = MFSK, 5 = SSTV, 6 = HELL, 7 = PSK, 8 = UNK (a digital spot without a mode word, shown as D?), 9 = WSPR, 10 = other
    uint8_t  dxShA;               // 1 = show the stations of an activity programme (IOTA, SOTA, POTA ... in the comment)
    uint8_t  dxShE;               // 1 = show DX expeditions (DXPED / EXPEDITION in the comment)
    uint8_t  dxShS;               // 1 = show calls that look like a special event station
    uint8_t  dxShU;               // 1 = show other unusual calls (/MM /AM /LH, a rare prefix ...)
    uint8_t  dxShD;               // 1 = show the other (ordinary) DX calls
    uint8_t  dxShL;               // 1 = show the other (ordinary) local calls (the prefixes of nondx_stations.h)
    uint8_t  dxRus;               // 1 = hide the common Russian calls R?1 .. R?9 and UA1 .. UI9 (RW9, UA3 ...; area 0 stays)
};
#define DX_KEEP 160                // the most spots kept = 40 pages of 4 spots
#define DX_SH_MAX 100              // the most spots one sh/dx answer is asked for
struct DxSpot { float khz; char call[13]; char by[13]; uint16_t hhmm; uint8_t band; uint8_t mode; uint8_t sub; uint8_t flags; };   // a DX cluster spot (flags bit 0: the comment says special event, bit 1: IOTA / SOTA / POTA ..., bit 2: DX expedition); (defined early: the Arduino IDE puts the function prototypes above the code)
static Settings cfg = { WIFI_SSID, WIFI_PASSWORD, QTH_LAT_DEFAULT, QTH_LON_DEFAULT, TZ_DEFAULT_INDEX,
                        "PQ052", "SO148", ON_HOUR_DEFAULT, OFF_HOUR_DEFAULT, 0, 1, 0,
                        VOACAP_URL_DEFAULT, 100, 0, 3.0f,
                        { { "NAE", "New York",    40.71f,  -74.01f },     // North America, east coast
                          { "NAW", "Los Angeles", 34.05f, -118.24f },     // North America, west coast
                          { "JA",  "Tokyo",       35.69f,  139.69f },     // Japan / East Asia
                          { "SA",  "Sao Paulo",  -23.55f,  -46.63f },     // South America
                          { "OC",  "Sydney",     -33.87f,  151.21f },     // Australia / Oceania
                          { "ZA",  "Cape Town",  -33.93f,   18.42f } } }; // southern Africa
struct VcMode { const char *name; int code; };                            // emission and the MODE code of the service
static const VcMode vcMode[] = { {"CW", 19}, {"SSB", 38}, {"AM", 49}, {"RTTY", 22}, {"FT8", 13}, {"FT4", 17}, {"WSPR", 3} };
#define VC_MODE_COUNT (sizeof(vcMode) / sizeof(vcMode[0]))

// Display off (backlight 0) from this local hour up to DOWNLOAD_HOUR_FROM
#define DISPLAY_OFF_HOUR_FROM  (cfg.offHour)

// Light sleep between the loop passes (saves power): ONLY while the display is switched off (night hours,
// backlight 0), so the backlight PWM is not a problem. Never while WiFi is on / a network session runs
// or while a finger is on the glass.
// NOTE: light sleep drops the USB-CDC serial connection (use a board with a UART bridge or set to 0 while debugging).
#define LIGHT_SLEEP_ENABLE     1
#define LIGHT_SLEEP_SLICE_MS   30                // longest sleep: the touch panel is polled at least this often

// Data downloads (storm check, ionosonde, K/SFI) happen only in this window of the day, in LOCAL time
// (TZ_LOCAL_STRING). FROM is the ON hour of the settings menu; TO is exclusive: 24 = up to 23:59 local.
// Outside the window nothing is downloaded (except the first session after power-up and the daily NTP sync).
#define DOWNLOAD_HOUR_FROM  (cfg.onHour)
#define DOWNLOAD_HOUR_TO    24

// ---- Storm detection ----
// Open-Meteo is asked for 5 points: C = your QTH and N/E/S/W = 18.5 km from it. Every point gets a
// storm level 0..3 (0 none, 1 high probability, 2 thunder / normal storm, 3 severe storm).
// Normal mode: one check every STORM_POLL_NORMAL_MIN minutes inside the download window. The ionosonde
// data is fetched together with every STORM_IONO_EVERY-th check and K/SFI with every STORM_INDICES_EVERY-th
// check (no separate WiFi sessions for them).
// Storm mode (any level > 0): check every STORM_POLL_ACTIVE_MIN minutes, ionosonde and K/SFI downloads are
// suspended, the RGB LED blinks blue and the warning text flashes on the screen. The mode ends after
// STORM_CLEAR_POLLS consecutive all-zero answers (2 x 4 min = 8 min) or when the download window ends.
#define qthLat   (cfg.lat)                      // your QTH: set in the settings menu (default QTH_LAT_DEFAULT)
#define qthLong  (cfg.lon)
#define STORM_POLL_NORMAL_MIN  18
#define STORM_POLL_ACTIVE_MIN  4
#define STORM_CLEAR_POLLS      2
#define STORM_IONO_EVERY       2                // ionosonde every 2nd check  (~36 min)
#define STORM_INDICES_EVERY    3                // K/SFI every 3rd check      (~54 min)
#define VC_REFRESH_MS          (90UL * 60UL * 1000UL)   // VOACAP data older than this are downloaded again, but only while the chart page is shown
#define VC_RETRY_MS            (2UL * 60UL * 1000UL)    // minimum gap between two VOACAP downloads (failed ones too)
#define VC_CHART_PERIOD_MS     15000UL          // a new region in the chart every 15 s
#define VC_STALE_MS            (24UL * 3600UL * 1000UL)
#define VC_PRESS_MS            800              // long press on the middle of the top field: VOACAP settings
#define WX_STALE_MS            (3UL * 3600UL * 1000UL)   // weather older than this is shown as "--"
#define STORM_LED_PIN          42               // on-board WS2812 RGB LED (blue pulse in storm mode)
#define STORM_LED_LEVEL        80               // blue brightness 0..255
#define STORM_LED_ON_MS        50
#define STORM_LED_PERIOD_MS    2000
#define STORM_TEXT_PERIOD_MS   10000            // warning text: shown for STORM_TEXT_SHOW_MS (4 s) every 10 s,
#define STORM_TEXT_SHOW_MS     4000             // in the bottom (NCDXF) field instead of the beacon info
#define COL_MAXIM         0xFFD400              // yellow
#define FONT_MAXIM    (&font_italic_16)       // the maxim page
#define MAXIM_LINE_SPACE       3                // extra space between the rows of the maxim page (16 px font)
#define FONT_MAXIM_S  (&font_italic_12)       // the maxim in the combined view (2 rows under the beacon)
#define MAXIM_PRESS_MS       800                // long press on the middle of the bottom field: two pages <-> one combined page, the DX spots settings
#define DXCLEAR_PRESS_MS    2000                // long press on quarter 4 of the DX spots page: erase the spots and the history
#define MAXIM_S_Y            203                // combined view: two rows of the 12 px italic font: 203 ... 233
#define STORM_CARD_X            22              // the warning field: below the separator, inside the capsule
#define STORM_CARD_Y           172
#define STORM_CARD_W           276
#define STORM_CARD_H            56
#define STORM_LETTER_SPACE   -1                 // slightly tighter letters, so a larger font fits
#define STORM_COL_APPROACH    0xFFD400          // "APR. STORM" (level 1): yellow
#define STORM_COL_STORM       0xFFD400          // level 2: yellow (same as level 1)
#define STORM_COL_SEVERE      0xFFFFFF          // level 3: white text on a dark red band (COL_STORM_BAND)

// ---- Propagation alerts blinking in place of "MHz" ----
// From hamqsl.com (the same file as K and SFI):
//   "E sporadic !"    sporadic E: <phenomenon name="E-Skip" ...> - Europe: the value contains "EsEU";
//                     North America (settings menu): the "north_america" value is anything but "Band Closed"
//   "MID LAT Aurora"  <phenomenon name="vhf-aurora" ...> whose value contains "MID LAT AUR" (replaces "E sporadic !")
//   "HI LAT Aurora"   the same phenomenon, value "HIGH LAT AUR" (only when there is no mid-latitude aurora)
//   "Flare!"          strong solar flare: <xray> class M..
//   "Blackout!"       extreme solar flare: <xray> class X..
// One alert blinks ALERT_BLINK_MS on / ALERT_BLINK_MS off; with several alerts they take turns.
// Demo mode: hold the K / SFI / SN / B / X-ray row for DEMO_PRESS_MS - see demoStart().
// A status older than ALERT_STALE_MS is ignored (these phenomena are short-lived).
#define ALERT_COLOR       0xFFF176              // bright yellow
#define ALERT_BLINK_MS    2000
#define ALERT_STALE_MS    (3UL * 3600UL * 1000UL)
#define ALERT_TEXT_ES     "E sporadic !"
#define ALERT_TEXT_AU     "MID LAT Aurora"
#define ALERT_TEXT_AUH    "HI LAT Aurora"
#define ALERT_TEXT_XR     "Flare!"
#define ALERT_TEXT_XX     "Blackout!"
#define ALERT_ES   1
#define ALERT_AU   2
#define ALERT_XR   4
#define ALERT_AUH  8
#define ALERT_XX   16

// KC2G ionosonde stations: the primary one and a fallback (taken from the original program)
// define your nearest iono testing stations (primary and backup): choose them in the settings menu (list ionoStation[] above)
static const char *IONO_URL         = "https://prop.kc2g.com/api/stations.json";
#define STATION_PRIMARY   (cfg.stPrimary)         // default Pruhonice (PQ052); chosen in the settings menu
#define STATION_FALLBACK  (cfg.stBackup)          // default Sopron (SO148)
#define FALLBACK_NEWER_SEC  (20L * 60L)   // the backup station is preferred only if its data is more than 20 min newer
#define FOE_BORROW_MAX_SEC  (60L * 60L)   // backup station without foE: use the primary station's foE if not older than 60 min
static const char *INDICES_URL      = "https://www.hamqsl.com/solarxml.php";
static const char *HTTP_USER_AGENT  = "ESP32-SpaceClock";

// If a download fails, the last good values stay on the screen for this long, then "--" is shown
#define IONO_STALE_MS   (2UL  * 3600UL * 1000UL)  // MUF / LUF (ionosonde data): shown for 2 h after the observation, then "--"
#define INDICES_STALE_MS (24UL * 3600UL * 1000UL) // K and SFI: 24 h

// RTC temperature compensation (from the original program). These constants were tuned for
// another board/CPU - re-calibrate them for this one (see rtcCorrection()).
#define RTC_TEMP_REF_C  38.0f
#define RTC_TEMP_COEF   1.0f                     // ms per degree C per hour

#define STATS_CYCLE_MS  500                      // hold on the indices row: the row cycles (all / without SN / without B / without both)
#define LONG_PRESS_MS   600                      // long press threshold on the clock
#define DIAG_TIMEOUT_MS 60000                    // diagnostic mode ends after this long without a touch
#define DIAG_PRESS_MS   1000                     // long press in the top right corner: diagnostic mode on / off

// ----------------------------------------------------------------------------
//  Pins and board geometry (Freenove FNK0104B)
// ----------------------------------------------------------------------------
// TFT (ILI9341, SPI) pins: see the LGFX class below (LovyanGFX) or the TFT_eSPI setup file; only the backlight is driven here (PWM).
#define TFT_BL_PIN     45                       // backlight, active HIGH
#define I2C_SDA        16                       // FT6336U touch controller
#define I2C_SCL        15
#define TOUCH_INT_PIN  17
#define TOUCH_RST_PIN  18
#define I2C_ADDR_FT6336U 0x38

#if DISPLAY_LOVYANGFX
#define TFT_ROTATION   3                        // landscape; LovyanGFX 3 = the same picture as TFT_eSPI rotation 1 (the Freenove demo)
#else
#define TFT_ROTATION   1                        // landscape (3 = the same turned by 180 degrees)
#endif
static const lv_coord_t UI_W = 320;
static const lv_coord_t UI_H = 240;

// Touch -> screen mapping for the picture of TFT_eSPI rotation 1 = LovyanGFX rotation 3 (as in the Freenove example: x = raw y,
// y = 240 - raw x). If you turn the picture by 180 degrees (TFT_ROTATION 1 with LovyanGFX, 3 with TFT_eSPI), flip both
// TOUCH_INVERT flags. If the touches are mirrored on your board, change these flags (TOUCH_DEBUG 1 prints the numbers).
#define TOUCH_SWAP_XY  1
#define TOUCH_INVERT_X 0
#define TOUCH_INVERT_Y 1
#define TOUCH_DEBUG    0                        // 1 = print the touch position on Serial
#define TOUCH_Y_REF    226                      // the line where the vertical touch error is 0 (the buttons at the bottom)
#define TOUCH_Y_LOW    10.0f                    // the extra shift of the touch downwards in the lower part of the screen (y > 170)
#define TOUCH_Y_K      0.086f                   // growth of the error (the touch lands too low) per pixel above that line (0 = no correction)

#define BACKLIGHT_LEVEL 200                     // 0..255 (start value)
#define BACKLIGHT_MIN    16                     // never fully dark
#define BACKLIGHT_PWM_HZ 5000

// Layout (screen coordinates)
#define CAP_MARGIN       4                      // capsule distance from the screen edges
#define CAP_RADIUS      26
#define SIDE_MARGIN     36                      // LUF caption / MUF value distance from the left / right screen edge
#define ZONE_TOP_H      57                      // top field (LUF / MUF / date, the page buttons): y 0 ... 56
#define ZONE_STATS_Y0   ZONE_TOP_H              // all long presses of the top field are in its (whole) upper part
#define ZONE_STATS_Y1   90                      // the blue separator under the indices row is drawn here
#define ZONE_CLOCK_Y0   91                      // the indices row (K / SFI / SN / B / X-ray): y 57 ... 90; the main clock: from y 91 down
#define STATS_X0        24                      // the indices row runs from here ...
#define STATS_X1       296                      // ... to here (equal gaps between the groups)
#define ZONE_BAR_Y      166                     // bottom bar (NCDXF): from here down
#define ZONE_NEXT_X     240                     // top line, right quarter: x >= 240: next page (long press: diagnostic mode)
#define ZONE_PREV_X      80                     // top line, left quarter: x < 80: previous page (long press: *LUF); 80 ... 239 = the middle
#define ZONE_ICON_Y0    142                     // gear (settings) / "?" (About): y 142 ... ZONE_BAR_Y, x < 46 / x >= 274
#define ZONE_ICON_W      46
#define SC_VERSION      "v1.1"
#define X_CLOCK_POS     25                      // X position of the big clock (all three variants: -- placeholder, normal digits, SAN digits)
#define SEP_B_Y         168                     // separator above the bottom bar

// ----------------------------------------------------------------------------
//  Look
// ----------------------------------------------------------------------------
// normal view - navy
#define COL_SCREEN_BG      0x000308             // outside the capsule
#define COL_CAP_BG         0x00060F             // dark navy (the logo bitmaps are drawn on this colour)
#define COL_CAP_BORDER     0x4678B4
#define COL_CAP_LINE       0x28507D             // thin separator lines
#define COL_BLUE_CAPTION   0x93B8F2             // LUF/MUF/K/SFI captions
#define COL_CLOCK_CAPTION  0x78C8FF             // "RTC UTC" / "RTC LOCAL"
// diagnostic mode - dark orange
#define COL_ORANGE_SCREEN  0x281000
#define COL_ORANGE_BG      0x6E2D00
#define COL_ORANGE_BORDER  0xE68C32
#define COL_ORANGE_LINE    0xC86E28
#define COL_ORANGE_CAPTION 0xFFC878

#define COL_OK         0x4ADE80                 // green: good value
#define COL_WARN       0xFB923C                 // orange: warning
#define COL_BAD        0xF87171                 // red: bad value
#define COL_VALUE      0xFFFFFF
#define COL_UNIT       0xFFC857                 // amber - "MHz"
#define COL_HIGH       0xFF8C00                 // bright orange: a "high" value in the indices row
#define COL_STORM_BAND 0x6E0000                 // background of a level 3 storm warning

#define CAPTION_X_ADJ 8                         // px: moves the LUF / MUF captions (together with their "MHz") to the right
#define READING_X_ADJ 3                         // px: moves the big LUF / MUF readings to the left
#define MUF_X_ADJ     3                         // px: the MUF value and its "MHz" are moved to the left
#define UNIT_X_ADJ    3                         // px: moves the small "MHz" to the right (relative to the caption)
#define UNIT_Y_ADJ    25                        // px: moves the small "MHz" down (+) / up (-) against the LUF / MUF captions
#define FONT_TINY     (&lv_font_montserrat_8)   // small texts (net status, zone label, page number)
#define FONT_MHZ      (&lv_font_montserrat_10)  // "MHz" behind the LUF / MUF captions
#define FONT_CAPTION  (&lv_font_montserrat_10)  // LUF / MUF / K / SFI captions
#define FONT_LUFCAP   (&lv_font_montserrat_12)  // the blue LUF / MUF captions (one size above FONT_CAPTION)
#define FONT_SMALL    (&lv_font_montserrat_12)  // clock caption, band frequency, QTH
#define FONT_UNIT     (&lv_font_montserrat_14)  // "MHz", alerts
#define FONT_STAT     (&lv_font_montserrat_16)  // K / SFI / SN / B / X-ray values
#define FONT_VALUE    (&lv_font_montserrat_26)  // LUF / MUF, band, callsign
#define FONT_CLOCK    (&lv_font_montserrat_48)  // clock

#if !LV_FONT_MONTSERRAT_10 || !LV_FONT_MONTSERRAT_12 || !LV_FONT_MONTSERRAT_14 || !LV_FONT_MONTSERRAT_16 || !LV_FONT_MONTSERRAT_26 || !LV_FONT_MONTSERRAT_48
#error "Enable the Montserrat fonts 10, 12, 14, 16, 26 and 48 in lv_conf.h (use the lv_conf.h from the folder lvgl_config)"
#endif

// ----------------------------------------------------------------------------
//  Shared data (written by the network task, read by the UI)
// ----------------------------------------------------------------------------
struct NdxCall { char op[16]; char base[16]; bool mark; bool athos; };   // op = the part that gives the place of operation, base = the callsign itself (defined early: the Arduino IDE puts the function prototypes above the code)
struct SpaceData {
    float    fof2, mufd, foe;     // MHz, NAN when missing
    int      k, sfi;
    bool     ionoOk, idxOk;
    uint32_t ionoMs, idxMs;       // millis() of the observation (ionosonde) / of the download (indices)
    bool     fallback;            // ionosonde data comes from the backup station
    float    lat, lon;            // position of the ionosonde station [deg], NAN if unknown
    uint8_t  alerts;              // ALERT_* bits from hamqsl.com, valid with idxMs
    int      ssn;                 // sunspot number from hamqsl.com, -1 when missing
    float    bz;                  // interplanetary magnetic field Bz [nT] from hamqsl.com, NAN when missing
    char     xray[8];             // X-ray class (e.g. "B5.2") from hamqsl.com, "" when missing
};
// Result of the last storm check: levels 0..3 for the centre and the four directions
struct StormData {
    int  c, n, e, s, w;
    bool valid;                                  // false: the HTTP request / parsing failed
    float capeC, liC;                            // CAPE [J/kg] and lifted index of the centre point (NAN: unknown)
    float tempC, pressHpa;                       // temperature and sea-level pressure of the centre point (NAN: unknown)
    int   wmo;                                   // WMO weather code of the centre point (-1: unknown)
};
static StormData      g_storm = { 0, 0, 0, 0, 0, false, NAN, NAN, NAN, NAN, -1 };
// VOACAP reliability of one region: [UTC hour 0..23][band 80 60 40 30 20 17 15 12 10 m] in percent
struct VcData { bool valid; uint32_t ms; uint8_t rel[24][VC_BANDS]; };
static VcData         g_vc[VC_REGIONS];          // written by the network task (under g_mux), read by the UI
static volatile bool  g_stormNew = false;        // a new answer is waiting to be processed
static SpaceData      g_data = { NAN, NAN, NAN, -1, -1, false, false, 0, 0, false, NAN, NAN, 0, -1, NAN, "" };
static volatile bool  g_dirty = false;                 // new data waiting to be displayed
static portMUX_TYPE   g_mux = portMUX_INITIALIZER_UNLOCKED;

// ----------------------------------------------------------------------------
//  NCDXF beacons
// ----------------------------------------------------------------------------
static const char *ncdxfBeacon[18] = {
    "4U1UN", "VE8AT", "W6WX", "KH6RS", "ZL6B", "VK6RBP", "JA2IGY", "RR9O", "VR2B",
    "4S7B", "ZS6DN", "5Z4B", "4X6TU", "OH2B", "CS3B", "LU4AA", "OA4B", "YV5B"
};
// Where the beacons are (from memory - check them before relying on them)
static const char *ncdxfQth[18] = {
    "New York, USA", "Inuvik, Canada", "Mt Umunhum, USA", "Maui, Hawaii", "Masterton, New Zealand", "Rolystone, Australia",
    "Mt Asama, Japan", "Novosibirsk, Russia", "Hong Kong", "Colombo, Sri Lanka", "Pretoria, South Africa", "Kiambu, Kenya",
    "Tel Aviv, Israel", "Lohja, Finland", "Madeira, Portugal", "Buenos Aires, Argentina", "Lima, Peru", "Caracas, Venezuela"
};
// Bands in order of rising frequency (14.100, 18.110, 21.150, 24.930, 28.200 MHz).
// On every band the schedule is the 20 m one shifted by "offset" 10-second slots.
static const char *bandName[5]   = { "20 m", "17 m", "15 m", "12 m", "10 m" };
static const char *bandFreq[5]   = { "14.100 MHz", "18.110 MHz", "21.150 MHz", "24.930 MHz", "28.200 MHz" };
static const int   bandOffset[5] = {  0,     1,     2,     3,     4    };
static int bandIdx = 0;

// ----------------------------------------------------------------------------
//  Digits in the SAN system (strokes drawn with rectangles)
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
#define SAN_W          30                       // digit width  [px]  (Montserrat 48 digits: ~29 x 34 px)
#define SAN_H          36                       // digit height [px]
#define SAN_STROKE      5                       // stroke thickness [px]
#define SAN_DOT         5                       // colon dot size [px]
#define SAN_GAP         6                       // gap between two digits
#define SAN_COLON_GAP  10                       // gap between a digit and a colon
static uint8_t sanDigit[6] = { 0, 0, 0, 0, 0, 0 };
static bool    useSan   = false;
static bool    useLocal = false;                // false = clock shows UTC, true = local time
static bool    showSec  = true;                 // both digital clocks: HH:MM:SS (true) or HH:MM; a long press on the minutes / seconds toggles it
static bool    dateUS   = false;                // date: DD.MM.YYYY or MM/DD/YYYY (US); a long press on the date alone toggles it
static bool    useF     = false;                // temperature in Fahrenheit; a long press on the date + weather toggles it
static int     clockHourEnd = 120;              // screen x where the hours of the main clock end (a long press left of it = SAN <-> normal digits)

// Touch zones. NOTE: must stay above the first function - the Arduino IDE inserts
// auto-generated function prototypes there and they need this type.
enum Zone { Z_NONE, Z_PREV, Z_MID, Z_NEXT, Z_STATS, Z_CLOCK, Z_BAR_LEFT, Z_BAR_RIGHT, Z_BAR_MID, Z_GEAR, Z_ABOUT, Z_RADIO };

// ----------------------------------------------------------------------------
#if DISPLAY_LOVYANGFX
// ILI9341V 240x320 on SPI2: MOSI 11, MISO 13, SCLK 12, CS 10, DC 46 (the same configuration as the Freenove / Random Nerd Tutorials
// LovyanGFX example). The backlight (pin 45) and the touch controller are handled below, not by LovyanGFX.
#define LGFX_INVERT      true                   // the panel of this board needs inverted colours (false: they come out negated)
#define LGFX_RGB_ORDER   false                  // true when red and blue are swapped
class LGFX : public lgfx::LGFX_Device {
    lgfx::Panel_ILI9341 _panel;
    lgfx::Bus_SPI       _bus;
public:
    LGFX() {
        {   // SPI bus
            auto cfg = _bus.config();
            cfg.spi_host    = SPI2_HOST;
            cfg.spi_mode    = 0;
            cfg.freq_write  = 40000000;
            cfg.freq_read   = 16000000;
            cfg.spi_3wire   = false;
            cfg.use_lock    = true;
            cfg.dma_channel = SPI_DMA_CH_AUTO;
            cfg.pin_sclk    = 12;
            cfg.pin_mosi    = 11;
            cfg.pin_miso    = 13;
            cfg.pin_dc      = 46;
            _bus.config(cfg);
            _panel.setBus(&_bus);
        }
        {   // panel
            auto cfg = _panel.config();
            cfg.pin_cs           = 10;
            cfg.pin_rst          = -1;          // RST is shared with the reset of the ESP32-S3
            cfg.pin_busy         = -1;
            cfg.memory_width     = 240;
            cfg.memory_height    = 320;
            cfg.panel_width      = 240;
            cfg.panel_height     = 320;
            cfg.offset_x         = 0;
            cfg.offset_y         = 0;
            cfg.offset_rotation  = 0;
            cfg.dummy_read_pixel = 8;
            cfg.dummy_read_bits  = 1;
            cfg.readable         = true;
            cfg.invert           = LGFX_INVERT;
            cfg.rgb_order        = LGFX_RGB_ORDER;
            cfg.dlen_16bit       = false;
            cfg.bus_shared       = true;
            _panel.config(cfg);
        }
        setPanel(&_panel);
    }
};
static LGFX tft;
#else
TFT_eSPI tft = TFT_eSPI();
#endif

static lv_disp_draw_buf_t draw_buf;
static lv_disp_drv_t      disp_drv;
static lv_color_t        *frame_buf = nullptr;

static lv_obj_t *capsule, *sepA, *sepB;
static bool       radioData = false;             // false: no data, the tower is not shown
static float      radioScore = 0;                // the last propagation figure 0 .. 1
static uint32_t   radioTextUntil = 0;            // millis(): the text PROPAGATION: ... replaces the tower until then (0 = not shown)
static lv_obj_t  *lblProp;
static lv_obj_t *radioImg;                       // the small radio tower under the K index: its colour is the propagation figure
static lv_obj_t *lblLufCap, *lblLuf, *lblMufCap, *lblMuf, *lblUnit, *lblUnit2, *lblAlert;
static uint8_t statMode = 0;                       // indices row (long press): 0 all, 1 without SN, 2 without B, 3 without SN and B
static lv_obj_t *statsRow, *lblKCap, *lblK, *lblSfiCap, *lblSfi, *lblSnCap, *lblSn, *lblBCap, *lblB, *lblXrCap, *lblXr;
static lv_obj_t *timeRow, *lblHH, *lblC1, *lblMM, *lblC2, *lblSS;   // clock with wider spaces around the colons
static lv_obj_t *lblTime, *sanBox, *lblTimeCap, *lblTimeCap2, *lblAmPm, *lblAmPm2;   // lblAmPm: AM / PM under the hours (US date format)
static lv_obj_t *lblBand, *lblBand2, *lblBeacon, *lblFreq, *lblQth;
static lv_obj_t *lblDiagTag, *lblStormInfo, *lblTemp, *lblDriftCap, *lblDrift, *lblAdjCap, *lblAdj, *lblHint, *lblBright, *lblNight;
static lv_obj_t *cardStorm, *lblStorm;          // storm warning in the bottom (NCDXF) field
static lv_obj_t *lblMaxim;                      // ham radio maxim (2 - 3 rows, centred in the whole bottom field)
// The bottom field is a loop of pages, a tap on its middle (quarters 2 and 3) goes to the next one:
// 0 = NCDXF beacon (taps on quarters 1 and 4: band down / up), 1 = maxims, 2 = DX cluster (reserved, empty; only if cfg.dxcOn, Settings)
static int       bottomPage = 0;
static volatile bool dxcRestart = false;        // the DX cluster settings changed: reconnect
static volatile bool wifiReconnect = false;     // the WiFi name / password changed: connect again even if connected
static bool      bottomCombined = false;        // one combined page: beacon band + call with a maxim instead of its frequency / QTH (long press toggles; kept in flash)
static lv_obj_t *lblMaximS;                     // the maxim of the combined view
static lv_obj_t *lblDxc;                        // DX cluster page: the messages (no callsign, connecting, no spots ...)
static lv_obj_t *lblDxQ, *lblDxC, *lblDxM, *lblDxK;   // DX cluster page: the columns QRG / callsign / mode / country, 4 lines each
static int       dxPage = 0;                    // DX spots page: 0 = the newest spots, 1 ... 9 = the history (4 spots per page, 40 spots kept)
static volatile uint32_t dxSeenMs = 0;            // when the DX spots page was last on the screen (0 = not since the start)
// The permanent connection to the cluster: only while the DX spots page was shown during the last 5 minutes; otherwise the
// WiFi is used only in the short sessions of the scheduler
// (a macro, not a function: the Arduino IDE puts the prototypes above the first function of the sketch, which must come after the structs)
#define dxLive() (cfg.dxcOn && dxSeenMs != 0 && (uint32_t)(millis() - dxSeenMs) < 300000UL)
static uint32_t  dxPageMs = 0;                  // last touch of the history (it returns to page 0 after 30 s)
static bool      dxUiForce = false;             // redraw the DX spots page at once
static lv_obj_t *lblDxP;                        // DX spots page: the small page number "viewed page / pages" (e.g. 1/7) at the right edge
static lv_obj_t *lblWifi;                       // small orange WiFi mark right of the gear: shown while the WiFi is connected
static bool      stormCardVisible = false;      // the storm warning covers the bottom field right now
static int       maximIdx = -1;
static uint32_t  maximChangeMs = 0;
static lv_obj_t *normalObjs[24];                // visible in the normal view only
static int       nNormal = 0;
static lv_obj_t *diagObjs[12];                  // visible in the diagnostic mode only
static int       nDiag = 0;
static bool      diagMode  = false;
static bool      touchHeld = false;             // a finger is on the glass
static bool      touchGuard = false;            // a menu was opened by a long press: the LVGL input device sees no touch until the finger is lifted
static bool      g_tdown = false;               // last touch sample (shared with the LVGL input device)
static int       g_tx = 0, g_ty = 0;
static bool      aboutShown   = false;          // the About screen is on the screen
static lv_obj_t *aboutObjs[20];
static int       nAbout       = 0;
static void aboutOpen();
static void aboutClose();
static bool      settingsOpen = false;          // the settings menu (or one of its editors) is on the screen
static bool      touchIgnore  = false;          // after closing the settings: ignore the touch until the finger is lifted
static lv_indev_drv_t indev_drv;
static lv_indev_t    *touchIndev = nullptr;
static void settingsForceClose();               // defined below
static bool      nightDimOn = false;            // the sun is below the horizon at the QTH: the brightness is lowered by 20 % (set by updateBacklight())
static bool      wakeActive = false;            // the night-off display was switched on by a touch
static uint32_t  wakeUntilMs = 0;               // ... and goes dark again at this millis() (15 s after the last touch)
#define WAKE_MS 15000UL
static int       backlightApplied = -1;         // last value written to the backlight (-1: unknown)
static int       backlightLevel = BACKLIGHT_LEVEL;   // changed in the diagnostic mode
static int       lastAdjMs = 0;                 // last correction passed to adjtime() [ms per 10 min]
static uint8_t   alertFlags = 0;                // ALERT_* bits currently valid
static const char *alertShown = (const char *)1;   // text now on the screen (impossible value: forces the first update)

// Alternative LUF display: tap on LUF while foE is available shows the foE-less estimate
#define LUF_ALT_MS 3000
static bool     lufAltActive  = false;
static uint32_t lufAltUntilMs = 0;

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
static float   driftAv = 0;                     // accumulated drift correction [ms/day]: kept in RAM only, measured from the start (0 after a reset)
static time_t  lastSyncEpoch  = 0;                 // UTC time of the last NTP sync (RAM only, 0 after a reset): reference for the drift per day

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

// ---- Estimated MUF without any ionosonde ("*MUF"): MUF(3000 km) at the QTH, the same quantity that KC2G / GIRO give for a point ----
// An empirical fit to one year (2026) of Pruhonice MUF(D=3000 km) records (GIRO, 76 700 records with confidence score >= 50),
// together with the DRAO solar flux (minimum of the last 3 measurements, which removes flare spikes):
//   MUF = 12.117 + 14.559 s + 0.0654 s (SFI - 70) + (-2.889 + 14.072 s) A
//   s = clip((cos z + 0.30) / 1.30, 0, 1)^0.60,   z = solar zenith angle at the QTH one hour EARLIER (the ionosphere lags the sun)
//   A = cos(2 pi (doy - 355) / 365.24)   (+1 at midwinter, -1 at midsummer; the winter anomaly: at noon MUF is ~30 MHz in winter
//                                           and ~20 MHz in summer, at night ~9 MHz in winter and ~15 MHz in summer)
// RMS error 3.1 MHz (the spread of the day-to-day values, which depend on K and other things this model does not know);
// bias below 1.5 MHz in every month and every hour of the day except 18-21 UT (+2 MHz). Valid for SFI 80 ... 170 (the range of
// the fit); in the southern hemisphere the season is shifted by half a year. A rough estimate, shown with "*".
static float mufAnyModel(float latDeg, float lonDeg, float sfi, time_t now)
{
    if (isnan(sfi) || sfi <= 0.0f || isnan(latDeg) || isnan(lonDeg) || !timeIsValid(now)) return NAN;
    struct tm u;
    gmtime_r(&now, &u);
    const int   doy = lufDoy(latDeg, &u);                                     // +183 days in the southern hemisphere
    const float cz  = cosf(solarZenithRad(latDeg, lonDeg, now - 3600));
    const float s   = powf(fminf(fmaxf((cz + 0.30f) / 1.30f, 0.0f), 1.0f), 0.60f);
    const float sf  = fminf(fmaxf(sfi, 70.0f), 200.0f) - 70.0f;
    const float A   = cosf(2.0f * (float)M_PI * ((float)doy - 355.0f) / 365.24f);
    return 12.117f + 14.559f * s + 0.0654f * s * sf + (-2.889f + 14.072f * s) * A;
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

// Alerts from the hamqsl.com file (see the comment at ALERT_COLOR for the exact words). Case does not matter.
//   ALERT_ES : an E-Skip phenomenon reads "EsEU" (Europe) - or, with the North America setting, the
//              "north_america" E-Skip phenomenon reads anything but "Band Closed"
//   ALERT_AU : vhf-aurora reads "MID LAT AUR"; ALERT_AUH: it reads "HIGH LAT AUR" (and there is no mid-latitude aurora)
//   ALERT_XR : the X-ray class (<xray>) is M; ALERT_XX: it is X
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
            if (head.indexOf("E-Skip") >= 0) {
                if (!cfg.esNA) {
                    if (v.indexOf("eseu") >= 0) flags |= ALERT_ES;
                } else if (head.indexOf("north_america") >= 0 && v.length() > 0 && v.indexOf("closed") < 0) {
                    flags |= ALERT_ES;
                }
            }
            if (head.indexOf("vhf-aurora") >= 0) {
                if (v.indexOf("mid lat aur") >= 0)                                  flags |= ALERT_AU;
                else if (v.indexOf("high lat aur") >= 0 || v.indexOf("hi lat aur") >= 0) flags |= ALERT_AUH;
            }
            p = close + 13;
        }
    }
    String x = xmlTag(xml, "xray");
    if (x.length() > 0) {
        if (x[0] == 'M' || x[0] == 'm')      flags |= ALERT_XR;      // M class: "Flare!"
        else if (x[0] == 'X' || x[0] == 'x') flags |= ALERT_XX;      // X class: "Blackout!"
    }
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
    String sSsn = xmlTag(xml, "sunspots");
    String sXr  = xmlTag(xml, "xray");
    String sBz  = xmlTag(xml, "magneticfield");
    const int ssn = (sSsn.length() > 0) ? sSsn.toInt() : -1;
    const float bz = (sBz.length() > 0) ? sBz.toFloat() : NAN;
    Serial.printf("[IDX] SN %d Bz %.1f X-ray %s\n", ssn, bz, sXr.c_str());
    Serial.printf("[IDX] alerts: Es %d Au-mid %d Au-hi %d Flare %d Blackout %d\n", (alerts & ALERT_ES) != 0, (alerts & ALERT_AU) != 0,
                  (alerts & ALERT_AUH) != 0, (alerts & ALERT_XR) != 0, (alerts & ALERT_XX) != 0);

    portENTER_CRITICAL(&g_mux);
    g_data.alerts = alerts;
    g_data.ssn   = ssn;
    g_data.bz    = bz;
    strncpy(g_data.xray, sXr.c_str(), sizeof(g_data.xray) - 1);
    g_data.xray[sizeof(g_data.xray) - 1] = '\0';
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

// After a start / reset the pressure history is empty and there would be no trend arrow for ~2 h. So once, with the first
// answer, the hourly sea-level pressure of the last hours is read (Open-Meteo "past_hours") and put into the history.
#define PRESS_SEED_N 6
static time_t        g_pressSeedT[PRESS_SEED_N];
static int           g_pressSeedV[PRESS_SEED_N];
static volatile int  g_pressSeedN = 0;                 // > 0: the main task takes the samples into the history
static volatile bool pressNeedSeed = true;              // true: the hourly history is read with the next good answer (after a start and after a pause, e.g. the night)
static time_t        lastWxOk = 0;                     // the time of the last good weather answer

static bool readPressureHistory()
{
    const time_t now = time(nullptr);
    if (!timeIsValid(now)) return false;
    String url = "https://api.open-meteo.com/v1/forecast?latitude=" + String(qthLat, 3) + "&longitude=" + String(qthLong, 3);
    url += "&hourly=pressure_msl&past_hours=4&forecast_hours=1&timezone=GMT";
    WiFiClientSecure sslClient;
    sslClient.setInsecure();
    sslClient.setTimeout(15);
    HTTPClient http;
    http.setTimeout(15000);
    if (!http.begin(sslClient, url)) return false;
    http.addHeader("User-Agent", HTTP_USER_AGENT);
    const int code = http.GET();
    if (code != HTTP_CODE_OK) { Serial.printf("[WX] pressure history: HTTP %d\n", code); http.end(); return false; }
    const String body = http.getString();
    http.end();
    const int h = body.indexOf("\"hourly\":");                  // not "hourly_units"
    if (h < 0) return false;
    const int kt = body.indexOf("\"time\":[", h), kp = body.indexOf("\"pressure_msl\":[", h);
    if (kt < 0 || kp < 0) return false;
    const char *pt = body.c_str() + kt + 8;                       // after "time":[
    const char *pp = body.c_str() + kp + 16;                      // after "pressure_msl":[
    time_t t[PRESS_SEED_N];
    int v[PRESS_SEED_N], n = 0;
    while (n < PRESS_SEED_N) {
        const char *q = strchr(pt, '"');
        if (!q || q > body.c_str() + kp) break;
        int Y, M, D, hh, mm;
        if (sscanf(q + 1, "%d-%d-%dT%d:%d", &Y, &M, &D, &hh, &mm) != 5) break;
        const char *e = strchr(q + 1, '"');
        if (!e) break;
        pt = e + 1;
        char *endp = nullptr;
        const double hp = strtod(pp, &endp);
        if (endp == pp) break;                                    // "null" or the end of the list
        pp = endp;
        while (*pp == ',' || *pp == ' ') pp++;
        const time_t ts = (time_t)(daysFromCivil(Y, M, D) * 86400L + hh * 3600L + mm * 60L);
        if (ts <= now) { t[n] = ts; v[n] = (int)lround(hp); n++; }
    }
    if (n < 2) { Serial.printf("[WX] pressure history: only %d usable samples\n", n); return false; }
    portENTER_CRITICAL(&g_mux);
    for (int i = 0; i < n; i++) { g_pressSeedT[i] = t[i]; g_pressSeedV[i] = v[i]; }
    g_pressSeedN = n;
    portEXIT_CRITICAL(&g_mux);
    return true;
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
    url += "&current=weather_code,cape,lifted_index,temperature_2m,pressure_msl";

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
    float tempC = NAN, pressC = NAN;              // temperature / sea-level pressure of the centre point (weather in the top field)
    int   wmoC = -1;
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
        const float wmoRaw = wmo;
        float cape = jsonNumber(cur, "\"cape\"");
        float li = jsonNumber(cur, "\"lifted_index\"");
        if (isnan(wmo))  wmo = 0.0f;             // missing / null values count as "nothing"
        if (isnan(cape)) cape = 0.0f;
        if (isnan(li))   li = 0.0f;
        if (found == 0) {
            capeC = cape; liC = li;
            tempC  = jsonNumber(cur, "\"temperature_2m\"");
            pressC = jsonNumber(cur, "\"pressure_msl\"");
            wmoC   = isnan(wmoRaw) ? -1 : (int)(wmoRaw + 0.5f);
        }
        level[found++] = stormLevel((int)(wmo + 0.5f), cape, li);
    }
    if (found != 5) {
        Serial.printf("[STORM] unexpected answer (%d of 5 points)\n", found);
        return false;
    }
    Serial.printf("[STORM] C%d N%d E%d S%d W%d\n", level[0], level[1], level[2], level[3], level[4]);

    portENTER_CRITICAL(&g_mux);
    g_storm = { level[0], level[1], level[2], level[3], level[4], true, capeC, liC, tempC, pressC, wmoC };
    g_stormNew = true;
    portEXIT_CRITICAL(&g_mux);
    return true;
}

// ----------------------------------------------------------------------------
//  VOACAP band reliability (HamClock "fetchBandConditions" protocol of the OHB voacap-service, AGPLv3, protocol only)
//  Answer: line 0 = 9 values for UTC hour 0, line 1 = echo of the parameters, then "<hour> v,v,...,v" for hours 1..23
//  and a repeat of hour 0. The 9 values are the reliability (0..1) of 80, 60, 40, 30, 20, 17, 15, 12 and 10 m.
// ----------------------------------------------------------------------------
static int vcParseValues(const char *q, float *v)       // up to 9 comma separated numbers; returns how many
{
    int n = 0;
    while (n < VC_BANDS) {
        char *e = nullptr;
        const double d = strtod(q, &e);
        if (e == q) break;
        v[n++] = (float)d;
        q = e;
        if (*q == ',') q++; else break;
    }
    return n;
}

// Parses the whole answer; false unless all 24 hours were found
static bool vcParseBody(const String &body, VcData *out)
{
    bool have[24];
    for (int h = 0; h < 24; h++) have[h] = false;
    int pos = 0, lineNo = 0;
    while (pos < (int)body.length()) {
        int nl = body.indexOf('\n', pos);
        if (nl < 0) nl = body.length();
        String line = body.substring(pos, nl);
        pos = nl + 1;
        line.trim();
        if (line.length() == 0) continue;
        int hour = -1;
        const char *q = line.c_str();
        if (lineNo == 0) {
            hour = 0;                                     // first line: the values of hour 0 without a prefix
        } else {
            char *e = nullptr;
            const long h = strtol(q, &e, 10);
            if (e != q && *e == ' ' && h >= 0 && h <= 23) { hour = (int)h; q = e + 1; }   // the echo line "100W,CW,..." is skipped here
        }
        lineNo++;
        if (hour < 0) continue;
        float v[VC_BANDS];
        if (vcParseValues(q, v) != VC_BANDS) continue;
        for (int b = 0; b < VC_BANDS; b++) {
            int pct = (int)(v[b] * 100.0f + 0.5f);
            if (pct < 0) pct = 0;
            if (pct > 100) pct = 100;
            out->rel[hour][b] = (uint8_t)pct;
        }
        have[hour] = true;
    }
    for (int h = 0; h < 24; h++) if (!have[h]) return false;
    return true;
}

static bool readVoacapRegion(int r, int ssn, int year, int month)
{
    if (WiFi.status() != WL_CONNECTED) return false;
    const VcRegion &g = cfg.vcReg[r];
    String url = cfg.vcUrl;
    url += (url.indexOf('?') >= 0) ? "&" : "?";
    url += "YEAR=" + String(year) + "&MONTH=" + String(month);
    url += "&RXLAT=" + String(g.lat, 2) + "&RXLNG=" + String(g.lon, 2);          // receiver: the region
    url += "&TXLAT=" + String(qthLat, 3) + "&TXLNG=" + String(qthLong, 3);       // transmitter: home QTH
    url += "&PATH=0&POW=" + String((int)cfg.vcPower) + "&MODE=" + String(vcMode[cfg.vcMode].code) + "&TOA=" + String((int)lroundf(cfg.vcToa));
    if (ssn >= 0) url += "&ohb-ssn=" + String(ssn);

    WiFiClientSecure sslClient;
    WiFiClient       plainClient;
    HTTPClient       http;
    http.setTimeout(15000);
    bool began;
    if (url.startsWith("https")) {
        sslClient.setInsecure();
        sslClient.setTimeout(15);
        began = http.begin(sslClient, url);
    } else {
        began = http.begin(plainClient, url);
    }
    if (!began) { Serial.println("[VOACAP] http.begin() failed"); return false; }
    http.addHeader("User-Agent", HTTP_USER_AGENT);
    const int code = http.GET();
    Serial.printf("[VOACAP] %s HTTP %d\n", g.abbr, code);
    if (code != HTTP_CODE_OK) { http.end(); return false; }
    String body = http.getString();
    http.end();

    static VcData tmp;                                    // static: too big for the task stack
    if (!vcParseBody(body, &tmp)) { Serial.println("[VOACAP] incomplete answer"); return false; }
    tmp.valid = true;
    tmp.ms = millis();
    portENTER_CRITICAL(&g_mux);
    g_vc[r] = tmp;
    portEXIT_CRITICAL(&g_mux);
    return true;
}

static bool readVoacapAll()                             // true when all the regions were read
{
    const time_t now = time(nullptr);
    if (!timeIsValid(now) || cfg.vcUrl[0] == '\0') return true;   // nothing to do is no error
    struct tm u;
    gmtime_r(&now, &u);
    const int ssn = g_data.ssn;                           // sunspot number from hamqsl (-1: let the service estimate it)
    int failures = 0, okCount = 0;
    for (int r = 0; r < VC_REGIONS && failures < 2; r++) {
        if (readVoacapRegion(r, ssn, u.tm_year + 1900, u.tm_mon + 1)) { failures = 0; okCount++; } else failures++;
    }
    return okCount == VC_REGIONS;
}

// ----------------------------------------------------------------------------
//  Network task (core 0) - the UI never waits for the network
// ----------------------------------------------------------------------------
enum : uint32_t {
    REQ_NTP     = 1,     // set the RTC from NTP
    REQ_DAILY   = 2,     // together with REQ_NTP: this is the daily sync (update the drift estimate)
    REQ_IONO    = 4,     // MUF / foF2 / foE
    REQ_INDICES = 8,     // K / SFI
    REQ_STORM   = 16,    // storm check + weather (Open-Meteo)
    REQ_VOACAP  = 32     // VOACAP band reliability of the 6 regions
};
static TaskHandle_t  netTaskHandle = nullptr;
static volatile bool netBusy = false;

// Status of the last WiFi session, shown in small orange letters right of the gear: LOADING... / LOADING... OK / <x> ERROR
enum : uint32_t { NE_WIFI = 1, NE_NTP = 2, NE_METEO = 4, NE_MUF = 8, NE_SOLAR = 16, NE_VOACAP = 32 };
enum { NS_IDLE = 0, NS_LOADING = 1, NS_DONE = 2 };
#define NET_STATUS_HOLD_MS  1000UL                // the text disappears this long after the session has ended
static volatile uint8_t  netState   = NS_IDLE;
static volatile uint32_t netErrors  = 0;
static volatile uint32_t netDoneMs  = 0;

static void requestNet(uint32_t req)
{
    if (netTaskHandle) xTaskNotify(netTaskHandle, req, eSetBits);
}

static const char *wifiStatusName(wl_status_t st)
{
    switch (st) {
    case WL_IDLE_STATUS:     return "IDLE";
    case WL_NO_SSID_AVAIL:   return "NO_SSID_AVAIL (the network is not seen: name, 5 GHz?)";
    case WL_SCAN_COMPLETED:  return "SCAN_COMPLETED";
    case WL_CONNECTED:       return "CONNECTED";
    case WL_CONNECT_FAILED:  return "CONNECT_FAILED (wrong password?)";
    case WL_CONNECTION_LOST: return "CONNECTION_LOST";
    case WL_DISCONNECTED:    return "DISCONNECTED";
    default:                 return "?";
    }
}

static bool connectToWiFi()
{
    if (!wifiReconnect && WiFi.status() == WL_CONNECTED) return true;    // the permanent connection (DX cluster mode) is still up
    wifiReconnect = false;
    Serial.printf("[WIFI] SSID [%s] (%d chars), password %d chars\n", cfg.ssid, (int)strlen(cfg.ssid), (int)strlen(cfg.pass));
    if (!cfg.ssid[0] || strcmp(cfg.ssid, "YOUR_WIFI_SSID") == 0) {
        Serial.println("[WIFI] the SSID is still the placeholder YOUR_WIFI_SSID: enter your network in Settings (gear, bottom left)");
        Serial.println("[WIFI] or put it in WIFI_SSID / WIFI_PASSWORD at the top of the sketch (used until you type a name in Settings)");
        return false;
    }
    WiFi.persistent(false);                          // do not write the credentials to the flash on every connect
    WiFi.mode(WIFI_STA);
    WiFi.setSleep(false);
    WiFi.disconnect(false, true);                    // forget a previous (failed) attempt
    vTaskDelay(pdMS_TO_TICKS(100));
    WiFi.begin(cfg.ssid, cfg.pass);
    Serial.print("[WIFI] connecting");
    uint32_t t0 = millis(), lastRetry = t0;
    wl_status_t last = WL_IDLE_STATUS;
    while (WiFi.status() != WL_CONNECTED && (uint32_t)(millis() - t0) < WIFI_TIMEOUT_MS) {
        vTaskDelay(pdMS_TO_TICKS(100));
        wl_status_t st = WiFi.status();
        if (st != last) { Serial.printf("\n[WIFI] status %d %s", (int)st, wifiStatusName(st)); last = st; }
        else Serial.print(".");
        if ((uint32_t)(millis() - lastRetry) > 8000 && st != WL_CONNECTED) {      // a second attempt from scratch
            lastRetry = millis();
            WiFi.disconnect(true, true);             // the radio off, so that the new begin() is not refused ("sta is connecting")
            vTaskDelay(pdMS_TO_TICKS(300));
            WiFi.mode(WIFI_STA);
            WiFi.begin(cfg.ssid, cfg.pass);
            Serial.print("\n[WIFI] retry");
        }
    }
    Serial.println();
    if (WiFi.status() != WL_CONNECTED) {
        Serial.printf("[WIFI] connection failed, status %d %s\n", (int)WiFi.status(), wifiStatusName(WiFi.status()));
        WiFi.disconnect(true, true);                 // a scan is refused while a connection attempt is running (-2)
        vTaskDelay(pdMS_TO_TICKS(300));
        WiFi.mode(WIFI_STA);
        int n = WiFi.scanNetworks();                 // what is on the air (only 2.4 GHz networks are visible to the ESP32)
        Serial.printf("[WIFI] scan: %d networks\n", n);
        for (int i = 0; i < n && i < 12; i++)
            Serial.printf("[WIFI]   [%s] ch %d  %d dBm%s\n", WiFi.SSID(i).c_str(), (int)WiFi.channel(i), (int)WiFi.RSSI(i),
                          strcmp(WiFi.SSID(i).c_str(), cfg.ssid) == 0 ? "   <== the configured network" : "");
        WiFi.scanDelete();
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
    if (!connectToWiFi()) netErrors |= NE_WIFI;
    else {
        if (req & REQ_NTP) {
            if (!syncTime((req & REQ_DAILY) != 0)) netErrors |= NE_NTP;
            Serial.println("[NTP] sync done");
        }
        if (req & REQ_STORM) {                       // also with the storm alert off: the weather comes from this request
            bool ok = false;
            for (int i = 0; i < 2 && !ok; i++) {
                ok = readStorm();
                if (!ok && i < 1) vTaskDelay(pdMS_TO_TICKS(1000));
            }
            if (ok) {
                const time_t nowT = time(nullptr);
                if (timeIsValid(nowT)) {
                    if (lastWxOk && nowT - lastWxOk > 60 * 60) pressNeedSeed = true;   // a pause of more than an hour (the screen / data were off): the history is old
                    lastWxOk = nowT;
                }
                if (pressNeedSeed && readPressureHistory()) pressNeedSeed = false;      // the trend arrow at once (a second, small request)
            }
            if (!ok) {                           // tell the UI that the check failed (the mode stays as it is)
                netErrors |= NE_METEO;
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
            if (!ok) netErrors |= NE_MUF;
        }
        if (req & REQ_INDICES) {
            bool ok = false;
            for (int i = 0; i < 3 && !ok; i++) {
                ok = readIndices();
                if (!ok && i < 2) vTaskDelay(pdMS_TO_TICKS(1000));
            }
            if (!ok) netErrors |= NE_SOLAR;
        }
        if ((req & REQ_VOACAP) && !readVoacapAll()) netErrors |= NE_VOACAP;
        if (!dxLive()) {                             // with the DX spots page in use the connection stays up
            WiFi.disconnect(true);
            WiFi.mode(WIFI_OFF);
        }
    }
    Serial.println("========== WIFI SESSION END ==========");
}

static void netTask(void *)
{
    for (;;) {
        uint32_t req = 0;
        xTaskNotifyWait(0, 0xFFFFFFFFUL, &req, portMAX_DELAY);
        netBusy = true;
        netErrors = 0;
        netState  = NS_LOADING;
        runNetSession(req);
        netDoneMs = millis();
        netState  = NS_DONE;
        netBusy = false;
    }
}

// ----------------------------------------------------------------------------
//  Display (LovyanGFX or TFT_eSPI + LVGL), backlight, touch
// ----------------------------------------------------------------------------
// Display flushing (colors are swapped by pushColors(); lv_conf.h must have LV_COLOR_16_SWAP 0)
static void my_disp_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p)
{
    const uint32_t w = (uint32_t)(area->x2 - area->x1 + 1);
    const uint32_t h = (uint32_t)(area->y2 - area->y1 + 1);
    tft.startWrite();
#if DISPLAY_LOVYANGFX
    tft.pushImage(area->x1, area->y1, (int32_t)w, (int32_t)h, (const lgfx::rgb565_t *)&color_p->full);   // LV_COLOR_16_SWAP 0
#else
    tft.setAddrWindow(area->x1, area->y1, w, h);
    tft.pushColors((uint16_t *)&color_p->full, w * h, true);
#endif
    tft.endWrite();
    lv_disp_flush_ready(drv);
}

// The LVGL input device reads the sample taken by handleTouch()
static void touchReadCb(lv_indev_drv_t *, lv_indev_data_t *data)
{
    data->state   = g_tdown ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
    data->point.x = g_tx;
    data->point.y = g_ty;
}

static void lvgl_port_init()
{
    bootStep("lvgl: init");
    lv_init();
    bootStep("lvgl: buffer");

    const uint32_t lines = 40;                   // partial frame buffer: 40 lines
    frame_buf = (lv_color_t *)heap_caps_malloc(sizeof(lv_color_t) * UI_W * lines, MALLOC_CAP_8BIT);
    if (!frame_buf) {
        while (true) { delay(1000); }           // out of memory - nothing more we can do
    }
    lv_disp_draw_buf_init(&draw_buf, frame_buf, NULL, UI_W * lines);

    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res  = UI_W;
    disp_drv.ver_res  = UI_H;
    disp_drv.flush_cb = my_disp_flush;
    disp_drv.draw_buf = &draw_buf;
    lv_disp_drv_register(&disp_drv);

    // Touch as an LVGL pointer device - used only by the settings menu (the other screens use handleTouch());
    // it is disabled until the menu is opened
    lv_indev_drv_init(&indev_drv);
    indev_drv.type    = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = touchReadCb;
    touchIndev = lv_indev_drv_register(&indev_drv);
    lv_indev_enable(touchIndev, false);
}

// Backlight: PWM on TFT_BL_PIN (works with ESP32 core 2.x and 3.x)
static void backlightInit()
{
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcAttach(TFT_BL_PIN, BACKLIGHT_PWM_HZ, 8);
#else
    ledcSetup(0, BACKLIGHT_PWM_HZ, 8);
    ledcAttachPin(TFT_BL_PIN, 0);
#endif
}

static void backlightWrite(int v)
{
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite(TFT_BL_PIN, v);
#else
    ledcWrite(0, v);
#endif
}

// FT6336U: one burst read of TD_STATUS and the first touch point (registers 0x02..0x06).
// Returns true while a finger is on the glass; x / y are in screen coordinates (landscape).
#if TOUCH_SOFT_I2C
// ---- software I2C (open-drain pins with the internal pull-ups, about 100 kHz) ----
#define SI2C_HALF_US 4
static inline void siSda(bool v) { digitalWrite(I2C_SDA, v ? HIGH : LOW); }
static inline void siScl(bool v) { digitalWrite(I2C_SCL, v ? HIGH : LOW); }
static inline void siWait() { delayMicroseconds(SI2C_HALF_US); }
static void siInit()
{
    pinMode(I2C_SDA, OUTPUT_OPEN_DRAIN | PULLUP);
    pinMode(I2C_SCL, OUTPUT_OPEN_DRAIN | PULLUP);
    siSda(true);
    siScl(true);
    // free a bus that a slave may hold low (nine clock pulses, then a stop)
    for (int i = 0; i < 9 && digitalRead(I2C_SDA) == LOW; i++) { siScl(false); siWait(); siScl(true); siWait(); }
    siSda(false); siWait(); siSda(true); siWait();
}
static bool siClockHigh()                                   // SCL high, waits for a slave that stretches the clock
{
    siScl(true);
    for (int i = 0; i < 200 && digitalRead(I2C_SCL) == LOW; i++) delayMicroseconds(5);
    return digitalRead(I2C_SCL) == HIGH;
}
static void siStart() { siSda(true); siClockHigh(); siWait(); siSda(false); siWait(); siScl(false); siWait(); }
static void siStop()  { siSda(false); siWait(); siClockHigh(); siWait(); siSda(true); siWait(); }
static bool siWrite(uint8_t b)                              // true = the slave answered with ACK
{
    for (int i = 7; i >= 0; i--) {
        siSda((b >> i) & 1);
        siWait();
        siClockHigh();
        siWait();
        siScl(false);
    }
    siSda(true);                                            // release SDA for the ACK bit
    siWait();
    siClockHigh();
    siWait();
    const bool ack = (digitalRead(I2C_SDA) == LOW);
    siScl(false);
    siWait();
    return ack;
}
static uint8_t siRead(bool ack)
{
    uint8_t b = 0;
    siSda(true);
    for (int i = 0; i < 8; i++) {
        siWait();
        siClockHigh();
        siWait();
        b = (uint8_t)((b << 1) | (digitalRead(I2C_SDA) == HIGH ? 1 : 0));
        siScl(false);
    }
    siSda(!ack);                                            // ACK = SDA low
    siWait();
    siClockHigh();
    siWait();
    siScl(false);
    siSda(true);
    return b;
}
// reads n registers of the touch controller starting at reg; false when it does not answer
static bool touchReadRegs(uint8_t reg, uint8_t *buf, int n)
{
    siStart();
    if (!siWrite((uint8_t)(I2C_ADDR_FT6336U << 1)) || !siWrite(reg)) { siStop(); return false; }
    siStart();                                              // repeated start
    if (!siWrite((uint8_t)((I2C_ADDR_FT6336U << 1) | 1))) { siStop(); return false; }
    for (int i = 0; i < n; i++) buf[i] = siRead(i < n - 1);
    siStop();
    return true;
}
#else
static bool touchReadRegs(uint8_t reg, uint8_t *buf, int n)
{
    Wire.beginTransmission(I2C_ADDR_FT6336U);
    Wire.write(reg);
    if (Wire.endTransmission(false) != 0) return false;
    if (Wire.requestFrom((uint8_t)I2C_ADDR_FT6336U, (uint8_t)n) != n) return false;
    for (int i = 0; i < n; i++) buf[i] = Wire.read();
    return true;
}
#endif

// Touch calibration of the vertical axis (settings: "Touch calibration"): the raw positions measured at three known lines
static int   g_rawUy = 0;                        // the vertical position of the finger before any correction
static bool  touchCalOk = false;
static float touchCalR[3] = { 0, 0, 0 };
static const int TOUCH_CAL_Y[3] = { 30, 120, 210 };
static float touchCalApply(float r)              // piecewise linear through the three points (the end slopes go on outside)
{
    const int sg = (r < touchCalR[1]) ? 0 : 1;
    return (float)TOUCH_CAL_Y[sg] + (r - touchCalR[sg]) * (float)(TOUCH_CAL_Y[sg + 1] - TOUCH_CAL_Y[sg]) / (touchCalR[sg + 1] - touchCalR[sg]);
}

static bool readTouch(int *x, int *y)
{
    uint8_t r[5];
    if (!touchReadRegs(0x02, r, 5)) return false;
    const uint8_t td = r[0] & 0x0F;
    const uint8_t xh = r[1];
    const uint8_t xl = r[2];
    const uint8_t yh = r[3];
    const uint8_t yl = r[4];
    if (td == 0 || td > 2) return false;
    const int rx = ((xh & 0x0F) << 8) | xl;      // raw: 0..239 (short axis)
    const int ry = ((yh & 0x0F) << 8) | yl;      // raw: 0..319 (long axis)
#if TOUCH_DEBUG
    Serial.printf("[TOUCH] raw %d,%d\n", rx, ry);
#endif
    int ux = TOUCH_SWAP_XY ? ry : rx;
    int uy = TOUCH_SWAP_XY ? rx : ry;
    if (TOUCH_INVERT_X) ux = (UI_W - 1) - ux;
    if (TOUCH_INVERT_Y) uy = (UI_H - 1) - uy;
    g_rawUy = uy;
    if (touchCalOk) {
        uy = (int)(touchCalApply((float)uy) + 0.5f);              // measured with the calibration (settings)
    } else {
        // Until it is calibrated: a rough correction. The panel reports a position that is too LOW in the upper part of the screen (about
        // 10 px around y = 110, 0 at the bottom): reported = true + K * (REF - true), so true = (reported - K * REF) / (1 - K); in the lower part
        // a shift of TOUCH_Y_LOW pixels downwards is added from y = 130 to 170.
        float lowK = ((float)uy - 130.0f) / 40.0f;
        lowK = lowK < 0.0f ? 0.0f : lowK > 1.0f ? 1.0f : lowK;
        uy = (int)(((float)uy - TOUCH_Y_K * (float)TOUCH_Y_REF) / (1.0f - TOUCH_Y_K) + lowK * TOUCH_Y_LOW + 0.5f);
    }
    if (ux < 0) ux = 0;
    if (ux > UI_W - 1) ux = UI_W - 1;
    if (uy < 0) uy = 0;
    if (uy > UI_H - 1) uy = UI_H - 1;
    *x = ux;
    *y = uy;
    return true;
}

static void touchInit()
{
    // The touch controller is reset first, then the I2C bus is started (software I2C by default, see TOUCH_SOFT_I2C)
    bootStep("touch: reset");
    pinMode(TOUCH_INT_PIN, INPUT);
    pinMode(TOUCH_RST_PIN, OUTPUT);
    digitalWrite(TOUCH_RST_PIN, LOW);
    delay(10);
    digitalWrite(TOUCH_RST_PIN, HIGH);
    delay(300);
    bootStep("touch: bus");
#if TOUCH_SOFT_I2C
    siInit();
#else
    Wire.begin(I2C_SDA, I2C_SCL);
    Wire.setClock(400000);
#endif
    bootStep("touch: ready");
}

// ----------------------------------------------------------------------------
//  Building the user interface
// ----------------------------------------------------------------------------
static lv_obj_t *mkLabel(const lv_font_t *font, uint32_t color, lv_coord_t x, lv_coord_t y, lv_coord_t w,
                         lv_text_align_t align, const char *text)
{
    lv_obj_t *l = lv_label_create(lv_scr_act());
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_obj_set_style_text_align(l, align, 0);
    lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);   // fixed box: no remnants of a longer old text are left behind
    lv_obj_set_width(l, w);
    lv_obj_set_pos(l, x, y);
    lv_label_set_text(l, text);
    return l;
}

// "Bold" text: LVGL has no bold Montserrat here, so the same text is drawn twice, 1 px apart
static lv_obj_t *mkBold(const lv_font_t *font, uint32_t color, lv_coord_t x, lv_coord_t y, lv_coord_t w,
                        lv_text_align_t align, const char *text, lv_obj_t **copy)
{
    lv_obj_t *a = mkLabel(font, color, x, y, w, align, text);
    *copy = mkLabel(font, color, x + 1, y, w, align, text);
    return a;
}

static void setBoldText(lv_obj_t *a, lv_obj_t *b, const char *text)
{
    lv_label_set_text(a, text);
    lv_label_set_text(b, text);
}

static void setHidden(lv_obj_t *o, bool hidden)
{
    if (hidden) lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    else        lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *inNormal(lv_obj_t *o) { if (nNormal < 24) normalObjs[nNormal++] = o; return o; }
static lv_obj_t *inDiag(lv_obj_t *o)   { if (nDiag < 12)   diagObjs[nDiag++]     = o; return o; }

// Puts the caption and the small "MHz" behind it (a half character apart, on one baseline) in the middle of the reading
// under them. The reading is left aligned at SIDE_MARGIN (LUF) or right aligned at UI_W - SIDE_MARGIN (MUF); its width follows the text.
static void placeCaption(lv_obj_t *cap, lv_obj_t *unit, lv_obj_t *val, bool rightAligned, lv_coord_t unitDx = 0)
{
    lv_point_t v, c, u;
    lv_txt_get_size(&v, lv_label_get_text(val),  FONT_VALUE,   0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    lv_txt_get_size(&c, lv_label_get_text(cap),  FONT_LUFCAP,  0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    lv_txt_get_size(&u, lv_label_get_text(unit), FONT_MHZ,     0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const lv_coord_t gap = 4;
    const lv_coord_t cx  = rightAligned ? (UI_W - SIDE_MARGIN - v.x / 2) : (SIDE_MARGIN + v.x / 2);
    const lv_coord_t x0  = cx - (c.x + gap + u.x) / 2 + CAPTION_X_ADJ;
    lv_obj_set_width(cap, c.x + 2);
    lv_obj_set_x(cap, x0);
    lv_obj_set_width(unit, u.x + 2);
    lv_obj_set_x(unit, x0 + c.x + gap + UNIT_X_ADJ + unitDx);
    const lv_coord_t capBase = lv_obj_get_y(cap) + FONT_LUFCAP->line_height - FONT_LUFCAP->base_line;
    lv_obj_set_y(unit, capBase - (FONT_MHZ->line_height - FONT_MHZ->base_line) + UNIT_Y_ADJ);   // same baseline as the caption (+ fine tuning)
}

// One item of the K / SFI / SN / B / X-ray row: a blue caption and its value side by side (a half-space apart)
static void mkStat(lv_obj_t *row, const char *caption, lv_obj_t **capOut, lv_obj_t **valOut)
{
    lv_obj_t *g = lv_obj_create(row);
    lv_obj_remove_style_all(g);
    lv_obj_set_size(g, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_clear_flag(g, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(g, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(g, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(g, 2, 0);
    *capOut = lv_label_create(g);
    lv_obj_set_style_text_font(*capOut, FONT_STAT, 0);
    lv_obj_set_style_text_color(*capOut, lv_color_hex(COL_BLUE_CAPTION), 0);
    lv_label_set_text(*capOut, caption);
    *valOut = lv_label_create(g);
    lv_obj_set_style_text_font(*valOut, FONT_STAT, 0);
    lv_obj_set_style_text_color(*valOut, lv_color_hex(COL_VALUE), 0);
    lv_label_set_text(*valOut, "--");
}

static lv_obj_t *mkSep()
{
    lv_obj_t *s = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(s);
    lv_obj_set_size(s, UI_W - 2 * 22, 1);
    lv_obj_set_pos(s, 22, 90);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s, lv_color_hex(COL_CAP_LINE), 0);
    return s;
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

    // 8 elements: d d : d d : d d (HH:MM:SS), or 5 elements d d : d d (HH:MM)   (gaps: SAN_GAP digit-digit, SAN_COLON_GAP next to a colon)
    const int N = showSec ? 8 : 5;
    const int totalW = showSec ? 6 * SAN_W + 2 * SAN_DOT + 3 * SAN_GAP + 4 * SAN_COLON_GAP : 4 * SAN_W + SAN_DOT + 2 * SAN_GAP + 2 * SAN_COLON_GAP;
    int x = box.x1 + ((int)lv_area_get_width(&box) - totalW) / 2;
    clockHourEnd = x + 2 * SAN_W + SAN_GAP + SAN_COLON_GAP;      // the middle of the first colon
    const int y0 = box.y1 + ((int)lv_area_get_height(&box) - SAN_H) / 2;

    for (int pos = 0; pos < N; pos++) {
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
        if (pos < N - 1) x += (pos == 1 || pos == 2 || pos == 4 || pos == 5) ? SAN_COLON_GAP : SAN_GAP;
    }
}

// The bottom field shows one page (see bottomPage); the storm warning card covers any of them (it is drawn on top)
static void maximApply()
{
    if (lblMaxim == nullptr) return;
    const bool beacon = !diagMode && (bottomCombined ? bottomPage != 2 : bottomPage == 0);       // combined: the DX spots page is the only other page
    setHidden(lblBand,   !beacon);
    setHidden(lblBand2,  !beacon);
    setHidden(lblBeacon, !beacon);
    setHidden(lblFreq,   !beacon || bottomCombined);               // combined view: the maxim takes the place of the frequency and QTH
    setHidden(lblQth,    !beacon || bottomCombined);
    setHidden(lblMaxim,  diagMode || bottomCombined || bottomPage != 1 || stormCardVisible);
    setHidden(lblMaximS, diagMode || !bottomCombined || bottomPage == 2 || stormCardVisible);
    const bool dxHide = diagMode || bottomPage != 2 || stormCardVisible;
    setHidden(lblDxP, dxHide); setHidden(lblDxc, dxHide); setHidden(lblDxQ, dxHide); setHidden(lblDxC, dxHide); setHidden(lblDxM, dxHide); setHidden(lblDxK, dxHide);
}

static void maximPick()
{
    if (hamRadioMaximsCount == 0) return;
    int idx = (int)(esp_random() % hamRadioMaximsCount);
    if (hamRadioMaximsCount > 1 && idx == maximIdx) idx = (idx + 1) % (int)hamRadioMaximsCount;   // never the same twice in a row
    maximIdx = idx;
    lv_label_set_text(lblMaxim, hamRadioMaxims[idx]);
    lv_label_set_text(lblMaximS, hamRadioMaxims[idx]);
    // centred in the whole bottom field: the box is exactly as high as the text, in the middle of the field
    lv_point_t sz;
    lv_txt_get_size(&sz, hamRadioMaxims[idx], FONT_MAXIM, 0, MAXIM_LINE_SPACE, STORM_CARD_W - 8, LV_TEXT_FLAG_NONE);
    lv_obj_set_height(lblMaxim, sz.y);
    lv_obj_set_y(lblMaxim, STORM_CARD_Y + (STORM_CARD_H - sz.y) / 2);
    maximChangeMs = millis();
}

// A tap on the middle of the bottom field: the next page of the loop
static void dxPageStep(int d)
{
    dxPage += d;
    if (dxPage < 0) dxPage = 0;
    if (dxPage > cfg.dxHist - 1) dxPage = cfg.dxHist - 1;
    dxPageMs = millis();
    dxUiForce = true;
}

static void bottomStep()
{
    if (bottomCombined) {                              // the combined page <-> the DX spots page (without DX spots: nothing to step through)
        if (!cfg.dxcOn) return;
        bottomPage = (bottomPage == 2) ? 0 : 2;
    } else {
        const int pages = cfg.dxcOn ? 3 : 2;
        bottomPage = (bottomPage + 1) % pages;
        if (bottomPage == 1) maximPick();
    }
    if (bottomPage == 2) { dxPage = 0; dxUiForce = true; dxSeenMs = millis() | 1; }   // the page is in use: the permanent WiFi connection is started
    maximApply();
    lv_obj_invalidate(lv_scr_act());
}

static void saveDisplayFlags();
static void statsApplyMode();

// Long press on the middle of the bottom field: two pages (NCDXF / maxims) <-> one combined page
static void bottomToggleCombined()
{
    bottomCombined = !bottomCombined;
    bottomPage = 0;
    if (bottomCombined) maximPick();
    saveDisplayFlags();
    maximApply();
    lv_obj_invalidate(lv_scr_act());
}

// A new maxim every 20 s (at the seconds 00, 20 and 40), together with the NCDXF beacon change
static void maximTick()
{
    static time_t lastSlot = (time_t)-1;
    const time_t now = time(nullptr);
    if (!timeIsValid(now)) return;
    const time_t slot = now / 20;
    if (slot == lastSlot) return;
    lastSlot = slot;
    if (bottomCombined || bottomPage == 1) maximPick();
}

// Normal view <-> diagnostic mode: colours, visibility and the vertical position of the clock
// ---- the middle of the top field: date + weather / bands / VOACAP chart ----
enum { TM_LOGO = 0, TM_DATE = 1, TM_BANDS = 2, TM_CHART = 3, TM_COUNT = 4 };
#define MID_X        96                          // the middle field: x 96 ... 223
#define MID_W        128
#define VC_CH_X0     118                         // chart: 24 hours x 8 bands, 4 x 5 px cells
#define VC_CH_Y0      16
#define VC_CELL_W      4
#define VC_CELL_H      5
#define VC_CH_ROWS     8
#define VC_CH_W      (24 * VC_CELL_W)
#define VC_CH_H      (VC_CH_ROWS * VC_CELL_H)
static const int vcRowBand[VC_CH_ROWS] = { 8, 7, 6, 5, 4, 3, 2, 0 };   // rows top -> bottom: 10 12 15 17 20 30 40 80 m (60 m is left out)
#define COL_BAND_GREY 0x545C66
static int      topMode   = TM_DATE;
static bool     dateOnly  = false;               // date page: only the date, one font size bigger, centred vertically
static bool     midCovered = false;              // an alert is blinking over the middle field
static int      vcShown   = 0;                   // region now in the chart
static uint32_t vcSwitchMs = 0;
static float    topLuf = NAN, topMuf = NAN;      // the LUF / MUF now on the screen (for the band colours)
static lv_obj_t *lblDate, *wxRow, *lblWxT, *lblWxP, *lblWxTr, *lblWxSky, *wxTri;
static int       wxTriDir = 1;                  // the pressure trend triangle: 1 = apex up (rising), -1 = apex down (falling)
static lv_obj_t *logoBadge, *logoHour, *logoMin, *logoMinEdge, *logoHub, *logoZone;
static bool      logoLocal = true;           // the logo clock: local time (true) or UTC; a tap on the logo page toggles it
static bool      logoDigital = false;        // the logo page shows a digital clock instead of the dial; a long press toggles it
static lv_obj_t *dgH, *dgC1, *dgM, *dgC2, *dgS, *dgZone;   // the digital clock: HH : MM : SS (spectrum colour) and the small UTC / LOC label
static int       dgKey = -2;                 // layout key (hour*60+minute, zone) last drawn: -2 = redo, -1 = no valid time
static int       logoKey   = -2;             // minute last drawn (-2: redraw now, -1: no valid time)
static lv_point_t logoHourPts[2], logoMinPts[2];
static lv_obj_t *lblNetStat;
static lv_obj_t *bandRow[2], *lblBandOpen[10], *chartBox, *lblChartReg, *lblChartRow[4], *lblChartNone;

static bool vcValid(int r)
{
    return r >= 0 && r < VC_REGIONS && g_vc[r].valid && (uint32_t)(millis() - g_vc[r].ms) < VC_STALE_MS;
}

static void vcNextRegion()                       // next region that has data
{
    for (int k = 1; k <= VC_REGIONS; k++) {
        const int r = (vcShown + k) % VC_REGIONS;
        if (vcValid(r)) { vcShown = r; return; }
    }
}

static void applyTopMid()
{
    const bool show = !diagMode && !midCovered;
    const bool data = vcValid(vcShown);
    const bool ch   = show && topMode == TM_CHART;
    setHidden(logoBadge,  !(show && topMode == TM_LOGO && !logoDigital));
    { const bool dg = show && topMode == TM_LOGO && logoDigital;
      setHidden(dgH, !dg); setHidden(dgC1, !dg); setHidden(dgM, !dg); setHidden(dgC2, !(dg && showSec)); setHidden(dgS, !(dg && showSec)); setHidden(dgZone, !dg); }
    setHidden(lblDate,    !(show && topMode == TM_DATE));
    setHidden(wxRow,      !(show && topMode == TM_DATE && !dateOnly));
    lv_obj_set_style_text_font(lblDate, FONT_UNIT, 0);                     // both orders (DD.MM.YYYY and MM/DD/YYYY) have the same font and position
    lv_obj_set_style_text_letter_space(lblDate, 1, 0);
    lv_obj_set_y(lblDate, dateOnly ? 21 : 16);
    setHidden(bandRow[0], !(show && topMode == TM_BANDS));
    setHidden(bandRow[1], !(show && topMode == TM_BANDS));
    setHidden(chartBox,    !(ch && data));
    setHidden(lblChartReg, !(ch && data));
    for (int k = 0; k < 4; k++) setHidden(lblChartRow[k], !(ch && data));
    setHidden(lblChartNone, !(ch && !data));
    if (ch && data) {
        lv_label_set_text(lblChartReg, cfg.vcReg[vcShown].abbr);
        lv_obj_update_layout(lblChartReg);                               // keep the capsule's right edge at the chart's right edge
        lv_obj_set_x(lblChartReg, VC_CH_X0 + VC_CH_W - 2 - lv_obj_get_width(lblChartReg));
        lv_obj_invalidate(chartBox);
    } else if (ch) {
        lv_label_set_text(lblChartNone, cfg.vcUrl[0] ? "no VOACAP data yet" : "VOACAP: set server\n(long press here)");
    }
}

// Bands that lie inside LUF ... MUF are green, the others dark grey
static const float bandMHz[10] = { 14.1f, 18.1f, 21.2f, 24.9f, 28.1f, 1.85f, 3.6f, 5.35f, 7.1f, 10.12f };   // 20 17 15 12 10 | 160 80 60 40 30
static void bandColorsUpdate()
{
    for (int i = 0; i < 10; i++) {
        const bool inside = !isnan(topMuf) && bandMHz[i] <= topMuf && (isnan(topLuf) || bandMHz[i] >= topLuf);
        lv_obj_set_style_text_color(lblBandOpen[i], lv_color_hex(inside ? COL_OK : COL_BAND_GREY), 0);
    }
}

// The chart: reliability of the region now shown, 24 UTC hours x 8 bands; a white tick marks the current UTC hour
static void chartDrawCb(lv_event_t *e)
{
    if (!vcValid(vcShown)) return;
    lv_obj_t      *obj = lv_event_get_target(e);
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
    VcData d;
    portENTER_CRITICAL(&g_mux);
    d = g_vc[vcShown];
    portEXIT_CRITICAL(&g_mux);
    lv_area_t box;
    lv_obj_get_coords(obj, &box);
    lv_draw_rect_dsc_t dsc;
    lv_draw_rect_dsc_init(&dsc);
    dsc.bg_opa = LV_OPA_COVER;
    dsc.radius = 0;
    const int x0 = box.x1, y0 = box.y1 + 4;                       // the 4 px above the cells hold the "now" tick
    for (int r = 0; r < VC_CH_ROWS; r++) {
        for (int h = 0; h < 24; h++) {
            const int pct = d.rel[h][vcRowBand[r]];
            const uint32_t c = (pct >= 65) ? 0x3CC85A : (pct >= 35) ? 0xF0C828 : (pct >= 10) ? 0xDC3C3C : 0x142234;
            dsc.bg_color = lv_color_hex(c);
            fillRect(ctx, &dsc, x0 + h * VC_CELL_W, y0 + r * VC_CELL_H, VC_CELL_W - 1, VC_CELL_H - 1);
        }
    }
    // markers of the current UTC hour: a small triangle pointing down above the column and one pointing up below it (white darkened by 25 %)
    const time_t now = time(nullptr);
    if (timeIsValid(now)) {
        dsc.bg_color = lv_color_hex(0xBFBFBF);
        const int cx   = x0 + (int)((now / 3600) % 24) * VC_CELL_W + (VC_CELL_W - 1) / 2;   // centre of the column
        const int yBot = y0 + VC_CH_ROWS * VC_CELL_H;                                       // first pixel row below the cells
        for (int i = 0; i < 3; i++) {
            const int w = 5 - 2 * i;                                                        // 5, 3, 1 px wide
            fillRect(ctx, &dsc, cx - w / 2, box.y1 + i, w, 1);                              // top: tip points down to the cells
            fillRect(ctx, &dsc, cx - (1 + 2 * i) / 2, yBot + 1 + i, 1 + 2 * i, 1);          // bottom: tip points up to the cells
        }
    }
}

static lv_obj_t *mkRow(lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, lv_coord_t gap)
{
    lv_obj_t *r = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, w, h);
    lv_obj_set_pos(r, x, y);
    lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(r, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(r, gap, 0);
    return r;
}

static lv_obj_t *mkRowLabel(lv_obj_t *row, const lv_font_t *font, uint32_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(row);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, text);
    return l;
}

// The pressure trend: a small filled triangle (up = rising, down = falling); a thick bar means no change
static void wxTriDrawCb(lv_event_t *e)
{
    lv_obj_t *obj = lv_event_get_target(e);
    lv_area_t a;
    lv_obj_get_coords(obj, &a);
    const int cx = (a.x1 + a.x2) / 2, cy = (a.y1 + a.y2) / 2;
    lv_draw_rect_dsc_t d;
    lv_draw_rect_dsc_init(&d);
    d.bg_color = lv_obj_get_style_bg_color(obj, LV_PART_MAIN);
    d.bg_opa = LV_OPA_COVER;
    if (wxTriDir == 0) {                                          // no change: a thick bar (9 x 3 px)
        lv_area_t bar = { (lv_coord_t)(cx - 4), (lv_coord_t)(cy - 1), (lv_coord_t)(cx + 4), (lv_coord_t)(cy + 1) };
        lv_draw_rect(lv_event_get_draw_ctx(e), &d, &bar);
        return;
    }
    lv_point_t pts[3];
    if (wxTriDir > 0) { pts[0] = { (lv_coord_t)(cx - 4), (lv_coord_t)(cy + 3) }; pts[1] = { (lv_coord_t)(cx + 4), (lv_coord_t)(cy + 3) }; pts[2] = { (lv_coord_t)cx, (lv_coord_t)(cy - 4) }; }
    else              { pts[0] = { (lv_coord_t)(cx - 4), (lv_coord_t)(cy - 3) }; pts[1] = { (lv_coord_t)(cx + 4), (lv_coord_t)(cy - 3) }; pts[2] = { (lv_coord_t)cx, (lv_coord_t)(cy + 4) }; }
    lv_draw_polygon(lv_event_get_draw_ctx(e), &d, pts, 3);
}

static void buildTopMid()
{
    // 0. logo only: no frame, the image itself is drawn on the capsule colour (light ticks and hands), centred in the middle field
    logoBadge = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(logoBadge);
    lv_obj_set_size(logoBadge, SC_LOGO_S_W, SC_LOGO_S_H);
    lv_obj_set_pos(logoBadge, 160 - SC_LOGO_S_W / 2, 8);
    lv_obj_clear_flag(logoBadge, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(logoBadge, LV_OBJ_FLAG_CLICKABLE);
    static lv_img_dsc_t logoSmallDsc;
    logoSmallDsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    logoSmallDsc.header.always_zero = 0;
    logoSmallDsc.header.w = SC_LOGO_S_W;
    logoSmallDsc.header.h = SC_LOGO_S_H;
    logoSmallDsc.data_size = sizeof(sc_logo_small_map);
    logoSmallDsc.data = sc_logo_small_map;
    lv_obj_t *logoImg = lv_img_create(logoBadge);
    lv_img_set_src(logoImg, &logoSmallDsc);
    lv_obj_align(logoImg, LV_ALIGN_CENTER, 0, 0);
    // tiny "LOC" / "UTC" on the dial, below the hub (created before the hands, so that they run over it)
    logoZone = lv_label_create(logoBadge);
    lv_obj_set_style_text_font(logoZone, &font_tiny_7, 0);
    lv_obj_set_style_text_color(logoZone, lv_color_hex(COL_CAP_BG), 0);
    lv_label_set_text(logoZone, "LOC");
    lv_obj_set_width(logoZone, SC_LOGO_S_W);
    lv_obj_set_style_text_align(logoZone, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(logoZone, 0, SC_LOGO_S_H / 2 + 7);          // the 7 px font is only 5 px high (capital letters)
    lv_obj_add_flag(logoZone, LV_OBJ_FLAG_HIDDEN);
    // the hands of the logo (see logoHandsUpdate()): hour hand cream, minute hand blue, a small hub
    // minute hand 3.5 px thick: LVGL line widths are whole pixels, so a 4 px line at half opacity lies under the 3 px line
    logoMinEdge = lv_line_create(logoBadge);
    lv_obj_remove_style_all(logoMinEdge);
    lv_obj_set_style_line_width(logoMinEdge, 4, 0);
    lv_obj_set_style_line_color(logoMinEdge, lv_color_hex(0x3C9BE0), 0);
    lv_obj_set_style_line_opa(logoMinEdge, LV_OPA_50, 0);
    lv_obj_set_style_line_rounded(logoMinEdge, true, 0);
    logoMin = lv_line_create(logoBadge);
    lv_obj_remove_style_all(logoMin);
    lv_obj_set_style_line_width(logoMin, 3, 0);
    lv_obj_set_style_line_color(logoMin, lv_color_hex(0x3C9BE0), 0);
    lv_obj_set_style_line_rounded(logoMin, true, 0);
    logoHour = lv_line_create(logoBadge);
    lv_obj_remove_style_all(logoHour);
    lv_obj_set_style_line_width(logoHour, 3, 0);
    lv_obj_set_style_line_color(logoHour, lv_color_hex(0xFCF0E1), 0);
    lv_obj_set_style_line_rounded(logoHour, true, 0);
    logoHub = lv_obj_create(logoBadge);
    lv_obj_remove_style_all(logoHub);
    lv_obj_set_size(logoHub, 6, 6);
    lv_obj_set_pos(logoHub, SC_LOGO_S_W / 2 - 3, SC_LOGO_S_H / 2 - 3);
    lv_obj_set_style_radius(logoHub, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_opa(logoHub, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(logoHub, lv_color_hex(0xFCF0E1), 0);
    lv_obj_clear_flag(logoHub, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(logoMin,  LV_OBJ_FLAG_HIDDEN);                       // shown by logoHandsUpdate() once the time is valid
    lv_obj_add_flag(logoMinEdge, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(logoHour, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(logoHub,  LV_OBJ_FLAG_HIDDEN);
    // the digital clock of the logo page (the long press swaps it with the dial): five labels, placed again once a minute
    {
        lv_obj_t **dg[5] = { &dgH, &dgC1, &dgM, &dgC2, &dgS };
        for (int i = 0; i < 5; i++) {
            *dg[i] = lv_label_create(lv_scr_act());
            lv_obj_set_style_text_font(*dg[i], &lv_font_montserrat_20, 0);
            lv_obj_set_style_text_color(*dg[i], lv_color_hex(COL_UNIT), 0);
            lv_label_set_text(*dg[i], (i == 1 || i == 3) ? ":" : "--");
            lv_obj_add_flag(*dg[i], LV_OBJ_FLAG_HIDDEN);
            lv_obj_clear_flag(*dg[i], LV_OBJ_FLAG_CLICKABLE);
        }
        dgZone = lv_label_create(lv_scr_act());
        lv_obj_set_style_text_font(dgZone, FONT_TINY, 0);                  // the same small size as "MHz"
        lv_obj_set_style_text_color(dgZone, lv_color_hex(COL_UNIT), 0);
        lv_obj_set_style_text_align(dgZone, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_width(dgZone, 60);
        lv_obj_set_pos(dgZone, 130, 20 + lv_font_get_line_height(&lv_font_montserrat_20) + 1);
        lv_label_set_text(dgZone, "LOC");
        lv_obj_add_flag(dgZone, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(dgZone, LV_OBJ_FLAG_CLICKABLE);
    }
    // 1. date + weather (the date label is wider than the weather row: the bigger font of the "date alone" view needs it)
    lblDate = mkLabel(FONT_UNIT, COL_VALUE, 80, 16, 160, LV_TEXT_ALIGN_CENTER, "");
    lv_label_set_long_mode(lblDate, LV_LABEL_LONG_CLIP);
    wxRow   = mkRow(MID_X + 6, 36, MID_W, 16, 5);
    lblWxT   = mkRowLabel(wxRow, FONT_SMALL, COL_VALUE, "--");
    lblWxP   = mkRowLabel(wxRow, FONT_SMALL, COL_VALUE, "----");
    wxTri = lv_obj_create(wxRow);                                       // the trend triangle (drawn, see wxTriDrawCb)
    lv_obj_remove_style_all(wxTri);
    lv_obj_set_size(wxTri, 9, 12);
    lv_obj_clear_flag(wxTri, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_flag(wxTri, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(wxTri, wxTriDrawCb, LV_EVENT_DRAW_MAIN, NULL);
    lblWxTr  = mkRowLabel(wxRow, FONT_SMALL, COL_VALUE, "");             // "-" = no change
    lblWxSky = mkRowLabel(wxRow, FONT_SMALL, 0xB4E1FF, "");
    // 2. the bands (each label has its own colour)
    static const char *const topBands[5] = { "20", "17", "15", "12", "10" };
    static const char *const botBands[5] = { "160", "80", "60", "40", "30" };
    bandRow[0] = mkRow(MID_X, 17, MID_W, 16, 9);
    bandRow[1] = mkRow(MID_X, 34, MID_W, 16, 9);
    for (int i = 0; i < 5; i++) lblBandOpen[i]     = mkRowLabel(bandRow[0], FONT_SMALL, COL_BAND_GREY, topBands[i]);
    for (int i = 0; i < 5; i++) lblBandOpen[5 + i] = mkRowLabel(bandRow[1], FONT_SMALL, COL_BAND_GREY, botBands[i]);
    // 3. VOACAP chart: cells, band labels on the left, the region abbreviation (orange) in the top right corner
    chartBox = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(chartBox);
    lv_obj_set_size(chartBox, VC_CH_W, VC_CH_H + 4 + 5);   // 4 px above the cells and 5 px below them hold the "now" triangles
    lv_obj_set_pos(chartBox, VC_CH_X0, VC_CH_Y0 - 4);
    lv_obj_clear_flag(chartBox, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(chartBox, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(chartBox, chartDrawCb, LV_EVENT_DRAW_MAIN, NULL);
    static const char *const rowTxt[4] = { "10", "15", "20", "40" };      // every second row (0, 2, 4, 6)
    for (int k = 0; k < 4; k++)
        lblChartRow[k] = mkLabel(FONT_CAPTION, COL_VALUE, VC_CH_X0 - 3 - 20, VC_CH_Y0 + 2 * k * VC_CELL_H - 3, 20, LV_TEXT_ALIGN_RIGHT, rowTxt[k]);
    lblChartReg  = mkLabel(FONT_CAPTION, COL_UNIT, VC_CH_X0 + VC_CH_W - 30, VC_CH_Y0 + 1, 30, LV_TEXT_ALIGN_CENTER, "");
    lv_obj_set_width(lblChartReg, LV_SIZE_CONTENT);                      // semi-transparent rounded capsule behind the abbreviation
    lv_obj_set_style_bg_color(lblChartReg, lv_color_hex(COL_CAP_BG), 0);
    lv_obj_set_style_bg_opa(lblChartReg, LV_OPA_60, 0);
    lv_obj_set_style_radius(lblChartReg, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(lblChartReg, 3, 0);
    lv_obj_set_style_pad_ver(lblChartReg, 0, 0);
    lblChartNone = mkLabel(FONT_SMALL, COL_BLUE_CAPTION, MID_X, 20, MID_W, LV_TEXT_ALIGN_CENTER, "");
    lv_label_set_long_mode(lblChartNone, LV_LABEL_LONG_WRAP);
}

static void applyView()
{
    for (int i = 0; i < nNormal; i++) setHidden(normalObjs[i], diagMode);
    for (int i = 0; i < nDiag;   i++) setHidden(diagObjs[i],   !diagMode);
    if (diagMode) setHidden(lblAlert, true);
    alertShown = (const char *)1;                    // forces updateAlert() to redraw
    midCovered = false;
    applyTopMid();

    lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(diagMode ? COL_ORANGE_SCREEN : COL_SCREEN_BG), 0);
    lv_obj_set_style_bg_color(capsule, lv_color_hex(diagMode ? COL_ORANGE_BG : COL_CAP_BG), 0);
    lv_obj_set_style_border_color(capsule, lv_color_hex(diagMode ? COL_ORANGE_BORDER : COL_CAP_BORDER), 0);
    lv_obj_set_style_bg_color(sepA, lv_color_hex(diagMode ? COL_ORANGE_LINE : COL_CAP_LINE), 0);
    lv_obj_set_style_bg_color(sepB, lv_color_hex(diagMode ? COL_ORANGE_LINE : COL_CAP_LINE), 0);
    if (radioImg) setHidden(radioImg, diagMode || !radioData);      // (null while the UI is still being built)
    const uint32_t cap = diagMode ? COL_ORANGE_CAPTION : COL_CLOCK_CAPTION;
    lv_obj_set_style_text_color(lblTimeCap,  lv_color_hex(cap), 0);
    lv_obj_set_style_text_color(lblTimeCap2, lv_color_hex(cap), 0);

    const lv_coord_t rowY = diagMode ? 64 : 90;      // the clock: lower in the normal view, higher in the diagnostic mode
    lv_obj_set_y(timeRow, rowY);
    lv_obj_set_y(lblTime, rowY);
    lv_obj_set_y(sanBox,  rowY + 8);
    lv_obj_set_y(lblTimeCap,  diagMode ? 120 : 144);
    lv_obj_set_y(lblTimeCap2, diagMode ? 120 : 144);
    lv_obj_set_y(lblAmPm,  diagMode ? 120 : 144);
    lv_obj_set_y(lblAmPm2, diagMode ? 120 : 144);
    lv_obj_set_y(sepA, diagMode ? 62  : ZONE_STATS_Y1);
    lv_obj_set_y(sepB, diagMode ? 140 : SEP_B_Y);
    maximApply();                                     // the page of the bottom field
    lv_obj_invalidate(lv_scr_act());
}

static void applyClockMode(bool valid);           // defined below

static char diagDriftTxt[12] = "";
static char diagAdjTxt[12]   = "";

static void setDiag(bool on)
{
    diagMode = on;
    diagDriftTxt[0] = diagAdjTxt[0] = '\0';          // force a redraw of the values
    applyView();
}

static void buildUi()
{
    lv_obj_set_style_bg_color(lv_scr_act(), lv_color_hex(COL_SCREEN_BG), 0);
    lv_obj_set_style_bg_opa(lv_scr_act(), LV_OPA_COVER, 0);
    lv_obj_clear_flag(lv_scr_act(), LV_OBJ_FLAG_SCROLLABLE);

    // The capsule along the edges of the screen
    capsule = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(capsule);
    lv_obj_set_size(capsule, UI_W - 2 * CAP_MARGIN, UI_H - 2 * CAP_MARGIN);
    lv_obj_set_pos(capsule, CAP_MARGIN, CAP_MARGIN);
    lv_obj_set_style_radius(capsule, CAP_RADIUS, 0);
    lv_obj_set_style_bg_opa(capsule, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(capsule, lv_color_hex(COL_CAP_BG), 0);
    lv_obj_set_style_border_width(capsule, 2, 0);
    lv_obj_set_style_border_color(capsule, lv_color_hex(COL_CAP_BORDER), 0);
    lv_obj_set_style_border_opa(capsule, LV_OPA_COVER, 0);
    lv_obj_clear_flag(capsule, LV_OBJ_FLAG_SCROLLABLE);

    sepA = mkSep();
    sepB = mkSep();
    static lv_img_dsc_t radioDsc;                                    // the radio tower under the line, below the K index
    radioDsc.header.cf = LV_IMG_CF_ALPHA_8BIT;
    radioDsc.header.always_zero = 0;
    radioDsc.header.w = SC_RADIO_W;
    radioDsc.header.h = SC_RADIO_H;
    radioDsc.data_size = sizeof(sc_radio_map);
    radioDsc.data = sc_radio_map;
    radioImg = lv_img_create(lv_scr_act());
    lv_img_set_src(radioImg, &radioDsc);
    lv_obj_set_pos(radioImg, STATS_X0-4, ZONE_STATS_Y1 + 8);
    lv_obj_clear_flag(radioImg, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_img_recolor(radioImg, lv_color_hex(0x4A6A8F), 0);
    lv_obj_set_style_img_recolor_opa(radioImg, LV_OPA_COVER, 0);
    lv_obj_add_flag(radioImg, LV_OBJ_FLAG_HIDDEN);                  // shown when there are data
    bootStep("ui: capsule");

    // ---- top row: LUF - MUF  MHz ----
    const lv_coord_t R = UI_W - SIDE_MARGIN;                       // right edge of the content
    // the captions keep their baseline: the larger font grows upwards
    const lv_coord_t capY = 12 - ((FONT_LUFCAP->line_height - FONT_LUFCAP->base_line) - (FONT_CAPTION->line_height - FONT_CAPTION->base_line));
    lblLufCap = inNormal(mkLabel(FONT_LUFCAP, COL_BLUE_CAPTION, SIDE_MARGIN, capY, 40, LV_TEXT_ALIGN_LEFT, "LUF"));
    lblLuf    = inNormal(mkLabel(FONT_VALUE,  COL_VALUE,        SIDE_MARGIN - READING_X_ADJ, 22, 80, LV_TEXT_ALIGN_LEFT, "--"));
    lblMufCap = inNormal(mkLabel(FONT_LUFCAP, COL_BLUE_CAPTION, R - 40, capY, 40, LV_TEXT_ALIGN_LEFT, "MUF"));
    lblMuf    = inNormal(mkLabel(FONT_VALUE,  COL_VALUE,        R - 80 - READING_X_ADJ - MUF_X_ADJ, 22, 80, LV_TEXT_ALIGN_RIGHT, "--"));
    lblUnit   = inNormal(mkLabel(FONT_MHZ, COL_UNIT, SIDE_MARGIN, 14, 30, LV_TEXT_ALIGN_LEFT, "MHz"));   // small amber "MHz" right behind the caption
    lblUnit2  = inNormal(mkLabel(FONT_MHZ, COL_UNIT, R - 40, 14, 30, LV_TEXT_ALIGN_LEFT, "MHz"));
    placeCaption(lblLufCap, lblUnit,  lblLuf, false);
    placeCaption(lblMufCap, lblUnit2, lblMuf, true, -MUF_X_ADJ - 2);
    bootStep("ui: top row");
    buildTopMid();
    bootStep("ui: top middle");
    // an alert blinks over the middle field, on the baseline of the LUF / MUF readings
    const lv_coord_t unitY = 22 + (FONT_VALUE->line_height - FONT_VALUE->base_line) - 2 - (FONT_UNIT->line_height - FONT_UNIT->base_line);
    lblAlert  = mkLabel(FONT_UNIT, ALERT_COLOR, UI_W / 2 - 62, unitY, 124, LV_TEXT_ALIGN_CENTER, "");
    lv_obj_add_flag(lblAlert, LV_OBJ_FLAG_HIDDEN);

    // ---- second row: K  SFI  SN  B  X-ray (caption and value on one line, same font as the band below) ----
    statsRow = inNormal(lv_obj_create(lv_scr_act()));
    lv_obj_remove_style_all(statsRow);
    lv_obj_set_size(statsRow, STATS_X1 - STATS_X0, 24);
    lv_obj_set_pos(statsRow, STATS_X0, 62);
    lv_obj_clear_flag(statsRow, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(statsRow, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(statsRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(statsRow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    mkStat(statsRow, "K",   &lblKCap,   &lblK);
    mkStat(statsRow, "SFI", &lblSfiCap, &lblSfi);
    mkStat(statsRow, "SN",  &lblSnCap,  &lblSn);
    mkStat(statsRow, "B",   &lblBCap,   &lblB);
    mkStat(statsRow, "X",   &lblXrCap,  &lblXr);
    statsApplyMode();

    bootStep("ui: stats row");

    // ---- clock ----
    lblTime = mkLabel(FONT_CLOCK, COL_VALUE, X_CLOCK_POS, 90, 300, LV_TEXT_ALIGN_CENTER, "--:--:--");   // shown until the RTC is set
    // normal digits: HH : MM : SS as separate labels in a row, so the gaps around the colons can be wider
    timeRow = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(timeRow);
    lv_obj_set_size(timeRow, 300, 56);
    lv_obj_set_pos(timeRow, X_CLOCK_POS, 90);
    lv_obj_clear_flag(timeRow, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(timeRow, LV_OBJ_FLAG_CLICKABLE);
    lblHH = lv_label_create(timeRow);
    lblC1 = lv_label_create(timeRow);
    lblMM = lv_label_create(timeRow);
    lblC2 = lv_label_create(timeRow);
    lblSS = lv_label_create(timeRow);
    lv_obj_t *parts[5] = { lblHH, lblC1, lblMM, lblC2, lblSS };
    const char *txt[5] = { "00", ":", "00", ":", "00" };
    for (int i = 0; i < 5; i++) {
        lv_obj_set_style_text_font(parts[i], FONT_CLOCK, 0);
        lv_obj_set_style_text_color(parts[i], lv_color_hex(COL_VALUE), 0);
        lv_label_set_text(parts[i], txt[i]);
    }
    {   // Seconds label gets a fixed width (widest digit x 2): the row is re-centered only when the minute changes
        lv_coord_t wMax = 0;
        for (char ch = '0'; ch <= '9'; ch++) {
            char one[2] = { ch, 0 };
            lv_point_t sz;
            lv_txt_get_size(&sz, one, FONT_CLOCK, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            if (sz.x > wMax) wMax = sz.x;
        }
        lv_obj_set_style_text_letter_space(lblSS, 0, 0);
        lv_label_set_long_mode(lblSS, LV_LABEL_LONG_CLIP);   // never wrap
        lv_obj_set_width(lblSS, 2 * wMax);                   // the two digits are as wide as the widest digit pair (tabular)
        lv_obj_set_style_text_align(lblSS, LV_TEXT_ALIGN_LEFT, 0);
    }
    lv_obj_add_flag(timeRow, LV_OBJ_FLAG_HIDDEN);

    sanBox = lv_obj_create(lv_scr_act());            // SAN digits: same place as the normal digits
    lv_obj_remove_style_all(sanBox);
    lv_obj_set_size(sanBox, 300, SAN_H);
    lv_obj_set_pos(sanBox, X_CLOCK_POS, 90 + 8);
    lv_obj_clear_flag(sanBox, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(sanBox, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(sanBox, sanDrawCb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_flag(sanBox, LV_OBJ_FLAG_HIDDEN);

    lblTimeCap = mkBold(FONT_SMALL, COL_CLOCK_CAPTION, UI_W / 2 - 80, 144, 160, LV_TEXT_ALIGN_CENTER, "RTC UTC", &lblTimeCap2);
    lblAmPm = mkBold(FONT_SMALL, COL_UNIT, 50, 144, 40, LV_TEXT_ALIGN_CENTER, "AM", &lblAmPm2);   // small amber AM / PM under the hours
    setHidden(lblAmPm, true); setHidden(lblAmPm2, true);

    bootStep("ui: clock");
    // ---- bottom bar: NCDXF band + beacon transmitting now ----
    lblBand   = inNormal(mkBold(FONT_STAT, COL_VALUE, SIDE_MARGIN - 6, 180, 110, LV_TEXT_ALIGN_LEFT, bandName[bandIdx], &lblBand2));
    inNormal(lblBand2);
    lblBeacon = inNormal(mkLabel(FONT_VALUE, COL_OK, R - 145, 174, 150, LV_TEXT_ALIGN_RIGHT, "--"));
    lblFreq   = inNormal(mkLabel(FONT_SMALL, COL_BLUE_CAPTION, SIDE_MARGIN - 6, 210, 90, LV_TEXT_ALIGN_LEFT, bandFreq[bandIdx]));
    lblQth    = inNormal(mkLabel(FONT_SMALL, COL_VALUE, R - 165, 210, 170, LV_TEXT_ALIGN_RIGHT, ""));
    // small icons just above the separator line, flush with its ends (the line runs from x = 22 to UI_W - 22):
    // gear (settings) at the left end, "?" (About) at the right end
    inNormal(mkLabel(FONT_SMALL, COL_BLUE_CAPTION, 22, 150, 20, LV_TEXT_ALIGN_LEFT, LV_SYMBOL_SETTINGS));
    lblNetStat = inNormal(mkLabel(FONT_TINY, COL_UNIT, 40, 157, 230, LV_TEXT_ALIGN_LEFT, ""));     // LOADING... / OK / errors, orange like "MHz"
    lv_label_set_long_mode(lblNetStat, LV_LABEL_LONG_CLIP);
    inNormal(mkLabel(FONT_SMALL, COL_BLUE_CAPTION, UI_W - 22 - 20, 150, 20, LV_TEXT_ALIGN_RIGHT, "?"));
    lblMaxim  = mkLabel(FONT_MAXIM, COL_MAXIM, STORM_CARD_X + 4, STORM_CARD_Y, STORM_CARD_W - 8, LV_TEXT_ALIGN_CENTER, "");   // not in the normal list: shown on page 1
    lv_label_set_long_mode(lblMaxim, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(lblMaxim, MAXIM_LINE_SPACE, 0);
    lv_obj_set_height(lblMaxim, FONT_MAXIM->line_height);
    lv_obj_add_flag(lblMaxim, LV_OBJ_FLAG_HIDDEN);
    lblMaximS = mkLabel(FONT_MAXIM_S, COL_MAXIM, 24, MAXIM_S_Y, 272, LV_TEXT_ALIGN_CENTER, "");      // the combined view
    lv_label_set_long_mode(lblMaximS, LV_LABEL_LONG_WRAP);
    lv_obj_set_height(lblMaximS, 2 * FONT_MAXIM_S->line_height);
    lv_obj_add_flag(lblMaximS, LV_OBJ_FLAG_HIDDEN);
    lblDxc = mkLabel(FONT_SMALL, 0xFFFFFF, STORM_CARD_X + 4, STORM_CARD_Y, STORM_CARD_W - 8, LV_TEXT_ALIGN_LEFT, "");   // DX cluster page: messages
    lblDxQ = mkLabel(FONT_SMALL, COL_BLUE_CAPTION, 26,  STORM_CARD_Y, 56, LV_TEXT_ALIGN_LEFT, "");    // QRG (blue)
    lblDxC = mkLabel(FONT_SMALL, 0xFFFFFF,         86,  STORM_CARD_Y, 84, LV_TEXT_ALIGN_LEFT, "");    // callsign (white)
    lv_label_set_recolor(lblDxC, true);                                                                // a blinking callsign: "#RRGGBB call#"
    lblDxM = mkLabel(FONT_SMALL, COL_MAXIM,        172, STORM_CARD_Y, 32, LV_TEXT_ALIGN_LEFT, "");    // mode (yellow)
    lblDxK = mkLabel(FONT_SMALL, COL_HIGH,         206, STORM_CARD_Y, 92, LV_TEXT_ALIGN_LEFT, "");    // country (orange, cut off at the edge)
    lblDxP = mkLabel(FONT_SMALL, COL_BLUE_CAPTION, UI_W - 22 - 20 - 20 - 22 - 20, 150, 36, LV_TEXT_ALIGN_RIGHT, "1/1");    // page number (blue, the font of the QRG), left of the WiFi mark
    lv_obj_t *dxl[6] = { lblDxc, lblDxQ, lblDxC, lblDxM, lblDxK, lblDxP };
    for (lv_obj_t *o : dxl) {
        lv_label_set_long_mode(o, LV_LABEL_LONG_CLIP);
        lv_obj_set_height(o, STORM_CARD_H);
        lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    }
    lblWifi = inNormal(mkLabel(FONT_SMALL, COL_UNIT, UI_W - 22 - 20 - 20, 150, 18, LV_TEXT_ALIGN_RIGHT, ""));

    bootStep("ui: bottom bar");
    // ---- diagnostic mode (dark orange) ----
    lblDiagTag   = inDiag(mkLabel(FONT_UNIT,  COL_ORANGE_CAPTION, SIDE_MARGIN - 6, 18, 60, LV_TEXT_ALIGN_LEFT, "DIAG"));
    lblStormInfo = inDiag(mkLabel(FONT_UNIT,  COL_VALUE, R - 190, 14, 190, LV_TEXT_ALIGN_RIGHT, "C=--J LI=--"));   // CAPE / LI of the centre cell
    lblTemp      = inDiag(mkLabel(FONT_STAT,  COL_VALUE, R - 190, 34, 190, LV_TEXT_ALIGN_RIGHT, "TEMP=--.-C"));    // chip temperature
    lblDriftCap  = inDiag(mkLabel(FONT_CAPTION, COL_ORANGE_CAPTION, SIDE_MARGIN - 6, 148, 130, LV_TEXT_ALIGN_LEFT, "DRIFT ms/day"));
    lblDrift     = inDiag(mkLabel(FONT_VALUE, COL_VALUE, SIDE_MARGIN - 6, 160, 130, LV_TEXT_ALIGN_LEFT, "--"));
    lblAdjCap    = inDiag(mkLabel(FONT_CAPTION, COL_ORANGE_CAPTION, 176, 148, 100, LV_TEXT_ALIGN_LEFT, "ADJ ms/10m"));
    lblAdj       = inDiag(mkLabel(FONT_VALUE, COL_VALUE, 176, 160, 100, LV_TEXT_ALIGN_LEFT, "--"));
    lblHint      = inDiag(mkLabel(FONT_CAPTION, COL_ORANGE_CAPTION, SIDE_MARGIN - 6, 206, 150, LV_TEXT_ALIGN_LEFT, "long press top right: exit"));
    lblBright    = inDiag(mkLabel(FONT_SMALL, COL_ORANGE_CAPTION, R - 100, 190, 100, LV_TEXT_ALIGN_RIGHT, "Brightness 100%"));   // the set brightness
    lblNight     = inDiag(mkLabel(FONT_SMALL, COL_ORANGE_CAPTION, R - 100, 204, 100, LV_TEXT_ALIGN_RIGHT, "Night off"));         // the night reduction
    for (int i = 0; i < nDiag; i++) lv_obj_add_flag(diagObjs[i], LV_OBJ_FLAG_HIDDEN);

    bootStep("ui: diag");
    // ---- storm warning (covers the bottom NCDXF field, hidden most of the time) ----
    cardStorm = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(cardStorm);
    lv_obj_set_size(cardStorm, STORM_CARD_W, STORM_CARD_H);   // hides the band, the beacon call, its frequency and QTH
    lv_obj_set_pos(cardStorm, STORM_CARD_X, STORM_CARD_Y);
    lv_obj_set_style_radius(cardStorm, 12, 0);
    lv_obj_set_style_bg_opa(cardStorm, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(cardStorm, lv_color_hex(COL_CAP_BG), 0);
    lv_obj_clear_flag(cardStorm, LV_OBJ_FLAG_SCROLLABLE);
    lblStorm = lv_label_create(cardStorm);
    lv_obj_set_style_text_font(lblStorm, FONT_CLOCK, 0);
    lv_obj_set_style_text_letter_space(lblStorm, STORM_LETTER_SPACE, 0);
    lv_obj_set_width(lblStorm, STORM_CARD_W - 8);                      // fixed width: no resize artifacts
    lv_label_set_long_mode(lblStorm, LV_LABEL_LONG_CLIP);
    lv_obj_set_style_text_align(lblStorm, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_add_flag(cardStorm, LV_OBJ_FLAG_HIDDEN);

    applyView();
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

// Values that are "high" are drawn bright orange, all the others white.
// K >= 5 (a geomagnetic storm)
static bool kHigh(int k) { return k > 4; }
// Bz <= -5 nT (southward field: storm likely)
static bool bzHigh(float bz) { return !isnan(bz) && bz <= -5.0f; }
// X-ray class C, M or X
static bool xrayHigh(const char *cls)
{
    return cls != nullptr && (cls[0] == 'C' || cls[0] == 'c' || cls[0] == 'M' || cls[0] == 'm' || cls[0] == 'X' || cls[0] == 'x');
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

// SFI is high when it reaches the current limit
static bool sfiHigh(int sfi, int month)
{
    return sfi > 0 && sfi >= sfiLimitNow(month);
}

// Sunspot number limit derived from the SFI limit by inverting the usual relation
//   SFI ~ 63.7 + 0.728 * SN + 0.00089 * SN^2
static int snLimitNow(int month)
{
    const float c    = 63.7f - (float)sfiLimitNow(month);
    const float disc = 0.728f * 0.728f - 4.0f * 0.00089f * c;
    if (disc <= 0.0f) return 0;
    const float sn = (-0.728f + sqrtf(disc)) / (2.0f * 0.00089f);
    return (sn < 0.0f) ? 0 : (int)(sn + 0.5f);
}

// Text of the alert to show now (nullptr: none, or the "off" half of the blink). Several alerts take turns,
// one blink period (on + off) each; an aurora replaces "E sporadic !".
static const char *alertTextNow(uint8_t flags, uint32_t ms)
{
    const char *list[2];
    int n = 0;
    if (flags & ALERT_XX)       list[n++] = ALERT_TEXT_XX;
    else if (flags & ALERT_XR)  list[n++] = ALERT_TEXT_XR;
    if (flags & ALERT_AU)       list[n++] = ALERT_TEXT_AU;
    else if (flags & ALERT_AUH) list[n++] = ALERT_TEXT_AUH;
    else if (flags & ALERT_ES)  list[n++] = ALERT_TEXT_ES;
    if (n == 0) return nullptr;
    const char *t = list[(ms / (2UL * ALERT_BLINK_MS)) % n];
    return ((ms / ALERT_BLINK_MS) % 2 == 0) ? t : nullptr;
}

// ---- Demo mode ---------------------------------------------------------------------------------
// Hold the K / SFI / SN / B / X-ray row for DEMO_PRESS_MS to start a demonstration of all the warnings:
//   1. the five alerts blink twice each (10 blinks of 2 s on / 2 s off)
//   2. the RGB LED blinks blue and the storm texts appear in the bottom field for 4 s each: "APR. STORM N!" (yellow), then "STORM !" (white on dark red)
//   3. the diagnostic mode for DEMO_DIAG_MS
//   4. the normal view; the demo ends.
// Nothing is downloaded or changed by the demo; it only drives the display and the LED.
#define DEMO_PRESS_MS   5000
#define DEMO_ALERT_MS   (10UL * 2UL * ALERT_BLINK_MS)  // 10 blinks (5 alerts, twice each)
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
    static const char *const list[5] = { ALERT_TEXT_ES, ALERT_TEXT_AU, ALERT_TEXT_AUH, ALERT_TEXT_XR, ALERT_TEXT_XX };
    if (demoPhaseOf(t) != 0) return nullptr;
    return ((t / ALERT_BLINK_MS) % 2 == 0) ? list[(t / (2UL * ALERT_BLINK_MS)) % 5] : nullptr;
}

static bool demoStormPhase() { return demoActive && demoPhaseOf(demoTime()) == 1; }

// Storm text of the demo (nullptr: none right now); the colour goes to *color
static const char *demoStormText(uint32_t *color)
{
    if (!demoStormPhase()) return nullptr;
    const uint32_t tb = demoTime() - DEMO_ALERT_MS;
    if (tb < STORM_TEXT_SHOW_MS)                       { *color = STORM_COL_APPROACH; return "APR. STORM N!"; }
    if (tb >= 6000 && tb < 6000 + STORM_TEXT_SHOW_MS)  { *color = STORM_COL_SEVERE;   return "STORM !"; }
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
        demoActive = false;
        Serial.println("[DEMO] end");
    }
}

// The blinking alert, drawn in place of "MHz" (not in the diagnostic mode)
static void updateAlert()
{
    const char *want = diagMode ? nullptr : (demoActive ? demoAlertText(demoTime()) : alertTextNow(alertFlags, millis()));
    if (want == alertShown) return;
    alertShown = want;
    if (want != nullptr) lv_label_set_text(lblAlert, want);
    setHidden(lblAlert, want == nullptr);
    midCovered = (want != nullptr);                      // the alert covers the middle field while it is on
    applyTopMid();
}

// Sets the text and the colour of one value in the indices row: white, or bright orange (K, B, X-ray) / green (SFI, SN) when high
static void statsApplyMode()                         // hidden groups drop out of the flex row, the rest is spread over the whole row again
{
    if (!lblSnCap || !lblBCap || !statsRow) return;
    setHidden(lv_obj_get_parent(lblSnCap), (statMode & 1) != 0);
    setHidden(lv_obj_get_parent(lblBCap),  (statMode & 2) != 0);
    const lv_coord_t inset = (statMode == 3) ? 15 : 0;               // only 3 indicators (K, SFI, X): the row starts and ends 15 px further from the edge
    lv_obj_set_x(statsRow, STATS_X0 + inset);
    lv_obj_set_width(statsRow, STATS_X1 - STATS_X0 - 2 * inset);
    lv_obj_invalidate(statsRow);
}

// A propagation figure 0 (bad) .. 1 (excellent) from the SFI (against the "very good" limit of the 11-year cycle), the K index and the X-ray class.
// The SFI and K weigh 55 : 45; a flare lowers the figure (C x 0.9, M x 0.6, X x 0.3). false = no data.
static bool propScore(int k, int sfi, const char *xr, int month, float *out)
{
    float sc = 0, w = 0;
    if (sfi > 0) {
        const float lim = (float)sfiLimitNow(month), lo = 70.0f;
        float n = (lim > lo + 5.0f) ? ((float)sfi - lo) / (lim - lo) : (sfi >= lim ? 1.0f : 0.0f);
        n = n < 0 ? 0 : n > 1 ? 1 : n;
        sc += 0.55f * n; w += 0.55f;
    }
    if (k >= 0) {
        float n = 1.0f - ((float)k - 1.0f) / 4.0f;                    // K 0..1 = 1, K 5 and more = 0
        n = n < 0 ? 0 : n > 1 ? 1 : n;
        sc += 0.45f * n; w += 0.45f;
    }
    if (w <= 0) return false;
    sc /= w;
    if (xr && xr[0]) {
        const char c = (char)toupper((unsigned char)xr[0]);
        sc *= (c == 'X') ? 0.3f : (c == 'M') ? 0.6f : (c == 'C') ? 0.9f : 1.0f;
    }
    *out = sc;
    return true;
}

// red (bad) - yellow (medium) - green (excellent), blended smoothly
static uint32_t propColor(float s)
{
    const int c0[3] = { 0xE0, 0x30, 0x30 }, c1[3] = { 0xFF, 0xD2, 0x00 }, c2[3] = { 0x30, 0xC0, 0x50 };
    const int *a = (s < 0.5f) ? c0 : c1, *b = (s < 0.5f) ? c1 : c2;
    const float u = (s < 0.5f) ? s / 0.5f : (s - 0.5f) / 0.5f;
    int r = a[0] + (int)((b[0] - a[0]) * u + 0.5f), g = a[1] + (int)((b[1] - a[1]) * u + 0.5f), bl = a[2] + (int)((b[2] - a[2]) * u + 0.5f);
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)bl;
}

// The class of the propagation figure (steps of 0.1): 0 .. 0.1 Abysmal, ... above 0.9 Excellent
static const char *propClass(float s)
{
    static const char *const cls[10] = { "Abysmal", "Very bad", "Bad", "Poor", "Fair", "Good", "Very good", "Great", "Superb", "Excellent" };
    int i = (s <= 0.1f) ? 0 : (int)ceilf(s * 10.0f - 0.0001f) - 1;
    return cls[i < 0 ? 0 : i > 9 ? 9 : i];
}

// A tap on the radio tower: "PROPAGATION:" (yellow) and the class (white) replace it for 3 s
static void propTextShow()
{
    if (!lblProp) {
        lblProp = lv_label_create(lv_scr_act());
        lv_obj_set_style_text_font(lblProp, FONT_SMALL, 0);               // the size of the country in the DX spots
        lv_obj_set_style_text_color(lblProp, lv_color_hex(COL_VALUE), 0);
        lv_label_set_recolor(lblProp, true);
        lv_obj_set_style_bg_opa(lblProp, LV_OPA_COVER, 0);                // on the colour of the capsule: it covers the digits behind it
        lv_obj_set_style_bg_color(lblProp, lv_color_hex(COL_CAP_BG), 0);
        lv_obj_set_style_pad_hor(lblProp, 6, 0);
        lv_obj_set_style_pad_ver(lblProp, 3, 0);
        lv_obj_set_style_radius(lblProp, 6, 0);                          // a capsule with slightly rounded corners
        lv_obj_set_style_border_width(lblProp, 1, 0);
        lv_obj_set_style_border_color(lblProp, lv_color_hex(COL_CAP_LINE), 0);
        lv_obj_clear_flag(lblProp, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_pos(lblProp, STATS_X0 - 2, ZONE_STATS_Y1 + 2);
    }
    char t[64];
    snprintf(t, sizeof(t), "#FFC857 PROPAGATION:#\n%s", propClass(radioScore));
    lv_label_set_text(lblProp, t);
    lv_obj_clear_flag(lblProp, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(radioImg, LV_OBJ_FLAG_HIDDEN);
    radioTextUntil = millis() + 3000UL;
    if (radioTextUntil == 0) radioTextUntil = 1;
}

static void propTextTick()
{
    if (radioTextUntil == 0 || (int32_t)(millis() - radioTextUntil) < 0) return;
    radioTextUntil = 0;
    if (lblProp) lv_obj_add_flag(lblProp, LV_OBJ_FLAG_HIDDEN);
    if (radioImg) setHidden(radioImg, diagMode || !radioData);
}

static void propLineUpdate(int k, int sfi, const char *xr, int month)
{
    float sc;
    radioData = propScore(k, sfi, xr, month, &sc);                  // no data: the tower is not shown at all
    if (radioData) radioScore = sc;
    if (radioImg) {
        if (radioData) lv_obj_set_style_img_recolor(radioImg, lv_color_hex(propColor(sc)), 0);
        setHidden(radioImg, diagMode || !radioData);
    }
}

static void setStat(lv_obj_t *lbl, const char *text, bool high, uint32_t highCol = COL_HIGH)
{
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_color(lbl, lv_color_hex(high ? highCol : COL_VALUE), 0);
}

static void showSolarData(float lufMHz, float mufMHz, int k, int sfiValue, int ssn, float bz, const char *xray,
                          bool backupStation, int month, bool lufStar, bool mufStar)
{
    char buf[12];

    fmtFreq(buf, sizeof(buf), lufMHz, 1);
    lv_label_set_text(lblLuf, buf);
    lv_label_set_text(lblLufCap, lufStar ? "*LUF" : "LUF");        // "*" = estimated without foE
    lv_label_set_text(lblMufCap, mufStar ? "*MUF" : "MUF");        // "*" = estimated without any ionosonde (MUF(3000) at the QTH)

    fmtFreq(buf, sizeof(buf), mufMHz, 0);                          // the MUF is shown as a whole number
    lv_label_set_text(lblMuf, buf);
    lv_label_set_text(lblUnit,  backupStation ? "*MHz" : "MHz");   // "*" = data from the backup station
    lv_label_set_text(lblUnit2, backupStation ? "*MHz" : "MHz");
    placeCaption(lblLufCap, lblUnit,  lblLuf, false);
    placeCaption(lblMufCap, lblUnit2, lblMuf, true, -MUF_X_ADJ - 2);
    topLuf = lufMHz;
    topMuf = mufMHz;
    bandColorsUpdate();

    char vb[12];
    if (k >= 0) snprintf(vb, sizeof(vb), "%d", k); else snprintf(vb, sizeof(vb), "--");
    setStat(lblK, vb, kHigh(k));

    if (sfiValue > 0) snprintf(vb, sizeof(vb), "%d", sfiValue); else snprintf(vb, sizeof(vb), "--");
    setStat(lblSfi, vb, sfiHigh(sfiValue, month), COL_OK);               // green: excellent propagation (above the limit of the 11-year cycle)

    if (ssn >= 0) snprintf(vb, sizeof(vb), "%d", ssn); else snprintf(vb, sizeof(vb), "--");
    setStat(lblSn, vb, ssn >= 0 && ssn >= snLimitNow(month), COL_OK);

    if (!isnan(bz)) snprintf(vb, sizeof(vb), "%.1f", bz); else snprintf(vb, sizeof(vb), "--");
    setStat(lblB, vb, bzHigh(bz));

    // X-ray class: with an X-class flare only the reading is shown, without the "X" caption
    const bool haveXr = (xray != nullptr && xray[0] != '\0');
    char xrShown[8] = "--";                                        // the class as a whole number: "B2.5" is shown as "B2"
    if (haveXr) {
        snprintf(xrShown, sizeof(xrShown), "%s", xray);
        char *dot = strchr(xrShown, '.');
        if (dot) *dot = '\0';
    }
    setStat(lblXr, xrShown, haveXr && xrayHigh(xray));
    setHidden(lblXrCap, haveXr && (xray[0] == 'X' || xray[0] == 'x'));
    propLineUpdate(k, sfiValue, haveXr ? xray : "", month);          // the thin lines of the clock: the propagation figure
}

// Takes freshly downloaded data (or notices that it got stale), computes LUF and refreshes the solar values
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
    // Tap on LUF with foE available: show the foE-less LUF (with "*") for LUF_ALT_MS
    if (lufAltActive && (int32_t)(lufAltUntilMs - nowMs) <= 0) lufAltActive = false;
    const bool altActive = lufAltActive && ionoOk && haveFoe;
    const bool lufStar = (ionoOk && (!haveFoe || altActive)) || (!ionoOk && timeIsValid(time(nullptr)));   // "*LUF": computed without foE (changes with time)
    const time_t nowT  = time(nullptr);
    // no (fresh) ionosonde data: LUF and MUF are estimated for the QTH ("*LUF", "*MUF"); they change with the time of day
    const bool estOk = !ionoOk && timeIsValid(nowT);
    const long minuteKey = (lufStar || estOk) ? (long)(nowT / 60) : 0;

    static int  lastState  = -1;
    static long lastMinute = -1;
    const int state = (ionoOk ? 2 : 0) + (idxOk ? 1 : 0) + 4 * month + ((lufStar || estOk) ? 64 : 0) + 1000 * sfiLimitNow(month) + (altActive ? 100000 : 0);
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
    } else if (estOk) {
        const float sfiE = idxOk ? (float)d.sfi : NAN;
        muf = mufAnyModel(qthLat, qthLong, sfiE, nowT);
        luf = lufWithoutFoe(qthLat, qthLong, idxOk ? d.sfi : -1, idxOk ? d.k : -1, NAN, muf, nowT);
    }
    showSolarData(luf, muf, idxOk ? d.k : -1, idxOk ? d.sfi : -1, idxOk ? d.ssn : -1, idxOk ? d.bz : NAN, idxOk ? d.xray : "",
                  ionoOk && d.fallback, month, lufStar, !ionoOk && estOk && !isnan(muf));
}

// Diagnostic mode: daily drift [ms/day], the last correction passed to adjtime() [ms per 10 min],
// chip temperature, CAPE / lifted index of the storm check, brightness
static void updateDiag()
{
    if (!diagMode) return;
    char a[12], b[12];
    snprintf(a, sizeof(a), "%.0f", driftAv);
    snprintf(b, sizeof(b), "%d", lastAdjMs);
    if (strcmp(a, diagDriftTxt) != 0) { strcpy(diagDriftTxt, a); lv_label_set_text(lblDrift, a); }
    if (strcmp(b, diagAdjTxt)   != 0) { strcpy(diagAdjTxt, b);   lv_label_set_text(lblAdj, b); }

    static uint32_t lastTempMs = 0;                  // chip temperature, read once a second
    static char     tempTxt[16] = "";
    static int      lastBright = -1;
    const uint32_t  nowMs = millis();
    if (lastBright != backlightLevel) {
        lastBright = backlightLevel;
        char br[20];
        snprintf(br, sizeof(br), "Brightness %d%%", (backlightLevel * 100 + 127) / 255);
        lv_label_set_text(lblBright, br);
    }
    {
        char nt[24];                                 // the night reduction: -20 % while the sun is below the horizon at the QTH (the applied value in brackets)
        if (backlightApplied == 0)  snprintf(nt, sizeof(nt), "Screen off");
        else if (nightDimOn)        snprintf(nt, sizeof(nt), "Night -20%% (%d%%)", (backlightApplied * 100 + 127) / 255);
        else                        snprintf(nt, sizeof(nt), "Night off");
        static char lastNt[24] = "";
        if (strcmp(nt, lastNt) != 0) { strcpy(lastNt, nt); lv_label_set_text(lblNight, nt); }
    }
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

// The normal digits HH : MM : SS (or HH : MM) are placed by hand, centred exactly on the screen middle (x = 160); done when the minute changes.
// The seconds have a fixed width, so the row does not move every second.
static void clockLayoutNormal(const char *hh, const char *mm)
{
    const int GAP = 9;                                       // extra space on both sides of every colon
    lv_coord_t wMax = 0;
    for (char ch = '0'; ch <= '9'; ch++) {
        char one[2] = { ch, 0 };
        lv_point_t sz;
        lv_txt_get_size(&sz, one, FONT_CLOCK, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (sz.x > wMax) wMax = sz.x;
    }
    lv_point_t sz;
    lv_txt_get_size(&sz, hh, FONT_CLOCK, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE); const lv_coord_t wH = sz.x;
    lv_txt_get_size(&sz, mm, FONT_CLOCK, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE); const lv_coord_t wM = sz.x;
    lv_txt_get_size(&sz, ":", FONT_CLOCK, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE); const lv_coord_t wC = sz.x;
    const lv_coord_t wS = 2 * wMax;
    const lv_coord_t total = wH + wC + wM + (showSec ? wC + wS + 4 * GAP : 2 * GAP);
    lv_coord_t x = 160 - total / 2 - lv_obj_get_x(timeRow);  // relative to timeRow
    const lv_coord_t y = (lv_obj_get_height(timeRow) - lv_font_get_line_height(FONT_CLOCK)) / 2;
    lv_obj_set_pos(lblHH, x, y); x += wH + GAP;
    clockHourEnd = lv_obj_get_x(timeRow) + x + wC / 2;       // the middle of the first colon: left of it = hours
    lv_obj_set_pos(lblC1, x, y); x += wC + GAP;
    lv_obj_set_pos(lblMM, x, y); x += wM + GAP;
    setHidden(lblC2, !showSec); setHidden(lblSS, !showSec);
    if (showSec) { lv_obj_set_pos(lblC2, x, y); x += wC + GAP; lv_obj_set_pos(lblSS, x, y); }
}

// Shows the right clock object: dashes (RTC not set), normal digits or SAN digits
static void applyClockMode(bool valid)
{
    const bool san    = useSan && valid;
    const bool normal = valid && !useSan;
    setHidden(lblTime, valid);
    setHidden(timeRow, !normal);
    setHidden(sanBox,  !san);
    if (san) lv_obj_invalidate(sanBox);
}

// Only reads and displays the system time (the RTC). Setting/correcting it is done elsewhere.
static void updateClock()
{
    static time_t lastKey = (time_t)-1;
    static bool   lastSan = false;
    static bool   lastLocal = false;
    static bool   lastSec2 = true;
    static bool   lastUS = false;
    static char   cHH[3] = "", cMM[3] = "", cSS[3] = "";
    const time_t now   = time(nullptr);
    const bool   valid = timeIsValid(now);
    const time_t key   = valid ? now : 0;
    if (key == lastKey && useSan == lastSan && useLocal == lastLocal && showSec == lastSec2 && dateUS == lastUS) return;    // refresh only once per second
    const bool secChanged = (showSec != lastSec2);
    lastSec2 = showSec;
    lastUS = dateUS;
    const bool modeChanged = (useSan != lastSan) || (lastKey == (time_t)-1) || ((key == 0) != (lastKey == 0));
    if (useLocal != lastLocal || lastKey == (time_t)-1) {
        setBoldText(lblTimeCap, lblTimeCap2, useLocal ? "RTC LOCAL" : "RTC UTC");
    }
    lastKey   = key;
    lastSan   = useSan;
    lastLocal = useLocal;

    if (!valid) {
        setHidden(lblAmPm, true); setHidden(lblAmPm2, true);
        lv_label_set_text(lblTime, "--:--:--");
        applyClockMode(false);
        return;
    }

    struct tm t;
    if (useLocal) localtime_r(&now, &t);                // local time zone (TZ_LOCAL_STRING)
    else          gmtime_r(&now, &t);                   // UTC
    if (dateUS) {                                       // the US date format goes with a 12-hour clock: 12 AM, 1 AM ... 12 PM, 1 PM ...
        const bool pm = t.tm_hour >= 12;
        t.tm_hour = t.tm_hour % 12; if (t.tm_hour == 0) t.tm_hour = 12;
        setBoldText(lblAmPm, lblAmPm2, pm ? "PM" : "AM");
        setHidden(lblAmPm, false); setHidden(lblAmPm2, false);
    } else {
        setHidden(lblAmPm, true); setHidden(lblAmPm2, true);
    }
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
        bool relayout = secChanged || modeChanged;
        if (strcmp(hh, cHH)) { strcpy(cHH, hh); lv_label_set_text(lblHH, hh); relayout = true; }
        if (strcmp(mm, cMM)) { strcpy(cMM, mm); lv_label_set_text(lblMM, mm); relayout = true; }
        if (strcmp(ss, cSS)) { strcpy(cSS, ss); lv_label_set_text(lblSS, ss); }
        if (relayout) clockLayoutNormal(hh, mm);
    }
    if (modeChanged) applyClockMode(true);
    const lv_coord_t amX = clockHourEnd - 44 - 20;                          // centred under the two hour digits (the same for both digit styles)
    lv_obj_set_x(lblAmPm,  amX);
    lv_obj_set_x(lblAmPm2, amX + 1);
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

    const char *cs  = "--";
    const char *qth = "";
    if (timeIsValid(now)) {
        struct tm t;
        gmtime_r(&now, &t);
        const int slot20 = (((t.tm_min * 60) + t.tm_sec) / 10) % 18;
        const int idx = (slot20 + 18 - bandOffset[bandIdx]) % 18;
        cs  = ncdxfBeacon[idx];
        qth = ncdxfQth[idx];
    }
    static char lastCs[12] = "";
    if (force || strcmp(lastCs, cs) != 0) {
        strncpy(lastCs, cs, sizeof(lastCs) - 1);
        lv_label_set_text(lblBeacon, cs);
        lv_label_set_text(lblQth, qth);
    }
}

static void bandStep(int dir)
{
    bandIdx = (bandIdx + dir + 5) % 5;
    setBoldText(lblBand, lblBand2, bandName[bandIdx]);
    lv_label_set_text(lblFreq, bandFreq[bandIdx]);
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

// ---- weather (from the storm check) and the 3 h pressure trend ----
static float    wxTemp = NAN;                   // [deg C]
static int      wxPress = 0;                    // sea-level pressure [hPa], integer
static int      wxWmo = -1;                     // WMO weather code
static uint32_t wxMs = 0;                       // millis() of the last answer
static bool     wxHave = false;
#define PRESS_HIST_N 20
static time_t   pressT[PRESS_HIST_N];           // pressure history: time and integer hPa
static int      pressV[PRESS_HIST_N];
static int      pressN = 0;

static void pressureAdd(time_t t, int hpa)
{
    int j = 0;                                   // forget what is older than ~3 h
    for (int i = 0; i < pressN; i++) if (t - pressT[i] <= 190 * 60) { pressT[j] = pressT[i]; pressV[j] = pressV[i]; j++; }
    pressN = j;
    if (pressN > 0 && t - pressT[pressN - 1] < 10 * 60) { pressV[pressN - 1] = hpa; return; }   // fast checks: one sample per 10 min
    if (pressN == PRESS_HIST_N) {
        for (int i = 1; i < PRESS_HIST_N; i++) { pressT[i - 1] = pressT[i]; pressV[i - 1] = pressV[i]; }
        pressN--;
    }
    pressT[pressN] = t;
    pressV[pressN] = hpa;
    pressN++;
}

// Trend over ~3 h: the mean of the 3 newest integer readings against the mean of the 3 oldest ones (integers, so that
// "no change" can happen). 1 = rising, 0 = steady, -1 = falling, 2 = not enough data yet.
static int pressureTrend()
{
    if (pressN < 4 || pressT[pressN - 1] - pressT[0] < 90 * 60) return 2;
    const int k = (pressN >= 6) ? 3 : pressN / 2;          // few samples (the hourly history after a start): two against two, so that the groups do not overlap
    int oldSum = 0, newSum = 0;
    for (int i = 0; i < k; i++) { oldSum += pressV[i]; newSum += pressV[pressN - 1 - i]; }
    const int oldAvg = (oldSum + k / 2) / k;
    const int newAvg = (newSum + k / 2) / k;
    const int d = newAvg - oldAvg;
    return (d >= 1) ? 1 : (d <= -1) ? -1 : 0;
}

// The hourly history read after a start or after a pause is merged with the samples that are already there:
// sorted by time, samples closer than 10 min are one (the later wins), what is older than ~3 h before the newest one is dropped
static void pressSeedApply()
{
    if (g_pressSeedN <= 0) return;
    time_t at[PRESS_HIST_N + PRESS_SEED_N]; int av[PRESS_HIST_N + PRESS_SEED_N], m = 0;
    portENTER_CRITICAL(&g_mux);
    for (int i = 0; i < g_pressSeedN && m < PRESS_HIST_N + PRESS_SEED_N; i++) { at[m] = g_pressSeedT[i]; av[m] = g_pressSeedV[i]; m++; }
    g_pressSeedN = 0;
    portEXIT_CRITICAL(&g_mux);
    for (int i = 0; i < pressN && m < PRESS_HIST_N + PRESS_SEED_N; i++) { at[m] = pressT[i]; av[m] = pressV[i]; m++; }
    if (m == 0) return;
    for (int i = 1; i < m; i++) {                                    // insertion sort by time
        const time_t tt = at[i]; const int vv = av[i];
        int j = i - 1;
        while (j >= 0 && at[j] > tt) { at[j + 1] = at[j]; av[j + 1] = av[j]; j--; }
        at[j + 1] = tt; av[j + 1] = vv;
    }
    time_t nt[PRESS_HIST_N + PRESS_SEED_N]; int nv[PRESS_HIST_N + PRESS_SEED_N], k = 0;
    for (int i = 0; i < m; i++) {
        if (k > 0 && at[i] - nt[k - 1] < 10 * 60) { nt[k - 1] = at[i]; nv[k - 1] = av[i]; continue; }
        nt[k] = at[i]; nv[k] = av[i]; k++;
    }
    int first = 0;
    while (first < k && nt[k - 1] - nt[first] > 190 * 60) first++;   // forget what is older than ~3 h
    if (k - first > PRESS_HIST_N) first = k - PRESS_HIST_N;
    pressN = 0;
    for (int i = first; i < k; i++) { pressT[pressN] = nt[i]; pressV[pressN] = nv[i]; pressN++; }
    Serial.printf("[WX] pressure history: %d samples\n", pressN);
}

static void weatherUpdate(const StormData &d)
{
    if (!isnan(d.tempC) || !isnan(d.pressHpa) || d.wmo >= 0) {
        wxTemp  = d.tempC;
        wxWmo   = d.wmo;
        wxMs    = millis();
        wxHave  = true;
        if (!isnan(d.pressHpa)) {
            wxPress = (int)lroundf(d.pressHpa);
            const time_t now = time(nullptr);
            if (timeIsValid(now)) pressureAdd(now, wxPress);
        } else {
            wxPress = 0;
        }
    }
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
    weatherUpdate(d);                           // weather of the top field (temperature, pressure + trend, sky)
    if (!cfg.stormOn) return;                   // storm alert off: the weather was the only purpose of this check

    stormSig[0] = d.c; stormSig[1] = d.n; stormSig[2] = d.e; stormSig[3] = d.s; stormSig[4] = d.w;
    stormMax = 0;
    for (int i = 0; i < 5; i++) if (stormSig[i] > stormMax) stormMax = stormSig[i];

    if (stormMax > 0) {
        stormZeroPolls = 0;
        if (!stormMode) {
            stormMode = true;
            stormNextPollMs = millis() + STORM_POLL_ACTIVE_MIN * 60000UL;
            Serial.println("[STORM] storm mode on");
            if (settingsOpen) settingsForceClose();   // the settings, About and the diagnostic mode are left when a storm starts
            aboutClose();
            if (diagMode) setDiag(false);
        }
    } else if (stormMode) {
        if (++stormZeroPolls >= STORM_CLEAR_POLLS) stormEnd(inDownloadWindow(time(nullptr)));
    }
}

static const char *wmoText(int c)                // WMO weather code -> a short word
{
    if (c < 0)  return "";
    if (c == 0) return "Clear";
    if (c == 1) return "Fair";
    if (c == 2) return "P. cloudy";
    if (c == 3) return "Cloudy";
    if (c == 45 || c == 48) return "Fog";
    if (c >= 51 && c <= 57) return "Drizzle";
    if (c >= 61 && c <= 67) return "Rain";
    if ((c >= 71 && c <= 77) || c == 85 || c == 86) return "Snowy";
    if (c >= 80 && c <= 82) return "Showers";
    if (c >= 95) return "Storm";
    return "";
}

// Middle of the top field: texts once a second, chart region every 15 s, visibility when something changed
// VOACAP is downloaded only while the chart page is shown: when a region has no data or the data are older than VC_REFRESH_MS
static bool vcNeedsRefresh()
{
    const uint32_t nowMs = millis();
    for (int r = 0; r < VC_REGIONS; r++)
        if (!g_vc[r].valid || (uint32_t)(nowMs - g_vc[r].ms) >= VC_REFRESH_MS) return true;
    return false;
}

static void vcFetchIfShown()
{
    static uint32_t lastReqMs = 0;
    const uint32_t nowMs = millis();
    if (topMode != TM_CHART || diagMode || stormMode || !cfg.vcUrl[0] || netBusy) return;
    if (lastReqMs != 0 && (uint32_t)(nowMs - lastReqMs) < VC_RETRY_MS) return;
    const time_t now = time(nullptr);
    if (!timeIsValid(now)) return;
    struct tm lt;
    localtime_r(&now, &lt);
    if (lt.tm_hour < DOWNLOAD_HOUR_FROM || lt.tm_hour >= DOWNLOAD_HOUR_TO) return;   // outside the download window
    if (!vcNeedsRefresh()) return;
    lastReqMs = nowMs ? nowMs : 1;
    requestNet(REQ_VOACAP);
}

// Moves the middle of the top field by `step` pages (+1 next, -1 previous)
static void topPageStep(int step)
{
    topMode = (topMode + TM_COUNT + step) % TM_COUNT;
    vcSwitchMs = millis();
    if (topMode == TM_CHART && !vcValid(vcShown)) vcNextRegion();
    applyTopMid();
}

// The hands of the logo show the local time or UTC (logoLocal, toggled by a tap on the logo page, independent of the digital
// clock); the tiny label on the dial says which; redrawn when the minute or the zone changes.
// Lengths (of the half width of the picture, 325 = the whole half): the minute hand ends at the edge of the dial (236), not over the ticks;
// the hour hand is 80 % of the original 158.
static void logoHandsUpdate()
{
    const time_t now = time(nullptr);
    if (!timeIsValid(now)) {
        if (logoKey != -1) {
            logoKey = -1;
            lv_obj_add_flag(logoMin, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(logoMinEdge, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(logoHour, LV_OBJ_FLAG_HIDDEN);
            lv_obj_add_flag(logoHub, LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(logoZone, LV_OBJ_FLAG_HIDDEN);
        }
        return;
    }
    struct tm t;
    if (logoLocal) localtime_r(&now, &t); else gmtime_r(&now, &t);
    const int key = t.tm_hour * 60 + t.tm_min;
    if (key == logoKey) return;
    logoKey = key;
    lv_label_set_text(logoZone, logoLocal ? "LOC" : "UTC");
    const float cx = SC_LOGO_S_W / 2.0f, cy = SC_LOGO_S_H / 2.0f, half = SC_LOGO_S_W / 2.0f;
    const float aMin  = (float)t.tm_min * (2.0f * (float)M_PI / 60.0f);
    const float aHour = (float)((t.tm_hour % 12) * 60 + t.tm_min) * (2.0f * (float)M_PI / 720.0f);
    const float lMin = half * 236.0f / 325.0f, lHour = half * 158.0f * 0.8f / 325.0f;
    logoMinPts[0]  = { (lv_coord_t)lroundf(cx), (lv_coord_t)lroundf(cy) };
    logoMinPts[1]  = { (lv_coord_t)lroundf(cx + lMin * sinf(aMin)),   (lv_coord_t)lroundf(cy - lMin * cosf(aMin)) };
    logoHourPts[0] = { (lv_coord_t)lroundf(cx), (lv_coord_t)lroundf(cy) };
    logoHourPts[1] = { (lv_coord_t)lroundf(cx + lHour * sinf(aHour)), (lv_coord_t)lroundf(cy - lHour * cosf(aHour)) };
    lv_line_set_points(logoMin,  logoMinPts, 2);
    lv_line_set_points(logoMinEdge, logoMinPts, 2);
    lv_line_set_points(logoHour, logoHourPts, 2);
    lv_obj_clear_flag(logoMin, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(logoMinEdge, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(logoHour, LV_OBJ_FLAG_HIDDEN);
    lv_obj_clear_flag(logoHub, LV_OBJ_FLAG_HIDDEN); lv_obj_clear_flag(logoZone, LV_OBJ_FLAG_HIDDEN);
    lv_obj_invalidate(logoBadge);
}

// Colour of the digital logo clock: a smooth sweep through the light spectrum, violet at 00:00 to dark red at 23:00 (hour = 0..24, fractional).
static uint32_t hourColor(float hour)
{
    const float f   = fminf(1.0f, fmaxf(0.0f, hour * 22.0f / 529.0f));   // the sweep ends at the colour 22:00 used to have (23:00 was too close to it)
    const float hue = 270.0f * (1.0f - f) / 60.0f;                       // 270 deg (violet) -> 0 deg (red), in 60 degree sectors
    const float sat = 1.0f - 0.35f * (1.0f - f) * (1.0f - f);            // the violet end is pale so it stays readable on the navy background
    const float val = f < 0.85f ? 1.0f : 1.0f - 0.3f * (f - 0.85f) / 0.15f;   // darker red at the end of the day
    const int   i   = (int)floorf(hue);
    const float fr  = hue - i;
    const float pp = val * (1.0f - sat), q = val * (1.0f - sat * fr), tt = val * (1.0f - sat * (1.0f - fr));
    float r, g, b;
    switch (i) {
        case 0:  r = val; g = tt;  b = pp;  break;
        case 1:  r = q;   g = val; b = pp;  break;
        case 2:  r = pp;  g = val; b = tt;  break;
        case 3:  r = pp;  g = q;   b = val; break;
        case 4:  r = tt;  g = pp;  b = val; break;
        default: r = val; g = pp;  b = q;   break;
    }
    return ((uint32_t)lroundf(r * 255) << 16) | ((uint32_t)lroundf(g * 255) << 8) | (uint32_t)lroundf(b * 255);
}

static lv_coord_t dgWidth(const char *txt)
{
    lv_point_t sz;
    lv_txt_get_size(&sz, txt, &lv_font_montserrat_20, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return sz.x;
}

// The digital clock of the logo page: one row HH : MM : SS, orange-yellow label UTC / LOC below it. The digits follow the hour (hourColor);
// the seconds have a fixed width, so the row is centred again only when the minute (or the zone) changes.
static void logoDigitalUpdate(bool force)
{
    if (!logoDigital) return;
    const time_t now = time(nullptr);
    char sh[4] = "--", sm[4] = "--", ss[4] = "--";
    int key = -1;
    float hr = 0;
    if (timeIsValid(now)) {
        struct tm t;
        if (logoLocal) localtime_r(&now, &t); else gmtime_r(&now, &t);
        snprintf(sh, sizeof(sh), "%02d", t.tm_hour);
        snprintf(sm, sizeof(sm), "%02d", t.tm_min);
        snprintf(ss, sizeof(ss), "%02d", t.tm_sec);
        key = t.tm_hour * 60 + t.tm_min + (logoLocal ? 100000 : 0) + (showSec ? 200000 : 0);
        hr  = t.tm_hour + t.tm_min / 60.0f;
    }
    const lv_color_t col = lv_color_hex(key < 0 ? COL_UNIT : hourColor(hr));
    lv_obj_t *lab[5] = { dgH, dgC1, dgM, dgC2, dgS };
    for (int i = 0; i < 5; i++) lv_obj_set_style_text_color(lab[i], col, 0);
    lv_label_set_text(dgH, sh); lv_label_set_text(dgM, sm); lv_label_set_text(dgS, ss);
    lv_label_set_text(dgZone, logoLocal ? "LOC" : "UTC");
    if (!force && key == dgKey) return;
    dgKey = key;
    const int GAP = 3;                                                     // a small space around the colons
    lv_coord_t wMax = 0;
    for (char ch = '0'; ch <= '9'; ch++) { const char d[2] = { ch, 0 }; wMax = LV_MAX(wMax, dgWidth(d)); }
    const lv_coord_t wH = dgWidth(sh), wM = dgWidth(sm), wC = dgWidth(":"), wS = 2 * wMax;
    lv_coord_t x = 160 - (showSec ? wH + wC + wM + wC + wS + 4 * GAP : wH + wC + wM + 2 * GAP) / 2;
    const lv_coord_t y = 20;                                               // one row, the label below it
    lv_obj_set_pos(dgH,  x, y); x += wH + GAP;
    lv_obj_set_pos(dgC1, x, y); x += wC + GAP;
    lv_obj_set_pos(dgM,  x, y); x += wM + GAP;
    if (showSec) {
        lv_obj_set_pos(dgC2, x, y); x += wC + GAP;
        lv_obj_set_width(dgS, wS);
        lv_obj_set_pos(dgS,  x, y);
    }
}

static void topMidTick()
{
    logoHandsUpdate();
    const uint32_t nowMs = millis();
    vcFetchIfShown();
    if (topMode == TM_CHART) {
        if (!vcValid(vcShown)) vcNextRegion();
        if ((uint32_t)(nowMs - vcSwitchMs) >= VC_CHART_PERIOD_MS) { vcSwitchMs = nowMs; vcNextRegion(); }
    }
    static int lastSig = -1;
    const int sig = topMode + 4 * vcShown + 32 * (diagMode ? 1 : 0) + 64 * (midCovered ? 1 : 0) + 128 * (vcValid(vcShown) ? 1 : 0) + 256 * (dateOnly ? 1 : 0) + 512 * (logoDigital ? 1 : 0) + 1024 * (showSec ? 1 : 0) + 2048 * (dateUS ? 1 : 0);
    if (sig != lastSig) { lastSig = sig; applyTopMid(); }

    static time_t lastSec = (time_t)-1;
    const time_t now = time(nullptr);
    if (now == lastSec) return;
    lastSec = now;
    if (diagMode) return;
    logoDigitalUpdate(false);                        // the digital logo clock (only drawn while it is shown)

    static char dateTxt[20] = "x", tTxt[12] = "x", pTxt[8] = "x", skyTxt[14] = "x";
    static int  lastTr = 99;
    char buf[20] = "--";
    if (timeIsValid(now)) {
        struct tm t;
        if (useLocal) localtime_r(&now, &t); else gmtime_r(&now, &t);   // the same time base as the clock
        strftime(buf, sizeof(buf), dateUS ? "%a %m/%d/%Y" : "%a %d.%m.%Y", &t);
    }
    if (strcmp(buf, dateTxt)) { strcpy(dateTxt, buf); lv_label_set_text(lblDate, buf); }

    const bool fresh = wxHave && (uint32_t)(nowMs - wxMs) < WX_STALE_MS;
    if (fresh && !isnan(wxTemp)) snprintf(buf, sizeof(buf), "%d\xC2\xB0%c", (int)lroundf(useF ? wxTemp * 9.0f / 5.0f + 32.0f : wxTemp), useF ? 'F' : 'C'); else snprintf(buf, sizeof(buf), "--");
    if (strcmp(buf, tTxt)) { strcpy(tTxt, buf); lv_label_set_text(lblWxT, buf); }
    if (fresh && wxPress > 0) snprintf(buf, sizeof(buf), "%d", wxPress); else snprintf(buf, sizeof(buf), "----");
    if (strcmp(buf, pTxt)) { strcpy(pTxt, buf); lv_label_set_text(lblWxP, buf); }
    snprintf(buf, sizeof(buf), "%s", fresh ? wmoText(wxWmo) : "");
    if (strcmp(buf, skyTxt)) { strcpy(skyTxt, buf); lv_label_set_text(lblWxSky, buf); }
    const int tr = (fresh && wxPress > 0) ? pressureTrend() : 2;
    if (tr != lastTr) {
        lastTr = tr;
        lv_label_set_text(lblWxTr, "");
        if (tr == 1 || tr == -1 || tr == 0) {
            wxTriDir = tr;
            lv_obj_set_style_bg_color(wxTri, lv_color_hex(tr == 1 ? COL_OK : tr == -1 ? COL_WARN : COL_VALUE), LV_PART_MAIN);
            lv_obj_clear_flag(wxTri, LV_OBJ_FLAG_HIDDEN);
            lv_obj_invalidate(wxTri);
        } else lv_obj_add_flag(wxTri, LV_OBJ_FLAG_HIDDEN);
    }
    if (topMode == TM_CHART && vcValid(vcShown) && !midCovered) lv_obj_invalidate(chartBox);   // moves the "now" tick
}

// Text of the last / running WiFi session next to the gear; it vanishes NET_STATUS_HOLD_MS after the session has ended
static void netStatusTick()
{
    static char shown[64] = "x";
    char buf[64] = "";
    const uint8_t state = netState;
    if (state == NS_LOADING) {
        snprintf(buf, sizeof(buf), "LOADING...");
    } else if (state == NS_DONE && (uint32_t)(millis() - netDoneMs) < NET_STATUS_HOLD_MS) {
        const uint32_t e = netErrors;
        if (e == 0) {
            snprintf(buf, sizeof(buf), "LOADING... OK");
        } else if (e & NE_WIFI) {
            snprintf(buf, sizeof(buf), "WIFI ERROR");
        } else {
            static const struct { uint32_t bit; const char *txt; } names[] = {
                { NE_NTP, "NTP ERROR" }, { NE_METEO, "METEO ERROR" }, { NE_MUF, "MUF ERROR" },
                { NE_SOLAR, "SOLAR DATA ERROR" }, { NE_VOACAP, "VOACAP ERROR" } };
            for (const auto &n : names) {
                if (!(e & n.bit)) continue;
                const size_t len = strlen(buf);
                snprintf(buf + len, sizeof(buf) - len, "%s%s", len ? "  " : "", n.txt);
            }
        }
    }
    if (strcmp(buf, shown)) { strcpy(shown, buf); lv_label_set_text(lblNetStat, buf); }
    {   // the WiFi mark: shown whenever the WiFi is really connected (a short session or the permanent DX spots connection)
        static bool markOn = false;
        const bool on = WiFi.status() == WL_CONNECTED;
        if (on != markOn) { markOn = on; lv_label_set_text(lblWifi, on ? LV_SYMBOL_WIFI : ""); }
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
    if (stormMode && !cfg.stormOn) stormEnd(true);        // storm alert switched off in the settings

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
                req |= REQ_STORM;                                        // weather + storm (the storm alert itself can be off)
                if (n % STORM_IONO_EVERY == 0)    req |= REQ_IONO;
                if (n % STORM_INDICES_EVERY == 0) req |= REQ_INDICES;
            }
            // the start of the display hours (Settings, e.g. 07:00): everything is downloaded once and the RTC is calibrated against NTP
            // (the daily drift measurement): ionosonde, K / SFI, weather and storm check
            if (minutes == 0) req |= REQ_NTP | REQ_DAILY | REQ_STORM | REQ_IONO | REQ_INDICES;
        }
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

// RGB LED (WS2812 on STORM_LED_PIN): blue 50 ms pulse every 2 s in storm mode
static void stormLedUpdate()
{
    static bool lastOn = false;
    const bool on = (stormMode || demoStormPhase()) && ((millis() % STORM_LED_PERIOD_MS) < STORM_LED_ON_MS);
    if (on != lastOn) {
        lastOn = on;
        neopixelWrite(STORM_LED_PIN, 0, 0, on ? STORM_LED_LEVEL : 0);
    }
}

// Warning text in the bottom (NCDXF) field, instead of the beacon info: for STORM_TEXT_SHOW_MS (4 s) every STORM_TEXT_PERIOD_MS
// while the last answer has a level > 0; in between the beacon info is back.
//  - all levels <= 1 : yellow "APR. STORM X!" (X = directions with level 1; N, E, S, W, C; up to 2 of them)
//  - any level >= 2  : yellow (max 2) / white on a dark red band (max 3) "STORM X!" (X = directions with level >= 2,
//                      1-2 letters, none of them C); more than 2 directions or C: "STORM !"
// No warnings in the diagnostic mode (it is left when a storm starts).
// A cover card in the colour of the capsule hides the NCDXF field while the text is shown; the clock and the indices stay visible.
// Afterwards the beacon info is visible again.
static void stormTextUpdate()
{
    bool &shown = stormCardVisible;
    static char lastTxt[24] = "";
    uint32_t demoColor = 0;
    const char *demoTxt = demoStormText(&demoColor);                    // the demo mode overrides the real warnings
    const bool want = (demoTxt != nullptr) ||
                      (!demoActive && stormMode && !diagMode && stormMax > 0 && ((millis() % STORM_TEXT_PERIOD_MS) < STORM_TEXT_SHOW_MS));
    if (!want) {
        if (shown) {
            shown = false;
            setHidden(cardStorm, true);
            maximApply();                               // the page of the bottom field is visible again
            lv_obj_invalidate(lv_scr_act());            // full repaint: no remnants of the warning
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

    if (!shown || strcmp(txt, lastTxt) != 0) {
        // largest enabled Montserrat size whose text fits into the card (enable more sizes in lv_conf.h for more choice)
        static const lv_font_t *const stormFonts[] = {
            &lv_font_montserrat_48,
#if LV_FONT_MONTSERRAT_40
            &lv_font_montserrat_40,
#endif
#if LV_FONT_MONTSERRAT_36
            &lv_font_montserrat_36,
#endif
#if LV_FONT_MONTSERRAT_32
            &lv_font_montserrat_32,
#endif
#if LV_FONT_MONTSERRAT_28
            &lv_font_montserrat_28,
#endif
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
            &lv_font_montserrat_16
        };
        const lv_font_t *font = stormFonts[(sizeof(stormFonts) / sizeof(stormFonts[0])) - 1];
        for (size_t i = 0; i < sizeof(stormFonts) / sizeof(stormFonts[0]); i++) {
            lv_point_t sz;
            lv_txt_get_size(&sz, txt, stormFonts[i], STORM_LETTER_SPACE, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            if (sz.x <= STORM_CARD_W - 12 && stormFonts[i]->line_height <= STORM_CARD_H) { font = stormFonts[i]; break; }
        }
        lv_obj_set_style_bg_color(cardStorm, lv_color_hex(color == STORM_COL_SEVERE ? COL_STORM_BAND : COL_CAP_BG), 0);
        lv_obj_set_style_text_font(lblStorm, font, 0);
        lv_obj_set_style_text_color(lblStorm, lv_color_hex(color), 0);
        lv_label_set_text(lblStorm, txt);
        lv_obj_align(lblStorm, LV_ALIGN_CENTER, 0, 0);
        strcpy(lastTxt, txt);
        lv_obj_move_foreground(cardStorm);
        setHidden(cardStorm, false);
        shown = true;
        maximApply();                                   // the page gives way to the warning
        lv_obj_invalidate(lv_scr_act());
    }
}

// ----------------------------------------------------------------------------
//  Settings (kept in flash) and the settings menu
// ----------------------------------------------------------------------------
// Loads the settings from flash (the defaults of cfg stay for everything that was never saved)
static bool wifiSsidMenu = false, wifiPassMenu = false;   // the name / the password were typed in Settings (they win over the sketch)

static void settingsLoad()
{
    prefs.begin("spaceclock", true);
    // Each of the two values is taken from the flash when it was typed in Settings, or when the sketch still holds the placeholder
    // (so a value saved by an older version is not lost, and a placeholder saved in the flash cannot hide the sketch values).
    wifiSsidMenu = prefs.getUChar("wUS", 0) != 0;
    wifiPassMenu = prefs.getUChar("wUP", 0) != 0;
    String t = prefs.getString("ssid", "");
    if (t.length() > 0 && strcmp(t.c_str(), "YOUR_WIFI_SSID") != 0 && (wifiSsidMenu || strcmp(cfg.ssid, "YOUR_WIFI_SSID") == 0)) {
        snprintf(cfg.ssid, sizeof(cfg.ssid), "%s", t.c_str());
        wifiSsidMenu = true;
    }
    t = prefs.getString("pass", "");
    if (t.length() > 0 && strcmp(t.c_str(), "YOUR_WIFI_PASSWORD") != 0 && (wifiPassMenu || strcmp(cfg.pass, "YOUR_WIFI_PASSWORD") == 0)) {
        snprintf(cfg.pass, sizeof(cfg.pass), "%s", t.c_str());
        wifiPassMenu = true;
    }
    cfg.lat = prefs.getFloat("qthLat", cfg.lat);
    cfg.lon = prefs.getFloat("qthLon", cfg.lon);
    cfg.tz  = prefs.getUChar("tz", cfg.tz);
    t = prefs.getString("st1", cfg.stPrimary);
    snprintf(cfg.stPrimary, sizeof(cfg.stPrimary), "%s", t.c_str());
    t = prefs.getString("st2", cfg.stBackup);
    snprintf(cfg.stBackup, sizeof(cfg.stBackup), "%s", t.c_str());
    cfg.onHour  = prefs.getUChar("onH", cfg.onHour);
    cfg.offHour = prefs.getUChar("offH", cfg.offHour);
    cfg.esNA    = prefs.getUChar("esNA", cfg.esNA);
    cfg.stormOn = prefs.getUChar("stormOn", cfg.stormOn);
    cfg.dxcOn   = prefs.getUChar("dxcOn", cfg.dxcOn);
    t = prefs.getString("dxHost", "dxc.ve7cc.net");   snprintf(cfg.dxHost, sizeof(cfg.dxHost), "%s", t.c_str());
    cfg.dxPort  = prefs.getUShort("dxPort", 23);
    if (!strcmp(cfg.dxHost, "hamqth.com") && cfg.dxPort == 7300) { snprintf(cfg.dxHost, sizeof(cfg.dxHost), "dxc.ve7cc.net"); cfg.dxPort = 23; }   // the former default: the CC cluster is the default now
    t = prefs.getString("dxCall", "");                snprintf(cfg.dxCall, sizeof(cfg.dxCall), "%s", t.c_str());
    t = prefs.getString("dxFlt", "");                 snprintf(cfg.dxFlt, sizeof(cfg.dxFlt), "%s", t.c_str());
    cfg.dxInt   = prefs.getUShort("dxInt", 120);
    cfg.dxAge   = prefs.getUShort("dxAge", 60);
    cfg.dxHist  = prefs.getUChar("dxHist", 20);
    cfg.dxBands = prefs.getUInt("dxBnd2", 0x40);                // 20 m only, until the user chooses
    cfg.dxModes = prefs.getUChar("dxModes", 7);
    cfg.dxSub   = prefs.getUShort("dxSub", 1);
    if (prefs.getUChar("dxSubV", 0) < 3) cfg.dxSub = 1;         // the submode bits changed (Unknown has no item, WSPR / other moved up): older values are dropped once (the version is written by settingsSave;
                                                                // the namespace is open read-only here, so a migration could not be stored and would repeat at every start)
    cfg.dxShL   = prefs.isKey("dxShL") ? prefs.getUChar("dxShL", 1) : (uint8_t)(prefs.getUChar("dxNonDx", 0) ? 0 : 1);   // the old "exclude non-DX" = local ordinary calls off
    cfg.dxShA   = prefs.getUChar("dxShA", 1);
    cfg.dxRus   = prefs.getUChar("dxRus", 0);
    touchCalOk = prefs.isKey("tcal0") && prefs.isKey("tcal1") && prefs.isKey("tcal2");            // the touch calibration
    if (touchCalOk) {
        touchCalR[0] = prefs.getFloat("tcal0", 0); touchCalR[1] = prefs.getFloat("tcal1", 0); touchCalR[2] = prefs.getFloat("tcal2", 0);
        if (touchCalR[1] - touchCalR[0] < 30.0f || touchCalR[2] - touchCalR[1] < 30.0f) touchCalOk = false;
    }
    cfg.dxShE   = prefs.getUChar("dxShE", 1);
    cfg.dxShS   = prefs.getUChar("dxShS", 1);
    cfg.dxShU   = prefs.getUChar("dxShU", 1);
    cfg.dxShD   = prefs.getUChar("dxShD", 1);
    t = prefs.getString("vcUrl", cfg.vcUrl);
    if (t.length() > 0) snprintf(cfg.vcUrl, sizeof(cfg.vcUrl), "%s", t.c_str());   // an empty value (older versions) keeps the default
    cfg.vcPower = prefs.getUShort("vcPow", cfg.vcPower);
    cfg.vcMode  = prefs.getUChar("vcMode", cfg.vcMode);
    cfg.vcToa   = prefs.getFloat("vcToa", cfg.vcToa);
    for (int i = 0; i < VC_REGIONS; i++) {
        char k[12];
        snprintf(k, sizeof(k), "vr%da", i);  t = prefs.getString(k, cfg.vcReg[i].abbr);
        snprintf(cfg.vcReg[i].abbr, sizeof(cfg.vcReg[i].abbr), "%s", t.c_str());
        snprintf(k, sizeof(k), "vr%dn", i);  t = prefs.getString(k, cfg.vcReg[i].name);
        snprintf(cfg.vcReg[i].name, sizeof(cfg.vcReg[i].name), "%s", t.c_str());
        snprintf(k, sizeof(k), "vr%dla", i); cfg.vcReg[i].lat = prefs.getFloat(k, cfg.vcReg[i].lat);
        snprintf(k, sizeof(k), "vr%dlo", i); cfg.vcReg[i].lon = prefs.getFloat(k, cfg.vcReg[i].lon);
    }
    showSec = prefs.getUChar("showSec", 1) != 0;
    dateUS  = prefs.getUChar("dateUS", 0) != 0;
    useF    = prefs.getUChar("useF", 0) != 0;
    bottomCombined = prefs.getUChar("btmComb", 0) != 0;
    statMode = prefs.getUChar("statMode", 0) & 3;
    prefs.end();
    // sanity of the stored values
    if (cfg.vcPower < 1 || cfg.vcPower > 1500) cfg.vcPower = 100;
    if (cfg.vcMode >= VC_MODE_COUNT)           cfg.vcMode = 0;
    if (!(cfg.vcToa >= 0.0f && cfg.vcToa <= 60.0f)) cfg.vcToa = 3.0f;
    cfg.vcToa = floorf(cfg.vcToa + 0.5f);          // whole degrees (older versions stored decimals)
    for (int i = 0; i < VC_REGIONS; i++) {
        if (!(cfg.vcReg[i].lat >= -90.0f && cfg.vcReg[i].lat <= 90.0f))    cfg.vcReg[i].lat = 0.0f;
        if (!(cfg.vcReg[i].lon >= -180.0f && cfg.vcReg[i].lon <= 180.0f))  cfg.vcReg[i].lon = 0.0f;
    }
    if (cfg.tz >= TZ_COUNT) cfg.tz = TZ_DEFAULT_INDEX;
    if (cfg.onHour > 23)    cfg.onHour  = ON_HOUR_DEFAULT;
    if (cfg.offHour > 23)   cfg.offHour = OFF_HOUR_DEFAULT;
    if (!(cfg.lat >= -90.0f && cfg.lat <= 90.0f))    cfg.lat = QTH_LAT_DEFAULT;
    if (!(cfg.lon >= -180.0f && cfg.lon <= 180.0f))  cfg.lon = QTH_LON_DEFAULT;
    cfg.esNA    = cfg.esNA ? 1 : 0;
    cfg.stormOn = cfg.stormOn ? 1 : 0;
    cfg.dxcOn   = cfg.dxcOn ? 1 : 0;
    if (!cfg.dxHost[0]) snprintf(cfg.dxHost, sizeof(cfg.dxHost), "dxc.ve7cc.net");
    if (cfg.dxPort < 1) cfg.dxPort = 23;
    if (cfg.dxInt < 30 || cfg.dxInt > 3600) cfg.dxInt = 120;
    if (cfg.dxAge < 1 || cfg.dxAge > 720) cfg.dxAge = 60;
    if (cfg.dxHist < 1 || cfg.dxHist > 40) cfg.dxHist = 20;
    cfg.dxBands &= 0x1FFFF & ~(1u << 14);                          // 1.25 m (222 MHz, the Americas only) has no tile: it stays off
    cfg.dxModes &= 7;
    cfg.dxSub &= 0x3FF;
    if (cfg.dxShA > 2) cfg.dxShA = 1; if (cfg.dxShE > 2) cfg.dxShE = 1; if (cfg.dxShS > 2) cfg.dxShS = 1;
    if (cfg.dxShU > 2) cfg.dxShU = 1; if (cfg.dxShD > 2) cfg.dxShD = 1; if (cfg.dxShL > 2) cfg.dxShL = 1; cfg.dxRus &= 1;
}

static void saveDisplayFlags()                       // the three long-press toggles are stored at once (own handle)
{
    Preferences pf;
    pf.begin("spaceclock", false);
    pf.putUChar("showSec", showSec ? 1 : 0);
    pf.putUChar("dateUS", dateUS ? 1 : 0);
    pf.putUChar("useF", useF ? 1 : 0);
    pf.putUChar("btmComb", bottomCombined ? 1 : 0);
    pf.putUChar("statMode", statMode);
    pf.end();
}

static void settingsSave()
{
    prefs.begin("spaceclock", false);
    prefs.putUChar("wUS", wifiSsidMenu ? 1 : 0);
    prefs.putUChar("wUP", wifiPassMenu ? 1 : 0);
    prefs.putString("ssid", cfg.ssid);
    prefs.putString("pass", cfg.pass);
    prefs.putFloat("qthLat", cfg.lat);
    prefs.putFloat("qthLon", cfg.lon);
    prefs.putUChar("tz", cfg.tz);
    prefs.putString("st1", cfg.stPrimary);
    prefs.putString("st2", cfg.stBackup);
    prefs.putUChar("onH", cfg.onHour);
    prefs.putUChar("offH", cfg.offHour);
    prefs.putUChar("esNA", cfg.esNA);
    prefs.putUChar("stormOn", cfg.stormOn);
    prefs.putUChar("dxcOn", cfg.dxcOn);
    prefs.putString("dxHost", cfg.dxHost);
    prefs.putUShort("dxPort", cfg.dxPort);
    prefs.putString("dxCall", cfg.dxCall);
    prefs.putString("dxFlt", cfg.dxFlt);
    prefs.putUShort("dxInt", cfg.dxInt);
    prefs.putUShort("dxAge", cfg.dxAge);
    prefs.putUChar("dxHist", cfg.dxHist);
    prefs.putUInt("dxBnd2", cfg.dxBands);
    prefs.putUChar("dxModes", cfg.dxModes);
    prefs.putUShort("dxSub", cfg.dxSub);
    prefs.putUChar("dxSubV", 3);
    prefs.putUChar("dxShA", cfg.dxShA);
    prefs.putUChar("dxShE", cfg.dxShE);
    prefs.putUChar("dxShS", cfg.dxShS);
    prefs.putUChar("dxShU", cfg.dxShU);
    prefs.putUChar("dxShD", cfg.dxShD);
    prefs.putUChar("dxShL", cfg.dxShL);
    prefs.putUChar("dxRus", cfg.dxRus);
    prefs.putString("vcUrl", cfg.vcUrl);
    prefs.putUShort("vcPow", cfg.vcPower);
    prefs.putUChar("vcMode", cfg.vcMode);
    prefs.putFloat("vcToa", cfg.vcToa);
    for (int i = 0; i < VC_REGIONS; i++) {
        char k[12];
        snprintf(k, sizeof(k), "vr%da", i);  prefs.putString(k, cfg.vcReg[i].abbr);
        snprintf(k, sizeof(k), "vr%dn", i);  prefs.putString(k, cfg.vcReg[i].name);
        snprintf(k, sizeof(k), "vr%dla", i); prefs.putFloat(k, cfg.vcReg[i].lat);
        snprintf(k, sizeof(k), "vr%dlo", i); prefs.putFloat(k, cfg.vcReg[i].lon);
    }
    prefs.putUChar("backlight", (uint8_t)backlightLevel);
    prefs.end();
}

// ---- the settings menu (green) ----
#define COL_SET_SCREEN  0x000702
#define COL_SET_BG      0x010A04
#define COL_SET_BORDER  0x3CC864
#define COL_SET_TEXT    0x96FFAA
#define COL_SET_ROW     0x052410
#define SET_LIST_Y      34
#define SET_LIST_H      156                      // 6 rows of 26 px: one page
#define SET_ROW_H        26
#define DX_HIT_W         44                      // DX spots settings: the touch area of a row (px from its right edge; the cluster host row reacts over its whole width)
#define SET_PER_PAGE      6                      // rows per page
#define SET_PAGES         3                      // main menu: 14 rows = 3 pages; the VOACAP menu has 2 (see setPages())

// Main menu: SI_SSID ... SI_STORM (2 pages). VOACAP menu: SI_VC_URL ... SI_VC_TOA (page 1) and the 6 regions (page 2).
static void dxHistTrim();
static void dxClear();                                       // (defined with the DX spots list)
enum SettingId { SI_SSID, SI_PASS, SI_BRIGHT, SI_LAT, SI_LON, SI_TZ, SI_ST1, SI_ST2, SI_ON, SI_OFF, SI_ES, SI_STORM, SI_TCAL, SI_DXC,
                 SI_VC_URL, SI_VC_POW, SI_VC_MODE, SI_VC_TOA, SI_VC_R0, SI_VC_R1, SI_VC_R2, SI_VC_R3, SI_VC_R4, SI_VC_R5,
                 SI_DX_HOST, SI_DX_PORT, SI_DX_CALL, SI_DX_INT, SI_DX_AGE, SI_DX_HIST, SI_DX_ACT, SI_DX_EXP, SI_DX_SPC, SI_DX_UNU, SI_DX_ODX, SI_DX_OLC,
                 SI_DX_B0, SI_DX_B1, SI_DX_B2, SI_DX_B3, SI_DX_B4, SI_DX_B5, SI_DX_B6, SI_DX_B7, SI_DX_B8, SI_DX_B9, SI_DX_B10,
                 SI_DX_B11, SI_DX_B12, SI_DX_B13, SI_DX_B14, SI_DX_B15, SI_DX_B16,
                 SI_DX_M0, SI_DX_M1, SI_DX_M2,
                 SI_DX_S0, SI_DX_S1, SI_DX_S2, SI_DX_S3, SI_DX_S4, SI_DX_S5, SI_DX_S6, SI_DX_S7, SI_DX_S8, SI_DX_S9, SI_DX_FLT, SI_DX_RUS, SI_COUNT };
#define IS_REGION_ITEM(i) ((i) >= SI_VC_R0 && (i) <= SI_VC_R5)
#define DX_BANDS 17
static const char *const dxBandName[DX_BANDS] = { "<160 m", "160 m", "80 m", "60 m", "40 m", "30 m", "20 m", "17 m", "15 m", "12 m", "10 m", "6 m", "4 m", "2 m", "1.25 m", "70 cm", "33 cm+" };
static const char *const dxModeName[3] = { "CW", "SSB", "Digital" };
static const char *const settingName[SI_COUNT] = {
    "WiFi SSID", "WiFi password", "Background brightness", "QTH latitude", "QTH longitude", "Local time zone",
    "Ionosonde", "Backup ionosonde", "Screen / data ON from", "Screen OFF from", "E sporadic alert", "Storm alert", "Touch calibration", "DX spots page",
    "Server", "Power", "Emission", "Min. take-off angle", "", "", "", "", "", "",
    "Cluster host", "Port", "Your callsign", "Update every", "Max. spot age", "History pages", "Show IOTA/SOTA/etc.", "Show DX expeditions", "Show special calls", "Show unusual calls", "Show other DX", "Show other local",
    "Band <160 m", "Band 160 m", "Band 80 m", "Band 60 m", "Band 40 m", "Band 30 m", "Band 20 m", "Band 17 m", "Band 15 m", "Band 12 m", "Band 10 m",
    "Band 6 m", "Band 4 m", "Band 2 m", "Band 1.25 m", "Band 70 cm", "Band 33 cm+",
    "Mode CW", "Mode SSB", "Mode Digital",
    "Digital: all", "Digital: FT4", "Digital: FT8", "Digital: RTTY", "Digital: MFSK", "Digital: SSTV", "Digital: HELL", "Digital: PSK", "Digital: WSPR", "Digital: other",
    "Filter by call", "Exclude common Russian calls"
};
// What changed while the menu was open: decides which downloads are repeated when it is closed
enum { CH_WIFI = 1, CH_STATION = 2, CH_QTH = 4, CH_ES = 8, CH_STORM = 16, CH_VOACAP = 32, CH_DXC = 64 };
static uint8_t   settingsChanged = 0;

static lv_obj_t *setRoot = nullptr;              // the settings screen (capsule + the current page)
static lv_obj_t *setPageBox = nullptr;           // title, rows and buttons of the current page
static int       setPage = 0;                    // 0 .. setPages() - 1
static lv_obj_t *setTile[SI_COUNT];               // the tiles of the band / mode page (a tile instead of a row)
static lv_obj_t *setTileLbl[SI_COUNT];
static lv_obj_t *setRowVal[SI_COUNT];            // value label of every row
static lv_obj_t *setRowName[SI_COUNT];           // name label of every row (the region rows show "abbreviation  name")
static int       setMenu = 0;                    // 0 = main menu, 1 = VOACAP menu, 2 = DX cluster menu
static int       edStep = 0;                     // region editor: 0 abbreviation, 1 name, 2 latitude, 3 longitude
static lv_obj_t *ovRoot  = nullptr;              // editor on top of the list (keyboard / picker / brightness)
static lv_obj_t *edTa = nullptr, *edKb = nullptr, *edRoller = nullptr, *edSlider = nullptr, *edValLbl = nullptr, *edErr = nullptr;
static int       editItem = -1;
static int       brightBackup = 255;

// City part of an ionosonde name ("Pruhonice, Czech Republic" -> "Pruhonice (PQ052)")
static void stationShort(const char *code, char *out, size_t n)
{
    for (size_t i = 0; i < IONO_COUNT; i++) {
        if (strcmp(ionoStation[i].code, code) == 0) {
            char city[24];
            snprintf(city, sizeof(city), "%s", ionoStation[i].name);
            char *comma = strchr(city, ',');
            if (comma) *comma = '\0';
            snprintf(out, n, "%s (%s)", city, code);
            return;
        }
    }
    snprintf(out, n, "%s", code);
}

static void settingValueText(int id, char *out, size_t n)
{
    switch (id) {
    case SI_SSID:   snprintf(out, n, "%s", cfg.ssid[0] ? cfg.ssid : "(none)"); break;
    case SI_PASS:   snprintf(out, n, "%s", cfg.pass[0] ? "********" : "(none)"); break;
    case SI_BRIGHT: snprintf(out, n, "%d %%", (backlightLevel * 100 + 127) / 255); break;
    case SI_LAT:    snprintf(out, n, "%.3f", cfg.lat); break;
    case SI_LON:    snprintf(out, n, "%.3f", cfg.lon); break;
    case SI_TZ:     snprintf(out, n, "%s", tzCity[cfg.tz].name); break;
    case SI_ST1:    stationShort(cfg.stPrimary, out, n); break;
    case SI_ST2:    stationShort(cfg.stBackup, out, n); break;
    case SI_ON:     snprintf(out, n, "%02d:00", cfg.onHour); break;
    case SI_OFF:    snprintf(out, n, "%02d:00", cfg.offHour); break;
    case SI_ES:     snprintf(out, n, "%s", cfg.esNA ? "North America" : "Europe"); break;
    case SI_STORM:  snprintf(out, n, "%s", cfg.stormOn ? "ON" : "OFF"); break;
    case SI_DXC:    snprintf(out, n, "%s", cfg.dxcOn ? "ON" : "OFF"); break;
    case SI_TCAL:   snprintf(out, n, "%s", touchCalOk ? "calibrated" : "default"); break;
    case SI_VC_URL: {
        const char *u = cfg.vcUrl;
        if (!u[0]) { snprintf(out, n, "(not set)"); break; }
        if (strncmp(u, "https://", 8) == 0) u += 8; else if (strncmp(u, "http://", 7) == 0) u += 7;
        snprintf(out, n, "%s", u);
        break;
    }
    case SI_VC_POW:  snprintf(out, n, "%d W", (int)cfg.vcPower); break;
    case SI_VC_MODE: snprintf(out, n, "%s", vcMode[cfg.vcMode].name); break;
    case SI_VC_TOA:  snprintf(out, n, "%d\xC2\xB0", (int)lroundf(cfg.vcToa)); break;
    case SI_VC_R0: case SI_VC_R1: case SI_VC_R2: case SI_VC_R3: case SI_VC_R4: case SI_VC_R5:
        snprintf(out, n, "%.2f %.2f", cfg.vcReg[id - SI_VC_R0].lat, cfg.vcReg[id - SI_VC_R0].lon);
        break;
    case SI_DX_HOST: snprintf(out, n, "%s", cfg.dxHost); break;
    case SI_DX_PORT: snprintf(out, n, "%d", (int)cfg.dxPort); break;
    case SI_DX_CALL: snprintf(out, n, "%s", cfg.dxCall[0] ? cfg.dxCall : "(not set)"); break;
    case SI_DX_INT:  snprintf(out, n, "%d s", (int)cfg.dxInt); break;
    case SI_DX_AGE:  snprintf(out, n, "%d min", (int)cfg.dxAge); break;
    case SI_DX_HIST: snprintf(out, n, "%d", (int)cfg.dxHist); break;
    case SI_DX_FLT:  snprintf(out, n, "%s", cfg.dxFlt[0] ? cfg.dxFlt : "(all)"); break;
    case SI_DX_ACT:  snprintf(out, n, "%s", cfg.dxShA == 2 ? "BLINK" : cfg.dxShA ? "ON" : "OFF"); break;
    case SI_DX_EXP:  snprintf(out, n, "%s", cfg.dxShE == 2 ? "BLINK" : cfg.dxShE ? "ON" : "OFF"); break;
    case SI_DX_SPC:  snprintf(out, n, "%s", cfg.dxShS == 2 ? "BLINK" : cfg.dxShS ? "ON" : "OFF"); break;
    case SI_DX_UNU:  snprintf(out, n, "%s", cfg.dxShU == 2 ? "BLINK" : cfg.dxShU ? "ON" : "OFF"); break;
    case SI_DX_ODX:  snprintf(out, n, "%s", cfg.dxShD == 2 ? "BLINK" : cfg.dxShD ? "ON" : "OFF"); break;
    case SI_DX_OLC:  snprintf(out, n, "%s", cfg.dxShL == 2 ? "BLINK" : cfg.dxShL ? "ON" : "OFF"); break;
    case SI_DX_RUS:  snprintf(out, n, "%s", cfg.dxRus ? "ON" : "OFF"); break;
    case SI_DX_B0: case SI_DX_B1: case SI_DX_B2: case SI_DX_B3: case SI_DX_B4: case SI_DX_B5:
    case SI_DX_B6: case SI_DX_B7: case SI_DX_B8: case SI_DX_B9: case SI_DX_B10: case SI_DX_B11: case SI_DX_B12: case SI_DX_B13:
    case SI_DX_B14: case SI_DX_B15: case SI_DX_B16:
        snprintf(out, n, "%s", (cfg.dxBands >> (id - SI_DX_B0)) & 1 ? "ON" : "OFF"); break;
    case SI_DX_M0: case SI_DX_M1: case SI_DX_M2:
        snprintf(out, n, "%s", (cfg.dxModes >> (id - SI_DX_M0)) & 1 ? "ON" : "OFF"); break;
    case SI_DX_S0: case SI_DX_S1: case SI_DX_S2: case SI_DX_S3: case SI_DX_S4: case SI_DX_S5: case SI_DX_S6: case SI_DX_S7: case SI_DX_S8: case SI_DX_S9:
        snprintf(out, n, "%s", (cfg.dxSub >> (id - SI_DX_S0)) & 1 ? "ON" : "OFF"); break;
    default:        out[0] = '\0';
    }
}

static uint8_t dxNextMode(uint8_t v) { return v == 1 ? 0 : v == 0 ? 2 : 1; }      // ON -> OFF -> BLINK -> ON

static bool tileOn(int id)                                       // a band / mode / submode tile: active = bright green, off = grey
{
    if (id <= SI_DX_B16) return ((cfg.dxBands >> (id - SI_DX_B0)) & 1) != 0;
    if (id <= SI_DX_M2)  return ((cfg.dxModes >> (id - SI_DX_M0)) & 1) != 0;
    return ((cfg.dxSub >> (id - SI_DX_S0)) & 1) != 0;
}
static bool tileDim(int id)                                      // the submodes do not count while Digital is off, the single ones not while "all" is on
{
    if (id < SI_DX_S0 || id > SI_DX_S9) return false;
    return !((cfg.dxModes >> 2) & 1) || (id != SI_DX_S0 && (cfg.dxSub & 1));
}

static void settingsRefreshRows()
{
    if (!setRoot) return;
    for (int i = 0; i < SI_COUNT; i++) {
        if (setTile[i]) {
            const bool on = tileOn(i), dim = tileDim(i);
            lv_obj_set_style_bg_color(setTile[i], lv_color_hex(dim ? 0x1A1D1B : on ? 0x1F7A3C : 0x2B302D), 0);
            lv_obj_set_style_text_color(setTileLbl[i], lv_color_hex(dim ? 0x4A5A4E : on ? 0xFFFFFF : 0x78857C), 0);
            continue;
        }
        if (!setRowVal[i]) continue;
        char v[100];
        settingValueText(i, v, sizeof(v));
        if (IS_REGION_ITEM(i) && setRowName[i]) {                    // region rows: "NAE  New York"
            char nm[28];
            snprintf(nm, sizeof(nm), "%s  %s", cfg.vcReg[i - SI_VC_R0].abbr, cfg.vcReg[i - SI_VC_R0].name);
            lv_label_set_text(setRowName[i], nm);
        }
        // the value gets all the room right of the name; a longer text is cut by hand and ends with "..."
        lv_point_t nsz = { 0, 0 };
        if (setRowName[i]) lv_txt_get_size(&nsz, lv_label_get_text(setRowName[i]), FONT_UNIT, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        const lv_coord_t maxW = (UI_W - 40) - 6 - nsz.x - 10 - 6;    // row width - name margin - name - gap - right margin
        lv_point_t tsz;
        lv_txt_get_size(&tsz, v, FONT_UNIT, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (tsz.x > maxW) {
            size_t len = strlen(v);
            while (len > 1) {
                len--;
                char t[104];
                snprintf(t, sizeof(t), "%.*s...", (int)len, v);
                lv_txt_get_size(&tsz, t, FONT_UNIT, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
                if (tsz.x <= maxW) { strcpy(v, t); break; }
            }
        }
        const bool digOff  = !((cfg.dxModes >> 2) & 1);                                // the Digital mode is off: "all" and the submodes are inactive
        const bool greyed  = (i >= SI_DX_S0 && i <= SI_DX_S9 && digOff) || (i >= SI_DX_S1 && i <= SI_DX_S9 && (cfg.dxSub & 1));   // ... and "all" is on: the single submodes are inactive
        if (setRowName[i]) lv_obj_set_style_text_color(setRowName[i], lv_color_hex(greyed ? 0x4A5A4E : 0xFFFFFF), 0);
        lv_obj_set_style_text_color(setRowVal[i], lv_color_hex(greyed ? 0x4A5A4E : COL_SET_TEXT), 0);
        lv_label_set_long_mode(setRowVal[i], LV_LABEL_LONG_CLIP);
        lv_obj_set_width(setRowVal[i], maxW);
        lv_obj_align(setRowVal[i], LV_ALIGN_RIGHT_MID, -6, 0);
        lv_label_set_text(setRowVal[i], v);
    }
}

static lv_obj_t *setLabel(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *text)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
    lv_label_set_text(l, text);
    return l;
}

static lv_obj_t *setButton(lv_obj_t *parent, const char *text, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                           lv_event_cb_t cb, intptr_t userData)
{
    lv_obj_t *b = lv_obj_create(parent);
    lv_obj_remove_style_all(b);
    lv_obj_set_size(b, w, h);
    lv_obj_set_pos(b, x, y);
    lv_obj_set_style_radius(b, 8, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(COL_SET_ROW), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(COL_SET_BORDER), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(b, 1, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(COL_SET_BORDER), 0);
    lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_t *l = setLabel(b, FONT_UNIT, COL_SET_TEXT, text);
    lv_obj_center(l);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, (void *)userData);
    return b;
}

// ---- touch calibration: three crosses; the raw position of every tap gives the correction of the vertical axis ----
static lv_obj_t *tcalRoot = nullptr, *tcalCross = nullptr, *tcalMsg = nullptr;
static int       tcalStep = 0;
static float     tcalRaw[3];
#define TCAL_X 60                                // the crosses stand on this vertical line

static void tcalShow()
{
    char t[80];
    snprintf(t, sizeof(t), "Touch the centre of\nthe cross (%d/3)", tcalStep + 1);
    lv_label_set_text(tcalMsg, t);
    lv_obj_set_pos(tcalCross, TCAL_X - 11, TOUCH_CAL_Y[tcalStep] - 11);
}

static void tcalClose()
{
    if (tcalRoot) lv_obj_del_async(tcalRoot);
    tcalRoot = nullptr;
    settingsRefreshRows();
}

static void tcalPressCb(lv_event_t *)
{
    if (tcalStep >= 3) return;
    tcalRaw[tcalStep++] = (float)g_rawUy;                         // the position before any correction
    if (tcalStep < 3) { tcalShow(); return; }
    if (tcalRaw[1] - tcalRaw[0] >= 30.0f && tcalRaw[2] - tcalRaw[1] >= 30.0f) {
        for (int i = 0; i < 3; i++) touchCalR[i] = tcalRaw[i];
        touchCalOk = true;
        prefs.begin("spaceclock", false);
        prefs.putFloat("tcal0", tcalRaw[0]); prefs.putFloat("tcal1", tcalRaw[1]); prefs.putFloat("tcal2", tcalRaw[2]);
        prefs.end();
        Serial.printf("[TOUCH] calibrated: raw %.0f %.0f %.0f\n", tcalRaw[0], tcalRaw[1], tcalRaw[2]);
    }
    tcalClose();                                                  // (taps that were too close together are dropped)
}

static void tcalCancelCb(lv_event_t *) { tcalClose(); }

static void tcalResetCb(lv_event_t *)                              // back to the rough default correction
{
    touchCalOk = false;
    prefs.begin("spaceclock", false);
    prefs.remove("tcal0"); prefs.remove("tcal1"); prefs.remove("tcal2");
    prefs.end();
    tcalClose();
}

static void touchCalOpen()
{
    if (tcalRoot) return;
    tcalRoot = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(tcalRoot);
    lv_obj_set_size(tcalRoot, UI_W, UI_H);
    lv_obj_set_pos(tcalRoot, 0, 0);
    lv_obj_set_style_bg_opa(tcalRoot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(tcalRoot, lv_color_hex(0x000000), 0);
    lv_obj_clear_flag(tcalRoot, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(tcalRoot, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(tcalRoot, tcalPressCb, LV_EVENT_PRESSED, nullptr);
    tcalMsg = setLabel(tcalRoot, FONT_UNIT, 0xFFFFFF, "");
    lv_obj_set_pos(tcalMsg, 120, 100);
    tcalCross = lv_obj_create(tcalRoot);                           // a cross of two bars, 23 x 23 px, 3 px thick
    lv_obj_remove_style_all(tcalCross);
    lv_obj_set_size(tcalCross, 23, 23);
    lv_obj_clear_flag(tcalCross, LV_OBJ_FLAG_CLICKABLE);
    for (int k = 0; k < 2; k++) {
        lv_obj_t *bar = lv_obj_create(tcalCross);
        lv_obj_remove_style_all(bar);
        lv_obj_set_size(bar, k ? 3 : 23, k ? 23 : 3);
        lv_obj_set_pos(bar, k ? 10 : 0, k ? 0 : 10);
        lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, 0);
        lv_obj_set_style_bg_color(bar, lv_color_hex(0xFFFFFF), 0);
        lv_obj_clear_flag(bar, LV_OBJ_FLAG_CLICKABLE);
    }
    setButton(tcalRoot, "Cancel", 220, 10, 90, 32, tcalCancelCb, 0);
    setButton(tcalRoot, "Reset", 220, 52, 90, 32, tcalResetCb, 0);
    tcalStep = 0;
    tcalShow();
}

// An invisible clickable strip (it only widens the touch area of a button)
static void setHitArea(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h, lv_event_cb_t cb)
{
    lv_obj_t *a = lv_obj_create(parent);
    lv_obj_remove_style_all(a);
    lv_obj_set_size(a, w, h);
    lv_obj_set_pos(a, x, y);
    lv_obj_clear_flag(a, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(a, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(a, cb, LV_EVENT_CLICKED, (void *)0);
}

static lv_obj_t *setOverlay()
{
    lv_obj_t *o = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(o);
    lv_obj_set_size(o, UI_W, UI_H);
    lv_obj_set_pos(o, 0, 0);
    lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(o, lv_color_hex(COL_SET_SCREEN), 0);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    return o;
}

static void settingsCloseEditor()
{
    if (ovRoot) lv_obj_del_async(ovRoot);
    ovRoot = nullptr;
    edTa = edKb = edRoller = edSlider = edValLbl = edErr = nullptr;
    editItem = -1;
}

static void editorCancelCb(lv_event_t *)
{
    if (editItem == SI_BRIGHT) {                    // undo the live preview
        backlightLevel = brightBackup;
        backlightApplied = -1;
    }
    settingsCloseEditor();
}

// A decimal number typed with the number keyboard: whole text must be a number inside [lo, hi]
static bool parseNumber(const char *t, double lo, double hi, float *out)
{
    char *end = nullptr;
    const double v = strtod(t, &end);
    if (end == t || *end != '\0' || !(v >= lo && v <= hi)) return false;
    *out = (float)(floor(v * 1000.0 + 0.5) / 1000.0);   // 3 decimals
    return true;
}

static void editorError(const char *msg)
{
    if (!edErr) return;
    lv_label_set_text(edErr, msg);
    lv_obj_set_style_text_color(edErr, lv_color_hex(0xFF8A8A), 0);
}

static void openKeyboardEditor(int id);

// OK of the keyboard in the region editor (4 steps: abbreviation, name, latitude, longitude)
static void regionEditorOk(const char *t)
{
    const int id = editItem;
    VcRegion &g = cfg.vcReg[id - SI_VC_R0];
    if (edStep <= 1) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%s", t);
        size_t len = strlen(buf);
        while (len > 0 && buf[len - 1] == ' ') buf[--len] = '\0';
        if (len == 0) { editorError("Invalid: the text must not be empty"); return; }
        if (edStep == 0) snprintf(g.abbr, sizeof(g.abbr), "%s", buf);
        else             snprintf(g.name, sizeof(g.name), "%s", buf);
    } else {
        float v;
        const bool lat = (edStep == 2);
        if (!parseNumber(t, lat ? -90.0 : -180.0, lat ? 90.0 : 180.0, &v)) {
            editorError(lat ? "Invalid: latitude must be -90 ... 90" : "Invalid: longitude must be -180 ... 180");
            return;
        }
        v = floorf(v * 100.0f + 0.5f) / 100.0f;                  // 2 decimals are enough here
        if (lat) g.lat = v; else g.lon = v;
    }
    settingsChanged |= CH_VOACAP;
    settingsSave();
    settingsRefreshRows();
    const int next = (edStep < 3) ? edStep + 1 : -1;
    settingsCloseEditor();
    if (next >= 0) { edStep = next; openKeyboardEditor(id); }   // the next field of the same region
}

// OK of the keyboard (text and number editors)
static void editorKeyboardOkCb(lv_event_t *)
{
    if (!edTa) return;
    const char *t = lv_textarea_get_text(edTa);
    if (IS_REGION_ITEM(editItem)) { regionEditorOk(t); return; }
    switch (editItem) {
    case SI_VC_URL: {
        char buf[sizeof(cfg.vcUrl)];
        snprintf(buf, sizeof(buf), "%s", t);
        size_t len = strlen(buf);
        while (len > 0 && buf[len - 1] == ' ') buf[--len] = '\0';
        snprintf(cfg.vcUrl, sizeof(cfg.vcUrl), "%s", buf);
        settingsChanged |= CH_VOACAP;
        break;
    }
    case SI_VC_POW: {
        float v;
        if (!parseNumber(t, 1.0, 1500.0, &v)) { editorError("Invalid: power must be 1 ... 1500 W"); return; }
        cfg.vcPower = (uint16_t)(v + 0.5f);
        settingsChanged |= CH_VOACAP;
        break;
    }
    case SI_VC_TOA: {
        float v;
        if (!parseNumber(t, 0.0, 60.0, &v)) { editorError("Invalid: angle must be 0 ... 60 whole degrees"); return; }
        cfg.vcToa = floorf(v + 0.5f);                  // whole degrees
        settingsChanged |= CH_VOACAP;
        break;
    }
    case SI_SSID: snprintf(cfg.ssid, sizeof(cfg.ssid), "%s", t); wifiSsidMenu = true; wifiReconnect = true; settingsChanged |= CH_WIFI; break;
    case SI_PASS: snprintf(cfg.pass, sizeof(cfg.pass), "%s", t); wifiPassMenu = true; wifiReconnect = true; settingsChanged |= CH_WIFI; break;
    case SI_DX_HOST:
    case SI_DX_FLT:
    case SI_DX_CALL: {
        char buf[40];
        snprintf(buf, sizeof(buf), "%s", t);
        size_t len = strlen(buf);
        while (len > 0 && buf[len - 1] == ' ') buf[--len] = '\0';
        if (editItem == SI_DX_CALL || editItem == SI_DX_FLT) for (size_t i = 0; i < len; i++) buf[i] = (char)toupper((unsigned char)buf[i]);
        if (editItem == SI_DX_HOST) {
            if (len == 0) { editorError("Invalid: the host must not be empty"); return; }
            snprintf(cfg.dxHost, sizeof(cfg.dxHost), "%s", buf);
        } else if (editItem == SI_DX_FLT) snprintf(cfg.dxFlt, sizeof(cfg.dxFlt), "%s", buf);
        else snprintf(cfg.dxCall, sizeof(cfg.dxCall), "%s", buf);
        dxcRestart = true;
        break;
    }
    case SI_DX_PORT: {
        float v;
        if (!parseNumber(t, 1.0, 65535.0, &v)) { editorError("Invalid: port must be 1 ... 65535"); return; }
        cfg.dxPort = (uint16_t)(v + 0.5f);
        dxcRestart = true;
        break;
    }
    case SI_DX_INT: {
        float v;
        if (!parseNumber(t, 30.0, 3600.0, &v)) { editorError("Invalid: 30 ... 3600 s"); return; }
        cfg.dxInt = (uint16_t)(v + 0.5f);
        break;
    }
    case SI_DX_AGE: {
        float v;
        if (!parseNumber(t, 1.0, 720.0, &v)) { editorError("Invalid: 1 ... 720 min"); return; }
        cfg.dxAge = (uint16_t)(v + 0.5f);
        break;
    }
    case SI_DX_HIST: {
        float v;
        if (!parseNumber(t, 1.0, 40.0, &v)) { editorError("Invalid: 1 ... 40"); return; }
        cfg.dxHist = (uint8_t)(v + 0.5f);
        dxHistTrim();
        break;
    }
    case SI_LAT:
    case SI_LON: {
        float v;
        const bool lat = (editItem == SI_LAT);
        if (!parseNumber(t, lat ? -90.0 : -180.0, lat ? 90.0 : 180.0, &v)) {
            if (edErr) {
                lv_label_set_text(edErr, lat ? "Invalid: latitude must be -90 ... 90" : "Invalid: longitude must be -180 ... 180");
                lv_obj_set_style_text_color(edErr, lv_color_hex(0xFF8A8A), 0);
            }
            return;                                 // stay in the editor
        }
        if (lat) cfg.lat = v; else cfg.lon = v;
        settingsChanged |= CH_QTH;
        break;
    }
    default: break;
    }
    settingsSave();
    settingsRefreshRows();
    settingsCloseEditor();
}

// OK of the picker (time zone, stations, hours)
static void editorPickerOkCb(lv_event_t *)
{
    if (!edRoller) return;
    const int sel = (int)lv_roller_get_selected(edRoller);
    switch (editItem) {
    case SI_TZ:
        if (sel >= 0 && sel < (int)TZ_COUNT) {
            cfg.tz = (uint8_t)sel;
            setenv("TZ", TZ_LOCAL_STRING, 1);        // takes effect at once (local clock, download window)
            tzset();
        }
        break;
    case SI_ST1: if (sel >= 0 && sel < (int)IONO_COUNT) { snprintf(cfg.stPrimary, sizeof(cfg.stPrimary), "%s", ionoStation[sel].code); settingsChanged |= CH_STATION; } break;
    case SI_ST2: if (sel >= 0 && sel < (int)IONO_COUNT) { snprintf(cfg.stBackup,  sizeof(cfg.stBackup),  "%s", ionoStation[sel].code); settingsChanged |= CH_STATION; } break;
    case SI_ON:  cfg.onHour  = (uint8_t)sel; break;
    case SI_OFF: cfg.offHour = (uint8_t)sel; break;
    case SI_VC_MODE: if (sel >= 0 && sel < (int)VC_MODE_COUNT) { cfg.vcMode = (uint8_t)sel; settingsChanged |= CH_VOACAP; } break;
    default: break;
    }
    settingsSave();
    settingsRefreshRows();
    settingsCloseEditor();
}

static void editorBrightnessOkCb(lv_event_t *)
{
    settingsSave();                                  // the live value is already in backlightLevel
    settingsRefreshRows();
    settingsCloseEditor();
}

static void editorSliderCb(lv_event_t *)
{
    if (!edSlider) return;
    const int pct = lv_slider_get_value(edSlider);
    backlightLevel = (pct * 255) / 100;
    if (backlightLevel < BACKLIGHT_MIN) backlightLevel = BACKLIGHT_MIN;
    backlightApplied = -1;                           // applied by updateBacklight() in the main loop
    char b[12];
    snprintf(b, sizeof(b), "%d %%", pct);
    if (edValLbl) lv_label_set_text(edValLbl, b);
}

#define KB_H_TEXT  150                           // px: height of the text keyboard (was 115)
#define KB_H_NUM   150                           // px: height of the numeric keyboard (was 120)

static void styleKeyboard(lv_obj_t *kb)
{
    lv_obj_set_style_bg_color(kb, lv_color_hex(COL_SET_SCREEN), 0);
    lv_obj_set_style_bg_color(kb, lv_color_hex(COL_SET_BG), LV_PART_ITEMS);
    lv_obj_set_style_text_color(kb, lv_color_hex(0xFFFFFF), LV_PART_ITEMS);
    lv_obj_set_style_border_color(kb, lv_color_hex(COL_SET_BORDER), LV_PART_ITEMS);
    lv_obj_set_style_border_width(kb, 1, LV_PART_ITEMS);
    lv_obj_set_style_bg_color(kb, lv_color_hex(COL_SET_BORDER), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_set_style_bg_color(kb, lv_color_hex(COL_SET_ROW), LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(kb, lv_color_hex(0xFFD400), LV_PART_ITEMS | LV_STATE_CHECKED);   // function keys (ABC, 1#, arrows, OK) in yellow
    lv_obj_set_style_text_color(kb, lv_color_hex(0xFFD400), LV_PART_ITEMS | LV_STATE_CHECKED | LV_STATE_PRESSED);
}

// The callsign filter: capital letters only (the lower case page is switched back at once; "1#" still gives * and ?)
static void kbUpperOnlyCb(lv_event_t *e)
{
    lv_obj_t *kb = lv_event_get_target(e);
    if (lv_keyboard_get_mode(kb) == LV_KEYBOARD_MODE_TEXT_LOWER) lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_UPPER);
}

// Text (SSID, password) or number (QTH) editor with the on-screen keyboard
static void openKeyboardEditor(int id)
{
    editItem = id;
    ovRoot = setOverlay();
    const bool region = IS_REGION_ITEM(id);
    const bool number = region ? (edStep >= 2) : (id == SI_LAT || id == SI_LON || id == SI_VC_POW || id == SI_VC_TOA || id == SI_DX_PORT || id == SI_DX_INT || id == SI_DX_AGE || id == SI_DX_HIST);

    edTa = lv_textarea_create(ovRoot);
    lv_obj_set_pos(edTa, 6, 22);
    lv_obj_set_size(edTa, 186, 40);
    lv_textarea_set_one_line(edTa, true);
    lv_obj_set_height(edTa, 40);                       // one-line mode resets the height to the content (30 px): set it again
    lv_obj_set_style_text_font(edTa, FONT_UNIT, 0);
    lv_obj_set_style_bg_color(edTa, lv_color_hex(0x000000), 0);
    lv_obj_set_style_text_color(edTa, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_color(edTa, lv_color_hex(COL_SET_BORDER), 0);
    lv_obj_set_style_border_width(edTa, 1, 0);
    lv_obj_set_style_bg_opa(edTa, LV_OPA_TRANSP, LV_PART_CURSOR);                 // the text cursor (a white vertical bar, 1 px): the default theme draws it only in the focused state,
    lv_obj_set_style_border_width(edTa, 1, LV_PART_CURSOR);                       // and this textarea is never focused (no input group)
    lv_obj_set_style_border_side(edTa, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR);
    lv_obj_set_style_border_color(edTa, lv_color_hex(0xFFFFFF), LV_PART_CURSOR);
    lv_obj_set_style_border_opa(edTa, LV_OPA_COVER, LV_PART_CURSOR);
    if (number) lv_textarea_set_accepted_chars(edTa, "0123456789.-");
    char cur[70] = "";
    switch (id) {
    case SI_SSID: snprintf(cur, sizeof(cur), "%s", cfg.ssid); lv_textarea_set_max_length(edTa, 32); break;
    case SI_PASS: snprintf(cur, sizeof(cur), "%s", cfg.pass); lv_textarea_set_max_length(edTa, 64); break;
    case SI_LAT:  snprintf(cur, sizeof(cur), "%.3f", cfg.lat); lv_textarea_set_max_length(edTa, 9); break;
    case SI_LON:  snprintf(cur, sizeof(cur), "%.3f", cfg.lon); lv_textarea_set_max_length(edTa, 9); break;
    case SI_VC_URL: snprintf(cur, sizeof(cur), "%.69s", cfg.vcUrl); lv_textarea_set_max_length(edTa, sizeof(cfg.vcUrl) - 1); break;
    case SI_DX_HOST: snprintf(cur, sizeof(cur), "%s", cfg.dxHost); lv_textarea_set_max_length(edTa, sizeof(cfg.dxHost) - 1); break;
    case SI_DX_CALL: snprintf(cur, sizeof(cur), "%s", cfg.dxCall); lv_textarea_set_max_length(edTa, sizeof(cfg.dxCall) - 1); break;
    case SI_DX_FLT:  snprintf(cur, sizeof(cur), "%s", cfg.dxFlt);  lv_textarea_set_max_length(edTa, sizeof(cfg.dxFlt) - 1); break;
    case SI_DX_PORT: snprintf(cur, sizeof(cur), "%d", (int)cfg.dxPort); lv_textarea_set_max_length(edTa, 5); break;
    case SI_DX_INT:  snprintf(cur, sizeof(cur), "%d", (int)cfg.dxInt);  lv_textarea_set_max_length(edTa, 4); break;
    case SI_DX_AGE:  snprintf(cur, sizeof(cur), "%d", (int)cfg.dxAge);  lv_textarea_set_max_length(edTa, 3); break;
    case SI_DX_HIST: snprintf(cur, sizeof(cur), "%d", (int)cfg.dxHist); lv_textarea_set_max_length(edTa, 2); break;
    case SI_VC_POW: snprintf(cur, sizeof(cur), "%d", (int)cfg.vcPower); lv_textarea_set_max_length(edTa, 4); break;
    case SI_VC_TOA: snprintf(cur, sizeof(cur), "%d", (int)lroundf(cfg.vcToa)); lv_textarea_set_max_length(edTa, 2); break;
    default:
        if (region) {
            const VcRegion &g = cfg.vcReg[id - SI_VC_R0];
            switch (edStep) {
            case 0: snprintf(cur, sizeof(cur), "%s", g.abbr); lv_textarea_set_max_length(edTa, sizeof(g.abbr) - 1); break;
            case 1: snprintf(cur, sizeof(cur), "%s", g.name); lv_textarea_set_max_length(edTa, sizeof(g.name) - 1); break;
            case 2: snprintf(cur, sizeof(cur), "%.2f", g.lat); lv_textarea_set_max_length(edTa, 7); break;
            default: snprintf(cur, sizeof(cur), "%.2f", g.lon); lv_textarea_set_max_length(edTa, 7); break;
            }
        }
        break;
    }
    lv_textarea_set_text(edTa, cur);

    setButton(ovRoot, "OK", 196, 22, 56, 40, editorKeyboardOkCb, 0);
    setButton(ovRoot, "Cancel", 256, 22, 58, 40, editorCancelCb, 0);
    // invisible touch extensions: the buttons react 10 px lower, too
    setHitArea(ovRoot, 196, 22 + 40, 56, 10, editorKeyboardOkCb);
    setHitArea(ovRoot, 256, 22 + 40, 58, 10, editorCancelCb);

    edKb = lv_keyboard_create(ovRoot);
    lv_obj_set_size(edKb, UI_W, number ? KB_H_NUM : KB_H_TEXT);   // height of the keyboard (4 rows)
    lv_obj_set_pos(edKb, 0, 0); 
    lv_obj_set_style_pad_all(edKb, 2, 0);
    lv_obj_set_style_pad_gap(edKb, 2, 0);
    lv_keyboard_set_mode(edKb, number ? LV_KEYBOARD_MODE_NUMBER : ((region && edStep == 0) || id == SI_DX_CALL || id == SI_DX_FLT ? LV_KEYBOARD_MODE_TEXT_UPPER : LV_KEYBOARD_MODE_TEXT_LOWER));
    lv_keyboard_set_textarea(edKb, edTa);
    styleKeyboard(edKb);
    if (id == SI_DX_FLT) lv_obj_add_event_cb(edKb, kbUpperOnlyCb, LV_EVENT_VALUE_CHANGED, nullptr);   // after the default handler of the keyboard
    lv_obj_add_event_cb(edKb, editorKeyboardOkCb, LV_EVENT_READY, nullptr);

    // one line under the text box: what is edited (turns red when a number is invalid)
    char hintBuf[64];
    const char *hint;
    if (region) {
        static const char *const stepHint[4] = { "%s: abbreviation (max 4 letters)", "%s: name (max 15 characters)",
                                                 "%s: latitude, decimal, e.g. 40.71", "%s: longitude, decimal, e.g. -74.01" };
        snprintf(hintBuf, sizeof(hintBuf), stepHint[edStep], cfg.vcReg[id - SI_VC_R0].abbr);
        hint = hintBuf;
    } else {
        hint = (id == SI_SSID) ? "WiFi SSID" : (id == SI_PASS) ? "WiFi password" :
               (id == SI_LAT) ? "QTH latitude, decimal, e.g. 50.040" : (id == SI_LON) ? "QTH longitude, decimal, e.g. 19.950" :
               (id == SI_VC_URL) ? "VOACAP server URL (http:// or https://)" : (id == SI_VC_POW) ? "Transmitter power [W], 1 ... 1500" :
               (id == SI_DX_HOST) ? "DX cluster host (telnet), e.g. dxc.ve7cc.net" : (id == SI_DX_PORT) ? "DX cluster port, 1 ... 65535" :
               (id == SI_DX_CALL) ? "Your callsign (the cluster asks for it to log in)" : (id == SI_DX_INT) ? "Update every [s], 30 ... 3600" :
               (id == SI_DX_AGE) ? "Show spots not older than [min], 1 ... 720" :
               (id == SI_DX_HIST) ? "History pages, 1 ... 40 (4 spots per page, 1 = no history)" :
               (id == SI_DX_FLT) ? "Only these calls: SP9, =G1ABB, G1A?? or G1*, separated by spaces; empty = all" :
               "Minimum take-off angle [deg], 0 ... 60";
    }
    edErr = setLabel(ovRoot, FONT_SMALL, COL_SET_TEXT, hint);
    lv_obj_set_pos(edErr, 10, 70); //Position of comment below imput field
}

// Roller picker (time zone, ionosonde stations, hours)
static void openPicker(int id)
{
    editItem = id;
    ovRoot = setOverlay();
    lv_obj_set_pos(setLabel(ovRoot, FONT_STAT, COL_SET_TEXT, settingName[id]), 14, 8);

    String opts;
    int sel = 0;
    char buf[48];
    switch (id) {
    case SI_TZ:
        for (size_t i = 0; i < TZ_COUNT; i++) { if (i) opts += "\n"; opts += tzCity[i].name; }
        sel = cfg.tz;
        break;
    case SI_ST1:
    case SI_ST2: {
        const char *cur = (id == SI_ST1) ? cfg.stPrimary : cfg.stBackup;
        for (size_t i = 0; i < IONO_COUNT; i++) {
            snprintf(buf, sizeof(buf), "%s (%s)", ionoStation[i].name, ionoStation[i].code);
            if (i) opts += "\n";
            opts += buf;
            if (strcmp(ionoStation[i].code, cur) == 0) sel = (int)i;
        }
        break;
    }
    case SI_VC_MODE:
        for (size_t i = 0; i < VC_MODE_COUNT; i++) { if (i) opts += "\n"; opts += vcMode[i].name; }
        sel = cfg.vcMode;
        break;
    default:                                          // SI_ON / SI_OFF: hours 00:00 ... 23:00
        for (int h = 0; h < 24; h++) { snprintf(buf, sizeof(buf), "%s%02d:00", h ? "\n" : "", h); opts += buf; }
        sel = (id == SI_ON) ? cfg.onHour : cfg.offHour;
        break;
    }

    edRoller = lv_roller_create(ovRoot);
    lv_roller_set_options(edRoller, opts.c_str(), LV_ROLLER_MODE_NORMAL);
    lv_roller_set_visible_row_count(edRoller, 5);
    lv_obj_set_width(edRoller, UI_W - 24);
    lv_obj_set_pos(edRoller, 12, 34);
    lv_obj_set_style_text_font(edRoller, FONT_UNIT, LV_PART_MAIN);
    lv_obj_set_style_text_font(edRoller, FONT_UNIT, LV_PART_SELECTED);
    lv_obj_set_style_text_line_space(edRoller, 9, LV_PART_MAIN);
    lv_obj_set_style_bg_color(edRoller, lv_color_hex(COL_SET_BG), LV_PART_MAIN);
    lv_obj_set_style_text_color(edRoller, lv_color_hex(COL_SET_TEXT), LV_PART_MAIN);
    lv_obj_set_style_border_color(edRoller, lv_color_hex(COL_SET_BORDER), LV_PART_MAIN);
    lv_obj_set_style_bg_color(edRoller, lv_color_hex(COL_SET_ROW), LV_PART_SELECTED);
    lv_obj_set_style_text_color(edRoller, lv_color_hex(0xFFFFFF), LV_PART_SELECTED);
    lv_roller_set_selected(edRoller, (uint16_t)sel, LV_ANIM_OFF);

    setButton(ovRoot, "Cancel", 20, 198, 130, 34, editorCancelCb, 0);
    setButton(ovRoot, "OK",    170, 198, 130, 34, editorPickerOkCb, 0);
}

// Brightness: slider with a live preview
static void openBrightness()
{
    editItem = SI_BRIGHT;
    brightBackup = backlightLevel;
    ovRoot = setOverlay();
    lv_obj_set_pos(setLabel(ovRoot, FONT_STAT, COL_SET_TEXT, settingName[SI_BRIGHT]), 14, 8);

    const int pct = (backlightLevel * 100 + 127) / 255;
    char b[12];
    snprintf(b, sizeof(b), "%d %%", pct);
    edValLbl = setLabel(ovRoot, FONT_CLOCK, 0xFFFFFF, b);
    lv_obj_align(edValLbl, LV_ALIGN_TOP_MID, 0, 56);

    edSlider = lv_slider_create(ovRoot);
    lv_obj_set_size(edSlider, UI_W - 80, 16);
    lv_obj_set_pos(edSlider, 40, 140);
    lv_slider_set_range(edSlider, 10, 100);
    lv_slider_set_value(edSlider, pct < 10 ? 10 : pct, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(edSlider, lv_color_hex(COL_SET_BG), LV_PART_MAIN);
    lv_obj_set_style_bg_color(edSlider, lv_color_hex(COL_SET_BORDER), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(edSlider, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
    lv_obj_add_event_cb(edSlider, editorSliderCb, LV_EVENT_VALUE_CHANGED, nullptr);

    setButton(ovRoot, "Cancel", 20, 198, 130, 34, editorCancelCb, 0);
    setButton(ovRoot, "OK",    170, 198, 130, 34, editorBrightnessOkCb, 0);
}

static void settingActivate(int id)
{
    switch (id) {
    case SI_SSID: case SI_PASS: case SI_LAT: case SI_LON: case SI_VC_URL: case SI_VC_POW: case SI_VC_TOA:
    case SI_DX_HOST: case SI_DX_PORT: case SI_DX_CALL: case SI_DX_INT: case SI_DX_AGE: case SI_DX_HIST: case SI_DX_FLT:
        edStep = 0; openKeyboardEditor(id); break;
    case SI_DX_B0: case SI_DX_B1: case SI_DX_B2: case SI_DX_B3: case SI_DX_B4: case SI_DX_B5:
    case SI_DX_B6: case SI_DX_B7: case SI_DX_B8: case SI_DX_B9: case SI_DX_B10: case SI_DX_B11: case SI_DX_B12: case SI_DX_B13:
    case SI_DX_B14: case SI_DX_B15: case SI_DX_B16:
        cfg.dxBands ^= (uint32_t)(1u << (id - SI_DX_B0)); settingsSave(); settingsRefreshRows(); break;
    // ON -> OFF -> BLINK (shown, the callsign blinks) -> ON
    case SI_DX_ACT: cfg.dxShA = dxNextMode(cfg.dxShA); settingsSave(); settingsRefreshRows(); break;
    case SI_DX_EXP: cfg.dxShE = dxNextMode(cfg.dxShE); settingsSave(); settingsRefreshRows(); break;
    case SI_DX_SPC: cfg.dxShS = dxNextMode(cfg.dxShS); settingsSave(); settingsRefreshRows(); break;
    case SI_DX_UNU: cfg.dxShU = dxNextMode(cfg.dxShU); settingsSave(); settingsRefreshRows(); break;
    case SI_DX_ODX: cfg.dxShD = dxNextMode(cfg.dxShD); settingsSave(); settingsRefreshRows(); break;
    case SI_DX_OLC: cfg.dxShL = dxNextMode(cfg.dxShL); settingsSave(); settingsRefreshRows(); break;
    case SI_DX_RUS: cfg.dxRus ^= 1; settingsSave(); settingsRefreshRows(); break;
    case SI_DX_M0: case SI_DX_M1: case SI_DX_M2:
        cfg.dxModes ^= (uint8_t)(1u << (id - SI_DX_M0)); settingsSave(); settingsRefreshRows(); break;
    case SI_DX_S0: case SI_DX_S1: case SI_DX_S2: case SI_DX_S3: case SI_DX_S4: case SI_DX_S5: case SI_DX_S6: case SI_DX_S7: case SI_DX_S8: case SI_DX_S9:
        if (!((cfg.dxModes >> 2) & 1)) break;                           // inactive (greyed) while the Digital mode is off
        if (id != SI_DX_S0 && (cfg.dxSub & 1)) break;                   // inactive (greyed) while "all" is on
        cfg.dxSub ^= (uint16_t)(1u << (id - SI_DX_S0)); settingsSave(); settingsRefreshRows(); break;
    case SI_VC_R0: case SI_VC_R1: case SI_VC_R2: case SI_VC_R3: case SI_VC_R4: case SI_VC_R5:
        edStep = 0; openKeyboardEditor(id); break;                      // abbreviation -> name -> latitude -> longitude
    case SI_BRIGHT: openBrightness(); break;
    case SI_TZ: case SI_ST1: case SI_ST2: case SI_ON: case SI_OFF: case SI_VC_MODE: openPicker(id); break;
    case SI_ES:    cfg.esNA = cfg.esNA ? 0 : 1;       settingsChanged |= CH_ES;    settingsSave(); settingsRefreshRows(); break;
    case SI_STORM: cfg.stormOn = cfg.stormOn ? 0 : 1; settingsChanged |= CH_STORM; settingsSave(); settingsRefreshRows(); break;
    case SI_TCAL:  touchCalOpen(); break;
    case SI_DXC:   cfg.dxcOn = cfg.dxcOn ? 0 : 1;     settingsChanged |= CH_DXC; settingsSave(); settingsRefreshRows();
                   if (!cfg.dxcOn && bottomPage == 2) { bottomPage = 0; maximApply(); }    // the page is gone from the loop
                   break;
    default: break;
    }
}

static void settingRowCb(lv_event_t *e)
{
    if (ovRoot) return;                               // an editor is open
    settingActivate((int)(intptr_t)lv_event_get_user_data(e));
}

// Leaves the menu. applyNet: repeat the downloads that depend on what was changed
static void settingsClose(bool applyNet)
{
    if (!settingsOpen) return;
    settingsCloseEditor();
    if (setRoot) lv_obj_del_async(setRoot);
    setRoot = nullptr;
    setPageBox = nullptr;                        // deleted together with setRoot
    for (int i = 0; i < SI_COUNT; i++) { setRowVal[i] = nullptr; setRowName[i] = nullptr; setTile[i] = nullptr; setTileLbl[i] = nullptr; }
    settingsOpen = false;
    if (setMenu == 2) dxcRestart = true;                          // the filters / the host may have changed
    if (touchIndev) lv_indev_enable(touchIndev, false);
    touchIgnore = true;                               // the finger that pressed "Back" must not act on the diagnostic screen
    if (applyNet && settingsChanged) {
        uint32_t req = 0;
        if (settingsChanged & CH_WIFI)             req |= REQ_NTP | REQ_IONO | REQ_INDICES;
        if (settingsChanged & CH_STATION)          req |= REQ_IONO;
        if (settingsChanged & CH_ES)               req |= REQ_INDICES;
        if (settingsChanged & (CH_QTH | CH_STORM)) req |= REQ_STORM;
        if (settingsChanged & CH_DXC)              req |= REQ_INDICES;      // connects the WiFi for good (switched on) or lets the session turn it off
        if (settingsChanged & (CH_VOACAP | CH_QTH)) {             // new target / link / home position: the old chart data are void,
            portENTER_CRITICAL(&g_mux);                            // they are downloaded again as soon as the chart page is shown
            for (int r = 0; r < VC_REGIONS; r++) g_vc[r].valid = false;
            portEXIT_CRITICAL(&g_mux);
        }
        if (req) requestNet(req);
    }
    settingsChanged = 0;
    lv_obj_invalidate(lv_scr_act());
}

static void settingsForceClose() { settingsClose(false); }

static void settingsBackCb(lv_event_t *)
{
    if (ovRoot) return;
    settingsClose(true);
}

static void settingsBuildPage();

// The DX spots settings: pages 3 and 4 hold the bands, the modes and the submodes as tiles, the others are rows
#define DX_PAGES     5
#define DX_TILE_PAGE 2                  // pages 3 and 4 (index 2 and 3) are tiles
static void dxPageRows(int page, int &from, int &to)
{
    switch (page) {
    case 0:  from = SI_DX_HOST; to = SI_DX_HIST + 1; break;
    case 1:  from = SI_DX_ACT;  to = SI_DX_OLC + 1;  break;
    case 2:  from = SI_DX_B0;   to = SI_DX_B16 + 1;  break;       // the bands (tiles)
    case 3:  from = SI_DX_M0;   to = SI_DX_S9 + 1;   break;       // the modes and the submodes (tiles)
    default: from = SI_DX_FLT;  to = SI_COUNT;       break;       // the callsign filter (+ the Russian prefixes)
    }
}

static int setPages() { return setMenu == 0 ? SET_PAGES : setMenu == 1 ? 2 : DX_PAGES; }

static void settingsPrevCb(lv_event_t *)
{
    if (ovRoot) return;
    setPage = (setPage + setPages() - 1) % setPages();
    settingsBuildPage();
}

static void settingsPageCb(lv_event_t *)
{
    if (ovRoot) return;
    setPage = (setPage + 1) % setPages();
    settingsBuildPage();
}

// The tiles of a page: two sizes only (narrow, wide), every line centred, 4 lines spread over the page
struct TileSpec { int8_t id; const char *name; bool wide; };
static void dxBuildTiles(int page)
{
    static const TileSpec bands[4][5] = {
        { { SI_DX_B0, "<160M", true }, { SI_DX_B1, "160M", false }, { SI_DX_B2, "80M", false }, { SI_DX_B3, "60M", false }, { -1, "", false } },
        { { SI_DX_B4, "40M", false }, { SI_DX_B5, "30M", false }, { SI_DX_B6, "20M", false }, { SI_DX_B7, "17M", false }, { SI_DX_B8, "15M", false } },
        { { SI_DX_B9, "12M", false }, { SI_DX_B10, "10M", false }, { SI_DX_B11, "6M", false }, { SI_DX_B12, "4M", false }, { -1, "", false } },
        { { SI_DX_B13, "2M", false }, { SI_DX_B15, "70CM", true }, { SI_DX_B16, "33CM+", true }, { -1, "", false }, { -1, "", false } } };
    static const TileSpec modes[4][5] = {
        { { SI_DX_M0, "CW", false }, { SI_DX_M1, "SSB", false }, { SI_DX_M2, "DIGITAL", true }, { -1, "", false }, { -1, "", false } },
        { { SI_DX_S0, "ALL DIG", true }, { SI_DX_S1, "FT4", false }, { SI_DX_S2, "FT8", false }, { SI_DX_S3, "RTTY", false }, { -1, "", false } },
        { { SI_DX_S4, "MFSK", false }, { SI_DX_S5, "SSTV", false }, { SI_DX_S6, "HELL", false }, { SI_DX_S7, "PSK", false }, { -1, "", false } },
        { { SI_DX_S8, "WSPR", false }, { SI_DX_S9, "OTHER", true }, { -1, "", false }, { -1, "", false }, { -1, "", false } } };
    const TileSpec (*spec)[5] = (page == DX_TILE_PAGE) ? bands : modes;
    const int wNarrow = 48, wWide = 64, gap = 4, tileH = SET_ROW_H, y0 = 38, pitch = 40;     // 4 lines: y 38, 78, 118, 158
    for (int r = 0; r < 4; r++) {
        int total = -gap;                                         // the width of the line, to centre it
        for (int c = 0; c < 5 && spec[r][c].id >= 0; c++) total += (spec[r][c].wide ? wWide : wNarrow) + gap;
        int x = (UI_W - total) / 2;
        for (int c = 0; c < 5 && spec[r][c].id >= 0; c++) {
            const TileSpec &ts = spec[r][c];
            const int w = ts.wide ? wWide : wNarrow;
            lv_obj_t *t = lv_obj_create(setPageBox);
            lv_obj_remove_style_all(t);
            lv_obj_set_size(t, w, tileH);
            lv_obj_set_pos(t, x, y0 + r * pitch);
            lv_obj_set_style_radius(t, 7, 0);
            lv_obj_set_style_bg_opa(t, LV_OPA_COVER, 0);
            lv_obj_clear_flag(t, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(t, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(t, settingRowCb, LV_EVENT_CLICKED, (void *)(intptr_t)ts.id);
            lv_obj_t *l = setLabel(t, FONT_UNIT, 0xFFFFFF, ts.name);
            lv_obj_center(l);
            setTile[ts.id] = t;
            setTileLbl[ts.id] = l;
            x += w + gap;
        }
    }
}

// Builds the current page of the menu: title "Settings (n/2)", its rows and the two buttons
static void settingsBuildPage()
{
    if (!setRoot) return;
    for (int i = 0; i < SI_COUNT; i++) { setRowVal[i] = nullptr; setRowName[i] = nullptr; setTile[i] = nullptr; setTileLbl[i] = nullptr; }
    if (setPageBox) lv_obj_del_async(setPageBox);    // the old page goes away after this event is handled
    setPageBox = lv_obj_create(setRoot);
    lv_obj_remove_style_all(setPageBox);
    lv_obj_set_size(setPageBox, UI_W, UI_H);
    lv_obj_set_pos(setPageBox, 0, 0);
    lv_obj_clear_flag(setPageBox, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(setPageBox, LV_OBJ_FLAG_CLICKABLE);

    char t[32];
    snprintf(t, sizeof(t), setMenu == 2 ? "DX spots settings (%d/%d)" : setMenu ? "Settings VOACAP (%d/%d)" : "Settings (%d/%d)", setPage + 1, setPages());
    lv_obj_t *title = setLabel(setPageBox, FONT_STAT, COL_SET_TEXT, t);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 10);

    lv_obj_t *list = lv_obj_create(setPageBox);                  // the rows of this page (no scrolling)
    lv_obj_remove_style_all(list);
    lv_obj_set_size(list, UI_W - 40, SET_LIST_H);
    lv_obj_set_pos(list, 20, SET_LIST_Y);
    lv_obj_clear_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(list, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 0, 0);
    const bool tilePage = (setMenu == 2 && (setPage == DX_TILE_PAGE || setPage == DX_TILE_PAGE + 1));    // the bands / the modes as tiles
    int rowFrom, rowTo;                                           // the rows of this page of the current menu
    if (setMenu == 0) { rowFrom = setPage * SET_PER_PAGE; rowTo = rowFrom + SET_PER_PAGE; if (rowTo > SI_VC_URL) rowTo = SI_VC_URL; }
    else if (setMenu == 2) dxPageRows(setPage, rowFrom, rowTo);
    else if (setPage == 0) { rowFrom = SI_VC_URL; rowTo = SI_VC_TOA + 1; }
    else                   { rowFrom = SI_VC_R0;  rowTo = SI_VC_R5 + 1; }
    for (int i = rowFrom; i < rowTo; i++) {
        if (tilePage) break;                                           // the tiles are made below
        const bool rusRow = (i == SI_DX_RUS);                          // not in the list: it stands under the hint text of the filter
        lv_obj_t *row = lv_obj_create(rusRow ? setPageBox : list);
        lv_obj_remove_style_all(row);
        lv_obj_set_size(row, rusRow ? UI_W - 40 : lv_pct(100), SET_ROW_H);
        if (rusRow) lv_obj_set_pos(row, 20, SET_LIST_Y + SET_ROW_H + 10 + 6 * lv_font_get_line_height(FONT_UNIT) - 2);
        lv_obj_set_style_radius(row, 6, 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_STATE_PRESSED);
        lv_obj_set_style_bg_color(row, lv_color_hex(COL_SET_ROW), LV_STATE_PRESSED);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_border_side(row, LV_BORDER_SIDE_BOTTOM, 0);
        lv_obj_set_style_border_color(row, lv_color_hex(0x145A2A), 0);
        lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        const bool narrowHit = (setMenu == 2 && i != SI_DX_HOST);     // the DX spots rows react only near the right edge (not the cluster host)
        if (!narrowHit) lv_obj_add_flag(row, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_t *nm = setLabel(row, FONT_UNIT, 0xFFFFFF, settingName[i]);
        lv_obj_align(nm, LV_ALIGN_LEFT_MID, 6, 0);
        setRowName[i] = nm;
        lv_obj_t *val = setLabel(row, FONT_UNIT, COL_SET_TEXT, "");
        // one line: a longer text is cut off with "..." (it was wrapped to 3 lines); the server URL gets 9 more characters of room
        const int valW = 150 + ((i == SI_VC_URL) ? 9 * (int)lv_font_get_glyph_width(FONT_UNIT, 'e', 0) : 0);
        lv_obj_set_size(val, valW, lv_font_get_line_height(FONT_UNIT));
        lv_label_set_long_mode(val, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_align(val, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_align(val, LV_ALIGN_RIGHT_MID, -6, 0);
        setRowVal[i] = val;
        if (narrowHit) {                                              // an invisible touch area: the last DX_HIT_W pixels of the row
            lv_obj_t *hit = lv_obj_create(row);
            lv_obj_remove_style_all(hit);
            lv_obj_set_size(hit, DX_HIT_W, SET_ROW_H);
            lv_obj_align(hit, LV_ALIGN_RIGHT_MID, 0, 0);
            lv_obj_clear_flag(hit, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_add_flag(hit, LV_OBJ_FLAG_CLICKABLE);
            lv_obj_add_event_cb(hit, settingRowCb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        } else lv_obj_add_event_cb(row, settingRowCb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
    if (tilePage) dxBuildTiles(setPage);
    settingsRefreshRows();
    if (setMenu == 0 && SI_DXC >= rowFrom && SI_DXC < rowTo) {     // the warning under the DX cluster row
        lv_obj_t *w = setLabel(setPageBox, FONT_UNIT, COL_ORANGE_CAPTION,
                               "Warning: the DX spots need a permanent internet connection (WiFi must stay on).");
        lv_label_set_long_mode(w, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(w, UI_W - 48);
        lv_obj_set_pos(w, 24, SET_LIST_Y + (SI_DXC - rowFrom + 1) * SET_ROW_H + 10);
    }

    if (setMenu == 2 && SI_DX_FLT >= rowFrom && SI_DX_FLT < rowTo) {   // how to write the filter (below its row)
        lv_obj_t *w = setLabel(setPageBox, FONT_UNIT, COL_ORANGE_CAPTION,
          "SP9 = calls starting with SP9\n=G8ABC = exactly this call\n? = one character, * = any text\nSeveral callsigns wanted:\nSP9 =G8ABC FC* \n(up to 39 characters)");
        lv_obj_set_pos(w, 24, SET_LIST_Y + (SI_DX_FLT - rowFrom + 1) * SET_ROW_H + 5);   // 5 px higher than the first version: farther from the Russian calls row
    }

    // buttons: the first page "OK" + "next page >", the pages between "< prev" + "next page >", the last page "< prev" + "OK";
    // every button reacts 4 px above its edge, too
    const bool firstPage = (setPage == 0), lastPage = (setPage + 1 >= setPages());
    setButton(setPageBox, firstPage ? "OK" : "< prev", 40, 194, 110, 32, firstPage ? settingsBackCb : settingsPrevCb, 0);
    setHitArea(setPageBox, 40, 190, 110, 4, firstPage ? settingsBackCb : settingsPrevCb);
    setButton(setPageBox, lastPage ? "OK" : "next  >", 170, 194, 110, 32, lastPage ? settingsBackCb : settingsPageCb, 0);
    setHitArea(setPageBox, 170, 190, 110, 4, lastPage ? settingsBackCb : settingsPageCb);
}

static void settingsOpenMenu(int menu)                      // 0 = main menu, 1 = VOACAP menu, 2 = DX cluster menu
{
    if (settingsOpen) return;
    if (touchHeld) { touchGuard = true; g_tdown = false; }   // opened by a long press: the held finger must not press a button of the menu
    setMenu = menu;
    settingsOpen = true;
    settingsChanged = 0;
    lv_indev_enable(touchIndev, true);

    setRoot = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(setRoot);
    lv_obj_set_size(setRoot, UI_W, UI_H);
    lv_obj_set_pos(setRoot, 0, 0);
    lv_obj_set_style_bg_opa(setRoot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(setRoot, lv_color_hex(COL_SET_SCREEN), 0);
    lv_obj_clear_flag(setRoot, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *cap = lv_obj_create(setRoot);                      // green capsule
    lv_obj_remove_style_all(cap);
    lv_obj_set_size(cap, UI_W - 2 * CAP_MARGIN, UI_H - 2 * CAP_MARGIN);
    lv_obj_set_pos(cap, CAP_MARGIN, CAP_MARGIN);
    lv_obj_set_style_radius(cap, CAP_RADIUS, 0);
    lv_obj_set_style_bg_opa(cap, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(cap, lv_color_hex(COL_SET_BG), 0);
    lv_obj_set_style_border_width(cap, 2, 0);
    lv_obj_set_style_border_color(cap, lv_color_hex(COL_SET_BORDER), 0);
    lv_obj_clear_flag(cap, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(cap, LV_OBJ_FLAG_CLICKABLE);

    setPage = 0;
    settingsBuildPage();
}

// ----------------------------------------------------------------------------
//  About screen (navy capsule; any tap closes it)
// ----------------------------------------------------------------------------
static void aboutOpen()
{
    if (aboutShown || settingsOpen) return;
    aboutShown = true;
    lv_obj_t *r = lv_obj_create(lv_scr_act());
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, UI_W, UI_H);
    lv_obj_set_pos(r, 0, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(r, lv_color_hex(COL_SCREEN_BG), 0);
    lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(r, LV_OBJ_FLAG_CLICKABLE);
    aboutObjs[nAbout++] = r;
    lv_obj_t *cap = lv_obj_create(r);
    lv_obj_remove_style_all(cap);
    lv_obj_set_size(cap, UI_W - 2 * CAP_MARGIN, UI_H - 2 * CAP_MARGIN);
    lv_obj_set_pos(cap, CAP_MARGIN, CAP_MARGIN);
    lv_obj_set_style_radius(cap, CAP_RADIUS, 0);
    lv_obj_set_style_bg_opa(cap, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(cap, lv_color_hex(COL_CAP_BG), 0);
    lv_obj_set_style_border_width(cap, 2, 0);
    lv_obj_set_style_border_color(cap, lv_color_hex(COL_CAP_BORDER), 0);
    lv_obj_clear_flag(cap, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_clear_flag(cap, LV_OBJ_FLAG_CLICKABLE);

    // the logo is drawn straight on the capsule (no badge): its background has the colour of the capsule
    static lv_img_dsc_t logoDsc;
    logoDsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    logoDsc.header.always_zero = 0;
    logoDsc.header.w = SC_LOGO_W;
    logoDsc.header.h = SC_LOGO_H;
    logoDsc.data_size = sizeof(sc_logo_map);
    logoDsc.data = sc_logo_map;
    lv_obj_t *img = lv_img_create(lv_scr_act());
    lv_img_set_src(img, &logoDsc);
    lv_obj_set_pos(img, 30, 22);
    aboutObjs[nAbout++] = img;

    // the hands of the logo (the same look as on the main screen, scaled to 68 px); the time of the moment the screen was opened
    {
        static lv_point_t pMin[2], pHour[2];
        const time_t now = time(nullptr);
        if (timeIsValid(now)) {
            struct tm t;
            if (logoLocal) localtime_r(&now, &t); else gmtime_r(&now, &t);
            const float cx = SC_LOGO_W / 2.0f, cy = SC_LOGO_H / 2.0f, half = SC_LOGO_W / 2.0f;
            const float aMin  = (float)t.tm_min * (2.0f * (float)M_PI / 60.0f);
            const float aHour = (float)((t.tm_hour % 12) * 60 + t.tm_min) * (2.0f * (float)M_PI / 720.0f);
            const float lMin = half * 236.0f / 325.0f, lHour = half * 158.0f * 0.8f / 325.0f;
            pMin[0]  = { (lv_coord_t)lroundf(cx), (lv_coord_t)lroundf(cy) };
            pMin[1]  = { (lv_coord_t)lroundf(cx + lMin * sinf(aMin)),   (lv_coord_t)lroundf(cy - lMin * cosf(aMin)) };
            pHour[0] = { (lv_coord_t)lroundf(cx), (lv_coord_t)lroundf(cy) };
            pHour[1] = { (lv_coord_t)lroundf(cx + lHour * sinf(aHour)), (lv_coord_t)lroundf(cy - lHour * cosf(aHour)) };
            struct HandDef { lv_point_t *pts; int w; uint32_t col; lv_opa_t opa; };
            const HandDef H[] = { { pMin, 5, 0x3C9BE0, LV_OPA_50 }, { pMin, 4, 0x3C9BE0, LV_OPA_COVER }, { pHour, 4, 0xFCF0E1, LV_OPA_COVER } };
            for (const HandDef &h : H) {
                lv_obj_t *ln = lv_line_create(lv_scr_act());
                lv_obj_remove_style_all(ln);
                lv_obj_set_pos(ln, 30, 22);                       // the points are relative to the logo
                lv_obj_set_style_line_width(ln, h.w, 0);
                lv_obj_set_style_line_color(ln, lv_color_hex(h.col), 0);
                lv_obj_set_style_line_opa(ln, h.opa, 0);
                lv_obj_set_style_line_rounded(ln, true, 0);
                lv_line_set_points(ln, h.pts, 2);
                aboutObjs[nAbout++] = ln;
            }
            lv_obj_t *hub = lv_obj_create(lv_scr_act());
            lv_obj_remove_style_all(hub);
            lv_obj_set_size(hub, 8, 8);
            lv_obj_set_pos(hub, 30 + SC_LOGO_W / 2 - 4, 22 + SC_LOGO_H / 2 - 4);
            lv_obj_set_style_radius(hub, LV_RADIUS_CIRCLE, 0);
            lv_obj_set_style_bg_opa(hub, LV_OPA_COVER, 0);
            lv_obj_set_style_bg_color(hub, lv_color_hex(0xFCF0E1), 0);
            lv_obj_clear_flag(hub, LV_OBJ_FLAG_CLICKABLE);
            aboutObjs[nAbout++] = hub;
        }
    }

    struct Line { const lv_font_t *f; uint32_t col; int x; int y; int w; lv_text_align_t al; const char *t; };
    const Line L[] = {
        { FONT_VALUE, COL_VALUE,        118, 22,  186, LV_TEXT_ALIGN_LEFT,   "SpaceClock" },
        { FONT_UNIT,  COL_BLUE_CAPTION, 120, 56,  180, LV_TEXT_ALIGN_LEFT,   SC_VERSION },
        { FONT_SMALL, COL_BLUE_CAPTION, 120, 76,  180, LV_TEXT_ALIGN_LEFT,   "space weather + NCDXF" },
        { FONT_UNIT,  COL_VALUE,        16,  108, UI_W - 32, LV_TEXT_ALIGN_CENTER, "Author: Alex Matczewski F4VTS" },
        { FONT_UNIT,  COL_OK,           16,  128, UI_W - 32, LV_TEXT_ALIGN_CENTER, "ante1000.github.io" },
        { FONT_UNIT,  COL_VALUE,        16,  146, UI_W - 32, LV_TEXT_ALIGN_CENTER, "alex.f4vts@gmail.com" },
        { FONT_SMALL, COL_BLUE_CAPTION, 16,  170, UI_W - 32, LV_TEXT_ALIGN_CENTER, "Acknowledgements:" },
        { FONT_SMALL, COL_VALUE,        16,  185, UI_W - 32, LV_TEXT_ALIGN_CENTER, "author of the VOACAP service script" },
        { FONT_SMALL, COL_VALUE,        16,  200, UI_W - 32, LV_TEXT_ALIGN_CENTER, "(openhamclock/voacap-service)" },
    };
    for (const Line &l : L) {
        if (nAbout >= 20) break;
        aboutObjs[nAbout++] = mkLabel(l.f, l.col, l.x, l.y, l.w, l.al, l.t);
    }
}

static void aboutClose()
{
    if (!aboutShown) return;
    for (int i = 0; i < nAbout; i++) lv_obj_del(aboutObjs[i]);
    nAbout = 0;
    aboutShown = false;
    lv_obj_invalidate(lv_scr_act());
}

// ----------------------------------------------------------------------------
//  Touch (screen coordinates, see the header of this file for the gestures)
// ----------------------------------------------------------------------------
static Zone zoneOf(int x, int y)
{
    if (!diagMode && y >= ZONE_ICON_Y0 && y < ZONE_BAR_Y) {  // icons above the bottom separator
        if (x < ZONE_ICON_W)           return Z_GEAR;        // gear: settings menu
        if (x >= UI_W - ZONE_ICON_W)   return Z_ABOUT;       // "?": About screen
    }
    if (y < ZONE_TOP_H) {
        if (x >= ZONE_NEXT_X) return Z_NEXT;
        if (x < ZONE_PREV_X)  return diagMode ? Z_NONE : Z_PREV;
        return diagMode ? Z_NONE : Z_MID;
    }
    if (y < ZONE_CLOCK_Y0) return Z_STATS;
    if (!diagMode && radioData && x >= 18 && x < 56 && y < ZONE_CLOCK_Y0 + 33) return Z_RADIO;   // the radio tower: a tap shows the propagation class
    if (y < ZONE_BAR_Y)    return Z_CLOCK;
    if (x < ZONE_PREV_X) return Z_BAR_LEFT;                  // bottom field: quarter 1 = band down, quarter 4 = band up,
    if (x >= ZONE_NEXT_X) return Z_BAR_RIGHT;                // the middle (quarters 2 and 3) = the next page
    return Z_BAR_MID;
}

static void handleTouch()
{
    static bool     wasDown     = false;
    static uint32_t pressMs     = 0;
    static bool     longHandled = false;
    static int      pressX      = 0;
    static int      pressY      = 0;
    static Zone     zone        = Z_NONE;
    static uint32_t lastTouchMs = 0;
    static bool     statsCycled = false;        // the indices row was cycled during this touch

    int x = 0, y = 0;
    const bool     down  = readTouch(&x, &y);
    const uint32_t nowMs = millis();
    if (touchGuard && !down) touchGuard = false;     // the finger that opened a menu is lifted: a new touch is needed now
    g_tdown   = down && !touchGuard;                // sample for the LVGL input device (settings menu)
    if (down) { g_tx = x; g_ty = y; }
    touchHeld = down;

    if (down) {                                     // a touch wakes the night-off display (it goes dark 15 s after the last touch)
        if (wakeActive) wakeUntilMs = nowMs + WAKE_MS;
        else if (backlightApplied == 0) {
            wakeActive = true;
            wakeUntilMs = nowMs + WAKE_MS;
            backlightApplied = -1;                  // re-evaluated at once
            touchIgnore = true;                     // this touch only wakes the screen, it does nothing else
        }
    }

    if (settingsOpen) {                             // the menu is handled by LVGL; here only the idle timeout
        if (down) lastTouchMs = nowMs;
        wasDown = down;
        if ((uint32_t)(nowMs - lastTouchMs) >= DIAG_TIMEOUT_MS) {
            settingsForceClose();
            setDiag(false);
        }
        return;
    }
    if (aboutShown) {                               // About screen: any tap (or 60 s without a touch) closes it
        if (down) lastTouchMs = nowMs;
        if ((!down && wasDown) || (uint32_t)(nowMs - lastTouchMs) >= DIAG_TIMEOUT_MS) aboutClose();
        wasDown = down;
        return;
    }
    if (touchIgnore) {                              // right after the menu was closed: wait until the finger is lifted
        if (!down) touchIgnore = false;
        wasDown = down;
        lastTouchMs = nowMs;
        return;
    }

    if (down && !wasDown) {                         // new touch (edge)
        zone        = zoneOf(x, y);
        pressMs     = nowMs;
        pressX      = x;
        pressY      = y;
        longHandled = false;
        statsCycled = false;
    }

    if (down && !demoActive && !diagMode && !statsCycled && zone == Z_STATS && (uint32_t)(nowMs - pressMs) >= STATS_CYCLE_MS) {
        statsCycled = true;                          // 0.5 s on the indices row: all -> without SN -> without B -> without SN and B, at once (not when the finger is lifted)
        statMode = (statMode + 1) & 3;
        statsApplyMode();
        saveDisplayFlags();
    }

    if (down && !longHandled && !demoActive) {
        const uint32_t held = nowMs - pressMs;
        const bool upper = pressY < ZONE_STATS_Y0;                          // the long presses of the top line work in its upper part only
        const bool topZone = (zone == Z_PREV || zone == Z_MID || zone == Z_NEXT);
        if (zone == Z_NEXT && (upper || diagMode) && held >= DIAG_PRESS_MS) {                      // diagnostic mode on / off
            longHandled = true;
            setDiag(!diagMode);
        } else if (zone == Z_PREV && upper && !diagMode && held >= LONG_PRESS_MS) {  // *LUF (without foE) for 3 s
            longHandled = true;
            lufAltActive  = true;                   // only has an effect if foE exists
            lufAltUntilMs = nowMs + LUF_ALT_MS;
        } else if ((zone == Z_STATS || (topZone && !upper)) && !diagMode && !stormMode && held >= DEMO_PRESS_MS) {   // demo (the indices row)
            longHandled = true;
            if (statsCycled) { statMode = (statMode + 3) & 3; statsApplyMode(); saveDisplayFlags(); }   // the demo (5 s): the cycle of the first 0.5 s is taken back
            demoStart();
        } else if (zone == Z_MID && upper && !diagMode && held >= VC_PRESS_MS) {
            longHandled = true;
            if (topMode == TM_LOGO) {               // logo page: dial <-> digital clock (spectrum colour)
                logoDigital = !logoDigital;
                dgKey = -2;
                applyTopMid();
                logoDigitalUpdate(true);
            } else if (topMode == TM_DATE) {        // date page: the date alone -> DD.MM.YYYY <-> MM/DD/YYYY; date + weather -> Celsius <-> Fahrenheit
                if (dateOnly) dateUS = !dateUS; else useF = !useF;
                saveDisplayFlags();
            } else {
                settingsOpenMenu(1);                // the other pages: VOACAP settings
            }
        } else if (zone == Z_BAR_RIGHT && !diagMode && cfg.dxcOn && bottomPage == 2 && held >= DXCLEAR_PRESS_MS) {   // DX spots page: erase the spots and the history
            longHandled = true;
            dxClear();
        } else if (zone == Z_BAR_MID && !diagMode && held >= MAXIM_PRESS_MS) {   // two pages <-> one combined page
            longHandled = true;
            if (cfg.dxcOn && bottomPage == 2) settingsOpenMenu(2);    // the DX cluster page: its settings
            else bottomToggleCombined();
        } else if (zone == Z_CLOCK && !diagMode && held >= LONG_PRESS_MS) {
            longHandled = true;
            if (pressX < clockHourEnd) {            // the hours: SAN digits <-> normal digits
                useSan = !useSan;
            } else {                                // the minutes / seconds: HH:MM:SS <-> HH:MM on both digital clocks
                showSec = !showSec;
                saveDisplayFlags();
                dgKey = -2;
                applyTopMid();
                logoDigitalUpdate(true);
            }
        }
    }

    if (!down && wasDown && !longHandled && !demoActive) {                  // release (edge) = short tap
        if (diagMode) {
            // nothing: the diagnostic mode is left by the long press in the top right corner
        } else if (zone == Z_GEAR) {
            settingsOpenMenu(0);                    // gear: settings menu
        } else if (zone == Z_ABOUT) {
            aboutOpen();                            // "?": About screen
        } else if (zone == Z_PREV) {
            topPageStep(-1);                        // top line, left quarter: previous page
        } else if (zone == Z_NEXT) {
            topPageStep(+1);                        // top line, right quarter: next page
        } else if (zone == Z_MID) {                 // the two middle quarters
            if (topMode == TM_CHART) {              // VOACAP chart: next region
                vcNextRegion();
                vcSwitchMs = nowMs;
                applyTopMid();
            } else if (topMode == TM_DATE) {        // date + weather <-> the date alone
                dateOnly = !dateOnly;
                applyTopMid();
            } else if (topMode == TM_LOGO) {        // logo page: UTC <-> local time (dial and digital clock)
                logoLocal = !logoLocal;
                logoKey = -2;                       // redrawn at once
                logoHandsUpdate();
                logoDigitalUpdate(true);
            }                                       // bands page: nothing
        } else if (zone == Z_RADIO) {
            propTextShow();                         // the radio tower: the class of the propagation for 3 s
        } else if (zone == Z_CLOCK) {
            useLocal = !useLocal;                   // UTC <-> local time
        } else if (zone == Z_BAR_LEFT) {
            if (cfg.dxcOn && bottomPage == 2) dxPageStep(+1);   // DX spots page: back in the history (older spots)
            else bandStep(-1);                      // bottom field, quarter 1: band down
        } else if (zone == Z_BAR_RIGHT) {
            if (cfg.dxcOn && bottomPage == 2) dxPageStep(-1);   // DX spots page: towards the present (page 0)
            else bandStep(+1);                      // bottom field, quarter 4: band up
        } else if (zone == Z_BAR_MID) {
            bottomStep();                           // bottom field, the middle: the next page (NCDXF -> maxims -> [DX cluster])
        }
    }
    wasDown = down;

    // Diagnostic mode: leave it after DIAG_TIMEOUT_MS without any touch
    if (down || !diagMode) lastTouchMs = nowMs;
    else if ((uint32_t)(nowMs - lastTouchMs) >= DIAG_TIMEOUT_MS) setDiag(false);
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------
//  DX cluster (telnet): the spots in the bottom field (page 3), only with "DX cluster page" ON.
//  The WiFi stays connected for good in this mode. The task logs in with your callsign and sends "sh/dx N" (N = 4 x the history pages, at most 100) every dxInt seconds
//  (the lines of the answer and the spots the cluster sends by itself are both read); the 4 newest spots that pass the
//  band / mode / age filters are shown.
// ----------------------------------------------------------------------------
static DxSpot g_dx[DX_KEEP];
static int    g_dxN = 0;
static volatile uint8_t dxState = 0;       // 0 off, 1 connecting, 2 connected, 3 failed, 4 no callsign

static int dxBandOf(float k)
{
    static const float lo[DX_BANDS] = { 100, 1800, 3500, 5250, 7000, 10100, 14000, 18068, 21000, 24890, 28000, 50000, 70000, 144000, 222000, 420000, 902000 };
    static const float hi[DX_BANDS] = { 1799.99f, 2000, 4000, 5450, 7300, 10150, 14350, 18168, 21450, 24990, 29700, 54000, 70500, 148000, 225000, 450000, 1e8f };
    for (int i = 0; i < DX_BANDS; i++) if (k >= lo[i] && k <= hi[i]) return i;
    return -1;
}

// 0 = CW, 1 = SSB, 2 = digital: from a mode word in the comment, otherwise from the place in the band (the usual FT8 frequency / the CW part).
// *sub (digital only): 0 FT4, 1 FT8, 2 RTTY, 3 MFSK, 4 SSTV, 5 HELL, 6 PSK, 7 unknown (no mode word), 8 WSPR, 9 other (JT, FST4, MSK144, "DIGI" ...)
// WSPR: the dial frequency ... the emission (dial + 1.4 kHz) of the usual WSPR channels; a digital spot without a mode word in such a window is WSPR
static bool dxIsWspr(float k)
{
    static const float w[][2] = { {1836.2f, 1838.6f}, {3568.2f, 3570.6f}, {3592.2f, 3594.6f}, {5286.8f, 5289.2f}, {5364.3f, 5366.7f}, {7038.2f, 7040.6f}, {10138.3f, 10140.7f},
                                  {14095.2f, 14097.6f}, {18104.2f, 18106.6f}, {21094.2f, 21096.6f}, {24924.2f, 24926.6f}, {28124.2f, 28126.6f}, {50292.6f, 50295.0f} };
    for (size_t i = 0; i < sizeof(w) / sizeof(w[0]); i++) if (k >= w[i][0] && k <= w[i][1]) return true;
    return false;
}

static int dxModeOf(char *const *tok, int from, int to, float khz, int band, uint8_t *sub)
{
    *sub = 7;                                                    // 7 = no mode word (only the frequency says "digital"): shown as D? with Unknown (or "all") on; 9 = a digital mode that is not in the list
    for (int i = from; i < to; i++) {
        char w[12];
        snprintf(w, sizeof(w), "%s", tok[i]);
        for (char *c = w; *c; c++) *c = (char)toupper((unsigned char)*c);
        if (!strcmp(w, "CW")) return 0;
        if (!strcmp(w, "SSB") || !strcmp(w, "USB") || !strcmp(w, "LSB") || !strcmp(w, "PHONE")) return 1;
        if (!strcmp(w, "FT4"))  { *sub = 0; return 2; }
        if (!strcmp(w, "FT8"))  { *sub = 1; return 2; }
        if (!strcmp(w, "RTTY")) { *sub = 2; return 2; }
        if (!strncmp(w, "MFSK", 4) || !strncmp(w, "OLIVIA", 6) || !strncmp(w, "CONTESTIA", 9) || !strncmp(w, "DOMINO", 6) || !strncmp(w, "THOR", 4)) { *sub = 3; return 2; }
        if (!strcmp(w, "SSTV")) { *sub = 4; return 2; }
        if (!strncmp(w, "HELL", 4) || !strncmp(w, "FELD", 4)) { *sub = 5; return 2; }
        if (!strncmp(w, "PSK", 3) || !strncmp(w, "BPSK", 4) || !strncmp(w, "QPSK", 4)) { *sub = 6; return 2; }
        if (!strcmp(w, "WSPR")) { *sub = 8; return 2; }
        if (!strcmp(w, "FST4") || !strcmp(w, "MSK144") || !strcmp(w, "DIGI") || !strncmp(w, "JT", 2) || !strncmp(w, "JS8", 3) || !strncmp(w, "Q65", 3)) { *sub = 9; return 2; }
    }
    if (dxIsWspr(khz)) { *sub = 8; return 2; }                                      // a digital spot without a mode word on a WSPR frequency: WSPR
    // A digital spot without a mode word: FT8 / FT4 by the frequency (the usual dial frequencies, Region 1; the spot may carry the audio offset, 0 ... 3 kHz above the dial)
    //   band:                  <160    160   80    60    40      30     20     17     15     12     10     6      4      2       1.25  70cm    33cm+
    static const float d8[DX_BANDS] = { 0, 1840, 3573, 5357, 7074, 10136, 14074, 18100, 21074, 24915, 28074, 50313, 70154, 144174, 0, 432174, 0 };   // FT8
    static const float d4[DX_BANDS] = { 0, 1843, 3575, 5360, 7047.5f, 10140, 14080, 18104, 21140, 24919, 28180, 50318, 0, 144170, 0, 0, 0 };         // FT4
    {
        const float a = d8[band], b = d4[band];
        if (a > 0 && b > 0 && fabsf(a - b) <= 7.0f) {                                  // 160, 80, 60, 30, 20, 17, 12, 6, 2 m: the two neighbour each other: a threshold between them
            const float lo = fminf(a, b) - 1.0f, hi = fmaxf(a, b) + 3.5f, mid = (a + b) / 2.0f;
            if (khz >= lo && khz <= hi) { *sub = ((khz < mid) == (a < b)) ? 1 : 0; return 2; }   // below the threshold the lower one of the two, above it the upper one
        } else {                                                                       // 40, 15, 10 m, ...: separate segments
            if (a > 0 && khz >= a - 1.0f && khz <= a + 3.5f) { *sub = 1; return 2; }
            if (b > 0 && khz >= b - 1.0f && khz <= b + 3.5f) { *sub = 0; return 2; }
        }
    }
    static const float cwTop[DX_BANDS] = { 1800, 1840, 3600, 5354, 7040, 10130, 14070, 18095, 21070, 24915, 28070, 50100, 70100, 144100, 222100, 432100, 0 };
    return khz < cwTop[band] ? 0 : 1;
}

// One line of the cluster: "DX de SP1XYZ:  14025.0  DL1ABC  CW 599  1015Z JO90" or (answer of sh/dx) "14025.0  DL1ABC  23-Dec-2026 1015Z  CW <SP1XYZ>"
static bool dxParse(const char *src, DxSpot &sp)
{
    char line[200];
    snprintf(line, sizeof(line), "%s", src);
    char *tok[24];
    int nt = 0;
    for (char *p = strtok(line, " \t\r"); p && nt < 24; p = strtok(nullptr, " \t\r")) tok[nt++] = p;
    if (nt < 4) return false;
    int f = 0;
    char by[13] = "";
    if (!strcasecmp(tok[0], "DX") && !strcasecmp(tok[1], "de")) {
        snprintf(by, sizeof(by), "%s", tok[2]);
        char *c = strchr(by, ':');
        if (c) *c = '\0';
        f = (strchr(tok[2], ':') == nullptr && !strcmp(tok[3], ":")) ? 4 : 3;
    }
    if (f + 2 >= nt) return false;
    const float khz = (float)atof(tok[f]);
    if (khz < 100.0f || khz > 1e8f) return false;
    const char *call = tok[f + 1];
    const size_t cl = strlen(call);
    if (cl < 3 || cl > 12) return false;
    bool digit = false;
    for (size_t i = 0; i < cl; i++) if (isdigit((unsigned char)call[i])) digit = true;
    if (!digit) return false;
    int ti = -1;
    for (int i = f + 2; i < nt; i++)
        if (strlen(tok[i]) == 5 && tok[i][4] == 'Z' && isdigit((unsigned char)tok[i][0]) && isdigit((unsigned char)tok[i][1]) &&
            isdigit((unsigned char)tok[i][2]) && isdigit((unsigned char)tok[i][3])) { ti = i; break; }
    if (ti < 0) return false;
    if (!by[0] && tok[nt - 1][0] == '<') {                       // the spotter in <...> (answer of sh/dx)
        snprintf(by, sizeof(by), "%s", tok[nt - 1] + 1);
        char *c = strchr(by, '>');
        if (c) *c = '\0';
    }
    const int band = dxBandOf(khz);
    if (band < 0) return false;
    sp.khz = khz;
    snprintf(sp.call, sizeof(sp.call), "%s", call);
    snprintf(sp.by, sizeof(sp.by), "%s", by);
    sp.hhmm = (uint16_t)atoi(tok[ti]);
    sp.band = (uint8_t)band;
    sp.mode = (uint8_t)dxModeOf(tok, f + 2, nt, khz, band, &sp.sub);
    sp.flags = 0;
    // the comment of an interesting station: bit 0 = a special event word, bit 1 = an activity programme (IOTA, SOTA, POTA ...), bit 2 = a DX expedition
    static const char *const spWords[]  = { "EVENT", "SES", "SPECIAL", "ANNIV" };
    static const char *const expWords[] = { "DXP", "EXPED", "PILEUP", "SPLIT", "LISTENING" };   // DXPED, EXPEDITION ... ("UP" is checked below)
    static const char *const actWords[] = { "IOTA", "COTA", "SOTA", "POTA", "LOTA", "ILLW", "TOTA", "MOTA", "ROTA", "YOTA", "JOTA", "WWFF", "FLORA", "FAUNA", "ACTIVATION" };
    for (int i = f + 2; i < nt; i++) {
        char w[16];
        snprintf(w, sizeof(w), "%.15s", tok[i]);
        for (char *c = w; *c; c++) *c = (char)toupper((unsigned char)*c);
        for (size_t k = 0; k < sizeof(spWords) / sizeof(spWords[0]); k++) {
            const size_t n = strlen(spWords[k]);
            if (!strncmp(w, spWords[k], n) && (k >= 2 || !isalpha((unsigned char)w[n]))) sp.flags |= 1;     // the word alone (SES is not SESSION); SPECIAL.. / DXPED.. / ANNIV.. may go on
        }
        for (size_t k = 0; k < sizeof(expWords) / sizeof(expWords[0]); k++) if (!strncmp(w, expWords[k], strlen(expWords[k]))) sp.flags |= 4;   // DXP.. / EXPED.. / PILEUP / SPLIT / LISTENING..
        if (w[0] == 'U' && w[1] == 'P' && !isalpha((unsigned char)w[2])) sp.flags |= 4;                                                   // UP, UP5, UP+ (not UPDATE)
        for (size_t k = 0; k < sizeof(actWords) / sizeof(actWords[0]); k++) {
            const size_t n = strlen(actWords[k]);
            if (!strncmp(w, actWords[k], n) && !isalpha((unsigned char)w[n])) sp.flags |= 2;                 // the word alone (ROTA is not ROTATOR)
        }
    }
    return true;
}

static const struct DxCountry { const char *pre; const char *name; } dxCountry[] = {
    {"2D","Isle of Man"},{"2E","England"},{"2I","N. Ireland"},{"2J","Jersey"},{"2M","Scotland"},{"2U","Guernsey"},
    {"2W","Wales"},{"3A","Monaco"},{"3B8","Mauritius"},{"3D2","Fiji"},{"3DA","Eswatini"},{"3E","Panama"},
    {"3F","Panama"},{"3G","Chile"},{"3H","China"},{"3I","China"},{"3J","China"},{"3K","China"},{"3L","China"},
    {"3M","China"},{"3N","China"},{"3O","China"},{"3P","China"},{"3Q","China"},{"3R","China"},{"3S","China"},
    {"3T","China"},{"3U","China"},{"3V","Tunisia"},{"3W","Vietnam"},{"3X","Guinea"},{"3Y","Norway"},{"3Z","Poland"},
    {"4A","Mexico"},{"4B","Mexico"},{"4C","Mexico"},{"4D","Philippines"},{"4E","Philippines"},{"4F","Philippines"},
    {"4G","Philippines"},{"4H","Philippines"},{"4I","Philippines"},{"4J","Azerbaijan"},{"4K","Azerbaijan"},
    {"4L","Georgia"},{"4M","Venezuela"},{"4O","Montenegro"},{"4R","Sri Lanka"},{"4S","Sri Lanka"},{"4T","Peru"},
    {"4V","Haiti"},{"4X","Israel"},{"4Z","Israel"},{"5A","Libya"},{"5B","Cyprus"},{"5C","Morocco"},{"5D","Morocco"},
    {"5E","Morocco"},{"5F","Morocco"},{"5G","Morocco"},{"5H","Tanzania"},{"5I","Tanzania"},{"5J","Colombia"},
    {"5K","Colombia"},{"5L","Liberia"},{"5M","Liberia"},{"5N","Nigeria"},{"5O","Nigeria"},{"5P","Denmark"},
    {"5Q","Denmark"},{"5R","Madagascar"},{"5S","Madagascar"},{"5T","Mauritania"},{"5U","Niger"},{"5V","Togo"},
    {"5W","Samoa"},{"5X","Uganda"},{"5Y","Kenya"},{"5Z","Kenya"},{"6A","Egypt"},{"6B","Egypt"},{"6C","Syria"},
    {"6D","Mexico"},{"6E","Mexico"},{"6F","Mexico"},{"6G","Mexico"},{"6H","Mexico"},{"6I","Mexico"},{"6J","Mexico"},
    {"6K","S. Korea"},{"6L","S. Korea"},{"6M","S. Korea"},{"6N","S. Korea"},{"6O","Somalia"},{"6P","Pakistan"},
    {"6Q","Pakistan"},{"6R","Pakistan"},{"6S","Pakistan"},{"6T","Sudan"},{"6U","Sudan"},{"6V","Senegal"},
    {"6W","Senegal"},{"6Y","Jamaica"},{"7A","Indonesia"},{"7B","Indonesia"},{"7C","Indonesia"},{"7D","Indonesia"},
    {"7E","Indonesia"},{"7F","Indonesia"},{"7G","Indonesia"},{"7H","Indonesia"},{"7I","Indonesia"},{"7J","Japan"},
    {"7K","Japan"},{"7L","Japan"},{"7M","Japan"},{"7N","Japan"},{"7O","Yemen"},{"7P","Lesotho"},{"7Q","Malawi"},
    {"7S","Sweden"},{"7T","Algeria"},{"7U","Algeria"},{"7V","Algeria"},{"7W","Algeria"},{"7X","Algeria"},
    {"7Y","Algeria"},{"7Z","Saudi Arabia"},{"8A","Indonesia"},{"8B","Indonesia"},{"8C","Indonesia"},{"8D","Indonesia"},
    {"8E","Indonesia"},{"8F","Indonesia"},{"8G","Indonesia"},{"8H","Indonesia"},{"8I","Indonesia"},{"8J","Japan"},
    {"8J1","Antarctica"},{"8K","Japan"},{"8L","Japan"},{"8M","Japan"},{"8N","Japan"},{"8P","Barbados"},
    {"8Q","Maldives"},{"8R","Guyana"},{"8S","Sweden"},{"8T","India"},{"8U","India"},{"8V","India"},{"8W","India"},
    {"8X","India"},{"8Y","India"},{"8Z","Saudi Arabia"},{"9A","Croatia"},{"9E","Ethiopia"},{"9F","Ethiopia"},
    {"9G","Ghana"},{"9H","Malta"},{"9I","Zambia"},{"9J","Zambia"},{"9K","Kuwait"},{"9L","Sierra Leone"},
    {"9M","Malaysia"},{"9N","Nepal"},{"9Q","DR Congo"},{"9R","DR Congo"},{"9S","DR Congo"},{"9T","DR Congo"},
    {"9U","Burundi"},{"9V","Singapore"},{"9W","Malaysia"},{"9X","Rwanda"},{"9Y","Trinidad & Tob."},
    {"9Z","Trinidad & Tob."},{"A2","Botswana"},{"A3","Tonga"},{"A4","Oman"},{"A5","Bhutan"},{"A6","UAE"},{"A7","Qatar"},
    {"A8","Liberia"},{"A9","Bahrain"},{"AA","United States"},{"AB","United States"},{"AC","United States"},
    {"AD","United States"},{"AE","United States"},{"AF","United States"},{"AG","United States"},{"AH2","Guam"},
    {"AH6","Hawaii"},{"AI","United States"},{"AJ","United States"},{"AK","United States"},{"AL7","Alaska"},
    {"AM","Spain"},{"AN","Spain"},{"AO","Spain"},{"AP","Pakistan"},{"AT","India"},{"AU","India"},{"AV","India"},
    {"AW","India"},{"AX","Australia"},{"AY","Argentina"},{"AZ","Argentina"},{"BA","China"},{"BD","China"},
    {"BG","China"},{"BH","China"},{"BI","China"},{"BJ","China"},{"BL","China"},{"BM","Taiwan"},{"BN","Taiwan"},
    {"BO","Taiwan"},{"BP","Taiwan"},{"BQ","Taiwan"},{"BR","China"},{"BS","China"},{"BT","China"},{"BU","Taiwan"},
    {"BV","Taiwan"},{"BW","China"},{"BX","China"},{"BY","China"},{"BZ","China"},{"C2","Nauru"},{"C3","Andorra"},
    {"C4","Cyprus"},{"C5","Gambia"},{"C6","Bahamas"},{"C8","Mozambique"},{"C9","Mozambique"},{"CA","Chile"},
    {"CB","Chile"},{"CC","Chile"},{"CD","Chile"},{"CE","Chile"},{"CE0Y","Easter Is."},{"CE9","Antarctica"},
    {"CF","Canada"},{"CG","Canada"},{"CH","Canada"},{"CJ","Canada"},{"CK","Canada"},{"CM","Cuba"},{"CN","Morocco"},
    {"CO","Cuba"},{"CP","Bolivia"},{"CQ","Portugal"},{"CQ2","Azores"},{"CQ3","Madeira"},{"CR","Portugal"},
    {"CR3","Madeira"},{"CS","Portugal"},{"CT","Portugal"},{"CT3","Madeira"},{"CT8","Azores"},{"CU","Azores"},
    {"CV","Uruguay"},{"CW","Uruguay"},{"CX","Uruguay"},{"CY","Canada"},{"CZ","Canada"},{"D2","Angola"},{"D3","Angola"},
    {"D4","Cape Verde"},{"D5","Liberia"},{"D6","Comoros"},{"D7","S. Korea"},{"D8","S. Korea"},{"D9","S. Korea"},
    {"DA","Germany"},{"DB","Germany"},{"DC","Germany"},{"DD","Germany"},{"DF","Germany"},{"DG","Germany"},
    {"DH","Germany"},{"DJ","Germany"},{"DK","Germany"},{"DL","Germany"},{"DM","Germany"},{"DN","Germany"},
    {"DO","Germany"},{"DP","Germany"},{"DQ","Germany"},{"DR","Germany"},{"DS","S. Korea"},{"DT","S. Korea"},
    {"DU","Philippines"},{"DV","Philippines"},{"DW","Philippines"},{"DX","Philippines"},{"DY","Philippines"},
    {"DZ","Philippines"},{"E2","Thailand"},{"E3","Eritrea"},{"E5","Cook Is."},{"E6","Niue"},{"E7","Bosnia-Herz."},
    {"EA","Spain"},{"EA6","Balearic Is."},{"EA8","Canary Is."},{"EA9","Ceuta/Melilla"},{"EB","Spain"},
    {"EB6","Balearic Is."},{"EB8","Canary Is."},{"EB9","Ceuta/Melilla"},{"EC","Spain"},{"EC6","Balearic Is."},
    {"EC8","Canary Is."},{"ED","Spain"},{"EE","Spain"},{"EF","Spain"},{"EG","Spain"},{"EH","Spain"},{"EI","Ireland"},
    {"EJ","Ireland"},{"EK","Armenia"},{"EL","Liberia"},{"EM","Ukraine"},{"EN","Ukraine"},{"EO","Ukraine"},{"EP","Iran"},
    {"EQ","Iran"},{"ER","Moldova"},{"ES","Estonia"},{"ET","Ethiopia"},{"EU","Belarus"},{"EV","Belarus"},
    {"EW","Belarus"},{"EX","Kyrgyzstan"},{"EY","Tajikistan"},{"EZ","Turkmenistan"},{"F","France"},{"FG","Guadeloupe"},
    {"FH","Mayotte"},{"FK","New Caledonia"},{"FM","Martinique"},{"FO","Fr. Polynesia"},{"FP","St Pierre & M."},
    {"FR","Reunion"},{"FY","Fr. Guiana"},{"G","England"},{"GD","Isle of Man"},{"GI","N. Ireland"},{"GJ","Jersey"},
    {"GM","Scotland"},{"GU","Guernsey"},{"GW","Wales"},{"H2","Cyprus"},{"H3","Panama"},{"H4","Solomon Is."},
    {"H6","Nicaragua"},{"H7","Nicaragua"},{"H8","Panama"},{"H9","Panama"},{"HA","Hungary"},{"HB","Switzerland"},
    {"HB0","Liechtenstein"},{"HC","Ecuador"},{"HC8","Galapagos"},{"HD","Ecuador"},{"HD8","Galapagos"},
    {"HE","Switzerland"},{"HE0","Liechtenstein"},{"HF","Poland"},{"HG","Hungary"},{"HH","Haiti"},
    {"HI","Dominican Rep."},{"HJ","Colombia"},{"HK","Colombia"},{"HL","S. Korea"},{"HO","Panama"},{"HP","Panama"},
    {"HQ","Honduras"},{"HR","Honduras"},{"HS","Thailand"},{"HT","Nicaragua"},{"HU","El Salvador"},{"HV","Vatican"},
    {"HW","France"},{"HX","France"},{"HY","France"},{"HZ","Saudi Arabia"},{"I","Italy"},{"IM0","Sardinia"},
    {"IS","Sardinia"},{"J2","Djibouti"},{"J3","Grenada"},{"J4","Greece"},{"J45","Dodecanese"},{"J49","Crete"},
    {"J6","St Lucia"},{"J7","Dominica"},{"J8","St Vincent"},{"JA","Japan"},{"JD1","Ogasawara"},{"JE","Japan"},
    {"JF","Japan"},{"JG","Japan"},{"JH","Japan"},{"JI","Japan"},{"JJ","Japan"},{"JK","Japan"},{"JL","Japan"},
    {"JM","Japan"},{"JN","Japan"},{"JO","Japan"},{"JP","Japan"},{"JQ","Japan"},{"JR","Japan"},{"JS","Japan"},
    {"JT","Mongolia"},{"JU","Mongolia"},{"JV","Mongolia"},{"JW","Svalbard"},{"JX","Jan Mayen"},{"JY","Jordan"},
    {"K","United States"},{"KC4","Antarctica"},{"KH2","Guam"},{"KH6","Hawaii"},{"KL","Alaska"},{"KL7","Alaska"},
    {"KP2","US Virgin Is."},{"KP3","Puerto Rico"},{"KP4","Puerto Rico"},{"L2","Argentina"},{"L3","Argentina"},
    {"L4","Argentina"},{"L5","Argentina"},{"L6","Argentina"},{"L7","Argentina"},{"L8","Argentina"},{"L9","Argentina"},
    {"LA","Norway"},{"LB","Norway"},{"LC","Norway"},{"LD","Norway"},{"LE","Norway"},{"LF","Norway"},{"LG","Norway"},
    {"LH","Norway"},{"LI","Norway"},{"LJ","Norway"},{"LK","Norway"},{"LL","Norway"},{"LM","Norway"},{"LN","Norway"},
    {"LO","Argentina"},{"LP","Argentina"},{"LQ","Argentina"},{"LR","Argentina"},{"LS","Argentina"},{"LT","Argentina"},
    {"LU","Argentina"},{"LV","Argentina"},{"LW","Argentina"},{"LX","Luxembourg"},{"LY","Lithuania"},{"LZ","Bulgaria"},
    {"M","England"},{"MD","Isle of Man"},{"MI","N. Ireland"},{"MJ","Jersey"},{"MM","Scotland"},{"MU","Guernsey"},
    {"MW","Wales"},{"N","United States"},{"NH2","Guam"},{"NH6","Hawaii"},{"NL7","Alaska"},{"NP2","US Virgin Is."},
    {"NP4","Puerto Rico"},{"OA","Peru"},{"OB","Peru"},{"OC","Peru"},{"OD","Lebanon"},{"OE","Austria"},{"OF","Finland"},
    {"OF0","Aland Is."},{"OG","Finland"},{"OG0","Aland Is."},{"OH","Finland"},{"OH0","Aland Is."},{"OI","Finland"},
    {"OI0","Aland Is."},{"OK","Czech Rep."},{"OL","Czech Rep."},{"OM","Slovakia"},{"ON","Belgium"},{"OO","Belgium"},
    {"OP","Belgium"},{"OQ","Belgium"},{"OR","Belgium"},{"OS","Belgium"},{"OT","Belgium"},{"OU","Denmark"},
    {"OV","Denmark"},{"OX","Greenland"},{"OY","Faroe Is."},{"OZ","Denmark"},{"P2","Papua N. Guinea"},{"P3","Cyprus"},
    {"P4","Aruba"},{"P5","N. Korea"},{"P6","N. Korea"},{"P7","N. Korea"},{"P8","N. Korea"},{"P9","N. Korea"},
    {"PA","Netherlands"},{"PB","Netherlands"},{"PC","Netherlands"},{"PD","Netherlands"},{"PE","Netherlands"},
    {"PF","Netherlands"},{"PG","Netherlands"},{"PH","Netherlands"},{"PI","Netherlands"},{"PJ2","Curacao"},
    {"PJ7","St Maarten"},{"PP","Brazil"},{"PQ","Brazil"},{"PR","Brazil"},{"PS","Brazil"},{"PT","Brazil"},
    {"PU","Brazil"},{"PV","Brazil"},{"PW","Brazil"},{"PX","Brazil"},{"PY","Brazil"},{"PZ","Suriname"},{"R","Russia"},
    {"RA2","Kaliningrad"},{"RC2","Kaliningrad"},{"RK2","Kaliningrad"},{"RN2","Kaliningrad"},{"RU2","Kaliningrad"},
    {"RV2","Kaliningrad"},{"RW2","Kaliningrad"},{"RX2","Kaliningrad"},{"RZ2","Kaliningrad"},{"S2","Bangladesh"},
    {"S3","Bangladesh"},{"S5","Slovenia"},{"S6","Singapore"},{"S7","Seychelles"},{"SA","Sweden"},{"SB","Sweden"},
    {"SC","Sweden"},{"SD","Sweden"},{"SE","Sweden"},{"SF","Sweden"},{"SG","Sweden"},{"SH","Sweden"},{"SI","Sweden"},
    {"SJ","Sweden"},{"SK","Sweden"},{"SL","Sweden"},{"SM","Sweden"},{"SN","Poland"},{"SO","Poland"},{"SP","Poland"},
    {"SQ","Poland"},{"SR","Poland"},{"ST","Sudan"},{"SU","Egypt"},{"SV","Greece"},{"SV5","Dodecanese"},{"SV9","Crete"},
    {"SW","Greece"},{"SX","Greece"},{"SY","Greece"},{"SZ","Greece"},{"T2","Tuvalu"},{"T3","Kiribati"},{"T4","Cuba"},
    {"T5","Somalia"},{"T7","San Marino"},{"T8","Palau"},{"TA","Turkey"},{"TB","Turkey"},{"TC","Turkey"},
    {"TD","Guatemala"},{"TE","Costa Rica"},{"TF","Iceland"},{"TG","Guatemala"},{"TH","France"},{"TI","Costa Rica"},
    {"TJ","Cameroon"},{"TK","Corsica"},{"TM","France"},{"TN","Congo"},{"TP","France"},{"TQ","France"},{"TR","Gabon"},
    {"TS","Tunisia"},{"TT","Chad"},{"TU","Ivory Coast"},{"TV","France"},{"TW","France"},{"TX","France"},{"TY","Benin"},
    {"TZ","Mali"},{"UA","Russia"},{"UA2","Kaliningrad"},{"UB","Russia"},{"UC","Russia"},{"UD","Russia"},{"UE","Russia"},
    {"UF","Russia"},{"UG","Russia"},{"UH","Russia"},{"UI","Russia"},{"UK","Uzbekistan"},{"UN","Kazakhstan"},
    {"UO","Kazakhstan"},{"UP","Kazakhstan"},{"UQ","Kazakhstan"},{"UR","Ukraine"},{"US","Ukraine"},{"UT","Ukraine"},
    {"UU","Ukraine"},{"UV","Ukraine"},{"UW","Ukraine"},{"UX","Ukraine"},{"UY","Ukraine"},{"UZ","Ukraine"},
    {"V2","Antigua"},{"V3","Belize"},{"V4","St Kitts"},{"V5","Namibia"},{"V6","Micronesia"},{"V7","Marshall Is."},
    {"V8","Brunei"},{"VA","Canada"},{"VE","Canada"},{"VK","Australia"},{"VO","Canada"},{"VP2E","Anguilla"},
    {"VP2M","Montserrat"},{"VP2V","Br. Virgin Is."},{"VP5","Turks & Caicos"},{"VP8","Falkland Is."},{"VP9","Bermuda"},
    {"VR","Hong Kong"},{"VU","India"},{"VU4","Andaman Is."},{"VU7","Lakshadweep"},{"VY","Canada"},{"W","United States"},
    {"WH2","Guam"},{"WH6","Hawaii"},{"WL7","Alaska"},{"WP2","US Virgin Is."},{"WP4","Puerto Rico"},{"XE","Mexico"},
    {"XF","Mexico"},{"XP","Greenland"},{"XQ","Chile"},{"XR","Chile"},{"XS","China"},{"XU","Cambodia"},{"XV","Vietnam"},
    {"XW","Laos"},{"XX9","Macao"},{"XY","Myanmar"},{"XZ","Myanmar"},{"YB","Indonesia"},{"YC","Indonesia"},
    {"YD","Indonesia"},{"YE","Indonesia"},{"YF","Indonesia"},{"YG","Indonesia"},{"YH","Indonesia"},{"YI","Iraq"},
    {"YJ","Vanuatu"},{"YK","Syria"},{"YL","Latvia"},{"YM","Turkey"},{"YN","Nicaragua"},{"YO","Romania"},
    {"YP","Romania"},{"YQ","Romania"},{"YR","Romania"},{"YS","El Salvador"},{"YT","Serbia"},{"YU","Serbia"},
    {"YV","Venezuela"},{"YW","Venezuela"},{"YX","Venezuela"},{"YY","Venezuela"},{"Z2","Zimbabwe"},{"Z3","N. Macedonia"},
    {"Z6","Kosovo"},{"ZA","Albania"},{"ZB","Gibraltar"},{"ZF","Cayman Is."},{"ZG","Gibraltar"},{"ZL","New Zealand"},
    {"ZM","New Zealand"},{"ZP","Paraguay"},{"ZR","South Africa"},{"ZS","South Africa"},{"ZT","South Africa"},
    {"ZU","South Africa"},{"ZV","Brazil"},{"ZW","Brazil"},{"ZX","Brazil"},{"ZY","Brazil"},{"ZZ","Brazil"},
};

// The country of a callsign: the longest matching prefix of the table (a portable "EA8/DL1ABC" or "SP9SOY/P" is read by its shorter / main part)
static const char *dxCountryOf(const char *call)
{
    char b[16];
    snprintf(b, sizeof(b), "%s", call);
    const char *use = b;
    char *sl = strchr(b, '/');
    if (sl) {
        *sl = '\0';
        const char *a = b, *c = sl + 1;
        auto hasDigit = [](const char *x) { for (; *x; x++) if (isdigit((unsigned char)*x)) return true; return false; };
        if (strlen(c) < 2) use = a;                                                // "W1AW/4": a call area digit
        else if (hasDigit(a) && hasDigit(c)) use = (strlen(a) <= strlen(c)) ? a : c;    // "EA8/DL1ABC": the prefix is the shorter part
        else if (hasDigit(c)) use = c;                                             // "/P", "/MM" carry no digit: the main part counts
        else use = a;
    }
    const char *best = "";
    size_t bestLen = 0;
    for (size_t i = 0; i < sizeof(dxCountry) / sizeof(dxCountry[0]); i++) {
        const size_t pl = strlen(dxCountry[i].pre);
        if (pl > bestLen && strncasecmp(use, dxCountry[i].pre, pl) == 0) { best = dxCountry[i].name; bestLen = pl; }
    }
    return best;
}

// The callsign filter: patterns separated by spaces / commas. "P6" = a prefix, a pattern with * (any text) or ? (one character) must match the whole call.
static bool dxGlob(const char *p, const char *s)
{
    if (!*p) return !*s;
    if (*p == '*') return dxGlob(p + 1, s) || (*s && dxGlob(p, s + 1));
    return *s && (*p == '?' || toupper((unsigned char)*p) == toupper((unsigned char)*s)) && dxGlob(p + 1, s + 1);
}

static bool dxFilterOk(const char *call)
{
    const char *f = cfg.dxFlt;
    bool any = false;
    while (*f) {
        while (*f == ' ' || *f == ',' || *f == ';') f++;
        char tok[20];
        int n = 0;
        while (*f && *f != ' ' && *f != ',' && *f != ';') { if (n < (int)sizeof(tok) - 1) tok[n++] = *f; f++; }
        tok[n] = '\0';
        if (!n) continue;
        any = true;
        if (tok[0] == '=') { if (dxGlob(tok + 1, call)) return true; }        // =G1ABB: exactly this call (the whole call must match)
        else if (strpbrk(tok, "*?")) { if (dxGlob(tok, call)) return true; } // G1A?? or G1*: a pattern for the whole call
        else if (strncasecmp(call, tok, n) == 0) return true;                 // plain text: the call starts with it (SP9)
    }
    return !any;                                                              // an empty filter lets everything pass
}

// ---- Non-DX spots (the lists are in nondx_stations.h) ----
// An item matches a callsign as a complete prefix: the call starts with it and the item ends with a digit, or the call ends there, or a digit follows
// (F matches F5ABC, not FR5ABC). '?' in an item = any one letter.
static bool ndxTok(const char *tok, const char *call)
{
    const char *c = call;
    for (const char *t = tok; *t; t++, c++) {
        if (!*c) return false;
        if (*t == '?') { if (!isalpha((unsigned char)*c)) return false; }
        else if (*t != *c) return false;
    }
    return isdigit((unsigned char)tok[strlen(tok) - 1]) || !*c || isdigit((unsigned char)*c);
}

static bool ndxAny(const char *const *list, size_t n, const char *call)
{
    for (size_t i = 0; i < n; i++) if (ndxTok(list[i], call)) return true;
    return false;
}

// Splits a callsign: /P /M /QRP are ignored, /A = Mount Athos, /MM /AM /LH /LGT mark an unusual station, a one digit part is a call area;
// of a compound call (EA/SP6ABC, SP6ABC/EA8) the longer part is the callsign and the shorter one the place of operation
static void ndxSplit(const char *src, NdxCall &c)
{
    char buf[20];
    snprintf(buf, sizeof(buf), "%.19s", src);
    for (char *p = buf; *p; p++) *p = (char)toupper((unsigned char)*p);
    c.mark = c.athos = false;
    char *keep[4];
    int nk = 0, idx = 0;
    for (char *p = strtok(buf, "/"); p; p = strtok(nullptr, "/"), idx++) {
        if (!strcmp(p, "P") || !strcmp(p, "M") || !strcmp(p, "QRP")) continue;
        if (!strcmp(p, "A") && idx > 0) { c.athos = true; continue; }
        if (!strcmp(p, "MM") || !strcmp(p, "AM") || !strcmp(p, "LH") || !strcmp(p, "LGT")) { c.mark = true; continue; }
        if (p[1] == '\0' && isdigit((unsigned char)p[0])) continue;
        if (nk < 4) keep[nk++] = p;
    }
    if (nk == 0) {
        snprintf(c.op, sizeof(c.op), "%.15s", src);
        snprintf(c.base, sizeof(c.base), "%.15s", src);
        for (char *p = c.op; *p; p++) *p = (char)toupper((unsigned char)*p);
        for (char *p = c.base; *p; p++) *p = (char)toupper((unsigned char)*p);
        return;
    }
    int b = 0, o = 0;
    for (int i = 1; i < nk; i++) { if (strlen(keep[i]) > strlen(keep[b])) b = i; if (strlen(keep[i]) < strlen(keep[o])) o = i; }
    snprintf(c.base, sizeof(c.base), "%.15s", keep[b]);
    snprintf(c.op,   sizeof(c.op),   "%.15s", keep[o]);
}

static bool ndxException(const NdxCall &nc, const char *item)
{
    const char *sl = strchr(item, '/');
    if (!sl) return ndxTok(item, nc.op);
    char head[12];
    snprintf(head, sizeof(head), "%.*s", (int)(sl - item), item);
    return (sl[1] == 'A' && nc.athos) && ndxTok(head, nc.base);      // SV/A: Mount Athos
}

// An unusual callsign (a special event, a long or odd one) is kept even when its prefix is on the non-DX lists
// A call that looks like a special event station: a special prefix, a long call, a long suffix (4 and more letters), more than one digit after the prefix,
// the area digit 0 (a local call only, and not after the ordinary 0 areas of NONDX_ZERO_OK), or the comment says special event
// A mask matches the start of the call: a letter or digit as it is, # = a digit, ? = a letter, @ = any letter or digit, [A-C0] = one of the listed characters
static bool ndxMaskChar(char m, char c)
{
    return m == '#' ? isdigit((unsigned char)c) != 0 : m == '?' ? isalpha((unsigned char)c) != 0 : m == '@' ? isalnum((unsigned char)c) != 0 : m == c;
}
static bool ndxMask(const char *m, const char *s)
{
    while (*m) {
        if (!*s) return false;
        const char c = (char)toupper((unsigned char)*s);
        if (*m == '[') {
            bool ok = false;
            for (m++; *m && *m != ']'; ) {
                if (m[1] == '-' && m[2] && m[2] != ']') { if (c >= m[0] && c <= m[2]) ok = true; m += 3; }
                else { if (ndxMaskChar(m[0], c)) ok = true; m++; }
            }
            if (*m == ']') m++;
            if (!ok) return false;
        } else {
            if (!ndxMaskChar(*m, c)) return false;
            m++;
        }
        s++;
    }
    return true;
}
static bool ndxAnyMask(const char *const *list, size_t n, const char *call)
{
    for (size_t i = 0; i < n; i++) if (ndxMask(list[i], call)) return true;
    return false;
}

static bool ndxSpecial(const NdxCall &nc, uint8_t flags, bool local)
{
    if (flags & 1) return true;
    const char *b = nc.base;
    const int len = (int)strlen(b);
    int suf = 0;
    while (suf < len && isalpha((unsigned char)b[len - 1 - suf])) suf++;
    if (suf == 0 || suf == len) return false;                        // no letters at the end / no digit at all: not recognised here
    if (suf >= 4 || len > 6) return true;                            // a suffix of four and more letters, or more than 6 characters
    {                                                                // more than one digit after the letters of the prefix (SP100A, DL10AB)
        int i = 0;
        while (i < len && !isdigit((unsigned char)b[i])) i++;
        int d = 0;
        while (i + d < len && isdigit((unsigned char)b[i + d])) d++;
        if (i >= 2 && d >= 2) return true;
    }
    const int pre = len - suf - 1;                                   // the characters before the area digit
    if (local && pre >= 1 && b[len - suf - 1] == '0') {              // the area digit 0: special event calls (DL0, SP0 ...) except the ordinary 0 areas
        for (size_t k = 0; k < sizeof(NONDX_ZERO_OK) / sizeof(NONDX_ZERO_OK[0]); k++) {
            const size_t n = strlen(NONDX_ZERO_OK[k]);
            if ((int)n == pre && !strncmp(b, NONDX_ZERO_OK[k], n)) return false;
        }
        return true;
    }
    return ndxAny(NONDX_SPECIAL, sizeof(NONDX_SPECIAL) / sizeof(NONDX_SPECIAL[0]), b);   // prefixes used for special events
}

// Other unusual calls (not a special event): a rare prefix (NONDX_UNUSUAL), a /MM /AM /LH /LGT mark (a suffix of one letter is an ordinary call), no letters at the end / no digit at all, or no prefix
static bool ndxOdd(const NdxCall &nc, bool local)
{
    if (nc.mark) return true;
    const char *b = nc.base;
    if (ndxAny(NONDX_UNUSUAL, sizeof(NONDX_UNUSUAL) / sizeof(NONDX_UNUSUAL[0]), b)) return true;   // rare prefixes, organisations
    if (ndxAnyMask(NONDX_UNASSIGNED, sizeof(NONDX_UNASSIGNED) / sizeof(NONDX_UNASSIGNED[0]), nc.op)) return true;   // a prefix that is not issued
    const int len = (int)strlen(b);
    int suf = 0;
    while (suf < len && isalpha((unsigned char)b[len - 1 - suf])) suf++;
    if (suf == 0 || suf == len) return true;
    const int pre = len - suf - 1;
    return pre < 1 || !isdigit((unsigned char)b[len - suf - 1]);
}

// true = the spot is not listed. Every spot has one class (the first that fits): IOTA / SOTA ..., DX expedition, special, unusual, other DX, other local
// The switch of the class of the spot: 0 = hidden, 1 = shown, 2 = shown and the callsign blinks
static uint8_t dxClassMode(const DxSpot &sp)
{
    if (sp.flags & 2) return cfg.dxShA;
    NdxCall nc;
    ndxSplit(sp.call, nc);
    if ((sp.flags & 4) || ndxAnyMask(NONDX_DXPED, sizeof(NONDX_DXPED) / sizeof(NONDX_DXPED[0]), nc.op)) return cfg.dxShE;   // the comment says DX expedition, or a rare place
    const uint32_t bit = 1u << sp.band;
    const bool onBand = (NONDX_BANDS & bit) != 0;
    bool local = false;                                              // a call of the local lists, on the listed bands, that is not an exception
    if (onBand) {
        local = ndxAny(NONDX_PREFIXES, sizeof(NONDX_PREFIXES) / sizeof(NONDX_PREFIXES[0]), nc.op);
        for (size_t i = 0; local && i < sizeof(NONDX_EXC) / sizeof(NONDX_EXC[0]); i++) if (ndxException(nc, NONDX_EXC[i])) local = false;
    }
    if (ndxSpecial(nc, sp.flags, local)) return cfg.dxShS;
    if (ndxOdd(nc, local)) return cfg.dxShU;
    if (cfg.dxRus && nc.op[2] >= '1' && nc.op[2] <= '9' &&
        ((nc.op[0] == 'R' && isalpha((unsigned char)nc.op[1])) || (nc.op[0] == 'U' && nc.op[1] >= 'A' && nc.op[1] <= 'I'))) return 0;   // the common Russian calls R?1 .. R?9 and UA1 .. UI9 (area 0 stays)
    return local ? cfg.dxShL : cfg.dxShD;
}
static bool dxNonDxHide(const DxSpot &sp) { return dxClassMode(sp) == 0; }

static DxSpot dxPend[DX_KEEP];                 // the spots of the last answer (newest first), moved to the list when it is complete
static int    dxNPend = 0;

// One spot to the front of the list (a duplicate of a spot that is already there is dropped)
static void dxClear()                                          // the list and the history are erased (the next answer of the cluster fills it again)
{
    portENTER_CRITICAL(&g_mux);
    g_dxN = 0;
    portEXIT_CRITICAL(&g_mux);
    dxPage = 0;
    dxUiForce = true;
}

static void dxHistTrim()                                       // fewer history pages: the oldest spots are dropped
{
    portENTER_CRITICAL(&g_mux);
    if (g_dxN > cfg.dxHist * 4) g_dxN = cfg.dxHist * 4;
    portEXIT_CRITICAL(&g_mux);
}

static void dxcInsert(const DxSpot &sp)
{
    portENTER_CRITICAL(&g_mux);
    bool dup = false;
    for (int j = 0; j < g_dxN && !dup; j++)
        dup = (fabsf(g_dx[j].khz - sp.khz) < 0.05f && g_dx[j].hhmm == sp.hhmm && !strcmp(g_dx[j].call, sp.call));
    if (!dup) {
        const int cap = cfg.dxHist * 4;                            // the history pages set the number of spots kept
        const int keep = (g_dxN < cap) ? g_dxN : cap - 1;
        memmove(&g_dx[1], &g_dx[0], keep * sizeof(DxSpot));
        g_dx[0] = sp;
        g_dxN = keep + 1;
    }
    portEXIT_CRITICAL(&g_mux);
}

static void dxcCommit()
{
    for (int i = dxNPend - 1; i >= 0; i--) dxcInsert(dxPend[i]);     // the answer comes newest first: the oldest goes in first
    dxNPend = 0;
}

static int dxcReadWait(WiFiClient &cli)
{
    const uint32_t t0 = millis();
    while (!cli.available() && cli.connected() && (uint32_t)(millis() - t0) < 200) vTaskDelay(pdMS_TO_TICKS(5));
    return cli.available() ? cli.read() : -1;
}

// One data byte of the telnet stream; the option negotiation (IAC ...) is answered with "I do not do any option" and dropped
static int dxcRead(WiFiClient &cli)
{
    const int c = cli.read();
    if (c != 255) return c;
    const int cmd = dxcReadWait(cli);
    if (cmd == 251 || cmd == 253) {                                           // WILL / DO -> DONT / WONT
        const int opt = dxcReadWait(cli);
        const uint8_t r[3] = { 255, (uint8_t)(cmd == 253 ? 252 : 254), (uint8_t)opt };
        cli.write(r, 3);
    } else if (cmd == 252 || cmd == 254) {
        dxcReadWait(cli);
    } else if (cmd == 250) {                                                  // subnegotiation: up to IAC SE
        int prev = 0;
        for (;;) { const int b = dxcReadWait(cli); if (b < 0 || (prev == 255 && b == 240)) break; prev = b; }
    }
    return -1;
}

static bool dxcLogin(WiFiClient &cli)
{
    char acc[240] = "";
    size_t n = 0;
    const uint32_t t0 = millis();
    while ((uint32_t)(millis() - t0) < 10000 && cli.connected()) {
        while (cli.available()) {
            const int c = dxcRead(cli);
            if (c < 0) continue;
            if (n >= sizeof(acc) - 1) { memmove(acc, acc + 120, n - 120); n -= 120; }
            acc[n++] = (char)tolower(c);
            acc[n] = '\0';
        }
        if (strstr(acc, "login:") || strstr(acc, "call:") || strstr(acc, "callsign") || strstr(acc, "your call")) {
            cli.print(cfg.dxCall);
            cli.print("\r\n");
            vTaskDelay(pdMS_TO_TICKS(1500));
            while (cli.available()) dxcRead(cli);                               // the welcome text
            return true;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    return false;
}

static void dxcTask(void *)
{
    WiFiClient cli;
    uint32_t lastPoll = 0, lastRx = 0, lastWifi = 0, lastModeOff = 0, lastLog = 0;
    uint32_t nLines = 0, nLive = 0, nAns = 0;                                   // counters for the serial log
    char line[200];
    int ln = 0;
    for (;;) {
        const bool want = dxLive() && backlightApplied != 0;                    // the page was shown in the last 5 min; not with the screen dark at night
        if ((uint32_t)(millis() - lastLog) > 20000UL) {                         // a status line every 20 s (for the diagnosis)
            lastLog = millis();
            Serial.printf("[DX] want %d  live %d  backlight %d  wifi mode %d status %d  state %d  lines %lu (live spots %lu, answer spots %lu)\n",
                          (int)want, (int)dxLive(), backlightApplied, (int)WiFi.getMode(), (int)WiFi.status(), (int)dxState,
                          (unsigned long)nLines, (unsigned long)nLive, (unsigned long)nAns);
        }
        if (dxcRestart) { dxcRestart = false; cli.stop(); ln = 0; dxNPend = 0; }
        if (!want) {
            if (cli.connected()) cli.stop();
            dxState = 0;
            if (!netBusy && WiFi.getMode() != WIFI_OFF) {                      // the page is not in use (or the screen is dark): the WiFi is off, too
                WiFi.disconnect(true);
                WiFi.mode(WIFI_OFF);
                lastModeOff = 0;                                               // and comes back at once when the screen is on again
            }
            vTaskDelay(pdMS_TO_TICKS(500));
            continue;
        }
        if (WiFi.status() != WL_CONNECTED) {
            dxState = 1;
            if (!netBusy) {
                if (WiFi.getMode() == WIFI_OFF) {                                // no session has brought the WiFi up (yet)
                    if (lastModeOff == 0 || millis() - lastModeOff > 120000UL) { lastModeOff = millis() | 1; requestNet(REQ_INDICES); }
                } else if (millis() - lastWifi > 20000UL) { lastWifi = millis(); WiFi.reconnect(); }
            }
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        if (!cfg.dxCall[0]) { dxState = 4; vTaskDelay(pdMS_TO_TICKS(1000)); continue; }
        if (!cli.connected()) {
            dxState = 1;
            ln = 0;
            dxNPend = 0;
            Serial.printf("[DX] connecting to %s:%d as %s\n", cfg.dxHost, (int)cfg.dxPort, cfg.dxCall);
            const bool okConn = cli.connect(cfg.dxHost, cfg.dxPort, 6000);
            const bool okLogin = okConn && dxcLogin(cli);
            Serial.printf("[DX] connect %d, login %d\n", (int)okConn, (int)okLogin);
            if (!okConn || !okLogin) {
                cli.stop();
                dxState = 3;
                for (int i = 0; i < 15 && !dxcRestart && cfg.dxcOn; i++) vTaskDelay(pdMS_TO_TICKS(1000));   // try again in 15 s
                continue;
            }
            dxState = 2;
            lastPoll = 0;
        }
        int guard = 0;
        while (cli.available() && guard++ < 800) {
            const int c = dxcRead(cli);
            if (c < 0) continue;
            lastRx = millis();
            if (c == '\n') {
                line[ln] = '\0';
                ln = 0;
                DxSpot sp;
                nLines++;
                if (dxParse(line, sp)) {
                    if (!strncasecmp(line, "DX de", 5)) { dxcInsert(sp); nLive++; }     // a spot the cluster sends by itself: straight into the list
                    else if (dxNPend < DX_KEEP) { dxPend[dxNPend++] = sp; nAns++; }     // a line of the answer of sh/dx (newest first)
                } else if (nLines <= 6) Serial.printf("[DX] line not a spot: %.90s\n", line);   // the first lines (welcome text) are shown once
            } else if (c != '\r' && ln < (int)sizeof(line) - 1) line[ln++] = (char)c;
        }
        if (dxNPend > 0 && (uint32_t)(millis() - lastRx) > 600) dxcCommit();     // the answer is complete
        if (lastPoll == 0 || (uint32_t)(millis() - lastPoll) >= (uint32_t)cfg.dxInt * 1000UL) {
            { char sh[24]; snprintf(sh, sizeof(sh), "sh/dx %d\r\n", cfg.dxHist * 4 < DX_SH_MAX ? cfg.dxHist * 4 : DX_SH_MAX); cli.print(sh); }
            lastPoll = millis();
            if (lastPoll == 0) lastPoll = 1;
        }
        vTaskDelay(pdMS_TO_TICKS(40));
    }
}

// The 4 lines of the DX cluster page (once a second, only while the page is shown)
static void dxcUiTick()
{
    static uint32_t last = 0;
    if (!dxUiForce && (uint32_t)(millis() - last) < 1000) return;
    dxUiForce = false;
    last = millis();
    if (lblDxc == nullptr || lv_obj_has_flag(lblDxc, LV_OBJ_FLAG_HIDDEN)) return;
    dxSeenMs = millis() | 1;                                    // the page is on the screen
    static DxSpot loc[DX_KEEP];                                 // static: too big for the stack of the loop task
    int n;
    portENTER_CRITICAL(&g_mux);
    n = g_dxN;
    memcpy(loc, g_dx, n * sizeof(DxSpot));
    portEXIT_CRITICAL(&g_mux);
    const time_t now = time(nullptr);
    struct tm tm;
    gmtime_r(&now, &tm);
    const int nowMin = tm.tm_hour * 60 + tm.tm_min;
    const bool timeOk = timeIsValid(now);
    static const char *const modeShort[3] = { "CW", "SSB", "DIG" };
    static const char *const subShort[10] = { "FT4", "FT8", "RTT", "MFS", "SST", "HEL", "PSK", "D?", "WSP", "Oth" };   // a digital spot shows its submode instead of DIG
    static int pick[DX_KEEP];
    int np = 0;                                  // the spots that pass the band / mode / age filters, newest first
    for (int i = 0; i < n; i++) {
        const DxSpot &sp = loc[i];
        if (!((cfg.dxBands >> sp.band) & 1) || !((cfg.dxModes >> sp.mode) & 1)) continue;
        if (sp.mode == 2 && !(cfg.dxSub & 1) && !(sp.sub == 7 || (cfg.dxSub >> (sp.sub < 7 ? 1 + sp.sub : sp.sub)) & 1)) continue;      // digital submode filter ("all" = off)
        if (!dxFilterOk(sp.call)) continue;
        if (dxNonDxHide(sp)) continue;
        const int spMin = (sp.hhmm / 100) * 60 + sp.hhmm % 100;
        if (timeOk && (nowMin - spMin + 1440) % 1440 > (int)cfg.dxAge) continue;
        pick[np++] = i;
    }
    if (dxPage > 0 && (uint32_t)(millis() - dxPageMs) > 30000UL) dxPage = 0;      // the history is left alone: back to the newest spots
    const int maxPage = np > 0 ? (np - 1) / 4 : 0;
    if (dxPage > maxPage) dxPage = maxPage;
    static uint32_t blinkMs = 0;                                 // a spot of a BLINK class: the callsign is white for 1 s, orange for 1 s
    static bool blinkPh = false;
    if ((uint32_t)(millis() - blinkMs) >= 1000) { blinkMs = millis(); blinkPh = !blinkPh; }
    char q[64] = "", c[96] = "", m[32] = "", k[128] = "", msg[120] = "";
    int shown = 0;
    for (int j = dxPage * 4; j < np && shown < 4; j++) {
        const DxSpot &sp = loc[pick[j]];
        const char *sep = shown ? "\n" : "";
        snprintf(q + strlen(q), sizeof(q) - strlen(q), "%s%.1f", sep, sp.khz);
        if (blinkPh && dxClassMode(sp) == 2) snprintf(c + strlen(c), sizeof(c) - strlen(c), "%s#%06X %s#", sep, (unsigned)COL_HIGH, sp.call);
        else                                 snprintf(c + strlen(c), sizeof(c) - strlen(c), "%s%s", sep, sp.call);
        snprintf(m + strlen(m), sizeof(m) - strlen(m), "%s%s", sep, sp.mode == 2 ? subShort[sp.sub > 9 ? 9 : sp.sub] : modeShort[sp.mode]);
        snprintf(k + strlen(k), sizeof(k) - strlen(k), "%s%s", sep, dxCountryOf(sp.call));
        shown++;
    }
    if (!shown) {
        switch (dxState) {
        case 4:  snprintf(msg, sizeof(msg), "Enter your callsign:\nlong press here ->\nDX spots settings"); break;
        case 3:  snprintf(msg, sizeof(msg), "DX spots: no connection\nto the cluster %s:%d", cfg.dxHost, (int)cfg.dxPort); break;
        case 2:  snprintf(msg, sizeof(msg), " No spots for the chosen bands,\n modes and filters"); break;
        default: snprintf(msg, sizeof(msg), "DX spots: connecting..."); break;
        }
    }
    char pg[8];                                                  // the page of the history: the viewed page / the number of pages
    snprintf(pg, sizeof(pg), "%d/%d", dxPage + 1, maxPage + 1);
    lv_obj_t *const lbl[6] = { lblDxQ, lblDxC, lblDxM, lblDxK, lblDxc, lblDxP };
    const char *const txt[6] = { q, c, m, k, msg, pg };
    for (int i = 0; i < 6; i++) if (strcmp(txt[i], lv_label_get_text(lbl[i]))) lv_label_set_text(lbl[i], txt[i]);
}

void setup()
{
    Serial.begin(115200);
    delay(300);
    Serial.printf("\n[BOOT] SpaceClock start, reset reason %d, flash %u MB, PSRAM %u KB\n",
                  (int)esp_reset_reason(), (unsigned)(ESP.getFlashChipSize() >> 20), (unsigned)(ESP.getPsramSize() >> 10));

    settingsLoad();                             // WiFi, QTH, time zone, stations, hours ... from flash
    bootStep("settings");

    neopixelWrite(STORM_LED_PIN, 0, 0, 0);      // RGB LED off

    prefs.begin("spaceclock", true);            // stored brightness (flash)
    backlightLevel = prefs.getUChar("backlight", BACKLIGHT_LEVEL);
    prefs.end();
    if (backlightLevel < BACKLIGHT_MIN) backlightLevel = BACKLIGHT_MIN;

    bootStep("tft.begin");
#if DISPLAY_LOVYANGFX
    tft.init();                                 // init of the ILI9341 (LovyanGFX)
#else
    tft.begin();                                // init of the ILI9341 (TFT_eSPI)
#endif
    tft.setRotation(TFT_ROTATION);
    tft.fillScreen(TFT_BLACK);
    bootStep("tft ready");
    backlightInit();
    backlightWrite(backlightLevel);
    backlightApplied = backlightLevel;
    bootStep("backlight");

    touchInit();
    bootStep("touch");

    lvgl_port_init();
    bootStep("lvgl");
    buildUi();
    bootStep("buildUi");
    showSolarData(NAN, NAN, -1, -1, -1, NAN, "", false, 0, false, false);
    bootStep("first draw");

    // The RTC runs on UTC; the TZ variable only matters for localtime_r() (local clock, download window)
    setenv("TZ", TZ_LOCAL_STRING, 1);
    tzset();

    // The daily drift estimate is measured from the start (RAM only): after a reset it begins at 0
    driftAv = 0.0f;
    lastSyncEpoch = 0;
    Serial.println("[RTC] driftAv = 0 (measured from the start, not stored)");

    sntp_set_time_sync_notification_cb(ntpSyncCallback);

    // Background network task; first session: set the RTC and download all the data
#if !DEBUG_NO_NET
    xTaskCreatePinnedToCore(netTask, "net", 16384, NULL, 1, &netTaskHandle, 0);
    xTaskCreatePinnedToCore(dxcTask, "dxc", 8192, NULL, 1, NULL, 0);
    requestNet(REQ_NTP | REQ_IONO | REQ_INDICES | REQ_STORM);   // the first check also fills CAPE / LI and the weather (VOACAP: only when its page is shown)
#endif
    bootStep("net task");

    updateClock();
    updateBeacon(true);
    bootStep("setup done");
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
    if (wakeActive) {                                                  // a touch switched the night-off display on: 15 s after the last touch
        if ((int32_t)(nowMs - wakeUntilMs) < 0) { if (want == 0) want = backlightLevel; }
        else wakeActive = false;
    }
    nightDimOn = false;
    if (want > 0 && timeIsValid(now) && solarZenithRad(qthLat, qthLong, now) > 1.4208f) {   // the sun is below the horizon (zenith > 90.83 deg) at the QTH:
        want = (want * 8 + 5) / 10;                                                         // 80 % of the set brightness (kept above 0 = display on)
        if (want < 1) want = 1;
        nightDimOn = true;
    }
    if (want != backlightApplied) {
        backlightApplied = want;
        backlightWrite(want);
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
        if (stormMode) {                                         // LED edges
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
    updateAlert();
    maximTick();
    dxcUiTick();
    updateDiag();
    pressSeedApply();
    stormProcessResult();
    topMidTick();
    netStatusTick();
    scheduler();
    stormLedUpdate();
    stormTextUpdate();
    lv_timer_handler();
    propTextTick();
    updateBacklight();
    idleWait();
}
