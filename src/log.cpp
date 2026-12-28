#include "log.h"

namespace {
constexpr unsigned count = 32;
char lines[count][112];
unsigned next, used;
}

void logEvent(const char *format, ...) {
    char *line = lines[next];
    int prefix = snprintf(line, sizeof(lines[0]), "[%lus] ", millis() / 1000UL);
    va_list args;
    va_start(args, format);
    vsnprintf(line + prefix, sizeof(lines[0]) - prefix, format, args);
    va_end(args);
    if (Serial) Serial.println(line);
    next = (next + 1) % count;
    if (used < count) ++used;
}

String recentLogs() {
    String out;
    out.reserve(used * sizeof(lines[0]));
    for (unsigned i = 0; i < used; ++i) {
        out += lines[(next + count - used + i) % count];
        out += '\n';
    }
    return out;
}

void pollSerial() {
    static bool attached;
    static uint32_t connectedAt;
    static bool replay;
    if (!Serial) {
        attached = false;
        return;
    }
    if (!attached) {
        attached = replay = true;
        connectedAt = millis();
    }
    // Some USB clients flush the receive queue when opening the port.
    if ((replay && millis() - connectedAt >= 250) || (Serial.available() && Serial.read() == 'l')) {
        replay = false;
        Serial.print(recentLogs());
    }
}
