/*!
	@file     ST7789_TFT_Font_CN.hpp
	@brief    16x16 汉字点阵（由 ctrl_software 的 FontGen 生成，请勿手改）
*/
#pragma once

#include <stdint.h>

struct CNGlyph16
{
	uint16_t code;
	const uint8_t *bits;
};

extern const CNGlyph16 CN_FONT_16x16[];
extern const uint16_t CN_FONT_16x16_COUNT;

const uint8_t *CN_Font16x16Find(uint16_t code);
