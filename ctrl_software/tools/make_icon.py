#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""生成企鹅图标（Duke 风格）duke.ico，多尺寸打包给 exe 用。"""

from PIL import Image, ImageDraw

SIZES = [16, 24, 32, 48, 64, 128, 256]


def draw_penguin(size):
    S = 256  # 先在 256 上画，再缩放到各尺寸
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)

    # 身体（黑）
    d.ellipse([40, 30, 216, 236], fill=(28, 32, 40, 255))
    # 肚子（白）
    d.ellipse([74, 96, 182, 228], fill=(245, 247, 250, 255))
    # 头顶高光
    d.ellipse([86, 44, 170, 108], fill=(46, 52, 64, 255))

    # 眼睛（白眼球 + 黑瞳）
    d.ellipse([92, 78, 124, 112], fill=(255, 255, 255, 255))
    d.ellipse([132, 78, 164, 112], fill=(255, 255, 255, 255))
    d.ellipse([101, 88, 115, 104], fill=(20, 22, 28, 255))
    d.ellipse([141, 88, 155, 104], fill=(20, 22, 28, 255))
    # 眼神光
    d.ellipse([104, 90, 109, 95], fill=(255, 255, 255, 255))
    d.ellipse([144, 90, 149, 95], fill=(255, 255, 255, 255))

    # 嘴（橙色三角）
    d.polygon([(112, 112), (144, 112), (128, 132)], fill=(255, 156, 40, 255))

    # 翅膀
    d.polygon([(44, 120), (24, 176), (60, 190), (74, 140)], fill=(20, 24, 32, 255))
    d.polygon([(212, 120), (232, 176), (196, 190), (182, 140)], fill=(20, 24, 32, 255))

    # 脚
    d.ellipse([78, 214, 126, 244], fill=(255, 156, 40, 255))
    d.ellipse([130, 214, 178, 244], fill=(255, 156, 40, 255))

    return img.resize((size, size), Image.LANCZOS)


def main():
    frames = [draw_penguin(s) for s in SIZES]
    out = "duke.ico"
    frames[-1].save(out, format="ICO", sizes=[(s, s) for s in SIZES])
    # 同时存一张 png 方便预览
    draw_penguin(256).save("duke.png")
    print("已生成", out)


if __name__ == "__main__":
    main()
