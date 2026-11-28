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
};

ScreenModel currentModel();

// Today is done or covered: the calm state where the cover can show.
bool isCalm(const ScreenModel& m);

// Full-screen Challenge Screen. Returns true when the caller should invert
// the screen (Urgent Escalation).
bool drawFull(const GfxRenderer& r, const ScreenModel& m);

// Compact strip (for the cover sleep screen), drawn in a white box at y.
void drawStrip(const GfxRenderer& r, const ScreenModel& m, int y, int height);

// Stats Screen body below `top`.
void drawStats(const GfxRenderer& r, const ScreenModel& m, const YearState& s, int top);

}  // namespace challenge
