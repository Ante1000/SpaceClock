# SpaceClock - Freenove ESP32-S3 Display (2.8", 320x240 landscape)

A space-weather and ham-radio clock for the **Freenove ESP32-S3 2.8" display (FNK0104B: ILI9341 + FT6336U touch)**.
One screen, everything inside one big rounded capsule:

* **top row:** LUF (left) and MUF (right) in MHz, with a blinking alert in the middle
  (`E sporadic !`, `Aurora`, `X-Ray flux !`)
* **second row:** K index, SFI, sunspot number (SSN) and X-ray class (K / SFI coloured by propagation quality)
* **middle:** big clock (UTC or local time, normal or SAN digits)
* **bottom bar:** NCDXF beacon band, the beacon that transmits right now, its band frequency and QTH
* **storm warning:** `APR. STORM X!` / `STORM X!` over the screen when thunderstorms are detected (Open-Meteo), blue pulse on the RGB LED
* **diagnostic mode** (dark orange): CAPE / lifted index, chip temperature, RTC drift and correction, brightness

LUF/noise estimates use the ITU-R P.372 noise model (tabulated for central Europe); the beacon schedule, RTC sync and
data downloads (KC2G ionosondes, hamqsl, Open-Meteo) work as in the Touchbar version.

## Touch

| Gesture | Action |
|---|---|
| Long press, top right corner (1 s) | diagnostic mode on / off (also ends after 60 s without touch) |
| Tap left / right half of the bottom bar | beacon band down / up |
| Tap on LUF | show the `*LUF` estimate (without foE) for 3 s |
| Tap on the clock | UTC <-> local time |
| Long press on the clock (0.6 s) | normal <-> SAN digits |
| Hold the K / SFI / SSN / X-ray row (5 s) | demo of all the alerts |
| Diagnostic mode: tap upper / lower half | brightness up / down (saved in flash) |

## Build

1. Arduino IDE, board **ESP32S3 Dev Module**, Flash 16 MB (ESP32 core 2.0.x or 3.x).
2. Libraries (also zipped in the Freenove repository, `Libraries/FNK0104AB`): **lvgl 8.3.x/8.4.x**, **TFT_eSPI 2.5.43**.
3. TFT_eSPI: in `User_Setup_Select.h` enable only the Freenove setup `FNK0104AB_2.8_240x320_ILI9341.h`.
4. **lv_conf.h:** overwrite `libraries/lvgl/src/lv_conf.h` with `lvgl_config/lv_conf.h` (Freenove's lvgl zip ships its own
   file there, which overrides everything else). If there is no such file, copy it next to the `lvgl` folder.
5. Put your WiFi name and password into `WIFI_SSID` / `WIFI_PASSWORD`, check `TZ_LOCAL_STRING`, the NTP servers and the ionosonde stations.
6. Pins: touch SDA 16, SCL 15, RST 18, INT 17; backlight 45; RGB LED 42. If the touch coordinates are wrong in landscape,
   change `TOUCH_SWAP_XY`, `TOUCH_INVERT_X`, `TOUCH_INVERT_Y` (set `TOUCH_DEBUG 1` to print positions).

The beacon QTH names in `ncdxfQth[]` were written from memory - please check them.
