# SpaceClock for Android

The SpaceClock screen as a phone app (landscape). It uses the same 320 x 240 layout as the [Freenove version](../Freenove_ESP32),
scaled to fit the screen. Native Java, no Gradle and no libraries: just the Android SDK tools (see `build.sh`).

**Status: stage 2.** Working: the logo with real-time hands, date + weather (temperature, pressure with a 3 h trend, sky),
LUF / MUF from the KC2G ionosonde network (Pruhonice, Sopron as backup), the bands page (green = inside LUF...MUF),
the K / SFI / SN / B / X-ray row (orange when high), blinking alerts (E sporadic, aurora, flare, blackout), the NCDXF beacon
transmitting now on the chosen band, and the digital clock (normal or SAN digits, UTC or local time).
Still to come: storm warnings, the VOACAP chart and a settings screen (QTH, stations, time zone ...).

![date and weather](images/main_date.png)
![bands](images/main_bands.png)
![alert](images/main_alert.png)

## Use
| Gesture | Action |
|---|---|
| tap the left / right quarter of the top line | previous / next page (logo, date + weather, bands) |
| tap the middle of the top line (date page) | date + weather <-> the date alone |
| long press the middle of the top line (logo page) | logo hands: local time <-> UTC |
| long press the left quarter of the top line | `*LUF` (computed without foE) for 3 s, when foE is available |
| tap the left / right half of the bottom bar | NCDXF band down / up (20 - 17 - 15 - 12 - 10 m) |
| tap the clock | UTC <-> local time |
| long press the clock | SAN digits <-> normal digits |
| tap the small `x` in the top right corner | close the app |

The screen stays on while the app is in front. Data: [hamqsl.com](https://www.hamqsl.com) (indices, alerts), [KC2G](https://prop.kc2g.com) (ionosondes, every 30 min),
[Open-Meteo](https://open-meteo.com) (weather; QTH and station codes are set in `DataService.java`, default Krakow, PQ052 / SO148).
A short status text in the lower left corner shows `LOADING...`, `OK` or an error.

## Build
```bash
ANDROID_SDK=$HOME/Android/Sdk ./build.sh      # needs a JDK, platform android-34, build-tools 34.0.0 and `zip`
```
The APK (`build/SpaceClock.apk`, Android 5.0+) is signed with a debug key generated on the first run, so it is meant for
sideloading (allow "install unknown apps"). `tools/preview` draws the real screen code to PNG files on a PC.

## LUF
With a measured foE: `LUF = multiplier(day, SFI) * foE`. Without foE (`*LUF`): the larger of a night base from the ITU-R P.372 natural noise table
and a day value from a foE model fitted to Pruhonice and Sopron; both are limited to the MUF. `*MHz` means the backup station
was used. The code is ported from the Freenove version and checked against it (`tools/check`). The ionosonde data are shown for 3 h
after the observation, then `--`.

## Notes
* d8 8.2 fails on anonymous classes compiled by javac 21 (MethodParameters attribute), so the code uses lambdas.
* Font: Montserrat, (c) The Montserrat Project Authors, SIL Open Font License 1.1.
* Tested on a Galaxy S20 Ultra only.
