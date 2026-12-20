package app.spaceclock;
import java.nio.file.*;
import java.util.*;
public class LufCheck {
    public static void main(String[] a) throws Exception {
        List<String> cases = Files.readAllLines(Paths.get(a[0])), ref = Files.readAllLines(Paths.get(a[1]));
        int bad = 0, nanBad = 0; double maxD = 0;
        for (int i = 0; i < cases.size(); i++) {
            String[] c = cases.get(i).split(" ");
            long t = Long.parseLong(c[0]) * 1000L;
            float lat = Float.parseFloat(c[1]), lon = Float.parseFloat(c[2]);
            int sfi = Integer.parseInt(c[3]), k = Integer.parseInt(c[4]);
            float fof2 = Float.parseFloat(c[5]), mufd = Float.parseFloat(c[6]), foe = Float.parseFloat(c[7]);
            Calendar u = Luf.utc(t);
            float x = Luf.withoutFoe(lat, lon, sfi, k, fof2, mufd, u);
            float y = Luf.withFoe(foe, fof2, mufd, Luf.doy(lat, u), sfi);
            String[] r = ref.get(i).split(" ");
            float rx = r[0].equals("nan") || r[0].equals("-nan") ? Float.NaN : Float.parseFloat(r[0]);
            float ry = Float.parseFloat(r[1]);
            for (float[] p : new float[][] { { x, rx }, { y, ry } }) {
                if (Float.isNaN(p[0]) != Float.isNaN(p[1])) { nanBad++; System.out.println("NaN mismatch case " + i + ": " + p[0] + " vs " + p[1]); }
                else if (!Float.isNaN(p[0])) { double d = Math.abs(p[0] - p[1]); maxD = Math.max(maxD, d); if (d > 0.002) { bad++; System.out.println("diff case " + i + ": " + p[0] + " vs " + p[1]); } }
            }
        }
        System.out.println("cases=" + cases.size() + " (2 values each) mismatches=" + bad + " nanMismatch=" + nanBad + " maxDiff=" + maxD);
    }
}
