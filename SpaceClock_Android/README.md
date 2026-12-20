# SpaceClock for Android

The SpaceClock screen as a phone app (landscape). It uses the same 320 x 240 layout as the [Freenove version](../Freenove_ESP32),
scaled to fit the screen. Native Java, no Gradle and no libraries: just the Android SDK tools (see `build.sh`).

**Status: stage 1.** Working: the logo with real-time hands, date + weather (temperature, pressure with a 3 h trend, sky),
the K / SFI / SN / B / X-ray row (orange when high), the digital clock (normal or SAN digits, UTC or local time).
Still to come: LUF / MUF, bands, NCDXF beacons, alerts, storm warnings, VOACAP chart and settings.

![date and weather](images/main_date.png)
![logo clock](images/main_logo.png)

## Use
| Gesture | Action |
|---|---|
| tap the left / right quarter of the top line | previous / next page (logo, date + weather) |
| tap the middle of the top line (date page) | date + weather <-> the date alone |
| long press the middle of the top line (logo page) | logo hands: local time <-> UTC |
| tap the clock | UTC <-> local time |
| long press the clock | SAN digits <-> normal digits |
| tap the small `x` in the top right corner | close the app |

The screen stays on while the app is in front. Data: [hamqsl.com](https://www.hamqsl.com) (indices) and
[Open-Meteo](https://open-meteo.com) (weather, QTH set in `DataService.java`, default Krakow).
A short status text in the lower left corner shows `LOADING...`, `OK` or an error.

## Build
```bash
ANDROID_SDK=$HOME/Android/Sdk ./build.sh      # needs a JDK, platform android-34, build-tools 34.0.0 and `zip`
```
The APK (`build/SpaceClock.apk`, Android 5.0+) is signed with a debug key generated on the first run, so it is meant for
sideloading (allow "install unknown apps"). `tools/preview` draws the real screen code to PNG files on a PC.

## Notes
* d8 8.2 fails on anonymous classes compiled by javac 21 (MethodParameters attribute), so the code uses lambdas.
* Font: Montserrat, (c) The Montserrat Project Authors, SIL Open Font License 1.1.
* Tested on a Galaxy S20 Ultra only.
