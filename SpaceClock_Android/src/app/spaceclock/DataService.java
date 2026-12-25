package app.spaceclock;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.Calendar;
import java.util.Locale;
import java.util.TimeZone;

/**
 * Downloads the solar indices (hamqsl.com), the ionosonde data (KC2G), the weather and storm levels (Open-Meteo)
 * and, while the chart page is shown, the VOACAP band reliability, all in one background thread.
 */
final class DataService {
    static final String INDICES_URL = "https://www.hamqsl.com/solarxml.php";
    static final String IONO_URL = "https://prop.kc2g.com/api/stations.json";
    static final long WX_PERIOD_MS = Storm.POLL_NORMAL_MS;     // weather + storm check every 18 minutes (every 4 minutes in the storm mode)
    static final long IONO_PERIOD_MS = 30L * 60000L;           // MUF / foF2 / foE every 30 minutes
    static final long IDX_PERIOD_MS = 60L * 60000L;            // K / SFI / SN / B / X-ray (and the alerts) every hour
    static final long VC_REFRESH_MS = 90L * 60000L;            // VOACAP data older than this are downloaded again (only while the chart is shown)
    static final long RETRY_MS = 2L * 60000L;                  // after a failed attempt, and the minimum gap between two VOACAP downloads
    static final long STATUS_HOLD_MS = 1000L;                  // the status text vanishes this long after a session

    private final Model m;
    private final Object lock = new Object();
    private volatile boolean running;
    private volatile boolean forceReq;                          // the screen has just been shown again (unlock, app opened): download everything once
    private Thread thread;
    private final DxCluster dx;

    DataService(Model m) { this.m = m; this.dx = new DxCluster(m); }

    synchronized void start() {
        if (running) return;
        running = true;
        thread = new Thread(this::loop, "data");
        thread.setDaemon(true);
        thread.start();
        dx.start();
    }

    synchronized void stop() {
        running = false;
        dx.stop();
        if (thread != null) thread.interrupt();
        thread = null;
    }

    static final long FORCE_GAP_MS = 2L * 60000L;               // two forced downloads are at least this far apart

    /** Asks for one download of everything now (the phone was asleep or locked); inside the active hours only, and not more often than every 2 min. */
    void refreshNow() { forceReq = true; poke(); }

    /** Wakes the thread, e.g. when the chart page has just been opened. */
    void poke() { synchronized (lock) { lock.notifyAll(); } }

    private boolean vcNeeded(long now) {
        for (int r = 0; r < Config.VC_REGIONS; r++) {
            Model.Vc d = m.vcGet(r, now);
            if (d == null || now - d.ms >= VC_REFRESH_MS) return true;
        }
        return false;
    }

    private void loop() {
        long wxNext = 0, ionoNext = 0, idxNext = 0, vcTry = 0, lastForce = 0;
        boolean wasIn = false;
        int cfgVersion = Config.version;
        try {
            while (running) {
                long now = System.currentTimeMillis();
                if (cfgVersion != Config.version) {                      // the settings were saved: everything again
                    cfgVersion = Config.version;
                    wxNext = 0; ionoNext = 0; idxNext = 0; vcTry = 0;
                    m.vcClear();
                }
                boolean inWin = Config.inWindow(now);
                boolean force = inWin && !wasIn;                          // the active hours have just begun: one download of everything
                wasIn = inWin;
                if (forceReq) { forceReq = false; if (inWin && now - lastForce >= FORCE_GAP_MS) force = true; }   // the screen was shown again after sleep / lock
                if (force) { wxNext = 0; ionoNext = 0; idxNext = 0; vcTry = 0; lastForce = now; }
                if (!inWin) {                                             // outside the active hours nothing is downloaded
                    synchronized (lock) { lock.wait(30000); }
                    continue;
                }
                boolean storm = m.stormMode;                              // in the storm mode no ionosonde / indices downloads
                // without a position there is no weather, storm or VOACAP; without a chosen ionosonde there is no MUF / LUF (the screen says what is missing)
                boolean doWx = Config.posSet && now >= wxNext, doIono = !storm && !Config.stPrimary.isEmpty() && now >= ionoNext, doIdx = !storm && now >= idxNext;
                boolean doVc = Config.posSet && m.vcWanted && now - vcTry >= RETRY_MS && vcNeeded(now);
                if (doWx || doIono || doIdx || doVc) {
                    m.netText = "LOADING...";
                    boolean wxFail = false, ionoFail = false, idxFail = false, vcFail = false, reached = false;
                    if (doWx) {
                        try { wxFail = !weather(); reached = true; }
                        catch (HttpError e) { wxFail = true; reached = true; }   // the server answered: the network is fine
                        catch (IOException e) { wxFail = true; }
                        wxNext = System.currentTimeMillis() + (wxFail ? RETRY_MS : (m.stormMode ? Storm.POLL_ACTIVE_MS : WX_PERIOD_MS));
                    }
                    if (doIono) {
                        try { ionoFail = !Parse.stations(get(IONO_URL), Config.stPrimary, Config.stBackup, m, System.currentTimeMillis()); reached = true; }
                        catch (HttpError e) { ionoFail = true; reached = true; }
                        catch (IOException e) { ionoFail = true; }
                        ionoNext = System.currentTimeMillis() + (ionoFail ? RETRY_MS : IONO_PERIOD_MS);
                    }
                    if (doIdx) {
                        try { idxFail = !Parse.hamqsl(get(INDICES_URL), m, System.currentTimeMillis()); reached = true; }
                        catch (HttpError e) { idxFail = true; reached = true; }
                        catch (IOException e) { idxFail = true; }
                        idxNext = System.currentTimeMillis() + (idxFail ? RETRY_MS : IDX_PERIOD_MS);
                    }
                    if (doVc) {
                        int got = voacapAll();
                        vcFail = got < Config.VC_REGIONS;
                        if (got >= 0) reached = true;
                        vcTry = System.currentTimeMillis();
                    }
                    if (!reached) m.netText = "WIFI ERROR";                   // nothing could be reached: the other errors would be pointless
                    else {
                        StringBuilder sb = new StringBuilder();
                        if (wxFail) sb.append("METEO ERROR");
                        if (ionoFail) { if (sb.length() > 0) sb.append("  "); sb.append("MUF ERROR"); }
                        if (idxFail) { if (sb.length() > 0) sb.append("  "); sb.append("SOLAR DATA ERROR"); }
                        if (vcFail) { if (sb.length() > 0) sb.append("  "); sb.append("VOACAP ERROR"); }
                        m.netText = sb.length() == 0 ? "LOADING... OK" : sb.toString();
                    }
                    Thread.sleep(STATUS_HOLD_MS);
                    m.netText = "";
                }
                synchronized (lock) { lock.wait(10000); }
            }
        } catch (InterruptedException e) {
            // stopped
        }
    }

    // ---- weather + storm levels: 5 points ~18.5 km from the QTH, the order C, N, E, S, W ----
    private boolean weather() throws IOException {
        final double lat = Config.lat, lon = Config.lon, dist = 18.5;
        double dLat = dist / 111.1, cosLat = Math.max(Math.cos(Math.toRadians(lat)), 0.1), dLon = dist / (111.1 * cosLat);
        double latN = Math.min(lat + dLat, 90.0), latS = Math.max(lat - dLat, -90.0);
        double lonE = lon + dLon, lonW = lon - dLon;
        if (lonE > 180.0) lonE -= 360.0;
        if (lonW < -180.0) lonW += 360.0;
        String url = String.format(Locale.ENGLISH,
                "https://api.open-meteo.com/v1/forecast?latitude=%.4f,%.4f,%.4f,%.4f,%.4f&longitude=%.4f,%.4f,%.4f,%.4f,%.4f"
                + "&current=weather_code,cape,lifted_index,temperature_2m,pressure_msl",
                lat, latN, lat, latS, lat, lon, lon, lonE, lon, lonW);
        int[] level = new int[5];
        if (m.wxHave && System.currentTimeMillis() - m.wxMs > 60L * 60000L) m.pressSeeded = false;   // after a gap (the screen was off): read the last hours again
        if (!m.pressSeeded) {                                                  // once after a start: the hourly pressure of the last hours (the trend arrow at once)
            try {
                String hu = String.format(Locale.ENGLISH, "https://api.open-meteo.com/v1/forecast?latitude=%.3f&longitude=%.3f"
                        + "&hourly=pressure_msl&past_hours=4&forecast_hours=1&timezone=GMT", lat, lon);
                if (Parse.pressHistory(get(hu), m, System.currentTimeMillis()) >= 2) m.pressSeeded = true;
            } catch (IOException e) { /* the trend just starts later */ }
        }
        if (!Parse.openMeteo(get(url), m, System.currentTimeMillis(), level)) return false;
        stormProcess(level);
        return true;
    }

    private void stormProcess(int[] level) {
        int max = 0;
        for (int v : level) if (v > max) max = v;
        m.stormSig = level;
        if (!Config.stormOn) { m.stormMode = false; m.stormMax = 0; m.stormZero = 0; return; }
        m.stormMax = max;
        if (max > 0) { m.stormZero = 0; m.stormMode = true; }
        else if (m.stormMode && ++m.stormZero >= Storm.CLEAR_POLLS) { m.stormMode = false; m.stormZero = 0; }
    }

    // ---- VOACAP: returns how many regions were read, or -1 if the server could not be reached at all ----
    private int voacapAll() throws InterruptedException {
        if (Config.vcUrl.isEmpty()) return Config.VC_REGIONS;                // no server set: nothing to do is no error
        long now = System.currentTimeMillis();
        Calendar u = Calendar.getInstance(TimeZone.getTimeZone("UTC"));
        u.setTimeInMillis(now);
        int year = u.get(Calendar.YEAR), month = u.get(Calendar.MONTH) + 1;
        int ssn = m.idxOk ? m.ssn : -1;                                      // sunspot number from hamqsl (-1: the service estimates it)
        int ok = 0, failures = 0;
        boolean reached = false;
        for (int r = 0; r < Config.VC_REGIONS && failures < 2 && running; r++) {
            String url = Config.vcUrl + (Config.vcUrl.indexOf('?') >= 0 ? "&" : "?")
                    + String.format(Locale.ENGLISH, "YEAR=%d&MONTH=%d&RXLAT=%.2f&RXLNG=%.2f&TXLAT=%.3f&TXLNG=%.3f&PATH=0&POW=%d&MODE=%d&TOA=%d",
                            year, month, Config.vcLat[r], Config.vcLon[r], Config.lat, Config.lon,
                            Config.vcPower, Config.MODE_CODE[Config.vcMode], Math.round(Config.vcToa))
                    + (ssn >= 0 ? "&ohb-ssn=" + ssn : "");
            Model.Vc d = null;
            for (int attempt = 0; attempt < 2 && d == null; attempt++) {
                try {
                    d = Parse.voacap(get(url, 25000), System.currentTimeMillis());
                    reached = true;
                } catch (HttpError e) { reached = true; break; }
                catch (IOException e) { break; }
                if (d != null && Parse.allZero(d)) { d = null; Thread.sleep(8000); }   // the service is still computing: one more try
            }
            if (d != null) { m.vcSet(r, d); ok++; failures = 0; } else failures++;
        }
        return reached ? ok : -1;
    }

    /** The server answered, but not with 200. */
    private static final class HttpError extends IOException {
        HttpError(String msg) { super(msg); }
    }

    private static String get(String url) throws IOException { return get(url, 15000); }

    private static String get(String url, int timeoutMs) throws IOException {
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setConnectTimeout(15000);
        c.setReadTimeout(timeoutMs);
        c.setRequestProperty("User-Agent", "SpaceClock-Android");
        try {
            if (c.getResponseCode() != 200) throw new HttpError("HTTP " + c.getResponseCode());
            InputStream in = c.getInputStream();
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buf = new byte[4096];
            int n;
            while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            return out.toString("UTF-8");
        } finally {
            c.disconnect();
        }
    }
}
