# SpaceClock

A pocket-sized **space weather and ham radio clock** for the LilyGO T-Touch Bar
(ESP32-S3, two 40x160 touch-bar displays). One glance tells you whether the bands are open,
what time it is in UTC, which NCDXF beacon is on the air - and whether a thunderstorm is coming.

## What it shows

**Page 1 (navy)** - propagation at a glance
- **LUF - MUF** in MHz (from the nearest ionosonde, with a backup station); a `*` means the value
  is estimated without foE, and `*MHz` means the backup station is being used
- **K index** (green / orange / red) and **SFI** (green when it beats the seasonal limit that follows the 11-year solar cycle)
- **Blinking alerts** above `MHz` (2 s on / 2 s off): `Es` sporadic E in Europe, `Au` mid-latitude aurora, `X-r` an M or X class solar flare

**Page 2 (green)** - clock and beacons
- **RTC clock** in UTC or local time, plain digits or retro **SAN** digits
- **NCDXF beacon band** (20-10 m) and the **callsign transmitting right now**, taken from the RTC schedule

**Storm warning**
- Checks the weather around your QTH (centre + 18.5 km N/E/S/W) and flashes
  `APR. STORM` / `STORM` with the direction on the right display; a blue LED blinks while the storm mode is on

## Touch controls

| Gesture | Action |
|---|---|
| Tap left display | Switch page |
| Page 2: tap left / right half of the right display | NCDXF band down / up |
| Page 2: long press right half of the left display | Normal digits <-> SAN digits |
| Page 2: long press left half of the left display | UTC <-> local time |
| Page 1: long press left display (foE available) | Show the estimated `*LUF` for 3 s |
| Two fingers, one on each display, 1 s | Diagnostic mode (orange) |
| Page 1: hold the right display 5 s | Demo: alerts, storm warning, diagnostic mode, clock |

In the diagnostic mode the left display shows the chip temperature and the centre cell's CAPE / lifted index,
the right display shows RTC drift and correction. Tap the left half / right half of the left display to dim / brighten
the backlight (saved), long press the right display to leave.

## Good to know

- **Accurate time:** the RTC is set from NTP once a day and corrected for drift and chip temperature in between.
- **Power friendly:** WiFi is on only for short download sessions; downloads run only between `DOWNLOAD_HOUR_FROM`
  and `DOWNLOAD_HOUR_TO`; the display is off at night (01:00 up to the first download hour), where the chip also uses light sleep.
- **LUF and noise:** the night LUF base comes from the radio noise model of **ITU-R P.372** (atmospheric + galactic noise,
  generated with the ITU reference code for the QTH region); the daytime part is fitted to ionosonde foE data.
- **Data sources:** [prop.kc2g.com](https://prop.kc2g.com) (MUF, foF2, foE), hamqsl.com (K, SFI), Open-Meteo (storms).
  If a download fails, old values stay for 3 h (ionosphere) or 24 h (K / SFI) and then change to `--`.

## Setup

1. Install the libraries listed at the top of `SpaceClock_TouchBar/SpaceClock_TouchBar.ino`
   (from the [LilyGO T-Touch Bar](https://github.com/Xinyuan-LilyGO/T-Touch_Bar) repository; LVGL 8.3.x, ESP32 core 2.0.x).
2. Edit the settings at the top of the sketch: WiFi name and password, time zone, NTP servers,
   your ionosonde stations, your QTH (`qthLat`, `qthLong`) and the download hours.
3. Select the board **ESP32S3 Dev Module** (16 MB flash) and upload.

The `template/` folder holds the original full ESP32-C3 weather and space clock this project grew out of.

73!
