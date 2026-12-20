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
        Typeface tf = Typeface.createFromAsset(getAssets(), "Montserrat.ttf");
        Bitmap logo;
        try {
            InputStream in = getAssets().open("logo.png");
            logo = BitmapFactory.decodeStream(in);
            in.close();
        } catch (IOException e) {
            throw new RuntimeException(e);
        }
        model = new Model();
        data = new DataService(model);
        view = new SpaceView(this, model, new Renderer(tf, logo));
        setContentView(view);
    }

    @Override protected void onResume() {
        super.onResume();
        hideBars();
        view.startTicks();
        data.start();
    }

    @Override protected void onPause() {
        data.stop();
        view.stopTicks();
        super.onPause();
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
