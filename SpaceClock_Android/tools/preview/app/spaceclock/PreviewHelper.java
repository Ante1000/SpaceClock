package app.spaceclock;

import android.graphics.*;
import java.util.Calendar;
import java.util.TimeZone;

public class PreviewHelper {
    public static Object renderer(Typeface tf, Bitmap b) { return new Renderer(tf, b); }
    public static void draw(Object r, Canvas c, int w, int h, Object m) { ((Renderer) r).draw(c, w, h, (Model) m); }
    public static Object model(int variant) {
        Model m = new Model();
        Calendar c = Calendar.getInstance(TimeZone.getTimeZone("UTC"));
        c.clear(); c.set(2026, Calendar.DECEMBER, 20, 10, 8, 47);
        m.nowMs = c.getTimeInMillis();
        m.idxOk = true; m.idxMs = m.nowMs - 600000; m.k = 2; m.sfi = 146; m.ssn = 95; m.bz = -2.4f; m.xray = "C1.2";
        m.wxHave = true; m.wxMs = m.nowMs - 300000; m.wxTemp = -1.4f; m.wxPress = 1011; m.wxWmo = 71;
        for (int i = 0; i < 12; i++) m.pressureAdd(m.nowMs - (11 - i) * 15 * 60000L, 1004 + i / 2);   // rising
        m.netText = variant == 4 ? "" : "LOADING...";
        if (variant == 1) m.dateOnly = true;
        if (variant == 2) { m.topMode = 0; m.logoLocal = false; }
        if (variant == 3) { m.useSan = true; m.useLocal = true; m.k = 5; m.xray = "X1.2"; m.sfi = 189; }
        if (variant == 4) { m.xray = "M2.3"; m.k = 6; m.ssn = 160; m.bz = -12.4f; m.netText = "WIFI ERROR"; }
        return m;
    }
}
