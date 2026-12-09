#ifndef LIST_SELECTOR_HPP
#define LIST_SELECTOR_HPP

#include <string>
#include "pico/stdlib.h"
#include "ST7789_TFT.hpp"
#include "Matrix_Keypad.hpp"

#define MAX_LIST_ITEMS 32   // 最大列表项数，按需调整

class ListSelector {
public:
    ListSelector(ST7789_TFT &tft,
                 int x, int y, int w, int h,
                 int item_h, int max_visible);

    // 设置列表数据（拷贝进固定数组）
    void setItems(const std::string *items, int count);

    void draw();

    // 处理一次按键，返回确认时的索引，否则 -1
    int handleKey(Key key, Key up_key, Key down_key, Key confirm_key);

    int currentIndex() const { return current_; }
    std::string currentItem() const;

private:
    ST7789_TFT &tft_;
    int x_, y_, w_, h_, item_h_, max_visible_;

    std::string items_[MAX_LIST_ITEMS];  // 固定数组，不动态分配
    int itemCount_;                      // 实际项数
    int current_;
    int top_;

    void drawItem(int idx, bool highlight);
    void ensureVisible();
    void drawAll();
};

#endif