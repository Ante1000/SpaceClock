package app.spaceclock;
import java.nio.file.*;
public class Stage3Check {
    static void chk(boolean c, String s) { System.out.println((c ? "OK   " : "FAIL ") + s); if (!c) System.exit(1); }
    public static void main(String[] a) throws Exception {
        // VOACAP: the real answer of the OHB server (NAE, 14 Dec... today)
        String body = new String(Files.readAllBytes(Paths.get(a[0])), "UTF-8");
        Model.Vc d = Parse.voacap(body, 1L);
        chk(d != null, "VOACAP body parsed (24 hours)");
        chk(d.rel[0][0] == 87 && d.rel[0][3] == 25 && d.rel[1][0] == 85 && d.rel[2][2] == 70, "values: h0 80m=87 30m=25, h1 80m=85, h2 40m=70");
        chk(!Parse.allZero(d), "not all zero");
        chk(Parse.voacap("garbage\nfoo", 1L) == null, "garbage rejected");
        chk(Parse.voacap(body.substring(0, body.length() / 2), 1L) == null, "incomplete answer rejected");
        // Open-Meteo: 5 points C N E S W
        String om = "[";
        float[][] pt = { {3,0,5,1011.4f,-1.4f}, {95,1700,-4,1010f,0}, {3,100,1,1010f,0}, {61,900,-3.5f,1010f,0}, {1,0,2,1010f,0} }; // wmo, cape, li, press, temp
        for (int i = 0; i < 5; i++) om += (i > 0 ? "," : "") + "{\"latitude\":50.0,\"current_units\":{\"time\":\"iso8601\"},\"current\":{\"time\":\"2026-12-20T10:00\",\"interval\":900,\"weather_code\":" + (int) pt[i][0] + ",\"cape\":" + pt[i][1] + ",\"lifted_index\":" + pt[i][2] + ",\"temperature_2m\":" + pt[i][4] + ",\"pressure_msl\":" + pt[i][3] + "}}";
        om += "]";
        Model m = new Model();
        int[] lv = new int[5];
        chk(Parse.openMeteo(om, m, 1000L, lv), "Open-Meteo 5 points parsed");
        chk(lv[0] == 0 && lv[1] == 3 && lv[2] == 0 && lv[3] == 1 && lv[4] == 0, "levels C0 N3 E0 S1 W0: " + java.util.Arrays.toString(lv));
        chk(m.wxPress == 1011 && Math.abs(m.wxTemp + 1.4f) < 0.01 && m.wxWmo == 3, "weather from the centre point: " + m.wxPress + " hPa " + m.wxTemp + " C wmo " + m.wxWmo);
        chk(!Parse.openMeteo("[{\"current\":{\"weather_code\":3}}]", new Model(), 1L, new int[5]), "answer with 1 point rejected");
        // storm texts
        chk(Storm.text(new int[] {0,1,0,0,0}, 1).equals("APR. STORM N!"), "APR. STORM N!");
        chk(Storm.text(new int[] {0,1,1,0,1}, 1).equals("APR. STORM !"), "3 directions at level 1 -> APR. STORM !");
        chk(Storm.text(new int[] {0,1,1,0,0}, 1).equals("APR. STORM NE!"), "APR. STORM NE!");
        chk(Storm.text(new int[] {0,2,0,0,2}, 2).equals("STORM NW!"), "STORM NW!");
        chk(Storm.text(new int[] {2,0,0,0,0}, 2).equals("STORM !"), "centre -> STORM !");
        chk(Storm.text(new int[] {0,3,0,3,3}, 3).equals("STORM !"), "3 directions -> STORM !");
        chk(Storm.text(new int[] {0,1,3,0,0}, 3).equals("STORM E!"), "level 1 direction ignored when max >= 2");
        chk(Storm.level(96,0,0)==3 && Storm.level(95,1500,0)==3 && Storm.level(95,100,0)==2 && Storm.level(3,800,0)==1 && Storm.level(3,0,-3)==1 && Storm.level(3,0,0)==0, "levels");
        // demo timeline
        Model dm = new Model(); dm.demoStartMs = 100000L;
        chk("E sporadic !".equals(Demo.alert(dm, 100000L)) && Demo.alert(dm, 102500L) == null && "MID LAT Aurora".equals(Demo.alert(dm, 104000L)), "demo alerts blink 2 s on / 2 s off, one after another");
        int[] l = new int[1];
        chk("APR. STORM N!".equals(Demo.storm(dm, 100000L + 40000L + 1000L, l)) && l[0] == 1 && "STORM !".equals(Demo.storm(dm, 100000L + 40000L + 7000L, l)) && l[0] == 3 && Demo.storm(dm, 100000L + 40000L + 5000L, l) == null, "demo storm texts");
        Demo.update(dm, 100000L + 50001L); chk(!Demo.active(dm), "demo ends");
        // pages / region rotation
        Model r = new Model(); Model.Vc v = new Model.Vc(); v.ms = 5000L; r.vcSet(1, v); r.vcSet(4, v);
        r.vcShown = 1; r.vcNext(6000L); chk(r.vcShown == 4, "next region skips the ones without data"); r.vcNext(6000L); chk(r.vcShown == 1, "...and wraps around");
    }
}
