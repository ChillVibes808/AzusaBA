package com.kai.lobby;

import android.app.Activity;
import android.content.Context;
import android.content.pm.PackageInfo;
import android.content.pm.PackageManager;
import android.content.pm.Signature;
import android.os.Build;
import android.os.Bundle;
import android.os.Process;
import android.util.Log;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.lang.reflect.Member;
import java.lang.reflect.Method;
import java.lang.reflect.Modifier;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;
import java.util.zip.ZipEntry;
import java.util.zip.ZipFile;

import de.robv.android.xposed.IXposedHookLoadPackage;
import de.robv.android.xposed.IXposedHookZygoteInit;
import de.robv.android.xposed.XC_MethodHook;
import de.robv.android.xposed.XposedBridge;
import de.robv.android.xposed.XposedHelpers;
import de.robv.android.xposed.callbacks.XC_LoadPackage;

public class HookLoad implements IXposedHookLoadPackage, IXposedHookZygoteInit {

    private static final String TAG = "Azusa";
    private static final String LOG_FILE = "azusa_load.log";
    private static String MODULE_PATH = null;
    private static final String PAYLOAD_LIB_NAME = "libNeko.so";
    private static final String LOADER_LIB_NAME = "libNeko_linker.so";
    private static final String PAYLOAD_LIB_SHORT = "Neko";
    private static boolean is_UI_loaded = false;

    private static final String TARGET_PACKAGE_1 = "com.nexon.bluearchive";
    private static final String TARGET_PACKAGE_2 = "com.RoamingStar.BlueArchive";
    private static final String TARGET_PACKAGE_3 = "com.YostarJP.BlueArchive";
    private static final String TARGET_PACKAGE_4 = "com.RoamingStar.BlueArchive.bilibili";

    /** 模块自身是否被篡改（重打包/改签名） */
    private static boolean sModuleTampered = false;
    /** 模块 APK 期望签名 SHA-256；留空 = 跳过签名校验（开源构建默认留空） */
    private static final String EXPECTED_SHA256 = "";

    private static StringBuilder sLog = new StringBuilder();
    private static File sLogFile = null;

    @Override
    public void initZygote(StartupParam startupParam) throws Throwable {
        MODULE_PATH = startupParam.modulePath;
    }

    /**
     * 用 PackageManager 直接读模块 APK 的签名，和期望 SHA-256 比对。
     * 改签名/重打包 → 签名变 → 返回 false。
     * 只在 handleLoadPackage（游戏进程）里调用：此时有 Application 上下文，
     * 能拿到 PackageManager；initZygote 里 ActivityThread 还没有 Application。
     */
    private static boolean verifyModuleSignature() {
        if (MODULE_PATH == null) return true; // 拿不到路径时不拦（老环境兼容）
        if (EXPECTED_SHA256 == null || EXPECTED_SHA256.length() == 0) {
            Log.i(TAG, "签名校验跳过：未配置 EXPECTED_SHA256");
            return true;
        }
        try {
            PackageManager pm = getPm();
            if (pm == null) {
                // handleLoadPackage 早期 ActivityThread 还没有 Application，
                // getPm() 会拿到 null。这种情况属于「环境未就绪」，不是篡改，
                // 必须放行 —— 以前在这里直接落到 catch 返回 false，
                // 表现为 NPE 后判定「模块被篡改/重打包，拒绝注入」，注入彻底不工作。
                Log.i(TAG, "签名校验跳过：PackageManager 尚未就绪（非篡改）");
                return true;
            }
            PackageInfo pi = pm.getPackageArchiveInfo(MODULE_PATH,
                    PackageManager.GET_SIGNATURES);
            if (pi == null) {
                Log.i(TAG, "签名校验跳过：拿不到模块 APK 信息（非篡改）");
                return true;
            }
            Signature[] sigs = pi.signatures;
            if (sigs == null || sigs.length == 0) {
                Log.i(TAG, "签名校验跳过：模块 APK 无签名信息（非篡改）");
                return true;
            }
            byte[] cert = sigs[0].toByteArray();
            String sha = sha256Hex(cert);
            Log.i(TAG, "模块签名 SHA-256: " + sha);
            boolean ok = EXPECTED_SHA256.equalsIgnoreCase(sha);
            if (!ok) Log.w(TAG, "签名不匹配，期望 " + EXPECTED_SHA256);
            return ok;
        } catch (Throwable t) {
            // 校验本身出错 ≠ 一定被篡改。捕获异常时放行并留日志，
            // 避免因为一次反射失败就把整个模块自锁在拒绝注入状态。
            Log.w(TAG, "签名校验异常（放行）: " + t);
            return true;
        }
    }

    private static PackageManager getPm() {
        try {
            Class<?> c = Class.forName("android.app.ActivityThread");
            Object at = c.getMethod("currentApplication").invoke(null);
            if (at != null) {
                Context app = (Context) at;
                Context ctx = app.getApplicationContext();
                PackageManager pm = (ctx != null ? ctx : app).getPackageManager();
                if (pm != null) return pm;
            }
        } catch (Throwable ignored) {
        }
        // 兜底：拿宿主进程自己的 PackageManager（同样能读任意 APK 的签名）
        try {
            Class<?> at2 = Class.forName("android.app.ActivityThread");
            Object cur = at2.getMethod("currentActivityThread").invoke(null);
            if (cur != null) {
                Object ctx = at2.getMethod("getSystemContext").invoke(cur);
                if (ctx instanceof Context) {
                    PackageManager pm = ((Context) ctx).getPackageManager();
                    if (pm != null) return pm;
                }
            }
        } catch (Throwable ignored) {
        }
        return null;
    }

    private static String sha256Hex(byte[] data) {
        try {
            java.security.MessageDigest md = java.security.MessageDigest.getInstance("SHA-256");
            byte[] d = md.digest(data);
            StringBuilder sb = new StringBuilder(d.length * 2);
            for (byte b : d) {
                sb.append(Character.forDigit((b >> 4) & 0xF, 16));
                sb.append(Character.forDigit(b & 0xF, 16));
            }
            return sb.toString();
        } catch (Throwable t) {
            return "";
        }
    }

    @Override
    public void handleLoadPackage(XC_LoadPackage.LoadPackageParam param) throws Throwable {
        if (!isTarget(param.packageName)) return;
        if (sModuleTampered || !verifyModuleSignature()) {
            sModuleTampered = true;
            Log.w(TAG, "模块被篡改/重打包，拒绝注入 " + param.packageName);
            return;
        }
        Log.i(TAG, "模块签名校验通过");

        try {
            sLogFile = null;
            // 直接用硬编码的 external files 路径：这个目录属于游戏自己，
            // 我们的代码跑在游戏进程里（同一 uid），一定有写权限。
            String[] dirs = {
                    "/sdcard/Android/data/" + param.packageName + "/files",
                    "/storage/emulated/0/Android/data/" + param.packageName + "/files",
                    param.appInfo.dataDir + "/files",
            };
            for (String d : dirs) {
                File dir = new File(d);
                if (!dir.exists()) dir.mkdirs();
                if (!dir.isDirectory()) continue;
                File f = new File(dir, LOG_FILE);
                try {
                    if (f.exists()) f.delete();
                    FileOutputStream probe = new FileOutputStream(f, true);
                    probe.write("probe\n".getBytes("UTF-8"));
                    probe.close();
                    sLogFile = f;
                    break;
                } catch (Throwable ignored) {
                }
            }
        } catch (Throwable ignored) {
        }
        log("=== Azusa 启动 ===");
        log("日志文件 = " + (sLogFile != null ? sLogFile.getAbsolutePath() : "无（写不进去）"));
        log("pkg=" + param.packageName + " pid=" + Process.myPid()
                + " sdk=" + Build.VERSION.SDK_INT
                + " 64bit=" + Process.is64Bit());
        log("modulePath=" + MODULE_PATH);
        try {
            log("dataDir=" + param.appInfo.dataDir + " nativeLibDir=" + param.appInfo.nativeLibraryDir);
            log("sourceDir=" + param.appInfo.sourceDir);
        } catch (Throwable ignored) {
        }

        try {
            LSPosedBypass.init(param.classLoader);
            ArtBypass.init(param.classLoader);
        } catch (Throwable e) {
            log("bypass 失败: " + e);
        }

        String activityClassName = "com.unity3d.player.UnityPlayerActivity";
        hookVolumeKey(activityClassName, param.classLoader);

        try {
            XposedHelpers.findAndHookMethod(
                    activityClassName,
                    param.classLoader,
                    "onCreate",
                    Bundle.class,
                    new XC_MethodHook() {
                        @Override
                        protected void afterHookedMethod(MethodHookParam mp) throws Throwable {
                            if (is_UI_loaded) return;
                            final Activity activity = (Activity) mp.thisObject;
                            new Thread(new Runnable() {
                                @Override
                                public void run() {
                                    startLoaderProcess(activity);
                                }
                            }).start();
                        }
                    }
            );
            log("onCreate Hook 已安装");
        } catch (Throwable t) {
            log("onCreate Hook 失败: " + t);
        }
        flush();
    }

    private void hookVolumeKey(String activityClassName, ClassLoader cl) {
        try {
            boolean hooked = false;
            try {
                XposedHelpers.findAndHookMethod(activityClassName, cl, "dispatchKeyEvent",
                        android.view.KeyEvent.class, new VolumeHook());
                hooked = true;
            } catch (Throwable ignored) {
            }
            if (!hooked) {
                XposedHelpers.findAndHookMethod("android.app.Activity", cl, "dispatchKeyEvent",
                        android.view.KeyEvent.class, new VolumeHook());
            }
            log("音量键 Hook 已安装");
        } catch (Throwable t) {
            log("音量键 Hook 失败: " + t);
        }
    }

    private static class VolumeHook extends XC_MethodHook {
        @Override
        protected void afterHookedMethod(MethodHookParam mp) throws Throwable {
            Object arg = (mp.args != null && mp.args.length > 0) ? mp.args[0] : null;
            if (!(arg instanceof android.view.KeyEvent)) return;
            android.view.KeyEvent ev = (android.view.KeyEvent) arg;
            if (ev.getKeyCode() != android.view.KeyEvent.KEYCODE_VOLUME_DOWN) return;
            if (ev.getRepeatCount() > 0) {
                mp.setResult(true);
                return;
            }
            if (ev.getAction() == android.view.KeyEvent.ACTION_DOWN) {
                try {
                    Activity act = Bridge.activity();
                    if (act != null && !MainActivity.isAttached()) {
                        // 首次：先挂载 overlay，等它渲染出第一帧再切换面板
                        MainActivity.EnsureStarted(act);
                        final Activity fa = act;
                        new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(
                                new Runnable() {
                                    @Override
                                    public void run() {
                                        try {
                                            GLES3JNIView.ToggleUI();
                                        } catch (Throwable ignored) {
                                        }
                                    }
                                }, 800);
                        log("首次挂载 overlay，800ms 后打开面板");
                    } else {
                        GLES3JNIView.ToggleUI();
                        log("音量− 切换面板");
                    }
                    flush();
                } catch (Throwable t) {
                    log("ToggleUI 失败: " + t);
                    flush();
                }
            }
            mp.setResult(true);
        }
    }

    private boolean isTarget(String pkg) {
        return TARGET_PACKAGE_1.equals(pkg) || TARGET_PACKAGE_2.equals(pkg)
                || TARGET_PACKAGE_3.equals(pkg) || TARGET_PACKAGE_4.equals(pkg);
    }

    /**
     * 读运行模式。APP（LauncherActivity）写，这里读。三级回落：
     *   1. XSharedPreferences("com.kai.lobby","azusa") —— LSPosed 标准通道
     *   2. /sdcard/Azusa/mode.txt                    —— 公共目录兜底
     *   3. 游戏私有目录 azusa_mode.txt                —— 兼容旧版
     * 默认 phone（保持原来的音量键行为）。
     */
    private String readRunMode(Activity activity) {
        // 1) ContentProvider —— 跨 uid 读 APP 选择，最可靠（官方通道）
        try {
            android.net.Uri uri = android.net.Uri.parse("content://com.kai.lobby.mode");
            android.os.Bundle b = activity.getContentResolver()
                    .call(uri, "getMode", null, null);
            if (b != null) {
                String m = b.getString("mode");
                if (m != null && m.length() > 0) {
                    log("模式来源=provider -> " + m);
                    return m.trim().toLowerCase();
                }
            }
            log("provider 返回空");
        } catch (Throwable t) {
            log("读 provider 失败: " + t);
        }

        // 2) LSPosed prefs 通道（部分设备可用）
        try {
            de.robv.android.xposed.XSharedPreferences sp =
                    new de.robv.android.xposed.XSharedPreferences("io.github.wooumj.azusaba", "azusa");
            sp.reload();
            String m = sp.getString("mode", null);
            if (m != null && m.length() > 0) {
                log("模式来源=prefs -> " + m);
                return m.trim().toLowerCase();
            }
        } catch (Throwable t) {
            log("读 prefs 失败: " + t);
        }

        // 3) 游戏自己的外部私有目录（旧版兼容）
        try {
            Context ctx = activity.getApplicationContext();
            File[] own = {
                    new File(ctx.getExternalFilesDir(null), "azusa_mode.txt"),
                    new File(ctx.getFilesDir(), "azusa_mode.txt"),
            };
            for (File f : own) {
                if (f == null || !f.isFile()) continue;
                String m = readSmall(f);
                if (m.length() > 0) {
                    log("模式来源=" + f.getAbsolutePath() + " -> " + m);
                    return m;
                }
            }
        } catch (Throwable ignored) {
        }

        // 4) 公共目录兜底
        try {
            File f = new File("/sdcard/Azusa/mode.txt");
            if (f.isFile()) {
                String m = readSmall(f);
                if (m.length() > 0) {
                    log("模式来源=/sdcard/Azusa/mode.txt -> " + m);
                    return m;
                }
            }
        } catch (Throwable ignored) {
        }

        log("模式未设置，默认 phone");
        return "phone";
    }

    private String readSmall(File f) {
        FileInputStream in = null;
        try {
            in = new FileInputStream(f);
            byte[] buf = new byte[64];
            int n = in.read(buf);
            if (n > 0) return new String(buf, 0, n, "UTF-8").trim().toLowerCase();
        } catch (Throwable ignored) {
        } finally {
            try { if (in != null) in.close(); } catch (Throwable ignored) {}
        }
        return "";
    }

    /* ================= 加载 ================= */

    private void startLoaderProcess(Activity activity) {
        try {
            Context ctx = activity.getApplicationContext();
            Bridge.init(ctx);

            File pay = new File(ctx.getFilesDir(), PAYLOAD_LIB_NAME);
            File load = new File(ctx.getFilesDir(), LOADER_LIB_NAME);

            if (!extractLibs(pay, load)) {
                log("extractLibs 失败");
                flush();
                Bridge.toast("AzusaBA: 解压 so 失败");
                return;
            }
            pay.setExecutable(true, false);
            load.setExecutable(true, false);
            log("解压完成 pay=" + pay.length() + "B linker=" + load.length() + "B");

            // 让 native 也把日志写进同一个文件
            try {
                File ext = ctx.getExternalFilesDir(null);
                if (ext != null) {
                    GLES3JNIView.setLogPath(new File(ext, "azusa_native_log.txt").getAbsolutePath());
                }
            } catch (Throwable ignored) {
            }

            // 依次尝试多种加载路径；不仅要 load 成功，还要验证 native 方法真的能解析
            String[] names = {"System.load(payload)", "System.loadLibrary(Neko)", "System.load(linker)"};
            boolean ready = false;
            String lastErr = "none";
            for (int i = 0; i < names.length && !ready; i++) {
                try {
                    switch (i) {
                        case 0:
                            System.load(pay.getAbsolutePath());
                            break;
                        case 1:
                            System.loadLibrary(PAYLOAD_LIB_SHORT);
                            break;
                        default:
                            System.load(load.getAbsolutePath());
                            break;
                    }
                    log("load OK: " + names[i]);
                    // 关键：验证 native 方法是否真的绑定上了（linker 方式会 load 成功但方法解析不到）
                    boolean probe = GLES3JNIView.IsUIOpen();
                    log("native 可调用: IsUIOpen=" + probe + " (" + names[i] + ")");
                    ready = true;
                } catch (Throwable t) {
                    lastErr = names[i];
                    log("load/verify 失败: " + names[i] + " -> " + describe(t));
                }
            }
            flush();

            if (!ready) {
                Bridge.toast("AzusaBA 加载失败\n最后尝试: " + lastErr + "\n详见 files/" + LOG_FILE);
                return;
            }

            GLES3JNIView.bridge = new Bridge();
            boolean bound = false;
            for (int i = 0; i < 30 && !bound; i++) {
                try {
                    GLES3JNIView.setBridge(GLES3JNIView.bridge);
                    bound = true;
                } catch (Throwable t) {
                    try { Thread.sleep(100); } catch (InterruptedException ignored) {}
                }
            }
            log("setBridge " + (bound ? "OK" : "pending(surface)"));

            is_UI_loaded = true;
            // 关键：这里不再自动挂载 overlay。
            // Unity 启动阶段插 GLSurfaceView 会和游戏抢 EGL，实测崩在 GLThread。
            // 改为用户第一次按【音量−】时才创建（见 VolumeHook）。
            final Activity fact = activity;
            Bridge.setActivity(fact);

            // ===== 先读 APP 里选的运行模式，再决定注入后的行为与底部提示 =====
            final String mode = readRunMode(activity);
            final boolean isPc = "pc".equals(mode);
            log("运行模式 = " + mode + (isPc ? "（PC端：进游戏后自动打开面板）"
                                             : "（手机端：音量− 唤起面板）"));

            // 底部提示分两次发送：先模式信息，再单独一条防闪退提醒。
            // 原来合成一条显示，用户反馈要拆开。
            Bridge.toast(isPc
                    ? "AzusaBA辅助 已就绪：PC端模式，进游戏后自动打开面板"
                    : "AzusaBA辅助 已就绪：手机端模式，按【音量−】唤起面板");
            new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(
                    new Runnable() {
                        @Override
                        public void run() {
                            Bridge.toast("请在大厅启动避免闪退");
                        }
                    }, 1600);

            if (isPc) {
                final Activity autoAct = activity;
                // PC 端：进游戏后尽快自动弹（用户要求「立马」）。
                // 不能是 0 秒：Unity 启动阶段插 GLSurfaceView 会抢 EGL，
                // 实测崩在 GLThread（libNeko.so onDrawFrame）。这里等 3 秒，
                // 让 Unity 把主 Activity 和渲染循环拉起来，再挂 overlay。
                new android.os.Handler(android.os.Looper.getMainLooper()).postDelayed(
                        new Runnable() {
                            @Override
                            public void run() {
                                try {
                                    if (autoAct == null) return;
                                    MainActivity.EnsureStarted(autoAct);
                                    log("PC端：已挂载 overlay");
                                    flush();
                                    new android.os.Handler(android.os.Looper.getMainLooper())
                                            .postDelayed(new Runnable() {
                                                @Override
                                                public void run() {
                                                    try {
                                                        GLES3JNIView.ToggleUI();
                                                        log("PC端：面板已自动打开");
                                                    } catch (Throwable t) {
                                                        log("PC端 ToggleUI 失败: " + describe(t));
                                                    }
                                                    flush();
                                                }
                                            }, 800);
                                } catch (Throwable t) {
                                    log("PC端自动挂载失败: " + describe(t));
                                    flush();
                                }
                            }
                        }, 3000);
                log("PC端模式：已排程进游戏 3 秒后自动打开面板");
            } else {
                log("手机端模式：等待用户按音量− 唤起面板（不自动挂载 overlay）");
            }
        } catch (Throwable t) {
            log("[异常] " + describe(t));
            Bridge.toast("AzusaBA 异常\n详见 files/" + LOG_FILE);
        }
        flush();
    }

    private static String describe(Throwable t) {
        if (t == null) return "null";
        StringBuilder sb = new StringBuilder();
        sb.append(t.getClass().getName()).append(": ").append(String.valueOf(t.getMessage()));
        Throwable cause = t.getCause();
        int depth = 0;
        while (cause != null && depth < 4) {
            sb.append("\n  caused by ").append(cause.getClass().getName())
              .append(": ").append(String.valueOf(cause.getMessage()));
            cause = cause.getCause();
            depth++;
        }
        StackTraceElement[] st = t.getStackTrace();
        int n = 0;
        for (StackTraceElement e : st) {
            if (n++ >= 6) break;
            sb.append("\n    at ").append(e.toString());
        }
        return sb.toString();
    }

    public static synchronized void log(String msg) {
        String line = new SimpleDateFormat("HH:mm:ss.SSS", Locale.US).format(new Date())
                + "  " + msg;
        sLog.append(line).append('\n');
        Log.i(TAG, msg);
        XposedBridge.log(TAG + ": " + msg);
        flush();
    }

    private static synchronized void flush() {
        if (sLogFile == null) return;
        FileOutputStream fos = null;
        try {
            fos = new FileOutputStream(sLogFile, true);
            fos.write(sLog.toString().getBytes("UTF-8"));
            fos.flush();
            sLog.setLength(0);
        } catch (Throwable ignored) {
        } finally {
            try { if (fos != null) fos.close(); } catch (Throwable ignored) {}
        }
    }

    private boolean extractLibs(File pay, File load) {
        ZipFile zip = null;
        try {
            zip = new ZipFile(MODULE_PATH);
            String arch = (Build.VERSION.SDK_INT >= 23 && Process.is64Bit())
                    ? "lib/arm64-v8a/" : "lib/armeabi-v7a/";
            boolean p = copy(zip, arch + PAYLOAD_LIB_NAME, pay);
            if (!p && arch.contains("arm64")) {
                p = copy(zip, "lib/armeabi-v7a/" + PAYLOAD_LIB_NAME, pay);
            }
            boolean l = copy(zip, "assets/" + LOADER_LIB_NAME, load);
            return p && l;
        } catch (Exception e) {
            log("extractLibs 异常: " + describe(e));
            return false;
        } finally {
            try { if (zip != null) zip.close(); } catch (Exception ignored) {}
        }
    }

    private boolean copy(ZipFile zip, String path, File out) throws IOException {
        ZipEntry entry = zip.getEntry(path);
        if (entry == null) {
            log("zip 里没有 " + path);
            return false;
        }
        try (InputStream i = zip.getInputStream(entry); OutputStream o = new FileOutputStream(out)) {
            byte[] b = new byte[8192];
            int r;
            while ((r = i.read(b)) > 0) o.write(b, 0, r);
            return true;
        }
    }

    public static class LSPosedBypass {
        private static final String[] STACK_KEYWORDS = {"xposed", "lsposed", "lspd", "weishu", "edxp"};

        public static void init(ClassLoader classLoader) {
            XC_MethodHook stackTraceHook = new XC_MethodHook() {
                @Override
                protected void afterHookedMethod(MethodHookParam param) throws Throwable {
                    StackTraceElement[] elements = (StackTraceElement[]) param.getResult();
                    if (elements == null) return;
                    List<StackTraceElement> clean = new ArrayList<>();
                    boolean modified = false;
                    for (StackTraceElement e : elements) {
                        String s = e.getClassName().toLowerCase();
                        boolean dirty = false;
                        for (String k : STACK_KEYWORDS) if (s.contains(k)) dirty = true;
                        if (!dirty) clean.add(e);
                        else modified = true;
                    }
                    if (modified) param.setResult(clean.toArray(new StackTraceElement[0]));
                }
            };
            XposedHelpers.findAndHookMethod(Throwable.class, "getStackTrace", stackTraceHook);
            XposedHelpers.findAndHookMethod(Thread.class, "getStackTrace", stackTraceHook);
        }
    }

    public static class ArtBypass {
        public static void init(ClassLoader classLoader) {
            XC_MethodHook modifiersHook = new XC_MethodHook() {
                @Override
                protected void afterHookedMethod(MethodHookParam param) throws Throwable {
                    cleanModifiers(param);
                }
            };
            try {
                XposedHelpers.findAndHookMethod("java.lang.reflect.Executable", classLoader, "getModifiers", modifiersHook);
            } catch (Throwable t) {
                XposedHelpers.findAndHookMethod(Method.class, "getModifiers", modifiersHook);
            }
            XposedHelpers.findAndHookMethod(Class.class, "getDeclaredMethods", new XC_MethodHook() {
                @Override
                protected void afterHookedMethod(MethodHookParam param) throws Throwable {
                    Method[] methods = (Method[]) param.getResult();
                    if (methods == null) return;
                    for (Method m : methods) fixInternal(m);
                }
            });
        }

        private static void cleanModifiers(XC_MethodHook.MethodHookParam param) {
            int mod = (int) param.getResult();
            if (Modifier.isNative(mod)) {
                Object obj = param.thisObject;
                String clsName = "";
                if (obj instanceof Member) clsName = ((Member) obj).getDeclaringClass().getName();
                if (shouldClean(clsName)) {
                    param.setResult(mod & ~Modifier.NATIVE);
                }
            }
        }

        private static void fixInternal(Method m) {
            if (m == null || !Modifier.isNative(m.getModifiers())) return;
        }

        private static boolean shouldClean(String clsName) {
            if (clsName == null) return false;
            String lower = clsName.toLowerCase();
            return lower.contains("epic") || lower.contains("xigncode") || lower.contains("antihack");
        }
    }
}
