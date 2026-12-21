// Copyright (c) 2026 RockBase-IoT, Chengdu Rockbase Co., Ltd. All rights reserved.
#pragma once

#define BOARD_MDNS_HOST       "inkstone"
#define BOARD_AP_DEFAULT_PASS "12345678"

// Shared ESP32-S3 pins for the NM-EPD-420; no separate panel MISO.
#define PIN_EPD_SCK    2
#define PIN_EPD_MOSI   1
#define PIN_EPD_CS    46
#define PIN_EPD_DC     4
#define PIN_EPD_RST    5
#define PIN_EPD_BUSY   6

#define PIN_BOOT_BTN   0    // RTC GPIO, ext0 wake; pressed=LOW
#define PIN_USER_BTN  45    // runtime use only

// Peripheral power enables (HIGH=on; pulled LOW before sleep).
#define PIN_LORA_EN   47
#define PIN_CODEC_EN  44
#define PIN_ADC_EN    43
#define PIN_TEMP_CTL  40
#define PIN_PA_CTRL   41

#define PIN_BATT_ADC           3
#define BATT_ADC_DIV           2
#define BATT_ADC_SETTLE_MS    80
#define BATT_ADC_SAMPLES      24

#define IDLE_TIMEOUT_S          300
#define POST_REFRESH_GRACE_S    120
#define MIN_REFRESH_INTERVAL_S   60
#define SCHED_WAKE_S              0
#define BATT_LOW_MV            3400
