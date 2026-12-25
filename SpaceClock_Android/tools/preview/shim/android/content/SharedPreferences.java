package android.content;
/** Stand-in for the Android interface, only so that Config compiles on a PC. */
public interface SharedPreferences {
  float getFloat(String k, float d); String getString(String k, String d); boolean getBoolean(String k, boolean d); int getInt(String k, int d);
  boolean contains(String k); java.util.Map<String, ?> getAll();
  Editor edit();
  interface Editor {
    Editor putFloat(String k, float v); Editor putString(String k, String v); Editor putBoolean(String k, boolean v); Editor putInt(String k, int v);
    void apply();
  }
}
