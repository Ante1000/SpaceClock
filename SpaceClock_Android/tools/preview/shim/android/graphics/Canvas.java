package android.graphics;
import java.awt.*; import java.awt.geom.*;
public class Canvas {
  public Graphics2D g; java.util.ArrayDeque<AffineTransform> st = new java.util.ArrayDeque<>();
  public Canvas(Graphics2D g) { this.g = g; g.setRenderingHint(RenderingHints.KEY_ANTIALIASING, RenderingHints.VALUE_ANTIALIAS_ON);
    g.setRenderingHint(RenderingHints.KEY_TEXT_ANTIALIASING, RenderingHints.VALUE_TEXT_ANTIALIAS_ON);
    g.setRenderingHint(RenderingHints.KEY_FRACTIONALMETRICS, RenderingHints.VALUE_FRACTIONALMETRICS_ON);
    g.setRenderingHint(RenderingHints.KEY_INTERPOLATION, RenderingHints.VALUE_INTERPOLATION_BICUBIC); }
  public void save() { st.push(g.getTransform()); } public void restore() { g.setTransform(st.pop()); }
  public void translate(float x, float y) { g.translate(x, y); } public void scale(float s, float t) { g.scale(s, t); }
  void setup(Paint p) { g.setColor(new Color((p.color & 0xFFFFFF) | (p.alpha << 24), true));
    g.setStroke(new BasicStroke(p.stroke, p.cap == Paint.Cap.ROUND ? BasicStroke.CAP_ROUND : BasicStroke.CAP_BUTT, BasicStroke.JOIN_ROUND)); }
  public void drawColor(int c) { AffineTransform t = g.getTransform(); g.setTransform(new AffineTransform()); g.setColor(new Color(c, true));
    g.fillRect(0, 0, 100000, 100000); g.setTransform(t); }
  public void drawRect(float l, float t, float r, float b, Paint p) { setup(p); Shape s = new Rectangle2D.Float(l, t, r - l, b - t); if (p.style == Paint.Style.FILL) g.fill(s); else g.draw(s); }
  public void drawRoundRect(RectF r, float rx, float ry, Paint p) { setup(p); Shape s = new RoundRectangle2D.Float(r.left, r.top, r.right - r.left, r.bottom - r.top, 2 * rx, 2 * ry); if (p.style == Paint.Style.FILL) g.fill(s); else g.draw(s); }
  public void drawLine(float x1, float y1, float x2, float y2, Paint p) { setup(p); g.draw(new Line2D.Float(x1, y1, x2, y2)); }
  public void drawCircle(float x, float y, float r, Paint p) { setup(p); Shape s = new Ellipse2D.Float(x - r, y - r, 2 * r, 2 * r); if (p.style == Paint.Style.FILL) g.fill(s); else g.draw(s); }
  public void drawPath(Path pa, Paint p) { setup(p); if (p.style == Paint.Style.FILL) g.fill(pa.p); else g.draw(pa.p); }
  public void drawBitmap(Bitmap b, Rect src, RectF d, Paint p) { g.drawImage(b.img, (int) Math.round(d.left), (int) Math.round(d.top), (int) Math.round(d.right - d.left), (int) Math.round(d.bottom - d.top), null); }
  public void drawBitmap(Bitmap b, float x, float y, Paint p) {
    java.awt.image.BufferedImage s = b.img;
    if (p != null && p.cf != null) { java.awt.image.BufferedImage t = new java.awt.image.BufferedImage(s.getWidth(), s.getHeight(), java.awt.image.BufferedImage.TYPE_INT_ARGB);
      for (int j = 0; j < s.getHeight(); j++) for (int i = 0; i < s.getWidth(); i++) t.setRGB(i, j, (s.getRGB(i, j) & 0xFF000000) | (p.cf.color & 0xFFFFFF)); s = t; }
    g.drawImage(s, Math.round(x), Math.round(y), null); }
  public void drawText(String s, float x, float y, Paint p) { setup(p); g.setFont(p.tf.font.deriveFont(p.size)); g.drawString(s, x, y); }
}
