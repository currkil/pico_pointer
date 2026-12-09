/*!
	@file     ST7789_TFT_Font_CN.hpp
	@brief    16x16 汉字点阵（由 tools/gen_cn_font.py 自动生成，请勿手改）

	@note     要加字（例如人名）：改 tools/gen_cn_font.py 里的 TEXT，重新跑一遍脚本
*/
#pragma once

#include <stdint.h>

/*! 一个 16x16 汉字字形 */
struct CNGlyph16
{
	uint16_t code;       /**< Unicode 码点 */
	const uint8_t *bits; /**< 32 字节点阵，行优先，每行 2 字节，MSB 在左 */
};

extern const CNGlyph16 CN_FONT_16x16[];      /**< 汉字表，按码点升序 */
extern const uint16_t CN_FONT_16x16_COUNT;   /**< 表项个数 */

/*! 查字形，找不到返回 nullptr */
const uint8_t *CN_Font16x16Find(uint16_t code);
