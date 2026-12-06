#pragma once

// The STATS sheet's content: the climber's stage and how near the next one
// is, then days together, climbs and sends, the streak, and this week against
// the best week. Without growth the stage block is left out and the rows
// spread over the sheet. play.h includes this after the drawing helpers it
// uses, and the sketch fills the board from the pet.

#include "gear.h"
#include "stages.h"
#include "switches.h"

struct StatsBoard {
  int stage;
  int loggedDays;
  int daysTogether;
  int climbs;
  int sends;
  int streak;
  int bestStreak;
  int weekGain;
  int bestWeek;
};

bool sameStatsBoard(const StatsBoard &a, const StatsBoard &b) {
  return a.stage == b.stage && a.loggedDays == b.loggedDays && a.daysTogether == b.daysTogether && a.climbs == b.climbs
    && a.sends == b.sends && a.streak == b.streak && a.bestStreak == b.bestStreak && a.weekGain == b.weekGain
    && a.bestWeek == b.bestWeek;
}

const int kStatsLeft = kPanelX + kPanelSlice + 8;
const int kStatsRight = kPanelX + kPanelW - kPanelSlice - 8;
const int kStatsTop = kPanelY + kPanelSlice + kSheetChipH + kTileGap;
const int kStatsBottom = kPanelY + kPanelH - kPanelSlice - kTileGap;
const int kStatsRows = 4;
// Wide enough for STREAK 1000 DAYS on the left and BEST 1000 DAYS on the right.
const int kStatsFirstColumnW = 128;
const int kStatsColumnGap = 12;
const int kStatsMaxPitch = 26;
const int kGrowthBlockH = 40;
// Fits the widest gear, Dusty's hats, at twice its size with a margin.
const int kBadgeW = 44;
const int kBadgeH = 38;
const int kBadgeGap = 8;
const int kGrowthBarH = 6;

Rect statsContentRect() {
  return {kStatsLeft, kStatsTop, kStatsRight - kStatsLeft, kStatsBottom - kStatsTop};
}

Rect statsGrowthRect() {
  if (!kGrowth) {
    return kNoRect;
  }
  return {kStatsLeft, kStatsTop, kStatsRight - kStatsLeft, kGrowthBlockH};
}

Rect statsBadgeRect() {
  Rect block = statsGrowthRect();
  if (rectEmpty(block)) {
    return kNoRect;
  }
  return {block.x, block.y + (block.h - kBadgeH) / 2, kBadgeW, kBadgeH};
}

// The stage's name, the next stage, and the bar, right of the badge.
Rect statsGrowthTextRect() {
  Rect block = statsGrowthRect();
  if (rectEmpty(block)) {
    return kNoRect;
  }
  int left = block.x + kBadgeW + kBadgeGap;
  return {left, block.y, block.x + block.w - left, block.h};
}

Rect statsBarRect() {
  Rect text = statsGrowthTextRect();
  if (rectEmpty(text)) {
    return kNoRect;
  }
  return {text.x, text.y + text.h - kGrowthBarH - 2, text.w, kGrowthBarH};
}

Rect statsRowRect(int row) {
  int top = kGrowth ? kStatsTop + kGrowthBlockH + 6 : kStatsTop;
  int pitch = (kStatsBottom - top) / kStatsRows;
  if (pitch > kStatsMaxPitch) {
    pitch = kStatsMaxPitch;
  }
  top += (kStatsBottom - top - pitch * kStatsRows) / 2;
  return {kStatsLeft, top + row * pitch, kStatsRight - kStatsLeft, pitch};
}

// Days together takes the whole first row. The others hold two cells, a
// count and the best of it, or climbs and sends.
Rect statsCellRect(int row, int col) {
  Rect r = statsRowRect(row);
  if (row == 0) {
    return col == 0 ? r : kNoRect;
  }
  if (col == 0) {
    return {r.x, r.y, kStatsFirstColumnW, r.h};
  }
  int left = r.x + kStatsFirstColumnW + kStatsColumnGap;
  return {left, r.y, r.x + r.w - left, r.h};
}

void drawStatsCell(M5Canvas &canvas, const Rect &cell, const char *label, const char *value) {
  drawLeftText(canvas, cell.x, cell.y, cell.h, label, 1, kPaper);
  drawRightText(canvas, cell.x + cell.w, cell.y, cell.h, value, 1, kName);
}

void formatDays(char *buf, size_t n, int days) {
  snprintf(buf, n, "%d %s", days, days == 1 ? "DAY" : "DAYS");
}

void drawStatsGrowth(M5Canvas &canvas, int theme, const StatsBoard &board) {
  Rect badge = statsBadgeRect();
  drawFill(canvas, theme, badge.x, badge.y, badge.w, badge.h, 2, true);
  int stage = board.stage;
  bool last = stage + 1 >= kStageCount;
  // A ROOKIE's badge holds the gear it is growing into, as a shadow.
  const GearArt *gear = gearFor(theme, stage > 0 ? stage : 1);
  if (gear) {
    drawGearIcon(canvas, *gear, badge, stage == 0, scale565(themeFill(theme), 1, 2));
  }
  Rect text = statsGrowthTextRect();
  drawPx(canvas, text.x, text.y + 2, kStages[stage].name, 2, kName);
  char line[24];
  int lineTop = text.y + 2 + 2 * kCapPx + 5;
  if (last) {
    drawPx(canvas, text.x, lineTop, "THE TOP STAGE", 1, kPaper);
    formatDays(line, sizeof(line), board.loggedDays);
  } else {
    snprintf(line, sizeof(line), "NEXT: %s", kStages[stage + 1].name);
    drawPx(canvas, text.x, lineTop, line, 1, kPaper);
    snprintf(line, sizeof(line), "%d/%d DAYS", board.loggedDays, kStages[stage + 1].days);
  }
  drawPx(canvas, text.x + text.w - pxWidth(canvas, line, 1), lineTop, line, 1, kPaper);
  Rect bar = statsBarRect();
  int filled = bar.w;
  if (!last) {
    int from = kStages[stage].days;
    int span = kStages[stage + 1].days - from;
    filled = bar.w * (board.loggedDays - from) / span;
    filled = filled < 0 ? 0 : filled > bar.w ? bar.w : filled;
  }
  canvas.fillRect(bar.x, bar.y, bar.w, bar.h, scale565(themeFill(theme), 1, 2));
  canvas.fillRect(bar.x, bar.y, filled, bar.h, kName);
}

void drawStatsBoard(M5Canvas &canvas, int theme, const StatsBoard &board) {
  if (kGrowth) {
    drawStatsGrowth(canvas, theme, board);
    Rect first = statsRowRect(0);
    canvas.drawFastHLine(first.x, first.y - 3, first.w, scale565(themeFill(theme), 2, 3));
  }
  char value[16];
  snprintf(value, sizeof(value), "%d", board.daysTogether);
  drawStatsCell(canvas, statsCellRect(0, 0), "DAYS TOGETHER", value);
  snprintf(value, sizeof(value), "%d", board.climbs);
  drawStatsCell(canvas, statsCellRect(1, 0), "CLIMBS", value);
  snprintf(value, sizeof(value), "%d", board.sends);
  drawStatsCell(canvas, statsCellRect(1, 1), "SENDS", value);
  formatDays(value, sizeof(value), board.streak);
  drawStatsCell(canvas, statsCellRect(2, 0), "STREAK", value);
  formatDays(value, sizeof(value), board.bestStreak);
  drawStatsCell(canvas, statsCellRect(2, 1), "BEST", value);
  snprintf(value, sizeof(value), "+%d", board.weekGain);
  drawStatsCell(canvas, statsCellRect(3, 0), "THIS WEEK", value);
  snprintf(value, sizeof(value), "+%d", board.bestWeek);
  drawStatsCell(canvas, statsCellRect(3, 1), "BEST", value);
}
