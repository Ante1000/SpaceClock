package app.spaceclock;

/** Demo of the warnings (hold the K / SFI / SN / B / X row for 5 s): the five alerts blink twice each, then the storm texts. */
final class Demo {
    static final long PRESS_MS = 5000L, BLINK_MS = 2000L;
    static final long ALERT_MS = 10L * 2L * BLINK_MS, STORM_MS = 10000L;
    static final String[] ALERTS = { "E sporadic !", "MID LAT Aurora", "HI LAT Aurora", "Flare!", "Blackout!" };

    static boolean active(Model m) { return m.demoStartMs != 0; }
    static long time(Model m, long now) { return now - m.demoStartMs; }

    /** The blinking alert of the demo (null: dark phase or not in the alert phase). */
    static String alert(Model m, long now) {
        if (!active(m)) return null;
        long t = time(m, now);
        if (t < 0 || t >= ALERT_MS) return null;
        return ((t / BLINK_MS) % 2 == 0) ? ALERTS[(int) ((t / (2L * BLINK_MS)) % 5)] : null;
    }

    static boolean stormPhase(Model m, long now) {
        if (!active(m)) return false;
        long t = time(m, now);
        return t >= ALERT_MS && t < ALERT_MS + STORM_MS;
    }

    /** Storm text of the demo or null; level[0] = 1 for the yellow text, 3 for the white one on the red band. */
    static String storm(Model m, long now, int[] level) {
        if (!stormPhase(m, now)) return null;
        long tb = time(m, now) - ALERT_MS;
        if (tb < Storm.TEXT_SHOW_MS) { level[0] = 1; return "APR. STORM N!"; }
        if (tb >= 6000L && tb < 6000L + Storm.TEXT_SHOW_MS) { level[0] = 3; return "STORM !"; }
        return null;
    }

    static void update(Model m, long now) {
        if (active(m) && time(m, now) >= ALERT_MS + STORM_MS) m.demoStartMs = 0;
    }
}
