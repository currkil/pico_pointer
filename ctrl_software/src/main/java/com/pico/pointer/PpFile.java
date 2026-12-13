package com.pico.pointer;

import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.zip.CRC32;

/**
 * .pp 工程文件（二进制）。
 * 一个文件 = 一个班级的完整快照（名称 + 原因表 + 名单 + 流水账），
 * 双击即可一键导入到设备，类似把 xlsx 拖进 Excel。
 *
 * 格式（小端）：
 *   "PPNT" | ver u16 | name len u8 + utf8
 *   plusCount u8 + 10 × (len u8 + utf8)
 *   minusCount u8 + 10 × (len u8 + utf8)
 *   studentCount u16 + n × (id u16, len u8 + utf8)
 *   recordCount u32 + n × (seq u16, studentId u16, delta i16, reason u8, flags u8, time u32)
 *   crc32 u32（覆盖前面全部字节）
 */
public final class PpFile {

    private static final byte[] MAGIC = {'P', 'P', 'N', 'T'};
    private static final int VERSION = 1;

    private PpFile() {
    }

    // ---------------------------------------------------------------- 写

    public static void write(File file, Models.ClassData c) throws IOException {
        ByteArrayOutputStream body = new ByteArrayOutputStream();
        DataOutputStream out = new DataOutputStream(body);

        out.write(MAGIC);
        out.writeShort(VERSION);

        writeStr(out, c.name == null ? "" : c.name);

        int plusCount = 0, minusCount = 0;
        for (int i = 0; i < 10; i++) if (c.reasonPlus[i] != null && !c.reasonPlus[i].isEmpty()) plusCount = i + 1;
        for (int i = 0; i < 10; i++) if (c.reasonMinus[i] != null && !c.reasonMinus[i].isEmpty()) minusCount = i + 1;

        out.writeByte(plusCount);
        for (int i = 0; i < 10; i++) writeStr(out, c.reasonPlus[i] == null ? "" : c.reasonPlus[i]);
        out.writeByte(minusCount);
        for (int i = 0; i < 10; i++) writeStr(out, c.reasonMinus[i] == null ? "" : c.reasonMinus[i]);

        out.writeShort(c.students.size());
        for (Models.Student s : c.students) {
            out.writeShort(s.id);
            writeStr(out, s.name == null ? "" : s.name);
        }

        out.writeInt(c.records.size());
        for (Models.Record r : c.records) {
            out.writeShort((int) (r.seq & 0xFFFF));
            out.writeShort(r.studentId);
            out.writeShort(r.delta);
            out.writeByte(r.reason & 0xFF);
            out.writeByte(r.flags & 0xFF);
            out.writeInt((int) r.timestamp);
        }

        byte[] data = body.toByteArray();
        CRC32 crc = new CRC32();
        crc.update(data, 0, data.length);

        try (DataOutputStream f = new DataOutputStream(new BufferedOutputStream(new FileOutputStream(file)))) {
            f.write(data);
            f.writeInt((int) crc.getValue());
        }
    }

    private static void writeStr(DataOutputStream out, String s) throws IOException {
        byte[] b = s.getBytes(StandardCharsets.UTF_8);
        if (b.length > 255) {
            byte[] t = new byte[255];
            // 按字符边界截断，避免把 UTF-8 拆坏
            int n = 0;
            while (n < 255 && (b[n] & 0xC0) == 0x80) n++;
            System.arraycopy(b, 0, t, 0, 255);
            b = t;
        }
        out.writeByte(b.length);
        out.write(b);
    }

    // ---------------------------------------------------------------- 读

    public static Models.ClassData read(File file) throws IOException {
        byte[] all = java.nio.file.Files.readAllBytes(file.toPath());
        if (all.length < 12) throw new IOException("文件太小，不是 .pp 文件");

        CRC32 crc = new CRC32();
        crc.update(all, 0, all.length - 4);
        // 注意：DataOutputStream.writeInt 是大端，这里必须按大端拼回
        long expect = ((all[all.length - 4] & 0xFFL) << 24)
                | ((all[all.length - 3] & 0xFFL) << 16)
                | ((all[all.length - 2] & 0xFFL) << 8)
                | (all[all.length - 1] & 0xFFL);
        if (crc.getValue() != expect) throw new IOException("文件校验失败（可能已损坏）");

        DataInputStream in = new DataInputStream(new ByteArrayInputStream(all, 0, all.length - 4));
        byte[] magic = new byte[4];
        in.readFully(magic);
        if (magic[0] != MAGIC[0] || magic[1] != MAGIC[1] || magic[2] != MAGIC[2] || magic[3] != MAGIC[3]) {
            throw new IOException("不是 .pp 工程文件");
        }
        int ver = in.readUnsignedShort();
        if (ver > VERSION) throw new IOException("文件版本过新: " + ver);

        Models.ClassData c = new Models.ClassData();
        c.name = readStr(in);

        int plusCount = in.readUnsignedByte();
        for (int i = 0; i < 10; i++) c.reasonPlus[i] = readStr(in);
        int minusCount = in.readUnsignedByte();
        for (int i = 0; i < 10; i++) c.reasonMinus[i] = readStr(in);

        int n = in.readUnsignedShort();
        for (int i = 0; i < n; i++) {
            int id = in.readUnsignedShort();
            String name = readStr(in);
            c.students.add(new Models.Student(id, name));
        }

        int rc = in.readInt();
        for (int i = 0; i < rc; i++) {
            Models.Record r = new Models.Record();
            r.seq = in.readUnsignedShort();
            r.studentId = in.readUnsignedShort();
            r.delta = in.readShort();
            r.reason = (byte) in.readUnsignedByte();
            r.flags = (byte) in.readUnsignedByte();
            r.timestamp = in.readInt() & 0xFFFFFFFFL;
            c.records.add(r);
        }

        // 原因表为空时按 0 处理
        if (plusCount == 0) for (int i = 0; i < 10; i++) c.reasonPlus[i] = "";
        if (minusCount == 0) for (int i = 0; i < 10; i++) c.reasonMinus[i] = "";

        return c;
    }

    private static String readStr(DataInputStream in) throws IOException {
        int len = in.readUnsignedByte();
        byte[] b = new byte[len];
        in.readFully(b);
        return new String(b, StandardCharsets.UTF_8);
    }
}
