#pragma once

// Moves a climber around the painted background and draws the bars.
// Poses are swapped on a timer. That looks a little stiff until more
// frames are added. See "Adding frames" in the README.

#include <math.h>
#include <M5Unified.h>
#include "characters.h"
#include "day.h"
#include "generated/ui_art.h"
#include "generated/select_art.h"
#include "generated/press_start_2p.h"

const int kScreenW = 320;
const int kScreenH = 240;
const int kSceneTop = 20;
const int kButtonY = 200;
const int kTickMs = 125;
const uint32_t kClimbMs = 14 * kTickMs;
const uint32_t kCheerMs = 18 * kTickMs;
const uint32_t kTryMs = 500;

const int kActIdle = 0;
const int kActTry = 1;
const int kActClimb = 2;
const int kActCheer = 3;
const int kActRest = 4;
const int kActBoost = 5;

const int kOverlayNone = 0;
const int kOverlayLog = 1;
const int kOverlaySummary = 2;
const int kOverlayClock = 3;

// One panel size for the log, the summary, and the clock. The rows are
// tall enough to tap. play.h and the sketch both use these numbers.
const int kPanelX = 16;
const int kPanelY = 20;
const int kPanelW = 288;
const int kPanelH = 180;
// Space above the list. "Log" is drawn at 2x, and the g drops to 16px,
// so the first row starts low enough to leave 6px under that ink.
const int kLogTitleH = 21;
// Eight rows share the room under the title. 17px keeps them even and
// leaves Done at least 3px above the panel border.
const int kLogRowH = 17;
const int kLogRows = 8;
// Set-clock screen. Six fields in two columns, each with a 40px - and +.
// Left column is the date (month, day, year). Right column is the time
// (hour, minute, AM/PM). SAVE sits under them.
// Control ids: 1..6 are minus, 7..12 are plus, kClockSave is the save button.
// Field numbers stay 0 hour, 1 minute, 2 AM/PM, 3 month, 4 day, 5 year.
const int kClockRows = 3;
const int kClockBtn = 40;
const int kClockGap = 8;
const int kClockColW = 130;
const int kClockSave = 13;
const int kClockCancel = 14;

const char *kMonthNames[] = {
  "JAN", "FEB", "MAR", "APR", "MAY", "JUN",
  "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"
};

int gAct = kActIdle;
uint32_t gActStart = 0;

const uint16_t kInk = rgb565(24, 28, 38);
const uint16_t kPaper = rgb565(236, 236, 226);
const uint16_t kName = rgb565(255, 214, 120);
const uint16_t kTrack = rgb565(60, 64, 78);
const uint16_t kButton = rgb565(44, 50, 66);
const uint16_t kAttempt = rgb565(90, 150, 230);
const uint16_t kSend = rgb565(90, 200, 120);

// Art arrays and kClear are native RGB565 from rgb565() in anim.h.
// LGFXBase::create_pc(const uint16_t*) calls create_pc(data, _swapBytes).
// _swapBytes defaults to false, and that overload reads the pointer as
// swap565_t. A 16-bit sprite buffer is rgb565_2Byte, so a swap565_t source
// is copied with no getSwap16 and the bytes land backwards (red becomes blue).
// setSwapBytes(true) makes create_pc select rgb565_t. color_convert<swap565_t,
// rgb565_t> is getSwap16, the same swap drawPixel already applies to rgb565()
// fills, text, and the rock-border tiles, so those stay as they are.
// Sprites pass kClear through create_pc_tr(const uint16_t*, const uint16_t&,
// true), which getSwap16s the key, then create_pc_rawtr getSwap16s it back,
// so 0xF81F still matches magenta. The GFXfont blit never reads _swapBytes.
void useNativeRgb565(M5Canvas &canvas) {
  canvas.setSwapBytes(true);
}

void blitSprite(M5Canvas &canvas, const uint16_t *pixels, int x, int y, bool flip) {
  if (!flip && x >= 0 && y >= 0 && x + kSpriteW <= kScreenW && y + kSpriteH <= kScreenH) {
    canvas.pushImage(x, y, kSpriteW, kSpriteH, pixels, kClear);
    return;
  }
  canvas.startWrite();
  for (int row = 0; row < kSpriteH; row++) {
    int dy = y + row;
    if ((unsigned)dy >= (unsigned)kScreenH) {
      continue;
    }
    for (int col = 0; col < kSpriteW; col++) {
      uint16_t color = pixels[row * kSpriteW + col];
      if (color == kClear) {
        continue;
      }
      int dx = x + (flip ? (kSpriteW - 1 - col) : col);
      if ((unsigned)dx >= (unsigned)kScreenW) {
        continue;
      }
      canvas.drawPixel(dx, dy, color);
    }
  }
  canvas.endWrite();
}

void placeSprite(M5Canvas &canvas, const ArtFrame &frame, int centerX, int anchorY, bool flip, bool hang) {
  int top = hang ? anchorY - frame.top : anchorY - kSpriteH;
  blitSprite(canvas, frame.pixels, centerX - (kSpriteW / 2), kSceneTop + top, flip);
}

void drawHeart(M5Canvas &canvas, int x, int y) {
  const char *rows[] = {".##.##.", "#######", ".#####.", "..###..", "...#..."};
  uint16_t red = rgb565(240, 80, 110);
  for (int row = 0; row < 5; row++) {
    for (int col = 0; rows[row][col] != 0; col++) {
      if (rows[row][col] == '#') {
        canvas.drawPixel(x + col, y + row, red);
      }
    }
  }
}

void drawConfetti(M5Canvas &canvas, int centerX, int feetY, int tick) {
  uint16_t colors[] = {
    rgb565(255, 214, 90), rgb565(255, 120, 140), rgb565(120, 210, 255),
    rgb565(150, 235, 130), rgb565(255, 255, 255)
  };
  uint32_t rng = 3;
  for (int i = 0; i < 22; i++) {
    rng = rng * 1664525u + 1013904223u;
    int ang = (int)(rng % 140) - 160;
    rng = rng * 1664525u + 1013904223u;
    int speed = 3 + (int)(rng % 3);
    int x = centerX + (ang * speed * tick) / 80;
    int y = (feetY - 30) + ((ang > 0 ? ang : -ang) * speed * tick) / 220 + (tick * tick) / 5;
    canvas.fillRect(x, kSceneTop + y, 2, 2, colors[i % 5]);
  }
}

void drawRain(M5Canvas &canvas, uint32_t now) {
  uint16_t drop = rgb565(214, 226, 242);
  uint16_t shade = rgb565(70, 80, 96);
  uint32_t tick = now / kTickMs;
  for (int i = 0; i < 36; i++) {
    int x = (i * 37 + 11) % 340 - 10;
    int y = (int)((i * 53 + tick * (9 + (i % 4))) % 190) - 6;
    int sx = x;
    int sy = kSceneTop + y;
    canvas.drawLine(sx, sy, sx - 2, sy + 6, shade);
    canvas.drawLine(sx + 1, sy, sx - 1, sy + 6, drop);
  }
}

// Press Start 2P caps are 7px tall. They sit in the top of an 8px cell
// (yOffset -8, height 7). `top` is the top of that ink.
const int kCapPx = 7;

// LovyanGFX's default datum is top_left, not the Adafruit baseline.
// LGFXBase::write subtracts FontMetrics::y_offset, and GFXfont::drawChar
// adds it back, so the two cancel. The bitmap is then drawn at
// cursor_y + (ascent + glyph.yOffset) * size. Ascent is 8 and a cap's
// yOffset is -8, so the 7px ink starts on the cursor. Passing the
// baseline (top + 8) dropped every label by 8px. On the Core2 that put
// ATTEMPT / LOG / SEND on the bottom edge of the button.
void drawPx(M5Canvas &canvas, int x, int top, const char *text, int scale, uint16_t color) {
  canvas.setFont(&PressStart2P);
  canvas.setTextSize(scale);
  canvas.setTextDatum(lgfx::textdatum_t::top_left);
  canvas.setTextColor(rgb565(12, 8, 6));
  canvas.setCursor(x + 1, top + 1);
  canvas.print(text);
  canvas.setTextColor(color);
  canvas.setCursor(x, top);
  canvas.print(text);
}

int pxWidth(M5Canvas &canvas, const char *text, int scale) {
  canvas.setFont(&PressStart2P);
  canvas.setTextSize(scale);
  return canvas.textWidth(text);
}

int inkTopIn(int boxY, int boxH, int scale) {
  return boxY + (boxH - kCapPx * scale) / 2;
}

// Center the visible cap in the box. The box is the inner area, inside the rock border.
void drawCenteredText(M5Canvas &canvas, int x, int y, int w, int h, const char *text, int scale, uint16_t color) {
  int width = pxWidth(canvas, text, scale);
  drawPx(canvas, x + (w - width) / 2, inkTopIn(y, h, scale), text, scale, color);
}

void drawLeftText(M5Canvas &canvas, int x, int y, int h, const char *text, int scale, uint16_t color) {
  drawPx(canvas, x, inkTopIn(y, h, scale), text, scale, color);
}

void drawRightText(M5Canvas &canvas, int right, int y, int h, const char *text, int scale, uint16_t color) {
  int width = pxWidth(canvas, text, scale);
  drawPx(canvas, right - width, inkTopIn(y, h, scale), text, scale, color);
}

const char *monthName(int month) {
  if (month < 1 || month > 12) {
    return "???";
  }
  return kMonthNames[month - 1];
}

// "DEC 4 3:05 PM". Year is left off so this fits the status bar.
void formatWhen(char *buf, size_t n, int month, int day, int hour, int minute) {
  snprintf(buf, n, "%s %d %d:%02d %s", monthName(month), day, hourTo12(hour), minute, hourIsPm(hour) ? "PM" : "AM");
}

void formatWhenFull(char *buf, size_t n, int year, int month, int day, int hour, int minute) {
  snprintf(buf, n, "%s %d %d  %d:%02d %s", monthName(month), day, year, hourTo12(hour), minute, hourIsPm(hour) ? "PM" : "AM");
}

void drawStatus(M5Canvas &canvas, const Character &who, int happiness, int month, int day, int hour, int minute) {
  canvas.fillRect(0, 0, kScreenW, kSceneTop, kInk);
  int textY = inkTopIn(0, kSceneTop, 1);
  drawPx(canvas, 4, textY, "HAPPY", 1, kPaper);

  // Narrower than before so the date and 12-hour clock fit before the name.
  const int barX = 48;
  const int barW = 46;
  canvas.fillRect(barX, 6, barW, 8, kTrack);
  uint16_t fill = rgb565(110, 140, 200);
  if (happiness >= 60) {
    fill = rgb565(232, 72, 96);
  } else if (happiness >= 35) {
    fill = rgb565(240, 180, 60);
  }
  int width = ((barW - 2) * happiness) / 100;
  if (width > 0) {
    canvas.fillRect(barX + 1, 7, width, 6, fill);
  }
  char number[8];
  snprintf(number, sizeof(number), "%d", happiness);
  int numX = barX + barW + 4;
  drawPx(canvas, numX, textY, number, 1, kPaper);

  int nameWidth = pxWidth(canvas, who.name, 1);
  int nameX = kScreenW - 4 - nameWidth;
  char when[24];
  formatWhen(when, sizeof(when), month, day, hour, minute);
  int whenX = nameX - 6 - pxWidth(canvas, when, 1);
  if (whenX > numX + pxWidth(canvas, number, 1) + 2) {
    drawPx(canvas, whenX, textY, when, 1, kPaper);
  }
  drawPx(canvas, nameX, textY, who.name, 1, kName);
}

struct RockStrips {
  const uint16_t *top;
  const uint16_t *bottom;
  const uint16_t *left;
  const uint16_t *right;
  const uint16_t *corners;
  int thick;
  int hlen;
  int vlen;
};

RockStrips stripsFor(int theme, bool panel) {
  if (!panel) {
    if (theme == 1) return { kip_btn_top, kip_btn_bottom, kip_btn_left, kip_btn_right, kip_btn_corners, kBtnSlice, kBtnHLen, kBtnVLen };
    if (theme == 2) return { craggy_btn_top, craggy_btn_bottom, craggy_btn_left, craggy_btn_right, craggy_btn_corners, kBtnSlice, kBtnHLen, kBtnVLen };
    if (theme == 3) return { momo_btn_top, momo_btn_bottom, momo_btn_left, momo_btn_right, momo_btn_corners, kBtnSlice, kBtnHLen, kBtnVLen };
    return { dusty_btn_top, dusty_btn_bottom, dusty_btn_left, dusty_btn_right, dusty_btn_corners, kBtnSlice, kBtnHLen, kBtnVLen };
  }
  if (theme == 1) return { kip_panel_top, kip_panel_bottom, kip_panel_left, kip_panel_right, kip_panel_corners, kPanelSlice, kPanelHLen, kPanelVLen };
  if (theme == 2) return { craggy_panel_top, craggy_panel_bottom, craggy_panel_left, craggy_panel_right, craggy_panel_corners, kPanelSlice, kPanelHLen, kPanelVLen };
  if (theme == 3) return { momo_panel_top, momo_panel_bottom, momo_panel_left, momo_panel_right, momo_panel_corners, kPanelSlice, kPanelHLen, kPanelVLen };
  return { dusty_panel_top, dusty_panel_bottom, dusty_panel_left, dusty_panel_right, dusty_panel_corners, kPanelSlice, kPanelHLen, kPanelVLen };
}

uint16_t themeFill(int theme) {
  if (theme == 1) return kip_fill;
  if (theme == 2) return craggy_fill;
  if (theme == 3) return momo_fill;
  return dusty_fill;
}

uint16_t scale565(uint16_t color, int numer, int denom) {
  int r = ((color >> 11) & 31) * numer / denom;
  int g = ((color >> 5) & 63) * numer / denom;
  int b = (color & 31) * numer / denom;
  if (r > 31) r = 31;
  if (g > 63) g = 63;
  if (b > 31) b = 31;
  return (uint16_t)((r << 11) | (g << 5) | b);
}

void blitSheet(M5Canvas &canvas, const uint16_t *sheet, int sheetW,
               int sx, int sy, int sw, int sh, int dx, int dy) {
  for (int row = 0; row < sh; row++) {
    for (int col = 0; col < sw; col++) {
      canvas.drawPixel(dx + col, dy + row, sheet[(sy + row) * sheetW + (sx + col)]);
    }
  }
}

// The strips are longer than the buttons and the panel, so each edge is
// one continuous piece of the wall. ox/oy pick where along that wall to start.
void drawStripFrame(M5Canvas &canvas, RockStrips frame, int x, int y, int w, int h) {
  int t = frame.thick;
  int hw = w - 2 * t;
  int vh = h - 2 * t;
  if (hw < 1 || vh < 1) {
    return;
  }
  int hx = x;
  if (hx + hw > frame.hlen) {
    hx = frame.hlen - hw;
  }
  if (hx < 0) {
    hx = 0;
  }
  int hy = y;
  if (hy + vh > frame.vlen) {
    hy = frame.vlen - vh;
  }
  if (hy < 0) {
    hy = 0;
  }
  canvas.startWrite();
  for (int which = 0; which < 4; which++) {
    int dx = (which == 1 || which == 3) ? x + w - t : x;
    int dy = (which >= 2) ? y + h - t : y;
    blitSheet(canvas, frame.corners + which * t * t, t, 0, 0, t, t, dx, dy);
  }
  blitSheet(canvas, frame.top, frame.hlen, hx, 0, hw, t, x + t, y);
  blitSheet(canvas, frame.bottom, frame.hlen, hx, 0, hw, t, x + t, y + h - t);
  blitSheet(canvas, frame.left, t, 0, hy, t, vh, x, y + t);
  blitSheet(canvas, frame.right, t, 0, hy, t, vh, x + w - t, y + t);
  canvas.endWrite();
}

void drawFrame(M5Canvas &canvas, int theme, bool panel, int x, int y, int w, int h) {
  drawStripFrame(canvas, stripsFor(theme, panel), x, y, w, h);
}

RockStrips limeFrame() {
  return { limestone_top, limestone_bottom, limestone_left, limestone_right, limestone_corners, kLimeSlice, kLimeHLen, kLimeVLen };
}

void drawLimeBox(M5Canvas &canvas, int x, int y, int w, int h, uint16_t fill) {
  canvas.fillRect(x, y, w, h, fill);
  drawStripFrame(canvas, limeFrame(), x, y, w, h);
}

void drawFill(M5Canvas &canvas, int theme, int x, int y, int w, int h, int frame, bool pressed) {
  uint16_t fill = themeFill(theme);
  if (pressed) {
    fill = scale565(fill, 3, 4);
  }
  canvas.fillRect(x, y, w, h, fill);
  uint16_t shadow = scale565(fill, 2, 3);
  canvas.drawFastHLine(x + frame, y + frame, w - frame * 2, shadow);
  canvas.drawFastVLine(x + frame, y + frame, h - frame * 2, shadow);
}

void drawRockButton(M5Canvas &canvas, int theme, int x, int y, int w, int h, const char *label, bool pressed) {
  drawFill(canvas, theme, x, y, w, h, kBtnSlice, pressed);
  drawFrame(canvas, theme, false, x, y, w, h);
  int nudge = pressed ? 1 : 0;
  drawCenteredText(canvas, x + kBtnSlice, y + kBtnSlice + nudge, w - 2 * kBtnSlice, h - 2 * kBtnSlice, label, 1, pressed ? kName : kPaper);
}

void drawButtons(M5Canvas &canvas, int theme, bool picking, int pressed) {
  canvas.fillRect(0, kButtonY, kScreenW, kScreenH - kButtonY, kInk);
  const char *labels[3];
  if (picking) {
    labels[0] = "PREV";
    labels[1] = "PICK";
    labels[2] = "NEXT";
  } else {
    labels[0] = "ATTEMPT";
    labels[1] = "LOG";
    labels[2] = "SEND";
  }
  for (int i = 0; i < 3; i++) {
    int x = 4 + i * 106;
    int w = (i == 2) ? (kScreenW - x - 4) : 100;
    drawRockButton(canvas, theme, x, kButtonY + 4, w, 32, labels[i], pressed == i + 1);
  }
}

void drawPanel(M5Canvas &canvas, int theme, int x, int y, int w, int h) {
  drawFill(canvas, theme, x, y, w, h, kPanelSlice, false);
  drawFrame(canvas, theme, true, x, y, w, h);
}

void drawLogMenu(M5Canvas &canvas, int theme) {
  const char *items[] = {
    "Warm-up", "Training", "Endurance", "Rest", "End session",
    "Change climber", "Set clock", "Done"
  };
  drawPanel(canvas, theme, kPanelX, kPanelY, kPanelW, kPanelH);
  int x = kPanelX + kPanelSlice + 8;
  int innerY = kPanelY + kPanelSlice;
  drawPx(canvas, x, innerY + 3, "Log", 2, kName);
  int listY = innerY + kLogTitleH;
  for (int i = 0; i < kLogRows; i++) {
    drawLeftText(canvas, x, listY + i * kLogRowH, kLogRowH, items[i], 1, kPaper);
  }
}

void drawSummary(M5Canvas &canvas, int theme, int attempts, int sends, int warm, int train, int endure, int rest, int gained, int year, int month, int day, int hour, int minute) {
  drawPanel(canvas, theme, kPanelX, kPanelY, kPanelW, kPanelH);
  int x = kPanelX + kPanelSlice + 8;
  int innerY = kPanelY + kPanelSlice;
  drawPx(canvas, x, innerY + 3, "Session", 2, kName);
  const char *labels[] = {"Attempts", "Sends", "Warm-ups", "Training", "Endurance", "Rest"};
  int values[] = {attempts, sends, warm, train, endure, rest};
  char line[48];
  // One column. The right edge sits 24px inside the panel's inner border.
  int valueRight = kPanelX + kPanelW - kPanelSlice - 24;
  int row = innerY + 20;
  int pitch = 14;
  for (int i = 0; i < 6; i++) {
    drawLeftText(canvas, x, row, pitch, labels[i], 1, kPaper);
    snprintf(line, sizeof(line), "%d", values[i]);
    drawRightText(canvas, valueRight, row, pitch, line, 1, kPaper);
    row += pitch;
  }
  drawLeftText(canvas, x, row, pitch, "Today", 1, kName);
  snprintf(line, sizeof(line), "+%d", gained);
  drawRightText(canvas, valueRight, row, pitch, line, 1, kName);
  // Cap top. A descender lands 8px lower, and 4px of the inner panel stay clear.
  int foot = kPanelY + kPanelH - kPanelSlice - 12;
  int dateTop = foot - 20;
  formatWhenFull(line, sizeof(line), year, month, day, hour, minute);
  drawPx(canvas, x, dateTop, line, 1, kPaper);
  int innerLeft = kPanelX + kPanelSlice;
  int innerW = kPanelW - 2 * kPanelSlice;
  drawCenteredText(canvas, innerLeft, foot, innerW, kCapPx, "Tap to close", 1, kName);
}

void clockCell(int index, int &x, int &y) {
  // 0..2 are the time fields, drawn in the right column.
  // 3..5 are the date fields, drawn in the left column.
  int col = index < kClockRows ? 1 : 0;
  int row = index % kClockRows;
  x = kPanelX + kPanelSlice + col * (kClockColW + kClockGap);
  y = kPanelY + kPanelSlice + row * kClockBtn;
}

void clockActionRect(int which, int &x, int &y, int &w, int &h) {
  // which 0 is CANCEL, 1 is SAVE. They split the strip under the fields.
  int stripX = kPanelX + kPanelSlice;
  int stripW = kPanelW - 2 * kPanelSlice;
  y = kPanelY + kPanelSlice + kClockRows * kClockBtn;
  h = kPanelH - 2 * kPanelSlice - kClockRows * kClockBtn;
  w = (stripW - kClockGap) / 2;
  x = stripX + which * (w + kClockGap);
}

// 0 is a miss. 1..6 step that field down, 7..12 step it up, kClockSave saves.
int clockControlAt(int x, int y) {
  for (int i = 0; i < 6; i++) {
    int cx, cy;
    clockCell(i, cx, cy);
    if (y < cy || y >= cy + kClockBtn) {
      continue;
    }
    // The drawn buttons are 40px. The rest of the row counts too, so a
    // tap on the label still hits minus (left) or plus (right).
    if (x >= cx && x < cx + kClockColW / 2) {
      return i + 1;
    }
    if (x >= cx + kClockColW / 2 && x < cx + kClockColW) {
      return i + 7;
    }
  }
  int sx, sy, sw, sh;
  clockActionRect(0, sx, sy, sw, sh);
  if (x >= sx && y >= sy && x < sx + sw && y < sy + sh) {
    return kClockCancel;
  }
  clockActionRect(1, sx, sy, sw, sh);
  if (x >= sx && y >= sy && x < sx + sw && y < sy + sh) {
    return kClockSave;
  }
  return 0;
}

void drawZzz(M5Canvas &canvas, int x, int y, uint32_t now) {
  int bob = (int)((now / 120) % 6);
  drawPx(canvas, x, y - bob, "z", 1, kPaper);
  drawPx(canvas, x + 10, y - 10 - bob, "z", 1, kPaper);
  drawPx(canvas, x + 20, y - 20 - bob, "Z", 1, kPaper);
}

void drawClock(M5Canvas &canvas, int theme, int year, int month, int day, int hour, int minute, int down) {
  drawPanel(canvas, theme, kPanelX, kPanelY, kPanelW, kPanelH);
  const char *labels[] = {"HOUR", "MIN", "AM/PM", "MONTH", "DAY", "YEAR"};
  char value[8];
  for (int i = 0; i < 6; i++) {
    int cx, cy;
    clockCell(i, cx, cy);
    int plus = cx + kClockColW - kClockBtn;
    drawRockButton(canvas, theme, cx, cy, kClockBtn, kClockBtn, "-", down == i + 1);
    drawRockButton(canvas, theme, plus, cy, kClockBtn, kClockBtn, "+", down == i + 7);
    if (i == 0) {
      snprintf(value, sizeof(value), "%d", hourTo12(hour));
    } else if (i == 1) {
      snprintf(value, sizeof(value), "%02d", minute);
    } else if (i == 2) {
      snprintf(value, sizeof(value), "%s", hourIsPm(hour) ? "PM" : "AM");
    } else if (i == 3) {
      snprintf(value, sizeof(value), "%s", monthName(month));
    } else if (i == 4) {
      snprintf(value, sizeof(value), "%d", day);
    } else {
      snprintf(value, sizeof(value), "%d", year);
    }
    int zoneX = cx + kClockBtn;
    int zoneW = kClockColW - 2 * kClockBtn;
    int stack = cy + (kClockBtn - (kCapPx + 4 + kCapPx)) / 2;
    drawCenteredText(canvas, zoneX, stack, zoneW, kCapPx, labels[i], 1, kName);
    drawCenteredText(canvas, zoneX, stack + kCapPx + 4, zoneW, kCapPx, value, 1, kPaper);
  }
  int sx, sy, sw, sh;
  clockActionRect(0, sx, sy, sw, sh);
  drawRockButton(canvas, theme, sx, sy, sw, sh, "CANCEL", down == kClockCancel);
  clockActionRect(1, sx, sy, sw, sh);
  drawRockButton(canvas, theme, sx, sy, sw, sh, "SAVE", down == kClockSave);
}

int tickOf(uint32_t now) {
  return (int)((now / kTickMs) % 32);
}

void idlePlace(const Character &who, int mood, uint32_t now, int &x, int &feet, bool &flip, const ArtClip *&clip) {
  int tick = tickOf(now);
  flip = false;
  x = who.homeX;
  feet = who.homeFeet;
  if (mood == kMoodSad) {
    if (who.okayStyle == 3) {
      bool slump = tick < 22;
      clip = slump ? &who.sadAlt : &who.sad;
      feet += (slump && ((tick / 6) % 2)) ? 1 : 0;
    } else {
      clip = (tick < 20) ? &who.sad : &who.sadAlt;
      feet += ((tick / 6) % 2) ? 1 : 0;
    }
    return;
  }
  if (mood == kMoodOkay) {
    if (who.okayStyle == 1) {
      float phase = (now % 4000) / 4000.0f;
      float wave = 0.5f - 0.5f * cosf(phase * 6.2831853f);
      x = who.paceA + (int)((who.paceB - who.paceA) * wave);
      flip = sinf(phase * 6.2831853f) <= 0.0f;
      clip = ((tick / 2) % 2) ? &who.okayAlt : &who.okay;
      return;
    }
    bool alt = false;
    if (who.okayStyle == 3) {
      alt = tick < 20;
    } else if (who.okayStyle == 2) {
      alt = tick >= 18 && tick <= 27;
    } else {
      alt = (tick % 16) >= 12;
    }
    clip = alt ? &who.okayAlt : &who.okay;
    return;
  }

  float phase = (now % 4000) / 4000.0f;
  float wave = 0.5f - 0.5f * cosf(phase * 6.2831853f);
  bool movingRight = sinf(phase * 6.2831853f) > 0.0f;
  if (who.paceInPlace) {
    int sway = who.hopTenths < 10 ? 4 : 10;
    x = who.homeX + (int)(sway * sinf(phase * 6.2831853f));
  } else {
    x = who.paceA + (int)((who.paceB - who.paceA) * wave);
    // Dusty's drawing faces left. Kip's faces right. Both turn toward the way they walk.
    flip = who.facesLeft ? movingRight : !movingRight;
  }
  int hopPhase = tick % 4;
  float hop = fabsf(sinf(3.1415926f * hopPhase / 4.0f)) * 7.0f * who.hopTenths / 10.0f;
  feet = who.homeFeet - (int)hop;
  clip = (hopPhase == 1 || hopPhase == 2) ? &who.happyHop : &who.happy;
}

struct Step {
  int x;
  int y;
  bool flip;
  bool hang;
  bool confetti;
  const ArtClip *clip;
};

int climbX(const Character &who, int index) { return who.climb[index * 2]; }
int climbY(const Character &who, int index) { return who.climb[index * 2 + 1]; }

int mix(int a, int b, int t, int span) {
  if (span <= 0) {
    return b;
  }
  return a + (b - a) * t / span;
}

const ArtClip *goatHopClip(const Character &who, int step, int steps) {
  if (steps == 5) {
    const ArtClip *poses[] = {&who.crouch, &who.leap, &who.scramble, &who.scrambleAlt, &who.land};
    return poses[step];
  }
  const ArtClip *poses[] = {&who.crouch, &who.leap, &who.scrambleAlt, &who.land};
  return poses[step];
}

void goatHop(const Character &who, int step, int steps, int arc, int ax, int ay, int bx, int by, Step &out) {
  int last = steps - 1;
  float u = (float)step / (float)last;
  if (step == 0) {
    out.x = ax;
    out.y = ay;
  } else if (step == last) {
    out.x = bx;
    out.y = by;
  } else {
    out.x = ax + (int)((bx - ax) * u);
    out.y = ay + (int)((by - ay) * u) - (int)(arc * sinf(3.1415926f * u));
  }
  out.flip = bx < ax;
  out.hang = false;
  out.confetti = false;
  out.clip = goatHopClip(who, step, steps);
}

// One frame of an attempt or a send. Returns false when the sequence is over.
bool actionStep(const Character &who, int whoIndex, int act, int frame, Step &out) {
  out.flip = false;
  out.hang = false;
  out.confetti = false;
  int sx = who.homeX;
  int sy = who.homeFeet;

  if (whoIndex == 0 && act == kActTry) {
    if (frame < 8) {
      out.x = mix(sx, climbX(who, 0), frame, 7);
      out.y = sy;
      out.clip = (frame % 2) ? &who.happy : &who.okay;
      return true;
    }
    frame -= 8;
    if (frame < 7) {
      const ArtClip *poses[] = {
        &who.cling, &who.clingReachR, &who.clingReachL, &who.clingJam, &who.clingJam, &who.clingSlip, &who.clingSlip
      };
      const int up[] = {0, 6, 12, 18, 18, 8, 0};
      out.x = climbX(who, 0);
      out.y = climbY(who, 0) - up[frame];
      out.clip = poses[frame];
      return true;
    }
    frame -= 7;
    if (frame < 6) {
      out.x = mix(climbX(who, 0), sx + 20, frame, 5);
      out.y = sy;
      out.flip = true;
      out.clip = frame < 3 ? &who.sad : &who.okay;
      return true;
    }
    return false;
  }

  if (whoIndex == 3 && act == kActTry) {
    if (frame < 6) {
      out.x = sx;
      out.y = sy;
      out.clip = frame < 4 ? &who.okay : &who.happy;
      return true;
    }
    frame -= 6;
    if (frame < 7) {
      const ArtClip *poses[] = {
        &who.hang, &who.hangReachR, &who.hangReachL, &who.hangStrain, &who.hangStrain, &who.hangOne, &who.hangSad
      };
      const int drop[] = {0, -8, -16, -16, -14, -4, 6};
      out.x = climbX(who, 0);
      out.y = climbY(who, 0) + drop[frame];
      out.hang = true;
      out.clip = poses[frame];
      return true;
    }
    frame -= 7;
    if (frame < 6) {
      out.x = sx;
      out.y = sy;
      out.clip = frame < 3 ? &who.sadAlt : &who.okay;
      return true;
    }
    return false;
  }

  if (whoIndex == 2 && act == kActTry) {
    if (frame < 8) {
      out.x = mix(sx, climbX(who, 0) - 24, frame, 7);
      out.y = sy;
      out.clip = &who.okay;
      return true;
    }
    frame -= 8;
    if (frame < 6) {
      const int dx[] = {0, 4, 8, 10, 8, 4};
      const int dy[] = {0, -8, -14, -14, -6, 0};
      out.x = climbX(who, 1) - 16 + dx[frame];
      out.y = climbY(who, 1) + dy[frame] + 2;
      out.clip = frame == 5 ? &who.okayAlt : &who.sendClimb;
      return true;
    }
    frame -= 6;
    if (frame < 6) {
      out.x = mix(climbX(who, 1) - 12, sx + 20, frame, 5);
      out.y = sy;
      out.clip = frame < 3 ? &who.sad : &who.okay;
      return true;
    }
    return false;
  }

  if (whoIndex == 1 && act == kActTry) {
    int bx = climbX(who, 0);
    int by = climbY(who, 0);
    int l4x = climbX(who, 1);
    int l4y = climbY(who, 1);
    int n1x = climbX(who, 2);
    int n1y = climbY(who, 2);
    if (frame < 5) {
      out.x = mix(sx, bx, frame, 4);
      out.y = sy;
      out.flip = true;
      out.clip = (frame % 2) ? &who.okayAlt : &who.okay;
      return true;
    }
    frame -= 5;
    if (frame < 5) {
      goatHop(who, frame, 5, 9, bx, by, l4x, l4y, out);
      return true;
    }
    frame -= 5;
    if (frame == 0) {
      out.x = l4x;
      out.y = l4y;
      out.clip = &who.happy;
      return true;
    }
    frame -= 1;
    if (frame < 5) {
      goatHop(who, frame, 5, 9, l4x, l4y, n1x, n1y, out);
      return true;
    }
    frame -= 5;
    if (frame < 2) {
      out.x = n1x + 1;
      out.y = n1y - 1;
      out.flip = true;
      out.clip = frame == 0 ? &who.land : &who.scramble;
      return true;
    }
    frame -= 2;
    if (frame < 3) {
      const int dx[] = {-3, -7, -10};
      const int dy[] = {6, 16, 26};
      out.x = n1x + dx[frame];
      out.y = n1y + dy[frame];
      out.flip = true;
      out.clip = &who.slip;
      return true;
    }
    frame -= 3;
    if (frame == 0) {
      out.x = l4x + 2;
      out.y = l4y;
      out.clip = &who.land;
      return true;
    }
    frame -= 1;
    if (frame < 6) {
      out.x = l4x;
      out.y = l4y;
      out.flip = (frame % 2) == 0;
      out.clip = &who.dazed;
      return true;
    }
    frame -= 6;
    if (frame < 4) {
      goatHop(who, frame, 4, 6, l4x, l4y, sx, sy, out);
      return true;
    }
    frame -= 4;
    if (frame < 3) {
      out.x = sx;
      out.y = sy;
      out.flip = true;
      out.clip = &who.okay;
      return true;
    }
    return false;
  }

  if (whoIndex == 0 && act == kActClimb) {
    if (frame < 5) {
      out.x = mix(sx, climbX(who, 0), frame, 4);
      out.y = sy - ((frame % 2) ? 3 : 0);
      out.clip = (frame % 2) ? &who.happyHop : &who.happy;
      return true;
    }
    frame -= 5;
    if (frame < 12) {
      float u = frame / 11.0f * 2.0f;
      int index = (int)u;
      if (index > 1) {
        index = 1;
      }
      float blend = u - index;
      int x0 = climbX(who, index);
      int y0 = climbY(who, index);
      int x1 = climbX(who, index + 1);
      int y1 = climbY(who, index + 1);
      out.x = x0 + (int)((x1 - x0) * blend);
      out.y = y0 + (int)((y1 - y0) * blend);
      const ArtClip *poses[] = {&who.cling, &who.clingReachR, &who.clingReachL, &who.clingJam};
      out.clip = (frame % 4 == 3) ? &who.clingReachR : poses[frame % 4];
      return true;
    }
    frame -= 12;
    if (frame == 0) {
      out.x = climbX(who, 3);
      out.y = climbY(who, 3);
      out.clip = &who.clingTop;
      return true;
    }
    if (frame == 1) {
      out.x = climbX(who, 3);
      out.y = climbY(who, 3) - 14;
      out.clip = &who.clingTop;
      return true;
    }
    frame -= 2;
    if (frame < 18) {
      float hop = fabsf(sinf(3.1415926f * frame / 6.0f)) * 5.0f;
      out.x = who.topX;
      out.y = who.topFeet - (int)hop;
      out.clip = &who.sendCheer;
      out.confetti = true;
      return true;
    }
    return false;
  }

  if (whoIndex == 3 && act == kActClimb) {
    if (frame == 0) {
      out.x = sx;
      out.y = sy;
      out.clip = &who.happy;
      return true;
    }
    if (frame == 1) {
      out.x = sx;
      out.y = sy - 8;
      out.clip = &who.happyHop;
      return true;
    }
    frame -= 2;
    if (frame < 12) {
      float u = frame / 11.0f * 2.0f;
      int index = (int)u;
      if (index > 1) {
        index = 1;
      }
      float blend = u - index;
      int x0 = climbX(who, index);
      int y0 = climbY(who, index);
      int x1 = climbX(who, index + 1);
      int y1 = climbY(who, index + 1);
      out.x = x0 + (int)((x1 - x0) * blend) + (int)(2 * sinf(frame * 1.3f));
      out.y = y0 + (int)((y1 - y0) * blend);
      const ArtClip *poses[] = {&who.hang, &who.hangReachR, &who.hang, &who.hangReachL};
      out.hang = true;
      out.clip = poses[frame % 4];
      return true;
    }
    frame -= 12;
    if (frame == 0) {
      out.x = climbX(who, 3);
      out.y = climbY(who, 3);
      out.hang = true;
      out.clip = &who.hangTop;
      return true;
    }
    if (frame == 1) {
      out.x = climbX(who, 3);
      out.y = climbY(who, 3) - 4;
      out.hang = true;
      out.clip = &who.hangTop;
      return true;
    }
    frame -= 2;
    if (frame < 18) {
      float hop = fabsf(sinf(3.1415926f * frame / 6.0f)) * 4.0f;
      out.x = who.topX;
      out.y = who.topFeet - (int)hop;
      out.clip = &who.sendCheer;
      out.confetti = true;
      return true;
    }
    return false;
  }

  if (whoIndex == 1 && act == kActClimb) {
    if (frame < 4) {
      out.x = mix(sx, climbX(who, 0), frame, 3);
      out.y = sy;
      out.flip = true;
      out.clip = (frame % 2) ? &who.okayAlt : &who.okay;
      return true;
    }
    frame -= 4;
    int segments = who.climbPoints - 1;
    if (frame < segments * 6) {
      int segment = frame / 6;
      int step = frame % 6;
      int ax = climbX(who, segment);
      int ay = climbY(who, segment);
      int bx = climbX(who, segment + 1);
      int by = climbY(who, segment + 1);
      if (step < 5) {
        goatHop(who, step, 5, 9, ax, ay, bx, by, out);
      } else {
        out.x = bx;
        out.y = by;
        out.flip = bx < ax;
        out.clip = &who.happy;
      }
      return true;
    }
    frame -= segments * 6;
    if (frame < 18) {
      float hop = fabsf(sinf(3.1415926f * frame / 6.0f)) * 4.0f;
      out.x = who.topX;
      out.y = who.topFeet - (int)hop;
      out.clip = &who.cheer2;
      out.confetti = true;
      return true;
    }
    return false;
  }

  if (whoIndex == 2 && act == kActClimb) {
    if (frame < 14) {
      float u = frame / 13.0f * (who.climbPoints - 1);
      int index = (int)u;
      if (index > who.climbPoints - 2) {
        index = who.climbPoints - 2;
      }
      float blend = u - index;
      out.x = climbX(who, index) + (int)((climbX(who, index + 1) - climbX(who, index)) * blend);
      out.y = climbY(who, index) + (int)((climbY(who, index + 1) - climbY(who, index)) * blend);
      out.x += (int)(2 * sinf(frame * 1.7f));
      out.clip = &who.sendClimb;
      return true;
    }
    frame -= 14;
    if (frame < 18) {
      float hop = fabsf(sinf(3.1415926f * frame / 6.0f)) * 6.0f;
      out.x = who.topX;
      out.y = who.topFeet - (int)hop;
      out.clip = &who.sendCheer;
      out.confetti = true;
      return true;
    }
    return false;
  }

  return false;
}

struct Summary {
  int attempts;
  int sends;
  int warm;
  int train;
  int endure;
  int rest;
  int gained;
};

void drawWorld(M5Canvas &canvas, int whoIndex, int happiness, bool picking, uint32_t now, int overlay, int pressed, const Summary &summary, int year, int month, int day, int hour, int minute, int clockDown) {
  const Character &who = kCharacters[whoIndex];
  int mood = picking ? kMoodHappy : moodFromHappiness(happiness);
  int frameNo = (int)((now - gActStart) / kTickMs);
  Step step = {};
  step.clip = &who.happy;
  bool scripted = gAct == kActTry || gAct == kActClimb;
  bool acting = !picking && scripted && actionStep(who, whoIndex, gAct, frameNo, step);
  if (!picking && scripted && !acting) {
    gAct = kActIdle;
  }
  if ((gAct == kActRest || gAct == kActBoost) && now - gActStart > 1200) {
    gAct = kActIdle;
  }

  bool sending = !picking && gAct != kActIdle;
  const uint16_t *background = who.backgrounds[sending ? kMoodHappy : mood];
  // Same byte order as blitSprite. useNativeRgb565() selects rgb565_t.
  canvas.pushImage(0, kSceneTop, kBgW, kBgH, background);

  int x = who.homeX;
  int anchor = who.homeFeet;
  bool flip = false;
  bool hang = false;
  const ArtClip *clip = &who.happy;
  bool showHeart = false;
  bool showConfetti = false;

  if (gAct == kActRest && !picking) {
    x = who.homeX;
    anchor = who.homeFeet;
    clip = &who.okay;
  } else if (gAct == kActBoost && !picking) {
    int hop = ((now - gActStart) / 120) % 2 ? 6 : 0;
    x = who.homeX;
    anchor = who.homeFeet - hop;
    clip = &who.happyHop;
  } else if (acting) {
    x = step.x;
    anchor = step.y;
    flip = step.flip;
    hang = step.hang;
    clip = step.clip;
    showConfetti = step.confetti;
  } else {
    idlePlace(who, mood, now, x, anchor, flip, clip);
    showHeart = !picking && mood == kMoodHappy && (tickOf(now) % 16) >= 8 && (tickOf(now) % 16) <= 13;
  }

  const ArtFrame &frame = clipFrame(*clip, now);
  placeSprite(canvas, frame, x, anchor, flip, hang);

  if (!picking && gAct == kActIdle && mood == kMoodSad) {
    drawRain(canvas, now);
  }
  if (showHeart) {
    int rise = (tickOf(now) % 16) - 8;
    drawHeart(canvas, x + 12, kSceneTop + who.homeFeet - who.heartLift - rise * 2);
  }
  if (showConfetti) {
    drawConfetti(canvas, x, anchor, frameNo);
  }
  if (gAct == kActRest && !picking) {
    drawZzz(canvas, x + 18, kSceneTop + who.homeFeet - 70, now);
  }

  drawStatus(canvas, who, happiness, month, day, hour, minute);
  if (overlay == kOverlayLog) {
    drawLogMenu(canvas, whoIndex);
  } else if (overlay == kOverlaySummary) {
    drawSummary(canvas, whoIndex, summary.attempts, summary.sends, summary.warm, summary.train, summary.endure, summary.rest, summary.gained, year, month, day, hour, minute);
  } else if (overlay == kOverlayClock) {
    drawClock(canvas, whoIndex, year, month, day, hour, minute, clockDown);
  }
  drawButtons(canvas, whoIndex, picking, pressed);
  canvas.pushSprite(0, 0);
}

void beginTry() {
  if (gAct != kActIdle) {
    return;
  }
  gAct = kActTry;
  gActStart = millis();
}

void beginBoost() {
  gAct = kActBoost;
  gActStart = millis();
}

void beginRest() {
  gAct = kActRest;
  gActStart = millis();
}

void beginSend() {
  gAct = kActClimb;
  gActStart = millis();
}

void cancelAction() {
  gAct = kActIdle;
}

// Full-screen cave picker. Not the play scene: no status bar, no bottom buttons.
const int kSelectOff = 0;
const int kSelectGrid = 1;
const int kSelectInfo = 2;

const int kSelectXs[4] = {40, 120, 200, 280};
const int kSelectFeet = 186;
const int kSelectLabelY = 192;
const int kSelectLabelW = 70;
// 5px border on each side, 7px cap, 3px padding above and below.
const int kSelectLabelH = 23;
const int kSelectTitleX = 70;
const int kSelectTitleY = 6;
const int kSelectTitleW = 180;
const int kSelectTitleH = 23;
// Shown on the cave only when a climber is already saved. Sits left of the title.
const int kSelectBackX = 4;
const int kSelectBackY = 6;
const int kSelectBackW = 60;
const int kSelectBackH = 23;
const int kInfoBtnY = 181;
const int kInfoBtnH = 24;
const int kInfoBtnW = 104;
const char *kSelectNames[4] = {"DUSTY", "KIP", "CRAGGY", "MOMO"};
const char *kSelectKinds[4] = {"THE GECKO", "THE GOAT", "THE BOULDER", "THE MONKEY"};
const uint16_t kKindInk = rgb565(200, 190, 170);
const uint16_t kConfirmInk = rgb565(170, 230, 160);

const uint16_t *selectPixels(int index, bool hop) {
  if (index == 1) {
    return hop ? select_kip_hop : select_kip_happy;
  }
  const Character &who = kCharacters[index];
  const ArtClip &clip = hop ? who.happyHop : who.happy;
  return clip.frames[0].pixels;
}

// Draw one blurb line, splitting it if it is wider than maxW. Returns the next y.
int drawFitLine(M5Canvas &canvas, int center, int y, int maxW, const char *text, uint16_t color) {
  char pending[72];
  pending[0] = 0;
  const char *p = text;
  while (*p) {
    while (*p == ' ') {
      p++;
    }
    if (*p == 0) {
      break;
    }
    const char *word = p;
    while (*p && *p != ' ') {
      p++;
    }
    int wlen = (int)(p - word);
    char trial[72];
    if (pending[0]) {
      snprintf(trial, sizeof(trial), "%s %.*s", pending, wlen, word);
    } else {
      snprintf(trial, sizeof(trial), "%.*s", wlen, word);
    }
    if (pending[0] && pxWidth(canvas, trial, 1) > maxW) {
      int width = pxWidth(canvas, pending, 1);
      drawPx(canvas, center - width / 2, y, pending, 1, color);
      y += 11;
      snprintf(pending, sizeof(pending), "%.*s", wlen, word);
    } else {
      snprintf(pending, sizeof(pending), "%s", trial);
    }
  }
  if (pending[0]) {
    int width = pxWidth(canvas, pending, 1);
    drawPx(canvas, center - width / 2, y, pending, 1, color);
    y += 11;
  }
  return y;
}

int selectAt(int x, int y) {
  if (y < 100 || y >= kSelectLabelY + kSelectLabelH) {
    return -1;
  }
  if (x < 0 || x >= kScreenW) {
    return -1;
  }
  return x / 80;
}

bool selectBackAt(int x, int y) {
  return x >= kSelectBackX && x < kSelectBackX + kSelectBackW
      && y >= kSelectBackY && y < kSelectBackY + kSelectBackH;
}

// 1 is BACK, 2 is CONFIRM.
int selectInfoAt(int x, int y) {
  if (y < kInfoBtnY || y >= kInfoBtnY + kInfoBtnH) {
    return 0;
  }
  if (x >= 44 && x < 44 + kInfoBtnW) {
    return 1;
  }
  if (x >= 172 && x < 172 + kInfoBtnW) {
    return 2;
  }
  return 0;
}

void drawSelectInfo(M5Canvas &canvas, int index, bool hop) {
  drawLimeBox(canvas, 30, 28, 259, 185, limestone_fill);
  int feet = hop ? 114 : 116;
  blitSprite(canvas, selectPixels(index, hop), 120, feet - kSpriteH, false);
  int innerX = 30 + kLimeSlice;
  int innerW = 259 - 2 * kLimeSlice;
  drawCenteredText(canvas, innerX, 126, innerW, kCapPx, kSelectNames[index], 1, kName);
  drawCenteredText(canvas, innerX, 138, innerW, kCapPx, kSelectKinds[index], 1, kKindInk);
  int textY = drawFitLine(canvas, 30 + 259 / 2, 154, innerW - 6, kSelectBlurbs[index][0], kPaper);
  drawFitLine(canvas, 30 + 259 / 2, textY, innerW - 6, kSelectBlurbs[index][1], kPaper);
  drawLimeBox(canvas, 44, kInfoBtnY, kInfoBtnW, kInfoBtnH, limestone_fill);
  drawLimeBox(canvas, 172, kInfoBtnY, kInfoBtnW, kInfoBtnH, limestone_confirm);
  drawCenteredText(canvas, 44 + kLimeSlice, kInfoBtnY + kLimeSlice, kInfoBtnW - 2 * kLimeSlice, kInfoBtnH - 2 * kLimeSlice, "BACK", 1, kPaper);
  drawCenteredText(canvas, 172 + kLimeSlice, kInfoBtnY + kLimeSlice, kInfoBtnW - 2 * kLimeSlice, kInfoBtnH - 2 * kLimeSlice, "CONFIRM", 1, kConfirmInk);
}

void drawSelect(M5Canvas &canvas, uint32_t now, int infoIndex, bool canReturn) {
  canvas.pushImage(0, 0, kScreenW, kScreenH, cave_select_bg);
  bool hop = ((now / 420) % 2) == 1;
  int bob = hop ? 2 : 0;
  uint16_t shade = rgb565(28, 18, 8);
  for (int i = 0; i < 4; i++) {
    int x = kSelectXs[i];
    canvas.fillRectAlpha(x - 16, kSelectFeet - 4, 32, 4, 100, shade);
    canvas.fillRectAlpha(x - 10, kSelectFeet - 6, 20, 3, 70, shade);
    blitSprite(canvas, selectPixels(i, hop), x - kSpriteW / 2, kSelectFeet - bob - kSpriteH, false);
    int labelX = x - kSelectLabelW / 2;
    drawLimeBox(canvas, labelX, kSelectLabelY, kSelectLabelW, kSelectLabelH, limestone_fill);
    drawCenteredText(canvas, labelX + kLimeSlice, kSelectLabelY + kLimeSlice, kSelectLabelW - 2 * kLimeSlice, kSelectLabelH - 2 * kLimeSlice, kSelectNames[i], 1, kPaper);
  }
  drawLimeBox(canvas, kSelectTitleX, kSelectTitleY, kSelectTitleW, kSelectTitleH, limestone_fill);
  drawCenteredText(canvas, kSelectTitleX + kLimeSlice, kSelectTitleY + kLimeSlice, kSelectTitleW - 2 * kLimeSlice, kSelectTitleH - 2 * kLimeSlice, "CHOOSE CLIMBER", 1, kName);
  if (canReturn) {
    drawLimeBox(canvas, kSelectBackX, kSelectBackY, kSelectBackW, kSelectBackH, limestone_fill);
    drawCenteredText(canvas, kSelectBackX + kLimeSlice, kSelectBackY + kLimeSlice, kSelectBackW - 2 * kLimeSlice, kSelectBackH - 2 * kLimeSlice, "BACK", 1, kPaper);
  }
  if (infoIndex >= 0) {
    canvas.fillRectAlpha(0, 0, kScreenW, kScreenH, 130, rgb565(0, 0, 0));
    drawSelectInfo(canvas, infoIndex, hop);
  }
  canvas.pushSprite(0, 0);
}
