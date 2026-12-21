// Copyright (c) 2026 RockBase-IoT, Chengdu Rockbase Co., Ltd. All rights reserved.
#pragma once
#include "boards/nm_epd_420_common.h"

// HINK-T042A02 (SSD2693ZA), 400x300 landscape, full refresh only.
// NM-Display-420's diagnostic targets modified/compatible hardware. The
// original V1.0 ties panel pin 16 to 3.3 V; do NOT connect this panel directly.
#define BOARD_NAME "NM-EPD-420-6C"
#define BOARD_AP_SSID_PREFIX "Inkstone-6C-"

#define EPD_WIDTH        400
#define EPD_HEIGHT       300
#define EPD_COLORS       6
#define EPD_FRAME_FORMAT "ssd2693-4bpp"
// Palette order: black, white, green, blue, red, yellow. SSD2693ZA uses
// native nibbles (including blue=5, not 4), even x in the high nibble.
#define EPD_6C_WIRE_CODES {0, 1, 6, 5, 3, 2}
#define EPD_FRAME_BYTES  (EPD_WIDTH * EPD_HEIGHT / 2)
#define EPD_BYTE_WHITE   0x11
