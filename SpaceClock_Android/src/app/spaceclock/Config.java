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

    // QTH (decimal degrees, 3 decimals are enough) - default: Krakow
    static volatile double lat = 50.04, lon = 19.95;
    static volatile String call = "";                 // the user's callsign (kept in the settings; it is never sent anywhere)
    static volatile String stPrimary = "PQ052", stBackup = "SO148";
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
    static volatile int brightness = 0;        // app screen brightness 5..100 %, 0 = the system setting
    static final long WAKE_MS = 30000L;

    /** True when the local hour of the time ms lies inside the active window (the window may wrap over midnight; on == off: always). */
    static boolean inWindow(long ms) {
        int h = hourOf(ms);
        int on = onHour, off = offHour;
        if (on == off) return true;
        return on < off ? (h >= on && h < off) : (h >= on || h < off);
    }

    private static int hourOf(long ms) {
        java.util.Calendar c = java.util.Calendar.getInstance();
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
        call = p.getString("call", call);
        stPrimary = p.getString("st1", stPrimary);
        stBackup = p.getString("st2", stBackup);
        esNA = p.getBoolean("esNA", esNA);
        stormOn = p.getBoolean("stormOn", stormOn);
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
        e.putFloat("lat", (float) lat).putFloat("lon", (float) lon).putString("st1", stPrimary).putString("st2", stBackup).putString("call", call);
        e.putBoolean("esNA", esNA).putBoolean("stormOn", stormOn);
        e.putInt("onHour", onHour).putInt("offHour", offHour).putBoolean("nightBlank", nightBlank).putInt("brightness", brightness);
        e.putString("vcUrl", vcUrl).putInt("vcPower", vcPower).putInt("vcMode", vcMode).putFloat("vcToa", vcToa);
        for (int i = 0; i < VC_REGIONS; i++)
            e.putString("vcA" + i, vcAbbr[i]).putString("vcN" + i, vcName[i]).putFloat("vcLa" + i, vcLat[i]).putFloat("vcLo" + i, vcLon[i]);
        e.apply();
        version++;
    }

    static int stationIndex(String code) {
        for (int i = 0; i < STATIONS.length; i++) if (STATIONS[i][0].equals(code)) return i;
        return 0;
    }
}
