package app.spaceclock;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Spinner;
import android.widget.TextView;

/**
 * The settings screens in the green colours of the Freenove version.
 * page 0 = Settings (QTH, ionosondes, E sporadic region, storm alert), page 1 = VOACAP settings (1/2), page 2 = VOACAP settings (2/2).
 * The WiFi, the brightness, the time zone and the screen on/off hours of the Freenove board are handled by Android itself.
 */
public class SettingsActivity extends Activity {
    private static final int BG = 0xFF03280F, BORDER = 0xFF3CC864, TEXT = 0xFF96FFAA, ROW = 0xFF0C5A28;
    private int page;
    private LinearLayout box;
    // page 0
    private EditText eLat, eLon;
    private Spinner sSt1, sSt2, sEs;
    private CheckBox cStorm;
    // page 1
    private EditText eUrl, ePower, eToa;
    private Spinner sMode;
    // page 2
    private final EditText[] eAbbr = new EditText[Config.VC_REGIONS], eName = new EditText[Config.VC_REGIONS];
    private final EditText[] eLa = new EditText[Config.VC_REGIONS], eLo = new EditText[Config.VC_REGIONS];

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_PAN);
        page = getIntent().getIntExtra("page", 0);

        ScrollView sv = new ScrollView(this);
        sv.setBackgroundColor(BG);
        box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(14);
        box.setPadding(pad, pad, pad, pad);
        GradientDrawable frame = new GradientDrawable();
        frame.setColor(BG);
        frame.setStroke(dp(2), BORDER);
        frame.setCornerRadius(dp(18));
        LinearLayout outer = new LinearLayout(this);
        outer.setPadding(dp(8), dp(8), dp(8), dp(8));
        box.setBackground(frame);
        outer.addView(box, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        sv.addView(outer);
        setContentView(sv);

        if (page == 0) buildMain(); else if (page == 1) buildVoacap1(); else buildVoacap2();
    }

    private int dp(int v) { return Math.round(v * getResources().getDisplayMetrics().density); }

    private TextView label(String t, float sp, boolean bold) {
        TextView v = new TextView(this);
        v.setText(t);
        v.setTextColor(TEXT);
        v.setTextSize(sp);
        if (bold) v.setTypeface(Typeface.DEFAULT_BOLD);
        v.setPadding(0, dp(8), 0, dp(2));
        return v;
    }

    private EditText edit(String value, int inputType) {
        EditText e = new EditText(this);
        e.setText(value);
        e.setInputType(inputType);
        e.setSingleLine(true);
        e.setTextColor(Color.WHITE);
        e.setBackgroundColor(ROW);
        e.setPadding(dp(10), dp(8), dp(10), dp(8));
        return e;
    }

    private Spinner spinner(String[] items, int sel) {
        Spinner s = new Spinner(this);
        ArrayAdapter<String> a = new ArrayAdapter<String>(this, android.R.layout.simple_spinner_item, items);
        a.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        s.setAdapter(a);
        s.setSelection(sel);
        s.setBackgroundColor(ROW);
        return s;
    }

    private Button button(String t, View.OnClickListener l) {
        Button bt = new Button(this);
        bt.setText(t);
        bt.setTextColor(Color.WHITE);
        bt.setBackgroundColor(ROW);
        bt.setOnClickListener(l);
        return bt;
    }

    private void title(String t) {
        TextView v = label(t, 20, true);
        v.setGravity(Gravity.CENTER_HORIZONTAL);
        box.addView(v);
    }

    private static final int DEC = InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL | InputType.TYPE_NUMBER_FLAG_SIGNED;

    private static double num(EditText e, double def, double lo, double hi) {
        try {
            double v = Double.parseDouble(e.getText().toString().trim().replace(',', '.'));
            return (v < lo || v > hi) ? def : v;
        } catch (NumberFormatException x) {
            return def;
        }
    }

    private void buttons(boolean next) {
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setGravity(Gravity.CENTER_HORIZONTAL);
        row.setPadding(0, dp(14), 0, 0);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        lp.setMargins(dp(6), 0, dp(6), 0);
        if (next) row.addView(button("Next >", v -> { saveCurrent(); startActivity(new Intent(this, SettingsActivity.class).putExtra("page", 2)); finish(); }), lp);
        row.addView(button("OK", v -> { saveCurrent(); finish(); }), lp);
        box.addView(row);
    }

    // ---- page 0: Settings ----
    private void buildMain() {
        title("Settings");
        box.addView(label("QTH latitude [deg, decimal, e.g. 50.040]", 14, false));
        eLat = edit(String.format(java.util.Locale.ENGLISH, "%.3f", Config.lat), DEC);
        box.addView(eLat);
        box.addView(label("QTH longitude [deg, decimal, e.g. 19.950]", 14, false));
        eLon = edit(String.format(java.util.Locale.ENGLISH, "%.3f", Config.lon), DEC);
        box.addView(eLon);
        String[] names = new String[Config.STATIONS.length];
        for (int i = 0; i < names.length; i++) names[i] = Config.STATIONS[i][1] + "  (" + Config.STATIONS[i][0] + ")";
        box.addView(label("Nearest ionosonde (MUF / foE)", 14, false));
        sSt1 = spinner(names, Config.stationIndex(Config.stPrimary));
        box.addView(sSt1);
        box.addView(label("Backup ionosonde", 14, false));
        sSt2 = spinner(names, Config.stationIndex(Config.stBackup));
        box.addView(sSt2);
        box.addView(label("E sporadic alert for", 14, false));
        sEs = spinner(new String[] { "Europe", "North America" }, Config.esNA ? 1 : 0);
        box.addView(sEs);
        cStorm = new CheckBox(this);
        cStorm.setText("Storm alert ON");
        cStorm.setTextColor(TEXT);
        cStorm.setChecked(Config.stormOn);
        box.addView(cStorm);
        buttons(false);
    }

    // ---- page 1: VOACAP settings (1/2) ----
    private void buildVoacap1() {
        title("VOACAP settings (1/2)");
        box.addView(label("Service URL (HamClock fetchBandConditions)", 14, false));
        eUrl = edit(Config.vcUrl, InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        box.addView(eUrl);
        box.addView(label("Transmitter power [W]", 14, false));
        ePower = edit(String.valueOf(Config.vcPower), InputType.TYPE_CLASS_NUMBER);
        box.addView(ePower);
        box.addView(label("Emission", 14, false));
        sMode = spinner(Config.MODE_NAME, Config.vcMode);
        box.addView(sMode);
        box.addView(label("Minimum take-off angle [deg]", 14, false));
        eToa = edit(String.format(java.util.Locale.ENGLISH, "%.1f", Config.vcToa), DEC);
        box.addView(eToa);
        buttons(true);
    }

    // ---- page 2: VOACAP settings (2/2): the 6 targets ----
    private void buildVoacap2() {
        title("VOACAP settings (2/2)");
        box.addView(label("The 6 targets of the chart: short name, name, latitude, longitude (2 decimals)", 13, false));
        for (int i = 0; i < Config.VC_REGIONS; i++) {
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setPadding(0, dp(6), 0, 0);
            eAbbr[i] = edit(Config.vcAbbr[i], InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS);
            eName[i] = edit(Config.vcName[i], InputType.TYPE_CLASS_TEXT);
            eLa[i] = edit(String.format(java.util.Locale.ENGLISH, "%.2f", Config.vcLat[i]), DEC);
            eLo[i] = edit(String.format(java.util.Locale.ENGLISH, "%.2f", Config.vcLon[i]), DEC);
            row.addView(eAbbr[i], new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
            row.addView(eName[i], new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 2.2f));
            row.addView(eLa[i], new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.4f));
            row.addView(eLo[i], new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.4f));
            box.addView(row);
        }
        buttons(false);
    }

    private void saveCurrent() {
        if (page == 0) {
            Config.lat = num(eLat, Config.lat, -90, 90);
            Config.lon = num(eLon, Config.lon, -180, 180);
            Config.stPrimary = Config.STATIONS[sSt1.getSelectedItemPosition()][0];
            Config.stBackup = Config.STATIONS[sSt2.getSelectedItemPosition()][0];
            Config.esNA = sEs.getSelectedItemPosition() == 1;
            Config.stormOn = cStorm.isChecked();
        } else if (page == 1) {
            Config.vcUrl = eUrl.getText().toString().trim();
            Config.vcPower = (int) num(ePower, Config.vcPower, 1, 1500);
            Config.vcMode = sMode.getSelectedItemPosition();
            Config.vcToa = (float) num(eToa, Config.vcToa, 0, 45);
        } else {
            for (int i = 0; i < Config.VC_REGIONS; i++) {
                String a = eAbbr[i].getText().toString().trim();
                if (!a.isEmpty()) Config.vcAbbr[i] = a.length() > 4 ? a.substring(0, 4) : a;
                String n = eName[i].getText().toString().trim();
                if (!n.isEmpty()) Config.vcName[i] = n;
                Config.vcLat[i] = (float) num(eLa[i], Config.vcLat[i], -90, 90);
                Config.vcLon[i] = (float) num(eLo[i], Config.vcLon[i], -180, 180);
            }
        }
        Config.save(this);
    }
}
