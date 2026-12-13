#ifndef FLASH_BACKEND_HPP
#define FLASH_BACKEND_HPP

#include "pico/stdlib.h"

/**
 * 存储后端接口。
 *
 * 上层（ClassStore）只关心"按地址读、按地址写、擦一个扇区"，
 * 具体是外部 W25Q128 还是 Pico 片内 Flash，由 pico_pointer.cpp 选择。
 */
class FlashBackend
{
public:
	virtual ~FlashBackend() {}

	/** 读任意长度到 buf */
	virtual void read(uint32_t addr, uint8_t *buf, uint32_t len) = 0;

	/** 写任意长度（目标区域必须已经擦过） */
	virtual void write(uint32_t addr, const uint8_t *buf, uint32_t len) = 0;

	/** 擦除 addr 所在的 4KB 扇区 */
	virtual void eraseSector(uint32_t addr) = 0;

	/** 把内部缓存的内容落盘（片内 Flash 用；外部 Flash 为空实现） */
	virtual void flush() {}
};

#endif // FLASH_BACKEND_HPP
