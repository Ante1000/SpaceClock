package app.spaceclock;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Typeface;
import java.text.SimpleDateFormat;
import java.util.Calendar;
import java.util.Date;
import java.util.Locale;
import java.util.TimeZone;

/**
 * Draws the SpaceClock screen on a virtual 320 x 240 canvas (the layout of the Freenove version), scaled to fit.
 * Plain drawing code: it does not touch any Android view classes.
 */
final class Renderer {
    static final int W = 320, H = 240;

    // colours (the same as in the Freenove version)
    private static final int BG = 0xFF000C1A, CAP_BG = 0xFF001A33, CAP_BORDER = 0xFF4678B4, CAP_LINE = 0xFF28507D;
    private static final int BLUE_CAP = 0xFF93B8F2, CLOCK_CAP = 0xFF78C8FF, VALUE = 0xFFFFFFFF, HIGH = 0xFFFF8C00;
    private static final int UNIT = 0xFFFFC857, OK = 0xFF4ADE80, WARN = 0xFFFB923C, SKY = 0xFFB4E1FF;
    private static final int CREAM = 0xFFFCF0E1, MINUTE = 0xFF3C9BE0, ALERT = 0xFFFFF176, BAND_GREY = 0xFF545C66;
    private static final int ICON = 0xFF93B8F2, MAXIM = 0xFFFFD400, LED = 0xFF2F6BFF;
    private static final float[] BAND_MHZ = { 14.1f, 18.1f, 21.2f, 24.9f, 28.1f, 1.85f, 3.6f, 5.35f, 7.1f, 10.12f };   // 20 17 15 12 10 | 160 80 60 40 30

    // SAN digits (strokes drawn with rectangles)
    private static final int SEG_TOP = 1, SEG_BOTTOM = 2, SEG_LEFT = 4, SEG_RIGHT = 8, SEG_CENTER = 16;
    private static final int[] SAN_SEG = {
        SEG_TOP | SEG_BOTTOM | SEG_LEFT | SEG_RIGHT, SEG_CENTER, SEG_TOP | SEG_BOTTOM, SEG_TOP | SEG_BOTTOM | SEG_RIGHT,
        SEG_LEFT | SEG_RIGHT | SEG_BOTTOM, SEG_LEFT | SEG_BOTTOM, SEG_TOP | SEG_LEFT, SEG_TOP | SEG_RIGHT,
        SEG_TOP | SEG_LEFT | SEG_RIGHT, SEG_RIGHT | SEG_BOTTOM };
    private static final int SAN_W = 30, SAN_H = 36, SAN_STROKE = 5, SAN_DOT = 5, SAN_GAP = 6, SAN_COLON_GAP = 10;

    private final Typeface tf, tfItalic, tfScript;
    private final Bitmap logo, egg;
    private final Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF rf = new RectF();

    Renderer(Typeface tf, Typeface tfItalic, Typeface tfScript, Bitmap logo, Bitmap egg) {
        this.tf = tf;
        this.tfItalic = tfItalic;
        this.tfScript = tfScript;
        this.logo = logo;
        this.egg = egg;
        p.setTypeface(tf);
    }

    // ---- text: positions follow LVGL (label top-left, baseline = top + line_height - base_line) ----
    private static int lineH(int s) {
        switch (s) { case 7: return 5; case 8: return 10; case 10: return 11; case 12: return 15; case 13: return 15; case 14: return 16; case 15: return 17;
                     case 16: return 18; case 20: return 23; case 26: return 29; default: return 52; }
    }
    private static int baseL(int s) {
        switch (s) { case 7: return 0; case 8: case 10: return 2; case 12: case 13: case 14: case 15: case 16: return 3; case 20: return 4; case 26: return 5; default: return 9; }
    }

    private float width(String s, int size) { p.setTextSize(size); return p.measureText(s); }

    /** align: 0 left, 1 centre, 2 right inside the box [x, x + w]. */
    private void text(Canvas c, String s, float x, float y, int size, int color, int align, float w) {
        if (s == null || s.isEmpty()) return;
        p.setTextSize(size);
        p.setColor(color);
        p.setStyle(Paint.Style.FILL);
        float tw = p.measureText(s);
        float tx = align == 0 ? x : align == 1 ? x + (w - tw) / 2f : x + w - tw;
        c.drawText(s, tx, y + lineH(size) - baseL(size), p);
    }

    /** The same as text(), but with extra space between the characters (the date is not squeezed together). */
    private void textSp(Canvas c, String s, float x, float y, int size, int color, int align, float w, float extra) {
        if (s == null || s.isEmpty()) return;
        p.setTextSize(size);
        p.setColor(color);
        p.setStyle(Paint.Style.FILL);
        float[] adv = new float[s.length()];
        float tw = 0;
        for (int i = 0; i < s.length(); i++) { adv[i] = p.measureText(s.substring(i, i + 1)); tw += adv[i]; }
        if (s.length() > 1) extra = Math.max(0f, Math.min(extra, (w - 12 - tw) / (s.length() - 1)));   // never wider than the box (minus 6 px on each side)
        tw += extra * (s.length() - 1);
        float tx = align == 0 ? x : align == 1 ? x + (w - tw) / 2f : x + w - tw;
        float by = y + lineH(size) - baseL(size);
        for (int i = 0; i < s.length(); i++) { c.drawText(s.substring(i, i + 1), tx, by, p); tx += adv[i] + extra; }
    }

    /** A small WiFi mark (three arcs and a dot), orange, centred on (cx, cy). */
    private void drawWifi(Canvas c, float cx, float cy) {
        p.setColor(UNIT);
        p.setStyle(Paint.Style.FILL);
        c.drawCircle(cx, cy + 4, 1.2f, p);
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(1.2f);
        for (int r = 3; r <= 8; r += 2) {
            Path path = new Path();
            for (int a = -135; a <= -45; a += 15) {
                float x = cx + (float) (r * Math.cos(Math.toRadians(a))), y = cy + 4 + (float) (r * Math.sin(Math.toRadians(a)));
                if (a == -135) path.moveTo(x, y); else path.lineTo(x, y);
            }
            c.drawPath(path, p);
        }
        p.setStyle(Paint.Style.FILL);
    }

    /** A small aeroplane (no network), pointing right, centred on (cx, cy). */
    private void drawPlane(Canvas c, float cx, float cy) {
        final float[][] up = { { 6, 0 }, { 2, -1.2f }, { -1, -5.5f }, { -2.6f, -5.5f }, { -1.6f, -1.2f }, { -4.5f, -0.9f }, { -5.5f, -2.8f }, { -6.8f, -2.8f }, { -6, 0 } };
        Path path = new Path();
        path.moveTo(cx + up[0][0], cy);
        for (int i = 1; i < up.length; i++) path.lineTo(cx + up[i][0], cy + up[i][1]);
        for (int i = up.length - 2; i >= 1; i--) path.lineTo(cx + up[i][0], cy - up[i][1]);
        path.close();
        p.setStyle(Paint.Style.FILL);
        p.setColor(UNIT);
        c.drawPath(path, p);
    }

    /** What is missing before the screen can show data; two of them take turns, 2.5 s each. */
    private static String warning(long now) {
        String[] w = new String[2];
        int n = 0;
        if (!Config.posSet) w[n++] = "ENTER POSITION";
        if (Config.stPrimary.isEmpty()) w[n++] = "CHOOSE IONOSOND";
        return n == 0 ? "" : w[(int) ((now / 2500L) % n)];
    }

    private void fill(Canvas c, float x, float y, float w, float h, int color) {
        p.setStyle(Paint.Style.FILL);
        p.setColor(color);
        c.drawRect(x, y, x + w, y + h, p);
    }

    // ---- time ----
    private static Calendar cal(long ms, boolean local) {
        Calendar c = Calendar.getInstance(local ? Config.zone() : TimeZone.getTimeZone("UTC"), Locale.ENGLISH);
        c.setTimeInMillis(ms);
        return c;
    }

    private static float decimalYear(long ms) {
        Calendar c = cal(ms, false);
        int y = c.get(Calendar.YEAR);
        float days = ((y % 4 == 0) && (y % 100 != 0 || y % 400 == 0)) ? 366f : 365f;
        return y + (c.get(Calendar.DAY_OF_YEAR) - 1 + 0.5f) / days;
    }

    /** "Very good propagation" SFI limit: summer value follows the 11-year cycle (max 180 at 2024.5, min 85 in 2019.0 / 2030.0),
     *  November-February: 0.8 * summer value. */
    static int sfiLimit(long ms) {
        float y = decimalYear(ms);
        float lim = 132.5f + 47.5f * (float) Math.cos(2.0 * Math.PI * (y - 2024.5f) / 11.0);
        int month = cal(ms, false).get(Calendar.MONTH) + 1;
        if (month == 11 || month == 12 || month == 1 || month == 2) lim *= 0.8f;
        return (int) (lim + 0.5f);
    }

    /** Sunspot number limit derived from the SFI limit: SFI ~ 63.7 + 0.728 SN + 0.00089 SN^2. */
    static int snLimit(long ms) {
        double c = 63.7 - sfiLimit(ms);
        double disc = 0.728 * 0.728 - 4.0 * 0.00089 * c;
        if (disc <= 0) return 0;
        double sn = (-0.728 + Math.sqrt(disc)) / (2.0 * 0.00089);
        return sn < 0 ? 0 : (int) (sn + 0.5);
    }

    // ---- the propagation figure (SFI against the limit of the 11-year cycle, K, X-ray class) as the colour of a small radio tower ----
    private static final String RADIO_HEX = "0097A8000000000000000000AC5D0033FF344B0D0000000000173944E915D2912AFF15000000000030FF0DBEACFF24C57B4CA5000000B92EA8A341FFF516EE26CE7A29DC11A0B141E420FFFA19F826DA602DFF1583BC37E820FFFF20DA6669BE1B4719CE4984BC30FFE67F41FF1005F3FFDD0023FF2A9CCA48FF1C7B0F12FFFFFF03217325FF3500B0B100004BFFFFFF370000C4990000000700007DFFFFFF6600000D00000000000000B5FFFFFFA300000000000000000000E4FFFFFFDD00000000000000000007FFFFFFFFFF0200000000000000002DFFFFFFFFFF28000000000000000061FFFFFFFFFF5D000000000000000085FFFFFFFFFF8500000000";
    private static final int RADIO_W = 15, RADIO_H = 17;
    private android.graphics.Bitmap radio;
    private final Paint radioPaint = new Paint(Paint.FILTER_BITMAP_FLAG);

    /** 0 (bad) .. 1 (excellent), -1 = no data. */
    static float propScore(int k, int sfi, String xr, long now) {
        float sc = 0, w = 0;
        if (sfi > 0) {
            float lim = sfiLimit(now), lo = 70f;
            float n = (lim > lo + 5f) ? (sfi - lo) / (lim - lo) : (sfi >= lim ? 1f : 0f);
            n = Math.max(0f, Math.min(1f, n));
            sc += 0.55f * n; w += 0.55f;
        }
        if (k >= 0) {
            float n = Math.max(0f, Math.min(1f, 1f - (k - 1f) / 4f));       // K 0..1 = 1, K 5 and more = 0
            sc += 0.45f * n; w += 0.45f;
        }
        if (w <= 0) return -1f;
        sc /= w;
        if (xr != null && !xr.isEmpty()) {
            char x = Character.toUpperCase(xr.charAt(0));
            sc *= x == 'X' ? 0.3f : x == 'M' ? 0.6f : x == 'C' ? 0.9f : 1f;
        }
        return sc;
    }

    static int propColor(float s) {
        int[] c0 = { 0xE0, 0x30, 0x30 }, c1 = { 0xFF, 0xD2, 0x00 }, c2 = { 0x30, 0xC0, 0x50 };
        int[] a = s < 0.5f ? c0 : c1, b = s < 0.5f ? c1 : c2;
        float u = s < 0.5f ? s / 0.5f : (s - 0.5f) / 0.5f;
        return 0xFF000000 | (Math.round(a[0] + (b[0] - a[0]) * u) << 16) | (Math.round(a[1] + (b[1] - a[1]) * u) << 8) | Math.round(a[2] + (b[2] - a[2]) * u);
    }

    private static final String[] PROP_CLASS = { "Abysmal", "Very bad", "Bad", "Poor", "Fair", "Good", "Very good", "Great", "Superb", "Excellent" };

    /** The class of the propagation figure, steps of 0.1: 0 .. 0.1 Abysmal, ... above 0.9 Excellent. */
    static String propClass(float s) {
        int i = s <= 0.1f ? 0 : (int) Math.ceil(s * 10f - 0.0001f) - 1;
        return PROP_CLASS[Math.max(0, Math.min(9, i))];
    }

    /** A tap on the tower: the class of the propagation for 3 s, in its place (drawn after the clock: it covers the digits behind it). */
    private void drawRadioText(Canvas c, Model m, long now) {
        if (!m.radioOk || now >= m.radioUntilMs) return;
        String cls = propClass(m.radioScore);
        float tw = Math.max(width("PROPAGATION:", 12), width(cls, 12));      // the capsule follows the width of the text: 6 px of space on the left, 7 px on the right
        rf.set(22, 92, 28 + tw + 7, 126);                                    // a capsule with slightly rounded corners, on the colour of the capsule
        p.setStyle(Paint.Style.FILL); p.setColor(CAP_BG);
        c.drawRoundRect(rf, 6, 6, p);
        p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(1); p.setColor(CAP_LINE);
        c.drawRoundRect(rf, 6, 6, p);
        p.setStyle(Paint.Style.FILL);
        text(c, "PROPAGATION:", 28, 95, 12, UNIT, 0, tw + 2);                   // yellow
        text(c, cls, 28, 110, 12, VALUE, 0, tw + 2);        // white
    }

    private void drawRadio(Model m, Canvas c, int k, int sfi, String xr, long now) {
        float sc = propScore(k, sfi, xr, now);
        m.radioOk = sc >= 0;
        if (sc < 0) return;                                                  // no data: no tower
        m.radioScore = sc;
        if (now < m.radioUntilMs) return;                                    // a tap on the tower: the text replaces it (drawRadioText, over the clock)
        if (radio == null) {
            int[] px = new int[RADIO_W * RADIO_H];
            for (int i = 0; i < px.length; i++) px[i] = Integer.parseInt(RADIO_HEX.substring(2 * i, 2 * i + 2), 16) << 24 | 0xFFFFFF;
            radio = android.graphics.Bitmap.createBitmap(px, RADIO_W, RADIO_H, android.graphics.Bitmap.Config.ARGB_8888);
        }
        radioPaint.setColorFilter(new android.graphics.PorterDuffColorFilter(propColor(sc), android.graphics.PorterDuff.Mode.SRC_IN));
        c.drawBitmap(radio, 24, 94, radioPaint);
    }

    private static boolean xrayHigh(String x) { return x != null && !x.isEmpty() && "CcMmXx".indexOf(x.charAt(0)) >= 0; }

    // ---- the whole screen ----
    void draw(Canvas c, int vw, int vh, Model m) {
        c.drawColor(BG);
        float s = Math.min(vw / (float) W, vh / (float) H);
        c.save();
        c.translate((vw - W * s) / 2f, (vh - H * s) / 2f);
        c.scale(s, s);

        // capsule along the screen edges
        p.setStyle(Paint.Style.FILL);
        p.setColor(CAP_BG);
        rf.set(4, 4, W - 4, H - 4);
        c.drawRoundRect(rf, 26, 26, p);
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(2);
        p.setColor(CAP_BORDER);
        rf.set(5, 5, W - 5, H - 5);
        c.drawRoundRect(rf, 25, 25, p);
        p.setStyle(Paint.Style.FILL);
        p.setStrokeWidth(1);

        final long now = m.nowMs;
        if (Config.blank(m, now)) {                      // outside the active hours: a black screen (a tap shows the clock for 30 s)
            c.restore();
            c.drawColor(0xFF000000);
            return;
        }
        if (m.aboutOpen) {
            drawAbout(c, m, now);
        } else {
            fill(c, 22, 90, W - 44, 1, CAP_LINE);        // separators
            fill(c, 22, 168, W - 44, 1, CAP_LINE);

            solar(m, now);
            drawTop(c, m);
            String alert = Demo.active(m) ? Demo.alert(m, now) : alertNow(m, now);
            if (alert != null) text(c, alert, 98, 31, 14, ALERT, 1, 124);     // a blinking alert covers the middle field, on the baseline of the readings
            else if (m.topMode == 0) drawLogo(c, m, now);
            else if (m.topMode == 1) drawDate(c, m, now);
            else if (m.topMode == 2) drawBands(c);
            else drawChart(c, m, now);
            drawBottom(c, m, now);
            drawStormCard(c, m, now);
            drawStats(c, m, now);
            drawClock(c, m, now);
            drawRadioText(c, m, now);
            drawGear(c, 22, 150);
            text(c, "?", W - 22 - 20, 150, 12, ICON, 2, 20);                  // About
            String net = m.netText == null ? "" : m.netText;
            if (net.isEmpty()) net = warning(now);                                // ENTER POSITION / CHOOSE IONOSOND take turns when nothing is loading
            if (!m.online) drawPlane(c, 46, 158);                                 // no network: the messages start to the right of the aeroplane
            else if (Config.dxcOn) drawWifi(c, 46, 158);                          // the permanent connection of the DX cluster mode is up
            text(c, net, (m.online && !Config.dxcOn) ? 40 : 58, 157, 8, UNIT, 0, 230);               // LOADING... / OK / errors, orange like "MHz"
            // the blue dot instead of the blue LED of the Freenove board: a short flash every 2 s in the storm mode
            boolean stormOn = (m.stormMode && m.stormMax > 0) || Demo.stormPhase(m, now);
            if (stormOn && now % 2000L < 150L) {
                p.setStyle(Paint.Style.FILL);
                p.setColor(LED);
                c.drawCircle(9.5f, 9.5f, 3f, p);
            }
        }
        if (m.aboutOpen) { c.restore(); return; }          // no "x" on the About screen: a tap anywhere returns to the clock
        // a tiny "x" in the top right corner, outside the capsule border: minimises the app (see SpaceView)
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(1.2f);
        p.setStrokeCap(Paint.Cap.ROUND);
        p.setColor(BLUE_CAP);
        p.setAlpha(150);
        c.drawLine(310.6f, 4.6f, 315.4f, 9.4f, p);
        c.drawLine(315.4f, 4.6f, 310.6f, 9.4f, p);
        p.setAlpha(255);
        p.setStrokeCap(Paint.Cap.BUTT);
        p.setStyle(Paint.Style.FILL);
        p.setStrokeWidth(1);
        c.restore();
    }

    /** A small gear (settings) whose top left corner is at (x, y): a ring with 8 teeth. */
    private void drawGear(Canvas c, float x, float y) {
        float cx = x + 6.5f, cy = y + 7.5f;
        p.setColor(ICON);
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(2.2f);
        p.setStrokeCap(Paint.Cap.BUTT);
        for (int i = 0; i < 8; i++) {
            double a = i * Math.PI / 4.0;
            c.drawLine(cx + 4.2f * (float) Math.cos(a), cy + 4.2f * (float) Math.sin(a), cx + 6.4f * (float) Math.cos(a), cy + 6.4f * (float) Math.sin(a), p);
        }
        p.setStrokeWidth(2.4f);
        c.drawCircle(cx, cy, 3.6f, p);
        p.setStyle(Paint.Style.FILL);
        p.setStrokeWidth(1);
    }

    // ---- About ----
    private void drawAbout(Canvas c, Model m, long now) {
        if (m.aboutEgg) {                                         // hold About for 5 s: the picture in the rounded frame
            float h = 196, w = h * egg.getWidth() / egg.getHeight();
            float ix = W - 24 - w;                                     // the picture on the right, the text on the left
            rf.set(ix, 22, ix + w, 22 + h);
            p.setFilterBitmap(true);
            c.drawBitmap(egg, null, rf, p);
            float tx = 24, tw = ix - 8 - tx;
            p.setTypeface(tfScript);                                   // handwriting; the size is the one that fitted the former text "good DX !" in this room
            int size = 44;
            while (size > 20 && Math.max(width("good DX !", size), width("88 and", size)) > tw) size -= 2;
            p.setTextSize(size);
            p.setColor(MAXIM);
            p.setStyle(Paint.Style.FILL);
            float b1 = 119 - 0.12f * size, b2 = b1 + 0.95f * size;
            c.drawText("Good DX", tx + (tw - p.measureText("Good DX")) / 2f, b1, p);
            c.drawText("and 88 !", tx + (tw - p.measureText("and 88 !")) / 2f, b2, p);
            p.setTypeface(tf);
            return;
        }
        p.setFilterBitmap(true);                                  // the logo has the colour of the capsule: it melts into the background
        rf.set(30, 22, 30 + 68, 22 + 68);
        c.drawBitmap(logo, null, rf, p);
        drawHands(c, cal(now, true), 64, 56, 34);
        text(c, "Space Clock", 118, 22, 26, VALUE, 0, 190);
        text(c, "v1.1", 120, 56, 14, BLUE_CAP, 0, 180);
        text(c, "space weather + NCDXF", 120, 76, 12, BLUE_CAP, 0, 190);
        text(c, "Author:", 16, 97, 12, BLUE_CAP, 1, W - 32);
        text(c, "Alex Matczewski F4VTS / SP9SOY", 16, 111, 14, VALUE, 1, W - 32);
        text(c, "ante1000.github.io", 16, 131, 14, OK, 1, W - 32);
        text(c, "alex.f4vts@gmail.com", 16, 149, 14, VALUE, 1, W - 32);
        text(c, "Thanks to:", 16, 168, 12, BLUE_CAP, 1, W - 32);
        text(c, "VOACAP: OH6BG, G. Hand, J. Watson", 16, 181, 12, VALUE, 1, W - 32);
        text(c, "OpenHamClock voacap-service / OHB", 16, 194, 12, VALUE, 1, W - 32);
        text(c, "KC2G ionosondes, NOAA SWPC, HAMQSL", 16, 207, 12, VALUE, 1, W - 32);
    }


    // ---- LUF / MUF from the ionosonde data ----
    private float luf = Float.NaN, muf = Float.NaN;
    private boolean lufStar = false, mufStar = false;

    /** Computes LUF and MUF for this frame. "*LUF" = computed without foE (no foE, or forced by a long press for a few seconds). */
    private void solar(Model m, long now) {
        luf = Float.NaN; muf = Float.NaN; lufStar = false; mufStar = false;
        if (!(m.ionoOk && now - m.ionoMs < Model.IONO_STALE_MS)) {                // the data are shown for 2 h after the observation, then:
            // no fresh ionosonde data: LUF and MUF are estimated for the QTH ("*LUF", "*MUF"), they change with the time of day
            Calendar e = Luf.utc(now);
            float sfiE = m.idxOk ? (float) m.sfi : Float.NaN;
            muf = Luf.mufAny((float) Config.lat, (float) Config.lon, sfiE, e);
            luf = Luf.withoutFoe((float) Config.lat, (float) Config.lon, m.idxOk ? m.sfi : -1, m.idxOk ? m.k : -1, Float.NaN, muf, e);
            lufStar = true;
            mufStar = !Float.isNaN(muf);
            return;
        }
        boolean haveFoe = !Float.isNaN(m.foe) && m.foe > 0.0f;
        boolean alt = m.lufAltUntilMs > now && haveFoe;
        lufStar = !haveFoe || alt;
        muf = m.mufd;
        Calendar u = Luf.utc(now);
        float sfi = m.idxOk ? (float) m.sfi : -1.0f;                              // the last known SFI / K, however old
        if (!lufStar) luf = Luf.withFoe(m.foe, m.fof2, m.mufd, Luf.doy(m.stLat, u), sfi);
        else luf = Luf.withoutFoe(m.stLat, m.stLon, m.idxOk ? m.sfi : -1, m.idxOk ? m.k : -1, m.fof2, m.mufd, u);
    }

    private static String fmtWhole(float v) {
        if (Float.isNaN(v) || v <= 0) return "--";
        return String.valueOf(Math.round(v));
    }

    private static String fmtFreq(float v) {
        if (Float.isNaN(v) || v <= 0) return "--";
        String t = String.format(Locale.ENGLISH, "%.1f", v);
        return t.endsWith(".0") ? t.substring(0, t.length() - 2) : t;
    }

    /** Caption and a small "MHz" (half a character apart, one baseline) centred over the reading. */
    private void reading(Canvas c, String cap, String unit, String val, boolean right) {
        final float dx = right ? -3 : 0;                                          // the MUF value and its "MHz" are moved 3 px to the left
        float vw = width(val, 26), cw = width(cap, 10), uw = width(unit, 10);
        final float gap = 4, left = 36, rightEdge = W - 36;
        float cx = right ? rightEdge - vw / 2f : left + vw / 2f;
        float x0 = cx - (cw + gap + uw) / 2f;
        text(c, cap, x0, 12, 10, BLUE_CAP, 0, cw);
        text(c, unit, x0 + cw + gap + dx, 12 + lineH(10) - baseL(10) - (lineH(10) - baseL(10)), 10, UNIT, 0, uw);     // same baseline as the caption
        if (right) text(c, val, rightEdge - 80 + dx, 22, 26, VALUE, 2, 80); else text(c, val, left, 22, 26, VALUE, 0, 80);
    }

    private void drawTop(Canvas c, Model m) {
        String unit = (m.ionoOk && m.backupStation) ? "*MHz" : "MHz";           // "*" = the data come from the backup station
        reading(c, lufStar ? "*LUF" : "LUF", unit, fmtFreq(luf), false);
        reading(c, mufStar ? "*MUF" : "MUF", unit, fmtWhole(muf), true);          // the MUF is shown as a whole number
    }

    // ---- alerts (hamqsl.com): one blinks 2 s on / 2 s off in place of the middle field; several take turns ----
    private static String alertNow(Model m, long now) {
        int f = (m.idxOk && now - m.idxMs < Model.ALERT_STALE_MS) ? m.alerts : 0;
        String[] list = new String[2];
        int n = 0;
        if ((f & Model.ALERT_XX) != 0) list[n++] = "Blackout!";
        else if ((f & Model.ALERT_XR) != 0) list[n++] = "Flare!";
        if ((f & Model.ALERT_AU) != 0) list[n++] = "MID LAT Aurora";
        else if ((f & Model.ALERT_AUH) != 0) list[n++] = "HI LAT Aurora";
        else if ((f & Model.ALERT_ES) != 0) list[n++] = "E sporadic !";
        if (n == 0) return null;
        String t = list[(int) ((now / 4000L) % n)];
        return ((now / 2000L) % 2 == 0) ? t : null;
    }

    // ---- 2. the bands: green when inside LUF ... MUF, dark grey otherwise (each label has its own colour) ----
    private void drawBands(Canvas c) {
        String[] top = { "20", "17", "15", "12", "10" }, bot = { "160", "80", "60", "40", "30" };
        for (int row = 0; row < 2; row++) {
            String[] names = row == 0 ? top : bot;
            float total = 4 * 9;
            for (String n : names) total += width(n, 12);
            float x = 96 + (128 - total) / 2f;
            float y = row == 0 ? 17 : 34;
            for (int i = 0; i < 5; i++) {
                float f = BAND_MHZ[row * 5 + i];
                boolean inside = !Float.isNaN(muf) && f <= muf && (Float.isNaN(luf) || f >= luf);
                float w = width(names[i], 12);
                text(c, names[i], x, y, 12, inside ? OK : BAND_GREY, 0, w);
                x += w + 9;
            }
        }
    }

    // ---- bottom bar: NCDXF band, the beacon transmitting now (from the UTC clock), its frequency and QTH ----
    private void drawBottom(Canvas c, Model m, long now) {
        Calendar u = Luf.utc(now);
        int b = m.bandIdx;
        int idx = Ncdxf.beacon(b, u.get(Calendar.MINUTE), u.get(Calendar.SECOND));
        if (m.bottomPage == 2) { drawDx(c, m, now); return; }                         // the DX spots page (also in the combined view)
        if (Config.bottomCombined) {                                                  // one combined page: the maxim takes the place of the frequency and QTH
            text(c, Ncdxf.BAND[b], 30, 180, 16, VALUE, 0, 110);
            text(c, Ncdxf.BAND[b], 31, 180, 16, VALUE, 0, 110);
            text(c, Ncdxf.CALL[idx], 139, 174, 26, OK, 2, 150);
            if (m.maximIdx >= 0 && m.maximIdx < m.maxims.length) drawMaximSmall(c, m.maxims[m.maximIdx]);
            return;
        }
        if (m.bottomPage == 1) {                                                      // page 1: a ham radio maxim in the middle of the whole field
            if (m.maximIdx >= 0 && m.maximIdx < m.maxims.length) drawMaxim(c, m.maxims[m.maximIdx]);
            return;
        }
        if (m.bottomPage == 2) { drawDx(c, m, now); return; }                         // page 2: the DX cluster
        if (m.bottomPage != 0) return;
        text(c, Ncdxf.BAND[b], 30, 180, 16, VALUE, 0, 110);                       // bold = drawn twice, 1 px apart
        text(c, Ncdxf.BAND[b], 31, 180, 16, VALUE, 0, 110);
        text(c, Ncdxf.CALL[idx], 139, 174, 26, OK, 2, 150);
        text(c, Ncdxf.FREQ[b], 30, 210, 12, BLUE_CAP, 0, 90);
        text(c, Ncdxf.QTH[idx], 119, 210, 12, VALUE, 2, 170);
    }

    /** The DX cluster page: the 4 newest spots that pass the band / mode / age filters (frequency, call, mode, time, spotter). */
    private void drawDx(Canvas c, Model m, long now) {
        Calendar u = Luf.utc(now);
        int nowMin = u.get(Calendar.HOUR_OF_DAY) * 60 + u.get(Calendar.MINUTE);
        java.util.ArrayList<Model.Spot> list;
        synchronized (m.spots) { list = new java.util.ArrayList<>(m.spots); }
        final String[] modeShort = { "CW", "SSB", "DIG" };
        final String[] subShort = { "FT4", "FT8", "RTT", "MFS", "SST", "HEL", "PSK", "D?", "WSP", "Oth" };   // a digital spot shows its submode instead of DIG
        java.util.ArrayList<Model.Spot> pick = new java.util.ArrayList<>();        // the spots that pass the band / mode / age filters, newest first
        for (Model.Spot s : list) {
            if (((Config.dxBands >> s.band) & 1) == 0 || ((Config.dxModes >> s.mode) & 1) == 0) continue;
            if (s.mode == 2 && (Config.dxSub & 1) == 0 && s.sub != 7 && ((Config.dxSub >> (s.sub < 7 ? 1 + s.sub : Math.min(s.sub, 9))) & 1) == 0) continue;       // digital submode filter (bit 0 = all)
            if (!DxCountry.filterOk(s.call, Config.dxFlt)) continue;
            if (Nondx.hide(s)) continue;                                                 // a non-DX station (nondx_stations.txt)
            int spMin = (s.hhmm / 100) * 60 + s.hhmm % 100;
            if ((nowMin - spMin + 1440) % 1440 > Config.dxAge) continue;
            pick.add(s);
        }
        int pages = pick.isEmpty() ? 1 : (pick.size() - 1) / 4 + 1;
        int page = Math.min(m.dxPage, pages - 1);
        text(c, (page + 1) + "/" + pages, 234, 150, 12, BLUE_CAP, 2, 36);           // the page of the history: the viewed page / the number of pages (1 = the newest spots), on the row of the "?"
        int shown = 0;
        for (int j = page * 4; j < pick.size() && shown < 4; j++) {
            Model.Spot s = pick.get(j);
            float y = 172 + shown * 14;
            String country = DxCountry.of(s.call);
            while (country.length() > 1 && width(country, 12) > 92) country = country.substring(0, country.length() - 1);   // cut off at the edge
            text(c, String.format(Locale.ENGLISH, "%.1f", s.khz), 26, y, 12, BLUE_CAP, 0, 56);      // QRG (blue), the columns are left aligned
            String call = s.call;
            while (call.length() > 1 && width(call, 12) > 84) call = call.substring(0, call.length() - 1);   // a long (special event) call is cut off at the right
            int cm = Nondx.mode(s);                                                                 // 2 = BLINK: white / orange every second
            text(c, call, 86, y, 12, (cm == 2 && (now / 1000L) % 2 == 1) ? HIGH : VALUE, 0, 84);   // callsign (white)
            text(c, s.mode == 2 ? subShort[Math.min(s.sub, 9)] : modeShort[s.mode], 172, y, 12, MAXIM, 0, 32);                                   // mode (yellow)
            text(c, country, 206, y, 12, HIGH, 0, 92);                                              // country (orange)
            shown++;
        }
        if (shown == 0) {
            String[] msg;
            switch (m.dxState) {
                case 4: msg = new String[] { "Enter your callsign:", "long press here ->", "DX spots settings" }; break;
                case 3: msg = new String[] { "DX spots: no connection", "to the cluster " + Config.dxHost + ":" + Config.dxPort }; break;
                case 2: msg = new String[] { "No spots for the chosen bands,", "modes and age" }; break;
                default: msg = new String[] { "DX spots: connecting..." }; break;
            }
            float y = 172 + (56 - msg.length * 14) / 2f;
            for (String l : msg) { text(c, l, 24, y, 12, VALUE, 1, 272); y += 14; }
        }
    }

    /** A maxim in 12 px italics, at most 2 rows (greedy word wrap), centred, yellow: the combined view. */
    private void drawMaximSmall(Canvas c, String s) {
        final float boxW = 272;
        p.setTypeface(tfItalic);
        String l1 = "", l2 = "";
        boolean second = false;
        for (String word : s.split(" ")) {
            String t = second ? (l2.isEmpty() ? word : l2 + " " + word) : (l1.isEmpty() ? word : l1 + " " + word);
            if (!second && width(t, 12) > boxW) { second = true; l2 = word; }
            else if (second) l2 = t;
            else l1 = t;
        }
        text(c, l1, 24, 203, 12, MAXIM, 1, boxW);
        text(c, l2, 24, 203 + lineH(12), 12, MAXIM, 1, boxW);
        p.setTypeface(tf);
    }

    /** A maxim in 16 px italics (greedy word wrap, 2 - 3 rows), centred horizontally and vertically in the bottom field (y 172 ... 228), yellow. */
    private void drawMaxim(Canvas c, String s) {
        final float boxW = 268;
        p.setTypeface(tfItalic);
        java.util.ArrayList<String> rows = new java.util.ArrayList<>();
        String cur = "";
        for (String word : s.split(" ")) {
            String t = cur.isEmpty() ? word : cur + " " + word;
            if (!cur.isEmpty() && width(t, 16) > boxW) { rows.add(cur); cur = word; }
            else cur = t;
        }
        if (!cur.isEmpty()) rows.add(cur);
        final int lh = lineH(16) + 2;                                                  // a little more room between the rows
        float y = 172 + (56 - rows.size() * lh) / 2f;
        for (String row : rows) { text(c, row, 26, y, 16, MAXIM, 1, boxW); y += lh; }
        p.setTypeface(tf);
    }

    // ---- storm warning: covers the whole bottom field for 4 s every 10 s while a storm is near ----
    private void drawStormCard(Canvas c, Model m, long now) {
        String txt;
        int level;
        if (Demo.active(m)) {
            int[] lv = new int[1];
            txt = Demo.storm(m, now, lv);
            level = lv[0];
        } else {
            if (!(m.stormMode && m.stormMax > 0 && now % Storm.TEXT_PERIOD_MS < Storm.TEXT_SHOW_MS)) return;
            txt = Storm.text(m.stormSig, m.stormMax);
            level = m.stormMax;
        }
        if (txt == null) return;
        boolean severe = level >= 3;
        rf.set(22, 172, 22 + 276, 172 + 56);
        p.setStyle(Paint.Style.FILL);
        p.setColor(severe ? Storm.BAND_SEVERE : CAP_BG);
        c.drawRoundRect(rf, 12, 12, p);
        int size = 16;
        for (int s : new int[] { 48, 40, 36, 32, 28, 26, 24, 22, 20, 18 }) if (width(txt, s) <= 264) { size = s; break; }   // the largest size that fits
        p.setTypeface(tf);
        p.setTextSize(size);
        p.setColor(Storm.color(level));
        float tw = p.measureText(txt);
        c.drawText(txt, 22 + (276 - tw) / 2f, 200 + 0.35f * size, p);
    }

    // ---- 3. VOACAP chart: 24 UTC hours x 8 bands for one region, with the "now" tick ----
    private static final int[] ROW_BAND = { 8, 7, 6, 5, 4, 3, 2, 0 };            // rows top -> bottom: 10 12 15 17 20 30 40 80 m (60 m is left out)
    private void drawChart(Canvas c, Model m, long now) {
        Model.Vc d = m.vcGet(m.vcShown, now);
        if (d == null) {
            if (Config.vcUrl.isEmpty()) {
                text(c, "VOACAP: set server", 80, 14, 12, BLUE_CAP, 1, 160);
                text(c, "(long press here)", 80, 29, 12, BLUE_CAP, 1, 160);
            } else text(c, "no VOACAP data yet", 80, 20, 12, BLUE_CAP, 1, 160);
            return;
        }
        final int x0 = 118, y0 = 16;
        for (int r = 0; r < 8; r++) {
            for (int h = 0; h < 24; h++) {
                int pct = d.rel[h][ROW_BAND[r]];
                int col = pct >= 65 ? 0xFF3CC85A : pct >= 35 ? 0xFFF0C828 : pct >= 10 ? 0xFFDC3C3C : 0xFF142234;
                fill(c, x0 + h * 4, y0 + r * 5, 3, 4, col);
            }
        }
        // markers of the current UTC hour: a triangle pointing down above the column and one pointing up below it (no line between them)
        float mx = x0 + cal(now, false).get(Calendar.HOUR_OF_DAY) * 4 + 1.5f;
        final int MARK = 0x80BFBFBF;                                              // white darkened by 25 %, 50 % transparent
        p.setStyle(Paint.Style.STROKE);
        p.setStrokeWidth(1);
        p.setColor(MARK);
        Path tri = new Path();
        tri.moveTo(mx - 3, 9); tri.lineTo(mx + 3, 9); tri.lineTo(mx, 14.5f); tri.close();
        tri.moveTo(mx - 3, 62.5f); tri.lineTo(mx + 3, 62.5f); tri.lineTo(mx, 57.5f); tri.close();
        p.setStyle(Paint.Style.FILL);
        p.setColor(MARK);
        c.drawPath(tri, p);
        String[] rowTxt = { "10", "15", "20", "40" };
        for (int k = 0; k < 4; k++) text(c, rowTxt[k], x0 - 3 - 20, y0 + 2 * k * 5 - 3, 10, VALUE, 2, 20);
        // region abbreviation in a half-transparent rounded capsule in the top right corner of the chart
        String ab = Config.vcAbbr[m.vcShown];
        float tw = width(ab, 10), cw = tw + 6, cx1 = x0 + 96 - 2;
        rf.set(cx1 - cw, y0 + 0.5f, cx1, y0 + 0.5f + 12);
        p.setStyle(Paint.Style.FILL);
        p.setColor(0x99000C1A);
        c.drawRoundRect(rf, 6, 6, p);
        text(c, ab, cx1 - cw + 3, y0 + 1, 10, UNIT, 0, tw);
    }

    /** Colour of the digital logo clock: a smooth sweep through the light spectrum, violet at 00:00 to dark red at 23:00 (hour = 0..24, fractional). */
    static int hourColor(float hour) {
        float f = Math.max(0f, Math.min(1f, hour * 22f / 529f));      // the sweep ends at the colour 22:00 used to have (23:00 was too close to it)
        float hue = 270f * (1f - f) / 60f;                     // 270 deg (violet) -> 0 deg (red), in 60 degree sectors
        float sat = 1f - 0.35f * (1f - f) * (1f - f);          // the violet end is pale so it stays readable on the navy background
        float val = f < 0.85f ? 1f : 1f - 0.3f * (f - 0.85f) / 0.15f;   // darker red at the end of the day
        int i = (int) Math.floor(hue); float fr = hue - i;
        float pp = val * (1f - sat), q = val * (1f - sat * fr), tt = val * (1f - sat * (1f - fr));
        float r, g, b;
        switch (i) {
            case 0: r = val; g = tt; b = pp; break;
            case 1: r = q; g = val; b = pp; break;
            case 2: r = pp; g = val; b = tt; break;
            case 3: r = pp; g = q; b = val; break;
            case 4: r = tt; g = pp; b = val; break;
            default: r = val; g = pp; b = q; break;
        }
        return 0xFF000000 | (Math.round(r * 255) << 16) | (Math.round(g * 255) << 8) | Math.round(b * 255);
    }

    // ---- 0. logo with hands ----
    private void drawLogo(Canvas c, Model m, long now) {
        final float bx = 160 - 27, by = 8, sz = 55;      // 55 x 55 px, centred in the middle field
        if (m.logoDigital) {                              // the digital clock instead of the dial: orange, the size of the date alone
            Calendar t = cal(now, m.logoLocal);
            final int FS = 20, GAP = 3;                   // one size larger than the date alone; a small space around the colons
            int lh = t.get(Calendar.HOUR_OF_DAY);
            String ampm = lh >= 12 ? " PM" : " AM";
            if (Config.h12) { lh = lh % 12; if (lh == 0) lh = 12; }                // the phone's system setting
            String sh = two(lh), sm = two(t.get(Calendar.MINUTE)), ss = two(t.get(Calendar.SECOND));
            String zone = (m.logoLocal ? "LOC" : "UTC") + (Config.h12 ? ampm : "");
            float wMax = 0;
            for (char ch = '0'; ch <= '9'; ch++) wMax = Math.max(wMax, width(String.valueOf(ch), FS));
            float wH = width(sh, FS), wM = width(sm, FS), wC = width(":", FS), wS = 2 * wMax, wz = width(zone, 8);
            final boolean sec = Config.showSec;                                 // HH:MM:SS or HH:MM
            float total = sec ? wH + wC + wM + wC + wS + 4 * GAP : wH + wC + wM + 2 * GAP;   // the seconds have a fixed width: the row is re-centred only when the minute changes
            float x = 160 - total / 2f;
            final float y = 20;                                                 // the clock in one row, the small zone label below it (both 2 px higher than before)
            final int hc = hourColor(t.get(Calendar.HOUR_OF_DAY) + t.get(Calendar.MINUTE) / 60f);   // the digits follow the hour; the zone label stays yellow
            text(c, sh, x, y, FS, hc, 0, wH); x += wH + GAP;
            text(c, ":", x, y, FS, hc, 0, wC); x += wC + GAP;
            text(c, sm, x, y, FS, hc, 0, wM); x += wM + GAP;
            if (sec) {
                text(c, ":", x, y, FS, hc, 0, wC); x += wC + GAP;
                text(c, ss, x, y, FS, hc, 0, wS);
            }
            text(c, zone, 160 - 30, y + lineH(FS) + 1, 8, UNIT, 1, 60);   // the same small size as "MHz"
            return;
        }
        rf.set(bx, by, bx + sz, by + sz);
        p.setFilterBitmap(true);
        c.drawBitmap(logo, null, rf, p);
        text(c, m.logoLocal ? "LOC" : "UTC", bx, by + 27 + 7, 7, CAP_BG, 1, sz);   // tiny zone label under the hub, under the hands
        drawHands(c, cal(now, m.logoLocal), bx + sz / 2f, by + sz / 2f, sz / 2f);
    }


    /** Hour and minute hands on the sun logo (centre cx, cy; half = half of the logo size). */
    private void drawHands(Canvas c, Calendar t, float cx, float cy, float half) {
        double aMin = t.get(Calendar.MINUTE) * (2.0 * Math.PI / 60.0);
        double aHour = ((t.get(Calendar.HOUR) % 12) * 60 + t.get(Calendar.MINUTE)) * (2.0 * Math.PI / 720.0);
        float lMin = half * 236f / 325f, lHour = half * 158f * 0.8f / 325f;
        p.setStrokeCap(Paint.Cap.ROUND);
        p.setStyle(Paint.Style.STROKE);
        // minute hand 3.5 px: a 4 px line at half opacity under a 3 px line
        p.setColor(MINUTE); p.setAlpha(128); p.setStrokeWidth(4);
        c.drawLine(cx, cy, cx + lMin * (float) Math.sin(aMin), cy - lMin * (float) Math.cos(aMin), p);
        p.setColor(MINUTE); p.setStrokeWidth(3);
        c.drawLine(cx, cy, cx + lMin * (float) Math.sin(aMin), cy - lMin * (float) Math.cos(aMin), p);
        p.setColor(CREAM); p.setStrokeWidth(3);
        c.drawLine(cx, cy, cx + lHour * (float) Math.sin(aHour), cy - lHour * (float) Math.cos(aHour), p);
        p.setStyle(Paint.Style.FILL);
        p.setStrokeCap(Paint.Cap.BUTT);
        p.setColor(CREAM);
        c.drawCircle(cx, cy, 3, p);
    }

    // ---- 1. date + weather ----
    private void drawDate(Canvas c, Model m, long now) {
        SimpleDateFormat f = new SimpleDateFormat(Config.dateUS ? "EEE MM/dd/yyyy" : "EEE dd.MM.yyyy", Locale.ENGLISH);
        f.setTimeZone(m.useLocal ? Config.zone() : TimeZone.getTimeZone("UTC"));
        String d = f.format(new Date(now));
        if (m.dateOnly) {                                                              // wider letter spacing: the digits of the date are not squeezed
            if (Config.dateUS) textSp(c, d, 80, 26, 13, VALUE, 1, 160, 1f);          // the US order is wider: one size smaller so that it keeps clear of LUF / MUF
            else textSp(c, d, 80, 25, 15, VALUE, 1, 160, 2f);
            return;
        }
        textSp(c, d, 80, 16, 14, VALUE, 1, 160, 1f);

        boolean fresh = m.wxHave && now - m.wxMs < Model.WX_STALE_MS;
        String temp = (fresh && !Float.isNaN(m.wxTemp)) ? (Config.useF ? Math.round(m.wxTemp * 9f / 5f + 32f) + "\u00B0F" : Math.round(m.wxTemp) + "\u00B0C") : "--";
        String press = (fresh && m.wxPress > 0) ? String.valueOf(m.wxPress) : "----";
        int tr = (fresh && m.wxPress > 0) ? m.pressureTrend() : 2;
        String sky = fresh ? Parse.wmoText(m.wxWmo) : "";
        final int GAP = 5, ARROW_W = 9;
        float wT = width(temp, 12), wP = width(press, 12), wS = width(sky, 12);
        float wTr = tr == 2 ? 0 : ARROW_W;
        float total = wT + wP + wTr + wS + 3 * GAP;             // four items, as in the row on the Freenove (an empty one still takes a gap)
        float x = 96 + (128 - total) / 2f;
        text(c, temp, x, 36, 12, VALUE, 0, wT); x += wT + GAP;
        text(c, press, x, 36, 12, VALUE, 0, wP); x += wP + GAP;
        if (tr == 0) {                                            // no change: a thick bar (9 x 3 px)
            p.setStyle(Paint.Style.FILL);
            p.setColor(VALUE);
            c.drawRect(x, 36 + 7.5f - 1.5f, x + ARROW_W, 36 + 7.5f + 1.5f, p);
        } else if (tr != 2) {                                       // a small filled triangle: up = rising (green), down = falling (orange)
            Path path = new Path();
            float ty = 36 + 7.5f;
            if (tr == 1) { path.moveTo(x, ty + 4); path.lineTo(x + ARROW_W, ty + 4); path.lineTo(x + ARROW_W / 2f, ty - 5); }
            else         { path.moveTo(x, ty - 4); path.lineTo(x + ARROW_W, ty - 4); path.lineTo(x + ARROW_W / 2f, ty + 5); }
            path.close();
            p.setStyle(Paint.Style.FILL);
            p.setColor(tr == 1 ? OK : WARN);
            c.drawPath(path, p);
        }
        x += wTr + GAP;
        text(c, sky, x, 36, 12, SKY, 0, wS);
    }

    // ---- K / SFI / SN / B / X-ray row ----
    private void drawStats(Canvas c, Model m, long now) {
        boolean ok = m.idxOk && now - m.idxMs < Model.INDICES_STALE_MS;
        int k = ok ? m.k : -1, sfi = ok ? m.sfi : -1, ssn = ok ? m.ssn : -1;
        float bz = ok ? m.bz : Float.NaN;
        String xr = ok ? m.xray : "";
        String[] cap = { "K", "SFI", "SN", "B", "X" };
        String[] val = {
            k >= 0 ? String.valueOf(k) : "--",
            sfi > 0 ? String.valueOf(sfi) : "--",
            ssn >= 0 ? String.valueOf(ssn) : "--",
            !Float.isNaN(bz) ? String.format(Locale.ENGLISH, "%.1f", bz) : "--",
            !xr.isEmpty() ? (xr.indexOf('.') > 0 ? xr.substring(0, xr.indexOf('.')) : xr) : "--" };     // the class as a whole number: "B2.5" is shown as "B2"
        boolean[] high = { k > 4, sfi > 0 && sfi >= sfiLimit(now), ssn >= 0 && ssn >= snLimit(now),
                           !Float.isNaN(bz) && bz <= -5f, xrayHigh(xr) };
        boolean[] green = { false, true, true, false, false };        // SFI and SN: green = excellent propagation, K / B / X-ray: orange = disturbed
        boolean hideCap4 = !xr.isEmpty() && (xr.charAt(0) == 'X' || xr.charAt(0) == 'x');   // an X-class flare: only the reading
        float[] wCap = new float[5], wVal = new float[5];
        boolean[] on = { true, true, (Config.statMode & 1) == 0, (Config.statMode & 2) == 0, true };   // long press on the row: all / without SN / without B / without SN and B
        int n = 0;
        float sum = 0;
        for (int i = 0; i < 5; i++) {
            wCap[i] = (i == 4 && hideCap4) ? 0 : width(cap[i], 16);
            wVal[i] = width(val[i], 16);
            if (!on[i]) continue;
            n++;
            sum += wCap[i] + (wCap[i] > 0 ? 2 : 0) + wVal[i];
        }
        drawRadio(m, c, k, sfi, xr, now);                              // the small radio tower under the K index: the colour is the propagation figure
        float inset = n == 3 ? 15 : 0;                             // only 3 indicators (K, SFI, X): the row starts and ends 15 px further from the edge
        float gap = (296 - 24 - 2 * inset - sum) / (n - 1);        // equal gaps between the groups (SPACE_BETWEEN)
        float x = 24 + inset;
        for (int i = 0; i < 5; i++) {
            if (!on[i]) continue;
            if (wCap[i] > 0) { text(c, cap[i], x, 65, 16, BLUE_CAP, 0, wCap[i]); x += wCap[i] + 2; }
            text(c, val[i], x, 65, 16, high[i] ? (green[i] ? OK : HIGH) : VALUE, 0, wVal[i]);
            x += wVal[i] + gap;
        }
    }

    // ---- the digital clock (normal or SAN digits) with its caption ----
    float clockHourEnd = 120;                                       // x where the hours end (the middle of the first colon): a long press left of it = SAN <-> normal digits

    private void drawClock(Canvas c, Model m, long now) {
        Calendar t = cal(now, m.useLocal);
        int hh = t.get(Calendar.HOUR_OF_DAY), mm = t.get(Calendar.MINUTE), ss = t.get(Calendar.SECOND);
        final boolean sec = Config.showSec;                          // HH:MM:SS or HH:MM
        final boolean pm = hh >= 12;
        if (Config.h12) { hh = hh % 12; if (hh == 0) hh = 12; }      // the phone's system setting: a 12-hour clock with AM / PM
        if (m.useSan) {
            int[] dg = { hh / 10, hh % 10, mm / 10, mm % 10, ss / 10, ss % 10 };
            final int N = sec ? 8 : 5;
            int totalW = sec ? 6 * SAN_W + 2 * SAN_DOT + 3 * SAN_GAP + 4 * SAN_COLON_GAP : 4 * SAN_W + SAN_DOT + 2 * SAN_GAP + 2 * SAN_COLON_GAP;
            int x = 10 + (300 - totalW) / 2;
            clockHourEnd = x + 2 * SAN_W + SAN_GAP + SAN_COLON_GAP;
            int y0 = 98;
            for (int pos = 0; pos < N; pos++) {
                if (pos == 2 || pos == 5) {
                    fill(c, x, y0 + SAN_H / 4, SAN_DOT, SAN_DOT, VALUE);
                    fill(c, x, y0 + (SAN_H * 5) / 8, SAN_DOT, SAN_DOT, VALUE);
                    x += SAN_DOT;
                } else {
                    int di = pos < 2 ? pos : (pos < 5 ? pos - 1 : pos - 2);
                    int seg = SAN_SEG[dg[di]];
                    if ((seg & SEG_TOP) != 0)    fill(c, x, y0, SAN_W, SAN_STROKE, VALUE);
                    if ((seg & SEG_BOTTOM) != 0) fill(c, x, y0 + SAN_H - SAN_STROKE, SAN_W, SAN_STROKE, VALUE);
                    if ((seg & SEG_LEFT) != 0)   fill(c, x, y0, SAN_STROKE, SAN_H, VALUE);
                    if ((seg & SEG_RIGHT) != 0)  fill(c, x + SAN_W - SAN_STROKE, y0, SAN_STROKE, SAN_H, VALUE);
                    if ((seg & SEG_CENTER) != 0) fill(c, x + (SAN_W - SAN_STROKE) / 2f, y0, SAN_STROKE, SAN_H, VALUE);
                    x += SAN_W;
                }
                if (pos < N - 1) x += (pos == 1 || pos == 2 || pos == 4 || pos == 5) ? SAN_COLON_GAP : SAN_GAP;
            }
        } else {
            // HH : MM : SS as separate parts; the seconds have a fixed width, so the row only moves when the hour / minute change
            String sh = two(hh), sm = two(mm), sc = two(ss);
            float wMax = 0;
            for (char ch = '0'; ch <= '9'; ch++) wMax = Math.max(wMax, width(String.valueOf(ch), 48));
            float wH = width(sh, 48), wM = width(sm, 48), wC = width(":", 48), wS = 2 * wMax + 6;
            float total = sec ? wH + wC + wM + wC + wS + 4 * 9 : wH + wC + wM + 2 * 9;
            float x = 10 + (300 - total) / 2f;
            final float y = 92;                                     // row 90, 56 px high, the 52 px label centred in it
            text(c, sh, x, y, 48, VALUE, 0, wH); x += wH + 9;
            clockHourEnd = x + wC / 2f;
            text(c, ":", x, y, 48, VALUE, 0, wC); x += wC + 9;
            text(c, sm, x, y, 48, VALUE, 0, wM); x += wM + 9;
            if (sec) {
                text(c, ":", x, y, 48, VALUE, 0, wC); x += wC + 9;
                text(c, sc, x, y, 48, VALUE, 0, wS);
            }
        }
        String cap = m.useLocal ? "LOC" : "UTC";                    // on the phone just the zone (the RTC label stays on the ESP32 boards)
        text(c, cap, 80, 144, 12, CLOCK_CAP, 1, 160);               // bold = drawn twice, 1 px apart
        text(c, cap, 81, 144, 12, CLOCK_CAP, 1, 160);
        if (Config.h12) {                                            // AM / PM: small, amber, centred under the two hour digits
            String ap = pm ? "PM" : "AM";
            float ax = clockHourEnd - 44 - 20;
            text(c, ap, ax, 144, 12, UNIT, 1, 40);
            text(c, ap, ax + 1, 144, 12, UNIT, 1, 40);
        }
    }

    private static String two(int v) { return v < 10 ? "0" + v : String.valueOf(v); }
}
