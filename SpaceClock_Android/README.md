# SpaceClock for Android

**[⬇ Download](releases/SpaceClock.apk)** (always the latest, now v1.4.8, a debug-signed APK, Android 5.0 and newer: allow installing from unknown sources)

The SpaceClock screen as a phone app (landscape). It uses the same 320 x 240 layout as the [Freenove version](../Freenove_ESP32),
scaled to fit the screen. Native Java, no Gradle and no libraries: just the Android SDK tools (see `build.sh`).

**Status: stage 3 (complete).** The logo with real-time hands, date + weather (temperature, pressure with a 3 h trend, sky),
LUF / MUF from the KC2G ionosonde network, the bands page (green = inside LUF...MUF), the K / SFI / SN / B / X-ray row
(orange when high), blinking alerts (E sporadic, aurora, flare, blackout), the NCDXF beacon transmitting now, the digital clock
(normal or SAN digits, UTC or local time), **storm warnings**, the **VOACAP chart**, ham radio **maxims**, a **demo** of the warnings,
a **settings** screen and **About**.

![date and weather](images/main_date.png)
![VOACAP chart](images/main_chart.png)
![storm warning](images/main_storm1.png)
![severe storm](images/main_storm3.png)
![maxim](images/main_maxim.png)
![About](images/main_about.png)

## Use
| Gesture | Action |
|---|---|
| tap the left / right quarter of the top line | previous / next page (logo, date + weather, bands, VOACAP chart) |
| tap the radio tower under the K index | for 3 s `PROPAGATION:` and the class of the propagation figure (Abysmal ... Excellent) replace it |
| tap the middle of the top line (date page) | date + weather <-> the date alone |
| tap the middle of the top line (chart page) | the next region of the chart (it also changes by itself every 15 s) |
| tap the middle of the top line (logo page) | logo hands / digital clock: local time <-> UTC |
| tap the middle of the top line (logo page) | local time <-> UTC (dial and digital clock) |
| long press the middle of the top line (logo page) | dial clock <-> digital clock (its colour follows the hour through the light spectrum) |
| long press the middle of the top line (date page) | date + weather: °C <-> °F (the date order `DD.MM.YYYY` / `MM/DD/YYYY` and the 12 / 24 hour clock with AM / PM follow the phone's system settings) |
| long press the middle of the top line (bands page) | the picture with the greeting |
| long press the middle of the top line (chart page) | settings, scrolled to the VOACAP section |
| long press the left quarter of the top line | `*LUF` (computed without foE) for 3 s, when foE is available |
| tap the left / right half of the bottom bar | NCDXF band down / up (20 - 17 - 15 - 12 - 10 m) |
| long press the bottom bar (1.2 s) | random ham radio maxims <-> beacon frequency and QTH (a new maxim every 15 min) |
| tap the clock | UTC <-> local time |
| long press the hours of the clock | SAN digits <-> normal digits |
| long press the minutes or seconds of the clock | `HH:MM:SS` <-> `HH:MM` on both digital clocks |
| hold the K / SFI / SN / B / X row for 0.5 s (it changes while you hold) | the row loops: all -> without SN -> without B -> without SN and B (saved) |
| hold the K / SFI / SN / B / X row for 5 s | demo of the alerts and the storm warnings |
| tap the gear (left, above the lower line) | settings |
| tap the `?` (right, above the lower line) | About (any tap closes it) |
| tap the small `x` in the top right corner | minimise the app (it keeps running in the background) |

The screen stays on while the app is in front. Data: [hamqsl.com](https://www.hamqsl.com) (indices, alerts, every hour),
[KC2G](https://prop.kc2g.com) (ionosondes, every 30 min), [Open-Meteo](https://open-meteo.com) (weather and storm check, every 18 min),
and the VOACAP service (only while the chart page is shown, and only when its data are older than 90 min).
A short status text right of the gear shows `LOADING...`, `OK` or an error (`WIFI ERROR`, `METEO ERROR`, `MUF ERROR`,
`SOLAR DATA ERROR`, `VOACAP ERROR`); it vanishes 1 s after the session.

## Storm warnings
Open-Meteo is asked for 5 points around the QTH (C, N, E, S, W, 18.5 km apart) every 18 min. A point has level 3 (hail, or a thunderstorm with
CAPE >= 1500), 2 (thunderstorm), 1 (strong convection: CAPE >= 800 or lifted index <= -3) or 0. As soon as any point has a level above 0 the
**storm mode** starts: the check runs every 4 min, the ionosonde and indices downloads are suspended, a small blue dot flashes in the top
left corner every 2 s (instead of the blue LED of the Freenove board), and every 10 s the bottom field shows a warning for 4 s:
`APR. STORM N!` (all levels <= 1, yellow), `STORM NE!` (level 2, yellow) or `STORM !` (level 3, white on dark red); the directions are the ones
with the highest level, and the centre or more than two directions give just `STORM !`. Two checks in a row with all zeros end the storm mode.

## Settings
The gear opens one long settings page (green, scroll down): QTH latitude / longitude (3 decimals; the page shows the Maidenhead
locator and the two nearest ionosondes, with a button that selects them), the nearest and the backup ionosonde (list from KC2G; none is
chosen at first and the screen then says `CHOOSE IONOSOND`, an empty position says `ENTER POSITION`), the time zone (the phone's or an own
offset from UTC), the region of the E sporadic alert (Europe / North America), storm alert on / off, **active hours** (start and stop, local
time, default 07:00 - 01:00: outside them nothing is downloaded and, if ticked, the screen is blank; a tap shows the clock for 30 s),
the app screen brightness, and the VOACAP section (service URL, power, emission, minimum take-off angle, the 6 targets of the chart:
short name, name, latitude, longitude). A long press on the chart opens the same page, scrolled to the VOACAP section.
Everything is kept in the phone memory. WiFi is handled by Android itself; a small yellow aeroplane by the gear shows that there is no network.
The default VOACAP service is the public OHB server (`ohb.hamclock.app`): it is a community server, so the app asks it only for the
chart that is on the screen. VOACAP itself is computed by the [voacap-service](https://github.com/openhamclock/voacap-service) of OpenHamClock (AGPLv3); only its HamClock-compatible protocol is used here.

## Build
```bash
ANDROID_SDK=$HOME/Android/Sdk ./build.sh      # needs a JDK, platform android-34, build-tools 34.0.0 and `zip`
```
The APK (`build/SpaceClock.apk`, Android 5.0+) is signed with a debug key generated on the first run, so it is meant for
sideloading (allow "install unknown apps"). `tools/preview` draws the real screen code to PNG files on a PC, `tools/check` tests the parsers and the LUF code.

## LUF
With a measured foE: `LUF = multiplier(day, SFI) * foE`. Without foE (`*LUF`): the larger of a night base from the ITU-R P.372 natural noise table
and a day value from a foE model fitted to Pruhonice and Sopron; both are limited to the MUF. `*MHz` means the backup station
was used. The code is ported from the Freenove version and checked against it (`tools/check`). The ionosonde data are shown for 3 h
after the observation, then `--`.

## Acknowledgements
* **VOACAP:** Jari Perkiomaki OH6BG, Gregory Hand and Jim Watson (the propagation model and its HF port), and the OpenHamClock
  [voacap-service](https://github.com/openhamclock/voacap-service) / OHB server (`ohb.hamclock.app`) that serves it. The HamClock protocol is by Elwood Downey WB0OEW.
* **Ionosonde data:** KC2G (Andrew Rodland), built on the GIRO / Lowell Digital Ionogram Database stations (Pruhonice, Sopron, ...).
* **Space weather:** NOAA SWPC and [HAMQSL.com](https://www.hamqsl.com) (N0NBH): please keep its credit and ask it no more often than once an hour.
* **Natural noise:** ITU-R P.372 (ITU-R Study Group 3 reference code).

## Notes
* d8 8.2 fails on anonymous classes compiled by javac 21 (MethodParameters attribute), so the code uses lambdas.
* Fonts: Montserrat, (c) The Montserrat Project Authors, and Dancing Script, (c) The Dancing Script Project Authors, both SIL Open Font License 1.1.
* Tested on a Galaxy S20 Ultra only. The settings screens are plain Android widgets in green (not drawn by `Renderer`).

**Spot classes** (Settings, DX spots): every spot has one class (the first that fits) and each class has an OFF / ON / BLINK switch (BLINK = shown, and the callsign blinks white / orange every second): IOTA/SOTA/etc. (IOTA, COTA, SOTA, POTA, LOTA, ILLW, TOTA, MOTA, ROTA, YOTA, JOTA, WWFF, ACTIVATION, FLORA, FAUNA in the comment), DX expeditions (DXP, EXPED, PILEUP, UP, SPLIT, LISTENING in the comment, or a call of a rare place), special calls (a special prefix, a long suffix or call, more than one digit after the prefix, SPECIAL / EVENT / SES / ANNIV in the comment, and for a local call the area digit 0 except SP0, SQ0, I0, SM0, PA0, F0 ...), unusual calls (/MM /AM /LH, an odd form; a suffix of one letter is an ordinary call), other DX and other local. The local calls are the prefix lists of `assets/nondx_stations.txt` (the same as `nondx_stations.h` of the Freenove version). Only IOTA/SOTA = everything OFF except the first switch; the usual DX view = "other local" OFF. **Exclude common Russian calls** (OFF by default) additionally hides the ordinary calls R?1 .. R?9 and UA1 .. UI9 such as RW9, RA3 or UA3; area 0 (RA0, UA0) stays.

**Propagation figure.** A small radio tower under the K index shows a figure from the SFI (against the limit of the current phase of the 11-year cycle), the K index and the X-ray class by its colour: red = bad, yellow = medium, green = excellent. Without data the tower is not shown.

**More.** On the DX spots page a 2 s press on the right quarter erases the spots and their history. The hourly pressure of the last hours is read again after a gap of more than an hour, so that the trend arrow is back at once.
