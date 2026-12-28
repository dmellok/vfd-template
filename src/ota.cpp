#include <LittleFS.h>
#include <PicoOTA.h>
#include <bearssl/bearssl.h>
#include "ota.h"
#include "log.h"
#include "display.h"
#include "public_key.h"

namespace {
constexpr char path[] = "vfdash-ota.gz";
constexpr char partial[] = "vfdash-upload.part";
const char *bootResult = "none";
uint32_t errorAt;
bool errorVisible;
size_t expected;
size_t lastBytes;
int lastPercent;
constexpr size_t reserveBytes = 6 * 4096;
bool mounted, complete;
File staged;
uint8_t signature[256];
size_t received, capacity;
const char *failure;

void discard(const char *reason) {
    failure = reason;
    complete = false;
    if (staged) staged.close();
    if (mounted && LittleFS.exists(partial)) LittleFS.remove(partial);
    errorVisible = reason != nullptr;
    if (reason) {
        errorAt = millis();
        displayOTA("UPDATE STOPPED", "Update rejected", -1, reason);
        logEvent("OTA  %s", reason);
    }
}

void transferProgress(bool done) {
    int pct = done ? 100 : (expected ? (int)(received * 100 / expected) : -1);
    if (!done && pct >= 100) pct = 99;
    if (!done && pct == lastPercent && (expected || received - lastBytes < 16384)) return;
    lastBytes = received;
    lastPercent = pct;
    char detail[32];
    if (expected) snprintf(detail, sizeof(detail), "%u / %u B", (unsigned)received, (unsigned)expected);
    else snprintf(detail, sizeof(detail), "%u bytes", (unsigned)received);
    displayOTA("RECEIVING PACKAGE", detail, pct, "Writing to LittleFS   /   Keep power on");
}

// The signed gzip trailer contains the CRC32 and size of the original binary.
// The PicoOTA shim leaves that file behind after copying it into XIP flash.
bool installedMatches() {
    File file = LittleFS.open(path, "r");
    struct { uint32_t crc, size; } trailer;
    if (!file || file.size() < 18 || !file.seek(file.size() - sizeof(trailer)) ||
        file.read((uint8_t *)&trailer, sizeof(trailer)) != sizeof(trailer) ||
        trailer.size < 0x3100 || trailer.size > (uintptr_t)&_FS_start - XIP_BASE) return false;
    OTACRC32 crc;
    for (uint32_t offset = 0; offset < trailer.size; ) {
        const uint32_t count = std::min<uint32_t>(65536, trailer.size - offset);
        crc.add((const void *)(XIP_BASE + offset), count);
        offset += count;
        displayOTA("CHECKING FLASH", "Installed image CRC32", offset * 100 / trailer.size,
                   "Comparing flash with signed package");
    }
    return crc.get() == trailer.crc;
}

// Hash the actual staged bytes. Only the public half of the build key is on the Pico.
bool verifyImage() {
    File file = LittleFS.open(partial, "r");
    if (!file || file.size() < 18 || file.size() + sizeof(signature) != received) return false;
    uint8_t buf[512];
    if (file.read(buf, 2) != 2 || buf[0] != 0x1f || buf[1] != 0x8b) return false;
    uint32_t expanded;
    if (!file.seek(file.size() - 4) || file.read((uint8_t *)&expanded, 4) != 4 ||
        expanded < 0x3100 || expanded > (uintptr_t)&_FS_start - XIP_BASE || !file.seek(0)) return false;
    br_sha256_context hash;
    br_sha256_init(&hash);
    size_t left = file.size();
    int lastStep = -1;
    while (left) {
        size_t n = std::min(sizeof(buf), left);
        if (file.read(buf, n) != n) return false;
        br_sha256_update(&hash, buf, n);
        left -= n;
        int step = (file.size() - left) * 10 / file.size();
        if (step != lastStep) {
            lastStep = step;
            displayOTA("VERIFYING PACKAGE", "Reading staged data", step * 10, "SHA-256   /   Keep power on");
        }
    }
    displayOTA("VERIFYING PACKAGE", "Checking signature", -1, "RSA-2048   /   Keep power on");
    uint8_t actual[32], signedHash[32];
    br_sha256_out(&hash, actual);
    static unsigned char exponent[] = {1, 0, 1};
    br_rsa_public_key key{modulus, sizeof(modulus), exponent, sizeof(exponent)};
    return br_rsa_i15_pkcs1_vrfy(signature, sizeof(signature), BR_HASH_OID_SHA256, sizeof(actual), &key, signedHash)
        && memcmp(actual, signedHash, sizeof(actual)) == 0;
}
}

const char *otaBootResult() { return bootResult; }
bool otaMessageVisible() { return errorVisible && millis() - errorAt < 5000; }

void initOTA() {
    LittleFS.setConfig(LittleFSConfig(false));
    mounted = LittleFS.begin();
    if (!mounted) {
        // Provision only a completely erased partition. Never reformat existing data.
        auto begin = (uintptr_t)&_FS_start, end = (uintptr_t)&_FS_end;
        while (begin < end && *(const uint8_t *)begin == 0xff) ++begin;
        if (begin == end) mounted = LittleFS.format() && LittleFS.begin();
    }
    if (mounted) {
        if (LittleFS.exists(path)) {
            bool ok = installedMatches();
            bootResult = ok ? "verified" : "mismatch";
            logEvent("OTA  Installed flash CRC32 %s", bootResult);
            LittleFS.remove(path);
        }
        discard(nullptr);
        logEvent("OTA  %u KiB available for signed packages", (unsigned)(otaSpace() / 1024));
    } else {
        logEvent("OTA  Cannot mount LittleFS, updates disabled");
    }
}

size_t otaSpace() {
    FSInfo info;
    if (!mounted || !LittleFS.info(info)) return 0;
    size_t free = info.totalBytes - info.usedBytes;
    return free > reserveBytes ? free - reserveBytes : 0;
}

void receiveOTA(HTTPUpload &part, size_t packageSize) {
    switch (part.status) {
    case UPLOAD_FILE_START:
        discard(nullptr);
        received = 0;
        capacity = otaSpace();
        expected = packageSize;
        lastPercent = -2;
        if (!part.filename.endsWith(".ota")) return discard("Choose a signed .ota file.");
        if (!capacity || expected > capacity) return discard("Not enough staging space.");
        staged = LittleFS.open(partial, "w");
        if (!staged) return discard("Cannot open staging file.");
        logEvent("OTA  Receiving package");
        transferProgress(false);
        break;
    case UPLOAD_FILE_WRITE: {
        if (!staged) return;
        size_t size = part.currentSize;
        if (expected && received + size > expected) return discard("Package length mismatch.");
        if (received + size > capacity) return discard("Package exceeds available storage.");
        size_t prefix = 0;
        if (received < sizeof(signature)) {
            prefix = std::min(sizeof(signature) - received, size);
            memcpy(signature + received, part.buf, prefix);
        }
        if (size > prefix && staged.write(part.buf + prefix, size - prefix) != size - prefix)
            return discard("Could not save update.");
        received += size;
        transferProgress(false);
        break;
    }
    case UPLOAD_FILE_END:
        if (!staged) return;
        staged.close();
        complete = received == part.totalSize && (!expected || received == expected);
        if (complete) {
            transferProgress(true);
            logEvent("OTA  Received %u bytes, verifying", (unsigned)received);
        }
        break;
    case UPLOAD_FILE_ABORTED:
        discard("Upload interrupted.");
        break;
    }
}

const char *finishOTA() {
    if (failure) return failure;
    if (!complete || !verifyImage()) {
        discard("Image incomplete or signature invalid.");
        return failure;
    }
    complete = false;
    if (!LittleFS.rename(partial, path)) {
        discard("Could not stage signed update.");
        return failure;
    }
    displayOTA("SIGNATURE VERIFIED", "Preparing install", -1, "Saving PicoOTA command");
    picoOTA.begin();
    if (!picoOTA.addFile(path) || !picoOTA.commit()) {
        LittleFS.remove(path);
        discard("Could not schedule update.");
        return failure;
    }
    logEvent("OTA  Signature verified, rebooting to install");
    return nullptr;
}
