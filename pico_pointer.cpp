#include <stdio.h>
#include <string>
#include "pico/stdlib.h"
#include "Matrix_Keypad.hpp"
#include "ST7789_TFT.hpp"
#include "Pointer.hpp"
#include "ListSelector.hpp"
#include "SPI_Flash.hpp"

// ------------------------------- 板级配置 -------------------------------
#define TFT_SPI_INST spi1
// 排查阶段先降到 1MHz：整块显存刷黑 76800 像素也只要 1.2 秒
// 若 1MHz 下画面干净，再按 4M -> 8M -> 12M -> 18M 逐级往上试，找到这块板子的上限
#define TFT_SPI_KHZ 8000
#define TFT_PIN_SCK 10
#define TFT_PIN_MOSI 11
#define TFT_PIN_MISO 12
// 注意：下面填的全是 GPIO 编号，括号里是它在 Pico 排针上的位置。
//   排针 14 = GP10(SCK)   15 = GP11(MOSI)
//   排针 25 = GP19(CS)    24 = GP18(RES)
//   排针 26 = GP20(DC)    20 = GP15(BLK)
// 历史：GP17 / GP19 / GP22 接连失效，所以 CS/DC 都换过位置。
#define TFT_PIN_CS 19  // 排针 25
#define TFT_PIN_RST 18 // 排针 24
#define TFT_PIN_DC 20  // 排针 26（原 GP22 / 排针 29）
#define TFT_PIN_BLK 15 // 排针 20
#define TFT_WIDTH 240
#define TFT_HEIGHT 240

#define FLASH_PIN_CS 16

// =========================================================================
//  屏幕自检开关
//    TFT_BRINGUP_ONLY = 1 : 模式 A —— 整块物理显存(240x320)循环刷纯色
//    TFT_GEOM_TEST    = 1 : 模式 B —— 几何测试图（黑底 + 白边框 + 彩色线）
//  两个都是 0 时才是正常程序。
// =========================================================================
#define TFT_BRINGUP_ONLY 0
#define TFT_GEOM_TEST    0

// 改成 1：只做引脚输出测试（GP17/GP19/GP22/GP20 以 1Hz 方波翻转），不初始化屏幕。
// 用万用表量引脚对 GND，看到 0 <-> 3.3V 每秒跳变就说明引脚和线都活着。
#define TFT_PIN_TEST 0

// 改成 1 ：改用软件 SPI（GPIO 位翻转，约 500kHz），完全不碰 SPI 外设。
// 用来一锤定音区分「Pico 硬件 SPI 的模式/速率不对」和「接线或面板问题」。
#define TFT_USE_SWSPI 0

#define PAGE_SIZE   256
#define SECTOR_SIZE 4096

static ST7789_TFT tft;
static W25Q128 flash(spi1, FLASH_PIN_CS);

static const uint ROW_PINS[4] = {6, 7, 8, 9};
static const uint COL_PINS[4] = {2, 3, 4, 5};

// Flash 里流水账的存储位置
#define FLASH_RECORD_BASE   0x001000
#define FLASH_RECORD_MAX    0x100000   // 最多用到 1MB

// 流水账写指针（24 位地址，必须 uint32_t）
static uint32_t g_recordAddr = FLASH_RECORD_BASE;

/*!
    @brief 屏幕初始化
*/
static void tft_setup(void)
{
    tft.TFTInitScreenSize(0, 0, TFT_WIDTH, TFT_HEIGHT);
    tft.TFTSetupGPIO(TFT_PIN_RST, TFT_PIN_DC, TFT_PIN_CS, TFT_PIN_SCK, TFT_PIN_MOSI);

#if TFT_USE_SWSPI
    // 软件 SPI（GPIO 位翻转，- 1us 半周期 ≈ 500kHz，等效 SPI 模式 0）
    // 用于区分「Pico 的硬件 SPI 波形/模式有问题」和「接线/面板问题」
    tft.TFTInitSPIType((uint16_t)1);
    printf("tft: SOFTWARE SPI (bit-bang)\n");
#else
    tft.TFTInitSPIType(TFT_SPI_KHZ, TFT_SPI_INST);
    printf("tft: HARDWARE SPI %d kHz\n", TFT_SPI_KHZ);
#endif

    tft.TFTST7789InitializeV154(0); // 厂商初始化序列，0 = 竖屏
    printf("V154 sequence done, DC=%d\n", gpio_get(TFT_PIN_DC));

    // 打印实际引脚状态
    printf("CS(GP%d)=%d RST(GP%d)=%d DC(GP%d)=%d BLK(GP%d)=%d\n",
           TFT_PIN_CS, gpio_get(TFT_PIN_CS),
           TFT_PIN_RST, gpio_get(TFT_PIN_RST),
           TFT_PIN_DC, gpio_get(TFT_PIN_DC),
           TFT_PIN_BLK, gpio_get(TFT_PIN_BLK));

    tft.TFTBacklightSetup(TFT_PIN_BLK, true);
    tft.TFTBacklight(true);
    printf("After backlight: BLK=%d\n", gpio_get(TFT_PIN_BLK));
}

/*!
    @brief 把按键枚举转成对应的数字
    @return -1 表示不是数字键
*/
static int keyToDigit(Key k)
{
    switch (k) {
        case Key::K1:  return 1;
        case Key::K2:  return 2;
        case Key::K3:  return 3;
        case Key::K5:  return 4;
        case Key::K6:  return 5;
        case Key::K7:  return 6;
        case Key::K9:  return 7;
        case Key::K10: return 8;
        case Key::K11: return 9;
        case Key::K13: return 0;
        default:       return -1;
    }
}

/*!
    @brief 从 Flash 读回写指针（启动时调用一次）
    @note 地址 0x000000 处存 4 字节小端 uint32
*/
static void flash_load_record_addr()
{
    uint8_t buf[4] = {0};
    flash.read(0x000000, buf, 4);
    uint32_t val = (uint32_t)buf[0]
                 | ((uint32_t)buf[1] << 8)
                 | ((uint32_t)buf[2] << 16)
                 | ((uint32_t)buf[3] << 24);
    if (val >= FLASH_RECORD_BASE && val < FLASH_RECORD_MAX) {
        g_recordAddr = val;
    } else {
        g_recordAddr = FLASH_RECORD_BASE;
    }
}

/*!
    @brief 把写指针存回 Flash（4 字节小端）
*/
static void flash_save_record_addr()
{
    uint8_t buf[4];
    buf[0] =  g_recordAddr        & 0xFF;
    buf[1] = (g_recordAddr >> 8)  & 0xFF;
    buf[2] = (g_recordAddr >> 16) & 0xFF;
    buf[3] = (g_recordAddr >> 24) & 0xFF;
    flash.eraseSector(0x000000);
    flash.write(0x000000, buf, 4);
}

/*!
    @brief 写入一条加分记录到 Flash
    @note 格式：学号|分数|理由\n
          只在扇区开头擦一次，追加写不擦
*/
static void flash_append_record(int studentId, int score, const std::string &reason)
{
    char line[64];
    int len = snprintf(line, sizeof(line), "%d|%d|%s\n",
                       studentId, score, reason.c_str());
    if (len <= 0) return;

    if (g_recordAddr + len >= FLASH_RECORD_MAX) {
        tft.TFTdrawTextCN(10, 10, "存储空间已满", ST7789_RED, ST7789_BLACK);
        return;
    }

    // 只在扇区开头擦一次
    uint32_t sectorAddr = g_recordAddr & ~(SECTOR_SIZE - 1);
    if (g_recordAddr == sectorAddr) {
        flash.eraseSector(sectorAddr);
    }

    flash.write(g_recordAddr, (const uint8_t *)line, len);
    g_recordAddr += len;
}

/*!
    @brief 休眠：等待任意按键
*/
void SleepMode(MatrixKeypad &keypad)
{
    while (true) {
        Key k = keypad.scan();
        if (k != Key::NONE) {
            gpio_put(25, 1);
            return;
        }
        gpio_put(25, 0);
        sleep_ms(100);
    }
}

/*!
    @brief 加分/减分流程
*/
void OpenStudent(MatrixKeypad &keypad)
{
    short sign = 1;
    int32_t score = 0;

    // ---- 第一阶段：输入分数 ----
    tft.TFTfillScreen(ST7789_BLACK);
    tft.TFTdrawTextCN(10, 10, "输入分数", ST7789_WHITE, ST7789_BLACK);

    while (true) {
        Key k = keypad.scan();
        if (k == Key::NONE) {
            sleep_ms(50);
            continue;
        }

        if (k == Key::K4) {
            sign = 1;
        } else if (k == Key::K8) {
            sign = -1;
        } else if (k == Key::K14) {
            break;
        } else if (k == Key::K12) {
            return;
        } else {
            int d = keyToDigit(k);
            if (d >= 0) {
                score = score * 10 + d;
            }
        }

        char buf[32];
        snprintf(buf, sizeof(buf), "%c%d", sign > 0 ? '+' : '-', score);
        tft.TFTfillRect(10, 40, 200, 30, ST7789_BLACK);
        tft.TFTdrawText(10, 40, buf, ST7789_YELLOW, ST7789_BLACK, 1);
        sleep_ms(50);
    }

    // ---- 第二阶段：选理由 ----
    std::string reasonList[MAX_REASON_COUNT];
    for (uint32_t i = 0; i < reasonCount; i++) {
        reasonList[i] = reasons[i];
    }

    ListSelector selector(tft, 10, 60, 220, 170, 20, 8);
    selector.setItems(reasonList, reasonCount);

    while (true) {
        Key k = keypad.scan();
        if (k == Key::NONE) {
            sleep_ms(50);
            continue;
        }

        if (k == Key::K12) return;

        int confirmed = selector.handleKey(k, Key::K5, Key::K9, Key::K14);
        if (confirmed >= 0) {
            // 写 Flash
            flash_append_record(0, sign * score, selector.currentItem());
            flash_save_record_addr();

            // 提示写入成功
            tft.TFTfillRect(10, 210, 220, 20, ST7789_DGREEN);
            tft.TFTdrawTextCN(20, 212, "已保存", ST7789_WHITE, ST7789_DGREEN);
            sleep_ms(500);
            return;
        }
        sleep_ms(50);
    }
}

int main()
{
    stdio_init_all();

    gpio_init(25);
    gpio_set_dir(25, GPIO_OUT);

    // 等电脑连上串口（最多等 3 秒，超时继续）
    uint32_t start = to_ms_since_boot(get_absolute_time());
    while (!stdio_usb_connected() &&
           (to_ms_since_boot(get_absolute_time()) - start < 3000)) {
        sleep_ms(100);
    }

    gpio_put(25, 1);
    sleep_ms(500);
    gpio_put(25, 0);
    sleep_ms(500);
    printf("Pico Pointer starting...\n");

#if TFT_PIN_TEST
    // ===== 引脚输出测试：GP17/GP19/GP22/GP20 以 1Hz 同步方波翻转 =====
    // 不初始化屏幕、不碰 SPI，只验证"Pico 的引脚到底能不能输出高低电平"。
    // 万用表 DC 档量引脚对 GND：应该看到 0 -> 3.3 -> 0 -> 3.3 每秒钟跳变。
    // 恒 0V 或恒 3.3V 不动 => 该引脚损坏或焊点/线断了。
    printf("PIN TEST: CS=%d RST=%d DC=%d BLK=%d toggle at 1Hz\n",
           TFT_PIN_CS, TFT_PIN_RST, TFT_PIN_DC, TFT_PIN_BLK);
    gpio_init(TFT_PIN_CS);  gpio_set_dir(TFT_PIN_CS,  GPIO_OUT);
    gpio_init(TFT_PIN_RST); gpio_set_dir(TFT_PIN_RST, GPIO_OUT);
    gpio_init(TFT_PIN_DC);  gpio_set_dir(TFT_PIN_DC,  GPIO_OUT);
    gpio_init(TFT_PIN_BLK); gpio_set_dir(TFT_PIN_BLK, GPIO_OUT);
    bool lv = false;
    while (true) {
        lv = !lv;
        gpio_put(TFT_PIN_CS, lv);
        gpio_put(TFT_PIN_RST, lv);
        gpio_put(TFT_PIN_DC, lv);
        gpio_put(TFT_PIN_BLK, lv);
        printf("PIN CS=%d RST=%d DC=%d BLK=%d -> %d\n",
               gpio_get(TFT_PIN_CS), gpio_get(TFT_PIN_RST),
               gpio_get(TFT_PIN_DC), gpio_get(TFT_PIN_BLK), lv);
        sleep_ms(1000);
    }
#endif

    // 屏幕初始化
    tft_setup();
    printf("ST7789 TFT initialized\n");
    sleep_ms(1000);

#if TFT_GEOM_TEST
    // ===== 模式 B：几何测试图 =====
    // 判据：
    //   1) 白边框贴着屏幕四边 -> 偏移正确
    //   2) 边框有一边被切掉 / 整幅图偏移 -> 面板可见区有 80 行偏移，需要调 _YStart
    //   3) 四个角块颜色顺序不对 -> 方向(MADCTL)不对
    //   4) 图案只占上半部分、下面还有一截 -> 面板其实是 240x320
    printf("BRINGUP: geometry test\n");
    tft.TFTFillGRAM(ST7789_BLACK);                                 // 整块显存刷黑
    tft.TFTdrawRectWH(0, 0, TFT_WIDTH, TFT_HEIGHT, ST7789_WHITE);  // 外框 0..239

    // 四个角块，用来判断方向和偏移
    tft.TFTfillRect(0, 0, 20, 20, ST7789_RED);                     // 左上 红
    tft.TFTfillRect(TFT_WIDTH - 20, 0, 20, 20, ST7789_GREEN);      // 右上 绿
    tft.TFTfillRect(0, TFT_HEIGHT - 20, 20, 20, ST7789_BLUE);      // 左下 蓝
    tft.TFTfillRect(TFT_WIDTH - 20, TFT_HEIGHT - 20, 20, 20, ST7789_YELLOW); // 右下 黄

    // 网格：每 40 像素一条
    for (int y = 40; y < TFT_HEIGHT; y += 40) {
        tft.TFTdrawFastHLine(0, y, TFT_WIDTH, ST7789_DGREY);
    }
    for (int x = 40; x < TFT_WIDTH; x += 40) {
        tft.TFTdrawFastVLine(x, 0, TFT_HEIGHT, ST7789_DGREY);
    }

    // 中心十字（标出 120,120 的位置）
    tft.TFTdrawFastHLine(0, 120, TFT_WIDTH, ST7789_CYAN);
    tft.TFTdrawFastVLine(120, 0, TFT_HEIGHT, ST7789_CYAN);

    // 每 40 行标一个 Y 坐标
    for (int y = 0; y < TFT_HEIGHT; y += 40) {
        char label[16];
        snprintf(label, sizeof(label), "Y%d", y);
        tft.TFTdrawText(24, y + 2, label, ST7789_WHITE, ST7789_BLACK, 1);
    }
    printf("BRINGUP: geometry drawn\n");
    while (true) {
        sleep_ms(500);
    }
#elif TFT_BRINGUP_ONLY
    // ===== 模式 A：整屏闪屏（白 <-> 黑）=====
    // 焊完直接用肉眼看：能闪 => CS/RES/DC/SCL/SDA 全部通了，面板被正确驱动。
    // 1MHz 下刷一遍整块显存约 1.2 秒，所以是"慢慢闪"，不是卡住。
    printf("BRINGUP: full-screen flash WHITE/BLACK\n");
    while (true) {
        tft.TFTFillGRAM(ST7789_WHITE);
        printf("FLASH: WHITE\n");
        sleep_ms(100);
        tft.TFTFillGRAM(ST7789_BLACK);
        printf("FLASH: BLACK\n");
        sleep_ms(100);
    }
#endif

    // Flash 初始化
    printf("Before init flash\n");
    flash.init();
    printf("After init flash\n");
    uint32_t jedec = flash.readJedecId();
    printf("Flash JEDEC ID = %06X\n", (unsigned)jedec);
    if (jedec != 0xEF4018) {
        char buf[32];
        snprintf(buf, sizeof(buf), "Flash: %06X", jedec);
        tft.TFTdrawText(10, 10, buf, ST7789_RED, ST7789_BLACK, 1);
        while (true) sleep_ms(1000);
    }
    flash_load_record_addr();
    printf("Flash W25Q128 initialized, record addr = %06X\n", (unsigned)g_recordAddr);

    // 键盘初始化
    MatrixKeypad keypad(ROW_PINS, COL_PINS);
    keypad.init();
    printf("Matrix keypad initialized\n");

    // 自检画面
    // 测试：全屏刷红
    tft.TFTfillScreen(ST7789_RED);
    sleep_ms(500);
    tft.TFTfillScreen(ST7789_GREEN);
    sleep_ms(500);
    tft.TFTfillScreen(ST7789_BLUE);
    sleep_ms(500);
    tft.TFTfillScreen(ST7789_BLACK);

    // 中文自检：这 5 行覆盖了当前字库里的全部汉字，缺字会显示成空心方框
    tft.TFTdrawTextCN(10, 10, "输入分数", ST7789_WHITE, ST7789_BLACK);
    tft.TFTdrawTextCN(10, 34, "回答问题", ST7789_GREEN, ST7789_BLACK);
    tft.TFTdrawTextCN(10, 58, "上课不专心", ST7789_CYAN, ST7789_BLACK);
    tft.TFTdrawTextCN(10, 82, "存储空间已满", ST7789_YELLOW, ST7789_BLACK);
    tft.TFTdrawTextCN(10, 106, "已保存", ST7789_PINK, ST7789_BLACK);

    // 中英混排 + 数字
    tft.TFTdrawTextCN(10, 140, "ST7789 240x240 OK", ST7789_WHITE, ST7789_BLACK);

    char buf[32];
    snprintf(buf, sizeof(buf), "Addr:%06X", (unsigned)g_recordAddr);
    tft.TFTdrawTextCN(10, 164, buf, ST7789_LBLUE, ST7789_BLACK);
    sleep_ms(1500);

    printf("Entering main loop\n");

    while (true) {
        SleepMode(keypad);
        OpenStudent(keypad);
    }
}