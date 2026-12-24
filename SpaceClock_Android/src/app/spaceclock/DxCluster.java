package app.spaceclock;

import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.util.ArrayList;
import java.util.Locale;

/**
 * DX cluster over telnet (only with "DX spots page" ON). Logs in with the callsign from the settings and sends "sh/dx N" every
 * Config.dxInt seconds; the lines of the answer and the spots the cluster sends by itself are both read:
 * "DX de SP1XYZ:  14025.0  DL1ABC  CW 599  1015Z JO90" or (answer of sh/dx) "14025.0  DL1ABC  23-Dec-2026 1015Z  CW <SP1XYZ>".
 */
final class DxCluster {
    private static final int KEEP = 160;                          // the most spots kept (40 pages of 4)
    private static final int SH_MAX = 100;                        // the most spots one sh/dx answer is asked for
    private static final float[] LO = { 100, 1800, 3500, 5250, 7000, 10100, 14000, 18068, 21000, 24890, 28000, 50000, 70000, 144000, 222000, 420000, 902000 };
    private static final float[] HI = { 1799.99f, 2000, 4000, 5450, 7300, 10150, 14350, 18168, 21450, 24990, 29700, 54000, 70500, 148000, 225000, 450000, 1e8f };
    private static final float[] FT8 = { 0, 1840, 3573, 5357, 7074, 10136, 14074, 18100, 21074, 24915, 28074, 50313, 70154, 144174, 0, 432174, 0 };
    private static final float[] FT4 = { 0, 1843, 3575, 5360, 7047.5f, 10140, 14080, 18104, 21140, 24919, 28180, 50318, 0, 144170, 0, 0, 0 };   // FT4 dial frequencies
    private static final float[] CW_TOP = { 1800, 1840, 3600, 5354, 7040, 10130, 14070, 18095, 21070, 24915, 28070, 50100, 70100, 144100, 222100, 432100, 0 };

    private final Model m;
    private volatile boolean running;
    private Thread thread;
    private Socket sock;

    DxCluster(Model m) { this.m = m; }

    synchronized void start() {
        if (running) return;
        running = true;
        thread = new Thread(this::loop, "dxcluster");
        thread.setDaemon(true);
        thread.start();
    }

    synchronized void stop() {
        running = false;
        close();
        if (thread != null) thread.interrupt();
        thread = null;
    }

    private synchronized void close() {
        try { if (sock != null) sock.close(); } catch (Exception e) { /* nothing */ }
        sock = null;
    }

    // ---- parsing ----
    static int bandOf(float k) {
        for (int i = 0; i < LO.length; i++) if (k >= LO[i] && k <= HI[i]) return i;
        return -1;
    }

    /** WSPR: the dial frequency ... the emission (dial + 1.4 kHz) of the usual WSPR channels. */
    static boolean isWspr(float k) {
        final float[][] w = { {1836.2f, 1838.6f}, {3568.2f, 3570.6f}, {3592.2f, 3594.6f}, {5286.8f, 5289.2f}, {5364.3f, 5366.7f}, {7038.2f, 7040.6f}, {10138.3f, 10140.7f},
                              {14095.2f, 14097.6f}, {18104.2f, 18106.6f}, {21094.2f, 21096.6f}, {24924.2f, 24926.6f}, {28124.2f, 28126.6f}, {50292.6f, 50295.0f} };
        for (float[] r : w) if (k >= r[0] && k <= r[1]) return true;
        return false;
    }

    /** 0 = CW, 1 = SSB, 2 = digital: a mode word in the comment, otherwise the place in the band. */
    private static int modeOf(String[] t, int from, float khz, int band, int[] sub) {
        sub[0] = 7;                                                                    // digital submode: 0 FT4, 1 FT8, 2 RTTY, 3 MFSK, 4 SSTV, 5 HELL, 6 PSK, 7 unknown (no mode word: shown as D? with Unknown (or "all") on), 8 WSPR, 9 other (a digital mode not in the list)
        for (int i = from; i < t.length; i++) {
            String w = t[i].toUpperCase(Locale.ENGLISH);
            if (w.equals("CW")) return 0;
            if (w.equals("SSB") || w.equals("USB") || w.equals("LSB") || w.equals("PHONE")) return 1;
            if (w.equals("FT4")) { sub[0] = 0; return 2; }
            if (w.equals("FT8")) { sub[0] = 1; return 2; }
            if (w.equals("RTTY")) { sub[0] = 2; return 2; }
            if (w.startsWith("MFSK") || w.startsWith("OLIVIA") || w.startsWith("CONTESTIA") || w.startsWith("DOMINO") || w.startsWith("THOR")) { sub[0] = 3; return 2; }
            if (w.equals("SSTV")) { sub[0] = 4; return 2; }
            if (w.startsWith("HELL") || w.startsWith("FELD")) { sub[0] = 5; return 2; }
            if (w.startsWith("PSK") || w.startsWith("BPSK") || w.startsWith("QPSK")) { sub[0] = 6; return 2; }
            if (w.equals("WSPR")) { sub[0] = 8; return 2; }
            if (w.equals("FST4") || w.equals("MSK144") || w.equals("DIGI") || w.startsWith("JT") || w.startsWith("JS8") || w.startsWith("Q65")) { sub[0] = 9; return 2; }
        }
        if (isWspr(khz)) { sub[0] = 8; return 2; }                                      // a digital spot without a mode word on a WSPR frequency: WSPR
        // a digital spot without a mode word: FT8 / FT4 by the frequency (the usual dial frequencies, Region 1; the spot may carry the audio offset, 0 ... 3 kHz above the dial)
        float a = FT8[band], b = FT4[band];
        if (a > 0 && b > 0 && Math.abs(a - b) <= 7f) {                                  // 160, 80, 60, 30, 20, 17, 12, 6, 2 m: the two neighbour each other: a threshold between them
            float lo = Math.min(a, b) - 1f, hi = Math.max(a, b) + 3.5f, mid = (a + b) / 2f;
            if (khz >= lo && khz <= hi) { sub[0] = ((khz < mid) == (a < b)) ? 1 : 0; return 2; }
        } else {                                                                        // 40, 15, 10 m, ...: separate segments
            if (a > 0 && khz >= a - 1f && khz <= a + 3.5f) { sub[0] = 1; return 2; }
            if (b > 0 && khz >= b - 1f && khz <= b + 3.5f) { sub[0] = 0; return 2; }
        }
        return khz < CW_TOP[band] ? 0 : 1;
    }

    static Model.Spot parse(String line) {
        String[] t = line.trim().split("\\s+");
        if (t.length < 4) return null;
        int f = 0;
        String by = "";
        if (t[0].equalsIgnoreCase("DX") && t[1].equalsIgnoreCase("de")) {
            by = t[2].replace(":", "");
            f = (!t[2].contains(":") && t[3].equals(":")) ? 4 : 3;
        }
        if (f + 2 >= t.length) return null;
        float khz;
        try { khz = Float.parseFloat(t[f]); } catch (NumberFormatException e) { return null; }
        if (khz < 100f || khz > 1e8f) return null;
        String call = t[f + 1];
        if (call.length() < 3 || call.length() > 12 || !call.matches(".*\\d.*")) return null;
        int ti = -1;
        for (int i = f + 2; i < t.length; i++) if (t[i].matches("\\d{4}[Zz]")) { ti = i; break; }
        if (ti < 0) return null;
        String last = t[t.length - 1];
        if (by.isEmpty() && last.startsWith("<")) by = last.replace("<", "").replace(">", "");
        int band = bandOf(khz);
        if (band < 0) return null;
        Model.Spot s = new Model.Spot();
        s.khz = khz; s.call = call; s.by = by; s.hhmm = Integer.parseInt(t[ti].substring(0, 4)); s.band = band;
        int[] sub = new int[1];
        s.mode = modeOf(t, f + 2, khz, band, sub);
        s.sub = sub[0];
        // the comment of an interesting station: bit 0 = a special event word, bit 1 = an activity programme (IOTA, SOTA, POTA ...), bit 2 = a DX expedition
        String[] spWords = { "EVENT", "SES", "SPECIAL", "ANNIV" };
        String[] actWords = { "IOTA", "COTA", "SOTA", "POTA", "LOTA", "ILLW", "TOTA", "MOTA", "ROTA", "YOTA", "JOTA", "WWFF", "FLORA", "FAUNA", "ACTIVATION" };
        for (int i = f + 2; i < t.length; i++) {
            String w = t[i].toUpperCase(Locale.ENGLISH);
            for (int k = 0; k < spWords.length; k++) {
                int n = spWords[k].length();
                if (w.startsWith(spWords[k]) && (k >= 2 || w.length() == n || !Character.isLetter(w.charAt(n)))) s.flags |= 1;   // the word alone (SES is not SESSION)
            }
            for (String e : new String[] { "DXP", "EXPED", "PILEUP", "SPLIT", "LISTENING" }) if (w.startsWith(e)) s.flags |= 4;   // DXPED, EXPEDITION ...
            if (w.startsWith("UP") && (w.length() == 2 || !Character.isLetter(w.charAt(2)))) s.flags |= 4;                      // UP, UP5, UP+ (not UPDATE)
            for (String k : actWords) if (w.startsWith(k) && (w.length() == k.length() || !Character.isLetter(w.charAt(k.length())))) s.flags |= 2;   // ROTA is not ROTATOR
        }
        return s;
    }

    // ---- telnet ----
    private static int readByte(InputStream in) throws java.io.IOException {
        return in.read();                                              // -1 = end of the stream; a timeout throws SocketTimeoutException
    }

    /** One data byte; the option negotiation (IAC ...) is answered with "I do not do any option" and dropped (-2 = nothing to return). */
    private static int data(InputStream in, OutputStream out) throws java.io.IOException {
        int c = readByte(in);
        if (c != 255) return c;
        int cmd = readByte(in);
        if (cmd == 251 || cmd == 253) { int opt = readByte(in); out.write(new byte[] { (byte) 255, (byte) (cmd == 253 ? 252 : 254), (byte) opt }); out.flush(); }
        else if (cmd == 252 || cmd == 254) readByte(in);
        else if (cmd == 250) { int prev = 0, b; while ((b = readByte(in)) >= 0 && !(prev == 255 && b == 240)) prev = b; }
        return -2;
    }

    private void commit(ArrayList<Model.Spot> pend) {
        synchronized (m.spots) {
            for (int i = pend.size() - 1; i >= 0; i--) {                // the answer is newest first: the oldest goes in first
                Model.Spot n = pend.get(i);
                boolean dup = false;
                for (Model.Spot o : m.spots) if (o.hhmm == n.hhmm && Math.abs(o.khz - n.khz) < 0.05f && o.call.equals(n.call)) { dup = true; break; }
                if (dup) continue;
                m.spots.add(0, n);
                while (m.spots.size() > Math.min(KEEP, Config.dxHist * 4)) m.spots.remove(m.spots.size() - 1);
            }
        }
        pend.clear();
    }

    private void loop() {
        int cfgVersion = Config.version;
        ArrayList<Model.Spot> pend = new ArrayList<>();
        StringBuilder line = new StringBuilder();
        long lastPoll = 0, lastRx = 0;
        try {
            while (running) {
                long now = System.currentTimeMillis();
                if (cfgVersion != Config.version) { cfgVersion = Config.version; close(); }       // the settings were saved: connect again
                if (!Config.dxcOn || Config.blank(m, now)) { close(); m.dxState = 0; Thread.sleep(1000); continue; }
                if (!m.online) { m.dxState = 1; Thread.sleep(2000); continue; }
                if (Config.dxCall.trim().isEmpty()) { m.dxState = 4; Thread.sleep(1000); continue; }
                if (sock == null) {
                    m.dxState = 1;
                    line.setLength(0);
                    pend.clear();
                    try {
                        Socket s = new Socket();
                        s.connect(new InetSocketAddress(Config.dxHost, Config.dxPort), 6000);
                        s.setSoTimeout(300);
                        synchronized (this) { sock = s; }
                        if (!login(s)) throw new java.io.IOException("no login prompt");
                        m.dxState = 2;
                        lastPoll = 0;
                    } catch (java.io.IOException e) {
                        close();
                        m.dxState = 3;
                        for (int i = 0; i < 15 && running && cfgVersion == Config.version; i++) Thread.sleep(1000);   // try again in 15 s
                        continue;
                    }
                }
                Socket s = sock;
                if (s == null) continue;
                try {
                    InputStream in = s.getInputStream();
                    OutputStream out = s.getOutputStream();
                    try {
                        for (int guard = 0; guard < 4000; guard++) {
                            int c = data(in, out);
                            if (c == -1) throw new java.io.IOException("closed");
                            if (c == -2) continue;
                            lastRx = System.currentTimeMillis();
                            if (c == '\n') {
                                Model.Spot sp = parse(line.toString());
                                line.setLength(0);
                                if (sp != null && pend.size() < KEEP) pend.add(sp);
                            } else if (c != '\r' && line.length() < 200) line.append((char) c);
                        }
                    } catch (java.net.SocketTimeoutException e) { /* nothing more to read now */ }
                    if (!pend.isEmpty() && System.currentTimeMillis() - lastRx > 600) commit(pend);   // the answer is complete
                    if (System.currentTimeMillis() - lastPoll >= Config.dxInt * 1000L) {
                        out.write(("sh/dx " + Math.min(SH_MAX, Config.dxHist * 4) + "\r\n").getBytes("US-ASCII"));
                        out.flush();
                        lastPoll = System.currentTimeMillis();
                    }
                } catch (java.io.IOException e) {
                    close();
                    m.dxState = 3;
                    Thread.sleep(5000);
                }
            }
        } catch (InterruptedException e) {
            // stopped
        } finally {
            close();
        }
    }

    private boolean login(Socket s) throws java.io.IOException {
        InputStream in = s.getInputStream();
        OutputStream out = s.getOutputStream();
        StringBuilder acc = new StringBuilder();
        long t0 = System.currentTimeMillis();
        while (System.currentTimeMillis() - t0 < 10000) {
            try {
                int c = data(in, out);
                if (c == -1) return false;
                if (c >= 0) acc.append((char) Character.toLowerCase(c));
            } catch (java.net.SocketTimeoutException e) { /* wait on */ }
            String a = acc.toString();
            if (a.contains("login:") || a.contains("call:") || a.contains("callsign") || a.contains("your call")) {
                out.write((Config.dxCall.trim().toUpperCase(Locale.ENGLISH) + "\r\n").getBytes("US-ASCII"));
                out.flush();
                try { Thread.sleep(1500); } catch (InterruptedException e) { return false; }
                try { while (in.available() > 0) data(in, out); } catch (java.net.SocketTimeoutException e) { /* welcome text read */ }
                return true;
            }
        }
        return false;
    }
}
