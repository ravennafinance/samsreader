#include "ChallengeYearActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <new>

#include "MappedInputManager.h"
#include "challenge/ChallengeScreen.h"
#include "components/UITheme.h"
#include "fontIds.h"

using namespace challenge;

namespace {
constexpr int TAB_W = 92;
constexpr int TAB_H = 30;
constexpr int TAB_GAP = 10;
constexpr int SIDE = 16;
// drawYearGrid's day-label column with allLabels; month totals align to it.
constexpr int GRID_LABEL_W = 26;
constexpr int BOOK_ROW_H = 62;
constexpr uint8_t MONTH_DAYS[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

int monthDays(const int year, const int month) { return MONTH_DAYS[month] + (month == 1 && isLeapYear(year) ? 1 : 0); }

void dayToDate(const int year, int dayOfYear, int& day, int& month) {
  month = 0;
  while (month < 11 && dayOfYear >= monthDays(year, month)) dayOfYear -= monthDays(year, month++);
  day = dayOfYear + 1;
  month += 1;
}

const char* tabName(const int tab) {
  switch (tab) {
    case 0:
      return tr(STR_CHALLENGE_TAB_STATUS);
    case 1:
      return tr(STR_CHALLENGE_TAB_PAGES);
    default:
      return tr(STR_CHALLENGE_TAB_BOOKS);
  }
}

// Legend swatches mirror the Year Grid cells (ChallengeScreen.cpp).
void drawStatusSwatch(const GfxRenderer& r, const int x, const int y, const int w, const int h, const DayStatus st) {
  switch (st) {
    case DayStatus::Covered:
      r.fillRectDither(x, y, w, h, Color::LightGray);
      r.drawRect(x, y, w, h, true);
      break;
    case DayStatus::Done:
      r.fillRect(x, y, w, h, true);
      break;
    case DayStatus::Refilled:
      r.fillRect(x, y, w, h, true);
      r.fillRect(x + w / 2 - 2, y + h / 2 - 2, 4, 4, false);
      break;
    default:
      r.drawRect(x, y, w, h, true);
      break;
  }
}

// 0: none, 1: below target, 2: target up to target + cap, 3: beyond.
void drawShadeSwatch(const GfxRenderer& r, const int x, const int y, const int w, const int h, const int level) {
  if (level == 3) {
    r.fillRect(x, y, w, h, true);
    return;
  }
  if (level == 1) r.fillRectDither(x, y, w, h, Color::LightGray);
  if (level == 2) r.fillRectDither(x, y, w, h, Color::DarkGray);
  r.drawRect(x, y, w, h, true);
}
}  // namespace

void ChallengeYearActivity::onEnter() {
  Activity::onEnter();
  findYears();
  if (yearCount > 0) showYear(yearCount - 1);
  requestUpdate();
}

void ChallengeYearActivity::onExit() {
  Activity::onExit();
  spans.reset();
}

void ChallengeYearActivity::findYears() {
  yearCount = 0;
  const YearState& current = state();
  if (!current.active()) return;
  // Archives are year-YYYY.bin; a missing one just fails to load.
  for (int y = current.year - (MAX_YEARS - 1); y < current.year; ++y) {
    if (loadYear(y, year)) years[yearCount++] = y;
  }
  years[yearCount++] = current.year;
}

void ChallengeYearActivity::showYear(const int index) {
  yearIndex = index;
  const int y = years[index];
  config = challenge::config();
  hasYear = loadYear(y, year);
  todayIdx = -1;
  Summary summary;
  bool live = false;
  if (!hasYear || index != yearCount - 1 || !summaryNow(summary, now, live) || now.year != y) {
    // A finished year: late on 31 December, so every day is past.
    now = LocalTime{static_cast<int16_t>(y), 12, 31, 23, 59};
  } else {
    todayIdx = year.startDayOfYear + summary.daysElapsed - 1;
  }
  spansLoaded = false;
  spanCount = 0;
  bookPage = 0;
  if (tab == Tab::Books) loadSpans();
}

void ChallengeYearActivity::loadSpans() {
  if (spansLoaded || yearCount == 0) return;
  if (!spans) {
    // ~3.3 KB, only while the Books tab has been used on this screen.
    spans.reset(new (std::nothrow) BookSpan[MAX_BOOK_SPANS]);
    if (!spans) {
      LOG_ERR("CHALLENGE", "OOM: book spans");
      return;
    }
  }
  spanCount = loadBookSpans(years[yearIndex], spans.get(), MAX_BOOK_SPANS);
  std::sort(spans.get(), spans.get() + spanCount,
            [](const BookSpan& a, const BookSpan& b) { return a.firstDay < b.firstDay; });
  spansLoaded = true;
}

void ChallengeYearActivity::selectTab(const Tab next) {
  RenderLock lock(*this);
  tab = next;
  if (tab == Tab::Books) loadSpans();
  requestUpdate();
}

void ChallengeYearActivity::stepYear(const int delta) {
  if (yearCount < 2) return;
  const int next = yearIndex + delta;
  if (next < 0 || next >= yearCount) return;
  RenderLock lock(*this);
  showYear(next);
  requestUpdate();
}

void ChallengeYearActivity::stepBookPage(const int delta) {
  const int next = bookPage + delta;
  if (next < 0 || next >= bookPageCount()) return;
  bookPage = next;
  requestUpdate();
}

int ChallengeYearActivity::booksTop() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  // Tabs row, then the month axis.
  return metrics.topPadding + metrics.headerHeight + 8 + TAB_H + 10 + 24;
}

int ChallengeYearActivity::booksPerPage() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int bottom = renderer.getScreenHeight() - metrics.buttonHintsHeight - 22;
  return std::max(1, (bottom - booksTop()) / BOOK_ROW_H);
}

int ChallengeYearActivity::bookPageCount() const {
  const int perPage = booksPerPage();
  return std::max(1, (spanCount + perPage - 1) / perPage);
}

void ChallengeYearActivity::loop() {
  using Button = MappedInputManager::Button;
  // Act on releases: the hub below acts on releases too and must not see one.
  if (mappedInput.wasReleased(Button::Back)) {
    finish();
    return;
  }
  const int t = static_cast<int>(tab);
  if (mappedInput.wasReleased(Button::Left)) {
    selectTab(static_cast<Tab>((t + TAB_COUNT - 1) % TAB_COUNT));
    return;
  }
  if (mappedInput.wasReleased(Button::Right)) {
    selectTab(static_cast<Tab>((t + 1) % TAB_COUNT));
    return;
  }
  if (mappedInput.wasReleased(Button::Confirm)) {
    // Cycle back in time, wrapping to the current year.
    if (yearCount > 1) stepYear(yearIndex > 0 ? -1 : yearCount - 1);
    return;
  }
  const bool up = mappedInput.wasReleased(Button::Up);
  const bool down = mappedInput.wasReleased(Button::Down);
  if (up || down) {
    if (tab == Tab::Books) {
      stepBookPage(up ? -1 : 1);
    } else {
      stepYear(up ? -1 : 1);
    }
    return;
  }

  // Touch: tap a tab, swipe across tabs or through book pages.
  int x = 0;
  int y = 0;
  if (mappedInput.wasScreenTapped(x, y)) {
    const auto& metrics = UITheme::getInstance().getMetrics();
    const int tabsY = metrics.topPadding + metrics.headerHeight + 8;
    if (y >= tabsY && y < tabsY + TAB_H && x >= SIDE) {
      const int hit = (x - SIDE) / (TAB_W + TAB_GAP);
      if (hit < TAB_COUNT && (x - SIDE) % (TAB_W + TAB_GAP) < TAB_W) selectTab(static_cast<Tab>(hit));
    }
    return;
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Left) {
    selectTab(static_cast<Tab>((t + 1) % TAB_COUNT));
  } else if (swipe == MappedInputManager::SwipeDir::Right) {
    selectTab(static_cast<Tab>((t + TAB_COUNT - 1) % TAB_COUNT));
  } else if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
    const int delta = swipe == MappedInputManager::SwipeDir::Up ? 1 : -1;
    if (tab == Tab::Books) {
      stepBookPage(delta);
    } else {
      stepYear(delta);
    }
  }
}

void ChallengeYearActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  renderer.clearScreen();

  char title[32];
  char yearNav[24];
  if (yearCount > 0) {
    const int y = years[yearIndex];
    snprintf(title, sizeof(title), tr(STR_CHALLENGE_YEAR_TITLE), y);
    snprintf(yearNav, sizeof(yearNav), "%s %d %s", yearIndex > 0 ? "<" : " ", y,
             yearIndex < yearCount - 1 ? ">" : " ");
  } else {
    snprintf(title, sizeof(title), "%s", tr(STR_CHALLENGE));
    yearNav[0] = '\0';
  }
  GUI.drawHeader(renderer, Rect{0, metrics.topPadding, pageWidth, metrics.headerHeight}, title,
                 yearNav[0] ? yearNav : nullptr);

  const int tabsY = metrics.topPadding + metrics.headerHeight + 8;
  drawTabs(tabsY);
  const int top = tabsY + TAB_H + 10;

  if (!hasYear) {
    renderer.drawCenteredText(UI_10_FONT_ID, top + 120, tr(STR_CHALLENGE_NO_CLOCK));
  } else if (tab == Tab::Books) {
    drawBooksTab(top);
  } else {
    drawGridTab(top, tab == Tab::Pages);
  }

  drawHints();
  renderer.displayBuffer();
}

void ChallengeYearActivity::drawTabs(const int y) const {
  for (int i = 0; i < TAB_COUNT; ++i) {
    const int x = SIDE + i * (TAB_W + TAB_GAP);
    const bool selected = i == static_cast<int>(tab);
    if (selected) {
      renderer.fillRoundedRect(x, y, TAB_W, TAB_H, TAB_H / 2, Color::Black);
    } else {
      renderer.drawRoundedRect(x, y, TAB_W, TAB_H, 2, TAB_H / 2, true);
    }
    const char* name = tabName(i);
    const int tw = renderer.getTextWidth(UI_10_FONT_ID, name, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, x + (TAB_W - tw) / 2, y + (TAB_H - renderer.getLineHeight(UI_10_FONT_ID)) / 2,
                      name, !selected, EpdFontFamily::BOLD);
  }
  const int ruleY = y + TAB_H + 5;
  renderer.drawLine(0, ruleY, renderer.getScreenWidth() - 1, ruleY, true);
}

void ChallengeYearActivity::drawGridTab(const int top, const bool pagesView) const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int pageWidth = renderer.getScreenWidth();
  const int legendY = renderer.getScreenHeight() - metrics.buttonHintsHeight - 26;
  const int totalsY = legendY - 22;
  const int gridX = 10;
  const int gridW = pageWidth - 20;

  // ~366 bytes, only for this frame; the render task's stack stays small.
  std::unique_ptr<DayStatus[]> st(new (std::nothrow) DayStatus[MAX_DAYS]);
  if (!st) {
    LOG_ERR("CHALLENGE", "OOM: day statuses");
    return;
  }
  dayStatuses(year, config, now, st.get());
  if (todayIdx < 0 && year.active()) {
    // A finished year: its last day is complete too, not "today".
    const int16_t last = static_cast<int16_t>(daysInYear(year.year) - 1);
    st[last] = statusOfDay(year, config, last);
  }
  drawYearGrid(renderer, year, config, st.get(), todayIdx, gridX, top, gridW, totalsY - 4 - top, true, pagesView);
  st.reset();

  // Pages read per month, under each column (days so far only).
  const int cw = (gridW - GRID_LABEL_W) / 12;
  const int lastDay = todayIdx >= 0 ? todayIdx : daysInYear(year.year) - 1;
  int monthStart = 0;
  char buf[48];
  for (int mo = 0; mo < 12; ++mo) {
    const int days = monthDays(year.year, mo);
    const int from = std::max(monthStart, static_cast<int>(year.startDayOfYear));
    const int to = std::min(monthStart + days - 1, lastDay);
    if (from <= to) {
      // Fixed point (1/256 page) so changing page sizes add up without per-day rounding.
      uint32_t pages256 = 0;
      for (int d = from; d <= to; ++d) {
        const uint16_t wpp = configForDay(year, config, static_cast<int16_t>(d)).wordsPerPage;
        if (wpp) pages256 += year.wordsByDay[d] * 256u / wpp;
      }
      snprintf(buf, sizeof(buf), "%lu", static_cast<unsigned long>((pages256 + 128) / 256));
      const int cx = gridX + GRID_LABEL_W + mo * cw + cw / 2;
      renderer.drawText(SMALL_FONT_ID, cx - renderer.getTextWidth(SMALL_FONT_ID, buf) / 2, totalsY, buf);
    }
    monthStart += days;
  }

  // Legend
  int lx = 20;
  if (pagesView) {
    const int target = config.dailyTargetPages;
    const int beyond = target + config.creditCapPages;
    for (int level = 0; level < 4; ++level) {
      if (level == 2 && config.creditCapPages == 0) continue;  // no band between target and cap
      switch (level) {
        case 0:
          snprintf(buf, sizeof(buf), "0");
          break;
        case 1:
          snprintf(buf, sizeof(buf), "1–%d", target - 1);
          break;
        case 2:
          snprintf(buf, sizeof(buf), "%d–%d", target, beyond - 1);
          break;
        default:
          snprintf(buf, sizeof(buf), "%d+", beyond);
          break;
      }
      drawShadeSwatch(renderer, lx, legendY + 2, 16, 12, level);
      renderer.drawText(SMALL_FONT_ID, lx + 20, legendY, buf);
      lx += 20 + renderer.getTextWidth(SMALL_FONT_ID, buf) + 18;
    }
  } else {
    const DayStatus kinds[] = {DayStatus::Missed, DayStatus::Covered, DayStatus::Done, DayStatus::Refilled};
    const char* const names[] = {tr(STR_CHALLENGE_MISSED), tr(STR_CHALLENGE_CREDIT), tr(STR_CHALLENGE_READ),
                                 tr(STR_CHALLENGE_READ_REFILL)};
    for (int i = 0; i < 4; ++i) {
      drawStatusSwatch(renderer, lx, legendY + 2, 16, 12, kinds[i]);
      renderer.drawText(SMALL_FONT_ID, lx + 20, legendY, names[i]);
      lx += 20 + renderer.getTextWidth(SMALL_FONT_ID, names[i]) + 18;
    }
  }
}

void ChallengeYearActivity::drawBooksTab(const int top) const {
  static const char MONTH_LETTERS[] = "JFMAMJJASOND";
  const int pageWidth = renderer.getScreenWidth();
  const int x0 = SIDE;
  const int x1 = pageWidth - SIDE;
  const int axisW = x1 - x0;
  const int yearDays = daysInYear(year.year);
  const auto dayX = [&](const int day) { return x0 + day * axisW / yearDays; };

  const int rowsTop = booksTop();
  const int perPage = booksPerPage();
  const int rowsBottom = rowsTop + perPage * BOOK_ROW_H;

  // Month axis: letters, and a dotted line at each month start.
  int monthStart = 0;
  for (int mo = 0; mo < 12; ++mo) {
    const int days = monthDays(year.year, mo);
    const int mx = dayX(monthStart);
    const int mw = dayX(monthStart + days) - mx;
    const char t[2] = {MONTH_LETTERS[mo], 0};
    renderer.drawText(UI_10_FONT_ID, mx + (mw - renderer.getTextWidth(UI_10_FONT_ID, t, EpdFontFamily::BOLD)) / 2,
                      top, t, true, EpdFontFamily::BOLD);
    for (int y = rowsTop - 4; y < rowsBottom; y += 4) renderer.drawPixel(mx, y, true);
    monthStart += days;
  }
  for (int y = rowsTop - 4; y < rowsBottom; y += 4) renderer.drawPixel(x1, y, true);

  if (!spans || spanCount == 0) {
    renderer.drawCenteredText(UI_10_FONT_ID, rowsTop + 80, tr(STR_CHALLENGE_NO_BOOKS));
    return;
  }

  char buf[96];
  const int first = bookPage * perPage;
  const int last = std::min(spanCount, first + perPage);
  for (int i = first; i < last; ++i) {
    const BookSpan& b = spans[i];
    const int y = rowsTop + (i - first) * BOOK_ROW_H;
    const int barX = dayX(b.firstDay);
    const int barW = std::max(8, dayX(b.lastDay + 1) - barX);
    // Text starts at the bar but keeps room to stay readable near December.
    const int textX = std::max(x0, std::min(barX, x1 - 220));
    const int textW = x1 - textX;

    const std::string name = renderer.truncatedText(UI_10_FONT_ID, b.title, textW, EpdFontFamily::BOLD);
    renderer.fillRect(textX, y, textW, 22, false);  // keep the title clear of the month lines
    renderer.drawText(UI_10_FONT_ID, textX, y, name.c_str(), true, EpdFontFamily::BOLD);
    renderer.fillRoundedRect(barX, y + 24, barW, 12, 6, Color::Black);

    int d1 = 0, m1 = 0, d2 = 0, m2 = 0;
    dayToDate(year.year, b.firstDay, d1, m1);
    dayToDate(year.year, b.lastDay, d2, m2);
    const unsigned long pages = config.wordsPerPage ? b.words / config.wordsPerPage : 0;
    snprintf(buf, sizeof(buf), tr(STR_CHALLENGE_BOOK_SPAN), d1, m1, d2, m2, static_cast<int>(b.days), pages);
    const std::string info = renderer.truncatedText(SMALL_FONT_ID, buf, textW);
    renderer.fillRect(textX, y + 39, renderer.getTextWidth(SMALL_FONT_ID, info.c_str()), 16, false);
    renderer.drawText(SMALL_FONT_ID, textX, y + 39, info.c_str());
  }

  const int pages = bookPageCount();
  if (pages > 1) {
    snprintf(buf, sizeof(buf), "%d/%d", bookPage + 1, pages);
    renderer.drawText(SMALL_FONT_ID, x1 - renderer.getTextWidth(SMALL_FONT_ID, buf), rowsBottom + 4, buf);
  }
}

void ChallengeYearActivity::drawHints() const {
  const int t = static_cast<int>(tab);
  // Confirm steps back in time, wrapping to the current year.
  char confirmLabel[8] = "";
  if (yearCount > 1) {
    const int target = yearIndex > 0 ? yearIndex - 1 : yearCount - 1;
    snprintf(confirmLabel, sizeof(confirmLabel), "%d", years[target]);
  }
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), confirmLabel, tabName((t + TAB_COUNT - 1) % TAB_COUNT),
                                            tabName((t + 1) % TAB_COUNT));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  char upLabel[8] = "";
  char downLabel[8] = "";
  if (tab == Tab::Books) {
    if (bookPage > 0) snprintf(upLabel, sizeof(upLabel), "<");
    if (bookPage < bookPageCount() - 1) snprintf(downLabel, sizeof(downLabel), ">");
  } else {
    if (yearIndex > 0) snprintf(upLabel, sizeof(upLabel), "%d", years[yearIndex - 1]);
    if (yearIndex < yearCount - 1) snprintf(downLabel, sizeof(downLabel), "%d", years[yearIndex + 1]);
  }
  if (upLabel[0] || downLabel[0]) GUI.drawSideButtonHints(renderer, upLabel, downLabel);
}
