package app.spaceclock;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;

/** Downloads the solar indices (hamqsl.com) and the weather (Open-Meteo) in a background thread. */
final class DataService {
    // QTH for the weather: Krakow (decimal degrees). A settings screen comes in a later stage.
    static final double QTH_LAT = 50.04, QTH_LON = 19.95;
    static final String INDICES_URL = "https://www.hamqsl.com/solarxml.php";
    static final String WEATHER_URL = "https://api.open-meteo.com/v1/forecast?latitude=" + QTH_LAT + "&longitude=" + QTH_LON
            + "&current=weather_code,temperature_2m,pressure_msl";
    // KC2G ionosonde network: the nearest station and a backup one (codes as in stations.json; a settings screen comes later)
    static final String IONO_URL = "https://prop.kc2g.com/api/stations.json";
    static final String STATION_PRIMARY = "PQ052";        // Pruhonice, Czech Republic
    static final String STATION_BACKUP = "SO148";         // Sopron, Hungary
    static final long WX_PERIOD_MS = 18L * 60000L;        // weather every 18 minutes (also feeds the pressure trend)
    static final long IONO_PERIOD_MS = 30L * 60000L;      // MUF / foF2 / foE every 30 minutes
    static final long IDX_PERIOD_MS = 60L * 60000L;       // K / SFI / SN / B / X-ray (and the alerts) every hour
    static final long RETRY_MS = 2L * 60000L;             // after a failed attempt
    static final long STATUS_HOLD_MS = 1000L;             // the status text vanishes this long after a session

    private final Model m;
    private volatile boolean running;
    private Thread thread;

    DataService(Model m) { this.m = m; }

    synchronized void start() {
        if (running) return;
        running = true;
        thread = new Thread(this::loop, "data");
        thread.setDaemon(true);
        thread.start();
    }

    synchronized void stop() {
        running = false;
        if (thread != null) thread.interrupt();
        thread = null;
    }

    private void loop() {
        long wxNext = 0, ionoNext = 0, idxNext = 0;
        try {
            while (running) {
                long now = System.currentTimeMillis();
                boolean doWx = now >= wxNext, doIono = now >= ionoNext, doIdx = now >= idxNext;
                if (doWx || doIono || doIdx) {
                    m.netText = "LOADING...";
                    boolean wxFail = false, ionoFail = false, idxFail = false, reached = false;
                    if (doWx) {
                        try { wxFail = !Parse.openMeteo(get(WEATHER_URL), m, System.currentTimeMillis()); reached = true; }
                        catch (HttpError e) { wxFail = true; reached = true; }   // the server answered: the network is fine
                        catch (IOException e) { wxFail = true; }
                        wxNext = System.currentTimeMillis() + (wxFail ? RETRY_MS : WX_PERIOD_MS);
                    }
                    if (doIono) {
                        try { ionoFail = !Parse.stations(get(IONO_URL), STATION_PRIMARY, STATION_BACKUP, m, System.currentTimeMillis()); reached = true; }
                        catch (HttpError e) { ionoFail = true; reached = true; }   // the server answered: the network is fine
                        catch (IOException e) { ionoFail = true; }
                        ionoNext = System.currentTimeMillis() + (ionoFail ? RETRY_MS : IONO_PERIOD_MS);
                    }
                    if (doIdx) {
                        try { idxFail = !Parse.hamqsl(get(INDICES_URL), m, System.currentTimeMillis()); reached = true; }
                        catch (HttpError e) { idxFail = true; reached = true; }   // the server answered: the network is fine
                        catch (IOException e) { idxFail = true; }
                        idxNext = System.currentTimeMillis() + (idxFail ? RETRY_MS : IDX_PERIOD_MS);
                    }
                    if (!reached) m.netText = "WIFI ERROR";             // nothing could be reached: the other errors would be pointless
                    else {
                        StringBuilder sb = new StringBuilder();
                        if (wxFail) sb.append("METEO ERROR");
                        if (ionoFail) { if (sb.length() > 0) sb.append("  "); sb.append("MUF ERROR"); }
                        if (idxFail) { if (sb.length() > 0) sb.append("  "); sb.append("SOLAR DATA ERROR"); }
                        m.netText = sb.length() == 0 ? "LOADING... OK" : sb.toString();
                    }
                    Thread.sleep(STATUS_HOLD_MS);
                    m.netText = "";
                }
                Thread.sleep(10000);
            }
        } catch (InterruptedException e) {
            // stopped
        }
    }

    /** The server answered, but not with 200. */
    private static final class HttpError extends IOException {
        HttpError(String msg) { super(msg); }
    }

    private static String get(String url) throws IOException {
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setConnectTimeout(15000);
        c.setReadTimeout(15000);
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
