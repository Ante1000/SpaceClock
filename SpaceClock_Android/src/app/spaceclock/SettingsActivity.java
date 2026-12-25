package app.spaceclock;

import android.app.Activity;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Spinner;
import android.widget.TextView;
import java.util.Locale;

/**
 * The settings: one long page in the green colours of the Freenove version, scrolled down. Sections: location, ionosondes, alerts,
 * active hours, brightness, VOACAP (extra "page" = 1 scrolls to the VOACAP section: that is where a long press on the chart leads).
 * The WiFi and the time zone of the Freenove board are handled by Android itself.
 */
public class SettingsActivity extends Activity implements SeekBar.OnSeekBarChangeListener, TextWatcher, AdapterView.OnItemSelectedListener {
    private static final int BG = 0xFF03280F, BORDER = 0xFF3CC864, TEXT = 0xFF96FFAA, ROW = 0xFF0C5A28;
    private LinearLayout box;
    private ScrollView sv;
    private TextView vcHeader, lblBright, tvLoc, lblTz;
    private EditText eLat, eLon, eUrl, ePower, eToa, eTz;
    private Spinner sSt1, sSt2, sEs, sMode, sOn, sOff, sTz;
    private CheckBox cStorm, cBlank, cDxc;
    private TextView dxHeader;
    private EditText eDxHost, eDxPort, eDxCall, eDxInt, eDxAge, eDxHist, eDxFlt;
    private CheckBox cRus;
    private android.widget.Button cShA, cShE, cShS, cShU, cShD, cShL;       // OFF / ON / BLINK (tap to cycle)
    private final CheckBox[] cDxBand = new CheckBox[Config.DX_BAND.length], cDxMode = new CheckBox[Config.DX_MODE.length], cDxSub = new CheckBox[Config.DX_SUB.length];
    private SeekBar sbBright;
    private final EditText[] eAbbr = new EditText[Config.VC_REGIONS], eName = new EditText[Config.VC_REGIONS];
    private final EditText[] eLa = new EditText[Config.VC_REGIONS], eLo = new EditText[Config.VC_REGIONS];

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        getWindow().setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_PAN);

        sv = new ScrollView(this);
        sv.setBackgroundColor(BG);
        box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        int pad = dp(14);
        box.setPadding(pad, pad, pad, pad);
        GradientDrawable frame = new GradientDrawable();
        frame.setColor(BG);
        frame.setStroke(dp(2), BORDER);
        frame.setCornerRadius(dp(18));
        box.setBackground(frame);
        LinearLayout outer = new LinearLayout(this);
        outer.setPadding(dp(8), dp(8), dp(8), dp(8));
        outer.addView(box, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        sv.addView(outer);
        setContentView(sv);

        build();
        if (getIntent().getIntExtra("page", 0) == 1) sv.post(() -> sv.scrollTo(0, vcHeader.getTop() + box.getTop()));   // straight to the VOACAP section
        if (getIntent().getIntExtra("page", 0) == 2) sv.post(() -> sv.scrollTo(0, dxHeader.getTop() + box.getTop()));   // straight to the DX cluster section
    }

    private static final String[] TRI = { "OFF", "ON", "BLINK" };

    /** A three-state switch (OFF / ON / BLINK = on and the callsign of that class blinks in the list): tap to cycle. */
    private android.widget.Button tri(String text, int v) {
        android.widget.Button b = new android.widget.Button(this);
        b.setTag(Integer.valueOf(v));
        b.setAllCaps(false);
        b.setGravity(android.view.Gravity.START | android.view.Gravity.CENTER_VERTICAL);
        b.setText(text + "   [" + TRI[v] + "]");
        b.setOnClickListener(new TriClick(text));
        box.addView(b);
        return b;
    }

    private static final class TriClick implements android.view.View.OnClickListener {
        private final String label;
        TriClick(String label) { this.label = label; }
        @Override public void onClick(android.view.View x) {
            android.widget.Button b = (android.widget.Button) x;
            int n = (((Integer) b.getTag()) + 1) % 3;
            b.setTag(Integer.valueOf(n));
            b.setText(label + "   [" + TRI[n] + "]");
        }
    }

    private static int triVal(android.widget.Button b) { return (Integer) b.getTag(); }

    private CheckBox sw(String text, boolean on) {
        CheckBox c = new CheckBox(this);
        c.setText(text);
        c.setTextColor(TEXT);
        c.setChecked(on);
        box.addView(c);
        return c;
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

    private TextView section(String t) {
        TextView v = label(t, 18, true);
        v.setPadding(0, dp(18), 0, dp(4));
        v.setTextColor(Color.WHITE);
        box.addView(v);
        return v;
    }

    private EditText edit(String value, int inputType) {
        EditText e = new EditText(this);
        e.setText(value);
        e.setInputType(inputType);
        e.setSingleLine(true);
        e.setImeOptions(android.view.inputmethod.EditorInfo.IME_ACTION_DONE);      // the keyboard key says OK (Done), not Next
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

    private static final int DEC = InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL | InputType.TYPE_NUMBER_FLAG_SIGNED;

    private static double num(EditText e, double def, double lo, double hi) {
        try {
            double v = Double.parseDouble(e.getText().toString().trim().replace(',', '.'));
            return (v < lo || v > hi) ? def : v;
        } catch (NumberFormatException x) {
            return def;
        }
    }

    private void build() {
        TextView title = label("Settings", 22, true);
        title.setGravity(Gravity.CENTER_HORIZONTAL);
        box.addView(title);

        section("Location");
        box.addView(label("QTH latitude [deg, decimal, e.g. 50.040]", 14, false));
        eLat = edit(Config.posSet ? String.format(Locale.ENGLISH, "%.3f", Config.lat) : "", DEC);        // empty until the position is entered
        box.addView(eLat);
        box.addView(label("QTH longitude [deg, decimal, e.g. 19.950]", 14, false));
        eLon = edit(Config.posSet ? String.format(Locale.ENGLISH, "%.3f", Config.lon) : "", DEC);
        box.addView(eLon);
        tvLoc = label("", 14, false);
        box.addView(tvLoc);
        Button near = new Button(this);
        near.setText("Use the two nearest ionosondes");
        near.setOnClickListener(v -> useNearest());
        box.addView(near);
        eLat.addTextChangedListener(this);
        eLon.addTextChangedListener(this);

        section("Ionosondes");
        String[] names = new String[Config.STATIONS.length + 1];
        names[0] = "(none - choose one)";
        for (int i = 0; i < Config.STATIONS.length; i++) names[i + 1] = Config.STATIONS[i][1] + "  (" + Config.STATIONS[i][0] + ")";
        box.addView(label("Nearest ionosonde (MUF / foE)", 14, false));
        sSt1 = spinner(names, Config.stationIndex(Config.stPrimary) + 1);
        box.addView(sSt1);
        box.addView(label("Backup ionosonde", 14, false));
        sSt2 = spinner(names, Config.stationIndex(Config.stBackup) + 1);
        box.addView(sSt2);

        section("Alerts");
        box.addView(label("E sporadic alert for", 14, false));
        sEs = spinner(new String[] { "Europe", "North America" }, Config.esNA ? 1 : 0);
        box.addView(sEs);
        cStorm = new CheckBox(this);
        cStorm.setText("Storm alert ON");
        cStorm.setTextColor(TEXT);
        cStorm.setChecked(Config.stormOn);
        box.addView(cStorm);
        cDxc = new CheckBox(this);
        cDxc.setText("DX spots page ON");
        cDxc.setTextColor(TEXT);
        cDxc.setChecked(Config.dxcOn);
        box.addView(cDxc);
        TextView dxcWarn = label("Warning: the DX spots need a permanent internet connection.", 12, false);
        dxcWarn.setTextColor(0xFFFFC878);
        box.addView(dxcWarn);

        dxHeader = section("DX spots (cluster, telnet)");
        box.addView(label("Cluster host", 14, false));
        eDxHost = edit(Config.dxHost, InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        box.addView(eDxHost);
        box.addView(label("Port", 14, false));
        eDxPort = edit(String.valueOf(Config.dxPort), InputType.TYPE_CLASS_NUMBER);
        box.addView(eDxPort);
        box.addView(label("Your callsign (the cluster asks for it to log in)", 14, false));
        eDxCall = edit(Config.dxCall, InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS);
        box.addView(eDxCall);
        box.addView(label("Update every [s], 30 ... 3600", 14, false));
        eDxInt = edit(String.valueOf(Config.dxInt), InputType.TYPE_CLASS_NUMBER);
        box.addView(eDxInt);
        box.addView(label("Show spots not older than [min], 1 ... 720", 14, false));
        eDxAge = edit(String.valueOf(Config.dxAge), InputType.TYPE_CLASS_NUMBER);
        box.addView(eDxAge);
        box.addView(label("History pages, 1 ... 40 (4 spots per page, 1 = no history)", 14, false));
        eDxHist = edit(String.valueOf(Config.dxHist), InputType.TYPE_CLASS_NUMBER);
        box.addView(eDxHist);
        box.addView(label("Show these classes of spots (tap: OFF / ON / BLINK = shown, and the callsign blinks)", 14, false));
        cShA = tri("IOTA/SOTA/etc. (IOTA, COTA, SOTA, POTA, LOTA, ILLW, TOTA, MOTA, ROTA, YOTA, JOTA, WWFF, FLORA, FAUNA in the comment)", Config.dxShA);
        cShE = tri("DX expeditions (DXPED or EXPEDITION in the comment)", Config.dxShE);
        cShS = tri("Special calls (look like a special event: a special prefix, a long call or suffix, the area digit 0 ...)", Config.dxShS);
        cShU = tri("Unusual calls (/MM /AM /LH, a rare prefix ...)", Config.dxShU);
        cShD = tri("Other DX calls", Config.dxShD);
        cShL = tri("Other local calls (the prefixes of nondx_stations.txt)", Config.dxShL);
        box.addView(label("Filter by call: only these callsigns, separated by spaces: SP9 = calls starting with SP9, =G1ABB = exactly this call, ? = one character, * = any text (G1A??, G1*); empty = all", 14, false));
        eDxFlt = edit(Config.dxFlt, InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS);
        box.addView(eDxFlt);
        cRus = sw("Exclude common Russian calls (hides the ordinary calls R?1 .. R?9 and UA1 .. UI9, e.g. RW9, UA3; area 0 stays)", Config.dxRus);
        box.addView(label("Bands", 14, false));
        for (int i = 0; i < cDxBand.length; i++) {
            cDxBand[i] = new CheckBox(this);
            cDxBand[i].setText(Config.DX_BAND[i]);
            cDxBand[i].setTextColor(TEXT);
            cDxBand[i].setChecked(((Config.dxBands >> i) & 1) != 0);
            box.addView(cDxBand[i]);
        }
        box.addView(label("Modes", 14, false));
        for (int i = 0; i < cDxMode.length; i++) {
            cDxMode[i] = new CheckBox(this);
            cDxMode[i].setText(Config.DX_MODE[i]);
            cDxMode[i].setTextColor(TEXT);
            cDxMode[i].setChecked(((Config.dxModes >> i) & 1) != 0);
            box.addView(cDxMode[i]);
        }
        box.addView(label("Digital submodes (from the comment of the spot; \"All\" = no filtering)", 14, false));
        for (int i = 0; i < cDxSub.length; i++) {
            cDxSub[i] = new CheckBox(this);
            cDxSub[i].setText(Config.DX_SUB[i]);
            cDxSub[i].setTextColor(TEXT);
            cDxSub[i].setChecked(((Config.dxSub >> i) & 1) != 0);
            box.addView(cDxSub[i]);
        }
        cDxSub[0].setOnCheckedChangeListener((b, on) -> subEnable());
        cDxMode[2].setOnCheckedChangeListener((b, on) -> subEnable());
        subEnable();

        section("Time zone (local time)");
        box.addView(label("Local time is taken from", 14, false));
        sTz = spinner(new String[] { "The phone's time zone", "An own offset from UTC" }, Config.tzCustom ? 1 : 0);
        box.addView(sTz);
        lblTz = label("Own offset from UTC [whole hours, e.g. 1 or -5]", 14, false);
        box.addView(lblTz);
        eTz = edit(String.valueOf(Math.round(Config.tzOffsetMin / 60.0)), InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_SIGNED);   // a whole number of hours
        box.addView(eTz);
        sTz.setOnItemSelectedListener(this);
        tzEnable();

        section("Active hours (local time)");
        String[] hours = new String[24];
        for (int h = 0; h < 24; h++) hours[h] = String.format(Locale.ENGLISH, "%02d:00", h);
        box.addView(label("Start: downloads begin, the screen is on", 14, false));
        sOn = spinner(hours, Config.onHour);
        box.addView(sOn);
        box.addView(label("Stop: downloads end (the same hour as the start = always on)", 14, false));
        sOff = spinner(hours, Config.offHour);
        box.addView(sOff);
        cBlank = new CheckBox(this);
        cBlank.setText("Blank the screen outside these hours (a tap shows the clock for 30 s)");
        cBlank.setTextColor(TEXT);
        cBlank.setChecked(Config.nightBlank);
        box.addView(cBlank);

        section("Brightness");
        lblBright = label("", 14, false);
        box.addView(lblBright);
        sbBright = new SeekBar(this);
        sbBright.setMax(100);
        sbBright.setProgress(Config.brightness);
        box.addView(sbBright);
        brightText(Config.brightness);
        sbBright.setOnSeekBarChangeListener(this);

        vcHeader = section("VOACAP");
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
        eToa = edit(String.valueOf(Math.round(Config.vcToa)), InputType.TYPE_CLASS_NUMBER);   // whole degrees
        box.addView(eToa);

        section("VOACAP targets");
        box.addView(label("The 6 targets of the chart: short name, name, latitude, longitude (2 decimals)", 13, false));
        for (int i = 0; i < Config.VC_REGIONS; i++) {
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setPadding(0, dp(6), 0, 0);
            eAbbr[i] = edit(Config.vcAbbr[i], InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS);
            eName[i] = edit(Config.vcName[i], InputType.TYPE_CLASS_TEXT);
            eLa[i] = edit(String.format(Locale.ENGLISH, "%.2f", Config.vcLat[i]), DEC);
            eLo[i] = edit(String.format(Locale.ENGLISH, "%.2f", Config.vcLon[i]), DEC);
            row.addView(eAbbr[i], new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
            row.addView(eName[i], new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 2.2f));
            row.addView(eLa[i], new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.4f));
            row.addView(eLo[i], new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.4f));
            box.addView(row);
        }

        Button ok = new Button(this);
        ok.setText("OK");
        ok.setTextColor(Color.WHITE);
        ok.setBackgroundColor(ROW);
        ok.setOnClickListener(v -> { save(); finish(); });
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.topMargin = dp(20);
        box.addView(ok, lp);
        locText();
    }

    // the activity itself is the seek bar listener: d8 8.2 fails on the inner classes of javac 21 (see the notes in the README)
    @Override public void onProgressChanged(SeekBar sb, int p, boolean user) { brightText(p); }
    @Override public void onStartTrackingTouch(SeekBar sb) { }
    @Override public void onStopTrackingTouch(SeekBar sb) { }

    // the single digital submodes are greyed out (inactive) while "All digital modes" is ticked
    private void subEnable() {
        boolean dig = cDxMode[2].isChecked(), all = cDxSub[0].isChecked();
        cDxSub[0].setEnabled(dig); cDxSub[0].setAlpha(dig ? 1f : 0.35f);                                  // the Digital mode is off: "All" and the submodes are inactive
        for (int i = 1; i < cDxSub.length; i++) { cDxSub[i].setEnabled(dig && !all); cDxSub[i].setAlpha(dig && !all ? 1f : 0.35f); }
    }

    // the own offset is greyed out (inactive) while the phone's time zone is chosen
    private void tzEnable() {
        boolean own = sTz.getSelectedItemPosition() == 1;
        eTz.setEnabled(own);
        eTz.setAlpha(own ? 1f : 0.35f);
        lblTz.setAlpha(own ? 1f : 0.35f);
    }

    @Override public void onItemSelected(AdapterView<?> parent, View v, int pos, long id) { if (parent == sTz) tzEnable(); }
    @Override public void onNothingSelected(AdapterView<?> parent) { }

    // the activity itself is the text watcher of the coordinates (the locator and the nearest ionosondes follow what is typed)
    @Override public void beforeTextChanged(CharSequence s, int a, int b, int c) { }
    @Override public void onTextChanged(CharSequence s, int a, int b, int c) { }
    @Override public void afterTextChanged(Editable e) { locText(); }

    private static double parse(EditText e, double lo, double hi) {
        try {
            double v = Double.parseDouble(e.getText().toString().trim().replace(',', '.'));
            return (v < lo || v > hi) ? Double.NaN : v;
        } catch (NumberFormatException x) {
            return Double.NaN;
        }
    }

    private void locText() {
        double la = parse(eLat, -90, 90), lo = parse(eLon, -180, 180);
        if (Double.isNaN(la) || Double.isNaN(lo)) { tvLoc.setText("Enter the latitude and the longitude: the locator and the two nearest ionosondes appear here."); return; }
        int[] n = Config.nearest(la, lo);
        StringBuilder sb = new StringBuilder("Locator " + Config.locator(la, lo) + "\nNearest ionosondes:");
        for (int k = 0; k < 2; k++) {
            if (n[k] < 0) continue;
            long d = Math.round(Config.distKm(la, lo, Config.STATION_POS[n[k]][0], Config.STATION_POS[n[k]][1]));
            sb.append("\n").append(k + 1).append(". ").append(Config.STATIONS[n[k]][1]).append(" (").append(Config.STATIONS[n[k]][0]).append(")  ").append(d).append(" km");
        }
        tvLoc.setText(sb.toString());
    }

    private void useNearest() {
        double la = parse(eLat, -90, 90), lo = parse(eLon, -180, 180);
        if (Double.isNaN(la) || Double.isNaN(lo)) return;
        int[] n = Config.nearest(la, lo);
        if (n[0] >= 0) sSt1.setSelection(n[0] + 1);
        if (n[1] >= 0) sSt2.setSelection(n[1] + 1);
    }

    private void brightText(int p) {
        lblBright.setText(p == 0 ? "Screen brightness: system setting" : "Screen brightness: " + p + " %  (0 = the system setting)");
    }

    private void save() {
        double la = parse(eLat, -90, 90), lo = parse(eLon, -180, 180);
        Config.posSet = !Double.isNaN(la) && !Double.isNaN(lo);               // an empty or wrong position: the screen asks for it
        if (Config.posSet) { Config.lat = la; Config.lon = lo; }
        int s1 = sSt1.getSelectedItemPosition(), s2 = sSt2.getSelectedItemPosition();
        Config.stPrimary = s1 == 0 ? "" : Config.STATIONS[s1 - 1][0];
        Config.stBackup = s2 == 0 ? "" : Config.STATIONS[s2 - 1][0];
        Config.tzCustom = sTz.getSelectedItemPosition() == 1;
        Config.tzOffsetMin = (int) Math.round(num(eTz, Config.tzOffsetMin / 60.0, -12, 14)) * 60;       // whole hours
        Config.esNA = sEs.getSelectedItemPosition() == 1;
        Config.stormOn = cStorm.isChecked();
        Config.dxcOn = cDxc.isChecked();
        String host = eDxHost.getText().toString().trim();
        if (!host.isEmpty()) Config.dxHost = host;
        Config.dxCall = eDxCall.getText().toString().trim().toUpperCase(java.util.Locale.ENGLISH);
        Config.dxFlt = eDxFlt.getText().toString().trim().toUpperCase(java.util.Locale.ENGLISH);
        Config.dxShA = triVal(cShA);
        Config.dxShE = triVal(cShE);
        Config.dxShS = triVal(cShS);
        Config.dxShU = triVal(cShU);
        Config.dxShD = triVal(cShD);
        Config.dxShL = triVal(cShL);
        Config.dxRus = cRus.isChecked();
        Config.dxPort = (int) num(eDxPort, Config.dxPort, 1, 65535);
        Config.dxInt = (int) num(eDxInt, Config.dxInt, 30, 3600);
        Config.dxAge = (int) num(eDxAge, Config.dxAge, 1, 720);
        Config.dxHist = (int) num(eDxHist, Config.dxHist, 1, 40);
        int bands = 0, modes = 0;
        for (int i = 0; i < cDxBand.length; i++) if (cDxBand[i].isChecked()) bands |= 1 << i;
        for (int i = 0; i < cDxMode.length; i++) if (cDxMode[i].isChecked()) modes |= 1 << i;
        int subs = 0;
        for (int i = 0; i < cDxSub.length; i++) if (cDxSub[i].isChecked()) subs |= 1 << i;
        Config.dxBands = bands;
        Config.dxModes = modes;
        Config.dxSub = subs;
        Config.onHour = sOn.getSelectedItemPosition();
        Config.offHour = sOff.getSelectedItemPosition();
        Config.nightBlank = cBlank.isChecked();
        int br = sbBright.getProgress();
        Config.brightness = (br > 0 && br < 5) ? 5 : br;
        Config.vcUrl = eUrl.getText().toString().trim();
        Config.vcPower = (int) num(ePower, Config.vcPower, 1, 1500);
        Config.vcMode = sMode.getSelectedItemPosition();
        Config.vcToa = Math.round((float) num(eToa, Config.vcToa, 0, 45));
        for (int i = 0; i < Config.VC_REGIONS; i++) {
            String a = eAbbr[i].getText().toString().trim();
            if (!a.isEmpty()) Config.vcAbbr[i] = a.length() > 4 ? a.substring(0, 4) : a;
            String n = eName[i].getText().toString().trim();
            if (!n.isEmpty()) Config.vcName[i] = n;
            Config.vcLat[i] = (float) num(eLa[i], Config.vcLat[i], -90, 90);
            Config.vcLon[i] = (float) num(eLo[i], Config.vcLon[i], -180, 180);
        }
        Config.save(this);
    }
}
