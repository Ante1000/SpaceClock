# SpaceClock - Freenove ESP32-S3 Display (2.8", 320x240 landscape)

A space-weather and ham-radio clock for the **Freenove ESP32-S3 2.8" display (FNK0104B: ILI9341 + FT6336U touch)**.
One screen, everything inside one big rounded capsule:

![Main screen, diagnostic mode and the two settings pages](images/screens.png)

*Mockups drawn from the layout in the code (not photos). Example values only.*

* **top row:** LUF (left) and MUF (right), each with its caption centered over the reading and a small amber "MHz" behind the caption.
  The **middle of the top row** is a loop of four pages (tap the left / right quarter of the top row to go back / forward):
  0. the logo alone: its hands show the time (local `LOC` by default, tiny label on the dial); a tap in the middle switches them to `UTC` and back, a long press swaps the dial for a digital clock (one row, the colour follows the hour through the light spectrum from violet at 00:00 to dark red at 23:00, small `UTC` / `LOC` label below),
  1. date and weather of the QTH (temperature, sea-level pressure with a 3 h trend arrow, sky); a tap in the middle toggles it to the date alone (bigger font),
  2. the bands 160 ... 10 m: **green** when the band lies between LUF and MUF, dark grey otherwise,
  3. a **VOACAP reliability chart** (home QTH to one of 6 regions, a new region every 15 s; a tap in the middle shows the next region, see below).

* **status text:** while the clock is online, small orange letters right of the gear show `LOADING...`, then `OK`, or what failed:
  `WIFI ERROR`, `NTP ERROR`, `METEO ERROR`, `MUF ERROR`, `SOLAR DATA ERROR`, `VOACAP ERROR`. The text disappears 1 s after the session ends.

  A blinking alert (2 s on / 2 s off) covers the middle field:
  `E sporadic !`, `MID LAT Aurora`, `HI LAT Aurora`, `Flare!` for X-ray class M, `Blackout!` for X
* **second row:** K index, SFI, sunspot number (SN), Bz and X-ray class. Values are white. Bright orange = disturbed: K > 4, Bz <= -5 nT, X-ray class C, M or X.
  Green = excellent propagation: SFI / SN above a limit that follows the 11-year solar cycle (x0.8 in Nov-Feb).
  For an X-class flare only the reading is shown, without the `X` caption
* **middle:** big clock (UTC or local time, normal or SAN digits)
  The small **radio tower** under the K index shows a **propagation figure** from the SFI, K index and X-ray class by its colour: red = bad, yellow = medium, green = excellent (blended smoothly; a flare lowers it).
* **bottom bar:** NCDXF beacon band, the beacon that transmits right now, its band frequency and QTH
* **storm warning:** `APR. STORM X!` / `STORM X!` shown for 4 s every 10 s in the bottom field instead of the beacon info (the clock and the indices stay visible) when thunderstorms are detected (Open-Meteo), blue pulse on the RGB LED
* **diagnostic mode** (dark orange): CAPE / lifted index, chip temperature, RTC drift and correction, brightness

## VOACAP chart

![The bands, the VOACAP chart and its settings](images/voacap.png)

The chart shows the predicted reliability (green >= 65 %, yellow >= 35 %, red >= 10 %) for 24 UTC hours (left to right) and the bands
10, 12, 15, 17, 20, 30, 40 and 80 m (top to bottom; 60 m is left out), from your QTH to the region named in the corner (orange);
a white tick marks the current UTC hour. The six default regions are North America east / west coast (NAE, NAW), Japan (JA),
South America (SA), Oceania (OC) and southern Africa (ZA); their names and coordinates are editable.

The predictions come from a **HamClock-compatible band-conditions service** (the `fetchBandConditions` protocol): you have to give
the URL of one in the VOACAP settings (or in `VOACAP_URL_DEFAULT`), for example your own instance of
[openhamclock/voacap-service](https://github.com/openhamclock/voacap-service), which runs the real VOACAP engine. The clock itself does not
run VOACAP. The six regions are requested one after another (power, emission and take-off angle from the VOACAP settings, the sunspot number from
hamqsl), but **only while the chart page is on the screen**: when you open it and the data are older than 90 min (or missing), a WiFi
session is started. On the other pages nothing is downloaded for VOACAP. Without a URL the chart is off.

LUF/noise estimates use the ITU-R P.372 noise model (tabulated for central Europe); the beacon schedule, RTC sync and
data downloads (KC2G ionosondes, hamqsl, Open-Meteo) work as in the Touchbar version.

## Touch

| Gesture | Action |
|---|---|
| Tap the left / right quarter of the top row | previous / next page of the middle field (logo, date + weather, bands, VOACAP chart) |
| Tap the small radio tower under the K index | for 3 s `PROPAGATION:` (yellow) and the class of the propagation figure (white) replace it: Abysmal, Very bad, Bad, Poor, Fair, Good, Very good, Great, Superb, Excellent (steps of 0.1) |
| Tap the two middle quarters of the top row | VOACAP chart: next region; date page: date + weather <-> date alone; logo page: local time <-> UTC (dial and digital clock); bands page: nothing |
| Long press the two middle quarters (0.8 s) | VOACAP settings; on the logo page: dial <-> digital clock; on the date page: the date alone -> `DD.MM.YYYY` <-> `MM/DD/YYYY` (the US order also switches the main clock to 12 hours with a small amber AM / PM under the hours), date + weather -> °C <-> °F |
| Long press the left quarter, on LUF (0.6 s) | show the `*LUF` estimate (without foE) for 3 s |
| Long press the right quarter of the top row (1 s) | diagnostic mode on / off (also ends after 60 s without touch) |
| Tap the left / right quarter of the bottom field | beacon band down / up |
| Long press on the middle of the bottom field (0.8 s) | two pages (NCDXF / maxims) <-> one combined page: the beacon band and call with a maxim instead of its frequency and QTH (kept in flash) |
| Tap the middle of the bottom field (quarters 2 and 3) | next page of the bottom field: NCDXF beacon -> ham radio maxims, a new one every 20 s -> (DX spots, only when switched on in Settings); in the combined view: combined page <-> DX spots |
| Long press on the middle of the bottom field while the DX spots page is shown (0.8 s) | the DX spots settings (host, port, your callsign, update period, max. spot age, history pages, spot classes, bands, modes, submodes (the bands are tiles on page 3, the modes and submodes tiles on page 4); the callsign filter and **Exclude common Russian calls** are on the last page: ON hides the ordinary calls R?1 .. R?9 and UA1 .. UI9 such as RW9, RA3 or UA3; area 0 (RA0, UA0) stays) |
| Long press on quarter 4 (right) of the bottom field while the DX spots page is shown (2 s) | erases the spots and the history |
| Tap on the clock | UTC <-> local time |
| Long press on the hours of the clock (0.6 s) | normal <-> SAN digits |
| Long press on the minutes or seconds of the clock (0.6 s) | `HH:MM:SS` <-> `HH:MM` on both digital clocks (the main one and the one on the logo page) |
| Hold the K / SFI / SN / B / X-ray row (0.5 s, it changes while you hold) | the row loops: all -> without SN -> without B -> without SN and B (saved) |
| Hold the K / SFI / SN / B / X-ray row (5 s) | demo of all the alerts |
| Tap the small gear (bottom left, above the line over the NCDXF field) | settings menu (see below) |
| Tap the `?` (bottom right, same height) | About screen (any tap or 60 s closes it) |

## Build

1. Arduino IDE, board **ESP32S3 Dev Module**, Flash 16 MB, **USB CDC On Boot: Enabled**, **PSRAM: OPI PSRAM** (ESP32 core 2.0.x or 3.x).
   Serial monitor 115200: the sketch prints `[BOOT] ...` lines at start; if the board resets in a loop, the last `[BOOT]` line before the
   reset shows the step that fails (`DEBUG_NO_NET 1` in the source starts it without the network task).
2. Libraries (Library Manager): **lvgl 8.3.x/8.4.x** and **LovyanGFX 1.x** (author lovyan03). The display pins are in the sketch, no setup file is needed.
3. TFT_eSPI is no longer needed: on the Arduino core 3.x its `begin()` made the next `WiFi.mode()` / `Wire.begin()` reset the board on the Freenove
   board (found with a boot bisect). `#define DISPLAY_LOVYANGFX 0` in the sketch brings it back (then use the setup `FNK0104AB_2.8_240x320_ILI9341.h`).
   With LovyanGFX the picture needs `TFT_ROTATION 3` and `LGFX_INVERT true` (both are the defaults); if it is upside down anyway, use 1 and flip
   `TOUCH_INVERT_X` and `TOUCH_INVERT_Y` (the touch must turn with the picture); if red and blue are swapped, change `LGFX_RGB_ORDER`.
4. **lv_conf.h:** overwrite `libraries/lvgl/src/lv_conf.h` with `lvgl_config/lv_conf.h` (Freenove's lvgl zip ships its own
   file there, which overrides everything else). If there is no such file, copy it next to the `lvgl` folder.
   Without it the build stops with `lv_font_montserrat_20 was not declared` or `lv_keyboard_create was not declared`: the Montserrat
   fonts and the keyboard come from LVGL itself, but only if this `lv_conf.h` switches them on (the sketch has `#error` checks for it).
5. WiFi, QTH, time zone, ionosondes and the other options are set in the on-screen settings menu (below); `WIFI_SSID` / `WIFI_PASSWORD`
   in the source are only defaults for a fresh board. Check the NTP servers in the source.
6. Pins: touch SDA 16, SCL 15, RST 18, INT 17; backlight 45; RGB LED 42. If the touch coordinates are wrong in landscape,
   change `TOUCH_SWAP_XY`, `TOUCH_INVERT_X`, `TOUCH_INVERT_Y` (set `TOUCH_DEBUG 1` to print positions).

The beacon QTH names in `ncdxfQth[]` were written from memory - please check them.

## Settings menu

Open it with the small gear at the bottom left of the main screen. Three pages (`Settings (1/3)` ... `Settings (3/3)`), switched with the button at the bottom right;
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
| Storm alert | ON / OFF (OFF switches off the storm mode and warnings; the weather is still downloaded from the same request) |
| Touch calibration | tap three crosses (left edge, at the top, middle and bottom): the position of every tap corrects the vertical axis of the touch panel, which reports the upper part a little too low. Stored in flash; `Reset` goes back to the rough default correction |
| DX spots page | ON / OFF: adds the DX spots page (the 4 newest spots) to the loop of the bottom field. While the DX spots page is shown (and for 5 minutes after you leave it) the WiFi stays connected and the cluster is read over telnet; after that the WiFi is switched off and used only in the usual short sessions, until you open the page again; a warning is shown under the row |

In every settings menu the buttons are: first page `OK` + `next >`, pages between `< prev` + `next >`, last page `< prev` + `OK`.

On the DX spots page the last spots are kept (the setting "History pages", 1 ... 40 pages of 4 spots, default 20): tap quarter 1 (left) of the bottom field to go back in the history, quarter 4 (right) to return towards the present (page 0). A small blue page number (0 = the newest, up to 9) is shown left of the WiFi mark; the page returns to 0 after 30 s.

After a start the hourly pressure of the last hours is read once (Open-Meteo `past_hours`), so the pressure trend arrow shows up at once instead of after ~2 h.

### DX spots settings
**Callsign filter** (first page): shows only the spots of the callsigns you wait for, `SP9` (plain text: calls starting with it), `=G1ABB` (exactly this call), `G1A??` (`?` = one character) and `G1*` (`*` = any text; a pattern matches the whole call); several patterns separated by spaces or commas (up to 39 characters; it is on the last settings page); empty = all. Bands: only 20 m is on at first, the others are switched on in the settings.

**Spot classes** (the first settings page of the DX spots, before the callsign filter): every spot has one class, and each class has its own ON / OFF / BLINK switch (all ON by default; BLINK = shown, and the callsign blinks white / orange every second). The class is the first that fits: **Show IOTA/SOTA/etc.** (the comment names IOTA, COTA, SOTA, POTA, LOTA, ILLW, TOTA, MOTA, ROTA, YOTA, JOTA, WWFF, ACTIVATION, FLORA or FAUNA), **Show DX expeditions** (DXP, EXPED, PILEUP, UP, SPLIT or LISTENING in the comment, or a call of a rare place from `nondx_stations.h`), **Show special calls** (looks like a special event station: a prefix used for special events (GB, DQ, DR, II, IQ, TM, OL, ES9 ...), a suffix of four and more letters, more than 6 characters, more than one digit after the prefix such as HF100PL or SP100A, SPECIAL / EVENT / SES / ANNIV in the comment, and for a local call the area digit 0 such as DL0ABC, except the ordinary 0 areas SP0, SQ0, I0, IK0, SM0, PA0, F0 ...; HF, SN, SO and 3Z calls are ordinary unless they have the digit 0, two digits, or a long suffix), **Show unusual calls** (/MM /AM /LH /LGT, an odd form; a suffix of one letter is an ordinary call), **Show other DX** and **Show other local**. A *local* call is a routine station of Poland, its neighbours and Europe: the prefix lists in `nondx_stations.h` (next to the sketch; the Android app has the same lists in `assets/nondx_stations.txt`), applied on 160 - 10 m for group 1 and on 30 - 10 m for group 2, without the exceptions (islands, Asiatic Russia, Kaliningrad ...). A prefix matches only as a whole (F matches F5ABC, not FR5ABC); of a compound call (EA/SP6ABC) the prefix of the place of operation counts; /P /M /QRP are ignored. Examples: only IOTA/SOTA stations = everything OFF except *IOTA/SOTA/etc.*; the usual DX view = *Show other local* OFF.

**Digital submodes** (last settings pages, after the modes): *all* (default, no filtering), FT4, FT8, RTTY, MFSK, SSTV, HELL, PSK, *WSPR* and *other* (the last one); a digital spot without a mode word (shown as D?) is always shown while Digital is on. The submode is read only from the comment (the message) of the spot; *other* is only a digital mode that is not in the list (JS8, JT65 ...); *WSPR* is a spot with the word WSPR or, without a mode word, on a WSPR channel (160 - 6 m, from the dial frequency up to the emission, e.g. 14095.6 - 14097.2 kHz); a digital spot without a mode word whose frequency fits the FT8 or FT4 segment of its band (160 - 10 m, 6 m, 2 m, Region 1 dial frequencies, up to 3.5 kHz above the dial for the audio offset) is shown as FT8 or FT4 (where the two segments neighbour each other - 160, 80, 60, 30, 20, 17, 12 m - a threshold between the dial frequencies separates them; on 40, 15 and 10 m they are separate segments); a spot that is digital by another way but has no submode is `D?`, shown when *UNK* (Digital: UNK) is on, and with *all*; with *all* on, the single submodes are greyed out; a digital spot is shown when *all* is on or its submode is on. CW and SSB spots are not affected.

Long press on the middle of the bottom field while the DX spots page is shown. Five pages: cluster host (default `dxc.ve7cc.net`, a CC Cluster node), port (23), **your callsign** (needed to log in; the page asks for it while it is empty),
update period (default 120 s, at least 30 s: the board sends `sh/dx 30` and also reads the spots the cluster sends by itself), maximum spot age, then ON / OFF for each band (<160 m, 160 ... 6 m, 4 m, 2 m, 1.25 m, 70 cm, 33 cm+) and mode (CW, SSB, digital;
the mode is read from the comment of the spot, otherwise guessed from the place in the band). The telnet link is read only while the screen is on, and the WiFi is switched off while the screen is dark (outside the active hours). Not tested against every cluster software (DXSpider / CC Cluster / AR-Cluster).

### VOACAP settings

Long press on the middle of the top row (the two middle quarters). Page 1: **Server URL**, **Power** (W), **Emission** (CW, SSB, AM, RTTY, FT8, FT4, WSPR) and the
**Min. take-off angle**. Page 2: the six regions; tap one to edit, in four steps, its **abbreviation**, **name**, **latitude** and
**longitude** (decimal degrees, 2 decimals; the receiver of the prediction). The home QTH is the transmitter. The antenna is the isotropic
one of the service, so the chart is about the path and the band, not about your antenna.

## Credits

* The VOACAP chart uses the HTTP protocol of **voacap-service** by the Open HamClock Backend (OHB) contributors (AGPLv3,
  https://github.com/openhamclock/voacap-service), which in turn emulates the `fetchBandConditions` endpoint of Clear Sky Institute's HamClock.
  No code of that project is included here; the service runs on your own server, and the prediction itself is made by the VOACAP engine.

* **VOACAP:** Jari Perkiomaki OH6BG, Gregory Hand and Jim Watson (the propagation model and its HF port); the HamClock protocol is by Elwood Downey WB0OEW.
* **Ionosonde data:** KC2G (Andrew Rodland), built on the GIRO / Lowell Digital Ionogram Database stations (Pruhonice, Sopron, ...).
* **Space weather:** NOAA SWPC and [HAMQSL.com](https://www.hamqsl.com) (N0NBH): please keep its credit and ask it no more often than once an hour.
* **Natural noise:** ITU-R P.372 (ITU-R Study Group 3 reference code).

The fonts `font_italic_12.c` (italic) and `font_tiny_7.c` (the LOC / UTC label on the logo) are generated from Montserrat (Copyright 2011 The Montserrat Project Authors,
SIL Open Font License 1.1, https://openfontlicense.org). The maxims are in `ham_maxims.h`.
