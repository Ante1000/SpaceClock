package app.spaceclock;

import android.content.Context;
import android.graphics.Canvas;
import android.os.Handler;
import android.view.MotionEvent;
import android.view.View;

/** The one view of the app: draws the virtual 320 x 240 screen and turns touches into the gestures of the Freenove version. */
final class SpaceView extends View {
    private static final int LONG_MS = 600;           // long press on the clock: SAN digits <-> normal digits
    private static final int LONG_MID_MS = 800;       // long press in the middle of the top line (logo page): hands UTC <-> local
    private static final int PAGES = 3;               // 0 = logo, 1 = date + weather, 2 = bands

    final Model m;
    final Renderer r;
    final Handler h = new Handler();
    int zone = -1;
    boolean longDone;
    float downX;                                  // x of the touch in virtual coordinates

    final Runnable tick;
    final Runnable longPress;

    static final int Z_NONE = 0, Z_PREV = 1, Z_MID = 2, Z_NEXT = 3, Z_STATS = 4, Z_CLOCK = 5, Z_BAR = 6, Z_CLOSE = 7;

    SpaceView(Context ctx, Model m, Renderer r) {
        super(ctx);
        this.m = m;
        this.r = r;
        // lambdas, not anonymous classes: d8 8.2 fails on the MethodParameters attribute that javac 21 writes for them
        tick = this::onTick;
        longPress = () -> {
            if (zone == Z_CLOCK) { longDone = true; m.useSan = !m.useSan; invalidate(); }
            else if (zone == Z_PREV) { longDone = true; m.lufAltUntilMs = System.currentTimeMillis() + Model.LUF_ALT_MS; invalidate(); }   // *LUF (without foE) for 3 s
            else if (zone == Z_MID && m.topMode == 0) { longDone = true; m.logoLocal = !m.logoLocal; invalidate(); }
        };
    }

    private void onTick() {
        invalidate();
        long ms = System.currentTimeMillis();
        h.postDelayed(tick, 1000 - ms % 1000 + 5);              // the next redraw just after the second changes
    }

    void startTicks() { h.removeCallbacks(tick); h.post(tick); }
    void stopTicks() { h.removeCallbacks(tick); h.removeCallbacks(longPress); }

    @Override protected void onDraw(Canvas c) {
        m.nowMs = System.currentTimeMillis();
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
        if (y < 166) return Z_CLOCK;
        return Z_BAR;
    }

    @Override public boolean onTouchEvent(MotionEvent e) {
        switch (e.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                zone = zoneOf(e.getX(), e.getY());
                downX = (e.getX() - (getWidth() - Renderer.W * Math.min(getWidth() / (float) Renderer.W, getHeight() / (float) Renderer.H)) / 2f)
                        / Math.min(getWidth() / (float) Renderer.W, getHeight() / (float) Renderer.H);
                longDone = false;
                h.removeCallbacks(longPress);
                h.postDelayed(longPress, (zone == Z_CLOCK || zone == Z_PREV) ? LONG_MS : LONG_MID_MS);
                return true;
            case MotionEvent.ACTION_UP:
                h.removeCallbacks(longPress);
                if (!longDone) {
                    if (zone == Z_CLOSE) { ((android.app.Activity) getContext()).finish(); return true; }
                    if (zone == Z_PREV) m.topMode = (m.topMode + PAGES - 1) % PAGES;
                    else if (zone == Z_NEXT) m.topMode = (m.topMode + 1) % PAGES;
                    else if (zone == Z_MID && m.topMode == 1) m.dateOnly = !m.dateOnly;       // date + weather <-> the date alone
                    else if (zone == Z_CLOCK) m.useLocal = !m.useLocal;                       // UTC <-> local time
                    else if (zone == Z_BAR) m.bandIdx = (m.bandIdx + (downX < Renderer.W / 2f ? -1 : 1) + 5) % 5;   // NCDXF band down / up
                    invalidate();
                }
                return true;
            case MotionEvent.ACTION_CANCEL:
                h.removeCallbacks(longPress);
                return true;
            default:
                return true;
        }
    }
}
