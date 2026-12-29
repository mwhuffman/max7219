// MAX7219 dot-matrix simulator for the Arduino UNO Q's built-in 13x8 LED matrix.
//
// Port of ../main.py (+ matrix.py). The original drives four cascaded 8x8 MAX7219
// modules (32x8). The UNO Q matrix is 13 columns x 8 rows, so scenes that were laid
// out for 32 columns are re-fitted: the pacman track is shorter, the invader is
// centred, and text that doesn't fit is flashed one letter at a time.
//
// Runs on the UNO Q's STM32U585 (Zephyr core). Library: Arduino_LED_Matrix
// (bundled with the board package). Board: Arduino UNO Q.
//
// The matrix is monochrome but supports 8 brightness levels (3-bit grayscale),
// used here to dim pacman's dots and the sine wave.

#include <Arduino_LED_Matrix.h>
#include <math.h>
#include <string.h>
#include "glyphs.h"

// ---------------------------------------------------------------- config
static const int COLS = 13;
static const int ROWS = 8;

static const uint8_t B_ON  = 7;   // full brightness
static const uint8_t B_DIM = 2;   // dim (pacman's dots)
static const uint8_t B_MID = 4;   // medium (sine wave)

static const int PACMAN_FRAME_MS  = 60;
static const int INVADER_FRAME_MS = 180;
static const int TEXT_SCROLL_MS   = 70;
static const int SIN_FRAME_MS     = 20;

enum { UP = 1, DOWN = -1 };       // UP = shift right, DOWN = shift left

// ---------------------------------------------------------------- display
Arduino_LED_Matrix matrix;
static uint8_t fb[ROWS][COLS];    // the "MAX7219 buffer": brightness 0..7

static void show() {
  uint8_t frame[ROWS * COLS];     // row-major, 104 bytes
  for (int y = 0; y < ROWS; y++)
    for (int x = 0; x < COLS; x++) frame[y * COLS + x] = fb[y][x];
  matrix.draw(frame);
}

static void fillAll(uint8_t v) { memset(fb, v, sizeof(fb)); }
static void pix(int x, int y, uint8_t v) {         // clipped
  if (x >= 0 && x < COLS && y >= 0 && y < ROWS) fb[y][x] = v;
}

// framebuf.scroll(+-1,0) with the vacated column cleared
static void scrollPx(int dir) {
  if (dir == UP) {
    for (int y = 0; y < ROWS; y++) {
      for (int x = COLS - 1; x > 0; x--) fb[y][x] = fb[y][x - 1];
      fb[y][0] = 0;
    }
  } else {
    for (int y = 0; y < ROWS; y++) {
      for (int x = 0; x < COLS - 1; x++) fb[y][x] = fb[y][x + 1];
      fb[y][COLS - 1] = 0;
    }
  }
}

// Sprite: byte c is a column at local x = 7 - c; bit y (lsbTop) or 7-y.
static void blit(const uint8_t *cols, bool lsbTop, int x0) {
  for (int c = 0; c < 8; c++)
    for (int y = 0; y < 8; y++) {
      int bit = lsbTop ? y : 7 - y;
      if ((cols[c] >> bit) & 1) pix(x0 + 7 - c, y, B_ON);
    }
}

// ---------------------------------------------------------------- text
// 5x7 font (column bytes, bit 0 = top row), only the characters the show uses.
struct Glyph { char ch; uint8_t col[5]; };
static const Glyph FONT[] = {
  {' ', {0x00, 0x00, 0x00, 0x00, 0x00}},
  {'!', {0x00, 0x00, 0x5F, 0x00, 0x00}},
  {'.', {0x00, 0x60, 0x60, 0x00, 0x00}},
  {'B', {0x7F, 0x49, 0x49, 0x49, 0x36}},
  {'F', {0x7F, 0x09, 0x09, 0x09, 0x01}},
  {'J', {0x20, 0x40, 0x41, 0x3F, 0x01}},
  {'O', {0x3E, 0x41, 0x41, 0x41, 0x3E}},
  {'W', {0x3F, 0x40, 0x38, 0x40, 0x3F}},
  {'b', {0x7F, 0x48, 0x44, 0x44, 0x38}},
  {'c', {0x38, 0x44, 0x44, 0x44, 0x20}},
  {'e', {0x38, 0x54, 0x54, 0x54, 0x18}},
  {'i', {0x00, 0x44, 0x7D, 0x40, 0x00}},
  {'k', {0x7F, 0x10, 0x28, 0x44, 0x00}},
  {'l', {0x00, 0x41, 0x7F, 0x40, 0x00}},
  {'m', {0x7C, 0x04, 0x18, 0x04, 0x78}},
  {'o', {0x38, 0x44, 0x44, 0x44, 0x38}},
  {'r', {0x7C, 0x08, 0x04, 0x04, 0x08}},
  {'t', {0x04, 0x3F, 0x44, 0x40, 0x20}},
  {'y', {0x0C, 0x50, 0x50, 0x50, 0x3C}},
};
static const int CHAR_PITCH = 6;    // 5 px glyph + 1 px gap

static const uint8_t *fontCols(char ch) {
  for (const Glyph &g : FONT)
    if (g.ch == ch) return g.col;
  return FONT[0].col;               // unknown -> blank
}

static void drawChar(char ch, int x, int y) {
  const uint8_t *c = fontCols(ch);
  for (int i = 0; i < 5; i++)
    for (int j = 0; j < 7; j++)
      if ((c[i] >> j) & 1) pix(x + i, y + j, B_ON);
}

static void text(const char *s, int x, int y) {
  for (int i = 0; s[i]; i++) drawChar(s[i], x + CHAR_PITCH * i, y);
}

// ---------------------------------------------------------------- matrix.py
static void clearDisplay() {
  fillAll(0);
  show();
  delay(500);
}

static void renderKana(const uint8_t *k) {
  // glyph slides in from the left edge into x = 0..7
  for (int r = 0; r < 8; r++) {
    for (int c = 0; c < 8; c++) {
      int x = r - c;
      if (x < 0) continue;
      for (int y = 0; y < 8; y++) pix(x, y, ((k[c] >> y) & 1) ? B_ON : 0);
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
  int column = strlen(s) * CHAR_PITCH;
  clearDisplay();
  for (int x = COLS; x > -column; x--) {
    fillAll(0);
    text(s, x, 0);
    show();
    delay(TEXT_SCROLL_MS);
  }
}

// The word is wider than 13 columns, so each blink flashes it letter by letter,
// centred on the matrix.
static void textBlink(const char *s, int times) {
  for (int n = 0; n < times; n++) {
    for (int i = 0; s[i]; i++) {
      fillAll(0);
      drawChar(s[i], (COLS - 5) / 2, 0);
      show();
      delay(200);
      fillAll(0);
      show();
      delay(60);
    }
    delay(100);
  }
}

static void pacman() {
  clearDisplay();
  const int dots[2] = {3, 8};
  uint32_t deadline = millis();
  for (int head = 0; head < COLS + 8; head++) {
    fillAll(0);
    for (int d = 0; d < 2; d++)
      if (head < dots[d] + 2)
        for (int dy = 3; dy < 5; dy++)
          for (int dx = 0; dx < 2; dx++) pix(dots[d] + dx, dy, B_DIM);
    blit(PACMAN[head % PACMAN_FRAMES], false, head - 7);
    show();
    deadline += PACMAN_FRAME_MS;
    int32_t wait = (int32_t)(deadline - millis());
    if (wait > 0) delay(wait);
  }
}

// draw_sin(display, amplitude=4, freq=9*360, phase, yoffset=4)
static void drawSin(int amplitude, int freq, int phase, int yoffset) {
  for (int i = 0; i < freq; i++) {
    int y = (int)(sin((i + phase) * 0.017453) * amplitude + yoffset);
    int x = (int)((84.0 / freq) * i);
    if (x >= COLS) break;           // original breaks at x > 32; the rest is off-screen
    pix(x, y, B_MID);
  }
}

static void sinWave() {
  for (int i = 0; i < 180; i++) {
    fillAll(0);
    drawSin(4, 9 * 360, i, 4);
    show();
    delay(SIN_FRAME_MS);
  }
}

static void invader(int cycles = 4) {
  const int x = (COLS - 8) / 2;     // centred (original: x=12 on 32 columns)
  uint32_t deadline = millis();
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

// Show each 8x8 glyph, scrolling the previous one off. One extra 8 px scroll at the
// end flushes the last glyph clear of the 13 columns.
static void kanaRun(const uint8_t (*glyphs)[8], int n, int dir) {
  for (int i = 0; i < n; i++) {
    renderKana(glyphs[i]);
    matrixScroll(dir);
  }
  matrixScroll(dir);
  delay(300);
}

// ---------------------------------------------------------------- main.py
void setup() {
  matrix.begin();
  matrix.setGrayscaleBits(3);       // 8 brightness levels, 0..7
  fillAll(0);
  show();
}

void loop() {
  fillAll(0);
  show();
  delay(500);

  // welcome to JBF in Japanese
  kanaRun(WELCOME, WELCOME_N, UP);

  pacman();
  delay(300);

  textScroll("Welcome to...");
  delay(300);

  clearDisplay();
  textBlink("JBF!", 5);
  delay(300);

  sinWave();
  matrixScroll(DOWN, 2);            // let the wave slide off
  delay(300);

  // space invader wiggle, then scroll through
  invader();
  kanaRun(INVADERS, INVADERS_N, UP);

  textScroll("Obey Bricky!");
  delay(300);

  clearDisplay();
  textBlink("obey", 3);
  delay(300);

  // obey in English: each glyph holds, then scrolls off left
  for (int i = 0; i < OBEY_EN_N; i++) {
    renderKana(OBEY_EN[i]);
    delay(300);
    matrixScroll(DOWN);
  }
  delay(300);

  // obey in Japanese
  kanaRun(OBEY_JP, OBEY_JP_N, UP);
}
