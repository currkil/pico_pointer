#include "FontStore.hpp"
#include <cstring>

static uint16_t rd16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static void wr16(uint8_t *p, uint16_t v) { p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; }

void FontStore::load()
{
	uint8_t hdr[8] = {0};
	_flash.read(0, hdr, sizeof(hdr));
	if (!(hdr[0] == 'F' && hdr[1] == 'N' && hdr[2] == 'T' && hdr[3] == '1'))
	{
		_count = 0;
		return;
	}
	uint16_t n = rd16(hdr + 4);
	if (n > FONT_MAX_GLYPHS) n = FONT_MAX_GLYPHS;

	// 把码点索引读进 RAM，渲染时查找才快
	for (uint16_t i = 0; i < n; i++)
	{
		uint8_t e[FONT_ENTRY_SIZE];
		_flash.read(FONT_DATA_OFF + (uint32_t)i * FONT_ENTRY_SIZE, e, sizeof(e));
		_codes[i] = rd16(e);
	}
	_count = n;
}

void FontStore::writeHeader()
{
	uint8_t hdr[8] = {'F', 'N', 'T', '1', 0, 0, 0, 0};
	wr16(hdr + 4, _count);
	_flash.eraseSector(0);
	_flash.write(0, hdr, sizeof(hdr));
	_flash.flush(); // 片内 Flash 走页缓存，不刷下去等于没写
}

void FontStore::begin()
{
	_count = 0;
	// 头扇区 + 数据区全部擦一遍，保证后面能直接写
	_flash.eraseSector(0);
	for (uint32_t off = FONT_DATA_OFF; off < FONT_AREA_SIZE; off += 4096)
	{
		_flash.eraseSector(off);
	}
	writeHeader();
}

bool FontStore::add(uint16_t code, const uint8_t *bits)
{
	if (_count >= FONT_MAX_GLYPHS) return false;

	uint32_t addr = FONT_DATA_OFF + (uint32_t)_count * FONT_ENTRY_SIZE;
	uint8_t e[FONT_ENTRY_SIZE];
	wr16(e, code);
	memcpy(e + 2, bits, 32);
	_flash.write(addr, e, sizeof(e));

	_codes[_count] = code;
	_count++;
	return true;
}

void FontStore::end()
{
	writeHeader();   // 内部已经 flush
	_flash.flush();  // 再把数据区最后一页落盘
}

const uint8_t *FontStore::find(uint16_t code)
{
	for (uint16_t i = 0; i < _count; i++)
	{
		if (_codes[i] == code)
		{
			_flash.read(FONT_DATA_OFF + (uint32_t)i * FONT_ENTRY_SIZE + 2, _buf, 32);
			return _buf;
		}
	}
	return nullptr;
}
