package com.kai.lobby;

import android.content.Context;
import android.opengl.GLSurfaceView;
import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

public class GLES3JNIView extends GLSurfaceView implements GLSurfaceView.Renderer {

    public GLES3JNIView(Context context) {
        super(context);
        setEGLConfigChooser(8, 8, 8, 8, 16, 0);
        getHolder().setFormat(android.graphics.PixelFormat.TRANSLUCENT);
        // 必须 ZOrderOnTop，否则会被 Unity 的 SurfaceView 盖住 
        setZOrderOnTop(true);
        setEGLContextClientVersion(3);
        setRenderer(this);
        setRenderMode(GLSurfaceView.RENDERMODE_CONTINUOUSLY);
    }

    public void onDrawFrame(GL10 gl) {
        step();
    }

    public void onSurfaceChanged(GL10 gl, int width, int height) {
        resize(width, height);
    }

    public void onSurfaceCreated(GL10 gl, EGLConfig config) {
        // surface 建好时再绑一次桥，确保 native 侧一定能拿到回调对象
        if (bridge != null) {
            try {
                setBridge(bridge);
            } catch (Throwable ignored) {
            }
        }
        init();
    }

    /** 由 HookLoad 赋值的回调对象（native 以 GlobalRef 持有） */
    public static Object bridge;

    @Override
    protected void onDetachedFromWindow() {
        super.onDetachedFromWindow();
        try {
            imgui_Shutdown();
        } catch (Throwable ignored) {
        }
    }

    public static native void init();

    public static native void resize(int width, int height);

    public static native void step();

    public static native void imgui_Shutdown();

    public static native void MotionEventClick(boolean down, float PosX, float PosY);

    public static native String getWindowRect();

    /** 绑定 Java 回调对象（native 以 GlobalRef 持有） */
    public static native void setBridge(Object bridge);

    /** 让 native 把日志写到这个文件 */
    public static native void setLogPath(String path);

    /** 音量键调用的开关 */
    public static native void ToggleUI();

    public static native boolean IsUIOpen();

    /** 在 UnityMain（= Android 主线程）执行游戏逻辑，由 Bridge.postToMain 回调 */
    public static native void doAction(int what);

    /** 远程公告拉取完成后把正文交给 native（会写缓存并重判闸门） */
    public static native void setRemoteNotice(String body);

    /** 远程背景图解码完成后把 RGBA 像素交给 native（生成 GL 纹理替换面板背景） */
    public static native void setRemoteBg(int w, int h, byte[] rgba);
}
