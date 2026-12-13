package com.pico.pointer;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Base64;
import java.util.List;

/**
 * 串口传输层（零依赖）。
 *
 * Windows 上纯 Java 打不开 COM 口，这里用一个**常驻**的 PowerShell 进程
 * 持有 System.IO.Ports.SerialPort：Java 每发一行十六进制，它就写进串口并
 * 回一行 Base64 收到的字节。
 *
 * 常驻的好处：串口一直开着，不会因为反复开关导致 DTR 抖动 / 句柄未释放 / 连不上。
 */
public final class SerialPort {

    private String portName = "";
    private boolean open = false;
    private Process proc;
    private BufferedWriter toProc;
    private BufferedReader fromProc;
    private File script;
    private final int baud = 115200;

    public static class Result {
        public byte[] data = new byte[0];
        public String error = null;
    }

    public SerialPort() {
        try {
            script = ensureScript();
        } catch (IOException ignored) {
        }
    }

    /** 列出系统里的 COM 口：注册表 + PowerShell 两个来源合并 */
    public static List<String> listPorts() {
        List<String> ports = new ArrayList<>();
        try {
            Process p = new ProcessBuilder("reg", "query", "HKLM\\HARDWARE\\DEVICEMAP\\SERIALCOMM")
                    .redirectErrorStream(true).start();
            String out = new String(p.getInputStream().readAllBytes(), StandardCharsets.UTF_8);
            p.waitFor();
            for (String line : out.split("\\R")) {
                int i = line.lastIndexOf("REG_SZ");
                if (i >= 0) addPort(ports, line.substring(i + 6).trim());
            }
        } catch (Exception ignored) {
        }
        try {
            Process p = new ProcessBuilder("powershell.exe", "-NoProfile", "-Command",
                    "[System.IO.Ports.SerialPort]::GetPortNames()")
                    .redirectErrorStream(true).start();
            String out = new String(p.getInputStream().readAllBytes(), StandardCharsets.UTF_8);
            p.waitFor();
            for (String line : out.split("\\R")) addPort(ports, line.trim());
        } catch (Exception ignored) {
        }
        return ports;
    }

    private static void addPort(List<String> ports, String name) {
        if (name == null) return;
        name = name.trim();
        if (name.matches("COM\\d+") && !ports.contains(name)) ports.add(name);
    }

    public boolean isOpen() {
        return open && proc != null && proc.isAlive();
    }

    public String portName() {
        return portName;
    }

    /** 启动常驻串口进程 */
    public synchronized void open(String port) throws IOException {
        close();
        this.portName = port;
        if (script == null) script = ensureScript();

        ProcessBuilder pb = new ProcessBuilder(
                "powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass",
                "-File", script.getAbsolutePath(), "-Port", port, "-Baud", String.valueOf(baud));
        pb.redirectErrorStream(true);
        proc = pb.start();
        toProc = new BufferedWriter(new OutputStreamWriter(proc.getOutputStream(), StandardCharsets.UTF_8));
        fromProc = new BufferedReader(new InputStreamReader(proc.getInputStream(), java.nio.charset.Charset.forName("GBK")));

        // 等 READY / ERR
        long deadline = System.currentTimeMillis() + 5000;
        while (System.currentTimeMillis() < deadline) {
            String line = fromProc.readLine();
            if (line == null) {
                throw new IOException("串口进程启动失败（" + port + "）");
            }
            line = line.trim();
            if (line.startsWith("ERR")) {
                throw new IOException("无法打开 " + port + "：" + line.substring(3).trim());
            }
            if (line.equals("READY")) {
                open = true;
                return;
            }
        }
        throw new IOException("打开 " + port + " 超时");
    }

    public synchronized void close() {
        open = false;
        try {
            if (toProc != null) {
                toProc.write("QUIT\n");
                toProc.flush();
            }
        } catch (IOException ignored) {
        }
        try {
            if (proc != null) {
                if (!proc.waitFor(1500, java.util.concurrent.TimeUnit.MILLISECONDS)) proc.destroyForcibly();
            }
        } catch (InterruptedException ignored) {
            Thread.currentThread().interrupt();
        }
        proc = null;
        toProc = null;
        fromProc = null;
    }

    /** 发一帧，返回收到的字节（端口坏掉会自动重开一次） */
    public synchronized Result transfer(byte[] tx, int timeoutMs) {
        Result res = new Result();
        if (!isOpen() && !portName.isEmpty()) {
            // 桥接进程死了（比如上次写超时），自动重连一次
            try {
                open(portName);
            } catch (IOException e) {
                res.error = "重连失败：" + e.getMessage();
                return res;
            }
        }
        if (!isOpen()) {
            res.error = "串口未连接";
            return res;
        }
        StringBuilder hex = new StringBuilder(tx.length * 2);
        for (byte b : tx) hex.append(String.format("%02X", b));

        try {
            toProc.write(hex.toString());
            toProc.write("\n");
            toProc.flush();

            String line = fromProc.readLine();
            if (line == null) {
                res.error = "串口进程已退出";
                return res;
            }
            line = line.trim();
            if (line.startsWith("ERR")) {
                res.error = line.substring(3).trim();
                close(); // 桥接进程已退出或端口失效，下次 transfer 会自动重开
                return res;
            }
            if (line.startsWith("OK")) {
                String b64 = line.length() > 2 ? line.substring(2).trim() : "";
                res.data = b64.isEmpty() ? new byte[0] : Base64.getDecoder().decode(b64);
                return res;
            }
            res.error = "无法解析串口返回：" + line;
        } catch (IOException e) {
            res.error = e.getMessage();
        }
        return res;
    }

    private File ensureScript() throws IOException {
        // 脚本放到用户缓存目录，避免在安装目录里生成 build/（发布版不该出现）
        File dir = new File(System.getProperty("java.io.tmpdir"), "PicoPointer");
        if (!dir.exists()) dir.mkdirs();
        File f = new File(dir, "serial-server.ps1");
        // 每次都重写，避免用到旧版脚本

        String s = String.join("\r\n",
                "param([string]$Port,[int]$Baud=115200)",
                "$ErrorActionPreference='Stop'",
                "[Console]::OutputEncoding=[System.Text.Encoding]::GetEncoding(936)",
                "$sp = New-Object System.IO.Ports.SerialPort $Port,$Baud,'None',8,'One'",
                "$sp.ReadTimeout = 100",
                "$sp.WriteTimeout = 4000",
                "$sp.DtrEnable = $true",
                "$sp.RtsEnable = $true",
                "try { $sp.Open() } catch { Write-Output ('ERR ' + $_.Exception.Message); exit 1 }",
                "Write-Output 'READY'",
                "[Console]::Out.Flush()",
                "while ($true) {",
                "  $line = [Console]::In.ReadLine()",
                "  if ($null -eq $line) { break }",
                "  $line = $line.Trim()",
                "  if ($line -eq '') { continue }",
                "  if ($line -eq 'QUIT') { break }",
                "  try {",
                "    $bytes = New-Object byte[] ($line.Length/2)",
                "    for ($i=0; $i -lt $bytes.Length; $i++) { $bytes[$i] = [Convert]::ToByte($line.Substring($i*2,2),16) }",
                "    try { $sp.DiscardInBuffer() } catch {}",
                "    $sp.Write($bytes,0,$bytes.Length)",
                "  } catch {",
                "    Write-Output ('ERR ' + $_.Exception.Message)",
                "    [Console]::Out.Flush()",
                "    Start-Sleep -Milliseconds 200",
                "    try { $sp.Close() } catch {}",
                "    exit 1",              // 写超时说明端口已经僵了，直接退出让 Java 重开
                "  }",
                "  $ms = New-Object System.IO.MemoryStream",
                "  $buf = New-Object byte[] 256",
                "  $deadline = [DateTime]::Now.AddMilliseconds(8000)",
                "  while ([DateTime]::Now -lt $deadline) {",
                "    try {",
                "      $n = $sp.Read($buf,0,$buf.Length)",
                "      if ($n -gt 0) { $ms.Write($buf,0,$n); $deadline = [DateTime]::Now.AddMilliseconds(700) }",
                "    } catch [System.TimeoutException] { } catch { break }",
                "  }",
                "  Write-Output ('OK ' + [Convert]::ToBase64String($ms.ToArray()))",
                "  [Console]::Out.Flush()",
                "}",
                "try { $sp.Close() } catch {}");
        try (Writer w = new OutputStreamWriter(new FileOutputStream(f), StandardCharsets.UTF_8)) {
            w.write(s);
        }
        return f;
    }
}
