package com.pico.pointer;

import javax.swing.*;
import java.io.File;

/**
 * 程序入口。
 *   PicoPointer.exe                 简洁模式
 *   PicoPointer.exe --debug         显示操作日志和诊断按钮
 *   PicoPointer.exe 某班级.pp       交给已开的窗口导入；没开则启动新窗口
 *
 * 单实例：双击 .pp 不会再开第二个窗口。
 */
public final class App {
    public static void main(String[] args) {
        boolean debug = false;
        File ppFile = null;

        for (String a : args) {
            if (a.equalsIgnoreCase("--debug") || a.equalsIgnoreCase("-d")) {
                debug = true;
            } else if (!a.startsWith("-") && a.toLowerCase().endsWith(".pp")) {
                ppFile = new File(a);
            }
        }

        // 已经有实例在跑：把文件交给它，然后自己退出
        if (!SingleInstance.tryAcquire()) {
            if (ppFile != null && ppFile.exists()) {
                SingleInstance.writeRequest(ppFile.getAbsolutePath());
            } else {
                SingleInstance.writeRequest(""); // 只是重复启动，唤醒一下
            }
            return;
        }
        SingleInstance.clearRequest();
        Settings.load();

        try {
            UIManager.setLookAndFeel(UIManager.getSystemLookAndFeelClassName());
        } catch (Exception ignored) {
        }

        final boolean dbg = debug;
        final File pp = ppFile;
        SwingUtilities.invokeLater(() -> {
            MainFrame frame = new MainFrame(dbg);
            if (pp != null && pp.exists()) frame.setPendingPp(pp);
            frame.setVisible(true);
            if (pp != null && pp.exists()) frame.hintPendingPp();
            frame.startPpWatcher();
        });
    }
}
