package com.kai.lobby;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.ColorDrawable;
import android.graphics.drawable.GradientDrawable;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.method.ScrollingMovementMethod;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.FrameLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;

/**
 * AzusaBA 桌面入口（点桌面图标进来的就是这一页）。
 *
 * 这一页负责三件事，全部在 APP 界面里完成：
 *   1. 进入时弹公告 —— 正文来自 NOTICE_URL，弹窗底部有【确定】和【加群】
 *      两个按钮（加群跳 QQ_GROUP_URL）。
 *   2. 选择运行模式 —— 【手机端】保持音量键唤起；【PC端】进游戏后自动开面板。
 *   3. 一键打开蔚蓝档案。
 *
 * 模式写三处，保证游戏进程一定读得到：
 *   - SharedPreferences("azusa").mode      → 注入进程用 XSharedPreferences 读（LSPosed 标准通道）
 *   - /sdcard/Azusa/mode.txt               → 公共目录兜底
 *   - 自己的 files/azusa_mode.txt          → 本 APP 自读
 */
public class LauncherActivity extends Activity {

    private static final String TARGET_PKG = "com.RoamingStar.BlueArchive";

    // ===== 请按需替换为你的地址 =====
    // 公告文本地址（UTF-8 纯文本），留空则每次进入都会提示拉取失败
    private static final String NOTICE_URL = "https://example.com/notice.txt";
    // 「加群」按钮跳转地址
    private static final String QQ_GROUP_URL = "https://example.com/join-group";

    // ===== 统计上报（启动次数 / 使用人数 / 在线人数）=====
    // 启动统计接口，留空 = 完全不上报（开源版本默认关闭）
    static final String STATS_URL   = "";
    // 必须和后台的 API_TOKEN 一致；留空 = 不校验
    static final String STATS_TOKEN = "";
    // 当前辅助版本（同时用于上报和界面显示）
    static final String APP_VERSION = "5.2.5";

    static final String PREFS = "azusa";
    static final String KEY_MODE = "mode";
    static final String KEY_DEVICE = "device_id";
    private static final String MODE_PHONE = "phone";
    private static final String MODE_PC = "pc";

    private TextView mPhone;
    private TextView mPc;
    private TextView mModeHint;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setTitle("AzusaBA");

        requestStoragePermission();
        reportLaunch();

        FrameLayout root = new FrameLayout(this);

        // ---------------- 背景图 ----------------
        ImageView bg = new ImageView(this);
        try {
            int id = getResources().getIdentifier("app_bg", "drawable", getPackageName());
            if (id != 0) bg.setImageResource(id);
        } catch (Throwable ignored) {
        }
        bg.setScaleType(ImageView.ScaleType.CENTER_CROP);
        root.addView(bg, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        // 压暗，保证文字可读
        View veil = new View(this);
        veil.setBackgroundColor(Color.argb(140, 0, 0, 0));
        root.addView(veil, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        // ---------------- 内容 ----------------
        ScrollView scroll = new ScrollView(this);
        LinearLayout col = new LinearLayout(this);
        col.setOrientation(LinearLayout.VERTICAL);
        col.setPadding(dp(24), dp(40), dp(24), dp(32));
        scroll.addView(col, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        root.addView(scroll, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.MATCH_PARENT));

        TextView title = new TextView(this);
        title.setText("AzusaBA");
        title.setTextSize(TypedValue.COMPLEX_UNIT_SP, 38);
        title.setTextColor(Color.WHITE);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setGravity(Gravity.CENTER);
        col.addView(title);

        TextView sub = new TextView(this);
        sub.setText("AzusaBA辅助 · v" + APP_VERSION);
        sub.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        sub.setTextColor(Color.parseColor("#D9FFFFFF"));
        sub.setGravity(Gravity.CENTER);
        sub.setPadding(0, dp(6), 0, dp(34));
        col.addView(sub);

        // ----- 运行模式：手机端 / PC端 -----
        TextView modeHead = new TextView(this);
        modeHead.setText("运行模式");
        modeHead.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        modeHead.setTextColor(Color.parseColor("#B3FFFFFF"));
        modeHead.setPadding(dp(4), 0, 0, dp(10));
        col.addView(modeHead);

        mPhone = makeCard("手机端", "按【音量−】键唤起面板");
        mPc = makeCard("PC端", "进游戏后自动弹出面板");
        LinearLayout row = new LinearLayout(this);
        row.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams lpL = new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        lpL.rightMargin = dp(10);
        LinearLayout.LayoutParams lpR = new LinearLayout.LayoutParams(0,
                ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        row.addView(mPhone, lpL);
        row.addView(mPc, lpR);
        LinearLayout.LayoutParams rowLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        rowLp.bottomMargin = dp(8);
        col.addView(row, rowLp);

        mPhone.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) { chooseMode(MODE_PHONE); }
        });
        mPc.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) { chooseMode(MODE_PC); }
        });

        mModeHint = new TextView(this);
        mModeHint.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        mModeHint.setTextColor(Color.parseColor("#A6FFFFFF"));
        mModeHint.setGravity(Gravity.CENTER);
        mModeHint.setPadding(0, dp(4), 0, dp(26));
        col.addView(mModeHint);

        // ----- 打开蔚蓝档案 -----
        TextView open = makePrimary("打开蔚蓝档案");
        LinearLayout.LayoutParams olp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(56));
        olp.bottomMargin = dp(14);
        col.addView(open, olp);
        open.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) { launchGame(); }
        });

        // ----- 再弹一次公告 -----
        TextView again = makeCard("查看公告", "重新拉取并显示当前公告");
        LinearLayout.LayoutParams alp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        alp.bottomMargin = dp(24);
        col.addView(again, alp);
        again.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) { fetchNotice(true); }
        });

        TextView foot = new TextView(this);
        foot.setText("AzusaBA辅助 · 仅供学习研究，请勿倒卖");
        foot.setTextSize(TypedValue.COMPLEX_UNIT_SP, 11);
        foot.setTextColor(Color.parseColor("#99FFFFFF"));
        foot.setGravity(Gravity.CENTER);
        col.addView(foot);

        setContentView(root);

        refreshModeUi();

        // 进入 APP 就拉公告并弹出
        fetchNotice(false);
    }

    /* ==================== 公告 ==================== */

    // ===================== 启动上报 =====================

    /** 设备唯一 ID：优先 ANDROID_ID，取不到就用随机串并持久化，保证同一台机永远同一个值 */
    private String deviceId() {
        SharedPreferences sp = getSharedPreferences(PREFS, MODE_PRIVATE);
        String id = sp.getString(KEY_DEVICE, null);
        if (id != null && id.length() > 0) return id;

        try {
            id = android.provider.Settings.Secure.getString(
                    getContentResolver(), android.provider.Settings.Secure.ANDROID_ID);
        } catch (Throwable ignored) {
        }
        if (id == null || id.length() == 0 || "9774d56d682e549c".equals(id)) {
            id = "r" + Long.toHexString(System.currentTimeMillis())
                    + Integer.toHexString(new java.util.Random().nextInt());
        }
        sp.edit().putString(KEY_DEVICE, id).apply();
        return id;
    }

    /** 上报一次启动。失败什么都不做（绝不打扰用户、不阻塞界面） */
    private void reportLaunch() {
        if (STATS_URL == null || STATS_URL.length() == 0) return;
        final String device = deviceId();
        final String model = android.os.Build.MODEL == null ? "" : android.os.Build.MODEL;
        new Thread(new Runnable() {
            @Override
            public void run() {
                HttpURLConnection c = null;
                try {
                    String url = STATS_URL
                            + "?device=" + android.net.Uri.encode(device)
                            + "&version=" + android.net.Uri.encode(APP_VERSION)
                            + "&model=" + android.net.Uri.encode(model)
                            + "&token=" + android.net.Uri.encode(STATS_TOKEN);
                    c = (HttpURLConnection) new URL(url).openConnection();
                    c.setConnectTimeout(6000);
                    c.setReadTimeout(6000);
                    c.setRequestMethod("GET");
                    c.setRequestProperty("User-Agent", "AzusaBA/" + APP_VERSION);
                    int code = c.getResponseCode();
                    if (code == 200) {
                        InputStream in = c.getInputStream();
                        ByteArrayOutputStream bo = new ByteArrayOutputStream();
                        byte[] buf = new byte[512];
                        int n;
                        while ((n = in.read(buf)) > 0) bo.write(buf, 0, n);
                        in.close();
                        android.util.Log.i("AzusaBA", "上报成功: " + bo.toString("UTF-8"));
                    } else {
                        android.util.Log.w("AzusaBA", "上报返回 HTTP " + code);
                    }
                } catch (Throwable e) {
                    android.util.Log.w("AzusaBA", "上报失败(忽略): " + e);
                } finally {
                    if (c != null) c.disconnect();
                }
            }
        }, "azusa-report").start();
    }

    /** @param force true = 用户主动点「查看公告」，网络失败也给个提示 */
    private void fetchNotice(final boolean force) {
        new Thread(new Runnable() {
            @Override public void run() {
                String body = null;
                try {
                    HttpURLConnection c = (HttpURLConnection) new URL(NOTICE_URL).openConnection();
                    c.setConnectTimeout(8000);
                    c.setReadTimeout(8000);
                    c.setRequestMethod("GET");
                    c.setUseCaches(false);
                    c.setRequestProperty("Cache-Control", "no-cache");
                    c.setRequestProperty("User-Agent", "AzusaBA/" + android.os.Build.MODEL);
                    if (c.getResponseCode() == 200) {
                        InputStream in = c.getInputStream();
                        ByteArrayOutputStream bos = new ByteArrayOutputStream();
                        byte[] buf = new byte[2048];
                        int n;
                        while ((n = in.read(buf)) > 0 && bos.size() < 16384) bos.write(buf, 0, n);
                        in.close();
                        body = new String(bos.toByteArray(), "UTF-8");
                    }
                    c.disconnect();
                } catch (Throwable ignored) {
                }
                final String text = (body != null && body.trim().length() > 0)
                        ? body : "公告拉取失败，请检查网络后点「查看公告」重试。";
                new Handler(Looper.getMainLooper()).post(new Runnable() {
                    @Override public void run() {
                        showNotice(text);
                    }
                });
            }
        }).start();
    }

    private void showNotice(String body) {
        if (isFinishing()) return;

        LinearLayout box = new LinearLayout(this);
        box.setOrientation(LinearLayout.VERTICAL);
        GradientDrawable cardBg = new GradientDrawable();
        cardBg.setColor(Color.WHITE);
        cardBg.setCornerRadius(dp(20));
        box.setBackground(cardBg);
        box.setPadding(dp(22), dp(20), dp(22), dp(20));

        TextView head = new TextView(this);
        head.setText("公告");
        head.setTextSize(TypedValue.COMPLEX_UNIT_SP, 20);
        head.setTextColor(Color.parseColor("#1F2430"));
        head.setTypeface(Typeface.DEFAULT_BOLD);
        box.addView(head);

        TextView bodyView = new TextView(this);
        bodyView.setText(body);
        bodyView.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        bodyView.setTextColor(Color.parseColor("#3A3F4A"));
        bodyView.setLineSpacing(dp(5), 1.0f);
        bodyView.setPadding(0, dp(14), 0, dp(18));
        bodyView.setMaxHeight(dp(360));
        bodyView.setMovementMethod(new ScrollingMovementMethod());
        box.addView(bodyView, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        // 两个按钮：加群 / 确定
        LinearLayout btns = new LinearLayout(this);
        btns.setOrientation(LinearLayout.HORIZONTAL);
        LinearLayout.LayoutParams l1 = new LinearLayout.LayoutParams(0,
                dp(50), 1f);
        l1.rightMargin = dp(10);
        LinearLayout.LayoutParams l2 = new LinearLayout.LayoutParams(0, dp(50), 1f);

        final AlertDialog dialog = new AlertDialog.Builder(this).setView(box).create();
        try {
            if (dialog.getWindow() != null) {
                dialog.getWindow().setBackgroundDrawable(new ColorDrawable(Color.TRANSPARENT));
            }
        } catch (Throwable ignored) {
        }

        TextView join = solidButton("加群", "#2F80ED");
        join.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                try {
                    Intent i = new Intent(Intent.ACTION_VIEW, android.net.Uri.parse(QQ_GROUP_URL));
                    i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    startActivity(i);
                } catch (Throwable ignored) {
                }
            }
        });

        TextView ok = solidButton("确定", "#FF8AB2");
        ok.setOnClickListener(new View.OnClickListener() {
            @Override public void onClick(View v) {
                try { dialog.dismiss(); } catch (Throwable ignored) {}
            }
        });

        btns.addView(join, l1);
        btns.addView(ok, l2);
        box.addView(btns);

        dialog.setCancelable(false);
        dialog.setCanceledOnTouchOutside(false);
        try {
            dialog.show();
        } catch (Throwable ignored) {
        }
    }

    /* ==================== 运行模式 ==================== */

    private void chooseMode(String mode) {
        saveMode(mode);
        refreshModeUi();
    }

    private void saveMode(String mode) {
        boolean ok = false;
        String why = "";

        // 1) LSPosed 标准通道：注入进程用 XSharedPreferences 读这个。
        //    关键：必须调 makeWorldReadable()，否则 prefs 目录是 700、
        //    游戏进程（另一个 uid）根本进不去 —— 这就是 PC 模式一直不生效的根因。
        try {
            SharedPreferences sp = getSharedPreferences(PREFS, MODE_PRIVATE);
            ok = sp.edit().putString(KEY_MODE, mode).commit();
            if (!ok) why = "prefs提交失败";
        } catch (Throwable t) {
            why = "prefs:" + t;
        }
        try {
            de.robv.android.xposed.XSharedPreferences xsp =
                    new de.robv.android.xposed.XSharedPreferences("io.github.wooumj.azusaba", PREFS);
            xsp.makeWorldReadable();
            xsp.reload();
            if (mode.equals(xsp.getString(KEY_MODE, null))) ok = true;
        } catch (Throwable t) {
            why += " worldReadable:" + t.getClass().getSimpleName();
        }
        // 目录也要放开执行位，否则文件可读也没用
        try {
            File base = getFilesDir().getParentFile();
            File spDir = new File(base, "shared_prefs");
            spDir.setExecutable(true, false);
            spDir.setReadable(true, false);
            base.setExecutable(true, false);
            File spf = new File(spDir, PREFS + ".xml");
            if (spf.exists()) spf.setReadable(true, false);
        } catch (Throwable ignored) {
        }

        // 2) 直接写进「游戏自己的外部私有目录」—— 这是游戏进程一定能读到的地方。
        //    之前只写 /sdcard/Azusa/mode.txt，实测游戏进程（uid u0_a391）读不到：
        //    该文件是 660 u0_a279:media_rw，而 /sdcard 是 FUSE，chmod 改不动。
        boolean gameOk = false;
        String[] gamePkgs = {
                TARGET_PKG,
                "com.RoamingStar.BlueArchive.bilibili",
                "com.nexon.bluearchive",
                "com.YostarJP.BlueArchive",
        };
        for (String pkg : gamePkgs) {
            try {
                File dir = new File("/sdcard/Android/data/" + pkg + "/files");
                if (!dir.exists()) dir.mkdirs();
                if (!dir.isDirectory()) continue;
                File f = new File(dir, "azusa_mode.txt");
                FileOutputStream fos = new FileOutputStream(f, false);
                fos.write(mode.getBytes("UTF-8"));
                fos.close();
                try { f.setReadable(true, false); } catch (Throwable ignored) {}
                if (f.exists() && f.length() > 0) {
                    gameOk = true;
                    ok = true;
                }
            } catch (Throwable t) {
                why += " " + pkg + ":" + t.getClass().getSimpleName();
            }
        }

        // 3) 公共目录兜底（对部分设备仍有效）
        try {
            File dir = new File("/sdcard/Azusa");
            if (!dir.exists()) dir.mkdirs();
            File f = new File(dir, "mode.txt");
            FileOutputStream fos = new FileOutputStream(f, false);
            fos.write(mode.getBytes("UTF-8"));
            fos.close();
        } catch (Throwable ignored) {
        }

        // 4) 自己的 files 目录
        try {
            FileOutputStream fos = new FileOutputStream(new File(getFilesDir(), "azusa_mode.txt"));
            fos.write(mode.getBytes("UTF-8"));
            fos.close();
        } catch (Throwable ignored) {
        }

        // 全部通道都失败时明确告诉用户，不要静默
        if (!ok) {
            android.widget.Toast.makeText(this,
                    "模式保存失败（" + why + "）\n游戏可能读不到选择",
                    android.widget.Toast.LENGTH_LONG).show();
        }
    }

    /* ==================== 权限 ==================== */

    private void requestStoragePermission() {
        try {
            if (android.os.Build.VERSION.SDK_INT < 23) return;
            if (checkSelfPermission("android.permission.WRITE_EXTERNAL_STORAGE")
                    == android.content.pm.PackageManager.PERMISSION_GRANTED) {
                return;
            }
            requestPermissions(new String[]{
                    "android.permission.WRITE_EXTERNAL_STORAGE",
                    "android.permission.READ_EXTERNAL_STORAGE"}, 1001);
        } catch (Throwable ignored) {
        }
    }

    @Override
    public void onRequestPermissionsResult(int code, String[] perms, int[] granted) {
        super.onRequestPermissionsResult(code, perms, granted);
        if (code == 1001) {
            // 授权后把当前模式补写一次，避免第一次选择丢失
            saveMode(loadMode());
            refreshModeUi();
        }
    }

    private String loadMode() {
        try {
            SharedPreferences sp = getSharedPreferences(PREFS, MODE_PRIVATE);
            String m = sp.getString(KEY_MODE, MODE_PHONE);
            if (m != null && m.length() > 0) return m;
        } catch (Throwable ignored) {
        }
        return MODE_PHONE;
    }

    private void refreshModeUi() {
        String mode = loadMode();
        boolean pc = MODE_PC.equals(mode);
        mPhone.setBackground(cardBg(!pc));
        mPc.setBackground(cardBg(pc));
        mPhone.setTextColor(pc ? Color.parseColor("#B3FFFFFF") : Color.WHITE);
        mPc.setTextColor(pc ? Color.WHITE : Color.parseColor("#B3FFFFFF"));
        mModeHint.setText(pc
                ? "当前：PC端 —— 进游戏后自动弹出面板"
                : "当前：手机端 —— 按【音量−】键唤起面板");
    }

    /* ==================== 打开游戏 ==================== */

    private void launchGame() {
        String[] pkgs = {
                TARGET_PKG,
                "com.RoamingStar.BlueArchive.bilibili",
                "com.nexon.bluearchive",
                "com.YostarJP.BlueArchive",
        };
        for (String p : pkgs) {
            try {
                Intent i = getPackageManager().getLaunchIntentForPackage(p);
                if (i != null) {
                    i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    startActivity(i);
                    return;
                }
            } catch (Throwable ignored) {
            }
        }
        android.widget.Toast.makeText(this, "未找到蔚蓝档案，请先安装",
                android.widget.Toast.LENGTH_LONG).show();
    }

    /* ==================== UI 小工具 ==================== */

    private TextView makeCard(String main, String desc) {
        TextView tv = new TextView(this);
        tv.setText(main + "\n" + desc);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 15);
        tv.setTextColor(Color.WHITE);
        tv.setGravity(Gravity.CENTER);
        tv.setLineSpacing(dp(4), 1.0f);
        tv.setPadding(dp(12), dp(16), dp(12), dp(16));
        tv.setBackground(cardBg(false));
        return tv;
    }

    private TextView makePrimary(String label) {
        TextView tv = new TextView(this);
        tv.setText(label);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 17);
        tv.setTextColor(Color.WHITE);
        tv.setGravity(Gravity.CENTER);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        GradientDrawable g = new GradientDrawable();
        g.setCornerRadius(dp(16));
        g.setColor(Color.parseColor("#E62F80ED"));
        tv.setBackground(g);
        return tv;
    }

    private TextView solidButton(String label, String color) {
        TextView tv = new TextView(this);
        tv.setText(label);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 16);
        tv.setTextColor(Color.WHITE);
        tv.setGravity(Gravity.CENTER);
        tv.setTypeface(Typeface.DEFAULT_BOLD);
        GradientDrawable g = new GradientDrawable();
        g.setCornerRadius(dp(14));
        g.setColor(Color.parseColor(color));
        tv.setBackground(g);
        return tv;
    }

    private GradientDrawable cardBg(boolean selected) {
        GradientDrawable g = new GradientDrawable();
        g.setCornerRadius(dp(16));
        g.setColor(selected ? Color.parseColor("#CC2F80ED") : Color.parseColor("#66000000"));
        g.setStroke(dp(selected ? 2 : 1),
                selected ? Color.parseColor("#FF2F80ED") : Color.parseColor("#4DFFFFFF"));
        return g;
    }

    private int dp(int v) {
        return (int) TypedValue.applyDimension(
                TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics());
    }
}
