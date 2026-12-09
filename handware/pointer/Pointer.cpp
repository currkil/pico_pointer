#include "Pointer.hpp"
#include <string>

std::string reasons[MAX_REASON_COUNT]={
    "回答问题",
    "上课不专心"
};
uint32_t reasonCount = 2;

void addReason(std::string reason){
    if(reasonCount >= MAX_REASON_COUNT){
        return;
    }
    reasons[reasonCount]=reason;
    reasonCount++;
}