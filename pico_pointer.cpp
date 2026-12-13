#include <stdio.h>
#include "pico/stdlib.h"
#include "ST7789_TFT.hpp"
#include "Matrix_Keypad.hpp"

// ============================================================================
//  存储后端选择：
//    USE_INTERNAL_FLASH = 1 : 用 Pico 片内 2MB Flash（当前：外部 25Q128 写通路损坏）
//    USE_INTERNAL_FLASH = 0 : 用外部 SPI 25Q128（换好片子后改回 0 即可）
//  片内模式占用最后 512KB（0x170000 ~ 0x200000），固件必须小于 1.5MB。
// ============================================================================
#define USE_INTERNAL_FLASH 1

// 改成 1：进入按键自检模式（屏幕上显示按下的 行/列），用来查哪根键盘线不通
#define KEYPAD_TEST 0

#if USE_INTERNAL_FLASH
#define STORE_USE_INTERNAL 1
#include "InternalFlash.hpp"
#else
#include "SPI_Flash.hpp"
#endif

#include "ClassStore.hpp"
#include "FontStore.hpp"
#include "SerialProto.hpp"
#include "PointerUI.hpp"

// ============================ 板级配置 ============================
// 注意：下面是 GPIO 编号，括号里是 Pico 排针位置
#define TFT_SPI_INST spi1
#define TFT_SPI_KHZ  12000   // 12MHz 实测可用

#define TFT_PIN_SCK  10      // 排针 14
#define TFT_PIN_MOSI 11      // 排针 15
#define TFT_PIN_CS   19      // 排针 25
#define TFT_PIN_RST  18      // 排针 24
#define TFT_PIN_DC   20      // 排针 26
#define TFT_PIN_BLK  15      // 排针 20

#define TFT_WIDTH    240
#define TFT_HEIGHT   240

#define FLASH_PIN_CS   16    // 排针 21
#define FLASH_PIN_MISO 12    // 排针 16

#define LED_PIN        25    // 板载 LED
#define IDLE_SLEEP_MS  60000 // 无操作 60 秒进入休眠

// 键盘
static const uint ROW_PINS[4] = {6, 7, 8, 9};
static const uint COL_PINS[4] = {2, 3, 4, 5};

// ============================ 对象 ============================
static ST7789_TFT tft;

#if USE_INTERNAL_FLASH
// 片内 Flash 数据区：最后 512KB（0x170000..0x1FFFFF）
//   0x170000..0x1F0FFF 班级/流水账（约 1MB 里的 528KB）
//   0x1F1000..0x1FEFFF 用户字库（56KB，约 1600 个字形）
static InternalFlash storeFlash(0x170000);
static InternalFlash fontFlash(0x1F1000);
#else
static W25Q128 storeFlash(TFT_SPI_INST, FLASH_PIN_CS);
struct NullFlash : FlashBackend
{
	void read(uint32_t, uint8_t *buf, uint32_t len) override { memset(buf, 0, len); }
	void write(uint32_t, const uint8_t *, uint32_t) override {}
	void eraseSector(uint32_t) override {}
};
static NullFlash fontFlash;
#endif
static ClassStore store(storeFlash);
static FontStore font(fontFlash);

static const uint8_t *fontFindHook(uint16_t code) { return font.find(code); }

static void tft_setup(void)
{
	tft.TFTInitScreenSize(0, 0, TFT_WIDTH, TFT_HEIGHT);
	tft.TFTSetupGPIO(TFT_PIN_RST, TFT_PIN_DC, TFT_PIN_CS, TFT_PIN_SCK, TFT_PIN_MOSI);
	tft.TFTInitSPIType(TFT_SPI_KHZ, TFT_SPI_INST);
	tft.TFTST7789InitializeV154(0); // 1.54" 240x240 厂商序列，0 = 竖屏
	tft.TFTBacklightSetup(TFT_PIN_BLK, true);
	tft.TFTBacklight(true);
}

int main()
{
	// 开机/自检阶段：LED 闪烁表示"还没进入正常使用流程"
	gpio_init(LED_PIN);
	gpio_set_dir(LED_PIN, GPIO_OUT);
	for (int i = 0; i < 6; i++)
	{
		gpio_put(LED_PIN, i & 1);
		sleep_ms(120);
	}
	gpio_put(LED_PIN, 0);

	stdio_init_all();

	// 屏幕
	tft_setup();
	tft.TFTfillScreen(ST7789_BLACK);
	tft.TFTdrawTextCN(102, 110, "名单", ST7789_WHITE, ST7789_BLACK);

#if USE_INTERNAL_FLASH
	// 片内 Flash：不需要初始化，直接可用
	printf("storage: internal flash @0x170000 (512KB)\n");
	store.setFlashOk(true);
	store.setFlashCode(0x17);
	{
		uint8_t dbg0[10] = {0x17, 0, 0, 0, 0, 0, 0, 0, 0, 0};
		store.setFlashDbg(dbg0);
	}
#else
	// 外部 25Q128（与屏幕共用 SPI1，只是 CS 不同）
	gpio_set_function(FLASH_PIN_MISO, GPIO_FUNC_SPI);
	storeFlash.init();
	uint32_t jedec = storeFlash.readJedecId();
	printf("flash jedec = %06X\n", (unsigned)jedec);
#if !USE_INTERNAL_FLASH
	W25Q128 &flash = storeFlash; // 外部模式才编译这段自检
	// Flash 分阶段自检：写使能 -> 清块保护 -> 擦除 -> 编程 -> 回读
	// 返回码按位：bit0 WEL 置位  bit1 擦除后全 FF  bit2 编程回读一致  bit4 状态寄存器可读
	{
		const uint32_t addr = 0x00F00000;
		uint8_t pattern[8] = {0xA5, 0x5A, 0x12, 0x34, 0xCA, 0xFE, 0x00, 0xFF};
		uint8_t rb[8] = {0};
		uint8_t code = 0;

		// 1) 先复位芯片并退出 4 字节地址模式
		//    拆机的 W25Q128JV 可能停在 4 字节地址模式，那样 3 字节地址的读/写/擦会全部错位：
		//    空片读出来还是全 FF（看不出问题），但写永远写不到你以为的地址上。
		flash.csHigh();
		sleep_us(50);
		flash.writeEnable();          // 0x06
		flash.csLow(); flash.sendCmd(0x66); flash.csHigh(); // 复位使能
		sleep_us(50);
		flash.csLow(); flash.sendCmd(0x99); flash.csHigh(); // 复位
		sleep_ms(2);
		flash.csLow(); flash.sendCmd(0xE9); flash.csHigh(); // 退出 4 字节地址模式
		sleep_us(50);

		// 2) 读状态寄存器 1/2/3（bit2..4 = BP 块保护，bit6 = SEC，bit7 = SRP）
		uint8_t sr1 = flash.status();
		uint8_t sr2 = flash.status2();
		uint8_t sr3 = flash.status3();
		if (sr1 != 0xFF) code |= 0x10;

		// 3) 解除所有块锁（二手片常见：前一次使用把扇区单独锁死了）
		//    0x98 = Global Block/Sector Unlock，0x39 = Individual Block Unlock
		flash.writeEnable();
		flash.cmdOnly(0x98);
		flash.writeEnable();
		flash.cmdWithAddr(0x39, 0x00F00000);
		flash.writeEnable();
		flash.cmdWithAddr(0x39, 0x00000000);

		// 2) 尝试解除块保护：把 SR1/SR2 的保护区位写成 0
		//    很多库存片出厂时 BP 位是置上的，表现就是"擦写全被忽略"
		flash.writeStatus1(0x00);
		flash.writeStatus2(0x00);
		uint8_t sr1b = flash.status();

		// 3) 写使能后 WEL(bit1) 应该置位
		flash.writeEnable();
		uint8_t st2 = flash.status();
		if ((st2 & 0x02) != 0) code |= 0x01;

		// 4) 擦除后应该是全 0xFF
		flash.eraseSector(addr);
		flash.waitBusy();
		flash.read(addr, rb, 8);
		bool erased = true;
		for (int i = 0; i < 8; i++)
			if (rb[i] != 0xFF) erased = false;
		if (erased) code |= 0x02;

		// 5) 编程后回读
		flash.write(addr, pattern, 8);
		flash.waitBusy();
		uint8_t welAfter = flash.status() & 0x02; // 成功的擦/写会自动清 WEL
		flash.read(addr, rb, 8);
		bool same = true;
		for (int i = 0; i < 8; i++)
			if (rb[i] != pattern[i]) same = false;
		if (same) code |= 0x04;

		// 6) 如果 3 字节地址写不进去，再试 4 字节地址命令
		//    有些 25Q128JV 停在 4 字节模式：读空片照样是 FF（看不出来），
		//    但 3 字节地址的擦/写会落到别的地址上，表现为"命令被忽略"
		if (!same)
		{
			flash.eraseSector4(addr);
			flash.waitBusy();
			flash.pageProgram4(addr, pattern, 8);
			flash.waitBusy();
			flash.read4(addr, rb, 8);
			bool same4 = true;
			for (int i = 0; i < 8; i++)
				if (rb[i] != pattern[i]) same4 = false;
			if (same4) code |= 0x08; // 4 字节地址模式可用
		}

		store.setFlashOk(code == 0x17);
		store.setFlashCode(code);
		store.setFlashSr(sr1, sr1b);
		uint8_t dbg[10] = {code, sr1, sr1b, sr3, welAfter, rb[0], rb[1], rb[2], rb[3], 0};
		store.setFlashDbg(dbg);
		printf("flash selftest: code=0x%02X sr1=%02X sr2=%02X sr3=%02X welAfter=%02X rb=%02X %02X %02X %02X\n",
		       code, sr1, sr2, sr3, welAfter, rb[0], rb[1], rb[2], rb[3]);
	}
#endif
#endif // USE_INTERNAL_FLASH

	store.init();
	store.flush();
	font.load();                 // 用户字库：PC 刻录名单时上传的字形
	CN_UserFontFind = fontFindHook;

	// 键盘
	MatrixKeypad keypad(ROW_PINS, COL_PINS);
	keypad.init();

#if KEYPAD_TEST
	// ---- 按键自检：按哪个键就显示它的 行/列 和对应 GPIO ----
	tft.TFTfillScreen(ST7789_BLACK);
	tft.TFTdrawTextCN(70, 10, "按键自检", ST7789_WHITE, ST7789_BLACK);
	{
		char hdr[40];
		snprintf(hdr, sizeof(hdr), "R%d-%d C%d-%d", ROW_PINS[0], ROW_PINS[3], COL_PINS[0], COL_PINS[3]);
		tft.TFTdrawTextCN(20, 40, hdr, ST7789_GREY, ST7789_BLACK);
	}
	int lastIdx = -2;
	while (true)
	{
		int idx = keypad.scanIndex();
		if (idx >= 0 && idx != lastIdx)
		{
			int r = idx / 4;
			int c = idx % 4;
			char buf[40];
			snprintf(buf, sizeof(buf), "R%d(GP%d) C%d(GP%d)", r + 1, ROW_PINS[r], c + 1, COL_PINS[c]);
			tft.TFTfillRect(0, 80, 240, 60, ST7789_BLACK);
			tft.TFTdrawTextCN(10, 90, buf, ST7789_GREEN, ST7789_BLACK);
			lastIdx = idx;
			printf("key r=%d c=%d\n", r + 1, c + 1);
		}
		else if (idx < 0)
		{
			if (lastIdx != -1)
			{
				tft.TFTfillRect(0, 80, 240, 60, ST7789_BLACK);
				lastIdx = -1;
			}
		}
		sleep_ms(20);
	}
#endif

	// 串口协议 + 界面
	SerialProto proto(store, font);
	PointerUI ui(tft, keypad, store);
	ui.setFontStore(&font);
	ui.begin();

	printf("ready: ver 1, class=%u, classes=%u\n",
	       (unsigned)store.activeClass(), (unsigned)store.classCount());

	// 进入正常使用：LED 常亮
	gpio_put(LED_PIN, 1);

	uint32_t lastActive = to_ms_since_boot(get_absolute_time());
	bool sleeping = false;
	uint8_t wakePresses = 0;
	uint32_t blinkAt = 0;
	bool blinkState = false;

	while (true)
	{
		proto.poll();
		if (proto.takeDataChanged())
			ui.reload();

		uint32_t now = to_ms_since_boot(get_absolute_time());

		if (sleeping)
		{
			// 休眠：慢闪 LED，等连续按 3 下唤醒
			if (now - blinkAt > 500)
			{
				blinkAt = now;
				blinkState = !blinkState;
				gpio_put(LED_PIN, blinkState);
			}
			if (keypad.scan() != Key::NONE)
			{
				wakePresses++;
				if (wakePresses >= 3)
				{
					sleeping = false;
					wakePresses = 0;
					gpio_put(LED_PIN, 1);
					tft.TFTBacklight(true);
					ui.redraw();
					lastActive = now;
				}
			}
			sleep_ms(30);
			continue;
		}

		if (ui.loop())
			lastActive = to_ms_since_boot(get_absolute_time());

		ui.tick(); // 长名字/大积分的横向滚动

		// 名单页连按 3 次 BACK -> 立即休眠
		if (ui.takeSleepRequest())
		{
			ui.toast("休眠中", ST7789_NAVY, 900);
			sleeping = true;
			wakePresses = 0;
			blinkAt = 0;
			tft.TFTBacklight(false);
		}

		// 长时间无操作 -> 先提示再休眠（关背光 + LED 慢闪）；暗号 062 可关掉
		if (ui.sleepEnabled() && !sleeping &&
			to_ms_since_boot(get_absolute_time()) - lastActive > IDLE_SLEEP_MS)
		{
			ui.toast("休眠中", ST7789_NAVY, 900);
			sleeping = true;
			wakePresses = 0;
			blinkAt = 0;
			tft.TFTBacklight(false);
		}

		store.flush(); // 片内 Flash 的页缓存落盘（外部模式是空操作）
	}
}
