#pragma once

void displayBegin();
void displayMessage(const char *title, const char *line, const char *detail);
void displayHotspot(const char *name,const char *password);
void displayClock(const char *clock, const char *date, const char *ip, int rssi);

using BootRows = char[4][49];
void displayBoot(const char *build, const BootRows &rows, const char *current);
void displayOTA(const char *phase, const char *detail, int percent, const char *footer);
void displayStandby(bool sleep);
