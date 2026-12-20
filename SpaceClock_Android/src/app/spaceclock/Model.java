package app.spaceclock;

/** Everything the screen shows. Written by the data thread and the touch handler, read by the renderer. */
final class Model {
    // time / view
    volatile long nowMs;                 // wall clock for the renderer (the view sets it before every frame)
    volatile boolean useLocal = false;   // digital clock: UTC <-> local time
    volatile boolean useSan = false;     // digital clock: normal digits <-> SAN digits
    volatile boolean logoLocal = true;   // logo hands: local time <-> UTC
    volatile int topMode = 1;            // 0 = logo, 1 = date + weather, 2 = bands
    volatile boolean dateOnly = false;   // date page: only the date, one size bigger

    // hamqsl.com (K, SFI, SN, Bz, X-ray)
    volatile boolean idxOk = false;
    volatile long idxMs = 0;
    volatile int k = -1, sfi = -1, ssn = -1;
    volatile float bz = Float.NaN;
    volatile String xray = "";

    // alerts from the hamqsl.com file (valid while the indices are not older than ALERT_STALE_MS)
    static final int ALERT_ES = 1, ALERT_AU = 2, ALERT_XR = 4, ALERT_AUH = 8, ALERT_XX = 16;
    static final long ALERT_STALE_MS = 3L * 3600L * 1000L;
    volatile int alerts = 0;
    volatile boolean esNorthAmerica = false;   // E-skip alert: Europe (default) or North America

    // KC2G ionosonde (MUF, foF2, foE of one station: the primary one, or the backup one when the primary has nothing fresh)
    static final long IONO_STALE_MS = 3L * 3600L * 1000L;     // MUF / LUF are shown for 3 h after the observation, then "--"
    volatile boolean ionoOk = false;
    volatile long ionoMs = 0;                // time of the observation
    volatile float mufd = Float.NaN, fof2 = Float.NaN, foe = Float.NaN, stLat = Float.NaN, stLon = Float.NaN;
    volatile boolean backupStation = false;  // the data come from the backup station: "*MHz"

    // NCDXF band (0..4) and the "*LUF" view (LUF computed without foE, forced for a while)
    volatile int bandIdx = 0;
    volatile long lufAltUntilMs = 0;
    static final long LUF_ALT_MS = 3000L;

    // Open-Meteo (temperature, sea-level pressure, WMO code) and the pressure history for the 3 h trend
    volatile boolean wxHave = false;
    volatile long wxMs = 0;
    volatile float wxTemp = Float.NaN;
    volatile int wxPress = 0, wxWmo = -1;
    final long[] pressT = new long[20];  // ms
    final int[] pressV = new int[20];
    int pressN = 0;

    // text next to the corner: LOADING... / OK / errors
    volatile String netText = "";

    static final long WX_STALE_MS = 3L * 3600L * 1000L;
    static final long INDICES_STALE_MS = 24L * 3600L * 1000L;

    synchronized void pressureAdd(long t, int hpa) {
        int j = 0;                                          // forget what is older than ~3 h
        for (int i = 0; i < pressN; i++)
            if (t - pressT[i] <= 190L * 60000L) { pressT[j] = pressT[i]; pressV[j] = pressV[i]; j++; }
        pressN = j;
        if (pressN > 0 && t - pressT[pressN - 1] < 10L * 60000L) { pressV[pressN - 1] = hpa; return; }
        if (pressN == pressT.length) {
            for (int i = 1; i < pressT.length; i++) { pressT[i - 1] = pressT[i]; pressV[i - 1] = pressV[i]; }
            pressN--;
        }
        pressT[pressN] = t; pressV[pressN] = hpa; pressN++;
    }

    /** Trend over ~3 h from integer hPa: mean of the 3 newest vs the 3 oldest readings. 1 rising, 0 steady, -1 falling, 2 unknown. */
    synchronized int pressureTrend() {
        if (pressN < 4 || pressT[pressN - 1] - pressT[0] < 90L * 60000L) return 2;
        int o = (pressV[0] + pressV[1] + pressV[2] + 1) / 3;
        int n = (pressV[pressN - 1] + pressV[pressN - 2] + pressV[pressN - 3] + 1) / 3;
        int d = n - o;
        return d >= 1 ? 1 : d <= -1 ? -1 : 0;
    }
}
