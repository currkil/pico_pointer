#ifndef SERIAL_PROTO_HPP
#define SERIAL_PROTO_HPP

#include "pico/stdlib.h"
#include "ClassStore.hpp"
#include "FontStore.hpp"

// ============================================================================
//  PC <-> Pico 串口协议（USB CDC，电脑识别为 COM 口）
//
//  帧格式（小端）：
//      A5 5A | cmd(1) | seq(1) | len(2) | payload(len) | crc16(2)
//      crc16 = CRC-16/CCITT-FALSE，覆盖 cmd/seq/len/payload
//  应答：cmd | 0x80，payload 首字节为状态码
//      0 = OK, 1 = 参数错误, 2 = 班级不存在, 3 = 空间不足, 4 = 未知命令
//  单帧 payload 上限 1024 字节（学生 30 条 / 记录 60 条每次）
// ============================================================================

#define PROTO_MAX_PAYLOAD 1024

// 命令表
#define CMD_PING              0x01
#define CMD_INFO              0x02
#define CMD_SET_TIME          0x03
#define CMD_CLASS_LIST        0x10
#define CMD_CLASS_GET         0x11
#define CMD_CLASS_CREATE      0x12
#define CMD_CLASS_ACTIVE      0x13
#define CMD_CLASS_REASONS     0x14
#define CMD_CLASS_CLEAR_ALL   0x15
#define CMD_CLASS_DELETE      0x16
#define CMD_STUDENT_READ      0x20
#define CMD_STUDENT_WRITE     0x21
#define CMD_STUDENT_ERASE     0x22
#define CMD_STUDENT_COUNT     0x23
#define CMD_REC_COUNT         0x30
#define CMD_REC_READ          0x31
#define CMD_REC_APPEND        0x32
#define CMD_REC_CLEAR         0x33
#define CMD_FONT_BEGIN        0x40
#define CMD_FONT_DATA         0x41
#define CMD_FONT_END          0x42
#define CMD_FONT_INFO         0x43

#define PROTO_STATUS_OK       0
#define PROTO_STATUS_PARAM    1
#define PROTO_STATUS_NOCLASS  2
#define PROTO_STATUS_FULL     3
#define PROTO_STATUS_UNKNOWN  4

/*! 取设备当前时间（Unix 秒）；没校时返回 0 */
uint32_t proto_time_now();

/*!
	@brief 串口协议收发
	@note  在主循环里反复调用 poll()，非阻塞
*/
class SerialProto
{
public:
	SerialProto(ClassStore &store, FontStore &font) : _store(store), _font(font) {}

	void poll();

	/*! PC 改过 Flash 内容会置位，UI 取走后需要重新加载 */
	bool takeDataChanged()
	{
		bool v = _dataChanged;
		_dataChanged = false;
		return v;
	}

private:
	ClassStore &_store;
	FontStore &_font;
	bool _dataChanged = false;

	// 接收状态机
	enum RxState : uint8_t
	{
		RX_H0 = 0,
		RX_H1,
		RX_CMD,
		RX_SEQ,
		RX_LEN0,
		RX_LEN1,
		RX_PAYLOAD,
		RX_CRC0,
		RX_CRC1
	};
	RxState _rx = RX_H0;
	uint8_t _cmd = 0;
	uint8_t _seq = 0;
	uint16_t _len = 0;
	uint16_t _got = 0;
	uint16_t _crcCalc = 0;
	uint16_t _crcRecv = 0;
	uint8_t _payload[PROTO_MAX_PAYLOAD];
	uint8_t _out[PROTO_MAX_PAYLOAD];

	void resetRx();
	void feed(uint8_t byte);
	void dispatch(uint8_t cmd, uint8_t seq, const uint8_t *p, uint16_t len);

	void send2(uint8_t cmd, uint8_t seq, const uint8_t *a, uint16_t alen, const uint8_t *b, uint16_t blen);
	void sendStatus(uint8_t cmd, uint8_t seq, uint8_t status);
	void sendStatusWith(uint8_t cmd, uint8_t seq, uint8_t status, const uint8_t *p, uint16_t len);
};

#endif // SERIAL_PROTO_HPP
