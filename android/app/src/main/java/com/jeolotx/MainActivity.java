package com.jeolotx;

import android.app.Activity;
import android.graphics.Color;
import android.os.Bundle;
import android.text.InputType;
import android.util.TypedValue;
import android.view.Gravity;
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
 * لا يوجد طرفية خارجية: كل الأوامر تُنفَّذ داخل التطبيق عبر JNI.
 */
public class MainActivity extends Activity {
    static { System.loadLibrary("jeolotx"); }

    private static native String nativeInit(String filesDir);
    private static native String nativeCommand(String command);
    private static native String nativeAbout();

    private TextView output;
    private ScrollView scroller;
    private EditText input;
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private volatile boolean ready = false;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(Color.rgb(9, 14, 27));
        root.setPadding(16, 24, 16, 16);

        TextView title = new TextView(this);
        title.setText("Age of Trade Winds");
        title.setTextColor(Color.rgb(255, 205, 120));
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 22);
        title.setGravity(Gravity.CENTER);
        root.addView(title);

        TextView sub = new TextView(this);
        sub.setText("عصر الرياح التجارية — JEOLOTX ENGINE");
        sub.setTextColor(Color.rgb(150, 180, 210));
        sub.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        sub.setGravity(Gravity.CENTER);
        root.addView(sub);

        output = new TextView(this);
        output.setTextColor(Color.rgb(180, 240, 200));
        output.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        output.setText("جارٍ توليد العالم...\n");

        scroller = new ScrollView(this);
        scroller.setBackgroundColor(Color.rgb(14, 22, 38));
        scroller.addView(output, new ScrollView.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        root.addView(scroller, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        HorizontalScrollView bar = new HorizontalScrollView(this);
        LinearLayout buttons = new LinearLayout(this);
        buttons.setOrientation(LinearLayout.HORIZONTAL);
        String[] quick = {
                "help", "status", "me", "states", "next 1", "next 12", "laws", "tree",
                "techs", "buildlist", "market", "news", "relations", "wars",
                "map", "save game.sav", "load game.sav", "مسح", "عن اللعبة"
        };
        for (final String q : quick) {
            Button b = new Button(this);
            b.setText(q);
            b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
            b.setTextColor(Color.WHITE);
            b.setBackgroundColor(Color.rgb(38, 62, 92));
            b.setOnClickListener(new View.OnClickListener() {
                @Override public void onClick(View v) {
                    if (q.equals("مسح")) {
                        output.setText("");
                    } else if (q.equals("عن اللعبة")) {
                        show(nativeAbout());
                    } else {
                        run(q);
                    }
                }
            });
            buttons.addView(b);
        }
        bar.addView(buttons);
        root.addView(bar);

        LinearLine bottom = new LinearLine(this);
        input = new EditText(this);
        input.setHint("اكتب أمراً... مثال: build 1 0 2");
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
        run("__init__");
    }

    /** صفّ أفقي بسيط (يُعرَّف هنا لتجنّب اعتماد على موارد XML). */
    private static class LinearLine extends LinearLayout {
        LinearLine(android.content.Context c) {
            super(c);
            setOrientation(LinearLayout.HORIZONTAL);
            setGravity(Gravity.CENTER_VERTICAL);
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

    private void run(final String cmd) {
        show("jeolotx> " + cmd + "\n");
        worker.execute(new Runnable() {
            @Override public void run() {
                String result;
                try {
                    if (cmd.equals("__init__")) {
                        result = nativeInit(getFilesDir().getAbsolutePath());
                        ready = true;
                    } else if (!ready) {
                        result = "✗ انتظر حتى يكتمل توليد العالم.\n";
                    } else {
                        result = nativeCommand(cmd);
                    }
                } catch (Throwable t) {
                    result = "✗ " + t + "\n";
                }
                show(result);
            }
        });
    }
}
