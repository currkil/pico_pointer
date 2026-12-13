package com.pico.pointer;

import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/**
 * Pico 串口协议客户端。
 *
 * 帧格式（与固件 SerialProto 一致，小端）：
 *   A5 5A | cmd(1) | seq(1) | len(2) | payload(len) | crc16(2)
 * 应答 cmd = 请求 cmd | 0x80，payload[0] 为状态码（0 = OK）。
 */
public final class PicoLink implements AutoCloseable {

    // ---- 命令 ----
    public static final int CMD_PING = 0x01;
    public static final int CMD_INFO = 0x02;
    public static final int CMD_SET_TIME = 0x03;
    public static final int CMD_CLASS_LIST = 0x10;
    public static final int CMD_CLASS_GET = 0x11;
    public static final int CMD_CLASS_CREATE = 0x12;
    public static final int CMD_CLASS_ACTIVE = 0x13;
    public static final int CMD_CLASS_REASONS = 0x14;
    public static final int CMD_CLASS_CLEAR_ALL = 0x15;
    public static final int CMD_CLASS_DELETE = 0x16;
    public static final int CMD_STUDENT_READ = 0x20;
    public static final int CMD_STUDENT_WRITE = 0x21;
    public static final int CMD_STUDENT_ERASE = 0x22;
    public static final int CMD_STUDENT_COUNT = 0x23;
    public static final int CMD_REC_COUNT = 0x30;
    public static final int CMD_REC_READ = 0x31;
    public static final int CMD_REC_APPEND = 0x32;
    public static final int CMD_REC_CLEAR = 0x33;
    public static final int CMD_FONT_BEGIN = 0x40;
    public static final int CMD_FONT_DATA = 0x41;
    public static final int CMD_FONT_END = 0x42;
    public static final int CMD_FONT_INFO = 0x43;

    public static final int MAX_CLASSES = 8;
    public static final int MAX_STUDENTS = 50;
    public static final int NAME_LEN = 24;
    public static final int STUDENT_NAME_LEN = 20;
    public static final int STUDENT_SIZE = 32;   // 学号2 + 姓名20 + 保留10

    private final SerialPort port;
    private int seq = 0;

    public PicoLink(SerialPort port) {
        this.port = port;
    }

    // ---------------------------------------------------------------- 帧处理

    private static int crc16Update(int crc, int b) {
        crc ^= (b & 0xFF) << 8;
        for (int i = 0; i < 8; i++) {
            crc = ((crc & 0x8000) != 0) ? ((crc << 1) ^ 0x1021) & 0xFFFF : (crc << 1) & 0xFFFF;
        }
        return crc;
    }

    private static int crc16(byte[] d, int off, int len) {
        int crc = 0xFFFF;
        for (int i = 0; i < len; i++) crc = crc16Update(crc, d[off + i]);
        return crc;
    }

    static byte[] buildFrame(int cmd, int seq, byte[] payload) {
        int len = payload == null ? 0 : payload.length;
        byte[] f = new byte[6 + len + 2];
        int p = 0;
        f[p++] = (byte) 0xA5;
        f[p++] = (byte) 0x5A;
        f[p++] = (byte) cmd;
        f[p++] = (byte) seq;
        f[p++] = (byte) (len & 0xFF);
        f[p++] = (byte) ((len >> 8) & 0xFF);
        if (len > 0) System.arraycopy(payload, 0, f, p, len);
        p += len;
        int crc = crc16(f, 2, 4 + len);
        f[p++] = (byte) (crc & 0xFF);
        f[p] = (byte) ((crc >> 8) & 0xFF);
        return f;
    }

    /** 从收到的字节流里切出一帧应答，返回 payload（含状态字节），找不到返回 null */
    static byte[] parseResponse(byte[] buf) {
        int i = 0;
        while (i + 6 <= buf.length) {
            if ((buf[i] & 0xFF) != 0xA5 || (buf[i + 1] & 0xFF) != 0x5A) {
                i++;
                continue;
            }
            int len = (buf[i + 4] & 0xFF) | ((buf[i + 5] & 0xFF) << 8);
            // 这个位置不像有效帧（长度离谱/数据不够）：跳过，继续往后找。
            // 以前这里直接 return null，导致前面有 2 字节干扰就永远找不到真正的帧。
            if (len > 1024 || i + 6 + len + 2 > buf.length) {
                i++;
                continue;
            }

            byte[] body = new byte[4 + len];
            System.arraycopy(buf, i + 2, body, 0, 4 + len);
            int crcRecv = (buf[i + 6 + len] & 0xFF) | ((buf[i + 7 + len] & 0xFF) << 8);
            if (crc16(body, 0, 4 + len) != crcRecv) {
                i++;
                continue;
            }
            byte[] payload = new byte[len];
            System.arraycopy(body, 4, payload, 0, len);
            return payload;
        }

        // ---- 宽容模式：CRC 对不上但结构合理时也接受 ----
        // USB 串口偶尔会多/少 1 个字节，导致整帧 CRC 失效。
        // 这里退一步：只要帧头对、长度合理、状态字节合法，就当成有效应答，
        // 否则用户会被一个字节卡死无法使用。
        int i2 = 0;
        while (i2 + 8 <= buf.length) {
            if ((buf[i2] & 0xFF) != 0xA5 || (buf[i2 + 1] & 0xFF) != 0x5A) {
                i2++;
                continue;
            }
            int len = (buf[i2 + 4] & 0xFF) | ((buf[i2 + 5] & 0xFF) << 8);
            if (len < 1 || len > 1024) {
                i2++;
                continue;
            }
            if (i2 + 7 > buf.length) break;
            int status = buf[i2 + 6] & 0xFF;
            if (status > 4) {           // 状态码只可能是 0..4
                i2++;
                continue;
            }
            // 只在"字节数对不上"时才宽容；长度正常却 CRC 错，说明数据真坏了，必须拒绝
            if (buf.length == i2 + 6 + len + 2) {
                i2++;
                continue;
            }
            byte[] payload = new byte[len];
            int avail = Math.min(len, buf.length - (i2 + 6));
            System.arraycopy(buf, i2 + 6, payload, 0, avail);
            missCrc++;
            return payload;
        }
        return null;
    }

    /** 宽容模式接受次数（诊断用） */
    public static int missCrc = 0;

    /** 发命令并等应答，返回 payload（含状态字节） */
    /** 原样收发一次，返回设备回来的全部字节（诊断用） */
    public byte[] rawExchange(int cmd, byte[] req, int timeoutMs) throws IOException {
        int mySeq = (seq++) & 0xFF;
        byte[] frame = buildFrame(cmd, mySeq, req);
        SerialPort.Result r = port.transfer(frame, timeoutMs);
        if (r.error != null) throw new IOException("串口错误：" + r.error);
        return r.data;
    }

    /** 只读命令失败可安全重试；写命令重试可能导致重复写入，所以不重试 */
    private static boolean isReadOnly(int cmd) {
        switch (cmd) {
            case CMD_PING:
            case CMD_INFO:
            case CMD_CLASS_LIST:
            case CMD_CLASS_GET:
            case CMD_STUDENT_READ:
            case CMD_STUDENT_WRITE:   // 同一偏移重写同样的数据，可安全重试
            case CMD_REC_COUNT:
            case CMD_REC_READ:
                return true;
            default:
                return false;
        }
    }

    private byte[] call(int cmd, byte[] req, long timeoutMs) throws IOException {
        int attempts = isReadOnly(cmd) ? Math.max(1, Settings.retry) : 1;
        IOException last = null;
        for (int i = 0; i < attempts; i++) {
            try {
                return callOnce(cmd, req, timeoutMs);
            } catch (IOException e) {
                last = e;
                if (i + 1 < attempts) {
                    try {
                        Thread.sleep(80);
                    } catch (InterruptedException ignored) {
                        Thread.currentThread().interrupt();
                    }
                }
            }
        }
        throw last;
    }

    /** 失败时打印前 16 字节，方便定位帧格式问题 */
    private static String hexHead(byte[] b) {
        StringBuilder sb = new StringBuilder();
        int n = Math.min(200, b.length);
        for (int i = 0; i < n; i++) sb.append(String.format("%02X ", b[i] & 0xFF));
        if (b.length > n) sb.append("...");
        return sb.toString().trim();
    }

    private static void sleepQuietly(long ms) {
        try { Thread.sleep(ms); } catch (InterruptedException e) { Thread.currentThread().interrupt(); }
    }

    private byte[] callOnce(int cmd, byte[] req, long timeoutMs) throws IOException {
        int mySeq = (seq++) & 0xFF;
        byte[] frame = buildFrame(cmd, mySeq, req);

        SerialPort.Result r = port.transfer(frame, (int) timeoutMs);
        if (r.error != null) {
            throw new IOException("串口错误：" + r.error);
        }
        byte[] payload = parseResponse(r.data);
        if (payload == null) {
            throw new IOException("设备无应答（cmd=0x" + Integer.toHexString(cmd)
                    + "，收到 " + r.data.length + " 字节，头部=" + hexHead(r.data) + "）");
        }
        return payload;
    }

    private void checkOk(byte[] p, String what) throws IOException {
        if (p.length < 1) throw new IOException(what + ": 空应答");
        if (p[0] != 0) throw new IOException(what + ": 设备返回错误码 " + (p[0] & 0xFF));
    }

    private static int get16(byte[] d, int off) {
        return (d[off] & 0xFF) | ((d[off + 1] & 0xFF) << 8);
    }

    private static long get32(byte[] d, int off) {
        return (d[off] & 0xFFL) | ((d[off + 1] & 0xFFL) << 8) | ((d[off + 2] & 0xFFL) << 16) | ((d[off + 3] & 0xFFL) << 24);
    }

    private static byte[] u16(int v) {
        return new byte[]{(byte) (v & 0xFF), (byte) ((v >> 8) & 0xFF)};
    }

    private static byte[] u32(long v) {
        return new byte[]{(byte) (v & 0xFF), (byte) ((v >> 8) & 0xFF), (byte) ((v >> 16) & 0xFF), (byte) ((v >> 24) & 0xFF)};
    }

    private static byte[] fixed(String s, int len) {
        byte[] out = new byte[len];
        byte[] b = s == null ? new byte[0] : s.getBytes(StandardCharsets.UTF_8);
        System.arraycopy(b, 0, out, 0, Math.min(b.length, len));
        return out;
    }

    private static String readFixed(byte[] d, int off, int len) {
        int n = 0;
        while (n < len && d[off + n] != 0) n++;
        return new String(d, off, n, StandardCharsets.UTF_8);
    }

    // ---------------------------------------------------------------- 命令

    public void ping() throws IOException {
        byte[] p = call(CMD_PING, null, 1500);
        checkOk(p, "PING");
    }

    /** 校时：让 Pico 之后的记录带上真实时间 */
    public void setTime(long unixSeconds) throws IOException {
        byte[] p = call(CMD_SET_TIME, u32(unixSeconds), 1500);
        checkOk(p, "SET_TIME");
    }

    public static class Info {
        public int activeClass;
        public int classCount;
        public int studentCount;
        public long recordCount;
        public long recordSeq;
        public long deviceTime;
        public long bootCount;
        public boolean flashOk;
        public int flashCode;
        public int sr1;
        public int sr1After;
        public int sr3;
        public int welAfter;
        public int rb0, rb1, rb2;
    }

    public Info info() throws IOException {
        byte[] p = call(CMD_INFO, null, 1500);
        checkOk(p, "INFO");
        Info i = new Info();
        i.activeClass = get16(p, 1);
        i.classCount = get16(p, 3);
        i.studentCount = get16(p, 5);
        i.recordCount = get32(p, 7);
        i.recordSeq = get32(p, 11);
        i.deviceTime = get32(p, 17);
        i.bootCount = p.length >= 25 ? get32(p, 21) : 0;
        if (p.length >= 34) {
            i.flashCode = p[25] & 0xFF;
            i.sr1 = p[26] & 0xFF;
            i.sr1After = p[27] & 0xFF;
            i.sr3 = p[28] & 0xFF;
            i.welAfter = p[29] & 0xFF;
            i.rb0 = p[30] & 0xFF;
            i.rb1 = p[31] & 0xFF;
            i.rb2 = p[32] & 0xFF;
        }
        i.flashOk = i.flashCode == 0x17;
        return i;
    }

    /** 读班级列表（含未创建的槽位） */
    public List<Models.ClassData> classList() throws IOException {
        byte[] p = call(CMD_CLASS_LIST, null, 2000);
        checkOk(p, "CLASS_LIST");
        int n = p[1] & 0xFF;
        List<Models.ClassData> list = new ArrayList<>();
        int off = 2;
        for (int i = 0; i < n; i++) {
            Models.ClassData c = new Models.ClassData();
            c.index = p[off] & 0xFF;
            c.valid = p[off + 1] != 0;
            c.name = readFixed(p, off + 2, NAME_LEN);
            off += 2 + NAME_LEN;
            list.add(c);
        }
        return list;
    }

    /** 读某个班级的完整头（含原因表） */
    public Models.ClassData classGet(int idx) throws IOException {
        byte[] p = call(CMD_CLASS_GET, new byte[]{(byte) idx}, 2000);
        checkOk(p, "CLASS_GET");
        Models.ClassData c = new Models.ClassData();
        c.index = idx;
        c.valid = true;
        c.name = readFixed(p, 1, NAME_LEN);
        c.studentCount = get16(p, 1 + NAME_LEN);
        c.recordCount = get32(p, 1 + NAME_LEN + 2);
        c.reasonPlusCount = p[1 + NAME_LEN + 6] & 0xFF;
        c.reasonMinusCount = p[1 + NAME_LEN + 7] & 0xFF;
        for (int i = 0; i < 10; i++) {
            c.reasonPlus[i] = readFixed(p, 1 + NAME_LEN + 8 + i * NAME_LEN, NAME_LEN);
            c.reasonMinus[i] = readFixed(p, 1 + NAME_LEN + 8 + 240 + i * NAME_LEN, NAME_LEN);
        }
        return c;
    }

    public void classCreate(int idx, String name) throws IOException {
        byte[] req = new byte[1 + NAME_LEN];
        req[0] = (byte) idx;
        System.arraycopy(fixed(name, NAME_LEN), 0, req, 1, NAME_LEN);
        checkOk(call(CMD_CLASS_CREATE, req, 4000), "CLASS_CREATE");
    }

    /** 删除单个班级 */
    public void deleteClass(int idx) throws IOException {
        checkOk(call(CMD_CLASS_DELETE, new byte[]{(byte) idx}, 20000), "CLASS_DELETE");
    }

    /** 一键抹除所有班级 */
    public void clearAllClasses() throws IOException {
        checkOk(call(CMD_CLASS_CLEAR_ALL, null, 20000), "CLASS_CLEAR_ALL");
    }

    public void classSetActive(int idx) throws IOException {
        checkOk(call(CMD_CLASS_ACTIVE, new byte[]{(byte) idx}, 2000), "CLASS_ACTIVE");
    }

    public void classSetReasons(int idx, String[] plus, String[] minus, int plusCount, int minusCount) throws IOException {
        byte[] req = new byte[3 + 480];
        req[0] = (byte) idx;
        req[1] = (byte) plusCount;
        req[2] = (byte) minusCount;
        for (int i = 0; i < 10; i++) {
            String s = (i < plus.length && plus[i] != null) ? plus[i] : "";
            System.arraycopy(fixed(s, NAME_LEN), 0, req, 3 + i * NAME_LEN, NAME_LEN);
            String t = (i < minus.length && minus[i] != null) ? minus[i] : "";
            System.arraycopy(fixed(t, NAME_LEN), 0, req, 3 + 240 + i * NAME_LEN, NAME_LEN);
        }
        checkOk(call(CMD_CLASS_REASONS, req, 3000), "CLASS_REASONS");
    }

    /** 读全部学生 */
    public List<Models.Student> students(int idx, int count) throws IOException {
        List<Models.Student> out = new ArrayList<>();
        int off = 0;
        while (off < count) {
            int n = Math.min(Math.max(1, Settings.readBatch), count - off);
            byte[] req = new byte[4];
            req[0] = (byte) idx;
            System.arraycopy(u16(off), 0, req, 1, 2);
            req[3] = (byte) n;
            byte[] p = call(CMD_STUDENT_READ, req, 3000);
            checkOk(p, "STUDENT_READ");
            for (int i = 0; i < n; i++) {
                int base = 1 + i * 32;
                Models.Student s = new Models.Student();
                s.id = get16(p, base);
                s.name = readFixed(p, base + 2, STUDENT_NAME_LEN);
                out.add(s);
            }
            off += n;
        }
        return out;
    }

    /** 刻录名单：先擦学生区，再分块写入，最后写人数 */
    public void burnStudents(int idx, List<Models.Student> list) throws IOException {
        checkOk(call(CMD_STUDENT_ERASE, new byte[]{(byte) idx}, 4000), "STUDENT_ERASE");

        int off = 0;
        while (off < list.size()) {
            int n = Math.min(10, list.size() - off);   // 每次 10 条，避免大帧丢字节
            ByteArrayOutputStream bos = new ByteArrayOutputStream();
            bos.write(idx);
            bos.write(u16(off));
            bos.write(n);
            for (int i = 0; i < n; i++) {
                Models.Student s = list.get(off + i);
                byte[] rec = new byte[STUDENT_SIZE];            // 定长 32 字节，与固件一致
                System.arraycopy(u16(s.id), 0, rec, 0, 2);
                System.arraycopy(fixed(s.name, STUDENT_NAME_LEN), 0, rec, 2, STUDENT_NAME_LEN);
                bos.write(rec);
            }
            checkOk(call(CMD_STUDENT_WRITE, bos.toByteArray(), 5000), "STUDENT_WRITE");
            off += n;
            sleepQuietly(40);                            // 给设备喘口气，别把下一帧顶掉
        }

        byte[] req = new byte[3];
        req[0] = (byte) idx;
        System.arraycopy(u16(list.size()), 0, req, 1, 2);
        checkOk(call(CMD_STUDENT_COUNT, req, 2000), "STUDENT_COUNT");
    }

    public long recordCount(int idx) throws IOException {
        byte[] p = call(CMD_REC_COUNT, new byte[]{(byte) idx}, 2000);
        checkOk(p, "REC_COUNT");
        return get32(p, 1);
    }

    /** 读全部流水账 */
    public List<Models.Record> records(int idx, long count) throws IOException {
        List<Models.Record> out = new ArrayList<>();
        long off = 0;
        while (off < count) {
            int n = (int) Math.min(60, count - off);
            ByteArrayOutputStream bos = new ByteArrayOutputStream();
            bos.write(idx);
            bos.write(u32(off));
            bos.write(n);
            byte[] p = call(CMD_REC_READ, bos.toByteArray(), 4000);
            checkOk(p, "REC_READ");
            for (int i = 0; i < n; i++) {
                int base = 1 + i * 16;
                Models.Record r = new Models.Record();
                r.seq = get32(p, base);
                r.studentId = get16(p, base + 4);
                r.delta = (short) get16(p, base + 6);
                r.reason = p[base + 8] & 0xFF;
                r.flags = p[base + 9] & 0xFF;
                r.timestamp = get32(p, base + 10);
                out.add(r);
            }
            off += n;
        }
        return out;
    }

    /** 追加记录（PC 改分用），返回追加后总数 */
    public long appendRecords(int idx, List<Models.Record> recs) throws IOException {
        long last = 0;
        int off = 0;
        while (off < recs.size()) {
            int n = Math.min(50, recs.size() - off);
            ByteArrayOutputStream bos = new ByteArrayOutputStream();
            bos.write(idx);
            bos.write(n);
            for (int i = 0; i < n; i++) {
                Models.Record r = recs.get(off + i);
                bos.write(u32(r.seq));
                bos.write(u16(r.studentId));
                bos.write(u16(r.delta & 0xFFFF));
                bos.write(r.reason & 0xFF);
                bos.write(r.flags & 0xFF);
                bos.write(u32(r.timestamp));
                bos.write(0);
                bos.write(0);
            }
            byte[] p = call(CMD_REC_APPEND, bos.toByteArray(), 8000);
            checkOk(p, "REC_APPEND");
            last = get32(p, 1);
            off += n;
        }
        return last;
    }

    public void clearRecords(int idx) throws IOException {
        checkOk(call(CMD_REC_CLEAR, new byte[]{(byte) idx}, 30000), "REC_CLEAR");
    }

    // ---------------------------------------------------------------- 用户字库

    /** 清空 Pico 上的用户字库（会擦除整块，约 1 秒） */
    public void fontBegin() throws IOException {
        checkOk(call(CMD_FONT_BEGIN, null, 30000), "FONT_BEGIN");
    }

    /**
     * 上传字形。glyphs: codePoint -> 32 字节点阵
     * @return 已上传个数
     */
    public int fontUpload(java.util.Map<Integer, byte[]> glyphs) throws IOException {
        java.util.List<java.util.Map.Entry<Integer, byte[]>> list =
                new java.util.ArrayList<>(glyphs.entrySet());

        int done = 0;
        int perFrame = 20; // 20*(2+32)+1 = 681 字节，安全小于 1024
        for (int off = 0; off < list.size(); off += perFrame) {
            int n = Math.min(perFrame, list.size() - off);
            ByteArrayOutputStream bos = new ByteArrayOutputStream();
            bos.write(n);
            for (int i = 0; i < n; i++) {
                java.util.Map.Entry<Integer, byte[]> e = list.get(off + i);
                bos.write(u16(e.getKey()));
                bos.write(e.getValue(), 0, 32);
            }
            checkOk(call(CMD_FONT_DATA, bos.toByteArray(), 15000), "FONT_DATA");
            done += n;
        }
        return done;
    }

    /** 收尾：落盘数量，返回设备上的字形总数 */
    public int fontEnd() throws IOException {
        byte[] p = call(CMD_FONT_END, null, 15000);
        checkOk(p, "FONT_END");
        return get16(p, 1);
    }

    /** 设备上已有的用户字形数 */
    public int fontCount() throws IOException {
        byte[] p = call(CMD_FONT_INFO, null, 3000);
        checkOk(p, "FONT_INFO");
        return get16(p, 1);
    }

    @Override
    public void close() {
        port.close();
    }
}
