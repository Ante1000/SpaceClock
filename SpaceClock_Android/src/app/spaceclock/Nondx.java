package app.spaceclock;

import android.content.res.AssetManager;
import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.util.ArrayList;
import java.util.Locale;

/** The non-DX spot filter: the prefix lists are in assets/nondx_stations.txt (the same lists as nondx_stations.h of the Freenove version). */
final class Nondx {
    private static String[] g1 = new String[0], g2 = new String[0], exc = new String[0], unu = new String[0], zeroOk = new String[0], spec = new String[0];
    private static int g1Bands = 0, g2Bands = 0;                 // bit i = the band with the index i of the DX list (1 = 160 m ... 10 = 10 m)

    private Nondx() { }

    /** Reads nondx_stations.txt: "Excluded on Bands:" + "Prefixes:" (twice: group 1 and 2), "Exceptions:", "Unusual prefixes:". */
    static void load(AssetManager am) {
        try { parse(am.open("nondx_stations.txt")); } catch (Exception e) { /* no file: nothing is excluded */ }
    }

    static void parse(java.io.InputStream in) {
        final int[] bandNo = { 0, 160, 80, 60, 40, 30, 20, 17, 15, 12, 10 };
        ArrayList<String> cur = null, a1 = new ArrayList<>(), a2 = new ArrayList<>(), ae = new ArrayList<>(), au = new ArrayList<>(), az = new ArrayList<>(), as = new ArrayList<>();
        int group = 0, mask = 0;
        try {
            BufferedReader r = new BufferedReader(new InputStreamReader(in, "UTF-8"));
            String line;
            while ((line = r.readLine()) != null) {
                int c = line.indexOf("//");
                if (c >= 0) line = line.substring(0, c);
                line = line.trim();
                if (line.isEmpty()) continue;
                String rest = line;
                if (line.startsWith("Excluded on Bands:")) {
                    group++;
                    mask = 0;
                    for (String t : line.substring(18).replaceAll("\\(.*\\)", "").split("[,\\s]+")) {
                        if (t.isEmpty()) continue;
                        for (int i = 1; i < bandNo.length; i++) if (String.valueOf(bandNo[i]).equals(t)) mask |= 1 << i;
                    }
                    if (group == 1) g1Bands = mask; else g2Bands = mask;
                    cur = null;
                    continue;
                } else if (line.startsWith("Prefixes:")) { cur = group == 1 ? a1 : a2; rest = line.substring(9); }
                else if (line.startsWith("Exceptions:")) { cur = ae; rest = line.substring(11); }
                else if (line.startsWith("Special prefixes:")) { cur = as; rest = line.substring(17); }
                else if (line.startsWith("Unusual prefixes:")) { cur = au; rest = line.substring(17); }
                else if (line.startsWith("Ordinary area 0:")) { cur = az; rest = line.substring(16); }
                if (cur == null) continue;
                for (String t : rest.split("[,\\s]+")) if (!t.isEmpty()) cur.add(t.toUpperCase(Locale.ENGLISH));
            }
            r.close();
        } catch (Exception e) { /* no file: nothing is excluded */ }
        g1 = a1.toArray(new String[0]); g2 = a2.toArray(new String[0]); exc = ae.toArray(new String[0]); unu = au.toArray(new String[0]); zeroOk = az.toArray(new String[0]); spec = as.toArray(new String[0]);
    }

    /** An item matches as a complete prefix: the call starts with it and the item ends with a digit, or the call ends there, or a digit follows (F matches F5ABC, not FR5ABC). '?' = any one letter. */
    private static boolean tok(String t, String call) {
        if (call.length() < t.length()) return false;
        for (int i = 0; i < t.length(); i++) {
            char a = t.charAt(i), c = call.charAt(i);
            if (a == '?') { if (!Character.isLetter(c)) return false; } else if (a != c) return false;
        }
        return Character.isDigit(t.charAt(t.length() - 1)) || call.length() == t.length() || Character.isDigit(call.charAt(t.length()));
    }

    private static boolean any(String[] list, String call) {
        for (String t : list) if (tok(t, call)) return true;
        return false;
    }

    /** op = the part that gives the place of operation, base = the callsign itself. /P /M /QRP are ignored, /A = Mount Athos, /MM /AM /LH /LGT mark an unusual station. */
    private static final class Call { String op, base; boolean mark, athos; }

    private static Call split(String src) {
        Call c = new Call();
        String s = src.toUpperCase(Locale.ENGLISH);
        ArrayList<String> keep = new ArrayList<>();
        String[] parts = s.split("/");
        for (int i = 0; i < parts.length; i++) {
            String p = parts[i];
            if (p.isEmpty() || p.equals("P") || p.equals("M") || p.equals("QRP")) continue;
            if (p.equals("A") && i > 0) { c.athos = true; continue; }
            if (p.equals("MM") || p.equals("AM") || p.equals("LH") || p.equals("LGT")) { c.mark = true; continue; }
            if (p.length() == 1 && Character.isDigit(p.charAt(0))) continue;
            keep.add(p);
        }
        if (keep.isEmpty()) { c.op = c.base = s; return c; }
        String b = keep.get(0), o = keep.get(0);
        for (String p : keep) { if (p.length() > b.length()) b = p; if (p.length() < o.length()) o = p; }
        c.base = b; c.op = o;
        return c;
    }

    private static boolean exception(Call c, String item) {
        int sl = item.indexOf('/');
        if (sl < 0) return tok(item, c.op);
        return item.endsWith("/A") && c.athos && tok(item.substring(0, sl), c.base);       // SV/A: Mount Athos
    }

    /** A call that looks like a special event station: a special prefix, a long call, a long suffix (4 and more letters), more than one digit after the prefix,
     *  the area digit 0 (except the ordinary 0 areas), or the comment says special event / expedition. */
    private static boolean special(Call c, int flags, boolean local) {
        if ((flags & 1) != 0) return true;
        String b = c.base;
        int len = b.length(), suf = 0;
        while (suf < len && Character.isLetter(b.charAt(len - 1 - suf))) suf++;
        if (suf == 0 || suf == len) return false;                    // no letters at the end / no digit at all: not recognised here
        if (suf >= 4 || len > 6) return true;                         // a suffix of four and more letters, or more than 6 characters
        int i0 = 0;                                                   // more than one digit after the letters of the prefix (SP100A, DL10AB)
        while (i0 < len && !Character.isDigit(b.charAt(i0))) i0++;
        int d0 = 0;
        while (i0 + d0 < len && Character.isDigit(b.charAt(i0 + d0))) d0++;
        if (i0 >= 2 && d0 >= 2) return true;
        int pre = len - suf - 1;                                      // the characters before the area digit
        if (local && pre >= 1 && b.charAt(len - suf - 1) == '0') {             // the area digit 0: special event calls (DL0, SP0 ...) except the ordinary 0 areas
            for (String z : zeroOk) if (z.length() == pre && b.startsWith(z)) return false;
            return true;
        }
        return any(spec, b);                                          // prefixes used for special events
    }

    /** Other unusual calls (not a special event): /MM /AM /LH /LGT, a suffix of one letter, no letters at the end / no digit at all, no prefix. */
    private static boolean odd(Call c, boolean local) {
        if (c.mark) return true;
        String b = c.base;
        if (any(unu, b)) return true;                                 // rare prefixes
        int len = b.length(), suf = 0;
        while (suf < len && Character.isLetter(b.charAt(len - 1 - suf))) suf++;
        if (suf == 0 || suf == len || (local && suf == 1)) return true;
        int pre = len - suf - 1;
        return pre < 1 || !Character.isDigit(b.charAt(len - suf - 1));
    }

    /** true = the spot is not listed. Every spot has one class (the first that fits): IOTA / SOTA ..., DX expedition, special, unusual, other DX, other local. */
    static boolean hide(Model.Spot s) {
        if ((s.flags & 2) != 0) return !Config.dxShA;
        if ((s.flags & 4) != 0) return !Config.dxShE;
        Call c = split(s.call);
        int bit = 1 << s.band;
        boolean in1 = (g1Bands & bit) != 0, in2 = (g2Bands & bit) != 0;
        boolean local = false;                                        // a call of the local lists, on the listed bands, that is not an exception
        if (in1 || in2) {
            local = (in1 && any(g1, c.op)) || (in2 && any(g2, c.op));
            for (String t : exc) if (local && exception(c, t)) local = false;
        }
        if (special(c, s.flags, local)) return !Config.dxShS;
        if (odd(c, local)) return !Config.dxShU;
        return local ? !Config.dxShL : !Config.dxShD;
    }
}
