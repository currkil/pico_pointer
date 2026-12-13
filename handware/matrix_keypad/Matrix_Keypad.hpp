#ifndef MATRIX_KEYPAD_HPP
#define MATRIX_KEYPAD_HPP

#include "pico/stdlib.h"

enum class Key : int {
    NONE = 0,
    K1, K2, K3, K4,
    K5, K6, K7, K8,
    K9, K10, K11, K12,
    K13, K14
};

class MatrixKeypad {
public:
    // 构造函数：传入行线、列线引脚
    MatrixKeypad(const uint row_pins[4], const uint col_pins[4]);

    void init();
    Key scan();

    // 返回原始索引 r*4+c，-1 表示没按键（调试用）
    int scanIndex();

private:
    uint rows_[4];
    uint cols_[4];
    bool _latched = false;

    // 4x4 映射表，空位为 Key::NONE
    static const Key KEY_MAP_[4][4];

    static constexpr uint DEBOUNCE_MS = 20;
};

#endif