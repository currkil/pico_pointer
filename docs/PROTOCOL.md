# 课堂积分系统：Flash 布局 + 串口协议

## 1. Flash 布局（W25Q128，16MB，4KB 扇区）

```
0x000000  超级块（512B）: "PTRS" 魔数 | 版本 | classCount | activeClass | validMask
0x001000  班级 0
0x101000  班级 1
...
班级 i 起始 = 0x001000 + i * 0x100000     （每班 1MB，最多 8 班，共 8MB，余 8MB 备用）

班级内偏移：
  +0x0000  班级头（1KB）
  +0x1000  学生表（50 × 32B = 1600B）
  +0x2000  流水账区（16B/条，最多 65024 条）
```

### 班级头（1KB，小端）

| 偏移 | 长度 | 内容 |
|---|---|---|
| 0 | 4 | `CHDR` |
| 4 | 2 | 版本 = 1 |
| 6 | 2 | valid |
| 8 | 2 | studentCount |
| 10 | 1 | reasonPlusCount |
| 11 | 1 | reasonMinusCount |
| 12 | 4 | recordCount |
| 16 | 4 | recordSeq（下一条记录序号） |
| 24 | 24 | 班级名（UTF-8，补 0） |
| 48 | 240 | 加分原因 ×10（每个 24B） |
| 288 | 240 | 减分原因 ×10 |

### 学生条目（32B）

`id(2) | 姓名[20] UTF-8 | 保留[10]`

### 流水账记录（16B）

`seq(4) | studentId(2) | delta(int16) | reasonIndex(1) | flags(1) | timestamp(4) | 保留(2)`

- `delta` 正负表示加/减分
- `reasonIndex` 0–9，`0xFF` = 无原因
- `flags` bit0 = 1 表示 PC 修正
- `timestamp` Unix 秒，0 = 未校时

写入方式：**只追加**，进入新的 4KB 扇区前先擦除该扇区，所以旧记录不会被破坏，可完整回溯。

---

## 2. 串口协议（USB CDC）

帧格式（小端）：

```
A5 5A | cmd(1) | seq(1) | len(2) | payload(len) | crc16(2)
```

- `crc16` = CRC-16/CCITT-FALSE（多项式 0x1021，初值 0xFFFF），覆盖 `cmd/seq/len/payload`
- 应答 `cmd | 0x80`，`payload[0]` 为状态码：`0 OK / 1 参数错误 / 2 班级不存在 / 3 空间不足 / 4 未知命令`
- 单帧 payload ≤ 1024B：学生 30 条/帧，记录 60 条/帧

| cmd | 名称 | 请求 payload | 应答 payload（status 之后） |
|---|---|---|---|
| 0x01 | PING | — | `"PTR1"` + 版本(2) |
| 0x02 | INFO | — | active(2) classCount(2) studentCount(2) recordCount(4) recordSeq(4) ver(2) time(4) |
| 0x03 | SET_TIME | unix(4) | — |
| 0x10 | CLASS_LIST | — | count(1) × {idx(1) valid(1) name[24]} |
| 0x11 | CLASS_GET | idx(1) | name[24] studentCount(2) recordCount(4) rp(1) rm(1) plus[240] minus[240] |
| 0x12 | CLASS_CREATE | idx(1) name[24] | — |
| 0x13 | CLASS_ACTIVE | idx(1) | — |
| 0x14 | CLASS_REASONS | idx(1) rp(1) rm(1) plus[240] minus[240] | — |
| 0x20 | STUDENT_READ | idx(1) off(2) cnt(1) | cnt × 32B |
| 0x21 | STUDENT_WRITE | idx(1) off(2) cnt(1) cnt×32B | — |
| 0x22 | STUDENT_ERASE | idx(1) | — |
| 0x23 | STUDENT_COUNT | idx(1) count(2) | — |
| 0x30 | REC_COUNT | idx(1) | count(4) seq(4) |
| 0x31 | REC_READ | idx(1) start(4) cnt(1) | cnt × 16B |
| 0x32 | REC_APPEND | idx(1) cnt(1) cnt×16B | newTotal(4) |
| 0x33 | REC_CLEAR | idx(1) | — |

---

## 3. Pico 端按键与交互

```
1(K1)  2(K2)  3(K3)  +(K4)     ← K4 = UP / 加分方向
4(K5)  5(K6)  6(K7)  -(K8)     ← K8 = DOWN / 减分方向
7(K9)  8(K10) 9(K11) BACK(K12)
*(K13) 0(K14)                  ← K13 = ENTER
```

流程（`steps.txt`）：

1. 开机 → 名单列表，选中项始终居中，上下各留 5 项
2. 数字键输入学号，2 秒无操作或按 ENTER 直接跳转
3. ENTER 打开该学生 → 选分数页
4. K4/K8 切换加/减，数字键输入分数（最多 3 位，输错只能退回重输）
5. ENTER → 原因列表（按当前是加还是减，取不同的原因表）
6. 数字键 1–9 选原因（0 = 第 10 条），K4/K8 上下移动
7. BACK 逐级退回；ENTER 保存 → 追加一条流水账 → 回到名单

---

## 4. 字库

- ASCII：驱动内置 5×8
- 汉字：`handware/st7789/ST7789_TFT_Font_CN.*`，16×16 宋体点阵，由 `tools/gen_cn_font.py` 生成
- 加字（例如人名）：把字加进 `tools/gen_cn_font.py` 的 `TEXT`，重跑脚本即可
- 字库里没有的字会画成空心方框
