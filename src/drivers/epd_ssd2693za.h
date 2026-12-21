// Copyright (c) 2026 RockBase-IoT, Chengdu Rockbase Co., Ltd. All rights reserved.
#pragma once
#include <Arduino.h>

// HINK-T042A02, ported from NM-Display-420's SeekInk 79676 reference.
// Uses the caller's native 4bpp frame directly; no additional frame buffer.
class EpdSsd2693za {
public:
    void begin();
    bool refresh(const uint8_t* frame);

private:
    static bool waitLevel(int level, uint32_t timeoutMs);
    bool ready(const char* phase);
    static void command(uint8_t cmd, const uint8_t* data = nullptr, size_t len = 0);
    bool resetPanel();
    bool failed_ = false;
};
