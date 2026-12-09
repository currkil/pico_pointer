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