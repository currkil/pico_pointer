#include "Matrix_Keypad.hpp"


const Key MatrixKeypad::KEY_MAP_[4][4] = {
    { Key::K1,  Key::K2,  Key::K3,  Key::K4  },
    { Key::K5,  Key::K6,  Key::K7,  Key::K8  },
    { Key::K9,  Key::K10, Key::K11, Key::K12 },
    { Key::K13, Key::K14, Key::NONE, Key::NONE }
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

Key MatrixKeypad::scan() {
    for (int r = 0; r < 4; r++) {
        gpio_put(rows_[r], 1);

        for (int c = 0; c < 4; c++) {
            if (gpio_get(cols_[c])) {
                sleep_ms(DEBOUNCE_MS);
                if (gpio_get(cols_[c])) {
                    gpio_put(rows_[r], 0);
                    return KEY_MAP_[r][c];
                }
            }
        }

        gpio_put(rows_[r], 0);
    }
    return Key::NONE;
}