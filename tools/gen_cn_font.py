#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
把汉字渲染成 16x16 点阵，生成 ST7789 驱动用的 C 字库。

用法：
    python tools/gen_cn_font.py

新增人名/新词：直接往下面 CHARS 里加字，重新跑一次即可。
生成物：
    handware/st7789/ST7789_TFT_Font_CN.hpp
    handware/st7789/ST7789_TFT_Font_CN.cpp
    tools/cn_font_preview.png        （预览图，确认字形没问题）
"""

import os
import sys

from PIL import Image, ImageDraw, ImageFont

# --------------------------------------------------------------------------
# 1. 需要点阵的字符（去重后按 Unicode 排序）
# --------------------------------------------------------------------------
TEXT = (
    # ---- 记录/提示 ----
    "存储空间已满"      # 记录写满提示
    "已保存"            # 写入成功提示
    # ---- 名单页 ----
    "名单"              # 标题
    "输入学号"          # 提示
    "名单为空"          # 没有学生
    "班级"              # 标题前缀
    # ---- 分数页 ----
    "输入分数"
    "加分"
    "减分"
    "学号"
    # ---- 原因页 ----
    "选择原因"
    "回答问题"
    "上课不专心"
    "无原因"
    # ---- 提示横幅 ----
    "PC已更改"
    "已更新"
    "同步完成"
    "休眠中"
    # 以后加人名，直接追加到这里，例如：
    # "张三李四王五"
)

# 候选字体：宋体在小字号下带点阵位图，16px 最清楚
FONT_CANDIDATES = [
    ("C:/Windows/Fonts/simsun.ttc", 0),
    ("C:/Windows/Fonts/simhei.ttf", 0),
    ("C:/Windows/Fonts/msyh.ttc", 0),
]

SIZE = 16

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_HPP = os.path.join(ROOT, "handware", "st7789", "ST7789_TFT_Font_CN.hpp")
OUT_CPP = os.path.join(ROOT, "handware", "st7789", "ST7789_TFT_Font_CN.cpp")
OUT_PNG = os.path.join(ROOT, "tools", "cn_font_preview.png")


def load_font():
    for path, index in FONT_CANDIDATES:
        if os.path.exists(path):
            try:
                return ImageFont.truetype(path, SIZE, index=index), path
            except OSError:
                continue
    sys.exit("找不到可用的中文字体，请修改 FONT_CANDIDATES")


def render(ch, font):
    """把单个汉字画进 16x16 灰度图，返回 16 行、每行 2 字节的点阵。"""
    img = Image.new("L", (SIZE, SIZE), 0)
    draw = ImageDraw.Draw(img)
    # 居中：用 anchor="mm" 让字形落在格子中央
    draw.text((SIZE / 2, SIZE / 2), ch, font=font, fill=255, anchor="mm")

    px = img.load()
    rows = []
    for y in range(SIZE):
        hi = 0
        lo = 0
        for x in range(SIZE):
            if px[x, y] >= 110:          # 阈值：>110 算亮点
                if x < 8:
                    hi |= 0x80 >> x
                else:
                    lo |= 0x80 >> (x - 8)
        rows.append(hi)
        rows.append(lo)
    return img, rows


def main():
    font, font_path = load_font()
    chars = sorted(set(ch for ch in TEXT if not ch.isspace()))
    print(f"字体: {font_path}")
    print(f"字符数: {len(chars)} -> {''.join(chars)}")

    glyphs = []
    for ch in chars:
        img, rows = render(ch, font)
        glyphs.append((ord(ch), ch, rows, img))

    # ---- 预览图：一行 8 个，放大 4 倍，带边框 ----
    cols = 8
    rows_n = (len(glyphs) + cols - 1) // cols
    scale = 4
    pad = 6
    cell = SIZE * scale + pad
    preview = Image.new("RGB", (cols * cell + pad, rows_n * cell + pad), (30, 30, 30))
    pd = ImageDraw.Draw(preview)
    for i, (_, ch, _, img) in enumerate(glyphs):
        cx = pad + (i % cols) * cell
        cy = pad + (i // cols) * cell
        big = img.point(lambda v: 255 if v >= 110 else 0).resize((SIZE * scale, SIZE * scale), Image.NEAREST)
        preview.paste(big.convert("RGB"), (cx, cy))
        pd.rectangle([cx - 1, cy - 1, cx + SIZE * scale, cy + SIZE * scale], outline=(90, 90, 90))
    preview.save(OUT_PNG)
    print(f"预览图: {OUT_PNG}")

    # ---- 生成 C 源文件 ----
    lines = []
    lines.append("/*!")
    lines.append("\t@file     ST7789_TFT_Font_CN.cpp")
    lines.append("\t@brief    16x16 汉字点阵（由 tools/gen_cn_font.py 自动生成，请勿手改）")
    lines.append(f"\t@note     字符集: {''.join(chars)}")
    lines.append("\t\t  每字 32 字节，行优先，每行 2 字节，MSB 在左")
    lines.append("*/")
    lines.append("")
    lines.append('#include "ST7789_TFT_Font_CN.hpp"')
    lines.append("")

    for code, ch, rows, _ in glyphs:
        name = f"CN_{code:04X}"
        body = ", ".join(f"0x{b:02X}" for b in rows)
        lines.append(f"// {ch}  U+{code:04X}")
        lines.append(f"static const uint8_t {name}[32] = {{{body}}};")
        lines.append("")

    lines.append("const CNGlyph16 CN_FONT_16x16[] = {")
    for code, ch, _, _ in glyphs:
        lines.append(f"\t{{0x{code:04X}, CN_{code:04X}}}, // {ch}")
    lines.append("};")
    lines.append("")
    lines.append("const uint16_t CN_FONT_16x16_COUNT = sizeof(CN_FONT_16x16) / sizeof(CN_FONT_16x16[0]);")
    lines.append("")
    lines.append("/*!")
    lines.append("\t@brief  按 Unicode 码点查 16x16 字形")
    lines.append("\t@param  code Unicode 码点")
    lines.append("\t@return 32 字节点阵指针，找不到返回 nullptr")
    lines.append("*/")
    lines.append("const uint8_t *CN_Font16x16Find(uint16_t code)")
    lines.append("{")
    lines.append("\tfor (uint16_t i = 0; i < CN_FONT_16x16_COUNT; i++)")
    lines.append("\t{")
    lines.append("\t\tif (CN_FONT_16x16[i].code == code)")
    lines.append("\t\t\treturn CN_FONT_16x16[i].bits;")
    lines.append("\t}")
    lines.append("\treturn nullptr;")
    lines.append("}")
    lines.append("")

    with open(OUT_CPP, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines))
    print(f"已生成: {OUT_CPP}")

    hpp = '''/*!
\t@file     ST7789_TFT_Font_CN.hpp
\t@brief    16x16 汉字点阵（由 tools/gen_cn_font.py 自动生成，请勿手改）

\t@note     要加字（例如人名）：改 tools/gen_cn_font.py 里的 TEXT，重新跑一遍脚本
*/
#pragma once

#include <stdint.h>

/*! 一个 16x16 汉字字形 */
struct CNGlyph16
{
\tuint16_t code;       /**< Unicode 码点 */
\tconst uint8_t *bits; /**< 32 字节点阵，行优先，每行 2 字节，MSB 在左 */
};

extern const CNGlyph16 CN_FONT_16x16[];      /**< 汉字表，按码点升序 */
extern const uint16_t CN_FONT_16x16_COUNT;   /**< 表项个数 */

/*! 查字形，找不到返回 nullptr */
const uint8_t *CN_Font16x16Find(uint16_t code);
'''
    with open(OUT_HPP, "w", encoding="utf-8", newline="\n") as f:
        f.write(hpp)
    print(f"已生成: {OUT_HPP}")


if __name__ == "__main__":
    main()
