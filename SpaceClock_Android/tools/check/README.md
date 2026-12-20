# LUF check against the Freenove C++ code

`ref.cpp` is the LUF code cut out of `Freenove_ESP32.ino` (foE method, night table, foE-less method). It was run on 300 random
inputs (time, place, SFI, K, foF2, MUF, foE; `cases.txt`) and the results are in `ref_out.txt`. `LufCheck.java` runs `Luf.java`
on the same inputs and compares: all 600 values agree within 0.0001 MHz (NaN cases included).

```bash
cd SpaceClock_Android
mkdir -p build/chk && javac -d build/chk src/app/spaceclock/{Model,Parse,Luf,Ncdxf}.java tools/check/LufCheck.java
java -cp build/chk app.spaceclock.LufCheck tools/check/cases.txt tools/check/ref_out.txt
```
To regenerate the reference: `g++ -o ref tools/check/ref.cpp` and run it with 8 numbers per case (epoch, lat, lon, SFI, K, foF2, MUF, foE).
