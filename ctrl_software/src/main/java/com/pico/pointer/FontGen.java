package com.pico.pointer;

import java.io.File;
import java.io.FileOutputStream;
import java.io.OutputStreamWriter;
import java.io.Writer;
import java.nio.charset.StandardCharsets;
import java.util.LinkedHashSet;
import java.util.Set;

/**
 * 用和上传字库**完全相同**的渲染器（GlyphGen）生成内置字库，
 * 保证两者字形、字重、对齐方式完全一致。
 *
 * 运行：java -cp build\classes com.pico.pointer.FontGen [输出目录]
 * 默认输出到 ../handware/st7789/
 */
public final class FontGen {

    // 内置字库覆盖的界面用字（改这里后重跑本程序即可）
    private static final String TEXT =
            "存储空间已满已保存名单输入学号名单为空班级输入分数加减分学号"
                    + "选择原因回答问题上课不专心无原因PC已更改已更新同步完成休眠中"
                    + "记录人字库排序按值无效";

    public static void main(String[] args) throws Exception {
        String dir = args.length > 0 ? args[0] : "../handware/st7789";
        File outDir = new File(dir);
        if (!outDir.exists() && !outDir.mkdirs()) {
            System.err.println("无法创建目录: " + outDir.getAbsolutePath());
            System.exit(1);
        }

        Set<Integer> codes = new LinkedHashSet<>();
        for (int i = 0; i < TEXT.length(); ) {
            int cp = TEXT.codePointAt(i);
            i += Character.charCount(cp);
            if (cp != ' ' && cp != '\n' && cp != '\r') codes.add(cp);
        }

        StringBuilder cpp = new StringBuilder();
        cpp.append("/*!\n");
        cpp.append("\t@file     ST7789_TFT_Font_CN.cpp\n");
        cpp.append("\t@brief    16x16 汉字点阵（由 ctrl_software 的 FontGen 生成，请勿手改）\n");
        cpp.append("\t@note     和 PC 上传的用户字库使用同一个渲染器，字形完全一致\n");
        cpp.append("\t\t  每字 32 字节，行优先，每行 2 字节，MSB 在左\n");
        cpp.append("*/\n\n");
        cpp.append("#include \"ST7789_TFT_Font_CN.hpp\"\n\n");

        for (int cp : codes) {
            byte[] g = GlyphGen.render((char) cp);
            cpp.append("// ").appendCodePoint(cp).append(String.format("  U+%04X\n", cp));
            cpp.append("static const uint8_t CN_").append(String.format("%04X", cp)).append("[32] = {");
            for (int i = 0; i < g.length; i++) {
                if (i > 0) cpp.append(", ");
                cpp.append(String.format("0x%02X", g[i] & 0xFF));
            }
            cpp.append("};\n\n");
        }

        cpp.append("const CNGlyph16 CN_FONT_16x16[] = {\n");
        for (int cp : codes) {
            cpp.append("\t{0x").append(String.format("%04X", cp)).append(", CN_")
               .append(String.format("%04X", cp)).append("}, // ").appendCodePoint(cp).append("\n");
        }
        cpp.append("};\n\n");
        cpp.append("const uint16_t CN_FONT_16x16_COUNT = sizeof(CN_FONT_16x16) / sizeof(CN_FONT_16x16[0]);\n\n");
        cpp.append("/*!\n\t@brief  按 Unicode 码点查 16x16 字形\n\t@return 32 字节点阵指针，找不到返回 nullptr\n*/\n");
        cpp.append("const uint8_t *CN_Font16x16Find(uint16_t code)\n{\n");
        cpp.append("\tfor (uint16_t i = 0; i < CN_FONT_16x16_COUNT; i++)\n\t{\n");
        cpp.append("\t\tif (CN_FONT_16x16[i].code == code)\n\t\t\treturn CN_FONT_16x16[i].bits;\n");
        cpp.append("\t}\n\treturn nullptr;\n}\n");

        File cppFile = new File(outDir, "ST7789_TFT_Font_CN.cpp");
        try (Writer w = new OutputStreamWriter(new FileOutputStream(cppFile), StandardCharsets.UTF_8)) {
            w.write(cpp.toString());
        }

        String hpp = "/*!\n\t@file     ST7789_TFT_Font_CN.hpp\n"
                + "\t@brief    16x16 汉字点阵（由 ctrl_software 的 FontGen 生成，请勿手改）\n*/\n"
                + "#pragma once\n\n#include <stdint.h>\n\n"
                + "struct CNGlyph16\n{\n\tuint16_t code;\n\tconst uint8_t *bits;\n};\n\n"
                + "extern const CNGlyph16 CN_FONT_16x16[];\n"
                + "extern const uint16_t CN_FONT_16x16_COUNT;\n\n"
                + "const uint8_t *CN_Font16x16Find(uint16_t code);\n";
        try (Writer w = new OutputStreamWriter(new FileOutputStream(new File(outDir, "ST7789_TFT_Font_CN.hpp")), StandardCharsets.UTF_8)) {
            w.write(hpp);
        }

        System.out.println("已生成 " + codes.size() + " 个字形 -> " + outDir.getAbsolutePath());
    }
}
