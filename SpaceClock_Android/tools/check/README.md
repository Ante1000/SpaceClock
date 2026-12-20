# LUF check against the Freenove C++ code

`ref.cpp` is the LUF code cut out of `Freenove_ESP32.ino` (foE method, night table, foE-less method). It was run on 300 random
inputs (time, place, SFI, K, foF2, MUF, foE; `cases.txt`) and the results are in `ref_out.txt`. `LufCheck.java` runs `Luf.java`
on the same inputs and compares: all 600 values agree within 0.0001 MHz (NaN cases included).

```bash
cd SpaceClock_Android
mkdir -p build/chk && javac -d build/chk tools/preview/shim/android/content/*.java src/app/spaceclock/{Model,Parse,Luf,Ncdxf,Config,Storm,Demo}.java tools/check/LufCheck.java tools/check/Stage3Check.java tools/check/WindowCheck.java
java -cp build/chk app.spaceclock.LufCheck tools/check/cases.txt tools/check/ref_out.txt
```
To regenerate the reference: `g++ -o ref tools/check/ref.cpp` and run it with 8 numbers per case (epoch, lat, lon, SFI, K, foF2, MUF, foE).

## Stage 3 check
`Stage3Check.java` tests the parsers and the warning logic on a real answer of the VOACAP server (`voacap_sample.txt`: NAE, December 2026)
and on an Open-Meteo answer for the 5 points C, N, E, S, W: levels, weather from the centre point, the storm texts (`APR. STORM N!`,
`STORM NW!`, `STORM !`), the demo timeline and the region rotation of the chart.
```bash
java -cp build/chk app.spaceclock.Stage3Check tools/check/voacap_sample.txt
```

`WindowCheck.java` tests the active hours (a window that wraps over midnight, the blank screen and the 30 s wake by a tap): `java -cp build/chk app.spaceclock.WindowCheck`.
