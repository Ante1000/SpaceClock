package app.spaceclock;

/** Storm levels from Open-Meteo (points C, N, E, S, W around the QTH) and the warning texts of the Freenove version. */
final class Storm {
    static final char[] DIR = { 'C', 'N', 'E', 'S', 'W' };
    static final int[] ORDER = { 1, 2, 3, 4, 0 };                // N, E, S, W, C
    static final int COL_APPROACH = 0xFFFFD400, COL_STORM = 0xFFFFD400, COL_SEVERE = 0xFFFFFFFF, BAND_SEVERE = 0xFF6E0000;
    static final long TEXT_PERIOD_MS = 10000L, TEXT_SHOW_MS = 4000L;      // the warning: 4 s every 10 s
    static final long POLL_NORMAL_MS = 18L * 60000L, POLL_ACTIVE_MS = 4L * 60000L;
    static final int CLEAR_POLLS = 2;                            // this many all-zero answers in a row end the storm mode

    /** 3 severe (hail, or a thunderstorm with a high CAPE), 2 thunderstorm, 1 strong convection, 0 nothing. */
    static int level(int wmo, float cape, float liftedIndex) {
        if (wmo == 96 || wmo == 99 || (wmo == 95 && cape >= 1500.0f)) return 3;
        if (wmo == 95) return 2;
        if (cape >= 800.0f || liftedIndex <= -3.0f) return 1;
        return 0;
    }

    /** The warning for the levels sig[C,N,E,S,W] (max = the highest one, must be > 0). */
    static String text(int[] sig, int max) {
        int minLevel = max <= 1 ? 1 : 2;
        StringBuilder letters = new StringBuilder();
        boolean hasC = false;
        for (int j = 0; j < 5; j++) {
            int i = ORDER[j];
            if (sig[i] >= minLevel) { letters.append(DIR[i]); if (i == 0) hasC = true; }
        }
        int count = letters.length();
        if (max <= 1) return count <= 2 ? "APR. STORM " + letters + "!" : "APR. STORM !";
        return (count >= 1 && count <= 2 && !hasC) ? "STORM " + letters + "!" : "STORM !";
    }

    /** Colour of the text for the highest level; level 3 is white on a dark red band. */
    static int color(int max) { return max <= 1 ? COL_APPROACH : max == 2 ? COL_STORM : COL_SEVERE; }
}
