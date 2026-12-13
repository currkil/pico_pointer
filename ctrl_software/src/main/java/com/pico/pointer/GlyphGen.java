package com.pico.pointer;

import java.awt.*;
import java.awt.image.BufferedImage;
import java.util.Map;
import java.util.TreeMap;

/**
 * 把汉字渲染成 16x16 点阵（和 tools/gen_cn_font.py 同样的规则）。
 * 用 JDK 自带的 AWT 字体，不需要任何第三方库。
 */
public final class GlyphGen {

    private static final int SIZE = 16;
    private static final int THRESHOLD = 110;

    private static final String[] FONT_NAMES = {
            "SimSun", "宋体", "Microsoft YaHei", "微软雅黑", "SansSerif"
    };

    private static Font pickFont() {
        for (String n : FONT_NAMES) {
            Font f = new Font(n, Font.PLAIN, SIZE);
            if (f.getFamily().equalsIgnoreCase(n)) return f;
        }
        return new Font(Font.SANS_SERIF, Font.PLAIN, SIZE);
    }

    /** 生成一个字的 32 字节点阵（16 行 × 2 字节，MSB 在左） */
    public static byte[] render(char ch) {
        Font font = pickFont();
        BufferedImage img = new BufferedImage(SIZE, SIZE, BufferedImage.TYPE_BYTE_GRAY);
        Graphics2D g = img.createGraphics();
        g.setRenderingHint(RenderingHints.KEY_TEXT_ANTIALIASING, RenderingHints.VALUE_TEXT_ANTIALIAS_ON);
        g.setColor(Color.WHITE);
        g.setFont(font);

        FontMetrics fm = g.getFontMetrics();
        int w = fm.charWidth(ch);
        int x = Math.max(0, (SIZE - w) / 2);
        int y = (SIZE - fm.getHeight()) / 2 + fm.getAscent();
        g.drawString(String.valueOf(ch), x, y);
        g.dispose();

        byte[] out = new byte[32];
        for (int row = 0; row < SIZE; row++) {
            int hi = 0, lo = 0;
            for (int col = 0; col < SIZE; col++) {
                int v = img.getRGB(col, row) & 0xFF;
                if (v >= THRESHOLD) {
                    if (col < 8) hi |= 0x80 >> col;
                    else lo |= 0x80 >> (col - 8);
                }
            }
            out[row * 2] = (byte) hi;
            out[row * 2 + 1] = (byte) lo;
        }
        return out;
    }

    /** 收集一批文字里所有非 ASCII 字符并生成点阵 */
    public static Map<Integer, byte[]> collect(Iterable<String> texts) {
        Map<Integer, byte[]> map = new TreeMap<>();
        for (String s : texts) {
            if (s == null) continue;
            for (int i = 0; i < s.length(); ) {
                int cp = s.codePointAt(i);
                i += Character.charCount(cp);
                if (cp < 0x80) continue;          // ASCII 用内置字库
                if (!map.containsKey(cp)) map.put(cp, render((char) cp));
            }
        }
        return map;
    }
}
