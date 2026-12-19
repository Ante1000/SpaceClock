# AMOLED_VoacapTest

Test sketch: VOACAP band reliability chart on the Waveshare ESP32-S3-Touch-AMOLED-1.64 (280 x 456, LVGL 8.3.x).

- Downloads 24 h x 9 bands (80 ... 10 m) from a HamClock-compatible VOACAP service for six default regions (NAE, NAW, JA, SA, OC, ZA)
  and draws them as a coloured chart (green >= 65 %, yellow 35-65 %, red 10-35 %). The region changes every 15 s, a tap goes to the next one.
- Set `WIFI_SSID`, `WIFI_PASSWORD` and `VOACAP_URL` at the top of `AMOLED_VoacapTest.ino`
  (default: the public server `https://ohb.hamclock.app/ham/HamClock/fetchBandConditions.pl` of the Open HamClock Backend community project - 6 requests per hour; or a self-hosted [openhamclock/voacap-service](https://github.com/openhamclock/voacap-service), AGPLv3 - only its request / answer format is used).
- Without a reachable server the chart shows **SAMPLE DATA** (marked in orange on the screen), so the drawing can still be checked.
- The display / touch drivers come from the Waveshare example `06_LVGL_Test`; only the LVGL task stack (`lcd_config.h`) was raised to 8 KB.
- Board settings: ESP32S3 Dev Module, Flash 16 MB, PSRAM "OPI PSRAM", USB CDC On Boot "Enabled".
