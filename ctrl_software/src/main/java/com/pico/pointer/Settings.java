package com.pico.pointer;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.util.Properties;

/** 配置项（%TEMP%\PicoPointer\settings.properties，无注册表依赖） */
public final class Settings {

    /** 读操作重试次数（默认 3，牺牲速度换可靠性） */
    public static int retry = 3;
    /** 每帧超时 ms */
    public static int timeoutMs = 5000;
    /** 单次读名单条数（越小越稳） */
    public static int readBatch = 5;

    private static File file() {
        File d = new File(System.getProperty("java.io.tmpdir"), "PicoPointer");
        if (!d.exists()) d.mkdirs();
        return new File(d, "settings.properties");
    }

    public static void load() {
        try (FileInputStream in = new FileInputStream(file())) {
            Properties p = new Properties();
            p.load(in);
            retry = clamp(intOf(p, "retry", 3), 1, 10);
            timeoutMs = clamp(intOf(p, "timeoutMs", 5000), 500, 30000);
            readBatch = clamp(intOf(p, "readBatch", 5), 1, 20);
        } catch (Exception ignored) {
        }
    }

    public static void save() {
        try (FileOutputStream out = new FileOutputStream(file())) {
            Properties p = new Properties();
            p.setProperty("retry", String.valueOf(retry));
            p.setProperty("timeoutMs", String.valueOf(timeoutMs));
            p.setProperty("readBatch", String.valueOf(readBatch));
            p.store(out, "PicoPointer settings");
        } catch (Exception ignored) {
        }
    }

    private static int intOf(Properties p, String k, int def) {
        try {
            return Integer.parseInt(p.getProperty(k, String.valueOf(def)));
        } catch (Exception e) {
            return def;
        }
    }

    private static int clamp(int v, int lo, int hi) {
        return Math.max(lo, Math.min(hi, v));
    }
}
