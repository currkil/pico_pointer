#include "Matrix_Keypad.hpp"


// 物理布局（实测）：
//        C1(GP2) C2(GP3) C3(GP4) C4(GP5)
//  R1(GP6)   1       2       3       +
//  R2(GP7)   4       5       6       -
//  R3(GP8)   7       8       9     BACK
//  R4(GP9)   --      --      0     ENTER
const Key MatrixKeypad::KEY_MAP_[4][4] = {
    { Key::K1,  Key::K2,  Key::K3,  Key::K4  },
    { Key::K5,  Key::K6,  Key::K7,  Key::K8  },
    { Key::K9,  Key::K10, Key::K11, Key::K12 },
    { Key::NONE, Key::NONE, Key::K14, Key::K13 }
};

MatrixKeypad::MatrixKeypad(const uint row_pins[4], const uint col_pins[4]) {
    for (int i = 0; i < 4; i++) {
        rows_[i] = row_pins[i];
        cols_[i] = col_pins[i];
    }
}

void MatrixKeypad::init() {
    // 行线：输出，默认低
    for (int i = 0; i < 4; i++) {
        gpio_init(rows_[i]);
        gpio_set_dir(rows_[i], GPIO_OUT);
        gpio_put(rows_[i], 0);
    }
    // 列线：输入，内部下拉
    for (int i = 0; i < 4; i++) {
        gpio_init(cols_[i]);
        gpio_set_dir(cols_[i], GPIO_IN);
        gpio_pull_down(cols_[i]);
    }
}

int MatrixKeypad::scanIndex() {
    for (int r = 0; r < 4; r++) {
        gpio_put(rows_[r], 1);
        busy_wait_us(5); // 行线拉高后给列线一点建立时间

        for (int c = 0; c < 4; c++) {
            if (gpio_get(cols_[c])) {
                sleep_ms(DEBOUNCE_MS);
                if (gpio_get(cols_[c])) {
                    gpio_put(rows_[r], 0);
                    return r * 4 + c;
                }
            }
        }
        gpio_put(rows_[r], 0);
    }
    return -1;
}

Key MatrixKeypad::scan() {
    int idx = scanIndex();
    if (idx < 0) {
        _latched = false;   // 松开后解锁
        return Key::NONE;
    }
    if (_latched) return Key::NONE;  // 按住不放只报一次，避免 ENTER 连发
    _latched = true;
    return KEY_MAP_[idx / 4][idx % 4];
}