package app.spaceclock;

import java.util.Calendar;
import java.util.TimeZone;

/**
 * LUF estimates (ported 1:1 from the Freenove version).
 *  - with a measured foE: LUF = multiplier(doy, SFI) * foE, at most 25 MHz and at most the MUF
 *  - without foE ("*LUF"): max(night base from the ITU-R P.372 noise table, multiplier * model foE), at most the MUF
 * No lower limit anywhere: before dawn the night table goes down to about 0.3 MHz.
 */
final class Luf {
    private Luf() {}

    static Calendar utc(long ms) {
        Calendar c = Calendar.getInstance(TimeZone.getTimeZone("UTC"));
        c.setTimeInMillis(ms);
        return c;
    }

    /** Daytime multiplier of foE: 0.92 base + seasonal part (0.05 mid January ... 0.15 mid July) + log SFI part (above SFI 80). */
    static float multiplier(int doy, float sfi) {
        final float mBase = 0.92f;
        final float mSeason = (doy > 0) ? 0.10f + 0.05f * (float) Math.sin(2.0 * Math.PI * (doy - 105.0f) / 365.0f) : 0.10f;
        float mSfi = 0.0f;
        if (sfi > 80.0f) mSfi = 0.11f * (float) Math.log(sfi / 80.0f);
        return mBase + mSeason + mSfi;
    }

    /** Day of year for the seasonal part: seasons are swapped on the southern hemisphere. */
    static int doy(float latDeg, Calendar u) {
        int d = u.get(Calendar.DAY_OF_YEAR);
        if (!Float.isNaN(latDeg) && latDeg < 0.0f) d += 183;
        return d;
    }

    /** LUF never exceeds the MUF (or, when only foF2 is known, 2.8 * foF2). */
    static float ceiling(float luf, float mufd, float fof2) {
        if (!Float.isNaN(mufd) && mufd > 0.0f) return luf > mufd ? mufd : luf;
        if (!Float.isNaN(fof2) && fof2 > 0.0f) { float a = fof2 * 2.8f; return luf > a ? a : luf; }
        return luf;
    }

    /** LUF from a measured foE; NaN when foE is missing. Unknown SFI (<= 0): 100. */
    static float withFoe(float foe, float fof2, float mufd, int doy, float sfi) {
        if (Float.isNaN(foe) || foe <= 0.0f) return Float.NaN;
        if (!(sfi > 0.0f)) sfi = 100.0f;
        double est = (double) multiplier(doy, sfi) * foe;
        if (est > 25.0) est = 25.0;
        return ceiling((float) est, mufd, fof2);
    }

    /** Solar zenith angle [rad] (NOAA approximation, about 1 degree). */
    static float zenithRad(float latDeg, float lonDeg, Calendar u) {
        final float hours = u.get(Calendar.HOUR_OF_DAY) + u.get(Calendar.MINUTE) / 60.0f + u.get(Calendar.SECOND) / 3600.0f;
        final int yday = u.get(Calendar.DAY_OF_YEAR) - 1;
        final float g = 2.0f * (float) Math.PI / 365.0f * (yday + (hours - 12.0f) / 24.0f);
        final float eqtMin = 229.18f * (0.000075f + 0.001868f * (float) Math.cos(g) - 0.032077f * (float) Math.sin(g)
                - 0.014615f * (float) Math.cos(2 * g) - 0.040849f * (float) Math.sin(2 * g));
        final float decl = 0.006918f - 0.399912f * (float) Math.cos(g) + 0.070257f * (float) Math.sin(g)
                - 0.006758f * (float) Math.cos(2 * g) + 0.000907f * (float) Math.sin(2 * g)
                - 0.002697f * (float) Math.cos(3 * g) + 0.00148f * (float) Math.sin(3 * g);
        final float solarTime = hours + lonDeg / 15.0f + eqtMin / 60.0f;
        final float hourAngle = (solarTime - 12.0f) * 15.0f * (float) Math.PI / 180.0f;
        final float lat = latDeg * (float) Math.PI / 180.0f;
        float cz = (float) Math.sin(lat) * (float) Math.sin(decl) + (float) Math.cos(lat) * (float) Math.cos(decl) * (float) Math.cos(hourAngle);
        if (cz > 1.0f) cz = 1.0f;
        if (cz < -1.0f) cz = -1.0f;
        return (float) Math.acos(cz);
    }

    // ---- night base: ITU-R P.372-15 natural radio noise (no man-made noise), Central Europe (Krakow 50.04 N, 19.95 E) ----
    // One row per P.372 season (winter Dec-Feb, spring Mar-May, summer Jun-Aug, autumn Sep-Nov), one column per UT hour.
    // A relative scale: the lowest frequency at which the natural noise drops to a fixed level (January night = 1.5 MHz).
    static final float[][] NIGHT = {
        { 1.57f, 1.44f, 1.29f, 1.09f, 0.99f, 0.87f, 0.72f, 0.32f, 0.32f, 0.32f, 0.32f, 0.32f, 0.44f, 0.50f, 0.54f, 0.57f, 0.80f, 0.94f, 1.06f, 1.15f, 1.32f, 1.45f, 1.57f, 1.68f },
        { 1.22f, 1.06f, 0.87f, 0.46f, 0.45f, 0.42f, 0.39f, 0.35f, 0.42f, 0.45f, 0.48f, 0.49f, 0.80f, 0.93f, 1.02f, 1.09f, 1.24f, 1.38f, 1.52f, 1.65f, 1.59f, 1.52f, 1.44f, 1.36f },
        { 2.50f, 2.11f, 1.61f, 0.73f, 0.69f, 0.65f, 0.58f, 0.45f, 0.75f, 0.84f, 0.90f, 0.95f, 1.30f, 1.52f, 1.68f, 1.82f, 2.16f, 2.47f, 2.73f, 2.97f, 2.94f, 2.91f, 2.87f, 2.84f },
        { 2.11f, 1.83f, 1.46f, 0.80f, 0.74f, 0.68f, 0.59f, 0.38f, 0.40f, 0.41f, 0.42f, 0.43f, 0.75f, 0.88f, 0.97f, 1.05f, 1.80f, 2.20f, 2.51f, 2.76f, 2.67f, 2.57f, 2.46f, 2.34f },
    };
    // Orleans (central France, 47.90 N, 1.91 E): use these rows instead (same layout, same reference level).
    // { 1.90f, 1.75f, 1.59f, 1.39f, 1.12f, 1.01f, 0.89f, 0.73f, 0.33f, 0.34f, 0.34f, 0.35f, 0.35f, 0.56f, 0.65f, 0.72f, 0.78f, 1.08f, 1.28f, 1.44f, 1.58f, 1.67f, 1.75f, 1.82f },
    // { 1.62f, 1.44f, 1.24f, 0.99f, 0.46f, 0.45f, 0.42f, 0.39f, 0.35f, 0.37f, 0.39f, 0.40f, 0.41f, 0.52f, 0.58f, 0.63f, 0.66f, 1.03f, 1.25f, 1.44f, 1.60f, 1.60f, 1.61f, 1.61f },
    // { 1.41f, 1.26f, 1.11f, 0.91f, 0.55f, 0.52f, 0.49f, 0.46f, 0.39f, 0.40f, 0.42f, 0.43f, 0.44f, 0.57f, 0.64f, 0.69f, 0.73f, 1.03f, 1.22f, 1.38f, 1.52f, 1.49f, 1.47f, 1.44f },
    // { 2.00f, 1.80f, 1.57f, 1.27f, 0.77f, 0.72f, 0.66f, 0.58f, 0.40f, 0.41f, 0.42f, 0.44f, 0.44f, 0.71f, 0.82f, 0.91f, 0.98f, 1.46f, 1.77f, 2.01f, 2.22f, 2.17f, 2.12f, 2.06f },

    // The four seasons change smoothly (cosine blend) +-15 days around 1 Mar, 1 Jun, 1 Sep and 1 Dec.
    static final int BLEND_DAYS = 15;
    static final int[] SEASON_START = { 60, 152, 244, 335 };

    /** Seasons to blend (rows of NIGHT) and the weight of the second one: out[0], out[1] rows, returns w. */
    private static float seasons(int doy, int[] out) {
        if (doy < 1) doy = 1;
        int base = 0;
        if (doy >= SEASON_START[3]) base = 0;
        else if (doy >= SEASON_START[2]) base = 3;
        else if (doy >= SEASON_START[1]) base = 2;
        else if (doy >= SEASON_START[0]) base = 1;
        out[0] = out[1] = base;
        for (int i = 0; i < 4; i++) {
            int dist = doy - SEASON_START[i];
            if (dist < -200) dist += 365;
            if (dist > 200) dist -= 365;
            if (dist > -BLEND_DAYS && dist < BLEND_DAYS) {
                int next = (i + 1) % 4;
                float x = ((float) dist + BLEND_DAYS) / (2.0f * BLEND_DAYS);
                out[0] = (next + 3) % 4;
                out[1] = next;
                return x * x * (3.0f - 2.0f * x);
            }
        }
        return 0.0f;
    }

    /** Night LUF base for day of year (UT date) and UT hour; K and SFI add a little (NaN = unknown). */
    static float nightBase(int doy, float utHour, float k, float sfi) {
        if (utHour < 0.0f) utHour = 0.0f;
        int h0 = (int) utHour;
        if (h0 > 23) h0 = 23;
        int h1 = (h0 + 1) % 24;
        float fr = utHour - h0;
        int[] s = new int[2];
        float w = seasons(doy, s);
        float[] r0 = NIGHT[s[0]], r1 = NIGHT[s[1]];
        float v0 = r0[h0] + (r0[h1] - r0[h0]) * fr;
        float v1 = r1[h0] + (r1[h1] - r1[h0]) * fr;
        float luf = v0 + (v1 - v0) * w;
        if (!Float.isNaN(k) && k > 2.0f) luf += 0.25f * (k - 2.0f);
        if (!Float.isNaN(sfi) && sfi > 120.0f) luf += 0.15f;
        return luf;
    }

    // foE model for "*LUF": foE = 1.70 * (cos z + 0.04)^0.25 * SFI^0.140 (fitted to Pruhonice and Sopron, mean error 0.16-0.18 MHz)
    static final float FOE_K = 1.70f, FOE_COS_OFF = 0.04f, FOE_SFI_EXP = 0.140f;

    // ---- "*MUF": estimate without any ionosonde = the highest frequency open in ANY direction ----
    // 24 azimuths (15 deg) x distances 1000..3500 km (250 km); foF2 from a model is taken at the middle of every path and turned into
    // a MUF by the geometry of one hop at 300 km: MUF = K * foF2 / cos(i). The maximum over all paths is shown.
    //   foF2 = Fn + (Fd - Fn) * ((c + 0.05) / 1.05)^0.25,  c = cos(solar zenith) clipped at 0,
    //   Fd = 7.25 + 0.060 (SFI - 70) (day), Fn = 2.5 + 0.018 (SFI - 70) (night), K = 1.075
    // (fitted to 23 KC2G records, SFI about 90, RMS error of foF2 0.7 MHz; the SFI slopes are from literature - a rough estimate).
    static float foF2Model(float cosZ, float sfi) {
        float x = Math.min(Math.max((cosZ + 0.05f) / 1.05f, 0.0f), 1.0f);
        float sf = Math.min(Math.max(sfi, 60.0f), 300.0f) - 70.0f;
        float fd = 7.25f + 0.060f * sf, fn = 2.5f + 0.018f * sf;
        return fn + (fd - fn) * (float) Math.pow(x, 0.25);
    }

    static float mufAny(float latDeg, float lonDeg, float sfi, Calendar u) {
        if (Float.isNaN(sfi) || sfi <= 0.0f || Float.isNaN(latDeg) || Float.isNaN(lonDeg)) return Float.NaN;
        final double R = 6371.0, H = 300.0, K = 1.075;
        final double la1 = Math.toRadians(latDeg), lo1 = Math.toRadians(lonDeg);
        double best = 0.0;
        for (int az = 0; az < 360; az += 15) {
            double a = Math.toRadians(az);
            for (int d = 1000; d <= 3500; d += 250) {
                double delta = d * 0.5 / R;                                                  // the middle of the path
                double la2 = Math.asin(Math.sin(la1) * Math.cos(delta) + Math.cos(la1) * Math.sin(delta) * Math.cos(a));
                double lo2 = lo1 + Math.atan2(Math.sin(a) * Math.sin(delta) * Math.cos(la1), Math.cos(delta) - Math.sin(la1) * Math.sin(la2));
                double lonM = Math.toDegrees(lo2);
                while (lonM > 180.0) lonM -= 360.0;
                while (lonM < -180.0) lonM += 360.0;
                float cz = (float) Math.cos(zenithRad((float) Math.toDegrees(la2), (float) lonM, u));
                double f2 = foF2Model(cz, sfi);
                double alfa = d / (2.0 * R);
                double ch = Math.sqrt(R * R + (R + H) * (R + H) - 2.0 * R * (R + H) * Math.cos(alfa));
                double si = Math.min(R * Math.sin(alfa) / ch, 0.999999);
                double muf = K * f2 / Math.sqrt(1.0 - si * si);
                if (muf > best) best = muf;
            }
        }
        return (float) best;
    }

    /** LUF without foE ("*LUF"). Daytime without any SFI gives NaN; NaN also without a position. */
    static float withoutFoe(float latDeg, float lonDeg, int sfi, int k, float fof2, float mufd, Calendar u) {
        if (Float.isNaN(latDeg) || Float.isNaN(lonDeg)) return Float.NaN;
        final float c = (float) Math.cos(zenithRad(latDeg, lonDeg, u)) + FOE_COS_OFF;
        final int doy = doy(latDeg, u);
        final float sfiF = sfi > 0 ? (float) sfi : Float.NaN;
        final float kF = k >= 0 ? (float) k : Float.NaN;
        float luf = nightBase(u.get(Calendar.DAY_OF_YEAR),
                u.get(Calendar.HOUR_OF_DAY) + u.get(Calendar.MINUTE) / 60.0f + u.get(Calendar.SECOND) / 3600.0f, kF, sfiF);
        if (c > 0.0f) {
            if (Float.isNaN(sfiF)) return Float.NaN;
            float foeModel = FOE_K * (float) Math.sqrt(Math.sqrt(c)) * (float) Math.pow(sfiF, FOE_SFI_EXP);
            float day = multiplier(doy, sfiF) * foeModel;
            if (day > luf) luf = day;
        }
        return ceiling(luf, mufd, fof2);
    }
}
