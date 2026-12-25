package app.spaceclock;

import android.content.Context;
import android.content.SharedPreferences;

/** The settings kept in the phone memory (SharedPreferences). Read by the data thread and the renderer, written by the settings screen. */
final class Config {
    static final String DEFAULT_URL = "https://ohb.hamclock.app/ham/HamClock/fetchBandConditions.pl";   // HamClock-compatible band conditions service
    static final int VC_REGIONS = 6;

    // KC2G ionosondes that were reporting in the stations.json snapshot: code, name
    static final String[][] STATIONS = {
        { "AT138", "Athens, Greece" }, { "BBJ3R", "Bahia Blanca, Argentina" }, { "BVJ03", "Boa Vista, Brazil" },
        { "CGK21", "Campo Grande, Brazil" }, { "CB53N", "Canberra, Australia" }, { "DW41K", "Darwin, Australia" },
        { "DB049", "Dourbes, Belgium" }, { "FF051", "Fairford, England" }, { "GA762", "Gakona, AK, USA" },
        { "GM037", "Gibilmanna, Italy" }, { "GR13L", "Grahamstown, South Africa" }, { "GU513", "Guam, USA" },
        { "HE13N", "Hermanus, South Africa" }, { "HO54K", "Hobart, Australia" }, { "IF843", "Idaho Natl Lab, ID, USA" },
        { "JR055", "Juliusruh, Germany" }, { "MHJ45", "Millstone Hill, MA, USA" }, { "NI135", "Nicosia, Cyprus" },
        { "ND61R", "Niue Island" }, { "PF765", "Poker Flat, AK, USA" }, { "PQ052", "Pruhonice, Czech Republic" },
        { "RM041", "Rome, Italy" }, { "RO041", "Rome, Italy (RO041)" }, { "EB040", "Roquetes, Spain" },
        { "SAA0K", "Sao Luis, Brazil" }, { "SO148", "Sopron, Hungary" }, { "TV51R", "Townsville, Australia" },
        { "TR169", "Tromso, Norway" }, { "TUJ2O", "Tucuman, Argentina" }, { "MZ152", "Warsaw, Poland" } };
    static final String[] MODE_NAME = { "CW", "SSB", "AM", "RTTY", "FT8", "FT4", "WSPR" };
    static final int[] MODE_CODE = { 19, 38, 49, 22, 13, 17, 3 };           // the MODE parameter of the service

    // positions of the ionosondes above (degrees, east positive), in the same order
    static final double[][] STATION_POS = { { 38.00, 23.50 }, { -38.70, -62.30 }, { 2.80, -60.70 }, { -20.50, -55.00 }, { -35.32, 149.00 }, { -12.45, 130.95 }, { 50.10, 4.60 }, { 51.70, -1.50 }, { 62.38, -145.00 }, { 37.90, 14.00 }, { -33.30, 26.50 }, { 13.62, 144.86 }, { -34.42, 19.22 }, { -42.92, 147.32 }, { 43.81, -112.68 }, { 54.60, 13.40 }, { 42.60, -71.50 }, { 35.03, 33.16 }, { -19.07, -169.93 }, { 65.13, -147.45 }, { 50.00, 14.60 }, { 41.80, 12.50 }, { 41.80, 12.50 }, { 40.80, 0.50 }, { -2.60, -44.20 }, { 47.63, 16.72 }, { -19.63, 146.85 }, { 69.60, 19.20 }, { -26.90, -65.40 }, { 52.20, 21.10 } };

    // QTH (decimal degrees, 3 decimals are enough); posSet is false until the user has entered the position
    static volatile double lat = 50.04, lon = 19.95;
    static volatile boolean posSet = false;
    static volatile String stPrimary = "", stBackup = "";       // no ionosonde until the user chooses one
    static volatile boolean esNA = false;      // E sporadic alert: Europe (false) or North America (true)
    static volatile boolean stormOn = true;    // storm alert
    // VOACAP: server, power, emission, minimum take-off angle and the 6 targets of the chart
    static volatile String vcUrl = DEFAULT_URL;
    static volatile int vcPower = 100, vcMode = 0;
    static volatile float vcToa = 3.0f;
    static final String[] vcAbbr = { "NAE", "NAW", "JA", "SA", "OC", "ZA" };
    static final String[] vcName = { "New York", "Los Angeles", "Tokyo", "Sao Paulo", "Sydney", "Cape Town" };
    static final float[] vcLat = { 40.71f, 34.05f, 35.69f, -23.55f, -33.87f, -33.93f };
    static final float[] vcLon = { -74.01f, -118.24f, 139.69f, -46.63f, 151.21f, 18.42f };
    // active hours (local time): data are downloaded only inside the window; outside it the screen can be blanked (a tap wakes it for 30 s)
    static volatile int onHour = 7, offHour = 1;
    static volatile boolean nightBlank = true;
    static volatile boolean bottomCombined = false;   // bottom field: one combined page (beacon + maxim) instead of two pages (long press on its middle)
    static volatile boolean showSec = true;    // both digital clocks: HH:MM:SS or HH:MM (long press on the minutes / seconds)
    static volatile int statMode = 0;          // indices row (long press): 0 all, 1 without SN, 2 without B, 3 without SN and B
    static volatile boolean dateUS = false;    // the date order: MM/DD/YYYY (US) or DD.MM.YYYY: taken from the phone's system settings (readSystem)
    static volatile boolean h12 = false;       // 12-hour clock with AM / PM: taken from the phone's system settings (readSystem)
    private static long sysMs = 0;

    /** A class switch: older versions stored a boolean, now 0 / 1 / 2 (off / on / blink). */
    private static int cls(android.content.SharedPreferences p, String key, int def) {
        Object o = p.getAll().get(key);
        if (o instanceof Boolean) return ((Boolean) o) ? 1 : 0;
        if (o instanceof Integer) return Math.max(0, Math.min(2, (Integer) o));
        return def;
    }

    /** Date order and 12 / 24 hour clock follow the phone's system settings (read at most every 2 s). */
    static void readSystem(Context ctx) {
        long now = System.currentTimeMillis();
        if (now - sysMs < 2000) return;
        sysMs = now;
        try {
            h12 = !android.text.format.DateFormat.is24HourFormat(ctx);
            char[] o = android.text.format.DateFormat.getDateFormatOrder(ctx);        // e.g. {'M','d','y'} for the US order
            dateUS = o != null && o.length > 0 && (o[0] == 'M' || o[0] == 'L');
        } catch (RuntimeException e) { /* keep the previous values */ }
    }
    static volatile boolean useF = false;      // temperature in Fahrenheit (long press on the date + weather)
    static volatile boolean tzCustom = false;  // false = the time zone of the phone, true = an own fixed offset
    static volatile int tzOffsetMin = 60;      // the own offset from UTC in minutes
    static volatile int brightness = 0;        // app screen brightness 5..100 %, 0 = the system setting
    static final long WAKE_MS = 30000L;
    /** true: the (still empty) DX spots page joins the loop of the bottom field pages (Settings; needs a permanent internet connection). */
    static volatile boolean dxcOn = false;
    // DX cluster (telnet): host, port, the callsign used to log in, poll period [s], max spot age [min], bands (bit i: <160 160 80 60 40 30 20 17 15 12 10 6 4 2 1.25 m, 70 cm, 33 cm+), modes (bit 0 CW, 1 SSB, 2 digital)
    static volatile String dxHost = "dxc.ve7cc.net", dxCall = "", dxFlt = "";   // dxFlt: only these callsigns (prefixes / patterns with * ?), "" = all
    static volatile int dxPort = 23, dxInt = 120, dxAge = 60, dxHist = 20, dxBands = 0x40, dxModes = 7;
    static final String[] DX_BAND = { "<160 m", "160 m", "80 m", "60 m", "40 m", "30 m", "20 m", "17 m", "15 m", "12 m", "10 m", "6 m", "4 m", "2 m", "1.25 m", "70 cm", "33 cm+" };
    static final String[] DX_MODE = { "CW", "SSB", "Digital" };
    static final String[] DX_SUB = { "All digital modes", "FT4", "FT8", "RTTY", "MFSK", "SSTV", "HELL", "PSK", "WSPR", "Other" };   // digital submodes (bit 0 = all: no filtering)
    static volatile int dxSub = 1;
    static volatile int dxShA = 1, dxShE = 1, dxShS = 1, dxShU = 1, dxShD = 1, dxShL = 1;   // 0 = off, 1 = on, 2 = on and the callsign blinks
    static volatile boolean dxRus = false;   // the classes of the DX spots that are listed (IOTA etc., expeditions, special, unusual, other DX, other local)

    /** True when the local hour of the time ms lies inside the active window (the window may wrap over midnight; on == off: always). */
    static boolean inWindow(long ms) {
        int h = hourOf(ms);
        int on = onHour, off = offHour;
        if (on == off) return true;
        return on < off ? (h >= on && h < off) : (h >= on || h < off);
    }

    /** The zone of the local time: the phone's own or the fixed offset chosen in the settings. */
    static java.util.TimeZone zone() {
        return tzCustom ? new java.util.SimpleTimeZone(tzOffsetMin * 60000, "OWN") : java.util.TimeZone.getDefault();
    }

    private static int hourOf(long ms) {
        java.util.Calendar c = java.util.Calendar.getInstance(zone());
        c.setTimeInMillis(ms);
        return c.get(java.util.Calendar.HOUR_OF_DAY);
    }

    /** The screen is blank now: outside the active hours, blanking is on and nobody has touched the screen for 30 s. */
    static boolean blank(Model m, long now) { return nightBlank && !inWindow(now) && now >= m.wakeUntilMs; }

    /** Increases with every save: the data thread then starts everything again with the new settings. */
    static volatile int version = 0;

    private static final String FILE = "spaceclock";

    static synchronized void load(Context ctx) {
        SharedPreferences p = ctx.getSharedPreferences(FILE, Context.MODE_PRIVATE);
        lat = p.getFloat("lat", (float) lat);
        lon = p.getFloat("lon", (float) lon);
        posSet = p.getBoolean("posSet", p.contains("lat"));
        showSec = p.getBoolean("showSec", showSec);
        statMode = p.getInt("statMode", statMode) & 3;
        useF = p.getBoolean("useF", useF);
        bottomCombined = p.getBoolean("btmComb", bottomCombined);
        tzCustom = p.getBoolean("tzCustom", tzCustom);
        tzOffsetMin = p.getInt("tzOff", tzOffsetMin);
        stPrimary = p.getString("st1", stPrimary);
        stBackup = p.getString("st2", stBackup);
        esNA = p.getBoolean("esNA", esNA);
        stormOn = p.getBoolean("stormOn", stormOn);
        dxcOn = p.getBoolean("dxcOn", dxcOn);
        dxHost = p.getString("dxHost", dxHost);
        dxCall = p.getString("dxCall", dxCall);
        dxFlt = p.getString("dxFlt", dxFlt);
        dxPort = p.getInt("dxPort", dxPort);
        dxInt = p.getInt("dxInt", dxInt);
        dxAge = p.getInt("dxAge", dxAge);
        dxHist = Math.max(1, Math.min(40, p.getInt("dxHist", dxHist)));
        dxBands = p.getInt("dxBnd2", dxBands);
        dxModes = p.getInt("dxModes", dxModes);
        dxSub = p.getInt("dxSub", dxSub) & 0x7FF;   // (the migration below leaves 10 bits)
        if (p.getInt("dxSubV", 0) < 2) {                                               // older order: ... PSK, Other, Unknown, WSPR  ->  now ... PSK, Unknown, WSPR, Other
            int o = dxSub;
            dxSub = (o & 0x7F) | (((o >> 9) & 3) << 7) | (((o >> 8) & 1) << 10);
            p.edit().putInt("dxSub", dxSub).putInt("dxSubV", 2).apply();
        }
        if (p.getInt("dxSubV", 0) < 3) {                                               // "Unknown" has no item any more (shown whenever digital is on)
            int o = dxSub;
            dxSub = (o & 0xFF) | (((o >> 9) & 3) << 8);
            p.edit().putInt("dxSub", dxSub).putInt("dxSubV", 3).apply();
        }
        dxShA = cls(p, "dxShA", dxShA);
        dxShE = cls(p, "dxShE", dxShE);
        dxShS = cls(p, "dxShS", dxShS);
        dxShU = cls(p, "dxShU", dxShU);
        dxShD = cls(p, "dxShD", dxShD);
        dxRus = p.getBoolean("dxRus", false);                          // 1 = hide the common Russian calls R?1 .. R?9
        dxShL = p.contains("dxShL") ? cls(p, "dxShL", 1) : (p.getBoolean("dxNonDx", false) ? 0 : 1);   // the old "exclude non-DX" = local ordinary calls off
        if (dxHost.equals("hamqth.com") && dxPort == 7300) { dxHost = "dxc.ve7cc.net"; dxPort = 23; }   // the former default: the CC cluster is the default now
        onHour = p.getInt("onHour", onHour);
        offHour = p.getInt("offHour", offHour);
        nightBlank = p.getBoolean("nightBlank", nightBlank);
        brightness = p.getInt("brightness", brightness);
        vcUrl = p.getString("vcUrl", vcUrl);
        vcPower = p.getInt("vcPower", vcPower);
        vcMode = p.getInt("vcMode", vcMode);
        vcToa = p.getFloat("vcToa", vcToa);
        for (int i = 0; i < VC_REGIONS; i++) {
            vcAbbr[i] = p.getString("vcA" + i, vcAbbr[i]);
            vcName[i] = p.getString("vcN" + i, vcName[i]);
            vcLat[i] = p.getFloat("vcLa" + i, vcLat[i]);
            vcLon[i] = p.getFloat("vcLo" + i, vcLon[i]);
        }
    }

    static synchronized void save(Context ctx) {
        SharedPreferences.Editor e = ctx.getSharedPreferences(FILE, Context.MODE_PRIVATE).edit();
        e.putFloat("lat", (float) lat).putFloat("lon", (float) lon).putBoolean("posSet", posSet).putBoolean("tzCustom", tzCustom).putInt("tzOff", tzOffsetMin).putString("st1", stPrimary).putString("st2", stBackup);
        e.putBoolean("esNA", esNA).putBoolean("stormOn", stormOn).putBoolean("dxcOn", dxcOn);
        e.putString("dxHost", dxHost).putString("dxCall", dxCall).putString("dxFlt", dxFlt).putInt("dxPort", dxPort).putInt("dxInt", dxInt).putInt("dxAge", dxAge).putInt("dxHist", dxHist).putInt("dxBnd2", dxBands).putInt("dxModes", dxModes).putInt("dxSub", dxSub).putInt("dxShA", dxShA).putInt("dxShE", dxShE).putInt("dxShS", dxShS).putInt("dxShU", dxShU).putInt("dxShD", dxShD).putInt("dxShL", dxShL).putBoolean("dxRus", dxRus);
        e.putInt("onHour", onHour).putInt("offHour", offHour).putBoolean("nightBlank", nightBlank).putInt("brightness", brightness);
        e.putString("vcUrl", vcUrl).putInt("vcPower", vcPower).putInt("vcMode", vcMode).putFloat("vcToa", vcToa);
        for (int i = 0; i < VC_REGIONS; i++)
            e.putString("vcA" + i, vcAbbr[i]).putString("vcN" + i, vcName[i]).putFloat("vcLa" + i, vcLat[i]).putFloat("vcLo" + i, vcLon[i]);
        e.apply();
        version++;
    }

    /** Index of the station in STATIONS, -1 when the code is empty or unknown (nothing chosen). */
    static int stationIndex(String code) {
        for (int i = 0; i < STATIONS.length; i++) if (STATIONS[i][0].equals(code)) return i;
        return -1;
    }

    /** The three long-press toggles are stored at once; this does not restart the data thread. */
    static synchronized void saveFlags(Context ctx) {
        ctx.getSharedPreferences(FILE, Context.MODE_PRIVATE).edit().putBoolean("showSec", showSec).putBoolean("useF", useF).putBoolean("btmComb", bottomCombined).putInt("statMode", statMode).apply();
    }

    /** Maidenhead locator (6 characters) of a position. */
    static String locator(double lat, double lon) {
        double a = Math.min(Math.max(lon + 180.0, 0.0), 359.9999), b = Math.min(Math.max(lat + 90.0, 0.0), 179.9999);
        char[] r = new char[6];
        r[0] = (char) ('A' + (int) (a / 20)); r[1] = (char) ('A' + (int) (b / 10));
        r[2] = (char) ('0' + (int) ((a % 20) / 2)); r[3] = (char) ('0' + (int) (b % 10));
        r[4] = (char) ('a' + (int) ((a % 2) * 12)); r[5] = (char) ('a' + (int) ((b % 1) * 24));
        return new String(r);
    }

    static double distKm(double la1, double lo1, double la2, double lo2) {
        double p1 = Math.toRadians(la1), p2 = Math.toRadians(la2), dp = p2 - p1, dl = Math.toRadians(lo2 - lo1);
        double h = Math.sin(dp / 2) * Math.sin(dp / 2) + Math.cos(p1) * Math.cos(p2) * Math.sin(dl / 2) * Math.sin(dl / 2);
        return 12742.0 * Math.asin(Math.min(1.0, Math.sqrt(h)));
    }

    /** The two ionosondes nearest to a position (two different places: RM041 and RO041 are both Rome). */
    static int[] nearest(double lat, double lon) {
        int[] r = { -1, -1 };
        boolean[] used = new boolean[STATIONS.length];
        for (int k = 0; k < 2; k++) {
            int best = -1;
            double bd = 1e12;
            for (int i = 0; i < STATIONS.length; i++) {
                if (used[i]) continue;
                double d = distKm(lat, lon, STATION_POS[i][0], STATION_POS[i][1]);
                if (d < bd) { bd = d; best = i; }
            }
            r[k] = best;
            if (best >= 0)
                for (int i = 0; i < STATIONS.length; i++)
                    if (STATION_POS[i][0] == STATION_POS[best][0] && STATION_POS[i][1] == STATION_POS[best][1]) used[i] = true;
        }
        return r;
    }
}
