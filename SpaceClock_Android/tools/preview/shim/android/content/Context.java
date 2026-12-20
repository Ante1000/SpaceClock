package android.content;
/** Stand-in for the Android class, only so that Config compiles on a PC (the preview never calls it). */
public class Context {
  public static final int MODE_PRIVATE = 0;
  public SharedPreferences getSharedPreferences(String n, int mode) { throw new UnsupportedOperationException(); }
}
