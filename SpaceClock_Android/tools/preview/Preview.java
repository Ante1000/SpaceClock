import android.graphics.*;
import app.spaceclock.*;
import java.awt.Graphics2D;
import java.awt.image.BufferedImage;
import java.io.File;
import javax.imageio.ImageIO;

public class Preview {
    public static void main(String[] a) throws Exception {
        Typeface tf = new Typeface(java.awt.Font.createFont(java.awt.Font.TRUETYPE_FONT, new File(a[0])));
        Bitmap logo = new Bitmap(ImageIO.read(new File(a[1])));
        Typeface italic = new Typeface(java.awt.Font.createFont(java.awt.Font.TRUETYPE_FONT, new File(a[3])));
        Bitmap egg = new Bitmap(ImageIO.read(new File(a[4])));
        Typeface script = new Typeface(java.awt.Font.createFont(java.awt.Font.TRUETYPE_FONT, new File(a[5])));
        Object r = PreviewHelper.renderer(tf, italic, script, logo, egg);
        String[] names = PreviewHelper.NAMES;
        for (int i = 0; i < names.length; i++) {
            Object m = PreviewHelper.model(i);
            BufferedImage img = new BufferedImage(1920 / 2, 864 / 2, BufferedImage.TYPE_INT_RGB);   // 20:9 like the S20 Ultra in landscape
            Graphics2D g = img.createGraphics();
            PreviewHelper.draw(r, new Canvas(g), img.getWidth(), img.getHeight(), m);
            g.dispose();
            ImageIO.write(img, "png", new File(a[2] + "/prev_" + names[i] + ".png"));
        }
        System.out.println("ok");
    }
}
