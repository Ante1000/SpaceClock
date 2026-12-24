package app.spaceclock;

import android.app.Activity;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Typeface;
import android.os.Bundle;
import android.view.View;
import android.view.WindowManager;
import java.io.IOException;
import java.io.InputStream;

public class MainActivity extends Activity {
    private Model model;
    private DataService data;
    private SpaceView view;

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);     // the clock stays on while the app is in front
        Config.load(this);
        Typeface tf = Typeface.createFromAsset(getAssets(), "Montserrat.ttf");
        Typeface tfItalic = Typeface.createFromAsset(getAssets(), "Montserrat_Italic.ttf");
        Typeface tfScript = Typeface.createFromAsset(getAssets(), "DancingScript.ttf");
        Bitmap logo, egg;
        try {
            InputStream in = getAssets().open("logo.png");
            logo = BitmapFactory.decodeStream(in);
            in.close();
            in = getAssets().open("egg.png");
            egg = BitmapFactory.decodeStream(in);
            in.close();
        } catch (IOException e) {
            throw new RuntimeException(e);
        }
        model = new Model();
        model.maxims = readMaxims();
        Nondx.load(getAssets());
        data = new DataService(model);
        model.wake = data::poke;
        view = new SpaceView(this, model, new Renderer(tf, tfItalic, tfScript, logo, egg));
        setContentView(view);
    }

    /** The ham radio maxims, one per line. */
    private String[] readMaxims() {
        try {
            InputStream in = getAssets().open("maxims.txt");
            java.io.BufferedReader r = new java.io.BufferedReader(new java.io.InputStreamReader(in, "UTF-8"));
            java.util.ArrayList<String> l = new java.util.ArrayList<>();
            String line;
            while ((line = r.readLine()) != null) if (!line.trim().isEmpty()) l.add(line.trim());
            r.close();
            return l.toArray(new String[0]);
        } catch (IOException e) {
            return new String[0];
        }
    }

    private boolean brightDark = false;

    /** The app brightness (or the system one), multiplied by 0.8 between dusk and dawn. Called when the app resumes and when dusk / dawn passes. */
    void applyBrightness() {
        brightDark = Luf.dark(System.currentTimeMillis());
        WindowManager.LayoutParams lp = getWindow().getAttributes();
        float b = Config.brightness > 0 ? Config.brightness / 100f : WindowManager.LayoutParams.BRIGHTNESS_OVERRIDE_NONE;   // the app brightness or the system one
        if (brightDark) {
            if (Config.brightness <= 0) {
                try { b = android.provider.Settings.System.getInt(getContentResolver(), android.provider.Settings.System.SCREEN_BRIGHTNESS) / 255f; }
                catch (Exception e) { b = WindowManager.LayoutParams.BRIGHTNESS_OVERRIDE_NONE; }
            }
            if (b >= 0f) b = Math.max(0.01f, b * 0.8f);
        }
        lp.screenBrightness = b;
        getWindow().setAttributes(lp);
    }

    /** Called every second: dusk or dawn has passed -> the brightness is set again. */
    void brightnessTick() {
        if (Luf.dark(System.currentTimeMillis()) != brightDark) applyBrightness();
    }

    @Override protected void onResume() {
        super.onResume();
        hideBars();
        applyBrightness();
        view.startTicks();
        model.vcWanted = (model.topMode == 3);
        data.start();
        data.refreshNow();                       // the clock is shown again (app opened, phone unlocked): one fresh download
    }

    @Override protected void onPause() {
        model.vcWanted = false;                  // the data thread keeps running in the background, but VOACAP is asked for only while its page is shown
        view.stopTicks();
        super.onPause();
    }

    @Override protected void onDestroy() {
        data.stop();
        super.onDestroy();
    }

    @Override public void onWindowFocusChanged(boolean focus) {
        super.onWindowFocusChanged(focus);
        if (focus) hideBars();
    }

    private void hideBars() {
        getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LAYOUT_STABLE | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY);
    }
}
