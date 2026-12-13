#include "SerialProto.hpp"
#include <cstring>
#include <cstdio>

// ------------------------------ CRC16 (CCITT-FALSE) ------------------------------
static uint16_t crc16_update(uint16_t crc, uint8_t b)
{
	crc ^= (uint16_t)b << 8;
	for (uint8_t i = 0; i < 8; i++)
		crc = (crc & 0x8000) ? (uint16_t)((crc << 1) ^ 0x1021) : (uint16_t)(crc << 1);
	return crc;
}

// ------------------------------ 设备时间 ------------------------------
static uint32_t s_timeBase = 0;   // 校时时的 Unix 秒
static uint32_t s_timeBaseMs = 0; // 校时时的开机毫秒

uint32_t proto_time_now()
{
	if (s_timeBase == 0) return 0;
	uint32_t ms = to_ms_since_boot(get_absolute_time());
	return s_timeBase + (ms - s_timeBaseMs) / 1000u;
}

// ------------------------------ 协议用大缓冲（避免占栈） ------------------------------
static StudentEntry s_students[30];
static ScoreRecord s_records[60];
static ClassHeader s_header;

// ------------------------------ 小工具 ------------------------------
static void put16(uint8_t *p, uint16_t v) { p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; }
static void put32(uint8_t *p, uint32_t v) { p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; p[2] = (v >> 16) & 0xFF; p[3] = (v >> 24) & 0xFF; }
static uint16_t get16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

// ------------------------------ 接收 ------------------------------
void SerialProto::resetRx()
{
	_rx = RX_H0;
	_got = 0;
	_crcCalc = 0xFFFF;
	_crcRecv = 0;
}

void SerialProto::poll()
{
	for (int i = 0; i < 256; i++)
	{
		int c = getchar_timeout_us(0);
		if (c == PICO_ERROR_TIMEOUT) break;
		feed((uint8_t)c);
	}
}

void SerialProto::feed(uint8_t b)
{
	switch (_rx)
	{
	case RX_H0:
		if (b == 0xA5) _rx = RX_H1;
		break;

	case RX_H1:
		if (b == 0x5A) _rx = RX_CMD;
		else if (b != 0xA5) _rx = RX_H0;
		break;

	case RX_CMD:
		_cmd = b;
		_crcCalc = crc16_update(0xFFFF, b);
		_rx = RX_SEQ;
		break;

	case RX_SEQ:
		_seq = b;
		_crcCalc = crc16_update(_crcCalc, b);
		_rx = RX_LEN0;
		break;

	case RX_LEN0:
		_len = b;
		_crcCalc = crc16_update(_crcCalc, b);
		_rx = RX_LEN1;
		break;

	case RX_LEN1:
		_len |= (uint16_t)b << 8;
		_crcCalc = crc16_update(_crcCalc, b);
		_got = 0;
		if (_len > PROTO_MAX_PAYLOAD)
		{
			resetRx();
			break;
		}
		_rx = (_len == 0) ? RX_CRC0 : RX_PAYLOAD;
		break;

	case RX_PAYLOAD:
		_payload[_got++] = b;
		_crcCalc = crc16_update(_crcCalc, b);
		if (_got >= _len) _rx = RX_CRC0;
		break;

	case RX_CRC0:
		_crcRecv = b;
		_rx = RX_CRC1;
		break;

	case RX_CRC1:
		_crcRecv |= (uint16_t)b << 8;
		if (_crcRecv == _crcCalc)
		{
			uint8_t cmd = _cmd;
			uint8_t seq = _seq;
			uint16_t len = _len;
			resetRx();
			dispatch(cmd, seq, _payload, len);
		}
		else
		{
			resetRx();
		}
		break;

	default:
		resetRx();
		break;
	}
}

// ------------------------------ 发送 ------------------------------
void SerialProto::send2(uint8_t cmd, uint8_t seq, const uint8_t *a, uint16_t alen, const uint8_t *b, uint16_t blen)
{
	uint16_t len = (uint16_t)(alen + blen);

	uint16_t c = 0xFFFF;
	c = crc16_update(c, cmd);
	c = crc16_update(c, seq);
	c = crc16_update(c, (uint8_t)(len & 0xFF));
	c = crc16_update(c, (uint8_t)(len >> 8));
	for (uint16_t i = 0; i < alen; i++) c = crc16_update(c, a[i]);
	for (uint16_t i = 0; i < blen; i++) c = crc16_update(c, b[i]);

	uint8_t head[6];
	head[0] = 0xA5;
	head[1] = 0x5A;
	head[2] = cmd;
	head[3] = seq;
	head[4] = (uint8_t)(len & 0xFF);
	head[5] = (uint8_t)(len >> 8);

	uint8_t tail[2] = {(uint8_t)(c & 0xFF), (uint8_t)(c >> 8)};

	fwrite(head, 1, sizeof(head), stdout);
	if (alen) fwrite(a, 1, alen, stdout);
	if (blen) fwrite(b, 1, blen, stdout);
	fwrite(tail, 1, sizeof(tail), stdout);
	fflush(stdout);
}

void SerialProto::sendStatus(uint8_t cmd, uint8_t seq, uint8_t status)
{
	send2((uint8_t)(cmd | 0x80), seq, &status, 1, nullptr, 0);
}

void SerialProto::sendStatusWith(uint8_t cmd, uint8_t seq, uint8_t status, const uint8_t *p, uint16_t len)
{
	send2((uint8_t)(cmd | 0x80), seq, &status, 1, p, len);
}

// ------------------------------ 命令分发 ------------------------------
void SerialProto::dispatch(uint8_t cmd, uint8_t seq, const uint8_t *p, uint16_t len)
{
	uint8_t *out = _out;
	uint16_t outLen = 0;

	switch (cmd)
	{
	case CMD_PING:
	{
		out[0] = 'P'; out[1] = 'T'; out[2] = 'R'; out[3] = '1';
		put16(out + 4, 1);
		sendStatusWith(cmd, seq, PROTO_STATUS_OK, out, 6);
		break;
	}

	case CMD_SET_TIME:
	{
		if (len < 4) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		s_timeBase = get32(p);
		s_timeBaseMs = to_ms_since_boot(get_absolute_time());
		sendStatus(cmd, seq, PROTO_STATUS_OK);
		break;
	}

	case CMD_INFO:
	{
		uint8_t active = (uint8_t)_store.activeClass();
		bool ok = _store.readHeader(active, s_header);
		put16(out, _store.activeClass());
		put16(out + 2, _store.classCount());
		put16(out + 4, ok ? s_header.studentCount : 0);
		put32(out + 6, ok ? s_header.recordCount : 0);
		put32(out + 10, ok ? s_header.recordSeq : 0);
		put16(out + 14, 1);
		put32(out + 16, proto_time_now());
		put32(out + 20, _store.bootCount());
		// 末尾 10 字节是 Flash 自检诊断包
		const uint8_t *dbg = _store.flashDbg();
		for (uint8_t i = 0; i < 10; i++) out[24 + i] = dbg[i];
		sendStatusWith(cmd, seq, PROTO_STATUS_OK, out, 34);
		break;
	}

	case CMD_CLASS_LIST:
	{
		out[0] = (uint8_t)STORE_MAX_CLASSES;
		outLen = 1;
		for (uint8_t i = 0; i < STORE_MAX_CLASSES; i++)
		{
			memset(&s_header, 0, sizeof(s_header));
			bool valid = _store.classValid(i) && _store.readHeader(i, s_header);
			out[outLen++] = i;
			out[outLen++] = valid ? 1 : 0;
			memcpy(out + outLen, s_header.name, STORE_CLASS_NAME_LEN);
			outLen += STORE_CLASS_NAME_LEN;
		}
		sendStatusWith(cmd, seq, PROTO_STATUS_OK, out, outLen);
		break;
	}

	case CMD_CLASS_GET:
	{
		if (len < 1 || p[0] >= STORE_MAX_CLASSES) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		memset(&s_header, 0, sizeof(s_header));
		if (!_store.readHeader(p[0], s_header)) { sendStatus(cmd, seq, PROTO_STATUS_NOCLASS); break; }
		memcpy(out, s_header.name, STORE_CLASS_NAME_LEN);
		put16(out + STORE_CLASS_NAME_LEN, s_header.studentCount);
		put32(out + STORE_CLASS_NAME_LEN + 2, s_header.recordCount);
		out[STORE_CLASS_NAME_LEN + 6] = s_header.reasonPlusCount;
		out[STORE_CLASS_NAME_LEN + 7] = s_header.reasonMinusCount;
		for (uint8_t i = 0; i < STORE_MAX_REASONS; i++)
			memcpy(out + STORE_CLASS_NAME_LEN + 8 + i * STORE_REASON_LEN, s_header.reasonPlus[i], STORE_REASON_LEN);
		for (uint8_t i = 0; i < STORE_MAX_REASONS; i++)
			memcpy(out + STORE_CLASS_NAME_LEN + 8 + 240 + i * STORE_REASON_LEN, s_header.reasonMinus[i], STORE_REASON_LEN);
		sendStatusWith(cmd, seq, PROTO_STATUS_OK, out, STORE_CLASS_NAME_LEN + 8 + 480);
		break;
	}

	case CMD_CLASS_CREATE:
	{
		if (len < 1 + STORE_CLASS_NAME_LEN) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		char name[STORE_CLASS_NAME_LEN + 1];
		memcpy(name, p + 1, STORE_CLASS_NAME_LEN);
		name[STORE_CLASS_NAME_LEN] = 0;
		if (!_store.createClass(p[0], name)) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		_dataChanged = true;
		sendStatus(cmd, seq, PROTO_STATUS_OK);
		break;
	}

	case CMD_CLASS_CLEAR_ALL:
	{
		_store.resetAll();
		_dataChanged = true;
		sendStatus(cmd, seq, PROTO_STATUS_OK);
		break;
	}

	case CMD_CLASS_DELETE:
	{
		if (len < 1) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		if (!_store.deleteClass(p[0])) { sendStatus(cmd, seq, PROTO_STATUS_NOCLASS); break; }
		_dataChanged = true;
		sendStatus(cmd, seq, PROTO_STATUS_OK);
		break;
	}

	case CMD_CLASS_ACTIVE:
	{
		if (len < 1) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		_store.setActive(p[0]);
		_dataChanged = true;
		sendStatus(cmd, seq, PROTO_STATUS_OK);
		break;
	}

	case CMD_CLASS_REASONS:
	{
		if (len < 3 || p[0] >= STORE_MAX_CLASSES) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		memset(&s_header, 0, sizeof(s_header));
		if (!_store.readHeader(p[0], s_header)) { sendStatus(cmd, seq, PROTO_STATUS_NOCLASS); break; }
		s_header.reasonPlusCount = (p[1] > STORE_MAX_REASONS) ? STORE_MAX_REASONS : p[1];
		s_header.reasonMinusCount = (p[2] > STORE_MAX_REASONS) ? STORE_MAX_REASONS : p[2];
		if (3 + 2 * STORE_MAX_REASONS * STORE_REASON_LEN <= len)
		{
			for (uint8_t i = 0; i < STORE_MAX_REASONS; i++)
			{
				memcpy(s_header.reasonPlus[i], p + 3 + i * STORE_REASON_LEN, STORE_REASON_LEN);
				s_header.reasonPlus[i][STORE_REASON_LEN] = 0;
				memcpy(s_header.reasonMinus[i], p + 3 + 240 + i * STORE_REASON_LEN, STORE_REASON_LEN);
				s_header.reasonMinus[i][STORE_REASON_LEN] = 0;
			}
		}
		_store.writeHeader(p[0], s_header);
		_dataChanged = true;
		sendStatus(cmd, seq, PROTO_STATUS_OK);
		break;
	}

	case CMD_STUDENT_READ:
	{
		if (len < 4) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		uint8_t idx = p[0];
		uint16_t off = get16(p + 1);
		uint8_t cnt = p[3];
		if (cnt > 30) cnt = 30;
		if (!_store.readStudents(idx, off, cnt, s_students)) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		for (uint8_t i = 0; i < cnt; i++)
		{
			uint8_t *q = out + i * STORE_STUDENT_SIZE;
			memset(q, 0, STORE_STUDENT_SIZE);
			put16(q, s_students[i].id);
			memcpy(q + 2, s_students[i].name, strnlen(s_students[i].name, STORE_STUDENT_NAME_LEN));
		}
		sendStatusWith(cmd, seq, PROTO_STATUS_OK, out, (uint16_t)(cnt * STORE_STUDENT_SIZE));
		break;
	}

	case CMD_STUDENT_WRITE:
	{
		if (len < 4) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		uint8_t idx = p[0];
		uint16_t off = get16(p + 1);
		uint8_t cnt = p[3];
		if (cnt > 30) cnt = 30;
		if (4 + cnt * STORE_STUDENT_SIZE > len) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		for (uint8_t i = 0; i < cnt; i++)
		{
			s_students[i].id = get16(p + 4 + i * STORE_STUDENT_SIZE);
			memcpy(s_students[i].name, p + 4 + i * STORE_STUDENT_SIZE + 2, STORE_STUDENT_NAME_LEN);
			s_students[i].name[STORE_STUDENT_NAME_LEN] = 0;
		}
		if (!_store.writeStudents(idx, off, cnt, s_students)) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		_dataChanged = true;
		sendStatus(cmd, seq, PROTO_STATUS_OK);
		break;
	}

	case CMD_STUDENT_ERASE:
	{
		if (len < 1) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		memset(&s_header, 0, sizeof(s_header));
		if (!_store.readHeader(p[0], s_header)) { sendStatus(cmd, seq, PROTO_STATUS_NOCLASS); break; }
		_store.eraseStudents(p[0]);
		s_header.studentCount = 0;
		_store.writeHeader(p[0], s_header);
		_dataChanged = true;
		sendStatus(cmd, seq, PROTO_STATUS_OK);
		break;
	}

	case CMD_STUDENT_COUNT:
	{
		if (len < 3) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		memset(&s_header, 0, sizeof(s_header));
		if (!_store.readHeader(p[0], s_header)) { sendStatus(cmd, seq, PROTO_STATUS_NOCLASS); break; }
		s_header.studentCount = get16(p + 1);
		if (s_header.studentCount > STORE_MAX_STUDENTS) s_header.studentCount = STORE_MAX_STUDENTS;
		_store.writeHeader(p[0], s_header);
		_dataChanged = true;
		sendStatus(cmd, seq, PROTO_STATUS_OK);
		break;
	}

	case CMD_REC_COUNT:
	{
		if (len < 1) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		memset(&s_header, 0, sizeof(s_header));
		if (!_store.readHeader(p[0], s_header)) { sendStatus(cmd, seq, PROTO_STATUS_NOCLASS); break; }
		put32(out, s_header.recordCount);
		put32(out + 4, s_header.recordSeq);
		sendStatusWith(cmd, seq, PROTO_STATUS_OK, out, 8);
		break;
	}

	case CMD_REC_READ:
	{
		if (len < 6) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		uint8_t idx = p[0];
		uint32_t start = get32(p + 1);
		uint8_t cnt = p[5];
		if (cnt > 60) cnt = 60;
		if (!_store.readRecords(idx, start, cnt, s_records)) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		for (uint8_t i = 0; i < cnt; i++)
		{
			uint8_t *q = out + i * STORE_RECORD_SIZE;
			memset(q, 0, STORE_RECORD_SIZE);
			put32(q, s_records[i].seq);
			put16(q + 4, s_records[i].studentId);
			put16(q + 6, (uint16_t)s_records[i].delta);
			q[8] = s_records[i].reasonIndex;
			q[9] = s_records[i].flags;
			put32(q + 10, s_records[i].timestamp);
		}
		sendStatusWith(cmd, seq, PROTO_STATUS_OK, out, (uint16_t)(cnt * STORE_RECORD_SIZE));
		break;
	}

	case CMD_REC_APPEND:
	{
		if (len < 2) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		uint8_t idx = p[0];
		uint8_t cnt = p[1];
		if (cnt > 50) cnt = 50;
		if (2 + cnt * STORE_RECORD_SIZE > len) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		memset(&s_header, 0, sizeof(s_header));
		if (!_store.readHeader(idx, s_header)) { sendStatus(cmd, seq, PROTO_STATUS_NOCLASS); break; }
		for (uint8_t i = 0; i < cnt; i++)
		{
			const uint8_t *q = p + 2 + i * STORE_RECORD_SIZE;
			ScoreRecord r;
			r.seq = s_header.recordSeq + i;
			r.studentId = get16(q + 4);
			r.delta = (int16_t)get16(q + 6);
			r.reasonIndex = q[8];
			r.flags = q[9];
			r.timestamp = get32(q + 10);
			if (r.timestamp == 0) r.timestamp = proto_time_now();
			if (!_store.appendRecord(idx, r)) { sendStatus(cmd, seq, PROTO_STATUS_FULL); break; }
		}
		_dataChanged = true;
		put32(out, _store.recordCount(idx));
		sendStatusWith(cmd, seq, PROTO_STATUS_OK, out, 4);
		break;
	}

	case CMD_REC_CLEAR:
	{
		if (len < 1) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		if (!_store.clearRecords(p[0])) { sendStatus(cmd, seq, PROTO_STATUS_NOCLASS); break; }
		_dataChanged = true;
		sendStatus(cmd, seq, PROTO_STATUS_OK);
		break;
	}

	case CMD_FONT_BEGIN:
	{
		_font.begin(); // 清空用户字库（擦整块，约 1 秒）
		sendStatus(cmd, seq, PROTO_STATUS_OK);
		break;
	}

	case CMD_FONT_DATA:
	{
		if (len < 1) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		uint8_t cnt = p[0];
		if (cnt > 25) cnt = 25;
		if (1 + cnt * FONT_ENTRY_SIZE > len) { sendStatus(cmd, seq, PROTO_STATUS_PARAM); break; }
		for (uint8_t i = 0; i < cnt; i++)
		{
			const uint8_t *q = p + 1 + i * FONT_ENTRY_SIZE;
			if (!_font.add(get16(q), q + 2))
			{
				sendStatus(cmd, seq, PROTO_STATUS_FULL);
				break;
			}
		}
		put16(out, _font.count());
		sendStatusWith(cmd, seq, PROTO_STATUS_OK, out, 2);
		break;
	}

	case CMD_FONT_END:
	{
		_font.end();
		// 字库变了：通知 UI 重新加载并重画，否则屏幕上的姓名还是旧字形（方框）
		_dataChanged = true;
		put16(out, _font.count());
		sendStatusWith(cmd, seq, PROTO_STATUS_OK, out, 2);
		break;
	}

	case CMD_FONT_INFO:
	{
		put16(out, _font.count());
		sendStatusWith(cmd, seq, PROTO_STATUS_OK, out, 2);
		break;
	}

	default:
		sendStatus(cmd, seq, PROTO_STATUS_UNKNOWN);
		break;
	}
}
