package app.spaceclock;

import android.content.Context;
import android.content.Intent;
import android.graphics.Canvas;
import android.os.Handler;
import android.view.MotionEvent;
import android.view.View;

/** The one view of the app: draws the virtual 320 x 240 screen and turns touches into the gestures of the Freenove version. */
final class SpaceView extends View {
    private static final int LONG_MS = 600;           // long press on the clock: SAN digits <-> normal digits; on the left quarter: *LUF
    private static final int LONG_MID_MS = 800;       // long press in the middle of the top line: hands UTC <-> local (logo page), VOACAP settings (chart page)
    private static final int PAGES = 4;               // 0 = logo, 1 = date + weather, 2 = bands, 3 = VOACAP chart
    private static final long VC_CHART_PERIOD_MS = 15000L;   // a new region in the chart every 15 s
    private static final long ABOUT_MS = 60000L;      // About closes by itself after 60 s

    final Model m;
    final Renderer r;
    final Handler h = new Handler();
    int zone = -1;
    boolean longDone;
    boolean ignoreTouch;                          // the touch that only woke the blank screen
    long downMs;                                  // when the finger touched down
    float downX;                                  // x of the touch in virtual coordinates

    final Runnable tick;
    final Runnable longPress;
    final Runnable statCycle;                     // 0.5 s on the indices row: the row cycles at once
    boolean statsCycled;

    final Runnable redraw = () -> invalidate();
    private static final int LONG_BAR_MS = 800;       // long press on the middle of the bottom field: two pages <-> one combined page
    static final int Z_NONE = 0, Z_PREV = 1, Z_MID = 2, Z_NEXT = 3, Z_STATS = 4, Z_CLOCK = 5, Z_BAR_L = 6, Z_CLOSE = 7, Z_GEAR = 8, Z_ABOUT = 9, Z_BAR_R = 10, Z_BAR_MID = 11, Z_RADIO = 12;

    SpaceView(Context ctx, Model m, Renderer r) {
        super(ctx);
        this.m = m;
        this.r = r;
        // lambdas, not anonymous classes: d8 8.2 fails on the MethodParameters attribute that javac 21 writes for them
        tick = this::onTick;
        statCycle = () -> {
            if (zone == Z_STATS && !Demo.active(m)) { statsCycled = true; Config.statMode = (Config.statMode + 1) & 3; Config.saveFlags(getContext()); invalidate(); }
        };
        longPress = () -> {
            if (zone == Z_CLOCK) {                                                                            // the hours: SAN <-> normal digits; the minutes / seconds: HH:MM:SS <-> HH:MM on both digital clocks
                longDone = true;
                if (downX < r.clockHourEnd) m.useSan = !m.useSan;
                else { Config.showSec = !Config.showSec; Config.saveFlags(getContext()); }
                invalidate();
            }
            else if (zone == Z_PREV) { longDone = true; m.lufAltUntilMs = System.currentTimeMillis() + Model.LUF_ALT_MS; invalidate(); }   // *LUF (without foE) for 3 s
            else if (zone == Z_MID && m.topMode == 0) { longDone = true; m.logoDigital = !m.logoDigital; invalidate(); }   // dial <-> digital clock
            else if (zone == Z_MID && m.topMode == 1) {                                                        // date alone: DD.MM <-> MM/DD (US); date + weather: C <-> F
                longDone = true;
                if (!m.dateOnly) Config.useF = !Config.useF;                  // (the date order follows the phone's system settings)
                Config.saveFlags(getContext());
                invalidate();
            }
            else if (zone == Z_MID && m.topMode == 2) { longDone = true; m.aboutOpen = true; m.aboutEgg = true; m.aboutMs = System.currentTimeMillis(); invalidate(); }   // the bands page: the picture
            else if (zone == Z_MID && m.topMode == 3) { longDone = true; openSettings(1); }                  // VOACAP settings
            else if (zone == Z_BAR_R && Config.dxcOn && m.bottomPage == 2) {                                   // 2 s: erase the spots and the history
                longDone = true;
                synchronized (m.spots) { m.spots.clear(); }
                m.dxPage = 0; invalidate();
            }
            else if (zone == Z_BAR_MID && Config.dxcOn && m.bottomPage == 2) { longDone = true; openSettings(2); }   // the DX cluster page: its settings
            else if (zone == Z_BAR_MID) {                                                                      // two pages <-> one combined page
                longDone = true;
                Config.bottomCombined = !Config.bottomCombined;
                m.bottomPage = 0;
                if (Config.bottomCombined) m.maximPick(System.currentTimeMillis());
                Config.saveFlags(getContext());
                invalidate();
            } else if (zone == Z_STATS && !Demo.active(m)) { longDone = true; if (statsCycled) { Config.statMode = (Config.statMode + 3) & 3; Config.saveFlags(getContext()); } m.demoStartMs = System.currentTimeMillis(); invalidate(); }   // demo of the warnings
        };
    }

    private void openSettings(int page) {
        Intent i = new Intent(getContext(), SettingsActivity.class);
        i.putExtra("page", page);
        getContext().startActivity(i);
    }

    private void setPage(int page) {
        long now = System.currentTimeMillis();
        m.topMode = page;
        m.vcWanted = (page == 3);                                      // VOACAP is downloaded only while its page is shown
        if (page == 3) {
            m.vcSwitchMs = now;
            if (m.vcGet(m.vcShown, now) == null) m.vcNext(now);
            Runnable w = m.wake;
            if (w != null) w.run();
        }
    }

    private void onTick() {
        long ms = System.currentTimeMillis();
        Demo.update(m, ms);
        try {                                                                                              // the network state (the aeroplane by the gear)
            android.net.ConnectivityManager cm = (android.net.ConnectivityManager) getContext().getSystemService(Context.CONNECTIVITY_SERVICE);
            android.net.NetworkInfo ni = cm.getActiveNetworkInfo();
            m.online = ni != null && ni.isConnected();
        } catch (RuntimeException e) { m.online = true; }
        if (getContext() instanceof MainActivity) ((MainActivity) getContext()).brightnessTick();           // 80 % of the brightness between dusk and dawn
        if (m.aboutOpen && ms - m.aboutMs >= ABOUT_MS) { m.aboutOpen = false; m.aboutEgg = false; }
        if (m.dxPage > 0 && ms - m.dxPageMs > 30000L) m.dxPage = 0;                                       // the history is left alone: back to the newest spots
        if (!Config.dxcOn && m.bottomPage == 2) m.bottomPage = 0;                                       // the DX cluster page was switched off in Settings
        if ((Config.bottomCombined || m.bottomPage == 1) && ms / 20000L != m.maximChangeMs) m.maximPick(ms);   // a new maxim every 20 s (:00, :20, :40), together with the beacon change
        if (m.topMode == 3) {                                                                              // the chart goes through the regions
            if (m.vcGet(m.vcShown, ms) == null) m.vcNext(ms);
            if (ms - m.vcSwitchMs >= VC_CHART_PERIOD_MS) { m.vcSwitchMs = ms; m.vcNext(ms); }
        }
        invalidate();
        if ((m.stormMode && m.stormMax > 0) || Demo.stormPhase(m, ms)) h.postDelayed(redraw, 160);       // the blue dot flashes only briefly
        h.postDelayed(tick, 1000 - ms % 1000 + 5);              // the next redraw just after the second changes
    }

    void startTicks() { h.removeCallbacks(tick); h.post(tick); }
    void stopTicks() { h.removeCallbacks(tick); h.removeCallbacks(longPress); h.removeCallbacks(statCycle); h.removeCallbacks(redraw); }

    @Override protected void onDraw(Canvas c) {
        m.nowMs = System.currentTimeMillis();
        Config.readSystem(getContext());
        r.draw(c, getWidth(), getHeight(), m);
    }

    // virtual coordinates of a touch (the screen is letterboxed)
    private int zoneOf(float px, float py) {
        float s = Math.min(getWidth() / (float) Renderer.W, getHeight() / (float) Renderer.H);
        float x = (px - (getWidth() - Renderer.W * s) / 2f) / s, y = (py - (getHeight() - Renderer.H * s) / 2f) / s;
        if (x < 0 || y < 0 || x >= Renderer.W || y >= Renderer.H) return Z_NONE;
        if (x >= 296 && y < 16) return Z_CLOSE;                               // the small x in the top right corner
        if (y < 56) return x >= 240 ? Z_NEXT : x < 80 ? Z_PREV : Z_MID;     // top line: quarters
        if (y < 90) return Z_STATS;
        if (m.radioOk && x >= 18 && x < 56 && y < 123) return Z_RADIO;        // the radio tower: a tap shows the class of the propagation for 3 s
        if (y >= 142 && y < 166 && x < 46) return Z_GEAR;                      // the small icons above the bottom separator
        if (y >= 142 && y < 166 && x >= 274) return Z_ABOUT;
        if (y < 166) return Z_CLOCK;
        return x < 80 ? Z_BAR_L : x >= 240 ? Z_BAR_R : Z_BAR_MID;               // bottom field: quarter 1 / quarter 4 = band down / up, the middle = next page
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                if (Config.blank(m, System.currentTimeMillis())) {                       // outside the active hours: the first touch only shows the clock for 30 s
                    m.wakeUntilMs = System.currentTimeMillis() + Config.WAKE_MS;
                    ignoreTouch = true;
                    invalidate();
                    return true;
                }
                ignoreTouch = false;
                zone = zoneOf(e.getX(), e.getY());
                downX = (e.getX() - (getWidth() - Renderer.W * Math.min(getWidth() / (float) Renderer.W, getHeight() / (float) Renderer.H)) / 2f)
                        / Math.min(getWidth() / (float) Renderer.W, getHeight() / (float) Renderer.H);
                longDone = false;
                downMs = System.currentTimeMillis();
                statsCycled = false;
                h.removeCallbacks(longPress);
                h.removeCallbacks(statCycle);
                if (m.aboutOpen) return true;                                                  // About: only a tap (closes it)
                if (zone == Z_STATS) h.postDelayed(statCycle, 500);                            // the indices row cycles after 0.5 s of touching
                int delay = (zone == Z_CLOCK || zone == Z_PREV) ? LONG_MS : zone == Z_BAR_MID ? LONG_BAR_MS : (zone == Z_BAR_R && Config.dxcOn && m.bottomPage == 2) ? 2000 : zone == Z_STATS ? (int) Demo.PRESS_MS : LONG_MID_MS;
                h.postDelayed(longPress, delay);
                return true;
            case MotionEvent.ACTION_UP:
                h.removeCallbacks(longPress);
                h.removeCallbacks(statCycle);
                if (ignoreTouch) { ignoreTouch = false; return true; }
                if (!longDone) {
                    if (m.aboutOpen) { m.aboutOpen = false; m.aboutEgg = false; invalidate(); return true; }       // any tap closes About (there is no x there)
                    if (zone == Z_CLOSE) { ((android.app.Activity) getContext()).moveTaskToBack(true); return true; }   // minimise: the app keeps running
                    if (zone == Z_PREV) setPage((m.topMode + PAGES - 1) % PAGES);
                    else if (zone == Z_NEXT) setPage((m.topMode + 1) % PAGES);
                    else if (zone == Z_MID && m.topMode == 0) m.logoLocal = !m.logoLocal;     // logo page: UTC <-> local time
                    else if (zone == Z_MID && m.topMode == 1) m.dateOnly = !m.dateOnly;       // date + weather <-> the date alone
                    else if (zone == Z_MID && m.topMode == 3) { m.vcSwitchMs = System.currentTimeMillis(); m.vcNext(m.vcSwitchMs); }   // the next region
                    else if (zone == Z_GEAR) openSettings(0);
                    else if (zone == Z_ABOUT) { m.aboutOpen = true; m.aboutMs = System.currentTimeMillis(); }
                    else if (zone == Z_RADIO) m.radioUntilMs = System.currentTimeMillis() + 3000L;
                    else if (zone == Z_CLOCK) m.useLocal = !m.useLocal;                       // UTC <-> local time
                    else if (zone == Z_BAR_L && Config.dxcOn && m.bottomPage == 2) m.dxPageStep(+1, System.currentTimeMillis());   // DX spots: back in the history
                    else if (zone == Z_BAR_R && Config.dxcOn && m.bottomPage == 2) m.dxPageStep(-1, System.currentTimeMillis());   // DX spots: towards the present
                    else if (zone == Z_BAR_L) m.bandIdx = (m.bandIdx + 4) % 5;                // NCDXF band down
                    else if (zone == Z_BAR_R) m.bandIdx = (m.bandIdx + 1) % 5;                // NCDXF band up
                    else if (zone == Z_BAR_MID) { m.bottomStep(System.currentTimeMillis()); }     // the next page of the bottom field
                    invalidate();
                }
                return true;
            case MotionEvent.ACTION_CANCEL:
                h.removeCallbacks(longPress);
                h.removeCallbacks(statCycle);
                ignoreTouch = false;
                return true;
            default:
                return true;
        }
    }
}
