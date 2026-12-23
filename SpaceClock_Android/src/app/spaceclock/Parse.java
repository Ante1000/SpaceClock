package app.spaceclock;

import java.util.regex.Matcher;
import java.util.regex.Pattern;

/** Parsers of the two answers (plain Java, no Android classes). */
final class Parse {
    private Parse() {}

    /** Text of the first <tag>...</tag>, trimmed; "" when missing. */
    static String xmlTag(String xml, String tag) {
        int a = xml.indexOf("<" + tag + ">");
        if (a < 0) return "";
        a += tag.length() + 2;
        int b = xml.indexOf("</" + tag + ">", a);
        return b < 0 ? "" : xml.substring(a, b).trim();
    }

    /** hamqsl.com solarxml.php. Returns false when K or SFI is missing / out of range. */
    static boolean hamqsl(String xml, Model m, long nowMs) {
        String sSfi = xmlTag(xml, "solarflux"), sK = xmlTag(xml, "kindex");
        if (sSfi.isEmpty() || sK.isEmpty()) return false;
        int sfi, k;
        try { sfi = (int) Math.round(Double.parseDouble(sSfi)); k = (int) Math.round(Double.parseDouble(sK)); }
        catch (NumberFormatException e) { return false; }
        if (sfi <= 0 || k < 0 || k > 9) return false;
        int ssn = -1; float bz = Float.NaN;
        try { String s = xmlTag(xml, "sunspots"); if (!s.isEmpty()) ssn = (int) Math.round(Double.parseDouble(s)); } catch (NumberFormatException e) { }
        try { String s = xmlTag(xml, "magneticfield"); if (!s.isEmpty()) bz = Float.parseFloat(s); } catch (NumberFormatException e) { }
        m.k = k; m.sfi = sfi; m.ssn = ssn; m.bz = bz;
        m.xray = xmlTag(xml, "xray");
        m.alerts = alerts(xml, Config.esNA);
        m.idxMs = nowMs; m.idxOk = true;
        return true;
    }

    /**
     * Alerts from hamqsl.com: E-skip (Europe: the E-Skip phenomenon reads "EsEU"; North America: the "north_america" one is anything but
     * "Band Closed"), mid / high latitude aurora (vhf-aurora), X-ray class M (flare) and X (blackout).
     */
    static int alerts(String xml, boolean esNA) {
        int flags = 0;
        int a = xml.indexOf("<calculatedvhfconditions>");
        if (a >= 0) {
            int b = xml.indexOf("</calculatedvhfconditions>", a);
            if (b < 0) b = xml.length();
            int p = a;
            while (true) {
                p = xml.indexOf("<phenomenon", p);
                if (p < 0 || p >= b) break;
                int tagEnd = xml.indexOf('>', p);
                if (tagEnd < 0 || tagEnd >= b) break;
                int close = xml.indexOf("</phenomenon>", tagEnd);
                if (close < 0 || close > b) break;
                String head = xml.substring(p, tagEnd);
                String v = xml.substring(tagEnd + 1, close).trim().toLowerCase();
                if (head.contains("E-Skip")) {
                    if (!esNA) { if (v.contains("eseu")) flags |= Model.ALERT_ES; }
                    else if (head.contains("north_america") && v.length() > 0 && !v.contains("closed")) flags |= Model.ALERT_ES;
                }
                if (head.contains("vhf-aurora")) {
                    if (v.contains("mid lat aur")) flags |= Model.ALERT_AU;
                    else if (v.contains("high lat aur") || v.contains("hi lat aur")) flags |= Model.ALERT_AUH;
                }
                p = close + 13;
            }
        }
        String x = xmlTag(xml, "xray");
        if (x.length() > 0) {
            char c = x.charAt(0);
            if (c == 'M' || c == 'm') flags |= Model.ALERT_XR;
            else if (c == 'X' || c == 'x') flags |= Model.ALERT_XX;
        }
        return flags;
    }

    // ---- KC2G stations.json ----
    private static final long FALLBACK_NEWER_SEC = 20L * 60L;      // the backup station is preferred only if its data are more than 20 min newer
    private static final long FOE_BORROW_MAX_SEC = 60L * 60L;      // backup without foE: use the primary's foE if not older than 60 min

    /** The number after a (quoted) JSON key; NaN when the key is missing or the value is not a number (e.g. null). */
    static float jsonNum(String s, String key) {
        int k = s.indexOf("\"" + key + "\"");
        if (k < 0) return Float.NaN;
        int p = k + key.length() + 2;
        while (p < s.length() && (s.charAt(p) == ' ' || s.charAt(p) == ':' || s.charAt(p) == '"')) p++;
        if (p >= s.length()) return Float.NaN;
        char c = s.charAt(p);
        if (!(Character.isDigit(c) || c == '-' || c == '.')) return Float.NaN;
        int e = p;
        while (e < s.length() && "0123456789+-.eE".indexOf(s.charAt(e)) >= 0) e++;
        try { return Float.parseFloat(s.substring(p, e)); } catch (NumberFormatException ex) { return Float.NaN; }
    }

    /** The JSON record (one array element) around a station code; null when the code is not in the file. */
    static String record(String json, String code) {
        int idx = json.indexOf(code);
        if (idx < 0) return null;
        int a = json.indexOf("}, {", idx), b = json.indexOf("},{", idx);
        int end = a < 0 ? b : (b < 0 ? a : Math.min(a, b));
        if (end < 0 || end - idx > 1200) end = Math.min(json.length(), idx + 1200);
        int sa = json.lastIndexOf("}, {", idx), sb = json.lastIndexOf("},{", idx);
        sa = sa >= 0 ? sa + 3 : -1;
        sb = sb >= 0 ? sb + 2 : -1;
        int start = Math.max(sa, sb);
        if (start < 0 || idx - start > 500) start = Math.max(0, idx - 300);
        return json.substring(start, end);
    }

    private static long daysFromCivil(int y, int m, int d) {
        y -= (m <= 2) ? 1 : 0;
        long era = (y >= 0 ? y : y - 399) / 400;
        long yoe = y - era * 400;
        long doy = (153L * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
        long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
        return era * 146097L + doe - 719468L;
    }

    private static final Pattern TIME = Pattern.compile("\"time\"\\s*:\\s*\"(\\d+)-(\\d+)-(\\d+)T(\\d+):(\\d+):(\\d+)\"");

    /** Age of a record (its "time", UTC) in seconds; -1 when unknown. */
    static long ageSec(String rec, long nowMs) {
        Matcher mt = TIME.matcher(rec);
        if (!mt.find()) return -1;
        long obs = daysFromCivil(Integer.parseInt(mt.group(1)), Integer.parseInt(mt.group(2)), Integer.parseInt(mt.group(3))) * 86400L
                + Integer.parseInt(mt.group(4)) * 3600L + Integer.parseInt(mt.group(5)) * 60L + Integer.parseInt(mt.group(6));
        long age = nowMs / 1000L - obs;
        return age < 0 ? 0 : age;
    }

    /**
     * MUF(3000), foF2 and foE of ONE station: the primary one if it has a fresh MUF, otherwise the backup one; when both are fresh the
     * backup is used only if its observation is more than 20 min newer. A backup without foE borrows the primary's foE (not older than 1 h).
     */
    static boolean stations(String json, String primary, String backup, Model m, long nowMs) {
        String[] rec = { record(json, primary), record(json, backup) };
        String sel = null;
        int used = -1;
        long ageSel = -1;
        for (int i = 0; i < 2; i++) {
            if (rec[i] == null) continue;
            float mu = jsonNum(rec[i], "mufd");
            if (Float.isNaN(mu) || mu <= 0.5f) continue;
            long age = ageSec(rec[i], nowMs);
            if (age >= 0 && age > Model.IONO_STALE_MS / 1000L) continue;
            boolean fresher = sel != null && age >= 0 && ageSel >= 0 && age < ageSel - FALLBACK_NEWER_SEC;
            if (sel == null || fresher) { sel = rec[i]; used = i; ageSel = age; }
        }
        if (sel == null) return false;
        float mufd = jsonNum(sel, "mufd"), lat = jsonNum(sel, "latitude"), lon = jsonNum(sel, "longitude");
        float fof2 = jsonNum(sel, "fof2"), foe = jsonNum(sel, "foe");
        if (!(fof2 > 0.5f)) fof2 = Float.NaN;
        if (!(foe > 0.0f)) foe = Float.NaN;
        if (used == 1 && Float.isNaN(foe) && rec[0] != null) {
            float foeP = jsonNum(rec[0], "foe");
            long ageP = ageSec(rec[0], nowMs);
            if (foeP > 0.0f && ageP >= 0 && ageP <= FOE_BORROW_MAX_SEC) foe = foeP;
        }
        m.mufd = mufd; m.fof2 = fof2; m.foe = foe; m.stLat = lat; m.stLon = lon;
        m.backupStation = used == 1;
        m.ionoMs = nowMs - (ageSel > 0 ? ageSel * 1000L : 0L);     // the age counts from the observation
        m.ionoOk = true;
        return true;
    }

    private static final Pattern NUM = Pattern.compile("\"%s\"\\s*:\\s*(-?[0-9]+(?:\\.[0-9]+)?|null)");

    private static float jsonNumber(String obj, String key) {
        Matcher mt = Pattern.compile(String.format(NUM.pattern(), key)).matcher(obj);
        if (!mt.find() || mt.group(1).equals("null")) return Float.NaN;
        return Float.parseFloat(mt.group(1));
    }

    /** Open-Meteo "current" block with temperature_2m, pressure_msl and weather_code. */
    /**
     * Open-Meteo answer for the 5 points C, N, E, S, W (an array of objects, each with a "current" part).
     * Weather (temperature, sea-level pressure, WMO code) comes from the centre point; the storm levels of all 5 go to level[].
     */
    static boolean openMeteo(String json, Model m, long nowMs, int[] level) {
        int found = 0, pos = 0;
        while (found < 5) {
            int k = json.indexOf("\"current\":", pos);
            if (k < 0) break;
            int open = json.indexOf('{', k), close = open >= 0 ? json.indexOf('}', open) : -1;
            if (open < 0 || close < 0) break;
            String cur = json.substring(open, close + 1);
            pos = close + 1;
            float w = jsonNumber(cur, "weather_code"), cape = jsonNumber(cur, "cape"), li = jsonNumber(cur, "lifted_index");
            if (found == 0) {
                float t = jsonNumber(cur, "temperature_2m"), p = jsonNumber(cur, "pressure_msl");
                if (Float.isNaN(t) && Float.isNaN(p) && Float.isNaN(w)) return false;
                m.wxTemp = t;
                m.wxWmo = Float.isNaN(w) ? -1 : Math.round(w);
                m.wxMs = nowMs;
                m.wxHave = true;
                if (!Float.isNaN(p)) { m.wxPress = Math.round(p); m.pressureAdd(nowMs, m.wxPress); } else m.wxPress = 0;
            }
            level[found++] = Storm.level(Float.isNaN(w) ? 0 : Math.round(w), Float.isNaN(cape) ? 0f : cape, Float.isNaN(li) ? 0f : li);
        }
        return found == 5;
    }

    /** Open-Meteo hourly answer (timezone=GMT): the sea-level pressure of the last hours goes into the pressure history. Returns the number of samples. */
    static int pressHistory(String json, Model m, long nowMs) {
        int h = json.indexOf("\"hourly\":");                                    // not "hourly_units"
        if (h < 0) return 0;
        int kt = json.indexOf("\"time\":[", h), kp = json.indexOf("\"pressure_msl\":[", h);
        if (kt < 0 || kp < 0) return 0;
        int et = json.indexOf(']', kt), ep = json.indexOf(']', kp);
        if (et < 0 || ep < 0) return 0;
        String[] ts = json.substring(kt + 8, et).replace("\"", "").split(",");
        String[] ps = json.substring(kp + 16, ep).split(",");
        java.text.SimpleDateFormat f = new java.text.SimpleDateFormat("yyyy-MM-dd'T'HH:mm", java.util.Locale.ENGLISH);
        f.setTimeZone(java.util.TimeZone.getTimeZone("UTC"));
        int n = 0;
        for (int i = 0; i < ts.length && i < ps.length; i++) {
            try {
                long t = f.parse(ts[i].trim()).getTime();
                float p = Float.parseFloat(ps[i].trim());
                if (t <= nowMs) { m.pressureAdd(t, Math.round(p)); n++; }
            } catch (Exception e) { /* null / bad entry: skipped */ }
        }
        return n;
    }

    /** VOACAP answer (HamClock protocol): line 0 = 9 values of UTC hour 0, line 1 = echo, then "<hour> v,v,...,v". False unless all 24 hours came. */
    static Model.Vc voacap(String body, long nowMs) {
        Model.Vc d = new Model.Vc();
        boolean[] have = new boolean[24];
        int lineNo = 0;
        for (String raw : body.split("\n")) {
            String line = raw.trim();
            if (line.isEmpty()) continue;
            int hour = -1;
            String q = line;
            if (lineNo == 0) hour = 0;                    // the first line: hour 0 without a prefix
            else {
                int sp = line.indexOf(' ');
                if (sp > 0) {
                    try { int h = Integer.parseInt(line.substring(0, sp)); if (h >= 0 && h <= 23) { hour = h; q = line.substring(sp + 1); } }
                    catch (NumberFormatException e) { /* the echo line "100W,CW,..." is skipped */ }
                }
            }
            lineNo++;
            if (hour < 0) continue;
            String[] f = q.trim().split(",");
            if (f.length < 9) continue;
            int[] v = new int[9];
            boolean ok = true;
            for (int i = 0; i < 9 && ok; i++) {
                try { int pct = (int) (Double.parseDouble(f[i].trim()) * 100.0 + 0.5); v[i] = pct < 0 ? 0 : pct > 100 ? 100 : pct; }
                catch (NumberFormatException e) { ok = false; }
            }
            if (!ok) continue;
            d.rel[hour] = v;
            have[hour] = true;
        }
        for (int h = 0; h < 24; h++) if (!have[h]) return null;
        d.ms = nowMs;
        return d;
    }

    static boolean allZero(Model.Vc d) {
        for (int h = 0; h < 24; h++) for (int b = 0; b < 9; b++) if (d.rel[h][b] != 0) return false;
        return true;
    }

    static String wmoText(int c) {
        if (c < 0) return "";
        if (c == 0) return "Clear";
        if (c == 1) return "Fair";
        if (c == 2) return "P. cloudy";
        if (c == 3) return "Cloudy";
        if (c == 45 || c == 48) return "Fog";
        if (c >= 51 && c <= 57) return "Drizzle";
        if (c >= 61 && c <= 67) return "Rain";
        if ((c >= 71 && c <= 77) || c == 85 || c == 86) return "Snowy";
        if (c >= 80 && c <= 82) return "Showers";
        if (c >= 95) return "Storm";
        return "";
    }
}
