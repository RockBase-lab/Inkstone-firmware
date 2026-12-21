// Copyright (c) 2026 RockBase-IoT, Chengdu Rockbase Co., Ltd. All rights reserved.

#pragma once
// ============================================================================
// NM-EPD-420-4C board definition (Ground Truth)
//
// Source: RockBase-iot/NM-EPD-420 factory firmware src/config.h (FW v1.4.05)
//         + project plan sections 2/3. Hardware constants must not be changed
//         ad hoc; open an issue first if anything disagrees.
//
// Panel: GDEY0420F51 (HX8717 controller), 400x300 landscape, B/W/R/Y,
//        full refresh 25-30 s, no partial refresh.
// ============================================================================

#include "boards/nm_epd_420_common.h"

#define BOARD_NAME       "NM-EPD-420-4C"
#define BOARD_AP_SSID_PREFIX "Inkstone-"      // last 3 MAC bytes appended at runtime

// ─── Panel / pixel format (plan section 3) ──────────────────────────────────
// 2 bits/px: 0=black 1=white 2=yellow 3=red; 4 pixels per byte, MSB first;
// row-major, no padding: 400*300/4 = 30000 bytes.
#define EPD_WIDTH        400
#define EPD_HEIGHT       300
#define EPD_COLORS       4
#define EPD_FRAME_FORMAT "bwry-2bpp"
#define EPD_FRAME_BYTES  (EPD_WIDTH * EPD_HEIGHT / 4)
