#include <Arduino.h>
#include <TFT_eSPI.h>
#include <SPI.h>
#include <FS.h>

// Touch calibration file
#define CALIBRATION_FILE "/TouchCalDataColorPicker"
#define REPEAT_CAL false

TFT_eSPI tft = TFT_eSPI();

// 32 UI colors (primary, secondary, accent, etc.)
const uint16_t uiColors[32] = {
  0x07E0, // 00FF00 -> magenta
  0x001F, // 0000FF -> yellow
  0xFFE0, // FFFF00 -> blue
  0xF81F, // FF00FF -> green
  0x07FF, // 00FFFF -> red
  0xF800, // FF0000 -> cyan
  0xFFFF, // FFFFFF -> black
  0x0000, // 000000 -> white
  0x8410, // Grey (128,128,128)
  0x4208, // Dark Grey (64,64,64)
  0xFD20, // Orange (255,165,0)
  0x07F0, // Light Green (0,255,128)
  0x780F, // Brown (120,0,120)
  0xC618, // Light Grey (192,192,192)
  0xAD55, // Silver (172,172,172)
  0x0410, // Teal (0,128,128)
  0x867F, // Sky Blue (135,206,235)
  0xFEA0, // Gold (255,215,0)
  0x7D7C, // Light Blue (173,216,230)
  0x7BE0, // Olive (128,128,0)
  0x8010, // Purple (128,0,128)
  0xF81F, // Pink (255,0,255)
  0x780F, // Violet (120,0,120)
  0x07FF, // Mint (0,255,255)
  0xFC10, // Salmon (250,128,114)
  0xFD34, // Peach (255,218,185)
  0x0010, // Navy (0,0,128)
  0x03E0, // Forest (0,128,0)
  0xFBE0, // Apricot (255,191,128)
  0x07E0, // Lime (0,255,0)
  0x07E0, // 00FF00 (repeat for demo)
  0xFFE0  // FFFF00 (repeat for demo)
};

const char* colorNames[32] = {
  "Magenta",      // 0x07E0, 00FF00
  "Yellow",       // 0x001F, 0000FF
  "Blue",         // 0xFFE0, FFFF00
  "Green",        // 0xF81F, FF00FF
  "Red",          // 0x07FF, 00FFFF
  "Cyan",         // 0xF800, FF0000
  "Black",        // 0xFFFF, FFFFFF
  "White",        // 0x0000, 000000
  "Grey",         // 0x8410, (128,128,128)
  "Dark Grey",    // 0x4208, (64,64,64)
  "#FF7E00",      // 0xFD20
  "#40FF80",      // 0x07F0
  "#900F90",      // 0x780F
  "#C618C6",      // 0xC618
  "#AD55AD",      // 0xAD55
  "#008080",      // 0x0410
  "#86BFFF",      // 0x867F
  "#FFD700",      // 0xFEA0
  "#ADD8E6",      // 0x7D7C
  "#808000",      // 0x7BE0
  "#800080",      // 0x8010
  "#FF00FF",      // 0xF81F
  "#900F90",      // 0x780F
  "#00FFFF",      // 0x07FF
  "#FA8072",      // 0xFC10
  "#FFDAB9",      // 0xFD34
  "#000080",      // 0x0010
  "#008000",      // 0x03E0
  "#FFBF80",      // 0xFBE0
  "#00FF00",      // 0x07E0
  "#00FF00",      // 0x07E0 (repeat)
  "#FFFF00"       // 0xFFE0 (repeat)
};

uint8_t selectedColorIdx = 0;

void touch_calibrate() {
  uint16_t calData[5];
  bool calOK = false;
  if (SPIFFS.exists(CALIBRATION_FILE) && !REPEAT_CAL) {
    fs::File f = SPIFFS.open(CALIBRATION_FILE, "r");
    if (f && f.readBytes((char*)calData, 14) == 14) calOK = true;
    f.close();
  }
  if (calOK) {
    tft.setTouch(calData);
  } else {
    tft.fillScreen(TFT_BLACK);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.setTextFont(2);
    tft.setCursor(20, 20);
    tft.println("Touch corners");
    tft.calibrateTouch(calData, TFT_MAGENTA, TFT_BLACK, 15);
    fs::File f = SPIFFS.open(CALIBRATION_FILE, "w");
    if (f) {
      f.write((const unsigned char*)calData, 14);
      f.close();
    }
  }
}

String colorToHex(uint16_t color) {
  // Convert 565 to 24-bit hex string
  uint8_t r = ((color >> 11) & 0x1F) * 255 / 31;
  uint8_t g = ((color >> 5) & 0x3F) * 255 / 63;
  uint8_t b = (color & 0x1F) * 255 / 31;
  char buf[8];
  sprintf(buf, "#%02X%02X%02X", r, g, b);
  return String(buf);
}

void drawColorGrid() {
  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextFont(2);
  tft.drawString("Color Picker", 120, 10);

  int cols = 4;
  int rows = 8;
  int cellW = 60;
  int cellH = 30;
  int x0 = 0;
  int y0 = 30;

  for (int i = 0; i < 32; ++i) {
    int row = i / cols;
    int col = i % cols;
    int x = x0 + col * cellW;
    int y = y0 + row * cellH;
    tft.fillRect(x + 2, y + 2, cellW - 4, cellH - 4, uiColors[i]);
    if (i == selectedColorIdx) {
      tft.drawRect(x, y, cellW, cellH, TFT_WHITE);
      tft.drawRect(x+1, y+1, cellW-2, cellH-2, TFT_WHITE);
    }
  }

  // Draw color name and hex
  tft.setTextDatum(TC_DATUM);
  tft.setTextFont(2);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.fillRect(0, 260, 240, 60, TFT_BLACK); // Move up the info area
  tft.drawString(colorNames[selectedColorIdx], 120, 270);
  tft.setTextFont(4);
  tft.setTextColor(uiColors[selectedColorIdx], TFT_BLACK);
  tft.drawString(colorToHex(uiColors[selectedColorIdx]), 120, 295);

  // Render sample UI component
  tft.fillRoundRect(60, 210, 120, 40, 10, uiColors[selectedColorIdx]);
  tft.setTextColor(TFT_BLACK, uiColors[selectedColorIdx]);
  tft.setTextFont(2);
  tft.drawString("Sample", 120, 230);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  if (!SPIFFS.begin()) {
    SPIFFS.format();
    SPIFFS.begin();
  }
  tft.init();
  tft.setRotation(2); // Portrait
  touch_calibrate();
  drawColorGrid();
}

void loop() {
  uint16_t x, y;
  if (tft.getTouch(&x, &y)) {
    int cols = 4;
    int rows = 8;
    int cellW = 60;
    int cellH = 30;
    int x0 = 0;
    int y0 = 30;
    for (int i = 0; i < 32; ++i) {
      int row = i / cols;
      int col = i % cols;
      int cx = x0 + col * cellW;
      int cy = y0 + row * cellH;
      if (x >= cx && x < cx + cellW && y >= cy && y < cy + cellH) {
        if (selectedColorIdx != i) {
          selectedColorIdx = i;
          drawColorGrid();
        }
        break;
      }
    }
    delay(200); // Debounce
  }
}