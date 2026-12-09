#ifndef POINTER_HPP
#define POINTER_HPP

#include "pico/stdlib.h"
#include <string>

#define MAX_REASON_COUNT 10

extern std::string reasons[MAX_REASON_COUNT];
extern uint32_t reasonCount;

void addReason(std::string reason);

#endif
