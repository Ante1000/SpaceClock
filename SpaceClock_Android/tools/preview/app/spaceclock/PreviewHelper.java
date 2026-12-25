package app.spaceclock;

import android.graphics.*;
import java.util.Calendar;
import java.util.TimeZone;

public class PreviewHelper {
    public static Object renderer(Typeface tf, Typeface italic, Typeface script, Bitmap b, Bitmap egg) { return new Renderer(tf, italic, script, b, egg); }
    public static void draw(Object r, Canvas c, int w, int h, Object m) { ((Renderer) r).draw(c, w, h, (Model) m); }
    public static final String[] NAMES = { "date", "bands", "alert", "lufstar", "stale", "logo", "chart", "storm1", "storm3", "maxim", "about", "logodig", "egg", "offline", "dateus", "datef", "sannosec", "logodignosec", "combined", "dxc", "dateeu", "radiotext" };

    public static Object model(int variant) {
        Config.posSet = true; Config.stPrimary = "PQ052"; Config.showSec = true; Config.dateUS = false; Config.useF = false;   // the usual state first
        Model m = new Model();
        Calendar c = Calendar.getInstance(TimeZone.getTimeZone("UTC"));
        c.clear(); c.set(2026, Calendar.DECEMBER, 20, 10, 8, 47);
        m.nowMs = c.getTimeInMillis();
        if (variant == 2) while ((m.nowMs / 2000L) % 2 != 0) m.nowMs += 1000L;      // an alert is blinking "on"
        m.idxOk = true; m.idxMs = m.nowMs - 600000; m.k = 2; m.sfi = 146; m.ssn = 95; m.bz = -2.4f; m.xray = "C1.2";
        m.wxHave = true; m.wxMs = m.nowMs - 300000; m.wxTemp = -1.4f; m.wxPress = 1011; m.wxWmo = 71;
        for (int i = 0; i < 12; i++) m.pressureAdd(m.nowMs - (11 - i) * 15 * 60000L, 1004 + i / 2);
        // ionosonde Pruhonice (PQ052), from the stations.json of 14 Dec: MUF 20.2, foF2 5.65, foE 1.7
        m.ionoOk = true; m.ionoMs = m.nowMs - 12 * 60000L; m.mufd = 20.216f; m.fof2 = 5.65f; m.foe = 1.7f; m.stLat = 50.0f; m.stLon = 14.6f;
        m.netText = "";
        if (variant == 1) m.topMode = 2;
        if (variant == 2) { m.xray = "M2.3"; m.alerts = Model.ALERT_XR | Model.ALERT_ES; }
        if (variant == 3) { m.foe = Float.NaN; m.backupStation = true; m.bandIdx = 2; m.mufd = 22.867f; m.fof2 = 6.05f; m.stLat = 47.63f; m.stLon = 16.72f; m.topMode = 2; }
        if (variant == 4) { m.ionoMs = m.nowMs - 4 * 3600000L; m.useSan = true; m.bandIdx = 4; m.netText = "MUF ERROR"; }
        if (variant == 5) { m.topMode = 0; m.bandIdx = 1; }
        if (variant == 6) {                                                     // VOACAP chart with synthetic reliabilities
            m.topMode = 3; m.vcShown = 2;
            Model.Vc d = new Model.Vc();
            d.ms = m.nowMs;
            int[] open = { 5, 8, 10, 12, 14, 16, 17, 18, 19 };                 // the hour the band closes at night, per band (80 60 40 30 20 17 15 12 10 m)
            for (int h = 0; h < 24; h++)
                for (int b = 0; b < 9; b++) {
                    double day = Math.sin((h - 5) / 24.0 * 2 * Math.PI * 0.5 + 0.2);
                    double v = b < 3 ? 0.9 - 0.8 * day : (day * (0.3 + 0.07 * b));
                    d.rel[h][b] = (int) Math.max(0, Math.min(100, 100 * v));
                }
            m.vcSet(2, d);
        }
        if (variant == 7 || variant == 8) {                                     // storm warnings (the time is chosen so that the text and the blue dot are on)
            m.nowMs -= m.nowMs % 10000L; m.nowMs += 50L;
            m.stormMode = true;
            if (variant == 7) { m.stormMax = 1; m.stormSig = new int[] { 0, 1, 0, 0, 0 }; }
            else { m.stormMax = 3; m.stormSig = new int[] { 2, 3, 0, 0, 0 }; }
        }
        if (variant == 9) {
            m.bottomPage = 1; m.maximIdx = 0;
            try {
                java.util.List<String> all = java.nio.file.Files.readAllLines(java.nio.file.Paths.get("assets/maxims.txt"));
                String best = all.get(0);
                for (String t : all) if (t.length() > best.length()) best = t;
                m.maxims = new String[] { best };
            } catch (Exception e) { m.maxims = new String[] { "The best invention connects minds that never meet." }; }
        }
        if (variant == 10) { m.aboutOpen = true; }
        if (variant == 11) { m.topMode = 0; m.logoDigital = true; }
        if (variant == 12) { m.aboutOpen = true; m.aboutEgg = true; }
        if (variant == 13) {                                                   // no network, no position, no ionosonde: the aeroplane and the two warnings
            Config.posSet = false; Config.stPrimary = ""; m.online = false;
            m.nowMs -= m.nowMs % 5000L; m.nowMs += 100L;
        }
        if (variant == 14) { m.topMode = 1; m.dateOnly = true; Config.dateUS = true; }
        if (variant == 15) { m.topMode = 1; Config.useF = true; }
        if (variant == 16) { m.useSan = true; Config.showSec = false; }
        if (variant == 17) { m.topMode = 0; m.logoDigital = true; Config.showSec = false; }
        if (variant == 18) { Config.bottomCombined = true; m.maximIdx = 0; m.maxims = new String[] { "Genius is one percent inspiration, ninety-nine percent perspiration (Edison)" }; }
        else Config.bottomCombined = false;
        if (variant == 20) { m.topMode = 1; m.dateOnly = true; Config.dateUS = false; }
        if (variant == 21) { m.radioUntilMs = m.nowMs + 3000L; }
        Config.dxcOn = variant == 19;
        if (variant == 19) {
            m.bottomPage = 2; m.dxState = 2;
            String[][] d = { { "14025.0", "DL1ABC", "SP1XYZ" }, { "7155.0", "K1ABC", "W3LPL" }, { "28480.0", "PY2ZZ", "OK1ABC" }, { "10136.0", "EA8XX", "DL1A" } };
            int[] md = { 0, 1, 1, 2 }, bd = { 5, 3, 9, 4 };
            for (int i = 0; i < 4; i++) { Model.Spot sp = new Model.Spot(); sp.khz = Float.parseFloat(d[i][0]); sp.call = d[i][1]; sp.by = d[i][2]; sp.hhmm = new int[] { 1005, 1002, 959, 956 }[i]; sp.band = bd[i]; sp.mode = md[i]; m.spots.add(sp); }
        }
        return m;
    }
}
