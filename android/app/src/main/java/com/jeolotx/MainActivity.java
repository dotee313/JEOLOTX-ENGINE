package com.jeolotx;

import android.app.Activity;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.Paint;
import android.os.Bundle;
import android.text.InputType;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.EditText;
import android.widget.HorizontalScrollView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

/**
 * واجهة أندرويد للعبة Age of Trade Winds.
 * خريطة 2D تفاعلية (سحب/تكبير/نقر) فوق محرك C++ نفسه عبر JNI،
 * مع إبقاء سجل الأوامر النصية في الأسفل.
 */
public class MainActivity extends Activity {
    static { System.loadLibrary("jeolotx"); }

    private static native String nativeInit(String filesDir);
    private static native String nativeCommand(String command);
    private static native String nativeAbout();
    private static native int nativeMapWidth();
    private static native int nativeMapHeight();
    private static native byte[] nativeMapPng();
    private static native int nativeProvAt(int px, int py);
    private static native int[] nativeProvCenter(int pid);
    private static native int nativeProvState(int pid);
    private static native String nativeProvinceInfo(int pid);

    private final Object lock = new Object();
    private final ExecutorService worker = Executors.newSingleThreadExecutor();

    private TextView output;
    private TextView info;
    private ScrollView scroller;
    private EditText input;
    private MapView map;
    private volatile boolean ready = false;
    private int selectedProv = -1;
    private int selectedState = -1;

    // ------------------------------------------------------------------------
    // تغليف كل استدعاءات JNI بقفل واحد لتفادي التزامن بين الخيطين
    // ------------------------------------------------------------------------
    private String init(String dir) { synchronized (lock) { return nativeInit(dir); } }
    private String cmd(String s) { synchronized (lock) { return nativeCommand(s); } }
    private String about() { synchronized (lock) { return nativeAbout(); } }
    private byte[] mapPng() { synchronized (lock) { return nativeMapPng(); } }
    private int provAt(int x, int y) { synchronized (lock) { return nativeProvAt(x, y); } }
    private int provState(int p) { synchronized (lock) { return nativeProvState(p); } }
    private int[] provCenter(int p) { synchronized (lock) { return nativeProvCenter(p); } }
    private String provInfo(int p) { synchronized (lock) { return nativeProvinceInfo(p); } }

    private int dp(int v) {
        return Math.round(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v,
                getResources().getDisplayMetrics()));
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(Color.rgb(9, 14, 27));
        root.setPadding(dp(10), dp(18), dp(10), dp(10));

        TextView title = new TextView(this);
        title.setText("Age of Trade Winds");
        title.setTextColor(Color.rgb(255, 205, 120));
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        title.setGravity(Gravity.CENTER);
        root.addView(title);

        TextView sub = new TextView(this);
        sub.setText("عصر الرياح التجارية — خريطة 2D تفاعلية");
        sub.setTextColor(Color.rgb(150, 180, 210));
        sub.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        sub.setGravity(Gravity.CENTER);
        root.addView(sub);

        // الخريطة
        map = new MapView(this);
        map.setBackgroundColor(Color.rgb(12, 24, 40));
        root.addView(map, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 3.2f));

        // لوحة معلومات الإقليم المختار
        info = new TextView(this);
        info.setText("اضغط على أي إقليم في الخريطة لعرض معلوماته.");
        info.setTextColor(Color.rgb(255, 232, 190));
        info.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        info.setBackgroundColor(Color.rgb(20, 34, 54));
        info.setPadding(dp(8), dp(6), dp(8), dp(6));
        info.setMinHeight(dp(64));
        root.addView(info, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        root.addView(spacer(dp(6)));

        // سجل الأوامر
        output = new TextView(this);
        output.setTextColor(Color.rgb(180, 240, 200));
        output.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        output.setText("جارٍ توليد العالم...\n");
        scroller = new ScrollView(this);
        scroller.setBackgroundColor(Color.rgb(14, 22, 38));
        scroller.addView(output, new ScrollView.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        root.addView(scroller, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1.25f));

        // أزرار سريعة
        HorizontalScrollView bar = new HorizontalScrollView(this);
        LinearLayout buttons = new LinearLayout(this);
        buttons.setOrientation(LinearLayout.HORIZONTAL);
        String[] quick = {
                "help", "status", "next 1", "next 12", "market", "laws", "techs",
                "buildlist", "news", "wars", "map", "استعمار", "تحديث", "مسح", "عن اللعبة"
        };
        for (final String q : quick) {
            Button b = new Button(this);
            b.setText(q);
            b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
            b.setTextColor(Color.WHITE);
            b.setBackgroundColor(Color.rgb(38, 62, 92));
            b.setOnClickListener(new View.OnClickListener() {
                @Override public void onClick(View v) { onQuick(q); }
            });
            buttons.addView(b);
        }
        bar.addView(buttons);
        root.addView(bar);

        // إدخال الأوامر
        LinearLine bottom = new LinearLine(this);
        input = new EditText(this);
        input.setHint("اكتب أمراً... مثال: colonize 12");
        input.setTextColor(Color.WHITE);
        input.setHintTextColor(Color.rgb(140, 150, 170));
        input.setInputType(InputType.TYPE_CLASS_TEXT);
        bottom.addView(input, new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        Button go = new Button(this);
        go.setText("تشغيل");
        go.setTextColor(Color.WHITE);
        go.setBackgroundColor(Color.rgb(46, 120, 90));
        go.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                String s = input.getText().toString().trim();
                if (!s.isEmpty()) { run(s); input.setText(""); }
            }
        });
        bottom.addView(go);
        root.addView(bottom);

        setContentView(root);

        map.tap = new MapView.TapListener() {
            @Override public void onTap(float x, float y) {
                float[] p = map.toImage(x, y);
                int pid = provAt((int) p[0], (int) p[1]);
                if (pid < 0) {
                    showInfo("🌊 بحر أو مياه — اختر إقليماً برياً.");
                    return;
                }
                selectedProv = pid;
                selectedState = provState(pid);
                int[] c = provCenter(pid);
                if (c != null) map.setSelection(c[0], c[1]);
                showInfo(provInfo(pid));
            }
        };

        run("__init__");
    }

    private View spacer(int h) {
        View v = new View(this);
        v.setLayoutParams(new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, h));
        return v;
    }

    private void onQuick(String q) {
        if (q.equals("مسح")) {
            output.setText("");
        } else if (q.equals("عن اللعبة")) {
            show(about());
        } else if (q.equals("تحديث")) {
            refreshMap();
        } else if (q.equals("استعمار")) {
            if (selectedState < 0) showInfo("اختر إقليماً أولاً بالضغط على الخريطة.");
            else run("colonize " + selectedState);
        } else {
            run(q);
        }
    }

    private void show(final String text) {
        if (text == null || text.isEmpty()) return;
        runOnUiThread(new Runnable() {
            @Override public void run() {
                output.append(text);
                if (!text.endsWith("\n")) output.append("\n");
                scroller.fullScroll(View.FOCUS_DOWN);
            }
        });
    }

    private void showInfo(final String text) {
        if (text == null) return;
        runOnUiThread(new Runnable() {
            @Override public void run() { info.setText(text); }
        });
    }

    private void refreshMap() {
        worker.execute(new Runnable() {
            @Override public void run() {
                byte[] png = mapPng();
                if (png == null) return;
                final Bitmap bmp = BitmapFactory.decodeByteArray(png, 0, png.length);
                if (bmp != null) runOnUiThread(new Runnable() {
                    @Override public void run() { map.setBitmap(bmp); }
                });
            }
        });
    }

    private void run(final String command) {
        show("jeolotx> " + command + "\n");
        worker.execute(new Runnable() {
            @Override public void run() {
                String result;
                try {
                    if (command.equals("__init__")) {
                        result = init(getFilesDir().getAbsolutePath());
                        ready = true;
                    } else if (!ready) {
                        result = "✗ انتظر حتى يكتمل توليد العالم.\n";
                    } else {
                        result = cmd(command);
                    }
                } catch (Exception e) {
                    result = "✗ " + e.getMessage() + "\n";
                }
                final String r = result;
                show(r);
                refreshMap();   // الحدود/الألوان قد تتغير بعد أي أمر
            }
        });
    }

    // ------------------------------------------------------------------------
    // عرض الخريطة: سحب بإصبع، تكبير بإصبعين، نقر لاختيار إقليم
    // ------------------------------------------------------------------------
    private static class MapView extends View {
        interface TapListener { void onTap(float x, float y); }

        TapListener tap;
        private Bitmap bmp;
        private float scale = 1f, tx = 0f, ty = 0f;
        private float lastX, lastY, startScale, startDist, midX, midY;
        private int mode = 0;
        private boolean moved = false;
        private int selX = -1, selY = -1;
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Paint selPaint = new Paint(Paint.ANTI_ALIAS_FLAG);

        MapView(Activity a) {
            super(a);
            selPaint.setColor(Color.rgb(255, 215, 90));
            selPaint.setStyle(Paint.Style.STROKE);
            selPaint.setStrokeWidth(3f);
        }

        void setBitmap(Bitmap b) { bmp = b; fit(); invalidate(); }
        void setSelection(int x, int y) { selX = x; selY = y; invalidate(); }

        void fit() {
            if (bmp == null || getWidth() == 0 || getHeight() == 0) return;
            float s = Math.min((float) getWidth() / bmp.getWidth(),
                    (float) getHeight() / bmp.getHeight()) * 0.96f;
            scale = Math.max(0.1f, s);
            tx = (getWidth() - bmp.getWidth() * scale) / 2f;
            ty = (getHeight() - bmp.getHeight() * scale) / 2f;
            invalidate();
        }

        float[] toImage(float x, float y) {
            return new float[]{(x - tx) / scale, (y - ty) / scale};
        }

        private float dist(MotionEvent e) {
            float dx = e.getX(0) - e.getX(1);
            float dy = e.getY(0) - e.getY(1);
            return (float) Math.sqrt(dx * dx + dy * dy);
        }

        private static float clamp(float v, float lo, float hi) {
            return Math.max(lo, Math.min(hi, v));
        }

        @Override protected void onSizeChanged(int w, int h, int oldw, int oldh) {
            super.onSizeChanged(w, h, oldw, oldh);
            fit();
        }

        @Override protected void onDraw(Canvas c) {
            super.onDraw(c);
            if (bmp == null) return;
            c.save();
            c.translate(tx, ty);
            c.scale(scale, scale);
            c.drawBitmap(bmp, 0f, 0f, paint);
            if (selX >= 0) {
                c.drawCircle(selX, selY, Math.max(6f, 10f / scale), selPaint);
            }
            c.restore();
        }

        @Override public boolean onTouchEvent(MotionEvent e) {
            int a = e.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN) {
                mode = 1;
                lastX = e.getX(); lastY = e.getY();
                moved = false;
                return true;
            }
            if (a == MotionEvent.ACTION_POINTER_DOWN) {
                mode = 2;
                startScale = scale;
                startDist = Math.max(1f, dist(e));
                midX = (e.getX(0) + e.getX(1)) / 2f;
                midY = (e.getY(0) + e.getY(1)) / 2f;
                moved = true;
                return true;
            }
            if (a == MotionEvent.ACTION_MOVE) {
                if (mode == 2 && e.getPointerCount() >= 2) {
                    float ns = clamp(startScale * dist(e) / startDist, 0.25f, 10f);
                    float ix = (midX - tx) / startScale;
                    float iy = (midY - ty) / startScale;
                    scale = ns;
                    tx = midX - ix * scale;
                    ty = midY - iy * scale;
                } else if (mode == 1) {
                    float dx = e.getX() - lastX;
                    float dy = e.getY() - lastY;
                    if (Math.abs(dx) + Math.abs(dy) > 3f) moved = true;
                    tx += dx; ty += dy;
                    lastX = e.getX(); lastY = e.getY();
                }
                invalidate();
                return true;
            }
            if (a == MotionEvent.ACTION_UP) {
                if (mode == 1 && !moved && tap != null) tap.onTap(e.getX(), e.getY());
                mode = 0;
                return true;
            }
            if (a == MotionEvent.ACTION_POINTER_UP || a == MotionEvent.ACTION_CANCEL) {
                mode = e.getPointerCount() > 1 ? 2 : 0;
                return true;
            }
            return true;
        }
    }

    private static class LinearLine extends LinearLayout {
        LinearLine(android.content.Context c) {
            super(c);
            setOrientation(LinearLayout.HORIZONTAL);
            setGravity(Gravity.CENTER_VERTICAL);
        }
    }
}
