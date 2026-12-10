package com.kai.lobby;

import android.content.Context;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.util.Locale;

/**
 * 远程公告拉取。
 *
 * 跑在游戏进程里（模块是 LSPosed 注入的），所以用的是游戏自己的 INTERNET 权限，
 * 模块 APK 不需要额外声明任何权限。
 *
 * 注意：游戏 targetSdk=33，明文 HTTP 被系统默认禁止
 * （NetworkSecurityPolicy.isCleartextTrafficPermitted() == false），
 * 所以这里只能用 https://。想让 http 也能用，得改游戏的 networkSecurityConfig，
 * 不值得 —— 直接给域名配个 Let's Encrypt 证书就行。
 *
 * URL 可以在不重新打包的情况下改：
 *   /sdcard/Android/data/<包名>/files/azusa_notice_url.txt
 * 第一行写上你的地址即可。
 */
public final class RemoteNotice {

    /** 内置公告地址（可替换为自己的 HTTPS 地址） */
    private static final String DEFAULT_URL = "https://example.com/notice.txt";

    private static final int CONNECT_TIMEOUT = 8000;
    private static final int READ_TIMEOUT = 8000;
    private static final int MAX_BYTES = 16384;      // 公告正文上限 16KB
    private static final long MIN_INTERVAL = 60_000L; // 60 秒内不重复拉

    private static volatile long sLastFetch = 0L;
    private static volatile boolean sBusy = false;

    private RemoteNotice() {
    }

    /** 取当前生效的 URL（优先读外部配置文件的第一个非空行） */
    public static String url() {
        try {
            Context c = Bridge.context();
            if (c != null) {
                File ext = c.getExternalFilesDir(null);
                if (ext != null) {
                    File f = new File(ext, "azusa_notice_url.txt");
                    if (f.isFile()) {
                        String s = readAll(f, 1024);
                        String overrideUrl = null;
                        boolean allowOverride = false;
                        for (String line : s.split("\\r?\\n")) {
                            String t = line.trim();
                            if (t.length() == 0 || t.startsWith("#")) continue;
                            // "override = 1" 这类写法也要认：判决时忽略行内所有空白
                            String key = t.replace(" ", "").replace("\t", "");
                            if (key.startsWith("override=")) {
                                allowOverride = key.equals("override=1");
                                continue;
                            }
                            if (overrideUrl == null) overrideUrl = t;
                        }
                        // 只有显式 override=1 + 有地址时才覆盖内置值
                        if (allowOverride && overrideUrl != null) return overrideUrl;
                    }
                }
            }
        } catch (Throwable ignored) {
        }
        return DEFAULT_URL;
    }

    public static void refresh() {
        refresh(false);
    }

    /**
     * @param force true = 忽略 60 秒节流，强制拉一次
     */
    public static void refresh(final boolean force) {
        if (sBusy) return;
        final long now = System.currentTimeMillis();
        if (!force && now - sLastFetch < MIN_INTERVAL) return;
        sLastFetch = now;
        sBusy = true;

        final String target = url();
        if (target.length() == 0) {
            sBusy = false;
            HookLoad.log("公告未配置地址，跳过拉取（写 azusa_notice_url.txt 第一行）");
            return;
        }
        Thread t = new Thread(new Runnable() {
            @Override
            public void run() {
                String body = null;
                String err = null;
                HttpURLConnection conn = null;
                try {
                    URL u = new URL(target);
                    conn = (HttpURLConnection) u.openConnection();
                    conn.setConnectTimeout(CONNECT_TIMEOUT);
                    conn.setReadTimeout(READ_TIMEOUT);
                    conn.setRequestMethod("GET");
                    conn.setInstanceFollowRedirects(true);
                    // 
                    conn.setUseCaches(false);
                    conn.setRequestProperty("Cache-Control", "no-cache");
                    conn.setRequestProperty("User-Agent", "Azusa/" + android.os.Build.MODEL);
                    int code = conn.getResponseCode();
                    if (code == 200) {
                        body = readStream(conn.getInputStream());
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

                if (body == null) {
                    HookLoad.log("公告拉取失败 " + target + " -> " + err);
                    return;
                }
                // 去掉 BOM /
                body = body.replace("\r\n", "\n").replace('\r', '\n');
                if (body.startsWith("\uFEFF")) body = body.substring(1);
                if (body.length() > MAX_BYTES) body = body.substring(0, MAX_BYTES);

                HookLoad.log(String.format(Locale.US,
                        "公告拉取成功 %d 字节 <- %s", body.length(), target));
                try {
                    GLES3JNIView.setRemoteNotice(body);
                } catch (Throwable e) {
                    HookLoad.log("setRemoteNotice 失败: " + e);
                }
            }
        }, "AzusaNotice");
        t.setDaemon(true);
        t.start();
    }

    private static String readStream(InputStream in) throws Exception {
        try {
            ByteArrayOutputStream bos = new ByteArrayOutputStream();
            byte[] buf = new byte[2048];
            int n;
            while ((n = in.read(buf)) > 0) {
                bos.write(buf, 0, n);
                if (bos.size() > MAX_BYTES) break;
            }
            return new String(bos.toByteArray(), "UTF-8");
        } finally {
            try {
                in.close();
            } catch (Throwable ignored) {
            }
        }
    }

    private static String readAll(File f, int cap) {
        InputStream in = null;
        try {
            in = new FileInputStream(f);
            return readStream(in).substring(0, Math.min(cap, Integer.MAX_VALUE));
        } catch (Throwable t) {
            return "";
        } finally {
            if (in != null) {
                try {
                    in.close();
                } catch (Throwable ignored) {
                }
            }
        }
    }

    /** 供 RemoteBg 读取外部配置文件（包内可见） */
    static String readAllFile(File f, int cap) {
        return readAll(f, cap);
    }
}
