#ifndef POINTER_UI_HPP
#define POINTER_UI_HPP

#include "pico/stdlib.h"
#include "ST7789_TFT.hpp"
#include "Matrix_Keypad.hpp"
#include "ClassStore.hpp"
#include "FontStore.hpp"

// ============================================================================
//  按键定义（4x4 薄膜键盘，KEY_MAP_ 顺序）
//
//      1(K1)  2(K2)  3(K3)  +(K4)
//      4(K5)  5(K6)  6(K7)  -(K8)
//      7(K9)  8(K10) 9(K11) BACK(K12)
//      *(K13) 0(K14)
//
//  +/- 同时充当 UP/DOWN（steps.txt：输入+-(即UPDOWN)）
//  ENTER 用 K13，BACK 用 K12，0 用 K14
// ============================================================================

#define UI_KEY_UP     Key::K4
#define UI_KEY_DOWN   Key::K8
#define UI_KEY_BACK   Key::K12
#define UI_KEY_ENTER  Key::K13

/*!
	@brief 开机后的名单/加减分交互
*/
class PointerUI
{
public:
	PointerUI(ST7789_TFT &tft, MatrixKeypad &keypad, ClassStore &store);
	void begin();          /**< 加载数据并画首页 */
	bool loop();           /**< 主循环里反复调用（非阻塞）；有按键处理返回 true */
	void reload();         /**< PC 改过 Flash 后调用，重新加载并重画 */

	/** 居中提示横幅（类似手机 toast），例如"已保存""PC已更改" */
	void toast(const char *msg, uint16_t color, uint32_t ms = 700);

	/** 休眠唤醒后重画当前界面 */
	void redraw();

	/** 名单页连按 3 次 BACK 请求休眠，主循环取走这个标志 */
	bool takeSleepRequest()
	{
		bool v = _sleepReq;
		_sleepReq = false;
		return v;
	}

	/** 设备信息页要用到字库字数 */
	void setFontStore(FontStore *f) { _font = f; }

	/** 周期调用：处理长名字/大积分的横向滚动 */
	void tick();

	/** 是否允许自动休眠（暗号 062 可关） */
	bool sleepEnabled() const { return _sleepOn; }

private:
	ST7789_TFT &_tft;
	MatrixKeypad &_keypad;
	ClassStore &_store;

	enum State : uint8_t
	{
		ST_LIST = 0,
		ST_SCORE,
		ST_REASON
	};
	State _state = ST_LIST;

	ClassHeader _hdr;
	StudentEntry _students[STORE_MAX_STUDENTS];
	uint16_t _studentCount = 0;
	uint8_t _classIdx = 0;

	int16_t _cursor = 0;
	int16_t _top = 0;

	// 学号输入
	char _idBuf[6] = {0};
	uint8_t _idLen = 0;
	uint32_t _idTime = 0;

	// 分数
	int8_t _sign = 1;
	char _scoreBuf[4] = {0};
	uint8_t _scoreLen = 0;

	// 原因
	int8_t _reason = 0;

	// 连按 BACK 休眠
	bool _sleepReq = false;
	uint8_t _backCount = 0;
	uint32_t _backTime = 0;

	// 排序 / 统计
	FontStore *_font = nullptr;
	uint8_t _sortMode = 0; /**< 0=按学号 1=分值降序 2=分值升序 */
	int16_t _totals[STORE_MAX_STUDENTS] = {0};
	int16_t _plusSum[STORE_MAX_STUDENTS] = {0};
	int16_t _minusSum[STORE_MAX_STUDENTS] = {0};

	void computeTotals();
	void applySort();
	void swapEntries(int16_t a, int16_t b);
	void handleSecretCode(int code);
	void showInfo();

	// 滚动
	uint8_t _rotation = 0;     /**< 063 切换横竖屏（顺时针 90 度） */
	// 每个旋转方向的显存对位偏移（064/065 调 X，066/070 调 Y）
	// 每方向对位偏移（实测标定：0=(0,0) 90=(0,0) 180=(0,80) 270=(80,0)）
	int16_t _ofsX[4] = {0, 0, 0, 80};
	int16_t _ofsY[4] = {0, 0, 80, 0};
	void applyRotation();
	void showOffset();
	bool _scrollOn = true;     /**< 061 切换，默认开 */
	bool _sleepOn = true;      /**< 062 切换，默认开 */
	int16_t _scrollOffset = 0;
	uint32_t _scrollTime = 0;
	int16_t rowOverflow(int16_t idx);
	void drawCell(int16_t x, int16_t w, const char *text, uint16_t color, uint16_t bg, int16_t y);
	static int16_t textWidth(const char *s);

	// 整行渲染缓冲（240x20 RGB565，一次开窗刷一整行，避免逐字开窗的闪烁）
	static uint8_t _rowBuf[240 * 20 * 2];
	static void putPx(int16_t x, int16_t y, uint16_t color);
	void canvasFill(uint16_t color);
	void canvasText(int16_t x, int16_t y, const char *s, uint16_t color, int16_t clipL, int16_t clipR);
	void canvasFlush(int16_t y);

	void loadClass();
	void enterList();
	void enterScore();
	void enterReason();

	void drawTitle(const char *left, const char *right);
	void drawListAll();
	void drawRow(int16_t idx, bool selected);
	void drawScoreValue();
	void drawReasonAll();
	void drawReasonRow(int16_t idx, bool selected);
	void flashSaved();

	void moveCursor(int delta);
	void jumpToId();
	void handleListKey(Key k);
	void handleScoreKey(Key k);
	void handleReasonKey(Key k);

	int keyDigit(Key k) const;
	uint16_t currentId() const;
	const char *currentName() const;
	uint8_t reasonCount() const;
	const char *reasonText(uint8_t i) const;
};

#endif // POINTER_UI_HPP
