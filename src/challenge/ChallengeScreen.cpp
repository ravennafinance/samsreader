#include "ChallengeScreen.h"

#include <GfxRenderer.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "ChallengeService.h"
#include "fontIds.h"
#include "images/ChallengeCat.h"

namespace challenge {

namespace {

constexpr int BIG_FONT = NOTOSANS_18_FONT_ID;
const char* const WEEKDAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
const char* const MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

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
  if (s.todayStatus == DayStatus::Done) {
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
  m.hasClock = summaryNow(m.summary, m.now, m.live);
  m.context = &readingContext();
  return m;
}

bool isCalm(const ScreenModel& m) {
  return m.hasClock && (m.summary.todayStatus == DayStatus::Done || m.summary.todayStatus == DayStatus::Covered);
}

bool drawFull(const GfxRenderer& r, const ScreenModel& m) {
  const int w = r.getScreenWidth();
  const int h = r.getScreenHeight();
  r.clearScreen();
  char buf[96];

  if (!m.hasClock) {
    r.drawImage(ChallengeCatWaiting, (w - CHALLENGE_CAT_SIZE) / 2, h / 2 - CHALLENGE_CAT_SIZE, CHALLENGE_CAT_SIZE,
                CHALLENGE_CAT_SIZE);
    r.drawCenteredText(UI_12_FONT_ID, h / 2 + 30, "Reading Challenge", true, EpdFontFamily::BOLD);
    r.drawCenteredText(UI_10_FONT_ID, h / 2 + 70, "The clock is not set yet.");
    r.drawCenteredText(UI_10_FONT_ID, h / 2 + 100, "Settings > Clock > Sync with Wi-Fi");
    return false;
  }

  const Summary& s = m.summary;
  // Header: date of the Reading Day (before rollover it's still "yesterday").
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
  snprintf(buf, sizeof(buf), "%s %d %s%s", WEEKDAYS[weekday(t.year, t.month, t.day)], t.day, MONTHS[t.month - 1],
           m.live ? "" : "  (clock ?)");
  r.drawCenteredText(UI_10_FONT_ID, 28, buf);

  // Mascot
  const int catY = 110;
  r.drawImage(catFor(s.mood), (w - CHALLENGE_CAT_SIZE) / 2, catY, CHALLENGE_CAT_SIZE, CHALLENGE_CAT_SIZE);

  // Today's pages, big.
  const uint32_t todayPages = s.todayWords / m.config.wordsPerPage;
  snprintf(buf, sizeof(buf), "%lu / %u", static_cast<unsigned long>(todayPages), m.config.dailyTargetPages);
  const int bigBaseline = catY + CHALLENGE_CAT_SIZE + 110;
  drawBigCentered(r, buf, bigBaseline, 3 * 256);
  r.drawCenteredText(UI_10_FONT_ID, bigBaseline + 16, "pages today");

  const int barY = bigBaseline + 56;
  drawProgressBar(r, 60, barY, w - 120, 22, s.todayWords, m.config.dailyTargetWords());

  // Messages
  char line1[80];
  char line2[80];
  messages(m, line1, line2, sizeof(line1));
  r.drawCenteredText(UI_12_FONT_ID, barY + 50, line1, true, EpdFontFamily::BOLD);
  if (line2[0]) r.drawCenteredText(UI_10_FONT_ID, barY + 86, line2);

  // Stats row
  const int rowY = barY + 180;
  r.drawLine(40, rowY - 20, w - 40, rowY - 20, true);
  char streak[16];
  snprintf(streak, sizeof(streak), "%u", s.streak);
  char balance[16];
  formatBalance(balance, sizeof(balance), m);
  char year[32];
  snprintf(year, sizeof(year), "%ld / %ld", static_cast<long>(toPages(static_cast<int32_t>(s.yearWords), m.config)),
           static_cast<long>(toPages(static_cast<int32_t>(s.yearTargetWords), m.config)));
  drawStat(r, w / 6, rowY, streak, s.streak == 1 ? "day streak" : "days streak");
  drawStat(r, w / 2, rowY, balance, "balance");
  drawStat(r, 5 * w / 6, rowY, year, "this year");

  if (m.context && m.context->title[0]) {
    snprintf(buf, sizeof(buf), "Reading: %s", m.context->title);
    const std::string title = r.truncatedText(SMALL_FONT_ID, buf, w - 60);
    r.drawCenteredText(SMALL_FONT_ID, h - 40, title.c_str());
  }
  return s.escalation == Escalation::Urgent;
}

void drawStrip(const GfxRenderer& r, const ScreenModel& m, const int y, const int height) {
  const int w = r.getScreenWidth();
  r.fillRect(0, y, w, height, false);
  r.drawLine(0, y, w, y, 2, true);
  const Summary& s = m.summary;
  char buf[64];
  snprintf(buf, sizeof(buf), "%lu / %u pages today", static_cast<unsigned long>(s.todayWords / m.config.wordsPerPage),
           m.config.dailyTargetPages);
  r.drawText(UI_12_FONT_ID, 24, y + 16, buf, true, EpdFontFamily::BOLD);
  char balance[16];
  formatBalance(balance, sizeof(balance), m);
  snprintf(buf, sizeof(buf), "Streak %u  -  Balance %s", s.streak, balance);
  r.drawText(UI_10_FONT_ID, 24, y + 16 + r.getLineHeight(UI_12_FONT_ID) + 6, buf);
  drawProgressBar(r, 24, y + height - 30, w - 48, 14, s.todayWords, m.config.dailyTargetWords());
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
