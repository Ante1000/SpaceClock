// VOACAP chart test for the Waveshare ESP32-S3-Touch-AMOLED-1.64 (280 x 456, SH8601 over QSPI, FT3168 touch), LVGL 8.3.x.
//
// What it does: downloads the band reliability prediction (24 hours x 9 bands, 80 ... 10 m) from a VOACAP service for six
// regions (default values, no settings menu) and draws it as a coloured chart. The region changes every 15 s (a tap on
// the screen goes to the next one). The sketch only TESTS the drawing and the download.
//
// Data source: a service that answers like the "fetchBandConditions" page of HamClock, e.g. a self-hosted instance of
// https://github.com/openhamclock/voacap-service (AGPLv3; only its request / answer format is used here, no code of it).
// Set VOACAP_URL below. When the server cannot be reached (or the URL is empty) the sketch draws SAMPLE DATA, clearly
// marked on the screen, so that the chart itself can still be checked.
//
// Display and touch drivers: from the Waveshare example "06_LVGL_Test" (lcd_bsp.c, esp_lcd_sh8601.c, FT3168.cpp ...).
// The only change in them is the LVGL task stack (lcd_config.h: 8 KB, the chart is drawn by custom code).
// lv_conf.h: LV_COLOR_DEPTH 16, a Montserrat 12 / 16 / 24 font (the nearest enabled one is used).
// Board: ESP32S3 Dev Module, Flash 16 MB, PSRAM "OPI PSRAM", USB CDC On Boot "Enabled".
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <time.h>
#include "lcd_bsp.h"
#include "FT3168.h"
#include "lcd_config.h"

// ---------------------------------------------------------------------------------------------------
//  Configuration (defaults)
// ---------------------------------------------------------------------------------------------------
#define WIFI_SSID      "YOUR_WIFI_SSID"                 // your WiFi (2.4 GHz)
#define WIFI_PASSWORD  "YOUR_WIFI_PASSWORD"

// VOACAP service (HamClock-compatible "fetchBandConditions"): http:// or https://. Default: the public server of the
// Open HamClock Backend (OHB) community project (the original Clear Sky Institute service of HamClock has been shut down).
// Be gentle with it: this sketch sends 6 requests per hour. A self-hosted server also works, e.g.
// http://192.168.1.50:8080/ham/HamClock/fetchBandConditions.pl (openhamclock/voacap-service).
#define VOACAP_URL     "https://ohb.hamclock.app/ham/HamClock/fetchBandConditions.pl"

#define HOME_LAT       50.04f                           // transmitter = home QTH (Krakow)
#define HOME_LON       19.95f
#define VC_POWER_W     100                              // transmitter power [W]
#define VC_MODE        19                               // emission code of the service: 19 = CW (38 = SSB, 13 = FT8)
#define VC_TOA         3.0f                             // minimum take-off angle [deg]

#define BACKLIGHT_LEVEL     180                         // screen brightness 0 ... 255
#define HTTP_USER_AGENT     "ESP32-SpaceClock"
#define REFRESH_MS          (60UL * 60UL * 1000UL)      // new download every hour
#define RETRY_MS            (2UL * 60UL * 1000UL)       // ... or after 2 min when nothing could be downloaded
#define REGION_PERIOD_MS    15000UL                     // the chart changes to the next region every 15 s

// Target regions (receiver), default points
struct Region { const char *abbr; const char *name; float lat, lon; };
static const int NREG = 6;
static const Region REG[NREG] = {
  { "NAE", "North America E (New York)",  40.71f,  -74.01f },
  { "NAW", "North America W (Los Angeles)", 34.05f, -118.24f },
  { "JA",  "Japan (Tokyo)",               35.69f,  139.69f },
  { "SA",  "South America (Sao Paulo)",  -23.55f,  -46.63f },
  { "OC",  "Oceania (Sydney)",           -33.87f,  151.21f },
  { "ZA",  "South Africa (Cape Town)",   -33.93f,   18.42f },
};

// ---------------------------------------------------------------------------------------------------
//  Data shared between the network task and the LVGL task
// ---------------------------------------------------------------------------------------------------
static const int NB = 9;                                // bands in the answer: 80 60 40 30 20 17 15 12 10 m
static const char *const BAND_NAME[NB] = { "80", "60", "40", "30", "20", "17", "15", "12", "10" };

struct VcData { bool valid; bool sample; uint8_t rel[24][NB]; };   // reliability 0..100 % for every UTC hour and band
static VcData g_vc[NREG];
static char   g_status[64] = "starting ...";
static volatile uint32_t g_version = 0;                 // incremented whenever the data or the status change
static portMUX_TYPE g_mux = portMUX_INITIALIZER_UNLOCKED;

static void setStatus(const char *s)
{
  portENTER_CRITICAL(&g_mux);
  snprintf(g_status, sizeof(g_status), "%s", s);
  g_version++;
  portEXIT_CRITICAL(&g_mux);
  Serial.println(s);
}

// ---------------------------------------------------------------------------------------------------
//  VOACAP answer parser. Answer: line 0 = 9 reliabilities (0..1) of UTC hour 0, line 1 = echo "100W,CW,TOA>3,SP,S=..",
//  then "<hour> v,v,...,v" for hours 1 ... 23 (and the hour 0 once more).
// ---------------------------------------------------------------------------------------------------
static int parseValues(const char *q, float *v)
{
  int n = 0;
  while (n < NB) {
    char *e = nullptr;
    const double d = strtod(q, &e);
    if (e == q) break;
    v[n++] = (float)d;
    q = e;
    if (*q == ',') q++; else break;
  }
  return n;
}

static bool parseBody(const String &body, VcData *out)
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
      hour = 0;                                         // first line: the values of hour 0 without a prefix
    } else {
      char *e = nullptr;
      const long h = strtol(q, &e, 10);
      if (e != q && *e == ' ' && h >= 0 && h <= 23) { hour = (int)h; q = e + 1; }   // the echo line is skipped here
    }
    lineNo++;
    if (hour < 0) continue;
    float v[NB];
    if (parseValues(q, v) != NB) continue;
    for (int b = 0; b < NB; b++) {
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

// Request for one region; true when a complete answer was parsed into g_vc[r]
static bool fetchRegion(int r, int year, int month, bool retry)
{
  String url = VOACAP_URL;
  url += (url.indexOf('?') >= 0) ? "&" : "?";
  url += "YEAR=" + String(year) + "&MONTH=" + String(month);
  url += "&RXLAT=" + String(REG[r].lat, 2) + "&RXLNG=" + String(REG[r].lon, 2);   // receiver: the region
  url += "&TXLAT=" + String(HOME_LAT, 2) + "&TXLNG=" + String(HOME_LON, 2);       // transmitter: home QTH
  url += "&PATH=0&POW=" + String(VC_POWER_W) + "&MODE=" + String(VC_MODE) + "&TOA=" + String(VC_TOA, 1);

  WiFiClientSecure sslClient;
  WiFiClient       plainClient;
  HTTPClient       http;
  http.setTimeout(15000);
  bool began;
  if (url.startsWith("https")) {
    sslClient.setInsecure();                            // test sketch: the certificate is not checked
    began = http.begin(sslClient, url);
  } else {
    began = http.begin(plainClient, url);
  }
  if (!began) return false;
  http.addHeader("User-Agent", HTTP_USER_AGENT);
  const int code = http.GET();
  Serial.printf("[VOACAP] %s HTTP %d\n", REG[r].abbr, code);
  if (code != HTTP_CODE_OK) { http.end(); return false; }
  String body = http.getString();
  http.end();

  static VcData tmp;                                    // static: too big for the task stack
  if (!parseBody(body, &tmp)) { Serial.println("[VOACAP] incomplete answer"); return false; }
  int sum = 0;
  for (int h = 0; h < 24; h++) for (int b = 0; b < NB; b++) sum += tmp.rel[h][b];
  if (sum == 0) {                                       // the OHB server may answer an uncached request with zeros: ask once more
    Serial.printf("[VOACAP] %s: all zeros%s\n", REG[r].abbr, retry ? ", retrying" : "");
    if (retry) { vTaskDelay(pdMS_TO_TICKS(8000)); return fetchRegion(r, year, month, false); }
    return false;
  }
  tmp.valid = true;
  tmp.sample = false;
  portENTER_CRITICAL(&g_mux);
  g_vc[r] = tmp;
  g_version++;
  portEXIT_CRITICAL(&g_mux);
  return true;
}

// Sample data for the cases without a server: a day / night pattern. NOT a prediction.
static void makeSample(int r)
{
  static VcData tmp;
  for (int h = 0; h < 24; h++) {
    const float day = 0.5f + 0.5f * cosf((h - 13 + r * 2) * 2.0f * (float)M_PI / 24.0f);   // high around 13 UT
    for (int b = 0; b < NB; b++) {
      const float f = 3.6f + b * 2.9f;                                                      // rough band frequency
      float s;
      if (f > 14.0f) s = day * 1.25f - 0.08f * (b - 4) + 0.05f;                             // high bands: day only
      else           s = 1.05f - day * 0.85f - 0.04f * (4 - b);                             // low bands: night
      int pct = (int)(s * 100.0f);
      tmp.rel[h][b] = (uint8_t)(pct < 0 ? 0 : (pct > 100 ? 100 : pct));
    }
  }
  tmp.valid = true;
  tmp.sample = true;
  portENTER_CRITICAL(&g_mux);
  g_vc[r] = tmp;
  g_version++;
  portEXIT_CRITICAL(&g_mux);
}

// ---------------------------------------------------------------------------------------------------
//  Network task (core 0): WiFi, NTP, download of the six regions, then a pause
// ---------------------------------------------------------------------------------------------------
static bool timeValid() { return time(nullptr) > 1700000000L; }

static void netTask(void *)
{
  for (;;) {
    bool allOk = false;
    int got = 0;
    setStatus("WiFi ...");
    WiFi.mode(WIFI_STA);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && (uint32_t)(millis() - t0) < 20000UL) vTaskDelay(pdMS_TO_TICKS(100));
    if (WiFi.status() == WL_CONNECTED) {
      if (!timeValid()) {                               // UTC from NTP (needed for the month and the "now" mark)
        setStatus("NTP ...");
        configTime(0, 0, "pool.ntp.org", "time.nist.gov");
        t0 = millis();
        while (!timeValid() && (uint32_t)(millis() - t0) < 10000UL) vTaskDelay(pdMS_TO_TICKS(100));
      }
      if (timeValid() && VOACAP_URL[0] != '\0') {
        struct tm u;
        const time_t now = time(nullptr);
        gmtime_r(&now, &u);
        int failures = 0;
        for (int r = 0; r < NREG && failures < 2; r++) {
          char s[48];
          snprintf(s, sizeof(s), "VOACAP %s ...", REG[r].abbr);
          setStatus(s);
          if (fetchRegion(r, u.tm_year + 1900, u.tm_mon + 1, true)) { got++; failures = 0; } else failures++;
        }
        allOk = (got == NREG);
      }
      WiFi.disconnect(true);
      WiFi.mode(WIFI_OFF);
    }
    // Regions without server data show SAMPLE DATA (clearly marked), regions with data keep the real values
    for (int r = 0; r < NREG; r++) if (!g_vc[r].valid) makeSample(r);
    char s[64];
    if (got > 0)      snprintf(s, sizeof(s), "server data: %d of %d regions", got, NREG);
    else if (!timeValid()) snprintf(s, sizeof(s), "no WiFi / time: SAMPLE DATA");
    else              snprintf(s, sizeof(s), "no answer from the server: SAMPLE DATA");
    setStatus(s);
    vTaskDelay(pdMS_TO_TICKS(allOk ? REFRESH_MS : RETRY_MS));
  }
}

// ---------------------------------------------------------------------------------------------------
//  Screen (everything below runs in the LVGL task with the LVGL lock held)
// ---------------------------------------------------------------------------------------------------
#if LV_FONT_MONTSERRAT_24
#define FONT_L (&lv_font_montserrat_24)
#elif LV_FONT_MONTSERRAT_20
#define FONT_L (&lv_font_montserrat_20)
#else
#define FONT_L LV_FONT_DEFAULT
#endif
#if LV_FONT_MONTSERRAT_16
#define FONT_M (&lv_font_montserrat_16)
#else
#define FONT_M LV_FONT_DEFAULT
#endif
#if LV_FONT_MONTSERRAT_12
#define FONT_S (&lv_font_montserrat_12)
#else
#define FONT_S LV_FONT_DEFAULT
#endif

#define CH_X0     36                                    // chart: 24 hours x 9 bands
#define CH_Y0     96
#define CELL_W    10
#define CELL_H    28

static lv_obj_t *lblClock, *lblAbbr, *lblName, *lblStatus, *chartBox;
static int      shown = 0;
static uint32_t shownSinceMs = 0, lastVersion = 0xFFFFFFFFUL;

static lv_obj_t *mkLabel(const lv_font_t *font, uint32_t color, lv_coord_t x, lv_coord_t y, lv_coord_t w,
                         lv_text_align_t align, const char *text)
{
  lv_obj_t *l = lv_label_create(lv_scr_act());
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  lv_obj_set_style_text_align(l, align, 0);
  lv_label_set_long_mode(l, LV_LABEL_LONG_CLIP);
  lv_obj_set_width(l, w);
  lv_obj_set_pos(l, x, y);
  lv_label_set_text(l, text);
  return l;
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

// The chart: rows from the top 10 m ... 80 m, columns 0 ... 23 UTC, a white mark above the current hour
static void chartDrawCb(lv_event_t *e)
{
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  VcData d;
  portENTER_CRITICAL(&g_mux);
  d = g_vc[shown];
  portEXIT_CRITICAL(&g_mux);
  if (!d.valid) return;
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_opa = LV_OPA_COVER;
  dsc.radius = 0;
  for (int r = 0; r < NB; r++) {
    const int band = NB - 1 - r;                        // top row = 10 m
    for (int h = 0; h < 24; h++) {
      const int pct = d.rel[h][band];
      const uint32_t c = (pct >= 65) ? 0x3CC85A : (pct >= 35) ? 0xF0C828 : (pct >= 10) ? 0xDC3C3C : 0x142234;
      dsc.bg_color = lv_color_hex(c);
      fillRect(ctx, &dsc, CH_X0 + h * CELL_W, CH_Y0 + r * CELL_H, CELL_W - 1, CELL_H - 1);
    }
  }
  const time_t now = time(nullptr);
  if (now > 1700000000L) {                              // current UTC hour
    dsc.bg_color = lv_color_hex(0xFFFFFF);
    fillRect(ctx, &dsc, CH_X0 + (int)((now / 3600) % 24) * CELL_W, CH_Y0 - 8, CELL_W - 1, 4);
  }
}

static void showRegion()
{
  lv_label_set_text(lblAbbr, REG[shown].abbr);
  lv_label_set_text(lblName, REG[shown].name);
  shownSinceMs = millis();
  lv_obj_invalidate(chartBox);
}

static void screenClickCb(lv_event_t *)                 // tap: next region at once
{
  shown = (shown + 1) % NREG;
  showRegion();
}

static void uiTick(lv_timer_t *)                        // every 500 ms
{
  const time_t now = time(nullptr);
  char buf[40];
  if (now > 1700000000L) {
    struct tm u;
    gmtime_r(&now, &u);
    snprintf(buf, sizeof(buf), "%02d:%02d:%02d UTC", u.tm_hour, u.tm_min, u.tm_sec);
  } else {
    snprintf(buf, sizeof(buf), "--:--:-- UTC");
  }
  lv_label_set_text(lblClock, buf);
  if ((uint32_t)(millis() - shownSinceMs) >= REGION_PERIOD_MS) {
    shown = (shown + 1) % NREG;
    showRegion();
  }
  if (g_version != lastVersion) {                       // new data or a new status
    lastVersion = g_version;
    char st[64];
    portENTER_CRITICAL(&g_mux);
    snprintf(st, sizeof(st), "%s", g_status);
    const bool sample = g_vc[shown].valid && g_vc[shown].sample;
    portEXIT_CRITICAL(&g_mux);
    lv_label_set_text(lblStatus, st);
    lv_obj_set_style_text_color(lblStatus, lv_color_hex(sample ? 0xFF8C00 : 0x4ADE80), 0);
    lv_obj_invalidate(chartBox);
  }
}

extern "C" void hello_screen(void)                      // called from lcd_bsp.c (C) with the LVGL lock held
{
  lv_obj_t *scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x001A33), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  mkLabel(FONT_M, 0x93B8F2, 12, 10, 120, LV_TEXT_ALIGN_LEFT, "VOACAP test");
  lblClock = mkLabel(FONT_M, 0xFFFFFF, 130, 10, 140, LV_TEXT_ALIGN_RIGHT, "--:--:-- UTC");
  lblAbbr  = mkLabel(FONT_L, 0xFF8C00, 12, 36, 80, LV_TEXT_ALIGN_LEFT, "");               // region abbreviation (orange)
  lblName  = mkLabel(FONT_S, 0xFFFFFF, 12, 68, 256, LV_TEXT_ALIGN_LEFT, "");

  chartBox = lv_obj_create(scr);                        // custom drawn chart
  lv_obj_remove_style_all(chartBox);
  lv_obj_set_size(chartBox, 24 * CELL_W, NB * CELL_H);
  lv_obj_set_pos(chartBox, CH_X0, CH_Y0);
  lv_obj_clear_flag(chartBox, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_clear_flag(chartBox, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(chartBox, chartDrawCb, LV_EVENT_DRAW_MAIN, NULL);

  for (int r = 0; r < NB; r++)                          // band labels on the left (top row = 10 m)
    mkLabel(FONT_S, 0xFFFFFF, 6, CH_Y0 + r * CELL_H + (CELL_H - 12) / 2, 26, LV_TEXT_ALIGN_RIGHT, BAND_NAME[NB - 1 - r]);
  static const char *const HOURS[4] = { "0", "6", "12", "18" };
  for (int k = 0; k < 4; k++)                           // hour labels below the chart
    mkLabel(FONT_S, 0x93B8F2, CH_X0 + k * 6 * CELL_W - 2, CH_Y0 + NB * CELL_H + 4, 30, LV_TEXT_ALIGN_LEFT, HOURS[k]);
  mkLabel(FONT_S, 0x93B8F2, CH_X0 + 24 * CELL_W - 70, CH_Y0 + NB * CELL_H + 4, 70, LV_TEXT_ALIGN_RIGHT, "UTC hour");

  // legend
  const uint32_t lc[3] = { 0x3CC85A, 0xF0C828, 0xDC3C3C };
  static const char *const lt[3] = { ">= 65 %", "35-65 %", "10-35 %" };
  for (int k = 0; k < 3; k++) {
    lv_obj_t *sq = lv_obj_create(scr);
    lv_obj_remove_style_all(sq);
    lv_obj_set_size(sq, 12, 12);
    lv_obj_set_pos(sq, 14 + k * 88, CH_Y0 + NB * CELL_H + 34);
    lv_obj_set_style_bg_opa(sq, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(sq, lv_color_hex(lc[k]), 0);
    mkLabel(FONT_S, 0xFFFFFF, 30 + k * 88, CH_Y0 + NB * CELL_H + 32, 60, LV_TEXT_ALIGN_LEFT, lt[k]);
  }
  mkLabel(FONT_S, 0x93B8F2, 12, CH_Y0 + NB * CELL_H + 54, 256, LV_TEXT_ALIGN_LEFT, "reliability of the link Krakow -> region");

  lblStatus = mkLabel(FONT_S, 0x4ADE80, 12, EXAMPLE_LCD_V_RES - 30, 256, LV_TEXT_ALIGN_LEFT, "starting ...");

  lv_obj_add_event_cb(scr, screenClickCb, LV_EVENT_CLICKED, NULL);
  set_amoled_backlight(BACKLIGHT_LEVEL);               // same call and context as the touch brightness of the Hello World demo
  showRegion();
  lv_timer_create(uiTick, 500, NULL);
}

void setup()
{
  Serial.begin(115200);
  Touch_Init();
  lcd_lvgl_Init();                                      // display + LVGL task + hello_screen() (the chart screen)
  xTaskCreatePinnedToCore(netTask, "net", 12288, NULL, 1, NULL, 0);
}

void loop()
{
  delay(1000);                                          // LVGL and the download run in their own tasks
}
