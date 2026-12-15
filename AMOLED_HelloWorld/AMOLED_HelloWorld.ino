// Hello World for the Waveshare ESP32-S3-Touch-AMOLED-1.64 (280 x 456, SH8601 over QSPI, FT3168 touch)
// with LVGL 8.3.x. The display and touch drivers come from the Waveshare example "06_LVGL_Test"
// (files lcd_bsp.c, esp_lcd_sh8601.c, FT3168.cpp ...). The application code (hello screen, touch brightness)
// lives in this .ino file; the C drivers are left untouched.
//
// lv_conf.h: LV_COLOR_DEPTH 16 and a Montserrat font of your choice (the biggest enabled one is used).
// Board: ESP32S3 Dev Module, Flash 16 MB, PSRAM "OPI PSRAM", USB CDC On Boot "Enabled".
#include "lcd_bsp.h"
#include "FT3168.h"
#include "lcd_config.h"

// ---------------------------------------------------------------------------------------------------
//  Hello World screen (call with the LVGL lock held)
// ---------------------------------------------------------------------------------------------------
// Biggest Montserrat font that is enabled in lv_conf.h
#if LV_FONT_MONTSERRAT_48
#define HELLO_FONT (&lv_font_montserrat_48)
#elif LV_FONT_MONTSERRAT_40
#define HELLO_FONT (&lv_font_montserrat_40)
#elif LV_FONT_MONTSERRAT_32
#define HELLO_FONT (&lv_font_montserrat_32)
#elif LV_FONT_MONTSERRAT_28
#define HELLO_FONT (&lv_font_montserrat_28)
#elif LV_FONT_MONTSERRAT_26
#define HELLO_FONT (&lv_font_montserrat_26)
#elif LV_FONT_MONTSERRAT_24
#define HELLO_FONT (&lv_font_montserrat_24)
#elif LV_FONT_MONTSERRAT_20
#define HELLO_FONT (&lv_font_montserrat_20)
#else
#define HELLO_FONT LV_FONT_DEFAULT
#endif

static lv_obj_t *touch_label;
static int touch_count = 0;

#define BRIGHT_STEP 32          // brightness step per touch (0..255)
#define BRIGHT_MIN  16          // never go fully dark, so the screen cannot get lost
static int brightness = 255;

static void screen_click_cb(lv_event_t *e)
{
  (void)e;
  lv_point_t p;
  lv_indev_t *indev = lv_indev_get_act();
  if (indev) lv_indev_get_point(indev, &p); else p.y = 0;
  if (p.y < EXAMPLE_LCD_V_RES / 2) brightness += BRIGHT_STEP;     // upper half: brighter
  else                             brightness -= BRIGHT_STEP;     // lower half: dimmer
  if (brightness > 255) brightness = 255;
  if (brightness < BRIGHT_MIN) brightness = BRIGHT_MIN;
  set_amoled_backlight((uint8_t)brightness);
  touch_count++;
  lv_label_set_text_fmt(touch_label, "Touches: %d\nBrightness: %d", touch_count, brightness);
}

extern "C" void hello_screen(void)      // called from lcd_bsp.c (C) with the LVGL lock held
{
  lv_obj_t *scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x001a33), 0);          // dark blue
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

  lv_obj_t *hello = lv_label_create(scr);
  lv_label_set_text(hello, "Hello\nWorld!");
  lv_obj_set_style_text_align(hello, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(hello, HELLO_FONT, 0);
  lv_obj_set_style_text_color(hello, lv_color_hex(0xFFD400), 0);      // yellow
  lv_obj_align(hello, LV_ALIGN_CENTER, 0, -30);

  lv_obj_t *info = lv_label_create(scr);
  lv_label_set_text(info, "ESP32-S3 AMOLED 1.64\n280 x 456");
  lv_obj_set_style_text_align(info, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(info, lv_color_hex(0xFFFFFF), 0);
  lv_obj_align(info, LV_ALIGN_CENTER, 0, 50);

  touch_label = lv_label_create(scr);                                 // proves that the touch works
  lv_label_set_text(touch_label, "Touches: 0\nBrightness: 255");
  lv_obj_set_style_text_align(touch_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_color(touch_label, lv_color_hex(0x4ADE80), 0);
  lv_obj_align(touch_label, LV_ALIGN_BOTTOM_MID, 0, -30);

  lv_obj_add_event_cb(scr, screen_click_cb, LV_EVENT_CLICKED, NULL);
}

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
