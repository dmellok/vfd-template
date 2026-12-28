#pragma once
#include <Arduino.h>

void logEvent(const char *format, ...) __attribute__((format(printf, 1, 2)));
String recentLogs();
void pollSerial();
