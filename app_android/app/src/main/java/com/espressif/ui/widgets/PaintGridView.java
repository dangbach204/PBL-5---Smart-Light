package com.espressif.ui.widgets;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.util.AttributeSet;
import android.view.MotionEvent;
import android.view.View;

/** Editable 32 × 15 LED image, row-major RGB as used by SmartLight /paint. */
public class PaintGridView extends View {
    public static final int COLUMNS = 32;
    public static final int ROWS = 15;
    private static final int COUNT = COLUMNS * ROWS;
    private final int[] pixels = new int[COUNT];
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private int brush = Color.rgb(255, 59, 59);
    private boolean erasing;
    private int lastCell = -1;
    private Runnable onChanged;

    public PaintGridView(Context context, AttributeSet attrs) {
        super(context, attrs);
        setBackgroundColor(Color.rgb(20, 17, 42));
    }

    public void setBrush(int color) {
        brush = color & 0xFFFFFF;
        erasing = false;
    }

    public void setErasing(boolean value) {
        erasing = value;
    }

    public void setOnChanged(Runnable listener) {
        onChanged = listener;
    }

    public void fill() {
        int color = erasing ? 0 : brush;
        for (int i = 0; i < COUNT; i++) pixels[i] = color;
        invalidate();
        changed();
    }

    public void clear() {
        for (int i = 0; i < COUNT; i++) pixels[i] = 0;
        invalidate();
        changed();
    }

    public String toHex() {
        final char[] hex = "0123456789abcdef".toCharArray();
        char[] out = new char[COUNT * 6];
        for (int i = 0; i < COUNT; i++) {
            int color = pixels[i];
            for (int j = 0; j < 6; j++) out[i * 6 + j] = hex[(color >> (20 - j * 4)) & 15];
        }
        return new String(out);
    }

    public boolean fromHex(String data) {
        if (data == null || data.length() != COUNT * 6) return false;
        int[] parsed = new int[COUNT];
        try {
            for (int i = 0; i < COUNT; i++)
                parsed[i] = Integer.parseInt(data.substring(i * 6, i * 6 + 6), 16);
        } catch (NumberFormatException e) {
            return false;
        }
        System.arraycopy(parsed, 0, pixels, 0, COUNT);
        invalidate();
        return true;
    }

    private void changed() {
        if (onChanged != null) onChanged.run();
    }

    @Override protected void onMeasure(int widthMeasureSpec, int heightMeasureSpec) {
        int width = MeasureSpec.getSize(widthMeasureSpec);
        int height = Math.round(width * ROWS / (float) COLUMNS);
        setMeasuredDimension(width, height);
    }

    @Override protected void onDraw(Canvas canvas) {
        super.onDraw(canvas);
        float cell = getWidth() / (float) COLUMNS;
        float yCell = getHeight() / (float) ROWS;
        for (int i = 0; i < COUNT; i++) {
            boolean lit = pixels[i] != 0;
            paint.setColor(lit ? Color.rgb((pixels[i] >> 16) & 255,
                    (pixels[i] >> 8) & 255, pixels[i] & 255) : Color.rgb(53, 47, 92));
            canvas.drawCircle((i % COLUMNS + .5f) * cell,
                    (i / COLUMNS + .5f) * yCell, Math.min(cell, yCell) * (lit ? .39f : .16f), paint);
        }
    }

    private int cellAt(float x, float y) {
        int col = (int) (x / getWidth() * COLUMNS);
        int row = (int) (y / getHeight() * ROWS);
        return col < 0 || col >= COLUMNS || row < 0 || row >= ROWS ? -1 : row * COLUMNS + col;
    }

    private void stroke(int cell) {
        if (cell < 0) return;
        if (lastCell < 0) lastCell = cell;
        int x0 = lastCell % COLUMNS, y0 = lastCell / COLUMNS;
        int x1 = cell % COLUMNS, y1 = cell / COLUMNS;
        int steps = Math.max(Math.abs(x1 - x0), Math.abs(y1 - y0));
        for (int s = 0; s <= Math.max(steps, 1); s++) {
            int x = Math.round(x0 + (x1 - x0) * s / (float) Math.max(steps, 1));
            int y = Math.round(y0 + (y1 - y0) * s / (float) Math.max(steps, 1));
            pixels[y * COLUMNS + x] = erasing ? 0 : brush;
        }
        lastCell = cell;
        invalidate();
        changed();
    }

    @Override public boolean onTouchEvent(MotionEvent event) {
        if (!isEnabled()) return false;
        switch (event.getActionMasked()) {
            case MotionEvent.ACTION_DOWN:
                getParent().requestDisallowInterceptTouchEvent(true);
                lastCell = -1;
                stroke(cellAt(event.getX(), event.getY()));
                return true;
            case MotionEvent.ACTION_MOVE:
                stroke(cellAt(event.getX(), event.getY()));
                return true;
            case MotionEvent.ACTION_UP:
            case MotionEvent.ACTION_CANCEL:
                lastCell = -1;
                getParent().requestDisallowInterceptTouchEvent(false);
                return true;
        }
        return true;
    }
}
