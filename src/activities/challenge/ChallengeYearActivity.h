#pragma once

#include <ChallengeCore.h>

#include <cstdint>
#include <memory>

#include "activities/Activity.h"
#include "challenge/ChallengeService.h"

// Year screen of the Challenge Hub: one Challenge Year as tabs Status (Year
// Grid by outcome), Pages (Year Grid by pages read) and Books (Book Timeline).
// Left/Right switch tabs; Confirm cycles through the stored years; the side
// buttons step the year (Status, Pages) or page through the books (Books).
class ChallengeYearActivity final : public Activity {
 public:
  explicit ChallengeYearActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("ChallengeYear", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum class Tab : uint8_t { Status, Pages, Books };
  static constexpr int TAB_COUNT = 3;
  // The current year plus up to this many archived years before it.
  static constexpr int MAX_YEARS = 8;

  Tab tab = Tab::Status;
  int years[MAX_YEARS] = {};  // ascending; the current year is last
  int yearCount = 0;
  int yearIndex = 0;

  // The shown year, written in loop() under the render lock. Lives with the
  // screen (~1.6 KB) so render() never touches storage for the grid.
  challenge::YearState year;
  challenge::Config config;
  challenge::LocalTime now{};
  int todayIdx = -1;
  bool hasYear = false;

  // Book Timeline of the shown year; allocated only once the Books tab opens.
  std::unique_ptr<challenge::BookSpan[]> spans;
  int spanCount = 0;
  bool spansLoaded = false;
  int bookPage = 0;

  void findYears();
  void showYear(int index);
  void loadSpans();
  void selectTab(Tab next);
  void stepYear(int delta);
  void stepBookPage(int delta);
  int booksTop() const;
  int booksPerPage() const;
  int bookPageCount() const;

  void drawTabs(int y) const;
  void drawGridTab(int top, bool pagesView) const;
  void drawBooksTab(int top) const;
  void drawHints() const;
};
