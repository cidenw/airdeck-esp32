#pragma once
#include <Arduino.h>
#include <TFT_eSPI.h>

extern TFT_eSPI tft;

// Compile-time RGB565
#define RGB565(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

#define C_BG     RGB565(8, 10, 16)
#define C_CARD   RGB565(26, 30, 42)
#define C_CARD2  RGB565(44, 50, 66)
#define C_TRACK  RGB565(38, 44, 58)
#define C_TEXT   RGB565(236, 239, 245)
#define C_MUTED  RGB565(138, 146, 164)
#define C_GOOD   RGB565(46, 204, 113)
#define C_WARN   RGB565(245, 166, 35)
#define C_BAD    RGB565(235, 64, 52)
#define C_BLUE   RGB565(64, 140, 255)

// Values 0-3 are stored in cfg.startScreen, so don't reorder them.
// Chart has no tab of its own: it opens from the Air cards.
enum Screen : uint8_t {
  SCR_HOME, SCR_FOCUS, SCR_CHART, SCR_CLOCK, SCR_SETUP, SCR_PRINT, SCR_TOUCHTEST,
};

void        uiInit();
void        uiLoop();
void        uiGoto(uint8_t screen);
void        uiToast(const char* msg, uint16_t color, uint32_t ms = 2500);
void        uiRequestRedraw();       // settings changed elsewhere (web)
void        uiRequestDisplayApply(); // rotation / inversion / brightness changed
void        uiRequestCalibration();
void        uiWake();
uint16_t    uiAccent();
const char* accentName(uint8_t i);
