package com.espressif.ui.activities;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.view.View;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.SeekBar;
import android.widget.TextView;

import androidx.appcompat.app.AppCompatActivity;
import androidx.appcompat.widget.SwitchCompat;

import com.espressif.SmartLightWebClient;
import com.espressif.rainmaker.R;
import com.espressif.ui.widgets.PaintGridView;
import com.espressif.ui.widgets.SmartLightImageConverter;

import java.io.InputStream;

public class ImageUploadActivity extends AppCompatActivity {
    private interface IntUpdate { void set(int value); }
    private interface BoolUpdate { void set(boolean value); }
    private static final int PICK_IMAGE = 102;
    private final SmartLightImageConverter.Options options = new SmartLightImageConverter.Options();
    private Bitmap source;
    private String payload;
    private int revision;
    private TextView status;
    private PaintGridView preview;
    private Button send;
    private String nodeId;

    @Override protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_image_upload);
        nodeId = getIntent().getStringExtra("node_id");
        status = findViewById(R.id.image_status);
        preview = findViewById(R.id.image_preview);
        preview.setEnabled(false);
        send = findViewById(R.id.image_send);
        findViewById(R.id.image_choose).setOnClickListener(v -> chooseImage());
        send.setOnClickListener(v -> upload());
        LinearLayout container = findViewById(R.id.image_options);
        addChoice(container, "Bề rộng tối đa", new String[]{"16 cột", "32 cột"}, 1,
                index -> options.maxWidth = index == 0 ? 16 : 32);
        addChoice(container, "Cách thu nhỏ", new String[]{"Sắc nét", "Mịn"}, 0,
                index -> options.smooth = index == 1);
        addChoice(container, "Số mức màu", new String[]{"Giữ nguyên", "6 mức", "4 mức", "3 mức", "2 mức"}, 0,
                index -> options.levels = new int[]{256, 6, 4, 3, 2}[index]);
        addRange(container, "Ngưỡng nhận màu đen", 0, 200, options.darkThreshold,
                value -> options.darkThreshold = value);
        addToggle(container, "Bỏ nền trắng hoặc xám nhạt", options.removeWhite,
                value -> options.removeWhite = value);
        addToggle(container, "Đổi màu đen thành trắng", options.blackToWhite,
                value -> options.blackToWhite = value);
        addRange(container, "Độ sáng viền trắng", 40, 255, options.whiteLevel,
                value -> options.whiteLevel = value);
        addToggle(container, "Nền trắng", options.whiteBackground,
                value -> options.whiteBackground = value);
        addRange(container, "Độ sáng nền trắng", 20, 255, options.backgroundLevel,
                value -> options.backgroundLevel = value);
        addToggle(container, "Màu rực sáng", options.vivid,
                value -> options.vivid = value);
        addRange(container, "Khoảng cách LED dọc so với ngang (%)", 50, 250, 100,
                value -> options.ratio = value / 100f);
    }

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private TextView label(String text) {
        TextView view = new TextView(this);
        view.setText(text);
        view.setTextColor(Color.rgb(242, 239, 253));
        view.setTextSize(14);
        return view;
    }

    private void addChoice(LinearLayout parent, String title, String[] values, int initial,
                           IntUpdate update) {
        TextView heading = label(title);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.topMargin = dp(14);
        parent.addView(heading, lp);
        Button button = new Button(this);
        final int[] selected = {initial};
        button.setText(values[initial]);
        parent.addView(button, new LinearLayout.LayoutParams(-1, -2));
        button.setOnClickListener(v -> {
            selected[0] = (selected[0] + 1) % values.length;
            button.setText(values[selected[0]]);
            update.set(selected[0]);
            renderPreview();
        });
    }

    private void addToggle(LinearLayout parent, String title, boolean initial,
                           BoolUpdate update) {
        SwitchCompat toggle = new SwitchCompat(this);
        toggle.setText(title);
        toggle.setTextColor(Color.rgb(242, 239, 253));
        toggle.setChecked(initial);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.topMargin = dp(12);
        parent.addView(toggle, lp);
        toggle.setOnCheckedChangeListener((button, checked) -> {
            update.set(checked);
            renderPreview();
        });
    }

    private void addRange(LinearLayout parent, String title, int min, int max, int initial,
                          IntUpdate update) {
        TextView heading = label(title + ": " + initial);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2);
        lp.topMargin = dp(12);
        parent.addView(heading, lp);
        SeekBar slider = new SeekBar(this);
        slider.setMax(max - min);
        slider.setProgress(initial - min);
        parent.addView(slider, new LinearLayout.LayoutParams(-1, -2));
        slider.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                int value = min + progress;
                heading.setText(title + ": " + value);
                update.set(value);
            }
            @Override public void onStartTrackingTouch(SeekBar seekBar) { }
            @Override public void onStopTrackingTouch(SeekBar seekBar) { renderPreview(); }
        });
    }

    private void chooseImage() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("image/*");
        startActivityForResult(intent, PICK_IMAGE);
    }

    @Override protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != PICK_IMAGE || resultCode != Activity.RESULT_OK || data == null || data.getData() == null)
            return;
        Uri uri = data.getData();
        status.setText("Đang đọc ảnh…");
        send.setEnabled(false);
        new Thread(() -> {
            try {
                BitmapFactory.Options bounds = new BitmapFactory.Options();
                bounds.inJustDecodeBounds = true;
                try (InputStream input = getContentResolver().openInputStream(uri)) {
                    BitmapFactory.decodeStream(input, null, bounds);
                }
                if (bounds.outWidth <= 0 || bounds.outHeight <= 0) throw new Exception("Ảnh không hợp lệ");
                BitmapFactory.Options decode = new BitmapFactory.Options();
                decode.inSampleSize = 1;
                while (bounds.outWidth / decode.inSampleSize > 1024
                        || bounds.outHeight / decode.inSampleSize > 1024) decode.inSampleSize *= 2;
                Bitmap bitmap;
                try (InputStream input = getContentResolver().openInputStream(uri)) {
                    bitmap = BitmapFactory.decodeStream(input, null, decode);
                }
                if (bitmap == null) throw new Exception("Không đọc được ảnh");
                runOnUiThread(() -> {
                    source = bitmap;
                    renderPreview();
                });
            } catch (Exception e) {
                runOnUiThread(() -> status.setText(e.getMessage()));
            }
        }).start();
    }

    private SmartLightImageConverter.Options snapshot() {
        SmartLightImageConverter.Options copy = new SmartLightImageConverter.Options();
        copy.maxWidth = options.maxWidth;
        copy.smooth = options.smooth;
        copy.levels = options.levels;
        copy.darkThreshold = options.darkThreshold;
        copy.removeWhite = options.removeWhite;
        copy.blackToWhite = options.blackToWhite;
        copy.whiteLevel = options.whiteLevel;
        copy.whiteBackground = options.whiteBackground;
        copy.backgroundLevel = options.backgroundLevel;
        copy.vivid = options.vivid;
        copy.ratio = options.ratio;
        return copy;
    }

    private void renderPreview() {
        if (source == null) return;
        Bitmap bitmap = source;
        SmartLightImageConverter.Options settings = snapshot();
        int job = ++revision;
        status.setText("Đang tạo ảnh xem trước…");
        send.setEnabled(false);
        new Thread(() -> {
            try {
                String result = SmartLightImageConverter.convert(bitmap, settings);
                runOnUiThread(() -> {
                    if (job != revision || isFinishing()) return;
                    payload = result;
                    preview.fromHex(result);
                    status.setText("Xem trước 32 × 15 điểm. Có thể chỉnh tùy chọn rồi gửi.");
                    send.setEnabled(true);
                });
            } catch (Exception e) {
                runOnUiThread(() -> { if (job == revision) status.setText("Không xử lý được ảnh"); });
            }
        }).start();
    }

    private void upload() {
        if (payload == null) return;
        String data = payload;
        send.setEnabled(false);
        status.setText("Đang gửi ảnh lên đèn…");
        new Thread(() -> {
            try {
                new SmartLightWebClient(this, nodeId).saveImage(data);
                runOnUiThread(() -> {
                    status.setText("Đã gửi ảnh và bật mode Ảnh");
                    send.setEnabled(true);
                });
            } catch (Exception e) {
                runOnUiThread(() -> {
                    status.setText(e.getMessage());
                    send.setEnabled(true);
                });
            }
        }).start();
    }
}
