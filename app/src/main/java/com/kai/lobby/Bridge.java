package com.kai.lobby;

import android.app.Activity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.widget.Toast;

/**
 * Java 侧回调桥：native 注入完成调 onInjected；剪贴板读写供通知文本框用。
 * 实例被 native 以 GlobalRef 持有（GLES3JNIView.setBridge）。
 */
public class Bridge {

    private static Handler sMain;
    private static Context sCtx;
    private static Activity sAct;

    public static void init(Context ctx) {
        if (ctx != null && sCtx == null) sCtx = ctx.getApplicationContext();
        if (sMain == null) sMain = new Handler(Looper.getMainLooper());
    }

    public static void setActivity(Activity a) {
        sAct = a;
        if (a != null && sCtx == null) sCtx = a.getApplicationContext();
    }

    public static Activity activity() {
        return sAct;
    }

    public static Context context() {
        return sCtx;
    }

    /* ---------- native 调用 ---------- */

    public void onInjected(final int ok, final int total) {
        if (ok == 0) {
            toast("AzusaBA 注入失败 0/" + total + "\n详见日志");
            return;
        }
        toast("AzusaBA 注入成功 " + ok + "/" + total + " Hook\n"
                + "功能默认全关，按【音量−】打开面板");
    }

    public void onToggle(final boolean opened) {
    }

    /** native 调用：拉一次远程公告（force=true 忽略 60 秒节流） */
    public void refreshNotice(final boolean force) {
        try {
            RemoteNotice.refresh(force);
        } catch (Throwable t) {
            HookLoad.log("refreshNotice 失败: " + t);
        }
    }

    /** native 调用：拉一次远程背景图（force=true 忽略 60 秒节流） */
    public void refreshBg(final boolean force) {
        try {
            RemoteBg.refresh(force);
        } catch (Throwable t) {
            HookLoad.log("refreshBg 失败: " + t);
        }
    }

    /** native 调用：用系统浏览器打开链接（立即更新跳官网） */
    public void openUrl(final String url) {
        try {
            Context c = sCtx != null ? sCtx : sAct;
            if (c == null || url == null) return;
            android.content.Intent i = new android.content.Intent(
                    android.content.Intent.ACTION_VIEW, android.net.Uri.parse(url));
            i.addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK);
            c.startActivity(i);
        } catch (Throwable t) {
            HookLoad.log("openUrl 失败: " + t);
        }
    }

    /* ---------- 剪贴板（给通知输入框用）---------- */

    /** native 调用：取剪贴板文本，没有就返回空串 */
    public String paste() {
        try {
            Context c = sCtx;
            if (c == null) return "";
            ClipboardManager cm = (ClipboardManager) c.getSystemService(Context.CLIPBOARD_SERVICE);
            if (cm == null || !cm.hasPrimaryClip()) return "";
            ClipData clip = cm.getPrimaryClip();
            if (clip == null || clip.getItemCount() == 0) return "";
            CharSequence cs = clip.getItemAt(0).coerceToText(c);
            return cs == null ? "" : cs.toString();
        } catch (Throwable t) {
            return "";
        }
    }

    /* ---------- 主线程派发 ---------- */
    // Unity 的 UnityMain 线程就是 Android 的 UI 主线程，
    // 所以用 Handler 投递就能把游戏逻辑调用切到正确线程

    public void postToMain(final int what) {
        final Handler h = sMain != null ? sMain : new Handler(Looper.getMainLooper());
        h.post(new Runnable() {
            @Override
            public void run() {
                try {
                    GLES3JNIView.doAction(what);
                } catch (Throwable t) {
                    HookLoad.log("doAction(" + what + ") 失败: " + t);
                }
            }
        });
    }

    public static void toast(final String msg) {
        final Handler h = sMain;
        final Context c = sCtx;
        if (h == null || c == null) return;
        h.post(new Runnable() {
            @Override
            public void run() {
                try {
                    Toast.makeText(c, msg, Toast.LENGTH_LONG).show();
                } catch (Throwable ignored) {
                }
            }
        });
    }
}
