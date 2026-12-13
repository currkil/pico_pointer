package com.pico.pointer;

import java.io.File;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;

/**
 * 冒烟测试：不需要接 Pico 就能验证「协议编解码 / 字形生成 / 导出」这些最容易写错的地方。
 * 运行：java -cp build\classes com.pico.pointer.SelfTest
 */
public final class SelfTest {

    private static int passed = 0;
    private static int failed = 0;

    public static void main(String[] args) {
        testFrameRoundTrip();
        testParseWithGarbage();
        testParseBadCrc();
        testParseTruncationTrap();
        testFrameLengths();
        testGlyph();
        testExport();
        testStudentPacking();
        testPpRoundTrip();

        System.out.println();
        System.out.println("==================================");
        System.out.println(" 通过 " + passed + " 项，失败 " + failed + " 项");
        System.out.println("==================================");
        if (failed > 0) System.exit(1);
    }

    // ------------------------------------------------------------------ 用例

    private static void testFrameRoundTrip() {
        byte[] payload = {0x00, 0x01, 0x02, 0x7F, (byte) 0x80, (byte) 0xFF};
        byte[] frame = PicoLink.buildFrame(0x02, 7, payload);
        check("帧头", frame[0] == (byte) 0xA5 && frame[1] == 0x5A);
        check("帧长度", frame.length == 6 + payload.length + 2);

        byte[] parsed = PicoLink.parseResponse(frame);
        check("回环解析", parsed != null && parsed.length == payload.length);
        if (parsed != null) {
            boolean same = true;
            for (int i = 0; i < payload.length; i++) same &= parsed[i] == payload[i];
            check("回环内容一致", same);
        }
    }

    private static void testParseWithGarbage() {
        // 模拟设备日志混进数据流（之前 44 字节报错就是这个）
        byte[] log = "storage: internal flash @0x170000 (512KB)\r\n".getBytes(StandardCharsets.US_ASCII);
        byte[] payload = {0x00, 0x00, 0x00, 0x01, 0x00};
        byte[] frame = PicoLink.buildFrame(0x02, 3, payload);

        byte[] mixed = new byte[log.length + frame.length];
        System.arraycopy(log, 0, mixed, 0, log.length);
        System.arraycopy(frame, 0, mixed, log.length, frame.length);

        byte[] parsed = PicoLink.parseResponse(mixed);
        check("带前置日志仍能解析", parsed != null && parsed.length == payload.length);
    }

    private static void testParseTruncationTrap() {
        // 开头两字节像帧头但长度离谱 —— 以前会让整个解析直接放弃
        byte[] payload = new byte[320];
        for (int i = 0; i < payload.length; i++) payload[i] = (byte) i;
        byte[] frame = PicoLink.buildFrame(0x20, 3, payload);

        byte[] mixed = new byte[frame.length + 2];
        mixed[0] = (byte) 0xA5;
        mixed[1] = (byte) 0x5A;            // 假帧头
        System.arraycopy(frame, 0, mixed, 2, frame.length);

        byte[] parsed = PicoLink.parseResponse(mixed);
        check("假帧头后面仍能找到真帧", parsed != null && parsed.length == payload.length);
    }

    private static void testParseBadCrc() {
        byte[] payload = {0x00, 0x01};
        byte[] frame = PicoLink.buildFrame(0x02, 1, payload);
        frame[frame.length - 1] ^= 0xFF; // 破坏 CRC
        check("CRC 错误被拒绝", PicoLink.parseResponse(frame) == null);

        check("空数据被拒绝", PicoLink.parseResponse(new byte[0]) == null);
        check("截断帧被拒绝", PicoLink.parseResponse(java.util.Arrays.copyOf(frame, 4)) == null);
    }

    private static void testFrameLengths() {
        // 各命令的典型 payload 长度都要能编解码
        int[] lens = {0, 1, 20, 210, 680, 960};
        for (int len : lens) {
            byte[] payload = new byte[len];
            for (int i = 0; i < len; i++) payload[i] = (byte) (i * 7);
            byte[] frame = PicoLink.buildFrame(0x31, 0, payload);
            byte[] parsed = PicoLink.parseResponse(frame);
            check("长度 " + len + " 编解码", parsed != null && parsed.length == len);
        }
    }

    private static void testGlyph() {
        byte[] g = GlyphGen.render('张');
        int bits = 0;
        for (byte b : g) bits += Integer.bitCount(b & 0xFF);
        check("汉字点阵非空(张, " + bits + " 点)", bits > 20);

        Map<Integer, byte[]> map = GlyphGen.collect(List.of("张三", "李四", "ABC"));
        check("收集姓名用字(去重, " + map.size() + " 个)", map.size() == 4);
    }

    private static void testExport() {
        Models.ClassData c = new Models.ClassData();
        c.name = "测试班";
        c.students.add(new Models.Student(1, "张三"));
        c.students.add(new Models.Student(2, "李四"));
        Models.Record r = new Models.Record();
        r.seq = 1;
        r.studentId = 1;
        r.delta = 5;
        r.reason = 0;
        r.timestamp = 1700000000L;
        c.records.add(r);

        try {
            File csv = File.createTempFile("smoke", ".csv");
            Export.writeCsv(csv, Export.summaryRows(c));
            check("CSV 生成(" + csv.length() + "B)", csv.length() > 20);

            File xlsx = File.createTempFile("smoke", ".xlsx");
            Export.writeXlsx(xlsx, List.of("积分汇总", "流水账"),
                    List.of(Export.summaryRows(c), Export.recordRows(c)));
            check("XLSX 生成(" + xlsx.length() + "B)", xlsx.length() > 200);

            csv.delete();
            xlsx.delete();
        } catch (Exception e) {
            check("导出异常: " + e.getMessage(), false);
        }
    }

    private static void testStudentPacking() {
        // 学生记录定长 32 字节；这条之前写错过（只发 22 字节，设备报错误码 1）
        byte[] rec = new byte[PicoLink.STUDENT_SIZE];
        check("学生记录长度=32", rec.length == 32);
    }

    private static void testPpRoundTrip() {
        try {
            Models.ClassData c = new Models.ClassData();
            c.name = "测试班";
            c.reasonPlus[0] = "回答问题";
            c.reasonMinus[0] = "上课不专心";
            c.students.add(new Models.Student(1, "张三"));
            c.students.add(new Models.Student(2, "李四"));
            Models.Record r = new Models.Record();
            r.seq = 1; r.studentId = 1; r.delta = 5; r.reason = 0; r.flags = 0; r.timestamp = 1700000000L;
            c.records.add(r);

            File f = File.createTempFile("ppsmoke", ".pp");
            PpFile.write(f, c);
            Models.ClassData d = PpFile.read(f);
            check("PP 往返(班级名)", "测试班".equals(d.name));
            check("PP 往返(学生数)", d.students.size() == 2);
            check("PP 往返(记录数)", d.records.size() == 1 && d.records.get(0).delta == 5);
            f.delete();
        } catch (Exception e) {
            check("PP 往返异常: " + e.getMessage(), false);
        }
    }

    // ------------------------------------------------------------------ 工具

    private static void check(String name, boolean ok) {
        if (ok) {
            passed++;
            System.out.println("  [OK]   " + name);
        } else {
            failed++;
            System.out.println("  [FAIL] " + name);
        }
    }
}
