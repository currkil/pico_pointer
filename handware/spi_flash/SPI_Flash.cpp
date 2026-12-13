#include "SPI_Flash.hpp"

#define CMD_WRITE_ENABLE   0x06
#define CMD_READ_STATUS    0x05
#define CMD_READ_DATA      0x03
#define CMD_PAGE_PROGRAM   0x02
#define CMD_SECTOR_ERASE   0x20
#define CMD_BLOCK_ERASE    0xD8
#define CMD_CHIP_ERASE     0xC7
#define CMD_JEDEC_ID       0x9F

#define PAGE_SIZE          256
#define SECTOR_SIZE        4096

#define SPI_MISO 12

W25Q128::W25Q128(spi_inst_t *spi, uint cs_pin)
    : _spi(spi), _cs(cs_pin) {}

void W25Q128::init() {
    gpio_set_function(SPI_MISO, GPIO_FUNC_SPI);
    gpio_init(_cs);
    gpio_set_dir(_cs, GPIO_OUT);
    gpio_put(_cs, 1);
}

void W25Q128::csSelect()   { gpio_put(_cs, 0); }
void W25Q128::csDeselect() { gpio_put(_cs, 1); }

// ---- 诊断用接口 ----
void W25Q128::csLow()  { csSelect(); }
void W25Q128::csHigh() { csDeselect(); }
uint8_t W25Q128::status() { return readStatus(); }
void W25Q128::sendCmd(uint8_t c) { spi_write_blocking(_spi, &c, 1); }

uint8_t W25Q128::status2() {
    uint8_t cmd = 0x35;
    uint8_t v = 0;
    csSelect();
    spi_write_blocking(_spi, &cmd, 1);
    spi_read_blocking(_spi, 0x00, &v, 1);
    csDeselect();
    return v;
}

void W25Q128::writeStatus1(uint8_t v) {
    uint8_t cmd[2] = {0x01, v};
    writeEnable();
    csSelect();
    spi_write_blocking(_spi, cmd, 2);
    csDeselect();
    waitBusy();
}

void W25Q128::writeStatus2(uint8_t v) {
    uint8_t cmd[2] = {0x31, v};
    writeEnable();
    csSelect();
    spi_write_blocking(_spi, cmd, 2);
    csDeselect();
    waitBusy();
}

uint8_t W25Q128::status3() {
    uint8_t cmd = 0x15;
    uint8_t v = 0;
    csSelect();
    spi_write_blocking(_spi, &cmd, 1);
    spi_read_blocking(_spi, 0x00, &v, 1);
    csDeselect();
    return v;
}

void W25Q128::cmdWithAddr(uint8_t cmd, uint32_t addr) {
    uint8_t b[4] = {cmd,
                    (uint8_t)((addr >> 16) & 0xFF),
                    (uint8_t)((addr >> 8) & 0xFF),
                    (uint8_t)(addr & 0xFF)};
    csSelect();
    spi_write_blocking(_spi, b, 4);
    csDeselect();
    waitBusy();
}

void W25Q128::cmdOnly(uint8_t cmd) {
    csSelect();
    spi_write_blocking(_spi, &cmd, 1);
    csDeselect();
    waitBusy();
}

// ---------- 4 字节地址版本 ----------
static inline void be32(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

void W25Q128::eraseSector4(uint32_t addr) {
    uint8_t b[5];
    b[0] = 0x21;
    be32(b + 1, addr);
    writeEnable();
    csSelect();
    spi_write_blocking(_spi, b, 5);
    csDeselect();
    waitBusy();
}

void W25Q128::pageProgram4(uint32_t addr, const uint8_t *buf, uint16_t len) {
    uint8_t b[5];
    b[0] = 0x12;
    be32(b + 1, addr);
    writeEnable();
    csSelect();
    spi_write_blocking(_spi, b, 5);
    spi_write_blocking(_spi, buf, len);
    csDeselect();
    waitBusy();
}

void W25Q128::read4(uint32_t addr, uint8_t *buf, uint32_t len) {
    uint8_t b[5];
    b[0] = 0x13;
    be32(b + 1, addr);
    csSelect();
    spi_write_blocking(_spi, b, 5);
    spi_read_blocking(_spi, 0x00, buf, len);
    csDeselect();
}

uint32_t W25Q128::readJedecId() {
    uint8_t cmd = CMD_JEDEC_ID;
    uint8_t id[3] = {0};

    csSelect();
    spi_write_blocking(_spi, &cmd, 1);
    spi_read_blocking(_spi, 0x00, id, 3);
    csDeselect();

    return ((uint32_t)id[0] << 16) | ((uint32_t)id[1] << 8) | id[2];
}

uint8_t W25Q128::readStatus() {
    uint8_t cmd = CMD_READ_STATUS;
    uint8_t status = 0;

    csSelect();
    spi_write_blocking(_spi, &cmd, 1);
    spi_read_blocking(_spi, 0x00, &status, 1);
    csDeselect();

    return status;
}

void W25Q128::waitBusy() {
    while (readStatus() & 0x01) {
        tight_loop_contents();
    }
}

void W25Q128::writeEnable() {
    uint8_t cmd = CMD_WRITE_ENABLE;
    csSelect();
    spi_write_blocking(_spi, &cmd, 1);
    csDeselect();
}

void W25Q128::read(uint32_t addr, uint8_t *buf, uint32_t len) {
    uint8_t cmd[4];
    cmd[0] = CMD_READ_DATA;
    cmd[1] = (addr >> 16) & 0xFF;
    cmd[2] = (addr >> 8) & 0xFF;
    cmd[3] = addr & 0xFF;

    csSelect();
    spi_write_blocking(_spi, cmd, 4);
    spi_read_blocking(_spi, 0x00, buf, len);
    csDeselect();
}

void W25Q128::pageProgram(uint32_t addr, const uint8_t *buf, uint16_t len) {
    if (len > PAGE_SIZE) len = PAGE_SIZE;

    uint8_t cmd[4];
    cmd[0] = CMD_PAGE_PROGRAM;
    cmd[1] = (addr >> 16) & 0xFF;
    cmd[2] = (addr >> 8) & 0xFF;
    cmd[3] = addr & 0xFF;

    writeEnable();

    csSelect();
    spi_write_blocking(_spi, cmd, 4);
    spi_write_blocking(_spi, buf, len);
    csDeselect();

    waitBusy();
}

void W25Q128::write(uint32_t addr, const uint8_t *buf, uint32_t len) {
    while (len > 0) {
        uint32_t pageOffset = addr % PAGE_SIZE;
        uint32_t pageRemain = PAGE_SIZE - pageOffset;
        uint16_t chunk = (len < pageRemain) ? (uint16_t)len : (uint16_t)pageRemain;

        pageProgram(addr, buf, chunk);

        addr += chunk;
        buf += chunk;
        len -= chunk;
    }
}

void W25Q128::eraseSector(uint32_t addr) {
    uint8_t cmd[4];
    cmd[0] = CMD_SECTOR_ERASE;
    cmd[1] = (addr >> 16) & 0xFF;
    cmd[2] = (addr >> 8) & 0xFF;
    cmd[3] = addr & 0xFF;

    writeEnable();
    csSelect();
    spi_write_blocking(_spi, cmd, 4);
    csDeselect();
    waitBusy();
}

void W25Q128::eraseBlock64K(uint32_t addr) {
    uint8_t cmd[4];
    cmd[0] = CMD_BLOCK_ERASE;
    cmd[1] = (addr >> 16) & 0xFF;
    cmd[2] = (addr >> 8) & 0xFF;
    cmd[3] = addr & 0xFF;

    writeEnable();
    csSelect();
    spi_write_blocking(_spi, cmd, 4);
    csDeselect();
    waitBusy();
}

void W25Q128::eraseChip() {
    uint8_t cmd = CMD_CHIP_ERASE;
    writeEnable();
    csSelect();
    spi_write_blocking(_spi, &cmd, 1);
    csDeselect();
    waitBusy();
}