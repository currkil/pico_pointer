#include "ListSelector.hpp"
#include "Matrix_Keypad.hpp"
#include "ST7789_TFT.hpp"
#include <cstdio>
#include <cstdlib>

ListSelector::ListSelector(ST7789_TFT &tft,
                           int x, int y, int w, int h,
                           int item_h, int max_visible)
    : tft_(tft), x_(x), y_(y), w_(w), h_(h),
      item_h_(item_h), max_visible_(max_visible),
      itemCount_(0), current_(0), top_(0)
{}

void ListSelector::setItems(const std::string *items, int count)
{
    if (count > MAX_LIST_ITEMS) count = MAX_LIST_ITEMS;
    itemCount_ = count;
    for (int i = 0; i < count; i++) {
        items_[i] = items[i];
    }
    current_ = 0;
    top_ = 0;
    drawAll();
}

void ListSelector::drawItem(int idx, bool highlight)
{
    if (idx < 0 || idx >= itemCount_) return;

    int row = idx - top_;
    int px = x_;
    int py = y_ + row * item_h_;

    uint16_t fg = highlight ? ST7789_BLACK : ST7789_WHITE;
    uint16_t bg = highlight ? ST7789_CYAN  : ST7789_BLACK;

    tft_.TFTfillRect(px, py, w_, item_h_, bg);

    char buf[64];
    snprintf(buf, sizeof(buf), "%d.%s", idx + 1, items_[idx].c_str());
    tft_.TFTdrawTextCN(px + 4, py + 2, buf, fg, bg);
}

void ListSelector::drawAll()
{
    tft_.TFTfillRect(x_, y_, w_, h_, ST7789_BLACK);
    for (int i = 0; i < max_visible_; i++) {
        int idx = top_ + i;
        if (idx >= itemCount_) break;
        drawItem(idx, idx == current_);
    }
}

void ListSelector::ensureVisible()
{
    if (current_ < top_) {
        top_ = current_;
        drawAll();
    } else if (current_ >= top_ + max_visible_) {
        top_ = current_ - max_visible_ + 1;
        drawAll();
    }
}

int ListSelector::handleKey(Key key, Key up_key, Key down_key, Key confirm_key)
{
    if (key == Key::NONE) return -1;

    // 数字键转数字
    int digit = -1;
    switch (key) {
        case Key::K1: digit = 1; break;
        case Key::K2: digit = 2; break;
        case Key::K3: digit = 3; break;
        case Key::K4: digit = 4; break;
        case Key::K5: digit = 5; break;
        case Key::K6: digit = 6; break;
        case Key::K7: digit = 7; break;
        case Key::K8: digit = 8; break;
        case Key::K9: digit = 9; break;
        case Key::K10: digit = 0; break;
        default: break;
    }

    if (digit >= 0) {
        // 直接跳转到第 N 项（简化版：单位数跳转）
        int target = digit - 1;
        if (target >= 0 && target < itemCount_) {
            int old = current_;
            current_ = target;
            ensureVisible();
            drawItem(old, false);
            drawItem(current_, true);
        }
        return -1;
    }

    if (key == up_key) {
        if (current_ > 0) {
            int old = current_;
            current_--;
            ensureVisible();
            drawItem(old, false);
            drawItem(current_, true);
        }
        return -1;
    }
    if (key == down_key) {
        if (current_ < itemCount_ - 1) {
            int old = current_;
            current_++;
            ensureVisible();
            drawItem(old, false);
            drawItem(current_, true);
        }
        return -1;
    }

    if (key == confirm_key) {
        return current_;
    }

    return -1;
}

std::string ListSelector::currentItem() const
{
    if (current_ >= 0 && current_ < itemCount_)
        return items_[current_];
    return "";
}