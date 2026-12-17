# SpaceClock - Freenove ESP32-S3 Display (2.8", 320x240 landscape)

A space-weather and ham-radio clock for the **Freenove ESP32-S3 2.8" display (FNK0104B: ILI9341 + FT6336U touch)**.
One screen, everything inside one big rounded capsule:

![Main screen, diagnostic mode and the two settings pages](images/screens.png)

*Mockups drawn from the layout in the code (not photos). Example values only.*

* **top row:** LUF (left) and MUF (right), each with its caption centered over the reading; "MHz" sits on the baseline of the readings and
  a blinking alert replaces it
  (`E sporadic !`, `MID LAT Aurora`, `HI LAT Aurora`, `Flare!` for X-ray class M, `Blackout!` for X)
* **second row:** K index, SFI, sunspot number (SN), Bz and X-ray class. Values are white; a *high* value is bright orange:
  K >= 5, SFI / SN above a limit that follows the 11-year solar cycle (x0.8 in Nov-Feb), Bz <= -5 nT, X-ray class M or X.
  For an X-class flare only the reading is shown, without the `X` caption
* **middle:** big clock (UTC or local time, normal or SAN digits)
* **bottom bar:** NCDXF beacon band, the beacon that transmits right now, its band frequency and QTH
* **storm warning:** `APR. STORM X!` / `STORM X!` shown for 4 s every 10 s in the bottom field instead of the beacon info (the clock and the indices stay visible) when thunderstorms are detected (Open-Meteo), blue pulse on the RGB LED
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
| Long press on the bottom bar (1.2 s) | random ham radio maxims (yellow italics, new one every 15 min) instead of the beacon frequency and QTH; long press again to go back |
| Hold the K / SFI / SN / B / X-ray row (5 s) | demo of all the alerts |
| Diagnostic mode: tap the gear (top left) | settings menu (see below) |

## Build

1. Arduino IDE, board **ESP32S3 Dev Module**, Flash 16 MB (ESP32 core 2.0.x or 3.x).
2. Libraries (also zipped in the Freenove repository, `Libraries/FNK0104AB`): **lvgl 8.3.x/8.4.x**, **TFT_eSPI 2.5.43**.
3. TFT_eSPI: in `User_Setup_Select.h` enable only the Freenove setup `FNK0104AB_2.8_240x320_ILI9341.h`.
4. **lv_conf.h:** overwrite `libraries/lvgl/src/lv_conf.h` with `lvgl_config/lv_conf.h` (Freenove's lvgl zip ships its own
   file there, which overrides everything else). If there is no such file, copy it next to the `lvgl` folder.
5. WiFi, QTH, time zone, ionosondes and the other options are set in the on-screen settings menu (below); `WIFI_SSID` / `WIFI_PASSWORD`
   in the source are only defaults for a fresh board. Check the NTP servers in the source.
6. Pins: touch SDA 16, SCL 15, RST 18, INT 17; backlight 45; RGB LED 42. If the touch coordinates are wrong in landscape,
   change `TOUCH_SWAP_XY`, `TOUCH_INVERT_X`, `TOUCH_INVERT_Y` (set `TOUCH_DEBUG 1` to print positions).

The beacon QTH names in `ncdxfQth[]` were written from memory - please check them.

## Settings menu

Open it with the gear in the top left corner of the diagnostic mode (long press the top right corner). Two pages (`Settings (1/2)`, `Settings (2/2)`), switched with the button at the bottom right;
everything is stored in flash and survives a restart. Leaving the menu repeats the downloads that depend on what you changed.

| Item | Notes |
|---|---|
| WiFi SSID, WiFi password | on-screen keyboard |
| Background brightness | slider, 10-100 %, live preview |
| QTH latitude, longitude | decimal degrees, 3 decimals (about 110 m) - used for the storm check |
| Local time zone | list of cities (POSIX rules, with daylight saving) |
| Ionosonde, backup ionosonde | list of KC2G stations (default Pruhonice PQ052 / Sopron SO148); the backup is used when it is more than 20 min newer or the main one has no fresh data (`*MHz`) |
| Screen / data ON from, Screen OFF from | local hours (default 07:00 and 01:00): data are downloaded from the ON hour to midnight, the screen is dark from the OFF hour to the ON hour |
| E sporadic alert | Europe (`EsEU`) or North America |
| Storm alert | ON / OFF (OFF also stops the Open-Meteo checks) |

## Credits

The italic font `font_italic_12.c` is generated from Montserrat Medium Italic (Copyright 2011 The Montserrat Project Authors,
SIL Open Font License 1.1, https://openfontlicense.org). The maxims are in `ham_maxims.h`.
