using System;
using System.Diagnostics;
using System.IO;

// 极简启动器：不显示控制台窗口，直接拉起 javaw -jar
// 支持两种布局：exe 同目录有 jar（打包版），或在 build\ 下（开发版）
public class Launcher
{
    [STAThread]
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
            System.Windows.Forms.MessageBox.Show(
                "找不到 ctrl_software.jar，请先运行 build.bat。",
                "课堂积分", System.Windows.Forms.MessageBoxButtons.OK,
                System.Windows.Forms.MessageBoxIcon.Warning);
            return;
        }

        ProcessStartInfo psi = new ProcessStartInfo("javaw", "-jar \"" + jar + "\"");
        psi.UseShellExecute = false;
        psi.CreateNoWindow = true;
        psi.WorkingDirectory = Path.GetDirectoryName(jar);
        Process.Start(psi);
    }
}
