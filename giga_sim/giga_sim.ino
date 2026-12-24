// MAX7219 32x8 dot-matrix simulator for Arduino GIGA R1 WiFi + GIGA Display Shield.
//
// C++ port of main.py / matrix.py (JBF 2025 Neo Kobe sign). The 4 cascaded
// 8x8 MAX7219 modules become a 32x8 grid of LED "dots" on the 800x480 LCD.
//
// Libraries (Library Manager):
//   - Arduino_GigaDisplay_GFX  (pulls in Adafruit GFX Library)
// Board: Arduino GIGA R1 (Mbed OS Giga core). Display shield attached.

#include "Arduino_GigaDisplay_GFX.h"
#include <Adafruit_GFX.h>
#include <math.h>
#include "glyphs.h"
#include "bricky.h"
#include "glico.h"
#include "godzilla.h"
#include "gundam.h"
#include "jbf_2015.h"
#include "jbf_2016.h"
#include "jbf_2017.h"
#include "jbf_2018.h"
#include "jbf_2019.h"
#include "jbf_2022.h"
#include "jbf_2023.h"
#include "jbf_2024.h"

// ---------------------------------------------------------------- config
static const int COLS = 32;           // 4 modules x 8
static const int ROWS = 8;
static const int CELL = 25;           // px pitch: 32*25 = 800 = screen width
static const int DOT_R = 10;          // dot radius
static const int X0 = 0;
static const int Y0 = (480 - ROWS * CELL) / 2;

static const uint16_t COL_BG  = 0x0000;
static const uint16_t COL_OFF = 0x1800;   // dim red: unlit LED
static const uint16_t COL_ON  = 0xF800;   // lit LED
static const uint16_t COL_YELLOW = 0xFFE0;  // pacman
static const uint16_t COL_WHITE  = 0xFFFF;  // pacman's dots
static const uint16_t COL_BLUE   = 0x355D;  // space invader (#34a8eb)
static const uint16_t COL_PURPLE_BLUE = 0x50B3; // #52169C  invader wiggle: purple with a touch of magenta, a tad darker than COL_BLUE_DARK
static const uint16_t COL_BLUE_DARK  = 0x119A;  // #1030D0  invaders scroll-through, 1st
static const uint16_t COL_BLUE_LIGHT = 0x8EDF;  // #8FD8FF  invaders scroll-through, 3rd
static const uint16_t COL_GREEN  = 0x07E0;  // godzilla
static const uint16_t COL_PLATE  = 0x07FF;  // godzilla's dorsal plate tips (cyan)
static const uint16_t COL_ORANGE = 0xFC60;  // godzilla's flames (#FF8C00)

static const int PACMAN_FRAME_MS  = 60;
static const int INVADER_FRAME_MS = 180;

enum { UP = 1, DOWN = -1 };           // UP = shift right, DOWN = shift left

// ---------------------------------------------------------------- display
GigaDisplay_GFX lcd;
GFXcanvas1 fb(COLS, ROWS);            // the "MAX7219 buffer"
GFXcanvas1 dotMask(COLS, ROWS);       // lit pixels that should render white
GFXcanvas1 fireMask(COLS, ROWS);      // lit pixels that should render red (fire)
static uint16_t tint[ROWS][COLS];      // per-pixel colour override (0 = none)
static uint16_t shown[ROWS][COLS];    // colour currently on the LCD
static uint16_t sceneColor = COL_ON;  // colour of lit pixels (non-dot)

static void drawDot(int x, int y, uint16_t color) {
  lcd.fillCircle(X0 + x * CELL + CELL / 2, Y0 + y * CELL + CELL / 2, DOT_R,
                 color);
}

// show(): push only changed dots to the LCD
static void show() {
  lcd.startBuffering();             // one LCD refresh per frame, not per dot
  for (int y = 0; y < ROWS; y++)
    for (int x = 0; x < COLS; x++) {
      uint16_t c = COL_OFF;
      if (fb.getPixel(x, y))
        c = tint[y][x]              ? tint[y][x]
          : dotMask.getPixel(x, y)  ? COL_WHITE
          : fireMask.getPixel(x, y) ? COL_ON
                                    : sceneColor;
      if (c != shown[y][x]) {
        shown[y][x] = c;
        drawDot(x, y, c);
      }
    }
  lcd.endBuffering();
}

static void fillAll(int v) { fb.fillScreen(v); dotMask.fillScreen(0); fireMask.fillScreen(0);
                                memset(tint, 0, sizeof(tint)); }
static void pix(int x, int y, int v) { fb.drawPixel(x, y, v); }  // clipped

// framebuf.scroll(+-1,0) with the vacated column cleared
static void scrollPx(int dir) {
  if (dir == UP) {
    for (int x = COLS - 1; x > 0; x--)
      for (int y = 0; y < ROWS; y++) {
        pix(x, y, fb.getPixel(x - 1, y));
        tint[y][x] = tint[y][x - 1];
      }
    for (int y = 0; y < ROWS; y++) { pix(0, y, 0); tint[y][0] = 0; }
  } else {
    for (int x = 0; x < COLS - 1; x++)
      for (int y = 0; y < ROWS; y++) {
        pix(x, y, fb.getPixel(x + 1, y));
        tint[y][x] = tint[y][x + 1];
      }
    for (int y = 0; y < ROWS; y++) { pix(COLS - 1, y, 0); tint[y][COLS - 1] = 0; }
  }
}

// 8x8 text, 8 px pitch like framebuf.text (GFX 5x7 font, centred in cell)
static void text(const char *s, int x, int y) {
  for (int i = 0; s[i]; i++) fb.drawChar(x + 8 * i + 1, y, s[i], 1, 1, 1);
}

// Sprite: byte c is a column at local x = 7 - c; bit y (lsbTop) or 7-y.
static void blit(const uint8_t *cols, bool lsbTop, int x0) {
  for (int c = 0; c < 8; c++)
    for (int y = 0; y < 8; y++) {
      int bit = lsbTop ? y : 7 - y;
      pix(x0 + 7 - c, y, (cols[c] >> bit) & 1);
      dotMask.drawPixel(x0 + 7 - c, y, 0);   // sprite overrides dot colour
    }
}

// ---------------------------------------------------------------- matrix.py
static void clearDisplay() {
  fillAll(0);
  show();
  delay(500);
}

// color != 0 tints this glyph's lit dots (the tint scrolls with them)
static void renderKana(const uint8_t *k, uint16_t color = 0) {
  // glyph slides in from the left edge into x = 0..7
  for (int r = 0; r < 8; r++) {
    for (int c = 0; c < 8; c++) {
      int x = r - c;
      if (x < 0) continue;
      for (int y = 0; y < 8; y++) {
        int on = (k[c] >> y) & 1;
        pix(x, y, on);
        if (color) tint[y][x] = on ? color : 0;
      }
    }
    show();
    delay(20);
  }
}

static void matrixScroll(int dir, int count = 1) {
  for (int n = 0; n < count; n++)
    for (int i = 0; i < 8; i++) {
      scrollPx(dir);
      show();
      delay(100);
    }
}

static void textScroll(const char *s) {
  int column = strlen(s) * 8;
  clearDisplay();
  for (int x = COLS; x > -column; x--) {
    fillAll(0);
    text(s, x, 0);
    show();
    delay(100);
  }
}

static void textBlink(const char *s, int times) {
  for (int n = 0; n < times; n++) {
    text(s, 0, 0);
    show();
    delay(300);
    clearDisplay();
    delay(100);
  }
}

static void pacman() {
  clearDisplay();
  const int dots[4] = {3, 11, 19, 27};
  uint32_t deadline = millis();
  sceneColor = COL_YELLOW;
  for (int head = 0; head < 40; head++) {
    fillAll(0);
    for (int d = 0; d < 4; d++)
      if (head < dots[d] + 2) {
        fb.fillRect(dots[d], 3, 2, 2, 1);
        dotMask.fillRect(dots[d], 3, 2, 2, 1);
      }
    blit(PACMAN[head % PACMAN_FRAMES], false, head - 7);
    show();
    deadline += PACMAN_FRAME_MS;
    int32_t wait = (int32_t)(deadline - millis());
    if (wait > 0) delay(wait);
  }
  sceneColor = COL_ON;
}

// Full-screen photos: break the dot-matrix model on purpose. Images are stored
// at 320x240 (flash is tight) and drawn 2x, nearest-neighbour, centred.
static const int LINE_MAX_W = 360;       // widest source image (glico.h)
static uint16_t lineBuf[2 * 2 * LINE_MAX_W];   // two output rows
static_assert(GLICO_W <= LINE_MAX_W && BRICKY_W <= LINE_MAX_W && JBF_2015_W <= LINE_MAX_W &&
              JBF_2016_W <= LINE_MAX_W, "lineBuf too small for an image");

// x0,y0 = screen position of the image's top-left corner (may be negative or
// off-screen: only the visible part is drawn).
static void drawImage2x(const uint16_t *img, int w, int h, int x0, int y0) {
  int sx0 = x0 < 0 ? (-x0) / 2 : 0;                  // first visible source column
  int sx1 = min(w, (800 - x0 + 1) / 2);              // one past the last
  int vw = sx1 - sx0;
  if (vw <= 0) return;
  for (int y = 0; y < h; y++) {
    if (y0 + 2 * y + 2 <= 0 || y0 + 2 * y >= 480) continue;   // row off-screen
    for (int x = 0; x < vw; x++) {
      uint16_t c = img[y * w + sx0 + x];
      lineBuf[2 * x] = lineBuf[2 * x + 1] = c;
      lineBuf[2 * vw + 2 * x] = lineBuf[2 * vw + 2 * x + 1] = c;
    }
    lcd.drawRGBBitmap(x0 + 2 * sx0, y0 + 2 * y, lineBuf, 2 * vw, 2);
  }
}

// repaint the LED grid (all dots off) so the matrix scenes carry on
static void restoreGrid() {
  lcd.startBuffering();
  lcd.fillScreen(COL_BG);
  fillAll(0);
  for (int y = 0; y < ROWS; y++)
    for (int x = 0; x < COLS; x++) {
      shown[y][x] = COL_OFF;
      drawDot(x, y, COL_OFF);
    }
  lcd.endBuffering();
}

// Compose the whole picture in the GFX buffer, then refresh the LCD once.
// (Without startBuffering every row triggers a full-screen refresh, which is
// what made the image "paint" in from the top.)
static void showImage(const uint16_t *img, int w, int h, int ms) {
  lcd.startBuffering();
  lcd.fillScreen(COL_BG);
  drawImage2x(img, w, h, (800 - 2 * w) / 2, (480 - 2 * h) / 2);
  lcd.endBuffering();
  delay(ms);
}

// The image slides in from the left edge, bottom of the picture first. These
// images are stored rotated 90 deg CW, so the picture's bottom (e.g. the OBEY
// banner) is on the left; sliding right = scrolling up the picture.
static void slideInImage(const uint16_t *img, int w, int h, int ms) {
  const int steps = 24, xEnd = (800 - 2 * w) / 2, xStart = -2 * w;
  for (int i = 1; i <= steps; i++) {
    float t = (float)i / steps;
    t = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);   // ease-out
    lcd.startBuffering();
    lcd.fillScreen(COL_BG);
    drawImage2x(img, w, h, xStart + (int)((xEnd - xStart) * t), (480 - 2 * h) / 2);
    lcd.endBuffering();
  }
  delay(ms);
}

// Glico picture (rotated 90 deg CW): slides in from the left edge to centre,
// holds, then keeps going off the right edge -- the same direction Bricky
// slides. Ends with the LED grid repainted.
static void glico(int holdMs = 2000) {
  const int steps = 20;
  const int xMid = (800 - 2 * GLICO_W) / 2, xIn = -2 * GLICO_W, xOut = 800;
  const int y0 = (480 - 2 * GLICO_H) / 2;
  for (int i = 1; i <= steps; i++) {                 // in: ease-out
    float t = (float)i / steps;
    t = 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
    lcd.startBuffering();
    lcd.fillScreen(COL_BG);
    drawImage2x(GLICO, GLICO_W, GLICO_H, xIn + (int)((xMid - xIn) * t), y0);
    lcd.endBuffering();
  }
  delay(holdMs);
  for (int i = 1; i <= steps; i++) {                 // out: ease-in
    float t = (float)i / steps;
    t = t * t * t;
    lcd.startBuffering();
    lcd.fillScreen(COL_BG);
    drawImage2x(GLICO, GLICO_W, GLICO_H, xMid + (int)((xOut - xMid) * t), y0);
    lcd.endBuffering();
  }
  restoreGrid();
}

// Gundam head cutscene; frames (palette indices) come from gundam.h
static void gundam() {
  clearDisplay();
  uint32_t deadline = millis();
  for (int f = 0; f < GUNDAM_N; f++) {
    fillAll(0);
    for (int y = 0; y < ROWS; y++)
      for (int x = 0; x < COLS; x++) {
        uint8_t v = GUNDAM[f][y][x];
        if (v) {
          pix(x, y, 1);
          tint[y][x] = GUNDAM_PAL[v];
        }
      }
    show();
    deadline += GUNDAM_FRAME_MS;
    int32_t wait = (int32_t)(deadline - millis());
    if (wait > 0) delay(wait);
  }
}

// Godzilla (green) breathing fire (red); frames come from godzilla.h
static void godzilla() {
  clearDisplay();
  sceneColor = COL_GREEN;
  uint32_t deadline = millis();
  for (int f = 0; f < GODZILLA_N; f++) {
    fillAll(0);
    int fx0 = COLS;                       // where the flames start (at the mouth)
    for (int x = 0; x < COLS; x++)
      if (GODZILLA_FIRE[f][x]) { fx0 = x; break; }
    for (int x = 0; x < COLS; x++)
      for (int y = 0; y < ROWS; y++) {
        if ((GODZILLA_BODY[f][x] >> y) & 1) pix(x, y, 1);
        if ((GODZILLA_PLATES[f][x] >> y) & 1) {
          pix(x, y, 1);
          tint[y][x] = y < 2 ? COL_PLATE : COL_BLUE;   // cyan tips, blue base
        }
        if ((GODZILLA_FIRE[f][x] >> y) & 1) {
          pix(x, y, 1);
          fireMask.drawPixel(x, y, 1);
          // hot yellow core at the mouth -> orange -> red tips; fringes cooler
          int heat = 3 - (x - fx0) / 4;                 // 3 yellow .. 0 red
          if (y != 4 && y != 5) heat--;
          if (((x + f) & 3) == 0) heat++;               // flicker
          if (!((GODZILLA_TEETH[f][x] >> y) & 1))
            tint[y][x] = heat >= 3 ? COL_YELLOW : heat >= 1 ? COL_ORANGE : COL_ON;
        }
        if ((GODZILLA_TEETH[f][x] >> y) & 1) {
          pix(x, y, 1);
          dotMask.drawPixel(x, y, 1);   // white teeth
        }
        if ((GODZILLA_EYE[f][x] >> y) & 1) {
          pix(x, y, 1);
          tint[y][x] = COL_ORANGE;      // glowing eye
        }
      }
    show();
    deadline += GODZILLA_FRAME_MS;
    int32_t wait = (int32_t)(deadline - millis());
    if (wait > 0) delay(wait);
  }
  sceneColor = COL_ON;
}

static void invader(int cycles = 4, int x = 12) {
  uint32_t deadline = millis();
  sceneColor = COL_PURPLE_BLUE;
  for (int c = 0; c < cycles; c++)
    for (int f = 0; f < INVADER_ANIM_FRAMES; f++) {
      fillAll(0);
      blit(INVADER_ANIM[f], true, x);
      show();
      deadline += INVADER_FRAME_MS;
      int32_t wait = (int32_t)(deadline - millis());
      if (wait > 0) delay(wait);
    }
}

// ---------------------------------------------------------------- main.py
void setup() {
  lcd.begin();
  lcd.setRotation(1);               // landscape 800x480
  lcd.startBuffering();
  lcd.fillScreen(COL_BG);
  for (int y = 0; y < ROWS; y++)
    for (int x = 0; x < COLS; x++) {
      shown[y][x] = COL_OFF;
      drawDot(x, y, COL_OFF);
    }
  lcd.endBuffering();
}

void loop() {
  fillAll(0);
  show();
  delay(500);

  // welcome to JBF in Japanese
  for (int i = 0; i < WELCOME_N; i++) {
    renderKana(WELCOME[i]);
    matrixScroll(UP);
  }
  matrixScroll(UP, 3);
  delay(300);

  pacman();
  delay(300);

  textScroll("Welcome to...");
  delay(300);

  clearDisplay();
  textBlink("JBF!", 5);
  delay(300);

  glico();
  delay(300);

  godzilla();
  delay(300);

  // space invader wiggle, then scroll through
  invader();                        // sets sceneColor = COL_PURPLE_BLUE
  // each invader a different blue: darkest first, then lighter
  const uint16_t invaderBlues[INVADERS_N] = {COL_BLUE_DARK, COL_BLUE, COL_BLUE_LIGHT};
  for (int i = 0; i < INVADERS_N; i++) {
    renderKana(INVADERS[i], invaderBlues[i % 3]);
    matrixScroll(UP);
  }
  matrixScroll(UP, 3);
  sceneColor = COL_ON;
  delay(300);

  textScroll("Obey Bricky!");
  delay(300);

  gundam();
  delay(300);

  clearDisplay();
  textBlink("obey", 3);
  delay(300);

  for (int i = 0; i < OBEY_EN_N; i++) {
    renderKana(OBEY_EN[i]);
    delay(300);
    matrixScroll(DOWN);
  }
  delay(300);

  slideInImage(BRICKY, BRICKY_W, BRICKY_H, 3500);
  restoreGrid();
  delay(300);

  for (int i = 0; i < OBEY_JP_N; i++) {
    renderKana(OBEY_JP[i]);
    matrixScroll(UP);
  }
  matrixScroll(UP, 3);
  delay(300);

  // year slideshow, 2 s each
  const struct { const uint16_t *img; int w, h; } years[] = {
    {JBF_2015, JBF_2015_W, JBF_2015_H}, {JBF_2016, JBF_2016_W, JBF_2016_H},
    {JBF_2017, JBF_2017_W, JBF_2017_H}, {JBF_2018, JBF_2018_W, JBF_2018_H},
    {JBF_2019, JBF_2019_W, JBF_2019_H}, {JBF_2022, JBF_2022_W, JBF_2022_H},
    {JBF_2023, JBF_2023_W, JBF_2023_H}, {JBF_2024, JBF_2024_W, JBF_2024_H},
  };
  for (auto &y : years) showImage(y.img, y.w, y.h, 2000);
  restoreGrid();
  delay(300);
}
