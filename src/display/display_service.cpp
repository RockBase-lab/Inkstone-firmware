// Copyright (c) 2026 RockBase-IoT, Chengdu Rockbase Co., Ltd. All rights reserved.

#include "display/display_service.h"
#include "display/frame_store.h"
#include "boards/board.h"

#include <SPI.h>

// ─── Driver selection (per board) ───────────────────────────────────────────
#if defined(BOARD_NM_EPD_420_4C)
  #include <GxEPD2_4C.h>
  #include <epd4c/GxEPD2_420c_GDEY0420F51.h>
  using EpdDriver = GxEPD2_420c_GDEY0420F51;
  // Full-height page buffer (factory tuning: reduces paged-transfer overhead)
  static GxEPD2_4C<EpdDriver, EpdDriver::HEIGHT>
      s_display(EpdDriver(PIN_EPD_CS, PIN_EPD_DC, PIN_EPD_RST, PIN_EPD_BUSY));

  static void epdInit() {
      // Official demo parameters: initial=true, reset=2ms, pulldown=false
      s_display.init(115200, true, 2, false);
  }
  static bool epdDrawFrame(const uint8_t* frame) {
      s_display.epd2.writeNative(frame, nullptr, 0, 0, EPD_WIDTH, EPD_HEIGHT);
      s_display.refresh(false);
      return true;
  }
  static void epdPowerOff() { s_display.powerOff(); }

#elif defined(BOARD_NM_EPD_420_6C)
  #include "drivers/epd_ssd2693za.h"
  static EpdSsd2693za s_epd;
  static void epdInit() { s_epd.begin(); }
  static bool epdDrawFrame(const uint8_t* frame) { return s_epd.refresh(frame); }
  static void epdPowerOff() {}  // SSD2693ZA powers off and hibernates inside refresh()

#elif defined(BOARD_ESP32_C5_SPECTRA_E6)
  #include "drivers/epd1200x1600_e6.h"
  // Dual-controller panel, no GxEPD2_GFX wrapper needed: frames arrive
  // pre-quantized (EPD_FRAME_BYTES) and go straight to the native path.
  static Epd1200x1600E6 s_epd(PIN_EPD_CS, PIN_EPD_CS_S, PIN_EPD_DC,
                              PIN_EPD_RST, PIN_EPD_BUSY);

  static void epdInit() { s_epd.init(115200, true, 10, false); }
  static bool epdDrawFrame(const uint8_t* frame) {
      // Zero-copy: the driver streams s_pending directly (960KB; an internal
      // copy would not fit the C5's 4MB PSRAM alongside the service buffers).
      s_epd.drawFrameExternal(frame);
      return true;
  }
  static void epdPowerOff() { s_epd.powerOff(); }

#else
  #error "No EPD driver mapped for this board. Extend display_service.cpp."
#endif

namespace display {

static uint8_t*   s_frame     = nullptr;   // current frame (source of /preview.raw)
static uint8_t*   s_pending   = nullptr;   // staging frame pending refresh
static volatile State s_state = State::IDLE;
static volatile bool  s_refreshFailed = false;
static uint32_t   s_lastEpoch      = 0;
static uint32_t   s_lastMillis     = 0;
static uint32_t   s_lastUserMillis = 0;    // rate limiting: user-requested refreshes only
static bool       s_fromUser       = true; // whether the running refresh was user-requested
static bool       s_initialized    = false;
static TaskHandle_t s_task     = nullptr;

static void refreshTask(void*) {
    const bool refreshed = epdDrawFrame(s_pending);
    epdPowerOff();

    if (refreshed) {
        memcpy(s_frame, s_pending, EPD_FRAME_BYTES);
        s_lastEpoch  = (uint32_t)time(nullptr);
        s_lastMillis = millis();
        if (s_fromUser) {
            s_lastUserMillis = s_lastMillis;
            framestore::save(s_frame);   // persist user frames for cold-boot restore
        }
    } else {
        // Leave /preview.raw and the flash cache on the last successful frame.
        s_refreshFailed = true;
    }
    s_task  = nullptr;
    s_state = State::IDLE;
    vTaskDelete(nullptr);
}

bool begin() {
    s_frame   = (uint8_t*)ps_malloc(EPD_FRAME_BYTES);
    s_pending = (uint8_t*)ps_malloc(EPD_FRAME_BYTES);
    if (!s_frame || !s_pending) {
        Serial.println("[display] PSRAM alloc failed");
        free(s_frame); free(s_pending);
        s_frame = s_pending = nullptr;
        return false;
    }
    memset(s_frame, EPD_BYTE_WHITE, EPD_FRAME_BYTES);   // all white

    // EPD owns the SPI bus exclusively; MISO is panel NC, pass -1 to keep the GPIO free
    SPI.end();
    SPI.begin(PIN_EPD_SCK, -1, PIN_EPD_MOSI, PIN_EPD_CS);

    epdInit();
    s_initialized = true;
    return true;
}

// Start the refresh task on the contents of s_pending.
static bool startRefresh(bool fromUser) {
    s_fromUser = fromUser;
    s_state = State::REFRESHING;
    BaseType_t ok = xTaskCreatePinnedToCore(
        refreshTask, "epd_refresh", 8192, nullptr, 1, &s_task, 0);
    if (ok != pdPASS) {          // roll back state if task creation fails
        s_state = State::IDLE;
        return false;
    }
    return true;
}

bool submitFrame(const uint8_t* frame, size_t len) {
    if (!frame || len != EPD_FRAME_BYTES || !stagingBuffer()) return false;
    memcpy(s_pending, frame, EPD_FRAME_BYTES);
    return startRefresh(true);
}

uint8_t* stagingBuffer() {
    return (s_initialized && s_state == State::IDLE && !s_refreshFailed) ? s_pending : nullptr;
}

bool submitStagedFrame() {
    return stagingBuffer() && startRefresh(true);
}

bool showTestPattern() {
    if (!stagingBuffer()) return false;
    const int rowBytes = EPD_FRAME_BYTES / EPD_HEIGHT;
#if defined(BOARD_NM_EPD_420_6C)
    // Match the reference panel test: white, black, red, yellow, blue, green.
    static constexpr uint8_t colorOrder[] = {1, 0, 4, 5, 3, 2};
#endif
    for (int y = 0; y < EPD_HEIGHT; ++y) {
        const unsigned stripe = (y * EPD_COLORS) / EPD_HEIGHT;
#if defined(BOARD_NM_EPD_420_6C)
        const uint8_t fill = EPD_WIRE_CODES[colorOrder[stripe]] * 0x11;
#elif EPD_COLORS == 6
        const uint8_t fill = EPD_WIRE_CODES[stripe] * 0x11;
#else
        const uint8_t fill = stripe * 0x55;
#endif
        memset(s_pending + y * rowBytes, fill, rowBytes);
    }
    return startRefresh(false);
}

void showSavedFrame(const uint8_t* frame) {
    if (!frame || !stagingBuffer()) return;
    memcpy(s_pending, frame, EPD_FRAME_BYTES);
    startRefresh(false);
}

State    state()                 { return s_state; }
bool     isBusy()                { return s_state == State::REFRESHING; }
bool     refreshFailed()         { return s_refreshFailed; }
bool     isInitialized()         { return s_initialized; }
uint32_t lastRefreshEpoch()      { return s_lastEpoch; }
uint32_t lastRefreshMillis()     { return s_lastMillis; }
uint32_t lastUserRefreshMillis() { return s_lastUserMillis; }
const uint8_t* currentFrame()    { return s_frame; }

void powerOff() {
    if (s_initialized && s_state == State::IDLE) epdPowerOff();
}

} // namespace display
