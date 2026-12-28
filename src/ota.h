#pragma once
#include <WebServer.h>

void initOTA();
size_t otaSpace();
void receiveOTA(HTTPUpload &upload, size_t packageSize);
const char *finishOTA();
const char *otaBootResult();
bool otaMessageVisible();
