package com.kai.lobby;

import android.app.Activity;
import android.content.Context;
import android.os.Handler;
import android.os.Looper;
import android.util.Log;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.widget.FrameLayout;

/**
 * 悬浮窗（GLSurfaceView）采用「按需挂载」：
 *
 * 不在游戏启动时挂，而是在用户第一次按 音量− 时才创建。
 * 原因：Unity 进程里已经有一个 GL 线程 + EGL context 在跑，
 * 游戏初始化阶段再插一个 GLSurfaceView 会争抢 EGL/GL 状态，
 * 实测会崩在 GLThread（#00 落在 libil2cpp.so 里，fault addr 0x10）。
 *
 * 挂到 android.R.id.content 而不是 WindowManager，避免 TYPE_APPLICATION
 * 缺 window token 抛 BadTokenException，也不需要悬浮窗权限。
 */
public class MainActivity {

    private static final String TAG = "Azusa";
    private static boolean sAttached = false;
    private static View sTouch;
    private static FrameLayout.LayoutParams sTouchLp;

    public static boolean isAttached() {
        return sAttached;
    }

    /** 供音量键调用：返回 true 表示本次是首次挂载 */
    public static boolean EnsureStarted(final Activity activity) {
        if (sAttached) return false;
        activity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                try {
                    attach(activity);
                } catch (Throwable t) {
                    Log.e(TAG, "attach overlay failed", t);
                    HookLoad.log("attach overlay 失败: " + t);
                }
            }
        });
        return true;
    }

    private static void attach(Activity activity) {
        if (sAttached) return;

        ViewGroup root = null;
        try {
            root = (ViewGroup) activity.findViewById(android.R.id.content);
        } catch (Throwable ignored) {
        }
        if (root == null) {
            try {
                root = (ViewGroup) activity.getWindow().getDecorView();
            } catch (Throwable ignored) {
            }
        }
        if (root == null) {
            Log.e(TAG, "找不到可以挂载的 ViewGroup");
            return;
        }

        Context ctx = activity;
        GLES3JNIView display = new GLES3JNIView(ctx);
        sTouch = new View(ctx);

        FrameLayout.LayoutParams lpDisplay = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT);
        root.addView(display, lpDisplay);

        sTouchLp = new FrameLayout.LayoutParams(0, 0);
        root.addView(sTouch, sTouchLp);

        sTouch.setOnTouchListener(new View.OnTouchListener() {
            @Override
            public boolean onTouch(View v, MotionEvent event) {
                int action = event.getActionMasked();
                if (action == MotionEvent.ACTION_DOWN
                        || action == MotionEvent.ACTION_MOVE
                        || action == MotionEvent.ACTION_UP) {
                    GLES3JNIView.MotionEventClick(action != MotionEvent.ACTION_UP,
                            event.getRawX(), event.getRawY());
                    return true;
                }
                return false;
            }
        });

        sAttached = true;
        HookLoad.log("overlay 已挂载");

        final Handler handler = new Handler(Looper.getMainLooper());
        handler.postDelayed(new Runnable() {
            @Override
            public void run() {
                try {
                    String[] r = GLES3JNIView.getWindowRect().split("\\|");
                    int x = Integer.parseInt(r[0]);
                    int y = Integer.parseInt(r[1]);
                    int w = Integer.parseInt(r[2]);
                    int h = Integer.parseInt(r[3]);
                    if (sTouchLp.width != w || sTouchLp.height != h
                            || sTouchLp.leftMargin != x || sTouchLp.topMargin != y) {
                        sTouchLp.width = w;
                        sTouchLp.height = h;
                        sTouchLp.leftMargin = x;
                        sTouchLp.topMargin = y;
                        if (sTouch != null) sTouch.setLayoutParams(sTouchLp);
                    }
                } catch (Throwable ignored) {
                }
                handler.postDelayed(this, 20);
            }
        }, 20);
    }
}
