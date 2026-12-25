package android.graphics;
public class Paint {
  public enum Style { FILL, STROKE }
  public enum Cap { BUTT, ROUND }
  public static final int ANTI_ALIAS_FLAG = 1, FILTER_BITMAP_FLAG = 2;
  public ColorFilter cf;
  public void setColorFilter(ColorFilter f) { cf = f; }
  public Typeface tf; public float size = 12; public int color = 0xFF000000; public int alpha = 255; public Style style = Style.FILL;
  public float stroke = 1; public Cap cap = Cap.BUTT; public boolean filter;
  public Paint(int flags) {}
  public void setTypeface(Typeface t) { tf = t; } public void setTextSize(float s) { size = s; }
  public void setColor(int c) { color = c; alpha = c >>> 24; } public void setAlpha(int a) { alpha = a; }
  public void setStyle(Style s) { style = s; } public void setStrokeWidth(float w) { stroke = w; }
  public void setStrokeCap(Cap c) { cap = c; } public void setFilterBitmap(boolean f) { filter = f; }
  public float measureText(String s) {
    java.awt.Font f = tf.font.deriveFont(size);
    java.awt.font.FontRenderContext frc = new java.awt.font.FontRenderContext(null, true, true);
    return (float) f.getStringBounds(s, frc).getWidth();
  }
}
