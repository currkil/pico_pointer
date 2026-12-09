#ifndef W25Q128_HPP
#define W25Q128_HPP

#include "pico/stdlib.h"
#include "hardware/spi.h"

class W25Q128 {
public:
    W25Q128(spi_inst_t *spi, uint cs_pin);

    void init();

    uint32_t readJedecId();

    // 读数据：按字节
    void read(uint32_t addr, uint8_t *buf, uint32_t len);

    // 写数据：按字节
    void write(uint32_t addr, const uint8_t *buf, uint32_t len);

    void eraseSector(uint32_t addr);
    void eraseBlock64K(uint32_t addr);
    void eraseChip();
    void waitBusy();

private:
    spi_inst_t *_spi;
    uint _cs;

    void csSelect();
    void csDeselect();
    void writeEnable();
    uint8_t readStatus();
    void pageProgram(uint32_t addr, const uint8_t *buf, uint16_t len);
};

#endif