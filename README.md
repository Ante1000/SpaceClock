# SpaceClock

A **space weather and ham radio clock**: one glance tells you whether the HF bands are open, what the time is in UTC,
which NCDXF beacon is on the air right now - and whether a thunderstorm is coming. The same idea runs on two small
ESP32-S3 touch displays:

| Folder | Hardware |
|---|---|
| [`SpaceClock_TouchBar/`](SpaceClock_TouchBar) | LilyGO T-Touch Bar (two 40x160 displays, two pages) |
| [`Freenove_ESP32/`](Freenove_ESP32) | Freenove ESP32-S3 2.8" display, 320x240 landscape (one screen, on-screen settings menu, screenshots) |
| [`SpaceClock_Android/`](SpaceClock_Android) | Android app (landscape phone), same 320x240 layout: logo clock, date + weather, indices, LUF / MUF, bands, NCDXF beacons, alerts, storm warnings, VOACAP chart, settings. [⬇ Download](SpaceClock_Android/releases/SpaceClock_v1.4.2.apk) |

Each folder has its own README with the wiring, build steps and touch controls.

## Features

- **LUF and MUF** from the nearest ionosonde (KC2G network) with a backup station: MUF (maximum usable frequency) is directly reported, LUF (lowest usable frequency) is calculated from foE. When foE is not available (at night) LUF is calculated according to the ITUR algorithm. `*LUF` marks a value estimated without foE, `*MHz` data from the backup station.
- **Space weather indices:** K index, SFI, sunspot number, X-ray class (and Bz on the Freenove version) from hamqsl.com.
  Values are highlighted when they are *high*: the SFI / sunspot limits follow the 11-year solar cycle.
- **Blinking alerts:** sporadic E (Europe), mid- and high-latitude aurora, solar flare (M class) and blackout (X class).
- **Accurate RTC clock** in UTC or local time, plain or retro **SAN** digits. The RTC is synchronised with NTP and
  corrected for drift and chip temperature in between.
- **NCDXF beacons:** the band, the callsign transmitting right now (from the beacon schedule) and, on the Freenove version, its QTH.
- **Thunderstorm warning** for your QTH (centre + N / E / S / W cells, Open-Meteo): `APR. STORM` / `STORM` with the
  direction and a blue LED pulse.
- **Weather and VOACAP (Freenove version):** date, temperature, pressure with a 3 h trend and the sky of your QTH, the bands that lie
  between LUF and MUF, and a VOACAP reliability chart from your QTH to six regions (needs a HamClock-compatible VOACAP service).
- **Diagnostic mode:** RTC drift and correction, chip temperature, CAPE / lifted index of the storm check.
- **Demo mode** that shows all the alerts without waiting for real events.
- **Power friendly:** WiFi is on only for short download sessions inside a daily time window; the display is off at night.
- **LUF and noise model:** the night LUF base comes from **ITU-R P.372** radio noise (atmospheric + galactic) generated
  with the ITU reference code; the daytime part is fitted to ionosonde foE measurements.
- **Stale data handling:** if a download fails, the old values stay for a while (ionosphere 3 h, K / SFI 24 h) and then show `--`.

## Data sources

[prop.kc2g.com](https://prop.kc2g.com) (MUF, foF2, foE), [hamqsl.com](https://www.hamqsl.com) (K, SFI, sunspots, X-ray, Bz, alerts),
[Open-Meteo](https://open-meteo.com) (storms, temperature, pressure), NTP (time). The VOACAP chart of the Freenove version uses the
protocol of [openhamclock/voacap-service](https://github.com/openhamclock/voacap-service) (AGPLv3, a separate server you run yourself;
no code of it is included in this repository).

## Other folder

- `AMOLED_HelloWorld/` - a small LVGL "Hello world" for the Waveshare ESP32-S3-Touch-AMOLED-1.64.

73!
