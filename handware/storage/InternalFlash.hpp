#ifndef INTERNAL_FLASH_HPP
#define INTERNAL_FLASH_HPP

#include "pico/stdlib.h"
#include "FlashBackend.hpp"

/**
 * Pico 片内 Flash 后端（RP2040 自带 2MB）。
 *
 * 约束（SDK 要求）：
 *   - flash_range_program：偏移必须 256 字节对齐、长度必须是 256 的整数倍
 *   - flash_range_erase  ：偏移必须 4096 字节对齐、长度必须是 4096 的整数倍
 *
 * 所以这里做了 256 字节的**页缓存**：所有小写入先改缓存，换页/读别的页/擦除/手动 flush
 * 时才真正编程整页。这样上层（16 字节一条记录）完全不用关心对齐。
 *
 * 注意：flash_range_* 执行期间 XIP 不可用，会短暂关中断（几十毫秒），
 *      所以不要在高频时序敏感的地方调用。
 */
class InternalFlash : public FlashBackend
{
public:
	explicit InternalFlash(uint32_t base) : _base(base) {}

	void read(uint32_t addr, uint8_t *buf, uint32_t len) override;
	void write(uint32_t addr, const uint8_t *buf, uint32_t len) override;
	void eraseSector(uint32_t addr) override;
	void flush() override;

private:
	uint32_t _base;
	static const uint32_t NO_PAGE = 0xFFFFFFFFu;
	uint8_t _page[256];
	uint32_t _pageAddr = NO_PAGE; /**< 缓存的页地址（相对偏移） */
	bool _dirty = false;

	void loadPage(uint32_t pageAddr);
	void programPage();
};

#endif // INTERNAL_FLASH_HPP
