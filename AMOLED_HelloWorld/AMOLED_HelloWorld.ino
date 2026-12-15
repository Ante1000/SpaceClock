// Hello World for the Waveshare ESP32-S3-Touch-AMOLED-1.64 (280 x 456, SH8601 over QSPI, FT3168 touch)
// with LVGL 8.3.x. The display and touch drivers come from the Waveshare example "06_LVGL_Test"
// (files lcd_bsp.c, esp_lcd_sh8601.c, FT3168.cpp ...); only the demo call was replaced by hello_screen().
//
// lv_conf.h: LV_COLOR_DEPTH 16 and a Montserrat font of your choice (the biggest enabled one is used).
// Board: ESP32S3 Dev Module, Flash 16 MB, PSRAM "OPI PSRAM", USB CDC On Boot "Enabled".
#include "lcd_bsp.h"
#include "FT3168.h"

void setup()
{
  Serial.begin(115200);
  Touch_Init();
  lcd_lvgl_Init();                 // display + LVGL task + hello_screen()
}

void loop()
{
  delay(1000);                     // LVGL runs in its own task
}
