#pragma once

// Drawing of the Challenge Screen (lock screen) and the Stats Screen body.
// Pure drawing into the renderer's framebuffer; callers display it.

#include <ChallengeCore.h>

class GfxRenderer;

namespace challenge {

struct ReadingContext;

struct ScreenModel {
  Summary summary;
  Config config;
  LocalTime now{};
  bool hasClock = false;  // false: never synced, nothing to show but a hint
  bool live = false;      // false: clock may lag (shown as "?")
  const ReadingContext* context = nullptr;
  const YearState* year = nullptr;
};

ScreenModel currentModel();

// Today is done or covered: the calm state where the cover can show.
bool isCalm(const ScreenModel& m);

// Full-screen Lock Screen (calm or loud). Returns true when the caller should
// invert the screen (Urgent Escalation).
bool drawFull(const GfxRenderer& r, const ScreenModel& m);

// Year Grid: days as rows, months as columns. `st` from dayStatuses();
// pagesView shades cells by pages read instead of by outcome.
void drawYearGrid(const GfxRenderer& r, const YearState& ys, const Config& current, const DayStatus* st, int todayIdx,
                  int x, int y, int w, int h, bool allLabels, bool pagesView);

// Stats Screen body below `top`.
void drawStats(const GfxRenderer& r, const ScreenModel& m, const YearState& s, int top);

}  // namespace challenge
