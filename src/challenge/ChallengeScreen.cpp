#include "ChallengeScreen.h"

#include <GfxRenderer.h>

#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <new>
#include <string>
#include <cstdio>
#include <cstring>

#include "ChallengeService.h"
#include "CrossPointState.h"
#include "fontIds.h"
#include "images/ChallengeCat.h"

namespace challenge {

namespace {

constexpr int BIG_FONT = NOTOSANS_18_FONT_ID;
const char* const WEEKDAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
const char* const MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

bool isDone(const DayStatus st) { return st == DayStatus::Done || st == DayStatus::Refilled; }

const uint8_t* catFor(const Mood mood) {
  switch (mood) {
    case Mood::Thriving:
      return ChallengeCatThriving;
    case Mood::Happy:
      return ChallengeCatHappy;
    case Mood::Tired:
      return ChallengeCatTired;
    case Mood::Sad:
      return ChallengeCatSad;
    case Mood::Waiting:
    default:
      return ChallengeCatWaiting;
  }
}

// Sakamoto's day-of-week (0 = Sunday).
int weekday(int y, const int m, const int d) {
  static const int t[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
  if (m < 3) y -= 1;
  return (y + y / 4 - y / 100 + y / 400 + t[m - 1] + d) % 7;
}

// Big text from a normal font, scaled up glyph by glyph.
int bigTextWidth(const GfxRenderer& r, const char* text, const int scale256) {
  int width = 0;
  for (const char* p = text; *p; ++p) {
    int32_t advanceFP = 0;
    int top = 0;
    if (r.getCodepointMetrics(BIG_FONT, static_cast<uint8_t>(*p), EpdFontFamily::BOLD, advanceFP, top)) {
      width += static_cast<int>((advanceFP * scale256) >> 12);  // 12.4 fixed point, then /256
    }
  }
  return width;
}

void drawBigCentered(const GfxRenderer& r, const char* text, const int baselineY, const int scale256) {
  int x = (r.getScreenWidth() - bigTextWidth(r, text, scale256)) / 2;
  for (const char* p = text; *p; ++p) {
    x += r.drawScaledCodepoint(BIG_FONT, static_cast<uint8_t>(*p), EpdFontFamily::BOLD, x, baselineY, scale256);
  }
}

void drawProgressBar(const GfxRenderer& r, const int x, const int y, const int w, const int h, const uint32_t value,
                     const uint32_t max) {
  r.drawRoundedRect(x, y, w, h, 2, h / 2, true);
  const uint32_t clamped = std::min(value, max);
  const int fill = max ? static_cast<int>((static_cast<uint64_t>(w - 6) * clamped) / max) : 0;
  if (fill > 0) r.fillRoundedRect(x + 3, y + 3, std::max(fill, h - 6), h - 6, (h - 6) / 2, Color::Black);
}

void drawStat(const GfxRenderer& r, const int centerX, const int y, const char* value, const char* label) {
  const int vw = r.getTextWidth(UI_12_FONT_ID, value, EpdFontFamily::BOLD);
  r.drawText(UI_12_FONT_ID, centerX - vw / 2, y, value, true, EpdFontFamily::BOLD);
  const int lw = r.getTextWidth(SMALL_FONT_ID, label);
  r.drawText(SMALL_FONT_ID, centerX - lw / 2, y + r.getLineHeight(UI_12_FONT_ID) + 2, label);
}

void formatBalance(char* buf, const size_t size, const ScreenModel& m) {
  const int32_t pages = toPages(m.summary.balanceNowWords, m.config);
  if (pages > 0) {
    snprintf(buf, size, "+%ld", static_cast<long>(pages));
  } else {
    snprintf(buf, size, "%ld", static_cast<long>(pages));
  }
}

// Main and secondary message for the current state.
void messages(const ScreenModel& m, char* line1, char* line2, const size_t size) {
  const Summary& s = m.summary;
  const uint32_t remainingPages = toPagesCeil(s.todayRemainingWords, m.config);
  line2[0] = '\0';
  if (isDone(s.todayStatus)) {
    snprintf(line1, size, "%s", s.mood == Mood::Thriving ? "Done for today - a day ahead!" : "Done for today. Nice!");
    snprintf(line2, size, "Every extra page still counts.");
    return;
  }
  if (s.todayStatus == DayStatus::Covered) {
    snprintf(line1, size, "Today is covered by your credit.");
    snprintf(line2, size, "%lu pages would make it a real day.", static_cast<unsigned long>(remainingPages));
    return;
  }
  const char* when = s.escalation == Escalation::Calm ? "today" : "tonight";
  if (s.escalation == Escalation::Urgent) {
    snprintf(line1, size, "Still %lu pages to go!", static_cast<unsigned long>(remainingPages));
  } else {
    snprintf(line1, size, "%lu pages to go %s", static_cast<unsigned long>(remainingPages), when);
  }
  if (s.balanceBeforeTodayWords < 0) {
    const int32_t behind = -toPages(s.balanceBeforeTodayWords, m.config);
    snprintf(line2, size, "Behind by %ld pages - every page helps.", static_cast<long>(behind));
    return;
  }
  if (m.context && m.context->chapterRemainingWords > 0) {
    const SuggestedStop stop = suggestedStop(s.todayRemainingWords, m.context->chapterRemainingWords);
    if (stop.isChapterEnd) {
      snprintf(line2, size, "Read to the end of the chapter (%lu pages).",
               static_cast<unsigned long>(toPagesCeil(stop.words, m.config)));
    }
  }
}

}  // namespace

ScreenModel currentModel() {
  ScreenModel m;
  m.config = config();
  // daysElapsed 0: the (lagging) clock's day isn't part of the year.
  m.hasClock = summaryNow(m.summary, m.now, m.live) && m.summary.daysElapsed > 0;
  m.context = &readingContext();
  m.year = &state();
  return m;
}

bool isCalm(const ScreenModel& m) {
  return m.hasClock && (isDone(m.summary.todayStatus) || m.summary.todayStatus == DayStatus::Covered);
}

namespace {

// One Year Grid / week-strip cell. Covered uses a light dither (the panel's
// grey in 1-bit), Refilled a white dot on black.
void drawCell(const GfxRenderer& r, const int x, const int y, const int w, const int h, const DayStatus st) {
  switch (st) {
    case DayStatus::Missed:
      r.drawRect(x, y, w, h, true);
      break;
    case DayStatus::Covered:
      r.fillRectDither(x, y, w, h, Color::LightGray);
      r.drawRect(x, y, w, h, true);
      break;
    case DayStatus::Done:
      r.fillRect(x, y, w, h, true);
      break;
    case DayStatus::Refilled: {
      r.fillRect(x, y, w, h, true);
      const int d = std::max(2, std::min(w, h) / 4);
      r.fillRect(x + (w - d) / 2, y + (h - d) / 2, d, d, false);
      break;
    }
    case DayStatus::Pending:
      break;
  }
}

// Every other pixel of the outline: visible structure without weight.
void drawDottedRect(const GfxRenderer& r, const int x, const int y, const int w, const int h) {
  for (int i = 0; i < w; i += 2) {
    r.drawPixel(x + i, y, true);
    r.drawPixel(x + i, y + h - 1, true);
  }
  for (int i = 0; i < h; i += 2) {
    r.drawPixel(x, y + i, true);
    r.drawPixel(x + w - 1, y + i, true);
  }
}

// Pages view shade: 0 / 1-19 / 20-39 / 40+ (target and target + cap).
void drawShadeCell(const GfxRenderer& r, const int x, const int y, const int w, const int h, const uint32_t words,
                   const Config& c) {
  const uint32_t t = c.dailyTargetWords();
  if (words == 0) {
    r.drawRect(x, y, w, h, true);
  } else if (words < t) {
    r.fillRectDither(x, y, w, h, Color::LightGray);
    r.drawRect(x, y, w, h, true);
  } else if (words < t + c.creditCapWords()) {
    r.fillRectDither(x, y, w, h, Color::DarkGray);
    r.drawRect(x, y, w, h, true);
  } else {
    r.fillRect(x, y, w, h, true);
  }
}

// Thick ring segment from 12 o'clock, clockwise, `frac` of the way round.
void drawRing(const GfxRenderer& r, const int cx, const int cy, const int outer, const int width, const float frac) {
  r.drawArc(outer, cx, cy, -1, -1, 2, true);
  r.drawArc(outer, cx, cy, 1, -1, 2, true);
  r.drawArc(outer, cx, cy, -1, 1, 2, true);
  r.drawArc(outer, cx, cy, 1, 1, 2, true);
  const int inner = outer - width;
  r.drawArc(inner, cx, cy, -1, -1, 2, true);
  r.drawArc(inner, cx, cy, 1, -1, 2, true);
  r.drawArc(inner, cx, cy, -1, 1, 2, true);
  r.drawArc(inner, cx, cy, 1, 1, 2, true);
  if (frac <= 0.0f) return;
  // Clockwise pseudo-angle from 12 o'clock in [0, 4): monotonic in the real
  // angle, so one sin/cos for the end point and integer-ish math per pixel.
  const auto pseudo = [](const float x, const float y) {  // x right, y up
    const float ax = fabsf(x);
    const float ay = fabsf(y);
    const float t = (ax + ay) > 0 ? ax / (ax + ay) : 0.0f;  // 0 on the y axis, 1 on the x axis
    if (x >= 0 && y >= 0) return t;                         // 12 -> 3 o'clock
    if (x >= 0) return 2.0f - t;                            // 3 -> 6
    if (y < 0) return 2.0f + t;                             // 6 -> 9
    return 4.0f - t;                                        // 9 -> 12
  };
  const float full = std::min(frac, 1.0f);
  const float endAngle = full * 6.2831853f;
  const float limit = full >= 1.0f ? 4.0f : pseudo(sinf(endAngle), cosf(endAngle));
  const int o2 = outer * outer;
  const int i2 = inner * inner;
  for (int dy = -outer; dy <= outer; ++dy) {
    for (int dx = -outer; dx <= outer; ++dx) {
      const int d2 = dx * dx + dy * dy;
      if (d2 > o2 || d2 < i2) continue;
      if (pseudo(static_cast<float>(dx), static_cast<float>(-dy)) <= limit) r.drawPixel(cx + dx, cy + dy, true);
    }
  }
}

// The open book's thumbnail (one cached size for both layouts), drawn within
// maxW x maxH at x,y. Returns the drawn width, 0 when there is none.
constexpr int THUMB_HEIGHT = 116;
int drawBookThumb(const GfxRenderer& r, const int x, const int y, const int maxW, const int maxH) {
  static std::string failedFor;  // don't retry a book without a usable cover on every wake
  const std::string& book = APP_STATE.openEpubPath;
  if (book.empty() || book == failedFor || !FsHelpers::hasReflowableBookExtension(book)) return 0;
  Epub epub(book, "/.crosspoint");
  std::string path;
  if (epub.load(true, true)) {
    path = epub.getThumbBmpPath(THUMB_HEIGHT);
    if (!Storage.exists(path.c_str()) && !epub.generateThumbBmp(THUMB_HEIGHT)) path.clear();
  }
  HalFile file;
  if (path.empty() || !Storage.openFileForRead("CHL", path, file)) {
    failedFor = book;
    return 0;
  }
  Bitmap bmp(file);
  if (bmp.parseHeaders() != BmpReaderError::Ok) {
    failedFor = book;
    return 0;
  }
  // Scale to fit the box, keeping the aspect ratio.
  const float scale = std::min(1.0f, std::min(static_cast<float>(maxW) / bmp.getWidth(),
                                              static_cast<float>(maxH) / bmp.getHeight()));
  const int w = static_cast<int>(bmp.getWidth() * scale);
  const int h = static_cast<int>(bmp.getHeight() * scale);
  if (!r.drawBitmap(bmp, x, y, w, h)) return 0;
  r.drawRect(x - 1, y - 1, w + 2, h + 2, true);
  return w;
}

void headerDate(const ScreenModel& m, char* buf, const size_t size) {
  LocalTime t = m.now;
  if (t.hour < m.config.rolloverHour) {
    static const uint8_t DAYS[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (t.day > 1) {
      t.day--;
    } else if (t.month > 1) {
      t.month--;
      t.day = DAYS[t.month - 1] + (t.month == 2 && isLeapYear(t.year) ? 1 : 0);
    } else {
      t.year--;
      t.month = 12;
      t.day = 31;
    }
  }
  snprintf(buf, size, "%s %d %s%s", WEEKDAYS[weekday(t.year, t.month, t.day)], t.day, MONTHS[t.month - 1],
           m.live ? "" : "  (clock ?)");
}

// Last 7 Reading Days ending today, labelled by weekday.
void drawWeekStrip(const GfxRenderer& r, const ScreenModel& m, const DayStatus* st, const int y) {
  static const char* const LETTERS[] = {"S", "M", "T", "W", "T", "F", "S"};
  const int w = r.getScreenWidth();
  const int x0 = 40;
  const int cw = (w - 80) / 7;
  const int todayIdx = m.year->startDayOfYear + m.summary.daysElapsed - 1;
  // Weekday of today's Reading Day (header logic shifts before rollover).
  const int todayWd = (weekday(m.now.year, m.now.month, m.now.day) + (m.now.hour < m.config.rolloverHour ? 6 : 0)) % 7;
  for (int i = 0; i < 7; ++i) {
    const int day = todayIdx - 6 + i;
    const int cx = x0 + i * cw + cw / 2;
    const char* l = LETTERS[(todayWd + i + 1) % 7];
    r.drawText(UI_10_FONT_ID, cx - r.getTextWidth(UI_10_FONT_ID, l, EpdFontFamily::BOLD) / 2, y, l, true,
               EpdFontFamily::BOLD);
    const int bx = cx - 16;
    const int by = y + r.getLineHeight(UI_10_FONT_ID) + 4;
    if (day >= 0 && day < MAX_DAYS && st[day] != DayStatus::Pending) {
      drawCell(r, bx, by, 32, 32, st[day]);
    } else {
      drawDottedRect(r, bx, by, 32, 32);
    }
    if (i == 6) r.fillRect(bx, by + 36, 32, 4, true);  // today: underlined
  }
}

}  // namespace

void drawYearGrid(const GfxRenderer& r, const YearState& ys, const Config& current, const DayStatus* st,
                  const int todayIdx, const int x, const int y, const int w, const int h, const bool allLabels,
                  const bool pagesView) {
  static const char MONTH_LETTERS[] = "JFMAMJJASOND";
  static const uint8_t DAYS[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  const int font = allLabels ? UI_10_FONT_ID : SMALL_FONT_ID;
  const int lab = allLabels ? 26 : 22;
  const int head = r.getLineHeight(font) + 2;
  const int cw = (w - lab) / 12;
  const int ch = (h - head) / 31;
  for (int mo = 0; mo < 12; ++mo) {
    const char t[2] = {MONTH_LETTERS[mo], 0};
    r.drawText(font, x + lab + mo * cw + (cw - r.getTextWidth(font, t, EpdFontFamily::BOLD)) / 2, y, t, true,
               EpdFontFamily::BOLD);
  }
  const bool leap = isLeapYear(ys.year);
  int monthStart = 0;
  for (int mo = 0; mo < 12; ++mo) {
    const int days = DAYS[mo] + (mo == 1 && leap ? 1 : 0);
    for (int d = 0; d < days; ++d) {
      const int idx = monthStart + d;
      const int cx = x + lab + mo * cw + 2;
      const int cy = y + head + d * ch + 1;
      const int bw = cw - 4;
      const int bh = ch - 2;
      if (st[idx] == DayStatus::Pending) {
        // Not (yet) part of the challenge: a light dotted outline keeps the
        // shape of the year visible.
        drawDottedRect(r, cx, cy, bw, bh);
      } else if (pagesView) {
        drawShadeCell(r, cx, cy, bw, bh, ys.wordsByDay[idx], configForDay(ys, current, idx));
      } else {
        drawCell(r, cx, cy, bw, bh, st[idx]);
      }
    }
    monthStart += days;
  }
  // Today: its month letter and day number drawn white on black (the cell
  // itself shows the live status), so nothing touches neighbouring cells.
  int todayMonth = -1;
  int todayDay = -1;
  if (todayIdx >= 0) {
    int start = 0;
    for (int mo = 0; mo < 12; ++mo) {
      const int days = DAYS[mo] + (mo == 1 && leap ? 1 : 0);
      if (todayIdx < start + days) {
        todayMonth = mo;
        todayDay = todayIdx - start + 1;
        break;
      }
      start += days;
    }
  }
  if (todayMonth >= 0) {
    const char t[2] = {MONTH_LETTERS[todayMonth], 0};
    const int tw = r.getTextWidth(font, t, EpdFontFamily::BOLD);
    const int lx = x + lab + todayMonth * cw + (cw - tw) / 2;
    r.fillRect(lx - 3, y - 1, tw + 6, head - 1, true);
    r.drawText(font, lx, y, t, false, EpdFontFamily::BOLD);
  }
  char num[4];
  for (int d = 1; d <= 31; ++d) {
    const bool isToday = d == todayDay;
    if (!allLabels && !isToday && d != 1 && d % 5 != 0) continue;
    snprintf(num, sizeof(num), "%d", d);
    const int cy = y + head + (d - 1) * ch + (ch - r.getLineHeight(font)) / 2;
    const int tw = r.getTextWidth(font, num, isToday ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
    const int tx = x + lab - 4 - tw;
    if (isToday) {
      r.fillRect(tx - 2, y + head + (d - 1) * ch, tw + 4, ch, true);
      r.drawText(font, tx, cy, num, false, EpdFontFamily::BOLD);
    } else {
      r.drawText(font, tx, cy, num);
    }
  }
}

namespace {

// Loud state: the cat inside today's progress ring.
bool drawLoud(const GfxRenderer& r, const ScreenModel& m, const DayStatus* st) {
  const int w = r.getScreenWidth();
  const int h = r.getScreenHeight();
  const Summary& s = m.summary;
  char buf[96];
  headerDate(m, buf, sizeof(buf));
  r.drawCenteredText(UI_10_FONT_ID, 18, buf);

  const int cx = w / 2;
  const int cy = 210;
  const float frac = s.todayTargetWords ? static_cast<float>(s.todayWords) / s.todayTargetWords : 0.0f;
  drawRing(r, cx, cy, 150, 24, frac);
  r.drawImage(catFor(s.mood), cx - CHALLENGE_CAT_SIZE / 2, cy - CHALLENGE_CAT_SIZE / 2 + 6, CHALLENGE_CAT_SIZE,
              CHALLENGE_CAT_SIZE);

  snprintf(buf, sizeof(buf), "%lu / %lu", static_cast<unsigned long>(s.todayWords / m.config.wordsPerPage),
           static_cast<unsigned long>(s.todayTargetWords / m.config.wordsPerPage));
  drawBigCentered(r, buf, 440, 2 * 256 + 128);
  r.drawCenteredText(UI_10_FONT_ID, 452, "pages today");

  char line1[80];
  char line2[80];
  messages(m, line1, line2, sizeof(line1));
  r.drawCenteredText(UI_12_FONT_ID, 490, line1, true, EpdFontFamily::BOLD);
  if (line2[0]) r.drawCenteredText(UI_10_FONT_ID, 524, line2);

  drawWeekStrip(r, m, st, 570);

  // Book and figures at the bottom.
  const int by = h - 116;
  r.drawLine(24, by - 12, w - 24, by - 12, true);
  const int thumbW = drawBookThumb(r, 24, by, 80, 92);
  const int tx = thumbW > 0 ? 24 + thumbW + 12 : 24;
  if (m.context && m.context->title[0]) {
    const std::string title = r.truncatedText(UI_10_FONT_ID, m.context->title, w - tx - 160);
    r.drawText(UI_10_FONT_ID, tx, by + 8, title.c_str(), true, EpdFontFamily::BOLD);
  }
  char balance[16];
  formatBalance(balance, sizeof(balance), m);
  snprintf(buf, sizeof(buf), "Streak %u", s.streak);
  r.drawText(UI_10_FONT_ID, w - 150, by + 8, buf, true, EpdFontFamily::BOLD);
  snprintf(buf, sizeof(buf), "Balance %s", balance);
  r.drawText(SMALL_FONT_ID, w - 150, by + 36, buf);
  return s.escalation == Escalation::Urgent;
}

// Calm state: cat, today in one line, the book, and the Year Grid.
void drawCalm(const GfxRenderer& r, const ScreenModel& m, const DayStatus* st) {
  const int w = r.getScreenWidth();
  const int h = r.getScreenHeight();
  const Summary& s = m.summary;
  char buf[96];
  r.drawImage(catFor(s.mood), 8, 6, CHALLENGE_CAT_SIZE, CHALLENGE_CAT_SIZE);
  const int tx = 176;
  headerDate(m, buf, sizeof(buf));
  r.drawText(UI_10_FONT_ID, tx, 30, buf);
  if (isDone(s.todayStatus)) {
    snprintf(buf, sizeof(buf), "Done: %lu pages", static_cast<unsigned long>(s.todayWords / m.config.wordsPerPage));
  } else {
    snprintf(buf, sizeof(buf), "Covered by credit");
  }
  r.drawText(UI_12_FONT_ID, tx, 56, buf, true, EpdFontFamily::BOLD);
  snprintf(buf, sizeof(buf), "Streak %u days", s.streak);
  r.drawText(UI_10_FONT_ID, tx, 90, buf);
  char balance[16];
  formatBalance(balance, sizeof(balance), m);
  snprintf(buf, sizeof(buf), "Balance %s", balance);
  r.drawText(UI_10_FONT_ID, tx, 114, buf);
  snprintf(buf, sizeof(buf), "%ld / %ld", static_cast<long>(toPages(static_cast<int32_t>(s.yearWords), m.config)),
           static_cast<long>(toPages(static_cast<int32_t>(s.yearTargetWords), m.config)));
  r.drawText(UI_10_FONT_ID, tx, 138, buf);
  drawBookThumb(r, w - 92, 20, 80, THUMB_HEIGHT);

  const int todayIdx = m.year->startDayOfYear + s.daysElapsed - 1;
  drawYearGrid(r, *m.year, m.config, st, todayIdx, 10, 176, w - 20, h - 176 - 40, false, false);

  // Legend
  const int ly = h - 28;
  int lx = 20;
  const DayStatus kinds[] = {DayStatus::Missed, DayStatus::Covered, DayStatus::Done, DayStatus::Refilled};
  const char* const names[] = {"missed", "credit", "read", "read + refill"};
  for (int i = 0; i < 4; ++i) {
    drawCell(r, lx, ly, 16, 12, kinds[i]);
    r.drawText(SMALL_FONT_ID, lx + 20, ly - 2, names[i]);
    lx += 20 + r.getTextWidth(SMALL_FONT_ID, names[i]) + 18;
  }
}

}  // namespace

bool drawFull(const GfxRenderer& r, const ScreenModel& m) {
  const int w = r.getScreenWidth();
  const int h = r.getScreenHeight();
  r.clearScreen();
  if (!m.hasClock || !m.year) {
    r.drawImage(ChallengeCatWaiting, (w - CHALLENGE_CAT_SIZE) / 2, h / 2 - CHALLENGE_CAT_SIZE, CHALLENGE_CAT_SIZE,
                CHALLENGE_CAT_SIZE);
    r.drawCenteredText(UI_12_FONT_ID, h / 2 + 30, "Reading Challenge", true, EpdFontFamily::BOLD);
    r.drawCenteredText(UI_10_FONT_ID, h / 2 + 70, "The clock is not set yet.");
    r.drawCenteredText(UI_10_FONT_ID, h / 2 + 100, "Reading Challenge > Sync clock");
    return false;
  }
  // ~366 bytes; heap so the render task's stack stays small.
  std::unique_ptr<DayStatus[]> st(new (std::nothrow) DayStatus[MAX_DAYS]);
  if (!st) return false;
  dayStatuses(*m.year, m.config, m.now, st.get());
  if (isCalm(m)) {
    drawCalm(r, m, st.get());
    return false;
  }
  return drawLoud(r, m, st.get());
}

void drawStats(const GfxRenderer& r, const ScreenModel& m, const YearState& ys, const int top) {
  const int w = r.getScreenWidth();
  char buf[64];
  if (!m.hasClock) {
    r.drawCenteredText(UI_10_FONT_ID, top + 40, "Set the clock to start the challenge.");
    return;
  }
  const Summary& s = m.summary;
  const Config& c = m.config;

  // Last 14 Reading Days as bars, with the Daily Target as a dashed line.
  const int chartX = 30;
  const int chartW = w - 60;
  const int chartH = 180;
  const int chartY = top + 30;
  r.drawText(UI_10_FONT_ID, chartX, top, "Last 14 days", true, EpdFontFamily::BOLD);
  const int todayIdx = ys.startDayOfYear + s.daysElapsed - 1;
  uint32_t maxWords = c.dailyTargetWords() * 2;
  for (int i = 0; i < 14; ++i) {
    const int d = todayIdx - 13 + i;
    if (d >= 0 && d < MAX_DAYS) maxWords = std::max(maxWords, ys.wordsByDay[d]);
  }
  const int slot = chartW / 14;
  for (int i = 0; i < 14; ++i) {
    const int d = todayIdx - 13 + i;
    const uint32_t words = (d >= ys.startDayOfYear && d >= 0 && d < MAX_DAYS) ? ys.wordsByDay[d] : 0;
    const int bh = static_cast<int>((static_cast<uint64_t>(chartH) * words) / maxWords);
    const int bx = chartX + i * slot + 4;
    if (bh > 0) {
      const bool met = words >= c.dailyTargetWords();
      r.fillRect(bx, chartY + chartH - bh, slot - 8, bh, true);
      if (!met) r.fillRectDither(bx + 2, chartY + chartH - bh + 2, slot - 12, std::max(bh - 4, 0), Color::LightGray);
    }
  }
  const int targetY = chartY + chartH - static_cast<int>((static_cast<uint64_t>(chartH) * c.dailyTargetWords()) / maxWords);
  for (int x = chartX; x < chartX + chartW; x += 12) r.drawLine(x, targetY, x + 6, targetY, true);
  r.drawLine(chartX, chartY + chartH, chartX + chartW, chartY + chartH, true);

  // Figures
  int y = chartY + chartH + 40;
  const int lh = r.getLineHeight(UI_10_FONT_ID) + 10;
  auto row = [&](const char* label, const char* value) {
    r.drawText(UI_10_FONT_ID, chartX, y, label);
    const int vw = r.getTextWidth(UI_10_FONT_ID, value, EpdFontFamily::BOLD);
    r.drawText(UI_10_FONT_ID, w - 30 - vw, y, value, true, EpdFontFamily::BOLD);
    y += lh;
  };
  snprintf(buf, sizeof(buf), "%ld / %ld", static_cast<long>(toPages(static_cast<int32_t>(s.yearWords), c)),
           static_cast<long>(toPages(static_cast<int32_t>(s.yearTargetWords), c)));
  row("Pages this year", buf);
  snprintf(buf, sizeof(buf), "%ld pages", static_cast<long>(toPages(static_cast<int32_t>(s.forecastYearWords), c)));
  row("Forecast at this pace", buf);
  formatBalance(buf, sizeof(buf), m);
  row("Balance", buf);
  snprintf(buf, sizeof(buf), "%u days (best %u)", s.streak, s.bestStreak);
  row("Streak", buf);
  snprintf(buf, sizeof(buf), "%u", ys.booksFinished);
  row("Books finished", buf);
  const uint32_t minutes = ys.readingSeconds / 60;
  snprintf(buf, sizeof(buf), "%luh %02lum", static_cast<unsigned long>(minutes / 60),
           static_cast<unsigned long>(minutes % 60));
  row("Reading time", buf);
  if (ys.readingSeconds >= 600) {
    const uint64_t pagesPerHour = (static_cast<uint64_t>(s.yearWords) * 3600) / ys.readingSeconds / c.wordsPerPage;
    snprintf(buf, sizeof(buf), "%lu pages/hour", static_cast<unsigned long>(pagesPerHour));
  } else {
    snprintf(buf, sizeof(buf), "-");
  }
  row("Reading speed", buf);
  if (!m.live) r.drawCenteredText(SMALL_FONT_ID, y + 10, "Clock not synced since power-off: dates may lag.");
}

}  // namespace challenge
