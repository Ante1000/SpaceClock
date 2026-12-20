# Desktop preview

Draws the real `Renderer` code to PNG files on a PC (no phone needed). `shim/` is a tiny stand-in for `android.graphics`
(Canvas, Paint, ...) built on Java2D; `Preview.java` renders sample screens.

```bash
cd SpaceClock_Android
mkdir -p build/prev && javac -d build/prev tools/preview/shim/android/graphics/*.java tools/preview/shim/android/content/*.java src/app/spaceclock/{Model,Parse,Luf,Ncdxf,Renderer,Config,Storm,Demo}.java \
  tools/preview/app/spaceclock/PreviewHelper.java tools/preview/Preview.java
java -Djava.awt.headless=true -cp build/prev Preview assets/Montserrat.ttf assets/logo.png build/prev assets/Montserrat_Italic.ttf assets/egg.png assets/DancingScript.ttf
```
