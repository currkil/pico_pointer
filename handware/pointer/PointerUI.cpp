#include "PointerUI.hpp"
#include "SerialProto.hpp"
#include "ST7789_TFT_Font.hpp"
#include "ST7789_TFT_Font_CN.hpp"
#include <cstdio>
#include <cstring>
#include <cstdlib>

// 布局
#define SCR_W 240
#define TITLE_H 18
#define LIST_Y (TITLE_H + 2)
#define ROW_H 20
#define LIST_ROWS 11

// 名单页五列：学号 | 姓名 | 总分 | 加分 | 减分
#define COL_ID    2
#define COL_NAME  30
#define COL_TOTAL 96
#define COL_PLUS  150
#define COL_MINUS 196

PointerUI::PointerUI(ST7789_TFT &tft, MatrixKeypad &keypad, ClassStore &store)
	: _tft(tft), _keypad(keypad), _store(store)
{
	memset(&_hdr, 0, sizeof(_hdr));
}

// ------------------------------ 数据 ------------------------------
void PointerUI::loadClass()
{
	_classIdx = (uint8_t)_store.activeClass();
	if (!_store.readHeader(_classIdx, _hdr))
	{
		memset(&_hdr, 0, sizeof(_hdr));
		strcpy(_hdr.name, "---");
	}
	_studentCount = _hdr.studentCount;
	if (_studentCount > STORE_MAX_STUDENTS) _studentCount = STORE_MAX_STUDENTS;
	if (_studentCount > 0)
		_store.readStudents(_classIdx, 0, _studentCount, _students);

	_cursor = 0;
	_top = 0;
	computeTotals();
	if (_sortMode != 0) applySort();
}

uint16_t PointerUI::currentId() const
{
	if (_cursor >= 0 && _cursor < (int16_t)_studentCount) return _students[_cursor].id;
	return 0;
}

const char *PointerUI::currentName() const
{
	if (_cursor >= 0 && _cursor < (int16_t)_studentCount) return _students[_cursor].name;
	return "";
}

uint8_t PointerUI::reasonCount() const
{
	return (_sign > 0) ? _hdr.reasonPlusCount : _hdr.reasonMinusCount;
}

const char *PointerUI::reasonText(uint8_t i) const
{
	if (i >= STORE_MAX_REASONS) return "";
	return (_sign > 0) ? _hdr.reasonPlus[i] : _hdr.reasonMinus[i];
}

int PointerUI::keyDigit(Key k) const
{
	switch (k)
	{
	case Key::K1: return 1;
	case Key::K2: return 2;
	case Key::K3: return 3;
	case Key::K5: return 4;
	case Key::K6: return 5;
	case Key::K7: return 6;
	case Key::K9: return 7;
	case Key::K10: return 8;
	case Key::K11: return 9;
	case Key::K14: return 0;
	default: return -1;
	}
}

// ------------------------------ 绘制 ------------------------------
void PointerUI::drawTitle(const char *left, const char *right)
{
	_tft.TFTfillRect(0, 0, SCR_W, TITLE_H, ST7789_NAVY);
	if (left) _tft.TFTdrawTextCN(3, 1, left, ST7789_WHITE, ST7789_NAVY);
	if (right) _tft.TFTdrawTextCN(120, 1, right, ST7789_YELLOW, ST7789_NAVY);
}

// ------------------------------ 文字宽度 / 单元格绘制 ------------------------------
/*! 估算显示宽度：ASCII 放大 2 倍后 12px，汉字 16px */
int16_t PointerUI::textWidth(const char *s)
{
	int16_t w = 0;
	while (*s)
	{
		unsigned char c = (unsigned char)*s;
		if (c < 0x80) { w += 12; s++; }
		else
		{
			uint8_t len = ((c & 0xE0) == 0xC0) ? 2 : 3;
			w += 16;
			s += len;
		}
	}
	return w;
}

/*! 在 [x, x+w) 单元格里画文字：放不下就按 _scrollOffset 横向滚动 */
void PointerUI::drawCell(int16_t x, int16_t w, const char *text, uint16_t color, uint16_t bg, int16_t y)
{
	int16_t over = textWidth(text) - (w - 2);
	int16_t ox = (over > 0 && _scrollOn) ? _scrollOffset : 0;
	if (ox > over + 12) ox = 0;

	_tft.TFTfillRect(x, y, w, ROW_H, bg); // 先清空自己这一格，压住左边溢出
	_tft.TFTdrawTextCN(x + 1 - ox, y + 2, text, color, bg);
}

int16_t PointerUI::rowOverflow(int16_t idx)
{
	char buf[16];
	int16_t maxOver = 0;
	int16_t o;

	o = textWidth(_students[idx].name) - (COL_TOTAL - COL_NAME - 4);
	if (o > maxOver) maxOver = o;

	snprintf(buf, sizeof(buf), "%d", _totals[idx]);
	o = textWidth(buf) - (COL_PLUS - COL_TOTAL - 4);
	if (o > maxOver) maxOver = o;

	snprintf(buf, sizeof(buf), "%d", _plusSum[idx]);
	o = textWidth(buf) - (COL_MINUS - COL_PLUS - 4);
	if (o > maxOver) maxOver = o;

	snprintf(buf, sizeof(buf), "%d", _minusSum[idx]);
	o = textWidth(buf) - (SCR_W - COL_MINUS - 4);
	if (o > maxOver) maxOver = o;

	return maxOver;
}

void PointerUI::tick()
{
	if (_state != ST_LIST || _studentCount == 0) return;

	uint32_t now = to_ms_since_boot(get_absolute_time());
	if (now - _scrollTime < 280) return;
	_scrollTime = now;

	int16_t maxOver = 0;
	for (int16_t i = 0; i < LIST_ROWS; i++)
	{
		int16_t idx = _top + i;
		if (idx >= (int16_t)_studentCount) break;
		int16_t o = rowOverflow(idx);
		if (o > maxOver) maxOver = o;
	}

	if (!_scrollOn || maxOver <= 0)
	{
		if (_scrollOffset != 0)
		{
			_scrollOffset = 0;
			drawListAll();
		}
		return;
	}

	_scrollOffset += 10;
	if (_scrollOffset > maxOver + 12) _scrollOffset = 0;

	for (int16_t i = 0; i < LIST_ROWS; i++)
	{
		int16_t idx = _top + i;
		if (idx >= (int16_t)_studentCount) break;
		if (rowOverflow(idx) > 0) drawRow(idx, idx == _cursor);
	}
}

// ------------------------------ 整行渲染缓冲 ------------------------------
uint8_t PointerUI::_rowBuf[240 * 20 * 2];

void PointerUI::putPx(int16_t x, int16_t y, uint16_t color)
{
	if (x < 0 || x >= 240 || y < 0 || y >= 20) return;
	uint32_t i = ((uint32_t)y * 240 + (uint32_t)x) * 2;
	_rowBuf[i] = (uint8_t)(color >> 8);
	_rowBuf[i + 1] = (uint8_t)(color & 0xFF);
}

void PointerUI::canvasFill(uint16_t color)
{
	uint8_t hi = (uint8_t)(color >> 8), lo = (uint8_t)(color & 0xFF);
	for (uint32_t i = 0; i < 240u * 20u; i++)
	{
		_rowBuf[i * 2] = hi;
		_rowBuf[i * 2 + 1] = lo;
	}
}

/*! 把字符串画进行缓冲；[clipL, clipR) 之外的字形像素直接丢弃 */
void PointerUI::canvasText(int16_t x, int16_t y, const char *s, uint16_t color, int16_t clipL, int16_t clipR)
{
	while (*s != 0)
	{
		unsigned char c = (unsigned char)*s;
		uint16_t code;
		uint8_t len;

		if (c < 0x80) { code = c; len = 1; }
		else if ((c & 0xE0) == 0xC0) { code = ((uint16_t)(c & 0x1F) << 6) | (s[1] & 0x3F); len = 2; }
		else if ((c & 0xF0) == 0xE0)
		{
			code = ((uint16_t)(c & 0x0F) << 12) | ((uint16_t)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
			len = 3;
		}
		else { s++; continue; }

		if (code < 0x80)
		{
			// 内置 5x8 字库，放大 2 倍 = 10x16
			const uint8_t *g = pFontDefaultptr + (uint32_t)code * 5;
			for (uint8_t i = 0; i < 5; i++)
			{
				uint8_t line = g[i];
				for (uint8_t j = 0; j < 8; j++)
				{
					if (((line >> j) & 1) == 0) continue;
					for (uint8_t dy = 0; dy < 2; dy++)
						for (uint8_t dx = 0; dx < 2; dx++)
						{
							int16_t px = x + i * 2 + dx;
							if (px < clipL || px >= clipR) continue;
							putPx(px, y + j * 2 + dy, color);
						}
				}
			}
			x += 12;
		}
		else
		{
			const uint8_t *g = CN_UserFontFind ? CN_UserFontFind(code) : nullptr;
			if (g == nullptr) g = CN_Font16x16Find(code);
			if (g != nullptr)
			{
				for (uint8_t row = 0; row < 16; row++)
				{
					uint8_t hi = g[row * 2], lo = g[row * 2 + 1];
					for (uint8_t col = 0; col < 16; col++)
					{
						bool on = (col < 8) ? (hi & (0x80 >> col)) != 0
											: (lo & (0x80 >> (col - 8))) != 0;
						if (!on) continue;
						int16_t px = x + col;
						if (px < clipL || px >= clipR) continue;
						putPx(px, y + row, color);
					}
				}
			}
			x += 16;
		}
		s += len;
	}
}

void PointerUI::canvasFlush(int16_t y)
{
	_tft.TFTblitImage(0, y, 240, 20, _rowBuf);
}

void PointerUI::drawRow(int16_t idx, bool selected)
{
	int16_t row = idx - _top;
	if (row < 0 || row >= LIST_ROWS) return;

	int16_t y = LIST_Y + row * ROW_H;
	uint16_t bg = selected ? ST7789_CYAN : ST7789_BLACK;
	uint16_t fg = selected ? ST7789_BLACK : ST7789_WHITE;
	char buf[16];

	canvasFill(bg);

	// 学号 | 姓名 | 总分 | 加分 | 减分（列间不做填充，靠 clip 切边）
	snprintf(buf, sizeof(buf), "%u", (unsigned)_students[idx].id);
	canvasText(COL_ID, 2, buf, fg, 0, COL_NAME);

	int16_t ox = 0;
	int16_t over = textWidth(_students[idx].name) - (COL_TOTAL - COL_NAME - 4);
	if (over > 0 && _scrollOn) { ox = _scrollOffset; if (ox > over + 12) ox = 0; }
	canvasText(COL_NAME - ox, 2, _students[idx].name, fg, COL_NAME, COL_TOTAL);

	snprintf(buf, sizeof(buf), "%d", _totals[idx]);
	ox = 0;
	over = textWidth(buf) - (COL_PLUS - COL_TOTAL - 4);
	if (over > 0 && _scrollOn) { ox = _scrollOffset; if (ox > over + 12) ox = 0; }
	canvasText(COL_TOTAL - ox, 2, buf,
			   selected ? ST7789_BLACK : (_totals[idx] >= 0 ? ST7789_GREEN : ST7789_RED),
			   COL_TOTAL, COL_PLUS);

	snprintf(buf, sizeof(buf), "%d", _plusSum[idx]);
	ox = 0;
	over = textWidth(buf) - (COL_MINUS - COL_PLUS - 4);
	if (over > 0 && _scrollOn) { ox = _scrollOffset; if (ox > over + 12) ox = 0; }
	canvasText(COL_PLUS - ox, 2, buf, selected ? ST7789_BLACK : ST7789_GREEN, COL_PLUS, COL_MINUS);

	snprintf(buf, sizeof(buf), "%d", _minusSum[idx]);
	ox = 0;
	over = textWidth(buf) - (SCR_W - COL_MINUS - 4);
	if (over > 0 && _scrollOn) { ox = _scrollOffset; if (ox > over + 12) ox = 0; }
	canvasText(COL_MINUS - ox, 2, buf, selected ? ST7789_BLACK : ST7789_RED, COL_MINUS, SCR_W);

	canvasFlush(y);
}

void PointerUI::drawListAll()
{
	_tft.TFTfillRect(0, TITLE_H, SCR_W, SCR_W - TITLE_H, ST7789_BLACK);

	if (_idLen > 0)
		drawTitle("输入学号", _idBuf);
	else
		drawTitle("名单", _hdr.name);

	if (_studentCount == 0)
	{
		// 没有任何班级时，显示"无班级"，而不是一个空名单
		if (_store.classCount() == 0)
			_tft.TFTdrawTextCN(72, 100, "无班级", ST7789_GREY, ST7789_BLACK);
		else
			_tft.TFTdrawTextCN(60, 100, "名单为空", ST7789_GREY, ST7789_BLACK);
		return;
	}
	for (int16_t i = 0; i < LIST_ROWS; i++)
	{
		int16_t idx = _top + i;
		if (idx >= (int16_t)_studentCount) break;
		drawRow(idx, idx == _cursor);
	}
}

void PointerUI::drawScoreValue()
{
	char buf[8];
	snprintf(buf, sizeof(buf), "%c%s", (_sign > 0) ? '+' : '-', (_scoreLen > 0) ? _scoreBuf : "0");
	_tft.TFTfillRect(0, 66, SCR_W, 64, ST7789_BLACK);
	_tft.TFTdrawText(36, 70, buf, (_sign > 0) ? ST7789_GREEN : ST7789_RED, ST7789_BLACK, 6);
}

void PointerUI::drawReasonRow(int16_t idx, bool selected)
{
	if (idx < 0 || idx >= (int16_t)reasonCount()) return;

	int16_t y = LIST_Y + idx * ROW_H;
	uint16_t bg = selected ? ST7789_CYAN : ST7789_BLACK;
	uint16_t fg = selected ? ST7789_BLACK : ST7789_WHITE;

	_tft.TFTfillRect(0, y, SCR_W, ROW_H, bg);

	char num[4];
	snprintf(num, sizeof(num), "%u", (unsigned)(idx + 1));
	_tft.TFTdrawTextCN(4, y + 2, num, fg, bg);
	_tft.TFTdrawTextCN(24, y + 2, reasonText((uint8_t)idx), fg, bg);
}

void PointerUI::drawReasonAll()
{
	_tft.TFTfillRect(0, TITLE_H, SCR_W, SCR_W - TITLE_H, ST7789_BLACK);
	drawTitle("选择原因", nullptr);
	for (int16_t i = 0; i < (int16_t)reasonCount() && i < LIST_ROWS; i++)
		drawReasonRow(i, i == _reason);
}

// ------------------------------ 状态切换 ------------------------------
void PointerUI::enterList()
{
	_state = ST_LIST;
	_idLen = 0;
	_idBuf[0] = 0;
	_tft.TFTfillScreen(ST7789_BLACK);
	drawListAll();
}

void PointerUI::enterScore()
{
	if (_studentCount == 0) return;
	_state = ST_SCORE;
	_sign = 1;
	_scoreLen = 0;
	_scoreBuf[0] = 0;

	_tft.TFTfillScreen(ST7789_BLACK);
	drawTitle("输入分数", nullptr);

	char idStr[8];
	snprintf(idStr, sizeof(idStr), "%u", (unsigned)currentId());
	_tft.TFTdrawTextCN(4, 24, idStr, ST7789_CYAN, ST7789_BLACK);
	_tft.TFTdrawTextCN(44, 24, currentName(), ST7789_WHITE, ST7789_BLACK);

	_tft.TFTdrawTextCN(4, 140, "加分", ST7789_GREEN, ST7789_BLACK);
	_tft.TFTdrawTextCN(4, 210, "ENTER", ST7789_GREY, ST7789_BLACK);
	_tft.TFTdrawTextCN(56, 210, "保存", ST7789_GREY, ST7789_BLACK);

	drawScoreValue();
}

void PointerUI::enterReason()
{
	if (_studentCount == 0) return;

	if (reasonCount() == 0)
	{
		// 没有配原因，直接按"无原因"保存
		_reason = -1;
		flashSaved();
		return;
	}

	_state = ST_REASON;
	_reason = 0;
	_tft.TFTfillScreen(ST7789_BLACK);
	drawReasonAll();
}

void PointerUI::flashSaved()
{
	if (_cursor < 0 || _cursor >= (int16_t)_studentCount) { enterList(); return; }

	int score = atoi(_scoreBuf);
	if (score <= 0) { enterList(); return; }

	ScoreRecord r;
	r.seq = 0;
	r.studentId = _students[_cursor].id;
	r.delta = (int16_t)(_sign * score);
	r.reasonIndex = (_reason >= 0 && _reason < (int8_t)reasonCount()) ? (uint8_t)_reason : 0xFF;
	r.flags = 0;
	r.timestamp = proto_time_now();

	if (_store.appendRecord(_classIdx, r))
	{
		toast("已保存", ST7789_DGREEN);
		// appendRecord 只改了 Flash 里的头，内存里的 _hdr 还是旧的，
		// 不重新读一次，computeTotals 会漏掉刚写进去的这条记录
		_store.readHeader(_classIdx, _hdr);
		computeTotals();
		if (_sortMode != 0) applySort();
	}
	else
	{
		toast("存储空间已满", ST7789_MAROON, 900);
	}
	enterList();
}

// ------------------------------ 提示横幅 ------------------------------
/*!
	@brief 居中画一个提示横幅，停留 ms 毫秒
	@note 类似手机 toast；调用方负责之后重画界面
*/
void PointerUI::toast(const char *msg, uint16_t color, uint32_t ms)
{
	// 估算文字宽度：汉字 16px，ASCII 6px
	int16_t w = 0;
	for (const char *s = msg; *s; )
	{
		unsigned char c = (unsigned char)*s;
		if (c < 0x80) { w += 12; s++; }
		else { w += 16; s += 3; }
	}

	int16_t boxW = w + 24;
	if (boxW > SCR_W) boxW = SCR_W;
	int16_t x = (SCR_W - boxW) / 2;
	int16_t y = 96;

	_tft.TFTfillRect(x, y, boxW, 40, color);
	_tft.TFTfillRect(x, y, boxW, 2, ST7789_WHITE);
	_tft.TFTfillRect(x, y + 38, boxW, 2, ST7789_WHITE);
	_tft.TFTdrawTextCN((SCR_W - w) / 2, y + 12, msg, ST7789_BLACK, color);
	sleep_ms(ms);
}

void PointerUI::redraw()
{
	switch (_state)
	{
	case ST_LIST: enterList(); break;
	case ST_SCORE: enterScore(); break;
	case ST_REASON: enterReason(); break;
	}
}

// ------------------------------ 交互 ------------------------------
void PointerUI::moveCursor(int delta)
{
	if (_studentCount == 0) return;

	int16_t n = (int16_t)_studentCount;
	_cursor += delta;
	if (_cursor < 0) _cursor = 0;
	if (_cursor >= n) _cursor = n - 1;

	// 让选中项尽量停在中间，上下各留 5 项
	_top = _cursor - (LIST_ROWS / 2);
	if (_top < 0) _top = 0;
	if (_top > n - LIST_ROWS) _top = n - LIST_ROWS;
	if (_top < 0) _top = 0;

	drawListAll();
}

void PointerUI::jumpToId()
{
	if (_idLen == 0) return;

	uint32_t want = (uint32_t)atoi(_idBuf);
	_idLen = 0;
	_idBuf[0] = 0;

	for (int16_t i = 0; i < (int16_t)_studentCount; i++)
	{
		if (_students[i].id == want)
		{
			_cursor = i;
			int16_t n = (int16_t)_studentCount;
			_top = _cursor - (LIST_ROWS / 2);
			if (_top < 0) _top = 0;
			if (_top > n - LIST_ROWS) _top = n - LIST_ROWS;
			if (_top < 0) _top = 0;
			break;
		}
	}
	drawListAll();
}

void PointerUI::handleListKey(Key k)
{
	if (k == UI_KEY_UP)
	{
		moveCursor(-1);
		return;
	}
	if (k == UI_KEY_DOWN)
	{
		moveCursor(1);
		return;
	}
	if (k == UI_KEY_BACK)
	{
		// 名单页连按 3 次 BACK（1.5 秒内）-> 请求休眠
		uint32_t now = to_ms_since_boot(get_absolute_time());
		if (now - _backTime > 1500) _backCount = 0;
		_backTime = now;
		_backCount++;

		if (_backCount >= 3)
		{
			_backCount = 0;
			_sleepReq = true;
			return;
		}

		_idLen = 0;
		_idBuf[0] = 0;
		drawListAll();
		return;
	}
	if (k == UI_KEY_ENTER)
	{
		if (_idLen > 0) { jumpToId(); return; }
		if (_studentCount > 0) enterScore();
		return;
	}

	int d = keyDigit(k);
	if (d >= 0 && _idLen < 4)
	{
		_idBuf[_idLen++] = (char)('0' + d);
		_idBuf[_idLen] = 0;
		_idTime = to_ms_since_boot(get_absolute_time());

		// 0xx 三位数字 = 控制暗号（067 按学号 / 068 分值降序 / 069 分值升序 / 060 设备信息）
		if (_idLen == 3 && _idBuf[0] == '0')
		{
			int code = atoi(_idBuf);
			_idLen = 0;
			_idBuf[0] = 0;
			handleSecretCode(code);
			return;
		}
		drawListAll();
	}
}

void PointerUI::handleScoreKey(Key k)
{
	if (k == UI_KEY_UP)
	{
		_sign = 1;
		_tft.TFTdrawTextCN(4, 140, "加分", ST7789_GREEN, ST7789_BLACK);
		drawScoreValue();
		return;
	}
	if (k == UI_KEY_DOWN)
	{
		_sign = -1;
		_tft.TFTdrawTextCN(4, 140, "减分", ST7789_RED, ST7789_BLACK);
		drawScoreValue();
		return;
	}
	if (k == UI_KEY_BACK)
	{
		enterList();
		return;
	}
	if (k == UI_KEY_ENTER)
	{
		if (_scoreLen > 0) enterReason();
		return;
	}

	int d = keyDigit(k);
	if (d >= 0 && _scoreLen < 3)
	{
		if (_scoreLen == 0 && d == 0) return; // 首位不能是 0
		_scoreBuf[_scoreLen++] = (char)('0' + d);
		_scoreBuf[_scoreLen] = 0;
		drawScoreValue();
	}
}

void PointerUI::handleReasonKey(Key k)
{
	if (k == UI_KEY_UP)
	{
		if (_reason > 0)
		{
			int16_t old = _reason;
			_reason--;
			drawReasonRow(old, false);
			drawReasonRow(_reason, true);
		}
		return;
	}
	if (k == UI_KEY_DOWN)
	{
		if (_reason + 1 < (int16_t)reasonCount())
		{
			int16_t old = _reason;
			_reason++;
			drawReasonRow(old, false);
			drawReasonRow(_reason, true);
		}
		return;
	}
	if (k == UI_KEY_BACK)
	{
		enterScore();
		return;
	}
	if (k == UI_KEY_ENTER)
	{
		flashSaved();
		return;
	}

	int d = keyDigit(k);
	if (d >= 0)
	{
		int16_t idx = (d == 0) ? 9 : (d - 1);
		if (idx < (int16_t)reasonCount())
		{
			int16_t old = _reason;
			_reason = idx;
			drawReasonRow(old, false);
			drawReasonRow(_reason, true);
		}
	}
}

// ------------------------------ 统计 / 排序 ------------------------------
/*!
	@brief 扫一遍流水账，算出每个学生的总分/加分/减分
*/
void PointerUI::computeTotals()
{
	memset(_totals, 0, sizeof(_totals));
	memset(_plusSum, 0, sizeof(_plusSum));
	memset(_minusSum, 0, sizeof(_minusSum));

	uint32_t n = _hdr.recordCount;
	ScoreRecord rec[60];
	for (uint32_t start = 0; start < n; start += 60)
	{
		uint16_t cnt = (uint16_t)((n - start > 60) ? 60 : (n - start));
		if (!_store.readRecords(_classIdx, start, cnt, rec)) break;

		for (uint16_t i = 0; i < cnt; i++)
		{
			for (int16_t s = 0; s < (int16_t)_studentCount; s++)
			{
				if (_students[s].id != rec[i].studentId) continue;
				_totals[s] += rec[i].delta;
				if (rec[i].delta >= 0) _plusSum[s] += rec[i].delta;
				else _minusSum[s] -= rec[i].delta;
				break;
			}
		}
	}
}

void PointerUI::swapEntries(int16_t a, int16_t b)
{
	StudentEntry t = _students[a];
	_students[a] = _students[b];
	_students[b] = t;

	int16_t x = _totals[a]; _totals[a] = _totals[b]; _totals[b] = x;
	x = _plusSum[a]; _plusSum[a] = _plusSum[b]; _plusSum[b] = x;
	x = _minusSum[a]; _minusSum[a] = _minusSum[b]; _minusSum[b] = x;
}

/*!
	@brief 按 _sortMode 重排（插入排序，最多 50 条）
*/
void PointerUI::applySort()
{
	int16_t n = (int16_t)_studentCount;
	for (int16_t i = 1; i < n; i++)
	{
		int16_t j = i;
		while (j > 0)
		{
			bool needSwap;
			if (_sortMode == 1)      needSwap = _totals[j] > _totals[j - 1];
			else if (_sortMode == 2) needSwap = _totals[j] < _totals[j - 1];
			else                     needSwap = _students[j].id < _students[j - 1].id;
			if (!needSwap) break;
			swapEntries(j, j - 1);
			j--;
		}
	}
	_cursor = 0;
	_top = 0;
}

/*!
	@brief 应用当前旋转方向 + 对位偏移
	@note  240x240 面板的显存是 240x320；90/270 时可见区要在长轴上平移，
		   否则只会画出一部分。064/065 用来现场微调这个偏移。
*/
void PointerUI::applyRotation()
{
	int16_t xoff = _ofsX[_rotation & 3];
	int16_t yoff = _ofsY[_rotation & 3];
	if (xoff < 0) xoff = 0;
	if (yoff < 0) yoff = 0;
	_tft.TFTsetRotationEx(_rotation, (uint16_t)xoff, (uint16_t)yoff);
	_tft.TFTfillScreen(ST7789_BLACK);
}

/*! 把当前旋转方向的对位偏移显示出来，方便现场记录 */
void PointerUI::showOffset()
{
	char buf[32];
	snprintf(buf, sizeof(buf), "X=%d Y=%d", (int)_ofsX[_rotation & 3], (int)_ofsY[_rotation & 3]);
	toast(buf, ST7789_NAVY, 500);
}

/*!
	@brief 名单页暗号：走 0xx 三位数字
*/
void PointerUI::handleSecretCode(int code)
{
	switch (code)
	{
	case 67: // 按学号
		_sortMode = 0;
		applySort();
		toast("按学号", ST7789_NAVY, 600);
		break;
	case 68: // 按分值，大的在上面
		_sortMode = 1;
		applySort();
		toast("按分值", ST7789_NAVY, 600);
		break;
	case 69: // 按分值，小的在上面
		_sortMode = 2;
		applySort();
		toast("按分值", ST7789_NAVY, 600);
		break;
	case 60: // 设备信息
		showInfo();
		break;
	case 61: // 滚动开关
		_scrollOn = !_scrollOn;
		_scrollOffset = 0;
		toast(_scrollOn ? "SCROLL ON" : "SCROLL OFF", ST7789_NAVY, 600);
		break;
	case 62: // 休眠开关
		_sleepOn = !_sleepOn;
		toast(_sleepOn ? "SLEEP ON" : "SLEEP OFF", ST7789_NAVY, 600);
		break;
	case 63: // 横竖屏：每按一次顺时针旋转 90 度
		_rotation = (uint8_t)((_rotation + 1) & 3);
		applyRotation();
		toast(_rotation == 0 ? "0 DEG" :
			  (_rotation == 1 ? "90 DEG" :
			   (_rotation == 2 ? "180 DEG" : "270 DEG")), ST7789_NAVY, 600);
		break;
	case 64: // 当前旋转：X 偏移 -8
		_ofsX[_rotation & 3] = (int16_t)(_ofsX[_rotation & 3] - 8);
		applyRotation();
		showOffset();
		break;
	case 65: // 当前旋转：X 偏移 +8
		_ofsX[_rotation & 3] = (int16_t)(_ofsX[_rotation & 3] + 8);
		applyRotation();
		showOffset();
		break;
	case 66: // 当前旋转：Y 偏移 -8
		_ofsY[_rotation & 3] = (int16_t)(_ofsY[_rotation & 3] - 8);
		applyRotation();
		showOffset();
		break;
	case 70: // 当前旋转：Y 偏移 +8
		_ofsY[_rotation & 3] = (int16_t)(_ofsY[_rotation & 3] + 8);
		applyRotation();
		showOffset();
		break;
	default:
		toast("无效", ST7789_MAROON, 500);
		break;
	}
	drawListAll();
}

/*!
	@brief 设备信息页（暗号 060）
*/
void PointerUI::showInfo()
{
	char l1[32], l2[32], l3[32];
	snprintf(l1, sizeof(l1), "班级 %u 人", (unsigned)_studentCount);
	snprintf(l2, sizeof(l2), "记录 %u/%u",
			 (unsigned)_hdr.recordCount, (unsigned)STORE_MAX_RECORDS);
	snprintf(l3, sizeof(l3), "字库 %u 字", (unsigned)(_font ? _font->count() : 0));

	_tft.TFTfillRect(12, 66, 216, 96, ST7789_DGREY);
	_tft.TFTdrawRectWH(12, 66, 216, 96, ST7789_WHITE);
	_tft.TFTdrawTextCN(28, 74, l1, ST7789_WHITE, ST7789_DGREY);
	_tft.TFTdrawTextCN(28, 102, l2, ST7789_WHITE, ST7789_DGREY);
	_tft.TFTdrawTextCN(28, 130, l3, ST7789_WHITE, ST7789_DGREY);
	sleep_ms(2200);
}

// ------------------------------ 入口 ------------------------------
void PointerUI::begin()
{
	loadClass();
	enterList();
}

void PointerUI::reload()
{
	loadClass();
	if (_state == ST_LIST)
	{
		drawListAll();
	}
	else
	{
		enterList();
	}
	toast("PC已更改", ST7789_NAVY, 600);
	drawListAll();
}

bool PointerUI::loop()
{
	// 学号输入 2 秒无操作 -> 自动跳转
	if (_idLen > 0 && (to_ms_since_boot(get_absolute_time()) - _idTime) > 2000)
	{
		jumpToId();
		return true;
	}

	Key k = _keypad.scan();
	if (k == Key::NONE) return false;

	switch (_state)
	{
	case ST_LIST: handleListKey(k); break;
	case ST_SCORE: handleScoreKey(k); break;
	case ST_REASON: handleReasonKey(k); break;
	}
	return true;
}
