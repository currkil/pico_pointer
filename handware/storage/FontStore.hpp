#ifndef FONT_STORE_HPP
#define FONT_STORE_HPP

#include "pico/stdlib.h"
#include "FlashBackend.hpp"

// 用户字库（PC 刻录名单时自动生成并上传）
// 布局：区域首扇区放头（magic + count），后面放 34 字节一条的字形：
//       code u16 + 32 字节点阵
#define FONT_MAX_GLYPHS 1024
#define FONT_ENTRY_SIZE 34
#define FONT_DATA_OFF   0x1000u   // 头占第一个扇区
#define FONT_AREA_SIZE  0xE000u   // 56KB -> 1686 条

class FontStore
{
public:
	explicit FontStore(FlashBackend &flash) : _flash(flash) {}

	/** 上电读取头，加载已刻录的字形索引 */
	void load();

	/** 开始新一批：清空并擦除整个区域 */
	void begin();

	/** 追加一条字形 */
	bool add(uint16_t code, const uint8_t *bits);

	/** 收尾：把数量写回头 */
	void end();

	/** 把页缓存刷入 Flash（片内后端用，必须调用否则断电丢失） */
	void flush() { _flash.flush(); }

	/** 查字形，找不到返回 nullptr（返回的内部缓冲在下一次 find 前有效） */
	const uint8_t *find(uint16_t code);

	uint16_t count() const { return _count; }

private:
	FlashBackend &_flash;
	uint16_t _count = 0;
	uint16_t _codes[FONT_MAX_GLYPHS] = {0};
	uint8_t _buf[32] = {0};

	void writeHeader();
};

#endif // FONT_STORE_HPP
