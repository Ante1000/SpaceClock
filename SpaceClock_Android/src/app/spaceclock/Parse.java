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
        m.idxMs = nowMs; m.idxOk = true;
        return true;
    }

    private static final Pattern NUM = Pattern.compile("\"%s\"\\s*:\\s*(-?[0-9]+(?:\\.[0-9]+)?|null)");

    private static float jsonNumber(String obj, String key) {
        Matcher mt = Pattern.compile(String.format(NUM.pattern(), key)).matcher(obj);
        if (!mt.find() || mt.group(1).equals("null")) return Float.NaN;
        return Float.parseFloat(mt.group(1));
    }

    /** Open-Meteo "current" block with temperature_2m, pressure_msl and weather_code. */
    static boolean openMeteo(String json, Model m, long nowMs) {
        int k = json.indexOf("\"current\":");
        if (k < 0) return false;
        int open = json.indexOf('{', k), close = open >= 0 ? json.indexOf('}', open) : -1;
        if (open < 0 || close < 0) return false;
        String cur = json.substring(open, close + 1);
        float t = jsonNumber(cur, "temperature_2m"), p = jsonNumber(cur, "pressure_msl"), w = jsonNumber(cur, "weather_code");
        if (Float.isNaN(t) && Float.isNaN(p) && Float.isNaN(w)) return false;
        m.wxTemp = t;
        m.wxWmo = Float.isNaN(w) ? -1 : Math.round(w);
        m.wxMs = nowMs;
        m.wxHave = true;
        if (!Float.isNaN(p)) { m.wxPress = Math.round(p); m.pressureAdd(nowMs, m.wxPress); } else m.wxPress = 0;
        return true;
    }

    /** WMO weather code -> a short word (the same table as the Freenove version). */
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
