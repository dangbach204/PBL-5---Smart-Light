package com.espressif.ui.widgets;

import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.graphics.Rect;
import android.graphics.RectF;

/** Converts an image to the 32 × 15 RGB payload expected by /img. */
public final class SmartLightImageConverter {
    public static class Options {
        public int maxWidth = 32;
        public boolean smooth;
        public int levels = 256;
        public int darkThreshold = 70;
        public boolean removeWhite = true;
        public boolean blackToWhite = true;
        public int whiteLevel = 160;
        public boolean whiteBackground;
        public int backgroundLevel = 80;
        public boolean vivid = true;
        public float ratio = 1f;
    }

    private static boolean lightGray(int r, int g, int b) {
        return Math.min(r, Math.min(g, b)) > 150
                && Math.max(r, Math.max(g, b)) - Math.min(r, Math.min(g, b)) < 35;
    }

    private static int clamp(double value) {
        return (int) Math.max(0, Math.min(255, Math.round(value)));
    }

    public static String convert(Bitmap source, Options options) {
        int sw = source.getWidth(), sh = source.getHeight();
        int[] original = new int[sw * sh];
        source.getPixels(original, 0, sw, 0, 0, sw, sh);
        int x0 = sw, y0 = sh, x1 = -1, y1 = -1;
        for (int y = 0; y < sh; y++) for (int x = 0; x < sw; x++) {
            int c = original[y * sw + x];
            if (Color.alpha(c) < 128 || options.removeWhite
                    && lightGray(Color.red(c), Color.green(c), Color.blue(c))) continue;
            x0 = Math.min(x0, x); y0 = Math.min(y0, y);
            x1 = Math.max(x1, x); y1 = Math.max(y1, y);
        }
        if (x1 < 0) { x0 = 0; y0 = 0; x1 = sw - 1; y1 = sh - 1; }
        int cropWidth = x1 - x0 + 1, cropHeight = y1 - y0 + 1;
        float ratio = Math.max(.5f, Math.min(2.5f, options.ratio));
        float scale = Math.min(options.maxWidth / (float) cropWidth, 15f * ratio / cropHeight);
        int width = Math.max(1, Math.min(options.maxWidth, Math.round(cropWidth * scale)));
        int height = Math.max(1, Math.min(15, Math.round(cropHeight * scale / ratio)));
        Bitmap result = Bitmap.createBitmap(32, 15, Bitmap.Config.ARGB_8888);
        Canvas canvas = new Canvas(result);
        Paint drawPaint = new Paint();
        drawPaint.setFilterBitmap(options.smooth);
        canvas.drawBitmap(source, new Rect(x0, y0, x1 + 1, y1 + 1),
                new RectF((32 - width) / 2f, (15 - height) / 2f,
                        (32 + width) / 2f, (15 + height) / 2f), drawPaint);
        int[] pixels = new int[32 * 15];
        result.getPixels(pixels, 0, 32, 0, 0, 32, 15);
        result.recycle();
        char[] digits = "0123456789abcdef".toCharArray();
        char[] output = new char[pixels.length * 6];
        int steps = Math.max(1, options.levels - 1);
        for (int i = 0; i < pixels.length; i++) {
            int c = pixels[i];
            int r = Color.red(c), g = Color.green(c), b = Color.blue(c);
            int hi = Math.max(r, Math.max(g, b)), lo = Math.min(r, Math.min(g, b));
            boolean background = Color.alpha(c) < 128 || options.removeWhite && lightGray(r, g, b);
            if (background) {
                r = g = b = options.whiteBackground ? options.backgroundLevel : 0;
            } else if (hi < options.darkThreshold) {
                r = g = b = options.blackToWhite && !options.whiteBackground ? options.whiteLevel : 0;
            } else {
                if (options.vivid && hi - lo > 60) {
                    double denominator = hi - lo * .8;
                    r = clamp((r - lo * .8) * 255 / denominator);
                    g = clamp((g - lo * .8) * 255 / denominator);
                    b = clamp((b - lo * .8) * 255 / denominator);
                }
                r = clamp(Math.round(r * steps / 255f) * 255f / steps);
                g = clamp(Math.round(g * steps / 255f) * 255f / steps);
                b = clamp(Math.round(b * steps / 255f) * 255f / steps);
                r = clamp(Math.pow(r / 255d, 1.8) * 255);
                g = clamp(Math.pow(g / 255d, 1.8) * 255);
                b = clamp(Math.pow(b / 255d, 1.8) * 255);
            }
            int rgb = (r << 16) | (g << 8) | b;
            for (int j = 0; j < 6; j++) output[i * 6 + j] = digits[(rgb >> (20 - 4 * j)) & 15];
        }
        return new String(output);
    }
}
