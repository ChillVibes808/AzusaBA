package com.kai.lobby;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.SharedPreferences;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;

/**
 * 把 APP 里选的运行模式暴露给游戏进程。
 *
 * 为什么需要它：APP 和游戏是两个不同的 uid，直接读对方的文件会被
 * 分区存储 / SELinux / 目录权限挡住（实测 XSharedPreferences 在
 * Android 16 上返回空 map，prefs 文件明明可读却拿不到值）。
 * ContentProvider 是 Android 官方的跨进程数据通道，没有这些问题。
 *
 * 游戏侧用法：
 *   Bundle b = resolver.call(Uri.parse("content://com.kai.lobby.mode"),
 *                            "getMode", null, null);
 *   String mode = b.getString("mode");
 */
public class ModeProvider extends ContentProvider {

    public static final String AUTHORITY = "com.kai.lobby.mode";
    public static final Uri URI = Uri.parse("content://" + AUTHORITY);

    @Override
    public boolean onCreate() {
        return true;
    }

    @Override
    public Bundle call(String method, String arg, Bundle extras) {
        Bundle out = new Bundle();
        if ("getMode".equals(method)) {
            String mode = "phone";
            try {
                SharedPreferences sp = getContext()
                        .getSharedPreferences(LauncherActivity.PREFS, 0);
                String m = sp.getString(LauncherActivity.KEY_MODE, "phone");
                if (m != null && m.length() > 0) mode = m;
            } catch (Throwable ignored) {
            }
            out.putString("mode", mode);
        }
        return out;
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection,
                        String[] selectionArgs, String sortOrder) {
        return null;
    }

    @Override
    public String getType(Uri uri) {
        return null;
    }

    @Override
    public Uri insert(Uri uri, ContentValues values) {
        return null;
    }

    @Override
    public int delete(Uri uri, String selection, String[] selectionArgs) {
        return 0;
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs) {
        return 0;
    }
}
