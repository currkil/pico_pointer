using System;
using System.Diagnostics;
using System.IO;

// 控制台版启动器：保留黑窗口，带 --debug 启动，日志和诊断按钮都在。
public class LauncherConsole
{
    public static void Main()
    {
        string dir = AppDomain.CurrentDomain.BaseDirectory;
        string[] candidates = {
            Path.Combine(dir, "ctrl_software.jar"),
            Path.Combine(dir, @"build\ctrl_software.jar")
        };

        string jar = null;
        foreach (string c in candidates)
        {
            if (File.Exists(c)) { jar = c; break; }
        }

        if (jar == null)
        {
            Console.WriteLine("找不到 ctrl_software.jar，请先运行 build.bat。");
            Console.WriteLine("按任意键退出…");
            Console.ReadKey();
            return;
        }

        Console.WriteLine("==============================================");
        Console.WriteLine("  PicoPointer  (debug mode: log + diagnose)");
        Console.WriteLine("  jar: " + jar);
        Console.WriteLine("  Close this window to quit the app.");
        Console.WriteLine("==============================================");
        Console.WriteLine();

        ProcessStartInfo psi = new ProcessStartInfo("java", "-jar \"" + jar + "\" --debug");
        psi.UseShellExecute = false;
        psi.WorkingDirectory = Path.GetDirectoryName(jar);
        try
        {
            using (Process p = Process.Start(psi))
            {
                if (p != null) p.WaitForExit();
            }
        }
        catch (Exception e)
        {
            Console.WriteLine("start failed: " + e.Message);
            Console.WriteLine("Please install Java 17+ and make sure java is on PATH.");
            Console.WriteLine("Press any key to exit...");
            Console.ReadKey();
        }
    }
}
