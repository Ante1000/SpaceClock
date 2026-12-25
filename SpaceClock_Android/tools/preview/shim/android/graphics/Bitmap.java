package android.graphics;
public class Bitmap {
  public enum Config { ARGB_8888 }
  public static Bitmap createBitmap(int[] px, int w, int h, Config c) { java.awt.image.BufferedImage i = new java.awt.image.BufferedImage(w, h, java.awt.image.BufferedImage.TYPE_INT_ARGB); i.setRGB(0, 0, w, h, px, 0, w); return new Bitmap(i); }
  public int getWidth() { return img.getWidth(); } public int getHeight() { return img.getHeight(); } public java.awt.image.BufferedImage img; public Bitmap(java.awt.image.BufferedImage i) { img = i; } }
