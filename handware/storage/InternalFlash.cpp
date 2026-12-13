#include "InternalFlash.hpp"
#include "hardware/flash.h"
#include "hardware/sync.h"
#include <cstring>

#define FLASH_PAGE 256u
#define FLASH_SECTOR 4096u

void InternalFlash::loadPage(uint32_t pageAddr)
{
	if (_pageAddr == pageAddr) return;
	programPage();
	_pageAddr = pageAddr;
	_dirty = false;
	memcpy(_page, (const void *)(XIP_BASE + _base + pageAddr), FLASH_PAGE);
}

void InternalFlash::programPage()
{
	if (!_dirty || _pageAddr == NO_PAGE) return;

	uint32_t ints = save_and_disable_interrupts();
	flash_range_program(_base + _pageAddr, _page, FLASH_PAGE);
	restore_interrupts(ints);

	_dirty = false;
}

void InternalFlash::read(uint32_t addr, uint8_t *buf, uint32_t len)
{
	while (len > 0)
	{
		uint32_t pageAddr = addr & ~(FLASH_PAGE - 1);
		uint32_t off = addr - pageAddr;
		uint32_t n = FLASH_PAGE - off;
		if (n > len) n = len;

		if (_pageAddr == pageAddr && _dirty)
		{
			// 还没落盘的改动，直接从缓存读，保证一致性
			memcpy(buf, _page + off, n);
		}
		else
		{
			memcpy(buf, (const void *)(XIP_BASE + _base + addr), n);
		}
		buf += n;
		addr += n;
		len -= n;
	}
}

void InternalFlash::write(uint32_t addr, const uint8_t *buf, uint32_t len)
{
	while (len > 0)
	{
		uint32_t pageAddr = addr & ~(FLASH_PAGE - 1);
		uint32_t off = addr - pageAddr;
		uint32_t n = FLASH_PAGE - off;
		if (n > len) n = len;

		loadPage(pageAddr);
		memcpy(_page + off, buf, n);
		_dirty = true;

		buf += n;
		addr += n;
		len -= n;
	}
}

void InternalFlash::eraseSector(uint32_t addr)
{
	// 先把缓存里的脏页落盘，避免被擦掉后丢失（顺序写场景下通常已经落好了）
	programPage();
	_pageAddr = NO_PAGE;
	_dirty = false;

	uint32_t sector = addr & ~(FLASH_SECTOR - 1);
	uint32_t ints = save_and_disable_interrupts();
	flash_range_erase(_base + sector, FLASH_SECTOR);
	restore_interrupts(ints);
}

void InternalFlash::flush()
{
	programPage();
}
