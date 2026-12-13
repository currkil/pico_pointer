package com.pico.pointer;

import java.io.File;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.channels.FileLock;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

/**
 * 单实例控制：
 *   - 第一个启动的实例拿到锁，成为主实例
 *   - 之后双击 .pp 启动的实例，把文件路径写进 request 文件后自己退出
 *   - 主实例轮询 request 文件，收到就弹导入流程
 *
 * 这样双击 .pp 不会再开新窗口，而是"把文件交给已开的那个窗口"。
 */
public final class SingleInstance {

    private static File dir;
    private static RandomAccessFile lockFile;
    private static FileLock lock;

    private SingleInstance() {
    }

    private static File dir() {
        if (dir == null) {
            dir = new File(System.getProperty("java.io.tmpdir"), "PicoPointer");
            if (!dir.exists()) dir.mkdirs();
        }
        return dir;
    }

    /** 尝试成为主实例 */
    public static synchronized boolean tryAcquire() {
        try {
            lockFile = new RandomAccessFile(new File(dir(), "instance.lock"), "rw");
            lock = lockFile.getChannel().tryLock();
            return lock != null;
        } catch (Exception e) {
            return false;
        }
    }

    /** 清掉上次残留的请求，避免启动时误导入 */
    public static void clearRequest() {
        File f = new File(dir(), "open.pp");
        if (f.exists()) f.delete();
    }

    /** 把文件路径交给主实例 */
    public static void writeRequest(String path) {
        try {
            Files.write(new File(dir(), "open.pp").toPath(),
                    path.getBytes(StandardCharsets.UTF_8));
        } catch (IOException ignored) {
        }
    }

    /** 主实例调用：取走请求（没有返回 null） */
    public static String takeRequest() {
        File f = new File(dir(), "open.pp");
        if (!f.exists()) return null;
        try {
            String s = new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8).trim();
            f.delete();
            return s.isEmpty() ? null : s;
        } catch (IOException e) {
            f.delete();
            return null;
        }
    }
}
