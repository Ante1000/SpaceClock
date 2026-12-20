package app.spaceclock;
import java.util.*;
public class WindowCheck {
    static void chk(boolean c, String s) { System.out.println((c ? "OK   " : "FAIL ") + s); if (!c) System.exit(1); }
    static long at(int h) { Calendar c = Calendar.getInstance(); c.set(2026, Calendar.DECEMBER, 20, h, 30, 0); return c.getTimeInMillis(); }
    public static void main(String[] a) {
        Config.onHour = 7; Config.offHour = 1;      // the default window wraps over midnight
        chk(Config.inWindow(at(7)) && Config.inWindow(at(23)) && Config.inWindow(at(0)) && !Config.inWindow(at(1)) && !Config.inWindow(at(3)) && !Config.inWindow(at(6)), "07-01: in 7, 23, 0; out 1, 3, 6");
        Config.onHour = 8; Config.offHour = 20;
        chk(Config.inWindow(at(8)) && Config.inWindow(at(19)) && !Config.inWindow(at(20)) && !Config.inWindow(at(2)), "08-20 without wrapping");
        Config.onHour = 5; Config.offHour = 5; chk(Config.inWindow(at(3)) && Config.inWindow(at(5)), "same hour = always");
        Config.onHour = 7; Config.offHour = 1; Config.nightBlank = true;
        Model m = new Model();
        chk(Config.blank(m, at(3)) && !Config.blank(m, at(12)), "blank at 3, not at 12");
        m.wakeUntilMs = at(3) + 20000L; chk(!Config.blank(m, at(3) + 10000L) && Config.blank(m, at(3) + 40000L), "a tap wakes for 30 s");
        Config.nightBlank = false; m.wakeUntilMs = 0; chk(!Config.blank(m, at(3)), "blanking switched off");
    }
}
