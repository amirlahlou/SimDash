/*
  SimDash for ESP32 DevKit V1 + bare 2.8" SPI TFT (ILI9341, XPT2046 touch)
  Receives telemetry from SimHub (Custom Serial Device) over USB
  and renders a race HUD at ~30 fps using a full-screen sprite.

  Library:  LovyanGFX (Arduino Library Manager)
  Board:    "ESP32 Dev Module"  (esp32 by Espressif core)
  Upload speed 921600.

  WIRING (screen -> ESP32)
    VCC   -> 3V3          GND  -> GND
    CS    -> D15          RESET-> 3V3
    DC    -> D2           SDI  -> D13
    SCK   -> D14          LED  -> D21
    SDO   -> not connected
  TOUCH
    T_CLK -> D25          T_CS -> D33
    T_DIN -> D32          T_DO -> VN (GPIO39)
    T_IRQ -> VP (GPIO36)
  OPTIONAL SHIFT LEDS (active low: 3V3 -> 220R -> LED -> pin)
    GREEN -> D16   RED -> D4   BLUE -> D17

  Packet format (one line, sent by SimHub):
  $speedKmh,gear,rpm,maxRpm,thr,brk,fuel,curMs,lastMs,bestMs,delta,pos,lap,water,tc,abs,pit\n
*/

#include <Arduino.h>
#include <LovyanGFX.hpp>

// ===================== USER CONFIG =====================
// Most JC2432S028 boards are ILI9341. If the screen stays white/garbled,
// comment PANEL_ILI9341 and uncomment PANEL_ST7789.
#define PANEL_ILI9341
// #define PANEL_ST7789

#define PANEL_INVERT   false   // flip to true if colors look inverted (negative)
#define SCREEN_ROT     1       // 1 or 3 = landscape (pick based on USB side)
#define USE_MPH        false   // true = show MPH instead of KM/H
#define SERIAL_BAUD    115200  // must match SimHub
#define USE_SHIFT_LEDS false   // true once you wire the optional LEDs

const float    SHIFT_START     = 0.75f;  // shift lights start at 75% of max RPM
const float    SHIFT_FLASH     = 0.96f;  // everything flashes at 96%
const uint32_t DATA_TIMEOUT_MS = 2000;   // no packets for 2s = waiting screen
// =======================================================

// ---------- Display + touch config for the CYD ----------
class LGFX : public lgfx::LGFX_Device {
#ifdef PANEL_ST7789
  lgfx::Panel_ST7789 _panel;
#else
  lgfx::Panel_ILI9341 _panel;
#endif
  lgfx::Bus_SPI       _bus;
  lgfx::Light_PWM     _light;
  lgfx::Touch_XPT2046 _touch;

public:
  LGFX() {
    { // LCD SPI bus (HSPI)
      auto cfg = _bus.config();
      cfg.spi_host   = SPI2_HOST;
      cfg.spi_mode   = 0;
      cfg.freq_write = 40000000;   // drop to 27000000 if image glitches (long wires)
      cfg.freq_read  = 16000000;
      cfg.spi_3wire  = false;
      cfg.use_lock   = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk = 14;
      cfg.pin_mosi = 13;
      cfg.pin_miso = -1;           // SDO not wired (GPIO12 can block uploads)
      cfg.pin_dc   = 2;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    { // Panel
      auto cfg = _panel.config();
      cfg.pin_cs   = 15;
      cfg.pin_rst  = -1;
      cfg.pin_busy = -1;
      cfg.panel_width  = 240;
      cfg.panel_height = 320;
      cfg.offset_x = 0;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.readable   = false;      // no MISO, so the panel is write-only
      cfg.invert     = PANEL_INVERT;
      cfg.rgb_order  = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      _panel.config(cfg);
    }
    { // Backlight
      auto cfg = _light.config();
      cfg.pin_bl      = 21;
      cfg.invert      = false;
      cfg.freq        = 44100;
      cfg.pwm_channel = 7;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
    { // Resistive touch, on its own SPI bus (VSPI)
      auto cfg = _touch.config();
      cfg.x_min = 300;  cfg.x_max = 3900;
      cfg.y_min = 200;  cfg.y_max = 3700;
      cfg.pin_int    = 36;
      cfg.bus_shared = false;
      cfg.offset_rotation = 0;
      cfg.spi_host = SPI3_HOST;
      cfg.freq     = 1000000;
      cfg.pin_sclk = 25;
      cfg.pin_mosi = 32;
      cfg.pin_miso = 39;
      cfg.pin_cs   = 33;
      _touch.config(cfg);
      _panel.setTouch(&_touch);
    }
    setPanel(&_panel);
  }
};

LGFX lcd;
LGFX_Sprite spr(&lcd);

// ---------- Colors (RGB888) ----------
static constexpr uint32_t C_BG     = 0x000000;
static constexpr uint32_t C_WHITE  = 0xFFFFFF;
static constexpr uint32_t C_GREY   = 0x808080;
static constexpr uint32_t C_DARK   = 0x202020;
static constexpr uint32_t C_GREEN  = 0x20E040;
static constexpr uint32_t C_YELLOW = 0xFFD000;
static constexpr uint32_t C_RED    = 0xFF2020;
static constexpr uint32_t C_BLUE   = 0x2060FF;
static constexpr uint32_t C_CYAN   = 0x00D0FF;

// ---------- Optional external shift LEDs (active LOW) ----------
#define LED_R 4
#define LED_G 16
#define LED_B 17

// ---------- Telemetry ----------
struct Telemetry {
  float    speedKmh = 0;
  char     gear[4]  = "N";
  int      rpm = 0, maxRpm = 8000;
  int      thr = 0, brk = 0;
  float    fuel = 0;
  uint32_t curMs = 0, lastMs = 0, bestMs = 0;
  float    delta = 0;
  int      pos = 0, lap = 0, water = 0, tc = 0, abs = 0;
  bool     pit = false;
};

Telemetry t;
uint32_t lastPacketMs = 0;
bool     demoMode = false;
uint8_t  page = 0;              // 0 = race page, 1 = minimal page
const uint8_t PAGE_COUNT = 2;

char   rxBuf[256];
size_t rxLen = 0;

// ---------- Parsing ----------
bool parseLine(char* line) {
  if (line[0] != '$') return false;
  char* f[20];
  int n = 0;
  char* p = line + 1;
  f[n++] = p;
  while (*p && n < 20) {
    if (*p == ',') { *p = 0; f[n++] = p + 1; }
    p++;
  }
  if (n < 17) return false;

  Telemetry x;
  x.speedKmh = atof(f[0]);
  if (f[1][0]) { strncpy(x.gear, f[1], 3); x.gear[3] = 0; }
  x.rpm    = atoi(f[2]);
  x.maxRpm = atoi(f[3]); if (x.maxRpm < 1000) x.maxRpm = 8000;
  x.thr    = constrain(atoi(f[4]), 0, 100);
  x.brk    = constrain(atoi(f[5]), 0, 100);
  x.fuel   = atof(f[6]);
  x.curMs  = strtoul(f[7], nullptr, 10);
  x.lastMs = strtoul(f[8], nullptr, 10);
  x.bestMs = strtoul(f[9], nullptr, 10);
  x.delta  = atof(f[10]);
  x.pos    = atoi(f[11]);
  x.lap    = atoi(f[12]);
  x.water  = atoi(f[13]);
  x.tc     = atoi(f[14]);
  x.abs    = atoi(f[15]);
  x.pit    = atoi(f[16]) != 0;
  t = x;
  return true;
}

void readSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') {
      rxBuf[rxLen] = 0;
      if (parseLine(rxBuf)) { lastPacketMs = millis(); demoMode = false; }
      rxLen = 0;
    } else if (c != '\r') {
      if (rxLen < sizeof(rxBuf) - 1) rxBuf[rxLen++] = c;
      else rxLen = 0; // overflow, resync on next line
    }
  }
}

// ---------- Demo data (tap the waiting screen to test the layout) ----------
void fakeData() {
  static float rpmF = 3000;
  static int g = 2;
  uint32_t now = millis();
  rpmF += 70;
  if (rpmF > 7950) { rpmF = 5200; g = (g < 6) ? g + 1 : 2; }
  t.maxRpm = 8000;
  t.rpm = (int)rpmF;
  snprintf(t.gear, sizeof(t.gear), "%d", g);
  t.speedKmh = g * 32 + (rpmF / 8000.0f) * 35;
  t.thr = 100; t.brk = (g == 2 && rpmF < 5600) ? 60 : 0;
  t.fuel = 32.4f;
  t.curMs = now % 95000; t.lastMs = 83456; t.bestMs = 82901;
  t.delta = sinf(now / 3000.0f) * 0.6f;
  t.pos = 3; t.lap = 5; t.water = 88; t.tc = 3; t.abs = 2;
  t.pit = false;
  lastPacketMs = now;
}

// ---------- Helpers ----------
void txt(const char* s, int x, int y, const lgfx::IFont* font, float size,
         uint32_t color, lgfx::textdatum_t datum) {
  spr.setFont(font);
  spr.setTextSize(size);
  spr.setTextColor(color);
  spr.setTextDatum(datum);
  spr.drawString(s, x, y);
}

void fmtLap(char* out, size_t n, uint32_t ms) {
  if (ms == 0) { snprintf(out, n, "-:--.---"); return; }
  snprintf(out, n, "%lu:%02lu.%03lu",
           (unsigned long)(ms / 60000),
           (unsigned long)((ms / 1000) % 60),
           (unsigned long)(ms % 1000));
}

float rpmRatio() { return t.maxRpm > 0 ? (float)t.rpm / t.maxRpm : 0; }
bool  isFlashing() { return rpmRatio() >= SHIFT_FLASH; }
bool  blinkOn()    { return (millis() / 80) % 2; }

int displaySpeed() {
  return (int)roundf(USE_MPH ? t.speedKmh * 0.621371f : t.speedKmh);
}

void setLed(bool r, bool g, bool b) {
  if (!USE_SHIFT_LEDS) return;
  digitalWrite(LED_R, !r);
  digitalWrite(LED_G, !g);
  digitalWrite(LED_B, !b);
}

void updateLed(bool live) {
  if (!live) { setLed(false, false, false); return; }
  float r = rpmRatio();
  if (r >= SHIFT_FLASH)      setLed(false, false, blinkOn());
  else if (r >= 0.90f)       setLed(true, false, false);
  else if (r >= SHIFT_START) setLed(false, true, false);
  else                       setLed(false, false, false);
}

// ---------- Widgets ----------
void drawShiftBar(int y, int h) {
  const int N = 12, GAP = 3;
  int w  = (320 - GAP * (N + 1)) / N;
  int x0 = (320 - (w * N + GAP * (N - 1))) / 2;
  float r = rpmRatio();
  int lit = 0;
  if (r > SHIFT_START)
    lit = (int)ceilf((r - SHIFT_START) / (SHIFT_FLASH - SHIFT_START) * N);
  lit = constrain(lit, 0, N);
  bool flash = isFlashing();

  for (int i = 0; i < N; i++) {
    int x = x0 + i * (w + GAP);
    uint32_t c = C_DARK;
    if (flash)        c = blinkOn() ? C_BLUE : C_DARK;
    else if (i < lit) c = (i < 4) ? C_GREEN : (i < 8 ? C_YELLOW : C_RED);
    spr.fillRoundRect(x, y, w, h, 3, c);
  }
}

void drawGearBox(int x, int y, int w, int h, float size) {
  bool flash = isFlashing();
  if (t.pit) {
    spr.fillRoundRect(x, y, w, h, 10, C_BLUE);
  } else if (flash && blinkOn()) {
    spr.fillRoundRect(x, y, w, h, 10, C_RED);
  } else {
    spr.drawRoundRect(x, y, w, h, 10, C_WHITE);
    spr.drawRoundRect(x + 1, y + 1, w - 2, h - 2, 9, C_WHITE);
  }
  txt(t.gear, x + w / 2, y + h / 2 - 2, &fonts::FreeSansBold24pt7b, size,
      C_WHITE, textdatum_t::middle_center);
  if (t.pit)
    txt("PIT", x + w / 2, y + h - 12, &fonts::Font2, 1, C_WHITE,
        textdatum_t::middle_center);
}

void drawBar(int x, int y, int w, int h, int pct, uint32_t color) {
  spr.drawRect(x, y, w, h, C_GREY);
  int fw = (w - 4) * pct / 100;
  if (fw > 0) spr.fillRect(x + 2, y + 2, fw, h - 4, color);
}

void drawCell(int x, int w, int y, const char* label, const char* value) {
  txt(label, x + 4, y, &fonts::Font2, 1, C_GREY, textdatum_t::middle_left);
  txt(value, x + w - 4, y, &fonts::FreeSansBold9pt7b, 1, C_WHITE,
      textdatum_t::middle_right);
}

// ---------- Pages ----------
void drawRacePage() {
  char buf[24];
  drawShiftBar(3, 20);

  // Left: speed + rpm
  snprintf(buf, sizeof(buf), "%d", displaySpeed());
  txt(buf, 54, 76, &fonts::Font7, 1, C_WHITE, textdatum_t::middle_center);
  txt(USE_MPH ? "MPH" : "KM/H", 54, 112, &fonts::Font2, 1, C_GREY,
      textdatum_t::middle_center);
  snprintf(buf, sizeof(buf), "%d RPM", t.rpm);
  txt(buf, 54, 136, &fonts::Font2, 1, C_CYAN, textdatum_t::middle_center);

  // Center: gear
  drawGearBox(108, 30, 104, 116, 2.0f);

  // Right: delta, position, current lap
  txt("DELTA", 268, 40, &fonts::Font2, 1, C_GREY, textdatum_t::middle_center);
  float d = constrain(t.delta, -99.99f, 99.99f);
  snprintf(buf, sizeof(buf), "%+.2f", d);
  txt(buf, 268, 66, &fonts::Font4, 1, d <= 0 ? C_GREEN : C_RED,
      textdatum_t::middle_center);
  snprintf(buf, sizeof(buf), "P%d  L%d", t.pos, t.lap);
  txt(buf, 268, 104, &fonts::Font4, 1, C_WHITE, textdatum_t::middle_center);
  fmtLap(buf, sizeof(buf), t.curMs);
  txt(buf, 268, 134, &fonts::Font2, 1, C_YELLOW, textdatum_t::middle_center);

  spr.drawFastHLine(0, 151, 320, C_DARK);

  // Row 1: last / best
  txt("LAST", 4, 166, &fonts::Font2, 1, C_GREY, textdatum_t::middle_left);
  fmtLap(buf, sizeof(buf), t.lastMs);
  txt(buf, 156, 166, &fonts::Font4, 1, C_WHITE, textdatum_t::middle_right);
  txt("BEST", 166, 166, &fonts::Font2, 1, C_GREY, textdatum_t::middle_left);
  fmtLap(buf, sizeof(buf), t.bestMs);
  txt(buf, 316, 166, &fonts::Font4, 1, C_GREEN, textdatum_t::middle_right);

  // Row 2: throttle / brake
  txt("THR", 4, 194, &fonts::Font2, 1, C_GREY, textdatum_t::middle_left);
  drawBar(36, 187, 120, 14, t.thr, C_GREEN);
  txt("BRK", 166, 194, &fonts::Font2, 1, C_GREY, textdatum_t::middle_left);
  drawBar(196, 187, 120, 14, t.brk, C_RED);

  // Row 3: fuel / tc / abs / water
  int y = 224;
  snprintf(buf, sizeof(buf), "%.1f", t.fuel);  drawCell(0,   92, y, "FUEL", buf);
  snprintf(buf, sizeof(buf), "%d", t.tc);      drawCell(92,  68, y, "TC",   buf);
  snprintf(buf, sizeof(buf), "%d", t.abs);     drawCell(160, 68, y, "ABS",  buf);
  snprintf(buf, sizeof(buf), "%d", t.water);   drawCell(228, 92, y, "WTR",  buf);
}

void drawMinimalPage() {
  char buf[16];
  drawShiftBar(3, 26);
  drawGearBox(80, 36, 160, 150, 3.4f);
  snprintf(buf, sizeof(buf), "%d", displaySpeed());
  txt(buf, 160, 214, &fonts::Font7, 1, C_WHITE, textdatum_t::middle_center);
  txt(USE_MPH ? "MPH" : "KM/H", 316, 230, &fonts::Font2, 1, C_GREY,
      textdatum_t::bottom_right);
  float d = constrain(t.delta, -99.99f, 99.99f);
  snprintf(buf, sizeof(buf), "%+.2f", d);
  txt(buf, 4, 230, &fonts::Font4, 1, d <= 0 ? C_GREEN : C_RED,
      textdatum_t::bottom_left);
}

void drawWaitingPage() {
  spr.drawRoundRect(10, 10, 300, 220, 12, C_DARK);
  txt("SIMDASH", 160, 60, &fonts::FreeSansBold18pt7b, 1, C_WHITE,
      textdatum_t::middle_center);
  bool dot = (millis() / 500) % 2;
  txt("WAITING FOR SIMHUB", 160, 110, &fonts::Font4, 1, dot ? C_CYAN : C_GREY,
      textdatum_t::middle_center);
  char buf[32];
  snprintf(buf, sizeof(buf), "USB serial @ %d baud", SERIAL_BAUD);
  txt(buf, 160, 150, &fonts::Font2, 1, C_GREY, textdatum_t::middle_center);
  txt("Tap screen for demo mode", 160, 190, &fonts::Font2, 1, C_GREY,
      textdatum_t::middle_center);
}

// ---------- Touch ----------
bool tapped() {
  static uint32_t lastTap = 0;
  uint16_t tx, ty;
  if (lcd.getTouch(&tx, &ty) && millis() - lastTap > 400) {
    lastTap = millis();
    return true;
  }
  return false;
}

// ---------- Setup / loop ----------
void setup() {
  Serial.setRxBufferSize(2048);   // room for packets while a frame is pushed
  Serial.begin(SERIAL_BAUD);

  if (USE_SHIFT_LEDS) {
    pinMode(LED_R, OUTPUT); pinMode(LED_G, OUTPUT); pinMode(LED_B, OUTPUT);
    setLed(false, false, false);
  }

  lcd.init();
  lcd.setRotation(SCREEN_ROT);
  lcd.setBrightness(255);
  lcd.fillScreen(TFT_BLACK);

  // 8-bit full-screen sprite = 76.8 KB, fits without PSRAM
  spr.setColorDepth(8);
  if (!spr.createSprite(lcd.width(), lcd.height())) {
    lcd.setTextColor(TFT_RED);
    lcd.drawString("Sprite alloc failed", 10, 10);
    while (true) delay(1000);
  }
}

void loop() {
  readSerial();
  if (demoMode) fakeData();

  bool live = (millis() - lastPacketMs) < DATA_TIMEOUT_MS && lastPacketMs != 0;

  if (tapped()) {
    if (live) page = (page + 1) % PAGE_COUNT;   // tap = next page
    else      demoMode = true;                  // tap on waiting screen = demo
  }

  spr.fillScreen(C_BG);
  if (!live)          drawWaitingPage();
  else if (page == 0) drawRacePage();
  else                drawMinimalPage();
  spr.pushSprite(0, 0);

  updateLed(live);
  readSerial();
}
