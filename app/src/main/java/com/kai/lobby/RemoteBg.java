package com.kai.lobby;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;

import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;

/**
 * 远程背景图拉取。
 *
 * 在后台线程下载 jpg → BitmapFactory 
 */
public final class RemoteBg {

    /** 内置背景图地址（可替换为自己的 HTTPS 地址） */
    private static final String DEFAULT_URL =
            "https://example.com/background.jpg";

    private static final int CONNECT_TIMEOUT = 8000;
    private static final int READ_TIMEOUT = 10000;
    private static final int MAX_DIM = 2048;            // 防超大图吃爆内存
    private static final long MIN_INTERVAL = 60_000L;   // 60 秒内不重复拉

    private static volatile long sLastFetch = 0L;
    private static volatile boolean sBusy = false;

    private RemoteBg() {
    }

    /** 取当前生效的 URL（优先外部配置文件，其次硬编码） */
    public static String url() {
        try {
            android.content.Context c = Bridge.context();
            if (c != null) {
                java.io.File ext = c.getExternalFilesDir(null);
                if (ext != null) {
                    java.io.File f = new java.io.File(ext, "azusa_bg_url.txt");
                    if (f.isFile()) {
                        String s = RemoteNotice.readAllFile(f, 1024);
                        for (String line : s.split("\\r?\\n")) {
                            String t = line.trim();
                            if (t.length() > 0 && !t.startsWith("#")) return t;
                        }
                    }
                }
            }
        } catch (Throwable ignored) {
        }
        return DEFAULT_URL;
    }

    /** 拉一次背景图（带 60 秒节流） */
    public static void refresh() {
        refresh(false);
    }

    public static void refresh(final boolean force) {
        if (sBusy) return;
        final long now = System.currentTimeMillis();
        if (!force && now - sLastFetch < MIN_INTERVAL) return;
        sLastFetch = now;
        sBusy = true;

        final String target = url();
        if (target.length() == 0) {
            sBusy = false;
            return;
        }
        Thread t = new Thread(new Runnable() {
            @Override
            public void run() {
                Bitmap bitmap = null;
                String err = null;
                HttpURLConnection conn = null;
                try {
                    URL u = new URL(target);
                    conn = (HttpURLConnection) u.openConnection();
                    conn.setConnectTimeout(CONNECT_TIMEOUT);
                    conn.setReadTimeout(READ_TIMEOUT);
                    conn.setRequestMethod("GET");
                    conn.setInstanceFollowRedirects(true);
                    conn.setUseCaches(false);
                    conn.setRequestProperty("Cache-Control", "no-cache");
                    conn.setRequestProperty("User-Agent", "Azusa/" + android.os.Build.MODEL);
                    int code = conn.getResponseCode();
                    if (code == 200) {
                        try (InputStream in = conn.getInputStream()) {
                            // 先解码边界信息，超出 MAX_DIM 就按比例缩小
                            BitmapFactory.Options opts = new BitmapFactory.Options();
                            opts.inJustDecodeBounds = true;
                            BitmapFactory.decodeStream(in, null, opts);
                            int sample = 1;
                            while (opts.outWidth / sample > MAX_DIM
                                    || opts.outHeight / sample > MAX_DIM) {
                                sample *= 2;
                            }
                            // 重新流：decodeStream 会消费流，必须再开
                            try (InputStream in2 = conn.getInputStream()) {
                                BitmapFactory.Options o2 = new BitmapFactory.Options();
                                o2.inSampleSize = sample;
                                bitmap = BitmapFactory.decodeStream(in2, null, o2);
                            }
                        }
                    } else {
                        err = "HTTP " + code;
                    }
                } catch (Throwable e) {
                    err = e.getClass().getSimpleName() + ": " + e.getMessage();
                } finally {
                    if (conn != null) {
                        try {
                            conn.disconnect();
                        } catch (Throwable ignored) {
                        }
                    }
                    sBusy = false;
                }

                if (bitmap == null) {
                    HookLoad.log("背景图拉取失败 " + target + " -> " + (err != null ? err : "解码失败"));
                    return;
                }
                try {
                    // 转 RGBA8888 上送 native
                    Bitmap rgba = bitmap.getConfig() != Bitmap.Config.ARGB_8888
                            ? bitmap.copy(Bitmap.Config.ARGB_8888, false) : bitmap;
                    int w = rgba.getWidth();
                    int h = rgba.getHeight();
                    int[] pixels = new int[w * h];
                    rgba.getPixels(pixels, 0, w, 0, 0, w, h);
                    byte[] out = new byte[w * h * 4];
                    for (int i = 0, p = 0; i < pixels.length; i++) {
                        int c = pixels[i];
                        out[p++] = (byte) ((c >> 16) & 0xFF); // R
                        out[p++] = (byte) ((c >> 8) & 0xFF);  // G
                        out[p++] = (byte) (c & 0xFF);         // B
                        out[p++] = (byte) ((c >> 24) & 0xFF); // A
                    }
                    if (rgba != bitmap) rgba.recycle();
                    bitmap.recycle();
                    HookLoad.log(String.format(java.util.Locale.US,
                            "背景图下载成功 %dx%d <- %s", w, h, target));
                    GLES3JNIView.setRemoteBg(w, h, out);
                } catch (Throwable e) {
                    HookLoad.log("setRemoteBg 失败: " + e);
                }
            }
        }, "AzusaBg");
        t.setDaemon(true);
        t.start();
    }
}