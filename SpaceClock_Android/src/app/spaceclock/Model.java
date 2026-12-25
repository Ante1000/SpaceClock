package app.spaceclock;

/** Everything the screen shows. Written by the data thread and the touch handler, read by the renderer. */
final class Model {
    // time / view
    volatile long nowMs;                 // wall clock for the renderer (the view sets it before every frame)
    volatile boolean radioOk = false;     // the radio tower is shown (there are data): a tap on it shows the class of the propagation
    volatile float radioScore = 0;        // the last propagation figure 0 .. 1
    volatile long radioUntilMs = 0;       // the text PROPAGATION: ... replaces the tower until then
    volatile boolean useLocal = false;   // digital clock: UTC <-> local time
    volatile boolean useSan = false;     // digital clock: normal digits <-> SAN digits
    volatile boolean logoLocal = true;   // logo hands / digital clock of the logo page: local time <-> UTC
    volatile boolean logoDigital = false; // the logo page shows a digital clock instead of the dial
    volatile int topMode = 1;            // 0 = logo, 1 = date + weather, 2 = bands, 3 = VOACAP chart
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

    // KC2G ionosonde (MUF, foF2, foE of one station: the primary one, or the backup one when the primary has nothing fresh)
    static final long IONO_STALE_MS = 2L * 3600L * 1000L;     // MUF / LUF are shown for 2 h after the observation, then "--"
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
    volatile boolean online = true;      // the phone has a network connection (otherwise a small yellow aeroplane is drawn by the gear)

    // storm warnings (Open-Meteo, 5 points C N E S W around the QTH)
    volatile int[] stormSig = new int[5];
    volatile int stormMax = 0;           // the highest level of the last check
    volatile boolean stormMode = false;  // a storm is near: checks every 4 min, no ionosonde / indices downloads, blue dot, warning texts
    int stormZero = 0;                   // all-zero checks in a row

    // VOACAP band reliability for the regions of the chart
    static final long VC_STALE_MS = 24L * 3600L * 1000L;
    static final class Vc { final int[][] rel = new int[24][9]; long ms; }     // percent, [UTC hour][80 60 40 30 20 17 15 12 10 m]
    private final Vc[] vc = new Vc[Config.VC_REGIONS];
    volatile boolean vcWanted = false;   // the chart page is shown: the data thread downloads VOACAP
    volatile int vcShown = 0;            // the region now in the chart
    volatile long vcSwitchMs = 0;
    volatile Runnable wake;              // wakes the data thread (set by the activity)

    synchronized void vcSet(int r, Vc d) { vc[r] = d; }
    synchronized Vc vcGet(int r, long now) { Vc d = vc[r]; return (d != null && now - d.ms < VC_STALE_MS) ? d : null; }
    synchronized void vcClear() { for (int i = 0; i < vc.length; i++) vc[i] = null; }
    /** Moves to the next region that has data. */
    void vcNext(long now) {
        for (int k = 1; k <= Config.VC_REGIONS; k++) {
            int r = (vcShown + k) % Config.VC_REGIONS;
            if (vcGet(r, now) != null) { vcShown = r; return; }
        }
    }

    // The bottom field is a loop of pages, a tap on its middle goes to the next one:
    // 0 = NCDXF beacon (taps on quarters 1 and 4: band down / up), 1 = ham radio maxims, 2 = DX cluster (reserved, empty; only if Config.dxcOn)
    volatile String[] maxims = new String[0];
    volatile int bottomPage = 0;
    // DX cluster spots (newest first) and the state of the telnet connection: 0 off, 1 connecting, 2 connected, 3 failed, 4 no callsign
    static final class Spot { float khz; String call = "", by = ""; int hhmm, band, mode, sub, flags; }   // flags bit 0: the comment says special event, bit 1: IOTA / SOTA / POTA ..., bit 2: DX expedition
    final java.util.ArrayList<Spot> spots = new java.util.ArrayList<>();
    volatile int dxState = 0;
    volatile int dxPage = 0;                 // DX spots page: 0 = the newest spots, 1 ... = the history (4 spots per page, "history pages" of the settings)
    volatile long dxPageMs = 0;              // last touch of the history (it returns to page 0 after 30 s)
    void dxPageStep(int d, long now) { dxPage = Math.max(0, Math.min(Config.dxHist - 1, dxPage + d)); dxPageMs = now; }
    volatile int maximIdx = -1;
    volatile long maximChangeMs = 0;                   // the 20 s slot (ms / 20000) of the last maxim: a new one every 20 s (seconds 00, 20, 40)
    final java.util.Random rnd = new java.util.Random();

    void bottomStep(long now) {
        if (Config.bottomCombined) {                        // the combined page <-> the DX spots page (without DX spots: nothing to step through)
            if (!Config.dxcOn) return;
            bottomPage = bottomPage == 2 ? 0 : 2;
        } else {
            bottomPage = (bottomPage + 1) % (Config.dxcOn ? 3 : 2);
            if (bottomPage == 1) maximPick(now);
        }
        if (bottomPage == 2) dxPage = 0;
    }

    void maximPick(long now) {
        if (maxims.length == 0) return;
        int i = rnd.nextInt(maxims.length);
        if (maxims.length > 1 && i == maximIdx) i = (i + 1) % maxims.length;       // never the same twice in a row
        maximIdx = i;
        maximChangeMs = now / 20000L;
    }

    // demo of the alerts and the storm texts (see Demo); 0 = off
    volatile long demoStartMs = 0;
    volatile boolean aboutOpen = false;
    volatile boolean pressSeeded = false;   // the hourly pressure history of the last hours was read once (trend arrow right after a start)
    volatile long wakeUntilMs = 0;       // a tap wakes the blanked screen until this time
    volatile boolean aboutEgg = false;   // About held for 5 s: the picture and "88 and good DX !"
    volatile long aboutMs = 0;           // when About was opened (it closes by itself after 60 s)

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
        int k = pressN >= 6 ? 3 : pressN / 2;               // few samples (the hourly history after a start): two against two
        int os = 0, ns = 0;
        for (int i = 0; i < k; i++) { os += pressV[i]; ns += pressV[pressN - 1 - i]; }
        int o = (os + k / 2) / k;
        int n = (ns + k / 2) / k;
        int d = n - o;
        return d >= 1 ? 1 : d <= -1 ? -1 : 0;
    }
}
