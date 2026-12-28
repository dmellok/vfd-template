#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#define PROGMEM
enum {LOW, HIGH, OUTPUT};
inline void digitalWrite(int,int) {}
inline void pinMode(int,int) {}
inline void delay(int) {}
inline void yield() {}
