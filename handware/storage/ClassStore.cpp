#include "ClassStore.hpp"
#include <cstring>

// ------------------------------ 小工具 ------------------------------
static void put16(uint8_t *p, uint16_t v) { p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; }
static void put32(uint8_t *p, uint32_t v) { p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; p[2] = (v >> 16) & 0xFF; p[3] = (v >> 24) & 0xFF; }
static uint16_t get16(const uint8_t *p) { return (uint16_t)p[0] | ((uint16_t)p[1] << 8); }
static uint32_t get32(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

static void copyStr(char *dst, uint16_t dstLen, const char *src, uint16_t maxSrc)
{
	uint16_t n = 0;
	while (n < maxSrc && src[n] != 0 && n < dstLen) { dst[n] = src[n]; n++; }
	dst[n] = 0;
}

// 把长度不超过 len 的字符串安全拷入定长字段（不足补 0）
static void putStr(uint8_t *p, uint16_t len, const char *s)
{
	uint16_t i = 0;
	for (; i < len && s[i] != 0; i++) p[i] = (uint8_t)s[i];
	for (; i < len; i++) p[i] = 0;
}

static void getStr(char *dst, uint16_t len, const uint8_t *p)
{
	uint16_t i = 0;
	for (; i < len && p[i] != 0; i++) dst[i] = (char)p[i];
	dst[i] = 0;
}

// ------------------------------ 超级块 ------------------------------
#define SUPER_MAGIC0 'P'
#define SUPER_MAGIC1 'T'
#define SUPER_MAGIC2 'R'
#define SUPER_MAGIC3 'S'
#define SUPER_SIZE 512

void ClassStore::readSuper()
{
	// 用静态缓冲：RP2040 默认栈只有 2KB
	static uint8_t buf[SUPER_SIZE];
	_flash.read(STORE_SUPER_ADDR, buf, SUPER_SIZE);

	bool ok = (buf[0] == SUPER_MAGIC0 && buf[1] == SUPER_MAGIC1 && buf[2] == SUPER_MAGIC2 && buf[3] == SUPER_MAGIC3);
	if (!ok)
	{
		_classCount = 0;
		_active = 0;
		_validMask = 0;
		_bootCount = 0;
		return;
	}
	_classCount = get16(buf + 6);
	_active = get16(buf + 8);
	_validMask = buf[10];
	_bootCount = get32(buf + 12);
	if (_active >= STORE_MAX_CLASSES) _active = 0;
}

void ClassStore::writeSuper()
{
	static uint8_t buf[SUPER_SIZE];
	memset(buf, 0, sizeof(buf));
	buf[0] = SUPER_MAGIC0; buf[1] = SUPER_MAGIC1; buf[2] = SUPER_MAGIC2; buf[3] = SUPER_MAGIC3;
	put16(buf + 4, 1);            // version
	put16(buf + 6, _classCount);
	put16(buf + 8, _active);
	buf[10] = _validMask;
	put32(buf + 12, _bootCount);

	_flash.eraseSector(STORE_SUPER_ADDR);
	_flash.write(STORE_SUPER_ADDR, buf, sizeof(buf));
}

bool ClassStore::init()
{
	readSuper();
	_bootCount++;
	writeSuper(); // 每次上电 +1，PC 端用它判断设备有没有意外复位
	return _validMask != 0;
}

bool ClassStore::classValid(uint8_t idx) const
{
	if (idx >= STORE_MAX_CLASSES) return false;
	return (_validMask & (1u << idx)) != 0;
}

void ClassStore::setActive(uint16_t idx)
{
	if (idx >= STORE_MAX_CLASSES || !classValid((uint8_t)idx)) return;
	_active = idx;
	writeSuper();
}

// ------------------------------ 班级头 ------------------------------
// 1KB 布局: 0 magic,4 ver,6 valid,8 count,10 rp,11 rm,12 recCount,16 recSeq,24 name,48 rp[10*24],288 rm[10*24]
#define HEADER_SIZE 1024

bool ClassStore::readHeader(uint8_t idx, ClassHeader &h)
{
	static uint8_t buf[HEADER_SIZE];
	_flash.read(classBase(idx), buf, sizeof(buf));

	memset(&h, 0, sizeof(h));
	if (!(buf[0] == 'C' && buf[1] == 'H' && buf[2] == 'D' && buf[3] == 'R'))
		return false;

	h.valid = get16(buf + 6) != 0;
	h.studentCount = get16(buf + 8);
	h.reasonPlusCount = buf[10];
	h.reasonMinusCount = buf[11];
	h.recordCount = get32(buf + 12);
	h.recordSeq = get32(buf + 16);
	getStr(h.name, STORE_CLASS_NAME_LEN, buf + 24);
	for (uint8_t i = 0; i < STORE_MAX_REASONS; i++)
		getStr(h.reasonPlus[i], STORE_REASON_LEN, buf + 48 + i * STORE_REASON_LEN);
	for (uint8_t i = 0; i < STORE_MAX_REASONS; i++)
		getStr(h.reasonMinus[i], STORE_REASON_LEN, buf + 288 + i * STORE_REASON_LEN);
	return true;
}

bool ClassStore::writeHeader(uint8_t idx, const ClassHeader &h)
{
	static uint8_t buf[HEADER_SIZE];
	memset(buf, 0, sizeof(buf));
	buf[0] = 'C'; buf[1] = 'H'; buf[2] = 'D'; buf[3] = 'R';
	put16(buf + 4, 1);
	put16(buf + 6, h.valid ? 1 : 0);
	put16(buf + 8, h.studentCount);
	buf[10] = h.reasonPlusCount;
	buf[11] = h.reasonMinusCount;
	put32(buf + 12, h.recordCount);
	put32(buf + 16, h.recordSeq);
	putStr(buf + 24, STORE_CLASS_NAME_LEN, h.name);
	for (uint8_t i = 0; i < STORE_MAX_REASONS; i++)
		putStr(buf + 48 + i * STORE_REASON_LEN, STORE_REASON_LEN, h.reasonPlus[i]);
	for (uint8_t i = 0; i < STORE_MAX_REASONS; i++)
		putStr(buf + 288 + i * STORE_REASON_LEN, STORE_REASON_LEN, h.reasonMinus[i]);

	_flash.eraseSector(classBase(idx));
	_flash.write(classBase(idx), buf, sizeof(buf));
	return true;
}

bool ClassStore::resetAll()
{
	// 连每个班级的头扇区一起擦掉，否则 UI 读旧头仍会显示上个班的名字/名单
	for (uint8_t i = 0; i < STORE_MAX_CLASSES; i++)
	{
		_flash.eraseSector(classBase(i));
	}

	_classCount = 0;
	_active = 0;
	_validMask = 0;
	writeSuper();
	_flash.flush();
	return true;
}

bool ClassStore::deleteClass(uint8_t idx)
{
	if (idx >= STORE_MAX_CLASSES) return false;
	_flash.eraseSector(classBase(idx)); // 擦掉班级头，数据自然不可达
	_validMask &= (uint8_t)~(1u << idx);

	uint16_t n = 0;
	for (uint8_t i = 0; i < STORE_MAX_CLASSES; i++)
		if (_validMask & (1u << i)) n++;
	_classCount = n;
	if (_active == idx) _active = 0;
	writeSuper();
	_flash.flush();
	return true;
}

bool ClassStore::createClass(uint8_t idx, const char *name)
{
	if (idx >= STORE_MAX_CLASSES) return false;

	_flash.eraseSector(classBase(idx));              // 班级头
	_flash.eraseSector(classBase(idx) + 0x1000);     // 学生表

	ClassHeader h;
	memset(&h, 0, sizeof(h));
	h.valid = true;
	copyStr(h.name, STORE_CLASS_NAME_LEN, name, STORE_CLASS_NAME_LEN);
	h.studentCount = 0;
	h.reasonPlusCount = 0;
	h.reasonMinusCount = 0;
	h.recordCount = 0;
	h.recordSeq = 0;
	writeHeader(idx, h);

	_validMask |= (1u << idx);
	if (idx + 1 > _classCount) _classCount = idx + 1;
	writeSuper();

	// 回读校验：把刚写的东西读回来，确认真落盘了（失败时 PC 会收到错误码，不再是"假成功"）
	uint8_t mask = _validMask;
	uint16_t cnt = _classCount;
	readSuper();
	if (!((_validMask & (1u << idx)) && _validMask == mask && _classCount == cnt))
	{
		// 写失败：把内存状态恢复成读回来的真实状态
		return false;
	}

	ClassHeader check;
	memset(&check, 0, sizeof(check));
	if (!readHeader(idx, check) || !check.valid)
		return false;

	return true;
}

// ------------------------------ 学生表 ------------------------------
#define STUDENT_OFF 0x1000u

bool ClassStore::eraseStudents(uint8_t idx)
{
	_flash.eraseSector(classBase(idx) + STUDENT_OFF);
	return true;
}

bool ClassStore::readStudents(uint8_t idx, uint16_t offset, uint16_t count, StudentEntry *out)
{
	if (offset + count > STORE_MAX_STUDENTS) return false;

	uint8_t buf[STORE_STUDENT_SIZE];
	for (uint16_t i = 0; i < count; i++)
	{
		_flash.read(classBase(idx) + STUDENT_OFF + (uint32_t)(offset + i) * STORE_STUDENT_SIZE, buf, sizeof(buf));
		out[i].id = get16(buf);
		getStr(out[i].name, STORE_STUDENT_NAME_LEN, buf + 2);
	}
	return true;
}

bool ClassStore::writeStudents(uint8_t idx, uint16_t offset, uint16_t count, const StudentEntry *in)
{
	if (offset + count > STORE_MAX_STUDENTS) return false;

	uint8_t buf[STORE_STUDENT_SIZE];
	for (uint16_t i = 0; i < count; i++)
	{
		memset(buf, 0, sizeof(buf));
		put16(buf, in[i].id);
		putStr(buf + 2, STORE_STUDENT_NAME_LEN, in[i].name);
		_flash.write(classBase(idx) + STUDENT_OFF + (uint32_t)(offset + i) * STORE_STUDENT_SIZE, buf, sizeof(buf));
	}
	return true;
}

// ------------------------------ 流水账 ------------------------------
#define RECORD_OFF 0x2000u
#define RECORDS_PER_SECTOR 256u

uint32_t ClassStore::recordCount(uint8_t idx)
{
	ClassHeader h;
	if (!readHeader(idx, h)) return 0;
	return h.recordCount;
}

bool ClassStore::readRecords(uint8_t idx, uint32_t startIndex, uint16_t count, ScoreRecord *out)
{
	ClassHeader h;
	if (!readHeader(idx, h)) return false;
	if (startIndex >= h.recordCount) return false;
	if (startIndex + count > h.recordCount) count = (uint16_t)(h.recordCount - startIndex);

	uint8_t buf[STORE_RECORD_SIZE];
	for (uint16_t i = 0; i < count; i++)
	{
		uint32_t addr = classBase(idx) + RECORD_OFF + (startIndex + i) * STORE_RECORD_SIZE;
		_flash.read(addr, buf, sizeof(buf));
		out[i].seq = get32(buf);
		out[i].studentId = get16(buf + 4);
		out[i].delta = (int16_t)get16(buf + 6);
		out[i].reasonIndex = buf[8];
		out[i].flags = buf[9];
		out[i].timestamp = get32(buf + 10);
	}
	return true;
}

bool ClassStore::appendRecord(uint8_t idx, const ScoreRecord &r)
{
	ClassHeader h;
	if (!readHeader(idx, h)) return false;
	if (h.recordCount >= STORE_MAX_RECORDS) return false;

	uint32_t index = h.recordCount;
	// 每进入一个新的 4KB 扇区，先擦除它
	if ((index % RECORDS_PER_SECTOR) == 0)
	{
		_flash.eraseSector(classBase(idx) + RECORD_OFF + index * STORE_RECORD_SIZE);
	}

	uint8_t buf[STORE_RECORD_SIZE];
	memset(buf, 0, sizeof(buf));
	put32(buf, r.seq);
	put16(buf + 4, r.studentId);
	put16(buf + 6, (uint16_t)r.delta);
	buf[8] = r.reasonIndex;
	buf[9] = r.flags;
	put32(buf + 10, r.timestamp);

	_flash.write(classBase(idx) + RECORD_OFF + index * STORE_RECORD_SIZE, buf, sizeof(buf));

	h.recordCount = index + 1;
	if (r.seq >= h.recordSeq) h.recordSeq = r.seq + 1;
	writeHeader(idx, h);
	return true;
}

bool ClassStore::clearRecords(uint8_t idx)
{
	ClassHeader h;
	if (!readHeader(idx, h)) return false;

	// 只擦除写过的扇区，避免多等十几秒
	uint32_t sectors = (h.recordCount + RECORDS_PER_SECTOR - 1) / RECORDS_PER_SECTOR;
	if (sectors > 254) sectors = 254;
	for (uint32_t s = 0; s < sectors; s++)
	{
		_flash.eraseSector(classBase(idx) + RECORD_OFF + s * 4096u);
	}

	h.recordCount = 0;
	writeHeader(idx, h);
	return true;
}
