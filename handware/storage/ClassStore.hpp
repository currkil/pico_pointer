#ifndef CLASS_STORE_HPP
#define CLASS_STORE_HPP

#include "pico/stdlib.h"
#include "FlashBackend.hpp"

// ============================================================================
//  W25Q128 (16MB) 存储布局
//
//  0x000000  超级块 (4KB)  : 魔数、版本、有效班级位图、当前班级
//  0x001000  班级 0 起始
//  ...
//  班级区第 i 块起始 = 0x001000 + i * 0x100000   (每班 1MB, 最多 8 个班)
//    班内 + 0x0000  班级头    (1KB)
//    班内 + 0x1000  学生表    (50 × 32B = 1600B)
//    班内 + 0x2000  流水账区  ((1MB-8KB)/16B = 65024 条)
//
//  所有多字节整数一律小端，结构体按字节手工序列化，避免两端对齐差异。
// ============================================================================

#define STORE_MAX_CLASSES       8
#define STORE_MAX_STUDENTS      50
#define STORE_MAX_REASONS       10
#define STORE_CLASS_NAME_LEN    24
#define STORE_STUDENT_NAME_LEN  20
#define STORE_REASON_LEN        24
#define STORE_RECORD_SIZE       16
#define STORE_STUDENT_SIZE      32

#define STORE_SUPER_ADDR        0x000000u
#define STORE_BASE_ADDR         0x001000u

// 每班占的空间：外部 25Q128 有 16MB，可以给 1MB/班；片内只剩 ~512KB 可用
#ifdef STORE_USE_INTERNAL
#define STORE_CLASS_SIZE        0x10000u   // 64KB/班
#define STORE_MAX_RECORDS       3584u      // (64KB-8KB)/16
#else
#define STORE_CLASS_SIZE        0x100000u  // 1MB/班
#define STORE_MAX_RECORDS       65024u     // (1MB-8KB)/16
#endif

/*! 学生条目（内存里用，落盘按 32 字节打包） */
struct StudentEntry
{
	uint16_t id;                            /**< 学号 */
	char name[STORE_STUDENT_NAME_LEN + 1];  /**< 姓名，UTF-8，以 0 结尾 */
};

/*! 一条流水账记录（落盘 16 字节） */
struct ScoreRecord
{
	uint32_t seq;         /**< 全局递增序号 */
	uint16_t studentId;   /**< 学号 */
	int16_t delta;        /**< 加减分，正负 */
	uint8_t reasonIndex;  /**< 原因下标(0-9)，0xFF = 无 */
	uint8_t flags;        /**< bit0: 来自 PC 修正 */
	uint32_t timestamp;   /**< Unix 秒；0 = 未校时 */
};

/*! 班级头（内存里用，落盘 1KB） */
struct ClassHeader
{
	bool valid;
	char name[STORE_CLASS_NAME_LEN + 1];
	uint16_t studentCount;
	uint8_t reasonPlusCount;
	uint8_t reasonMinusCount;
	char reasonPlus[STORE_MAX_REASONS][STORE_REASON_LEN + 1];
	char reasonMinus[STORE_MAX_REASONS][STORE_REASON_LEN + 1];
	uint32_t recordCount;
	uint32_t recordSeq;
};

/*!
	@brief 班级/名单/流水账的 Flash 存取
*/
class ClassStore
{
public:
	explicit ClassStore(FlashBackend &flash) : _flash(flash) {}

	/*! 上电调用：读超级块，损坏则重建 */
	bool init();

	uint16_t classCount() const { return _classCount; }
	uint16_t activeClass() const { return _active; }
	void setActive(uint16_t idx);

	bool classValid(uint8_t idx) const;

	/*! 班级头读写 */
	bool readHeader(uint8_t idx, ClassHeader &h);
	bool writeHeader(uint8_t idx, const ClassHeader &h);

	/*! 整块班级区擦除并写入空头（新建班级） */
	bool createClass(uint8_t idx, const char *name);

	/*! 一键抹除所有班级：只重写超级块，旧数据变为不可达 */
	bool resetAll();

	/*! 删除单个班级 */
	bool deleteClass(uint8_t idx);

	/*! 学生表 */
	bool readStudents(uint8_t idx, uint16_t offset, uint16_t count, StudentEntry *out);
	bool writeStudents(uint8_t idx, uint16_t offset, uint16_t count, const StudentEntry *in);
	/*! 清空学生表所在扇区（写新名单前调用） */
	bool eraseStudents(uint8_t idx);

	/*! 流水账 */
	uint32_t recordCount(uint8_t idx);
	bool readRecords(uint8_t idx, uint32_t startIndex, uint16_t count, ScoreRecord *out);
	bool appendRecord(uint8_t idx, const ScoreRecord &r);
	bool clearRecords(uint8_t idx);

	/*! 把后端缓存刷入介质（片内 Flash 用，外部 Flash 是空操作） */
	void flush() { _flash.flush(); }

	static uint32_t classBase(uint8_t idx) { return STORE_BASE_ADDR + (uint32_t)idx * STORE_CLASS_SIZE; }

	/*! 上电次数（存在超级块里，用来判断设备是否意外复位） */
	uint32_t bootCount() const { return _bootCount; }

	/*! 开机 Flash 自检结果（擦-写-读回是否一致） */
	bool flashOk() const { return _flashOk; }
	void setFlashOk(bool v) { _flashOk = v; }
	/*! 自检分阶段返回码，见 pico_pointer.cpp */
	uint8_t flashCode() const { return _flashCode; }
	void setFlashCode(uint8_t c) { _flashCode = c; }
	/*! Flash 状态寄存器快照（诊断用） */
	uint8_t flashSr1() const { return _sr1; }
	uint8_t flashSr1After() const { return _sr1b; }
	void setFlashSr(uint8_t a, uint8_t b) { _sr1 = a; _sr1b = b; }
	/*! 诊断数据包：{code, sr1, sr1b, wel_after_program, rb0..rb3} */
	const uint8_t *flashDbg() const { return _dbg; }
	void setFlashDbg(const uint8_t *d) { for (int i = 0; i < 10; i++) _dbg[i] = d[i]; }

private:
	FlashBackend &_flash;
	uint16_t _classCount = 0;
	uint16_t _active = 0;
	uint8_t _validMask = 0;
	uint32_t _bootCount = 0;
	bool _flashOk = false;
	uint8_t _flashCode = 0;
	uint8_t _sr1 = 0;
	uint8_t _sr1b = 0;
	uint8_t _dbg[10] = {0};

	void writeSuper();
	void readSuper();
};

#endif // CLASS_STORE_HPP
