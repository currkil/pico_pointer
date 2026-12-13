#ifndef W25Q128_HPP
#define W25Q128_HPP

#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "FlashBackend.hpp"

class W25Q128 : public FlashBackend {
public:
    W25Q128(spi_inst_t *spi, uint cs_pin);

    void init();

    uint32_t readJedecId();

    // 读数据：按字节
    void read(uint32_t addr, uint8_t *buf, uint32_t len) override;

    // 写数据：按字节
    void write(uint32_t addr, const uint8_t *buf, uint32_t len) override;

    void eraseSector(uint32_t addr) override;
    void eraseBlock64K(uint32_t addr);
    void eraseChip();
    void waitBusy();

    // ---- 诊断用：把内部命令暴露出来 ----
    void writeEnable();        /**< 0x06 */
    uint8_t status();          /**< 读状态寄存器 1（bit0 = BUSY, bit1 = WEL） */
    uint8_t status2();         /**< 读状态寄存器 2（0x35） */
    void csLow();              /**< 手动拉低片选 */
    void csHigh();             /**< 手动释放片选 */
    void sendCmd(uint8_t c);   /**< 只发一个命令字节（CS 自己控制） */
    void writeStatus1(uint8_t v); /**< 写状态寄存器 1（0x01），用于清块保护 */
    void writeStatus2(uint8_t v); /**< 写状态寄存器 2（0x31） */
    uint8_t status3();            /**< 读状态寄存器 3（0x15，JV 系列有 WPS 位） */
    void cmdWithAddr(uint8_t cmd, uint32_t addr); /**< 发 命令+3字节地址（如 0x39 单块解锁） */
    void cmdOnly(uint8_t cmd);    /**< 只发一个命令（如 0x98 全局解锁） */

    // ---- 4 字节地址模式（25Q128JV 有可能停在这个模式）----
    void eraseSector4(uint32_t addr);                              /**< 0x21 */
    void pageProgram4(uint32_t addr, const uint8_t *buf, uint16_t len); /**< 0x12 */
    void read4(uint32_t addr, uint8_t *buf, uint32_t len);         /**< 0x13 */

private:
    spi_inst_t *_spi;
    uint _cs;

    void csSelect();
    void csDeselect();
    uint8_t readStatus();
    void pageProgram(uint32_t addr, const uint8_t *buf, uint16_t len);
};

#endif
