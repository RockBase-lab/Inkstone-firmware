// Copyright (c) 2026 RockBase-IoT, Chengdu Rockbase Co., Ltd. All rights reserved.
#include "boards/board.h"

#if defined(BOARD_NM_EPD_420_6C)
#include "drivers/epd_ssd2693za.h"
#include <SPI.h>

namespace {
const SPISettings settings(4000000, MSBFIRST, SPI_MODE0);
constexpr uint8_t zero = 0;
constexpr uint32_t refreshTimeoutMs = 90000;
static_assert(EPD_WIDTH == 400 && EPD_HEIGHT == 300 && EPD_FRAME_BYTES == 60000,
              "SSD2693ZA HINK-T042A02 requires a full native 4bpp frame");
}

void EpdSsd2693za::begin() {
    pinMode(PIN_EPD_CS, OUTPUT);
    digitalWrite(PIN_EPD_CS, HIGH);
    pinMode(PIN_EPD_DC, OUTPUT);
    digitalWrite(PIN_EPD_DC, HIGH);
    pinMode(PIN_EPD_RST, OUTPUT);
    digitalWrite(PIN_EPD_RST, HIGH);
    pinMode(PIN_EPD_BUSY, INPUT_PULLUP);
}

bool EpdSsd2693za::waitLevel(int level, uint32_t timeoutMs) {
    const uint32_t start = millis();
    while (digitalRead(PIN_EPD_BUSY) != level) {
        if (uint32_t(millis() - start) >= timeoutMs) return false;
        delay(1);
    }
    return true;
}

bool EpdSsd2693za::ready(const char* phase) {
    if (failed_) return false;
    delay(2);
    if (waitLevel(HIGH, 5000)) return true;
    Serial.printf("[6C] %s: BUSY stuck LOW; display offline until reboot\n", phase);
    failed_ = true;
    return false;
}

void EpdSsd2693za::command(uint8_t cmd, const uint8_t* data, size_t len) {
    SPI.beginTransaction(settings);
    digitalWrite(PIN_EPD_DC, LOW);
    digitalWrite(PIN_EPD_CS, LOW);
    SPI.transfer(cmd);
    digitalWrite(PIN_EPD_CS, HIGH);
    digitalWrite(PIN_EPD_DC, HIGH);
    if (len) {
        digitalWrite(PIN_EPD_CS, LOW);
        SPI.writeBytes(data, len);
        digitalWrite(PIN_EPD_CS, HIGH);
    }
    SPI.endTransaction();
}

bool EpdSsd2693za::resetPanel() {
    if (failed_) return false;
    for (int i = 0; i < 2; ++i) {
        digitalWrite(PIN_EPD_RST, LOW);
        delay(20);
        digitalWrite(PIN_EPD_RST, HIGH);
        delay(10);
    }
    if (!ready("reset")) return false;
    delay(10);
    return true;
}

bool EpdSsd2693za::refresh(const uint8_t* frame) {
    if (!resetPanel()) return false;   // wakes the panel from 07 A5 after last update
    constexpr uint8_t fit = 0x78, mode = 0x01;
    command(0x4D, &fit, 1);
    if (!ready("FITI")) return false;
    command(0xE9, &mode, 1);
    if (!ready("before write")) return false;

    const uint32_t start = millis();
    command(0x10, frame, EPD_FRAME_BYTES);
    const uint32_t spiMs = millis() - start;
    if (!ready("RAM")) return false;
    command(0x04);
    if (!ready("power on")) return false;

    const uint32_t trigger = millis();
    command(0x12, &zero, 1);
    const bool asserted = waitLevel(LOW, 2000);
    const uint32_t active = millis();
    const bool released = asserted && waitLevel(HIGH, refreshTimeoutMs);
    const uint32_t done = millis();

    // Never issue POF while BUSY is asserted; stop using the panel on failure.
    const bool idle = digitalRead(PIN_EPD_BUSY) == HIGH;
    if (idle) {
        command(0x02, &zero, 1);
        if (!ready("power off")) return false;
        constexpr uint8_t sleepKey = 0xA5;
        command(0x07, &sleepKey, 1);
    }
    if (!released || !idle || done == active) {
        failed_ = true;
        Serial.printf("[6C] refresh: BUSY %s; display offline until reboot\n",
                      !asserted ? "never asserted" : !released ? "timeout" : "invalid pulse");
        return false;
    }

    Serial.printf("[6C] full=%lu ms spi=%lu ms\n", (unsigned long)(done - trigger),
                  (unsigned long)spiMs);
    return true;
}
#endif
